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
// MaskGen.hpp — gen~[main] 等价实现（26.11.08; 对数梯子 + 锚定 + Stability）
// ------------------------------------------------------------
// 逐 bin 严格对齐 26.11.08 `patchers/fft2.maxpat` gen~ obj-40 codebox
// （tmp/audit26/fft2_261108_code.txt）:
//   归一化 /(N/2) → 倒谱去噪门（斜率固定 1.0；无 deno_th==0 短路；
//   cepstrum_on=0 ⇒ raw 恒 1）→ 门 slide（rise/fall 固定 1 ⇒ 恒等）
//   → 10ms 开关 ramp（switch_mix，逐 bin 步进）→ mag_harmonic
//   → 分带输入一阶平滑（40ms 起 / Stability(100..600ms) 落，状态在 envbuf 第 3 段）
//   → 帧头(bin 0)锚定跟随器（上一帧峰值 → 400ms 低通趋势 → 快起/慢落 → ~200ms 交叉淡化）
//   → 对数电平梯子 t_b = base − spacing·log2(b+0.5) + 6.0206 + off_b
//   → 频域膨胀（上一帧 split_sm 的 ±1 bin 最大值，双缓冲 parity）
//   → 级联 7 band + Band8 兜底 → ×denoise_gate×harm_mask / out9
// 状态布局（与 patcher 同构，按 kMaxBins 预分配，音频线程零分配）:
//   envbuf[3*numBins]: [0,n)=bufA, [n,2n)=bufB（split_sm 双缓冲）,
//                      [2n,3n)=每 bin 平滑状态
//   History: switch_mix=0 / anchor_mix=1 / anc_db=-120 / anc_lp=-120 /
//            anc_prev=-120 / pk_lin=0 / parity=0
// 能量守恒不变: Σout1..8 = denoise_gate·harm_mask, out9 = (1−denoise_gate)·harm_mask
//   ⇒ Σout1..9 = harm_mask, + perc_mask = 1（逐 bin）。
// 泛化（VCV 支持 1024/2048/4096/8192, hop=N/4）:
//   frame_hz = sr/hop, kmax = N/2, numBins = N/2+1, envbuf = 3*numBins。
// ============================================================
#pragma once
#include <vector>

#include "DspParams.hpp"

namespace sdrack {

class MaskGen
{
public:
    void prepare(double sampleRate, int fftSize = kDefaultFFTSize);
    void setFftSize(int fftSize);
    void reset();

    // magHarmRaw: HpssCore out1（原始量级）; envRaw: Cepstrum env（原始量级）
    // percMaskIn: 同一帧 HpssCore out2（打击掩膜）
    // 调用必须按 bin 递增顺序、每帧从 binIdx==0 开始（帧头动作在 bin 0）。
    void processBin(float magHarmRaw, float envRaw, int binIdx,
                    const DspParams& p, float percMaskIn, float outMasks[9]);

private:
    // bin 0 帧头：快照本帧参数 + 推进锚定/双缓冲 parity（严格照 codebox 顺序）
    void beginFrame(const DspParams& p);

    // ---- 帧级 History（gen~）----
    float switchMix_ = 0.0f;   // History switch_mix(0)
    float anchorMix_ = 1.0f;   // History anchor_mix(1)
    float ancDb_     = -120.0f;
    float ancLp_     = -120.0f;
    float ancPrev_   = -120.0f;
    float pkLin_     = 0.0f;   // 上一帧累积峰值（线性）
    int   parity_    = 0;      // History parity(0)

    // ---- 逐 bin 状态 / 双缓冲（envbuf 三段；按 kMaxBins 预分配）----
    std::vector<float> envbuf_;

    // ---- 本帧参数快照（gen~ 在 pfft~ 内按帧取 Param 常数）----
    float fGate_        = 0.0f;
    float fThreshold_   = 0.0f;
    float fSpacing_     = 0.0f;
    float fBandSharp_   = 0.0f;
    float fTilt_        = 0.0f;
    float fStabilityMs_ = 300.0f;
    float fOff_[7]      = {};
    bool  fAnchorOn_    = true;
    bool  fCepstrumOn_  = true;

    // ---- 本帧派生常数（prepare/setFftSize 或帧头更新）----
    float frameHz_    = 0.0f;   // sr / hop
    float switchStep_ = 0.0f;   // 1 / max(1, sr*0.01)（逐 bin 步进门开关 ramp）
    float smKUp_      = 0.0f;   // 40ms 起
    float smKDn_      = 0.0f;   // Stability 落
    float baseDb_     = 0.0f;   // mast_th + anchor_mix*anc_db
    float tDb_[7]     = {};     // 对数梯子阈值（本帧常数）

    double sampleRate_ = 44100.0;
    int   fftSize_     = kDefaultFFTSize;
    int   numBins_     = kNumBins;
    float magNormDenom_ = kMagNormDenom;
};

} // namespace sdrack
