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

#include <cmath>
#include <algorithm>

namespace sdrack {

namespace {
    inline float clamp01(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }
    inline float smoothstep(float v) { v = clamp01(v); return v * v * (3.f - 2.f * v); }
    inline float dbtoa(float db) { return std::pow(10.0f, db / 20.0f); }
    // gen~ slide: 每 bin 一阶平滑（上升 rise, 下降 fall, 样本口径）
    inline float slide(float prev, float x, float rise, float fall) {
        float c = (x > prev) ? (1.0f / std::max(1.0f, rise))
                             : (1.0f / std::max(1.0f, fall));
        return prev + (x - prev) * c;
    }
}

void MaskGen::prepare(double sampleRate, int fftSize)
{
    sampleRate_ = sampleRate;
    states_.assign(kMaxBins, State{});
    setFftSize(fftSize);
    reset();
}

void MaskGen::setFftSize(int fftSize)
{
    if (!isValidFftSize(fftSize))
        fftSize = kDefaultFFTSize;
    fftSize_ = fftSize;
    magNormDenom_ = 0.5f * (float)fftSize_;
}

void MaskGen::reset()
{
    std::fill(states_.begin(), states_.end(), State{});
}

void MaskGen::processBin(float magHarmRaw, float envRaw, int binIdx,
                         const DspParams& p, float percMaskIn, float outMasks[9])
{
    State& st = states_[binIdx];

    // 幅值归一化
    float mag_harm = magHarmRaw / magNormDenom_;
    float env_main = envRaw / magNormDenom_;

    // 直接使用倒谱包络作为背景底噪的基准线
    float norm_mag = mag_harm / (std::max(env_main, 0.00001f) + 0.00001f);

    // Stage 1: 倒谱谐波去噪门
    float clean_conf = (norm_mag - p.gate) * p.focus;
    float v_gate = clamp01(clean_conf);
    // Δ3: deno_th == 0 → gate = 1 短路（在 smoothstep 之前）
    float denoise_gate_raw = (p.gate == 0.0f) ? 1.0f : smoothstep(v_gate);

    float denoise_gate_smooth = slide(st.gateSmooth, denoise_gate_raw,
                                      p.slideRise, p.slideFall);
    st.gateSmooth = denoise_gate_smooth;
    float mag_harmonic = mag_harm * denoise_gate_smooth;

    // 全局倾斜补偿
    float f_i = std::max((float)binIdx * (float)(sampleRate_ / (double)fftSize_), 1.0f);
    float tilt_comp_db = p.tilt * std::log2(f_i / 1000.0f);

    // ========================================================
    // Stage 2: 绝对幅值级联分拨（Δ4: 输入为 mag_env = slide(mag_harmonic)）
    // ========================================================
    float mag_env = slide(st.magEnv, mag_harmonic, p.slideRise, p.slideFall);
    st.magEnv = mag_env;
    float accum = 0.0f;
    float out_b[8];

    for (int b = 0; b < 7; ++b) {   // Band 1..7
        float t_db = p.threshold - (float)b * p.spacing + p.off[b];
        float t_mult = dbtoa(-(t_db + tilt_comp_db));
        float v = clamp01((mag_env * t_mult - 0.5f) * p.focus + 0.5f);
        float m = smoothstep(v);
        out_b[b] = std::max(m - accum, 0.0f);
        accum = accum + out_b[b];
    }
    // Band 8 (Zero-Threshold Catcher)
    out_b[7] = std::max(1.0f - accum, 0.0f);
    accum = accum + out_b[7];

    // 掩膜输出合成（26.08.13 无 per-band slide）
    for (int b = 0; b < 8; ++b)
        outMasks[b] = out_b[b] * denoise_gate_smooth;

    // Out 9: 纯粹的降噪拦截杂声
    outMasks[8] = 1.0f - denoise_gate_smooth;

    // ========================================================
    // ★26.09.12 修正（权威源: Spectral Dissector 26.09.12/patchs/fft2.maxpat
    //   obj-40; 规格 docs/13）: Band1..9 必须扣除 Perc。
    //   harm_mask = 1 − clamp(perc_mask, 0, 1)（"同一帧" 的 perc_mask）
    //   ⇒ Σ out1..9 = harm_mask, + perc_mask = 1（逐 bin）
    //   ⇒ Σ band1..9 + bandP = 原始输入（逐样本）
    //   只用当前帧已有掩膜, 不新增 FFT / 前视延迟（指南 §0 第 4 条）。
    // ========================================================
    const float harm_mask = 1.0f - clamp01(percMaskIn);
    for (int b = 0; b < 9; ++b)
        outMasks[b] *= harm_mask;
}

} // namespace sdrack
