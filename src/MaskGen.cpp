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
#include "MaskGen.hpp"

#include <algorithm>
#include <cmath>

namespace sdrack {

namespace {
    inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
    inline float clamp01(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }
    inline float smoothstep01(float v) { v = clamp01(v); return v * v * (3.f - 2.f * v); }
    inline float dbtoa(float db) { return std::pow(10.0f, db / 20.0f); }

    // 26.11.08 对数梯子常数表: log2(b+0.5), b = 1..7（patcher 硬编码十进制字面量）
    constexpr float kLadder[7] = {
        0.58496f, 1.32193f, 1.80735f, 2.16993f, 2.45943f, 2.70044f, 2.90689f
    };
}

void MaskGen::prepare(double sampleRate, int fftSize)
{
    sampleRate_ = sampleRate;
    switchStep_ = 1.0f / std::max(1.0f, (float)(sampleRate_ * 0.01));
    // 三段 envbuf（A/B 双缓冲 + 平滑状态）按最大 bin 数一次分配；音频线程零分配。
    envbuf_.assign(3 * (size_t)kMaxBins, 0.0f);
    setFftSize(fftSize);
    reset();
}

void MaskGen::setFftSize(int fftSize)
{
    if (!isValidFftSize(fftSize))
        fftSize = kDefaultFFTSize;
    fftSize_      = fftSize;
    numBins_      = numBinsForFftSize(fftSize_);
    magNormDenom_ = 0.5f * (float)fftSize_;
    // 26.11.08: frame_hz = samplerate / hop（4096 时 = sr/1024, 与 M4L 同式）
    frameHz_      = (float)(sampleRate_ / (double)hopForFftSize(fftSize_));
}

void MaskGen::reset()
{
    // gen~ History / Data 初值（不是全 0）：anchor_mix=1、anc_*=-120、switch_mix=0
    switchMix_ = 0.0f;
    anchorMix_ = 1.0f;
    ancDb_     = -120.0f;
    ancLp_     = -120.0f;
    ancPrev_   = -120.0f;
    pkLin_     = 0.0f;
    parity_    = 0;
    std::fill(envbuf_.begin(), envbuf_.end(), 0.0f);
}

// bin 0 帧头：快照本帧参数 + 锚定跟随器更新 + 对数梯子阈值 + parity 翻转。
// （严格对齐 gen~ obj-40 codebox 行序；平滑状态更新在锚定块之前，但二者无依赖。）
void MaskGen::beginFrame(const DspParams& p)
{
    // ---- 本帧参数快照（gen~ Param 在 pfft~ 帧内为常数）----
    fGate_        = p.gate;
    fThreshold_   = p.threshold;
    // gen~ Param 边界兜底（M4L spacing 契约 1..12 dB/倍谐波）。
    // 完整模块在模块层先钳位；Lite 直接把 cvModulate 结果写进 p.spacing，
    // 必须在共享引擎这里兜底，否则 Lite 在 Spacing<1 或 >12 时与 M4L、
    // 完整模块分叉（完整模块的输出不受影响：其钳位结果已落在区间内）。
    fSpacing_     = clampf(p.spacing, 1.0f, 12.0f);
    fBandSharp_   = p.bandSharp;
    fTilt_        = p.tilt;
    fStabilityMs_ = p.stabilityMs;
    for (int b = 0; b < 7; ++b)
        fOff_[b] = p.off[b];
    fAnchorOn_   = p.anchorOn;
    fCepstrumOn_ = p.cepstrumOn;

    // ---- 分带输入平滑系数（40ms 起 / Stability 落；本帧常数）----
    smKUp_ = 1.0f - std::exp(-1.0f / (frameHz_ * 0.040f));
    smKDn_ = 1.0f - std::exp(-1.0f / (frameHz_ * std::max(fStabilityMs_, 20.0f) * 0.001f));

    // ========================================================
    // 锚定：每帧开头（bin_idx==0）用「上一帧累积的峰值」更新
    //   旧实现用 bin_idx >= fft_size/2 判帧末 —— pfft~ 最后一个 bin 不一定
    //   到 2048，导致永不执行；26.11.08 改为帧头触发，与 bin 数无关。
    // ========================================================
    const float pk_db = 6.0206f * std::log2(std::max(pkLin_, 1e-9f));
    const bool  live  = pk_db > -75.0f;

    // 400 ms 低通 → 趋势（dB/s）；颤音这类周期起伏会被低通掉
    const float anc_lp_new =
        ancLp_ + (pk_db - ancLp_) * (1.0f / std::max(1.0f, 0.4f * frameHz_));
    const float trend = (anc_lp_new - ancPrev_) * frameHz_;
    const float tau_rel = clampf(5.0f * std::exp(-std::fabs(trend) / 1.0f), 0.2f, 5.0f);
    const float k_up = 1.0f - std::exp(-(1.0f / frameHz_) / 0.02f);
    const float k_dn = 1.0f - std::exp(-(1.0f / frameHz_) / tau_rel);
    const float follow = (pk_db > ancDb_)
        ? (ancDb_ + (pk_db - ancDb_) * k_up)
        : (ancDb_ + (pk_db - ancDb_) * k_dn);
    const float new_anc = (ancDb_ < -100.0f) ? pk_db : follow;

    // 锚定开/关交叉淡化（≈200ms），避免切换时梯子跳
    const float mix_step = 1.0f / std::max(1.0f, 0.2f * frameHz_);

    if (live)
        ancDb_ = new_anc;
    ancLp_   = anc_lp_new;
    ancPrev_ = anc_lp_new;
    anchorMix_ = clamp01(anchorMix_ + clampf((fAnchorOn_ ? 1.0f : 0.0f) - anchorMix_,
                                             -mix_step, mix_step));

    // 梯子顶端：anchor_on=0 ⇒ 绝对 mast_th；=1 ⇒ mast_th(trim) + 锚定值
    baseDb_ = fThreshold_ + anchorMix_ * ancDb_;
    for (int b = 0; b < 7; ++b)
        tDb_[b] = baseDb_ - fSpacing_ * kLadder[b] + 6.02060f + fOff_[b];

    // 双缓冲 parity 翻转（本帧写 cur、掩膜读 prev = 上一帧 split_sm）
    parity_ = 1 - parity_;
}

void MaskGen::processBin(float magHarmRaw, float envRaw, int binIdx,
                         const DspParams& p, float percMaskIn, float outMasks[9])
{
    if (binIdx == 0)
        beginFrame(p);

    const int numBins = numBins_;
    const int kmax    = fftSize_ / 2;   // = numBins - 1

    // ========================================================
    // 幅值归一化
    // ========================================================
    const float mag_harm = magHarmRaw / magNormDenom_;
    const float env_main = envRaw / magNormDenom_;

    // ========================================================
    // Stage 1: 倒谱谐波去噪门（斜率固定 1.0；deno_th==0 短路已删除）
    // ========================================================
    const float norm_mag   = mag_harm / (std::max(env_main, 0.00001f) + 0.00001f);
    const float clean_conf = norm_mag - fGate_;
    const float v_gate     = clamp01(clean_conf);
    // 总开关：cepstrum_on = 0 时门恒开（deno_th 不参与）。
    const float denoise_gate_raw = fCepstrumOn_ ? smoothstep01(v_gate) : 1.0f;

    // 门的频域平滑：rise/fall 固定 1 ⇒ slide 恒等（gen~ slide(x,1,1) ≡ x）。
    // 26.11.08 起 Rise/Fall 无 UI，gen~ Param 恒为 1。
    const float denoise_gate_smooth = denoise_gate_raw;

    // 开关交叉淡化：10 ms 线性 ramp（逐 bin 步进；gen~ 每个 bin 一步）
    const float sw_target = fCepstrumOn_ ? 1.0f : 0.0f;
    const float sw_delta  = clampf(sw_target - switchMix_, -switchStep_, switchStep_);
    switchMix_ = clamp01(switchMix_ + sw_delta);
    const float denoise_gate = 1.0f + switchMix_ * (denoise_gate_smooth - 1.0f);

    const float mag_harmonic = mag_harm * denoise_gate;

    // 本帧峰值累积（M4L: pk_lin = is_first ? mag_harm : max(pk_lin, mag_harm)；
    // 用未过门的 mag_harm；上一帧峰值在 beginFrame 里已消费）
    if (binIdx == 0)
        pkLin_ = mag_harm;
    else
        pkLin_ = std::max(pkLin_, mag_harm);

    // ========================================================
    // 分带输入的时间平滑（40 ms 起 / Stability 落；状态在 envbuf 第 3 段）
    //   只影响掩膜计算，不碰音频路径。
    // ========================================================
    const int smoothBase = 2 * numBins;
    float sm_prev = envbuf_[smoothBase + binIdx];
    if (sm_prev <= 0.0f)
        sm_prev = mag_harmonic;   // 首帧直接对齐，避免起音塌陷
    const float sm_k = (mag_harmonic > sm_prev) ? smKUp_ : smKDn_;
    const float split_sm = sm_prev + (mag_harmonic - sm_prev) * sm_k;
    envbuf_[smoothBase + binIdx] = split_sm;

    // ========================================================
    // 频域膨胀（±1 bin 固定）：用上一帧的 split_sm 取两侧样本
    // ========================================================
    const int curBase  = parity_ * numBins;
    const int prevBase = numBins - curBase;
    envbuf_[curBase + binIdx] = split_sm;

    const int km1 = std::max(binIdx - 1, 0);
    const int kp1 = std::min(binIdx + 1, kmax);
    float mag_env = envbuf_[prevBase + binIdx];
    mag_env = std::max(mag_env, envbuf_[prevBase + km1]);
    mag_env = std::max(mag_env, envbuf_[prevBase + kp1]);

    // ========================================================
    // 全局倾斜补偿
    // ========================================================
    const float f_i = std::max((float)binIdx * (float)(sampleRate_ / (double)fftSize_), 1.0f);
    const float tilt_comp_db = fTilt_ * std::log2(f_i / 1000.0f);

    // ========================================================
    // Stage 2: 对数电平梯子（band b ≈ 第 b 次谐波）
    //   t_b = base − spacing·log2(b+0.5) + 6.0206 + off_b
    // → 级联分拨 Band1..7 + Band8 兜底
    // ========================================================
    float accum = 0.0f;
    float out_b[8];
    for (int b = 0; b < 7; ++b) {
        const float t_mult = dbtoa(-(tDb_[b] + tilt_comp_db));
        const float v = clamp01((mag_env * t_mult - 0.5f) * fBandSharp_ + 0.5f);
        const float m = smoothstep01(v);
        out_b[b] = std::max(m - accum, 0.0f);
        accum = accum + out_b[b];
    }
    // Band 8 (Zero-Threshold Catcher)
    out_b[7] = std::max(1.0f - accum, 0.0f);
    accum = accum + out_b[7];

    // ========================================================
    // === Perc 扣除 ===
    //   harm_mask = 1 − clamp(perc_mask, 0, 1)（同一帧掩膜）
    //   ⇒ Σ out1..9 = harm_mask, + perc_mask = 1（逐 bin）
    // ========================================================
    const float harm_mask = 1.0f - clamp01(percMaskIn);

    // === 掩膜输出合成（1-8 只保留剩余信号）===
    for (int b = 0; b < 8; ++b)
        outMasks[b] = out_b[b] * denoise_gate * harm_mask;

    // Out 9 拾取：降噪拦截的残余（同样已扣除 Perc；Cepstrum 关稳态精确 0）
    outMasks[8] = (1.0f - denoise_gate) * harm_mask;
}

} // namespace sdrack
