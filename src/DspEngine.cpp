// Spectral Dissector — VCV Rack 2 plugin
// Copyright (C) 2026 Xiehuo
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
#include "DspEngine.hpp"

#include <algorithm>
#include <cmath>

namespace sdrack {

// ---- Fifo: 逐字对齐 golden SpectralSeparator::Fifo ----
void DspEngine::Fifo::push(const float* src, int n)
{
    int size = (int)buf.size();
    for (int i = 0; i < n; ++i) {
        buf[writeIdx] = src[i];
        writeIdx = (writeIdx + 1) % size;
    }
    count += n;
    if (count > size) {
        int over = count - size;
        readIdx = (readIdx + over) % size;
        count = size;
    }
}

float DspEngine::Fifo::pop()
{
    if (count <= 0) return 0.0f;
    int size = (int)buf.size();
    float v = buf[readIdx];
    readIdx = (readIdx + 1) % size;
    --count;
    return v;
}

void DspEngine::prepare(double sampleRate)
{
    sampleRate_ = sampleRate;
    int requested = pendingFftSize_.load(std::memory_order_relaxed);
    if (!isValidFftSize(requested))
        requested = kDefaultFFTSize;

    // 各级按全部可选 FFT size 预分配 pffft plan / 窗, 缓冲按最大 N 分配。
    // 之后 configureFftSize() 与音频线程的切换路径都不再堆分配（约束.md §4.5）。
    analysis_.prepare(sampleRate, requested);
    hpss_.prepare(requested);
    cepstrum_.prepare(sampleRate, requested);
    maskGen_.prepare(sampleRate, requested);
    for (int b = 0; b < kNumBands; ++b)
        synths_[b].prepare(sampleRate, requested);

    harmRaw_.assign(kMaxBins, 0.0f);
    percMask_.assign(kMaxBins, 0.0f);
    hpssMix_.assign(kMaxBins, 1.0f);   // 2.6.0 Lite: HPSS on/off 平滑初值 = on
    for (int b = 0; b < 9; ++b)
        masks_[b].assign(kMaxBins, 0.0f);
    for (int b = 0; b < kNumBands; ++b) {
        fifoL_[b].resize(kMaxFFTSize * 2);
        fifoR_[b].resize(kMaxFFTSize * 2);
    }
    tmpL_.assign(kMaxHop, 0.0f);
    tmpR_.assign(kMaxHop, 0.0f);
    dryTmpL_.assign(kMaxHop, 0.0f);
    dryTmpR_.assign(kMaxHop, 0.0f);
    dryFifoL_.resize(kMaxFFTSize * 2);
    dryFifoR_.resize(kMaxFFTSize * 2);

    configureFftSize(requested);
    prepared_ = true;
}

void DspEngine::requestFftSize(int fftSize)
{
    if (!isValidFftSize(fftSize))
        return;
    pendingFftSize_.store(fftSize, std::memory_order_release);
}

// 无分配地切换当前 FFT size 并复位全部流水线状态。仅音频线程调用
// （prepare 在 process 开始前调用, 同样安全）。
void DspEngine::configureFftSize(int fftSize)
{
    if (!isValidFftSize(fftSize))
        fftSize = kDefaultFFTSize;
    fftSize_   = fftSize;
    numBins_   = numBinsForFftSize(fftSize_);
    binSlices_ = binSlicesForFftSize(fftSize_);
    hop_       = hopForFftSize(fftSize_);
    frameSteps_ = frameStepsForFftSize(fftSize_);
    latency_    = scheduleLatencyForFftSize(fftSize_);
    // 2.6.0 Lite / 2.8.0 完整模块 PERC 按钮: HPSS on/off 逐 bin 平滑系数
    // （每帧一阶, 时间常数 τ≈10ms）。hpssOn = true（默认）时 hpssMix 恒为
    // 1.0 ⇒ 输出逐位不变。
    {
        const double frameHz = sampleRate_ / (double)hop_;
        const double tau = 0.01;
        float a = (float)(1.0 - std::exp(-1.0 / (tau * frameHz)));
        hpssAlpha_ = std::fmin(std::fmax(a, 1e-4f), 1.0f);
    }

    analysis_.setFftSize(fftSize_);
    analysis_.reset();
    hpss_.setFftSize(fftSize_);
    hpss_.reset();
    cepstrum_.setFftSize(fftSize_);
    cepstrum_.reset();
    maskGen_.setFftSize(fftSize_);
    maskGen_.reset();
    for (int b = 0; b < kNumBands; ++b) {
        synths_[b].setFftSize(fftSize_);
        synths_[b].reset();
        gates_[b].prepare(sampleRate_);   // 100ms 淡入从 0 重爬（无分配）
    }

    std::fill(harmRaw_.begin(), harmRaw_.end(), 0.0f);
    std::fill(percMask_.begin(), percMask_.end(), 0.0f);
    std::fill(hpssMix_.begin(), hpssMix_.end(), 1.0f);   // HPSS on/off 平滑复位为 on
    for (int b = 0; b < 9; ++b)
        std::fill(masks_[b].begin(), masks_[b].end(), 0.0f);
    for (int b = 0; b < kNumBands; ++b) {
        fifoL_[b].reset();
        fifoR_[b].reset();
    }
    dryFifoL_.reset();
    dryFifoR_.reset();

    // gate 增益延迟线播种 0（golden 增益 t<0 恒 0）; dry 增益延迟线
    // 按当前初始态播种（t<0 即当前参数, docs/06 §6）
    for (int b = 0; b < kNumBands; ++b)
        for (int i = 0; i < latency_; ++i)
            gateGainDelay_[b][i] = 0.0f;
    gateGainDelayIdx_ = 0;
    for (int i = 0; i < latency_; ++i)
        dryGainDelay_[i] = p_.dry;
    dryGainDelayIdx_ = 0;

    // P5.2 分析仪缓冲复位（显示层）
    for (int b = 0; b < kNumBands; ++b)
        for (int i = 0; i < 2; ++i)
            std::fill(specDisp_[i][b], specDisp_[i][b] + kMaxBins, 0.0f);
    specFront_.store(0, std::memory_order_release);
    specBack_ = 1;

    jobStep_    = -1;
    frameCount_ = 0;
    frameDone_  = false;
    pendingFftSize_.store(fftSize_, std::memory_order_relaxed);
    currentFftSize_.store(fftSize_, std::memory_order_release);
}

void DspEngine::applyPendingFftSize()
{
    int pending = pendingFftSize_.load(std::memory_order_acquire);
    if (pending != fftSize_ && isValidFftSize(pending))
        configureFftSize(pending);
}

void DspEngine::process(float inL, float inR,
                        float* outDryL, float* outDryR,
                        float* outBandL[10], float* outBandR[10])
{
    if (!prepared_)
        return;

    // UI 线程右键请求的 FFT size 在这里生效: 先无分配重置流水线,
    // 再处理当前样本（输出从静音重新开始, 100ms band 淡入重爬）。
    applyPendingFftSize();

    // gate 实时推进（与 golden 同式）, 但**增益值**延迟 latency_ 样本后
    // 应用 —— 内容与斜坡同相位延迟 ⇒ 模块输出流 = golden 输出流整体
    // 延迟 latency_ 样本（含上电淡入与开关响应, docs/06 §1.2/§6）。
    for (int b = 0; b < kNumBands; ++b)
        gates_[b].setTarget(p_.bandOn[b]);
    float dryGain = dryGainDelay_[dryGainDelayIdx_];
    dryGainDelay_[dryGainDelayIdx_] = p_.dry;
    dryGainDelayIdx_ = (dryGainDelayIdx_ + 1) % latency_;

    // 每 hop_ 样本触发一帧；帧任务由后续 frameSteps_ 次 process() 摊分推进
    if (analysis_.pushSample(inL, inR))
        jobStep_ = 0;

    if (jobStep_ >= 0) {
        runFrameStep(jobStep_);
        ++jobStep_;
        if (jobStep_ >= frameSteps_) {
            jobStep_ = -1;
            frameDone_ = true;
            ++frameCount_;
        }
    }

    // ---- 逐样本输出（与 golden SpectralSeparator::process 同构）----
    // Dry（2026-11-02 M4L 对齐）: 与 band 同源的 10 band 重建和（全谱
    // mask=1，Nyquist 与 band 一样为 0），经同一 2N fifo 延迟；dry 增益
    // 仍延迟 latency_ 样本（输出流整体延迟，docs/06 §6）。因此 Dry 与
    // MIX 在默认 gate/gain 下是真正的逐样本 null（宽带亦然）。
    float dl = dryFifoL_.pop();
    float dr = dryFifoR_.pop();
    if (outDryL) *outDryL = dl * dryGain;
    if (outDryR) *outDryR = dr * dryGain;

    // band: fifo 出样 × OutputGate（增益延迟 latency_ 样本后应用）
    // P5.1 (D9): 再 × bandGain（per-band 音量, 默认 1.0 → 逐位无影响;
    // 无 golden 基线, 不随延迟线, 作用于 OutputGate 之后; Dry 不加）
    // 2.7.0 VCV 扩展: b>=7 再 × off[b] 输出电平 trim（Band8/Noise/Perc,
    // dB → 线性 = 10^(dB/20)）。默认 0 时整段跳过 ⇒ 默认路径逐位不变;
    // 不进调度、不新增帧子任务（kScheduleLatency 不变）。
    for (int b = 0; b < kNumBands; ++b) {
        float l = fifoL_[b].pop();
        float r = fifoR_[b].pop();
        float g = gateGainDelay_[b][gateGainDelayIdx_];
        gateGainDelay_[b][gateGainDelayIdx_] = gates_[b].advance();
        l *= g;
        r *= g;
        l *= p_.bandGain[b];
        r *= p_.bandGain[b];
        if (b >= 7 && p_.off[b] != 0.0f) {
            float trim = std::pow(10.0f, p_.off[b] * 0.05f);   // dB → 线性
            l *= trim;
            r *= trim;
        }
        if (outBandL && outBandL[b]) *outBandL[b] = l;
        if (outBandR && outBandR[b]) *outBandR[b] = r;
    }
    gateGainDelayIdx_ = (gateGainDelayIdx_ + 1) % latency_;
}

void DspEngine::pullFrameOutputs()
{
    // 与 golden processFrame 尾部一致: 每 band pull hop_ → fifo。
    // 2026-11-02: 同时累加 10 个 band 的重建和作为 Dry（全谱 mask=1）。
    // mask 和恒为 1 ⇒ 该和 = 原始输入的全谱重建（Nyquist 置零），
    // 与 M4L 最新版把 Dry 接回 pfft~ 的行为一致。
    std::fill(dryTmpL_.begin(), dryTmpL_.begin() + hop_, 0.0f);
    std::fill(dryTmpR_.begin(), dryTmpR_.begin() + hop_, 0.0f);
    for (int b = 0; b < kNumBands; ++b) {
        synths_[b].pullSamples(tmpL_.data(), tmpR_.data(), hop_);
        for (int i = 0; i < hop_; ++i) {
            dryTmpL_[i] += tmpL_[i];
            dryTmpR_[i] += tmpR_[i];
        }
        fifoL_[b].push(tmpL_.data(), hop_);
        fifoR_[b].push(tmpR_.data(), hop_);
    }
    dryFifoL_.push(dryTmpL_.data(), hop_);
    dryFifoR_.push(dryTmpR_.data(), hop_);
    // P5.2 (D11): 帧收尾发布分析仪显示帧（release store; 显示层 acquire 读）
    specFront_.store(specBack_, std::memory_order_release);
    specBack_ ^= 1;
}

void DspEngine::runFrameStep(int step)
{
    const int analysisSteps = analysisStepsForFftSize(fftSize_);
    const int hpssSteps     = binSlices_;
    const int cepSteps      = cepstrumStepsForFftSize(fftSize_);
    const int maskSteps     = binSlices_;
    const int cep0   = analysisSteps + hpssSteps;
    const int mask0  = cep0 + cepSteps;
    const int synth0 = mask0 + maskSteps;
    const int pull0  = synth0 + kNumSynthSteps;

    if (step < analysisSteps) {
        // Analysis 的帧子任务（加窗拷贝 / rfft / 幅值相位提取）
        analysis_.runFrameStep(step);
        return;
    }
    if (step < cep0) {
        // HpssCore 逐 bin（每调用 ≤ kBinSlice 个 bin）
        // mag_raw = 0.5*(magL+magR) —— fft2.maxpat 的 *~ 0.5
        int s  = step - analysisSteps;
        int k0 = s * kBinSlice;
        int k1 = std::min(k0 + kBinSlice, numBins_);
        const float* magL = analysis_.getMagL();
        const float* magR = analysis_.getMagR();
        for (int k = k0; k < k1; ++k) {
            float magRaw = 0.5f * (magL[k] + magR[k]);
            hpss_.processBin(magRaw, k, p_, harmRaw_[k], percMask_[k]);
            // 2.6.0 Lite: HPSS on/off 旁路 —— 逐 bin 每帧一阶平滑。
            // hpssOn=true（默认/完整模块）时 hpssMix 恒 1.0 ⇒ 下面两行是
            // 精确恒等（×1 不变, +magRaw×0 = +0）⇒ 既有输出逐位不变。
            // off: 谐波路径 = 本帧原始幅值（不做 hist mix）、perc 掩膜 = 0。
            float target = p_.hpssOn ? 1.0f : 0.0f;
            float& m = hpssMix_[k];
            m += hpssAlpha_ * (target - m);
            harmRaw_[k] = harmRaw_[k] * m + magRaw * (1.0f - m);
            percMask_[k] *= m;
        }
        return;
    }
    if (step < mask0) {
        // Cepstrum（基于 HPSS 谐波幅度, Δ2; 26.11.08: LOWPASS lifter）
        cepstrum_.runFrameStep(step - cep0, harmRaw_.data(), p_.detail);
        return;
    }
    if (step < synth0) {
        // MaskGen 逐 bin → 掩膜 out1..9（26.11.08 全链: 去噪门/Stability 平滑/
        // 锚定/对数梯子/±1bin 膨胀/级联/×gate×harm_mask）。bin 0 内做帧头动作
        // （参数快照 + 锚定更新 + parity 翻转），不新增帧子任务。
        int s  = step - mask0;
        int k0 = s * kBinSlice;
        int k1 = std::min(k0 + kBinSlice, numBins_);
        const float* env = cepstrum_.getEnv();
        // 26.09.12: 传入同一帧已算好的 perc_mask（HpssCore 步先于本步），
        // 由 MaskGen 在掩膜上统一扣除 Perc —— 与 Max fft2.maxpat obj-40 同构。
        // P5.2 (D11): 同切片顺带写分析仪显示缓冲
        //   specDisp_[specBack_][b][k] = masks[b][k] × |X[k]|（共享谱
        //   mag_raw 口径; b=0..8 → Band1..9（已扣 Perc）, b=9 → Perc 掩膜）。
        // 逐 bin 各 10 次乘法, 摊分在既有切片步内 —— 不新增帧子任务。
        const float* magL = analysis_.getMagL();
        const float* magR = analysis_.getMagR();
        for (int k = k0; k < k1; ++k) {
            float m[9];
            maskGen_.processBin(harmRaw_[k], env[k], k, p_, percMask_[k], m);
            for (int b = 0; b < 9; ++b)
                masks_[b][k] = m[b];
            float magRaw = 0.5f * (magL[k] + magR[k]);
            for (int b = 0; b < 9; ++b)
                specDisp_[specBack_][b][k] = m[b] * magRaw;
            specDisp_[specBack_][9][k] = percMask_[k] * magRaw;
        }
        return;
    }
    if (step < pull0) {
        // Synth×10: 每 band 4 子任务（buildSpectrum / irfft L / irfft R / windowAccum）
        int s = step - synth0;
        int band = s / Synth::kNumSteps;
        int sub  = s % Synth::kNumSteps;
        const float* mptr[9];
        for (int b = 0; b < 9; ++b)
            mptr[b] = masks_[b].data();
        synths_[band].runStep(sub, band, mptr, percMask_.data(),
                              analysis_.getFftOutL(), analysis_.getFftOutR());
        return;
    }
    // step == pull0: 帧收尾 —— 每 band 读出 hop_ 样本入 fifo
    pullFrameOutputs();
}

} // namespace sdrack
