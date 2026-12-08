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
//
// ============================================================
// Cepstrum.hpp — 26.11.08 p cepstrum（O1/O1-b 定稿：512 点块 + 流延迟模型）
// ------------------------------------------------------------
// O1（Max 真机探针 2026-11-04）：pfft~ 子 patch 内裸 ifft~/fft~ 的变换长度
// = Max 默认 **512**，不是 2048/4096 ⇒ 倒谱是每帧 M/B 个 512 点块变换
// （M = fftSize/2 = 2048，B = 512 ⇒ 4 块）。
//
// O1-b（Lead 裁决，2026-11-04）：默认采用 **kStreamLatency**（MSP 流语义：
// ifft~/fft~ 各延迟 1 个 512 块，串联延迟 2 块）：
//   帧 n:
//     env[0..B)      = 1.0
//     env[B..2B)     = lifter(prevBlock3)   // 上一帧 block3 的 log 幅度（bin1536..2047）
//     env[2B..3B)    = lifter(本帧 block0)  // mask 用帧内 bin 索引 B+m<A ⇒ 默认全 1.0
//     env[3B..M)     = 1.0
//     env[M]         = 1.0（Nyquist；Max 谱帧不含该 bin，音频无关）
//   保存本帧 block3 的 log 幅度给下一帧 block1 用。
//   lifter：r[m]=(1/B)·Re(FFT_B(x))[min(m,B−m)]，y[m]=((binBase+m)<A)?r[m]:0，
//           env_out[k]=exp(Re(FFT_B(y))[min(k,B−k)])；A=1+(1−detail)·0.25·M
//   ★ O1-c（Lead 裁决，归档真机数据 + 模型复算确认）：Max `fft~` 的 real 出口
//     把 N/2+1 = 257 个有效样本（Re）与 255 个虚部打包：
//       env[m] = exp(Re Y[m])，m = 0..256
//       env[m] = exp(Im Y[m])，m = 257..511（共轭对称 Im(Y[m]) = −Im(Y[B−m])）
//     detail=1 / detail=0 时 y 仅 y[0] 非零 ⇒ Im≡0 ⇒ tail 精确 1.0（与实测一致）。
//   D5 相对底：floor = max(1e-10, 1e-5·framePeak)，framePeak = 产生该 x 的那一帧
//           的 harmRaw[0..M−1] 最大值（不含 Nyquist）；历史里保存的已是含底 log。
//   初始历史 = 0（Max fft~/ifft~ 内部缓冲初值）⇒ 首帧 block1 env = exp(0) = 1.0。
//
// 保留 `kSameFrame`（Lead 早期公式：每块 env 由同帧同块计算）作负测试；
// 默认 kStreamLatency。真机数据若反转，只改默认枚举 + 本文件内一处分支。
//
// 调度：每帧固定 20 步（默认 4096）；kStreamLatency 用前 10 步（其余 no-op），
// kSameFrame 用满 20 步（4 块 × 5）⇒ scheduleLatency 仍 91（默认 FFT size）。
// ============================================================
#pragma once
#include <vector>
#include <memory>

#include "DspParams.hpp"

namespace rack { namespace dsp { struct RealFFT; } }

namespace sdrack {

// 倒谱块/帧对齐模型（O1-b）
enum class CepModel {
    kSameFrame = 0,       // 每块 env ← 同帧同块（Lead 早期公式；负测试用）
    kStreamLatency = 1    // MSP 流语义：ifft~/fft~ 各延迟 1 块（默认）
};

class Cepstrum
{
public:
    // 默认 4096 口径: 4 块 × 5 子任务 = 20（与 2026-11-02 相同 ⇒ latency 口径不变）
    static constexpr int kNumFrameSteps = cepstrumStepsForFftSize(kDefaultFFTSize);  // 20
    static constexpr int kBlock         = kCepBlock;                                 // 512

    Cepstrum();
    ~Cepstrum();

    void prepare(double sampleRate, int fftSize = kDefaultFFTSize);
    void setFftSize(int fftSize);
    void reset();

    void setModel(CepModel m) { model_ = m; }
    CepModel model() const { return model_; }

    int fftSize() const { return fftSize_; }
    int numBins() const { return numBins_; }

    // harmRaw: HpssCore out1（原始量级, numBins 有效前缀）; detail: lifter 0..1
    void runFrameStep(int step, const float* harmRaw, float detail);

    const float* getEnv() const { return env_.data(); }

private:
    void beginFrame(const float* harmRaw);        // 帧头：detail/framePeak/floor
    void buildLogBlock(const float* harmRaw, int block, float* dst);
    void xToR();                                  // specIn_ → r_
    void makeY(float A, int binBase);             // y_ = ((binBase+m)<A)?r_[m]:0
    void envFromY(float* envOut);                 // envOut[k]=exp(Re FFT(y)[min(k,B−k)])
    void runStreamStep(const float* harmRaw, int step);
    void runSameFrameStep(const float* harmRaw, int step);

    std::unique_ptr<rack::dsp::RealFFT> fftB_;   // B = 512（与 FFT size 无关）
    std::vector<float> specIn_;    // B 点实输入（x / y / prevBlock3 复用）
    std::vector<float> fftOut_;    // rfft canonical（B 个 float）
    std::vector<float> r_;         // Re(IFFT_B(x))[m]
    std::vector<float> y_;         // lifter 后倒谱块
    // 上一帧最后两块 log 幅度（含上一帧 D5 floor；初始 0）：[0]=block(blocks-2), [1]=block(blocks-1)
    std::vector<float> hist_;
    std::vector<float> env_;       // 最大 bin 数（原始量级, 与输入同尺度）

    CepModel model_ = CepModel::kStreamLatency;

    int fftSize_ = kDefaultFFTSize;
    int numBins_ = kNumBins;
    int blocks_  = cepBlocksForFftSize(kDefaultFFTSize);
    float detail_ = 0.95f;
    float framePeak_ = 0.0f;
    float floor_ = 1e-10f;

    double sampleRate_ = 44100.0;
};

} // namespace sdrack
