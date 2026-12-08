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
#include "Cepstrum.hpp"

#include <algorithm>
#include <cmath>

#include <dsp/fft.hpp>   // rack::dsp::RealFFT

namespace sdrack {

namespace {
    constexpr float kEps = 1e-10f;   // log(x+eps) 保护, 同 golden
    constexpr int   B    = kCepBlock;
    // 历史初值 = 0（Max fft~/ifft~ 内部缓冲初值 0）：xToR(0)=0 ⇒ 首帧
    // block1 = exp(Re FFT(0)) = 1.0（O1-b 裁决；T7 复核修正）。

    // 512 点实 FFT 的 canonical 布局（rack::dsp::RealFFT）:
    //   out[0] = Re F(0), out[1] = Re F(B/2), out[2k] = Re F(k), out[2k+1] = Im F(k)
    inline float reAt(const std::vector<float>& out, int idx)
    {
        if (idx == 0)     return out[0];
        if (idx == B / 2) return out[1];
        return out[2 * idx];
    }

    inline int symIndex(int m) { return (m <= B / 2) ? m : (B - m); }

    // canonical 布局的虚部：k=1..B/2−1 → out[2k+1]；DC/Nyquist 虚部恒 0。
    // 实输入 FFT 的共轭对称：Im(Y[B−m]) = −Im(Y[m]) ⇒ tail 用 −imAt(B−m)。
    inline float imAt(const std::vector<float>& out, int idx)
    {
        if (idx <= 0 || idx >= B / 2) return 0.0f;
        return out[2 * idx + 1];
    }
}

Cepstrum::Cepstrum() = default;

Cepstrum::~Cepstrum() = default;

void Cepstrum::prepare(double sampleRate, int fftSize)
{
    sampleRate_ = sampleRate;
    if (!isValidFftSize(fftSize))
        fftSize = kDefaultFFTSize;
    // O1: 倒谱变换固定 B=512 点（与父 pfft~ FFT size 无关）⇒ 单一 pffft plan。
    fftB_.reset(new rack::dsp::RealFFT(B));
    specIn_.assign(B, 0.0f);
    fftOut_.assign(B, 0.0f);
    r_.assign(B, 0.0f);
    y_.assign(B, 0.0f);
    hist_.assign(2 * B, 0.0f);
    env_.assign(kMaxBins, 1.0f);
    setFftSize(fftSize);
    reset();
}

void Cepstrum::setFftSize(int fftSize)
{
    if (!isValidFftSize(fftSize))
        fftSize = kDefaultFFTSize;
    fftSize_ = fftSize;
    numBins_ = numBinsForFftSize(fftSize);
    blocks_  = cepBlocksForFftSize(fftSize);
}

void Cepstrum::reset()
{
    std::fill(specIn_.begin(), specIn_.end(), 0.0f);
    std::fill(fftOut_.begin(), fftOut_.end(), 0.0f);
    std::fill(r_.begin(), r_.end(), 0.0f);
    std::fill(y_.begin(), y_.end(), 0.0f);
    std::fill(hist_.begin(), hist_.end(), 0.0f);
    std::fill(env_.begin(), env_.end(), 1.0f);
    detail_ = 0.95f;
    framePeak_ = 0.0f;
    floor_ = 1e-10f;
}

// 帧头：detail、当前帧峰值（不含 Nyquist）、D5 相对底。
void Cepstrum::beginFrame(const float* harmRaw)
{
    float peak = 0.0f;
    for (int k = 0; k < numBins_ - 1; ++k) {
        const float h = harmRaw[k];
        if (h > peak)
            peak = h;
    }
    framePeak_ = peak;
    // D5: floor = max(1e-10, 1e-5 * framePeak)（与 golden 逐字同式）
    floor_ = std::max(kEps, 1e-5f * framePeak_);
}

void Cepstrum::buildLogBlock(const float* harmRaw, int block, float* dst)
{
    const int n0 = block * B;
    for (int m = 0; m < B; ++m) {
        const float h = harmRaw[n0 + m];
        const float hf = (h > floor_) ? h : floor_;
        dst[m] = std::log(hf + kEps);
    }
}

// x = specIn_（实）→ r_ = (1/B)·Re(FFT_B(x))[min(m,B−m)] = Re(IFFT_B(x))[m]
void Cepstrum::xToR()
{
    fftB_->rfft(specIn_.data(), fftOut_.data());
    const float invB = 1.0f / (float)B;
    for (int m = 0; m < B; ++m)
        r_[m] = reAt(fftOut_, symIndex(m)) * invB;
}

// y_[m] = ((binBase + m) < A) ? r_[m] : 0（lifter；比较对象是帧内 bin 索引）
void Cepstrum::makeY(float A, int binBase)
{
    for (int m = 0; m < B; ++m)
        y_[m] = ((float)(binBase + m) < A) ? r_[m] : 0.0f;
}

// envOut[k] 由 Y = FFT_B(y)（标准 forward，y 实）得到：
//   k = 0..B/2   : envOut[k] = exp(Re(Y[k]))
//   k = B/2+1..B-1: envOut[k] = exp(Im(Y[k]))
// ★ O1-c 真机保真（Lead 2026-11-04 裁决，由归档真机数据 + 模型复算确认）：
//   Max `fft~` 的 real 出口把频谱打包成 N/2+1 个有效样本（0..256 为实部），
//   其余 255 个流位置装的是**虚部**（dbtoa~ 后 = exp(Im Y[m])），不是 0。
//   共轭对称 ⇒ Im(Y[m]) = −Im(Y[B−m]) = −out[2(B−m)+1]。
//   detail=1 / detail=0 时 y 只有 y[0] 非零 ⇒ Im Y ≡ 0 ⇒ tail 精确 1.0（与实测一致）。
void Cepstrum::envFromY(float* envOut)
{
    fftB_->rfft(y_.data(), fftOut_.data());
    for (int k = 0; k <= B / 2; ++k)
        envOut[k] = std::exp(reAt(fftOut_, symIndex(k)));
    for (int k = B / 2 + 1; k < B; ++k)
        envOut[k] = std::exp(-imAt(fftOut_, B - k));   // Im(Y[k])，共轭对称取负
}

// ============================================================
// kStreamLatency（默认）：MSP 流语义 —— ifft~/fft~ 各延迟 1 个 512 块，
// 串联延迟 2 块。帧 n 的第 b 块 env 来自「两帧前的对应块」：
//   - b >= 2：源 = 本帧 block (b-2)；
//   - b <  2：源 = 上一帧 block (blocks_+b-2)（即上一帧末两块之一）；
//   - lifter mask 用帧内 bin 索引 binBase(b) = ((b-1) mod blocks_)·B。
// 4096/4 块时即 golden 式：block0←prev block2(mask 1536..⇒全 0⇒env=1)、
// block1←prev block3(mask 0..)、block2←本帧 block0(mask 512..)、
// block3←本帧 block1(mask 1024..⇒全 0⇒env=1)；Nyquist env=1。
// 调度：1 帧头 + 2 步/块 + 1 存历史 = 2·blocks+2 步（4096=10 ≤ 20）。
// ============================================================
void Cepstrum::runStreamStep(const float* harmRaw, int step)
{
    const int blocks = blocks_;
    const float A = 1.0f + (1.0f - detail_) * 0.25f * (float)(numBins_ - 1);
    const int saveStep = 1 + 2 * blocks;

    if (step == 0) {
        beginFrame(harmRaw);
        std::fill(env_.begin(), env_.begin() + (numBins_ - 1), 1.0f);
        env_[numBins_ - 1] = 1.0f;
        return;
    }
    if (step == saveStep) {
        // 保存本帧最后两块 log 幅度（含本帧 D5 floor）给下一帧 b=0/1 用
        buildLogBlock(harmRaw, blocks - 2, hist_.data());
        buildLogBlock(harmRaw, blocks - 1, hist_.data() + B);
        return;
    }
    const int b = (step - 1) / 2;
    if (b < 0 || b >= blocks)
        return;
    const int phase = (step - 1) % 2;
    if (phase == 0) {
        // 源块：b>=2 ⇒ 本帧 block(b-2)（从 harmRaw 建 log）；b<2 ⇒ 上一帧末两块
        if (b >= 2) {
            buildLogBlock(harmRaw, b - 2, specIn_.data());
        } else {
            std::copy(hist_.begin() + b * B, hist_.begin() + (b + 1) * B,
                      specIn_.begin());
        }
        xToR();
    } else {
        // b=0 的 mask binBase = (blocks-1)*B，A<=513 ⇒ 全零 ⇒ env=1（真机一致）
        const int maskBase = ((b - 1 + blocks) % blocks) * B;
        makeY(A, maskBase);
        envFromY(env_.data() + b * B);
    }
}

// ============================================================
// kSameFrame（负测试/回退用）：每帧各块独立，env 由同帧同块 log 幅度计算。
// 调度：1 帧头 + 2 步/块 = 2·blocks+1（4096=9 ≤ 20）。
// ============================================================
void Cepstrum::runSameFrameStep(const float* harmRaw, int step)
{
    const int blocks = blocks_;
    const float A = 1.0f + (1.0f - detail_) * 0.25f * (float)(numBins_ - 1);
    if (step == 0) {
        beginFrame(harmRaw);
        env_[numBins_ - 1] = 1.0f;
        return;
    }
    const int b = (step - 1) / 2;
    if (b < 0 || b >= blocks)
        return;
    const int phase = (step - 1) % 2;
    if (phase == 0) {
        buildLogBlock(harmRaw, b, specIn_.data());
        xToR();
    } else {
        makeY(A, b * B);   // 同帧同块：lifter 比较帧内 bin 索引 b*B+m
        envFromY(env_.data() + b * B);
    }
}

void Cepstrum::runFrameStep(int step, const float* harmRaw, float detail)
{
    if (step < 0 || step >= kNumFrameSteps)
        return;
    if (step == 0)
        detail_ = detail;
    // blocks<2（FFT 1024）时流延迟模型退化：用同帧模型（泛化选择，4096 不受影响）
    if (model_ == CepModel::kStreamLatency && blocks_ >= 2)
        runStreamStep(harmRaw, step);
    else
        runSameFrameStep(harmRaw, step);
}

} // namespace sdrack
