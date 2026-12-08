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
// DspParams.hpp — DSP 常量与参数（26.11.08 M4L 对齐）
// ------------------------------------------------------------
// 常量与 reference/Params.h 一致（docs/00 §9 / §7）:
//   STFT 4096 / hop 1024 / 4x overlap / bins 2049
//   gen~ 内部归一化分母 = fft_size*0.5 = 2048
//   p cepstrum 谱帧尺寸 spesize = fftinfo~ 出口1 = N/2 = 2048
//   （2026-11-04 Lead 裁决：Max 9 参考页 outlet1 = 一半 FFT，非 N/2+1；
//     A = 1+(1-detail)*0.25*spesize ⇒ detail=0.95 时 A=26.6）
// 参数: M4L 26.11.08 运行时默认（prams.maxpat parameter_initial）:
//   blur 0.05 / perc 1.5 / gate(deno_th) 1.75 / threshold(mast_th) −3 /
//   spacing 6.0 / bandSharp 6.0 / stability(sm_rel) 300ms / tilt 0 /
//   detail 0.95 / cepstrumOn true / anchorOn(Relative) true /
//   off1..7 0（M4L 对数梯子阈值偏移）/ 扩展 off8..10 0（B8/Noise/Perc 输出 trim）/
//   dry（golden 0; 模块默认 1, 用户定稿）/ bandOn 全开。
//   Rise/Fall 26.11.08 起无 UI、DSP 固定 rise_samp=fall_samp=1（本文件常量）。
// 26.11.08 相对 2026-11-02 的 DSP 变化:
//   门斜率固定 1.0（focus 不再参与）、去掉 deno_th==0 短路、10ms 开关 ramp、
//   分带输入 40ms/Stability 一阶平滑、帧头锚定跟随器、对数梯子、
//   频域膨胀 ±1bin（上一帧 split_sm 双缓冲）、Cepstrum O1 512 点分块流（流延迟模型）。
// ============================================================
#pragma once
#include <cmath>

namespace sdrack {

// ---------- STFT 配置 ----------
// 默认 4096 / hop 1024 / 4x overlap（黄金口径）。
// 右键菜单可切换 FFT window size（1024/2048/4096/8192, 均 4x overlap,
// 切换即重置分析状态）；默认值 4096 下与 M4L 26.11.08 逐 bin 一致。
constexpr int   kFFTSize      = 4096;                 // 默认 FFT size（黄金口径）
constexpr int   kHop          = kFFTSize / 4;        // 1024 (4x overlap)
constexpr int   kOverlap      = 4;
constexpr int   kNumBins      = kFFTSize / 2 + 1;    // 2049 (单边谱, 含 Nyquist)
constexpr float kMagNormDenom = 0.5f * (float)kFFTSize;  // 2048 (mag_main = mag_raw / 2048)
// p cepstrum 谱帧尺寸 M（fftinfo~ 出口 1 = 一半 FFT = 2048; 2026-11-04 Lead 裁决）。
// 旧值 kNumBins=2049 是 U1 时代的误读；泛化口径 M = fftSize/2。
constexpr float kSpesize      = 0.5f * (float)kFFTSize;  // 2048

// ---------- O1 定稿（2026-11-04 Lead 真机探针）：p cepstrum 的裸 ifft~/fft~
// 在 pfft~ 子 patch 内按 Max 默认 DSP 向量块 512 点执行 ⇒ 倒谱域是 512 点
// **分块流**，不是整帧 N 点。每帧分块数 = M/512（4096 → 4 块）。
// 详见 Cepstrum.hpp / docs/18；与 golden reference/Cepstrum.cpp 逐字同式。
constexpr int kCepBlock = 512;   // B: 倒谱块变换长度（固定，与 FFT size 无关）

// ---------- 26.11.08: 频域膨胀/门 slide 的 rise/fall 固定值 ----------
// gen~ Param rise_samp/fall_samp 已无 UI 写入（prams 不再发 r rise/r fall），
// 恒为兜底默认 1: 门 slide(x,1,1) ≡ x；分带膨胀 = 上一帧 split_sm 的 ±1 bin。
constexpr float kRiseSamp = 1.0f;
constexpr float kFallSamp = 1.0f;

// ---------- 输出端配置（P2 尾声, reference/Params.h）----------
constexpr int   kNumBands     = 10;          // Band1..8 + Band9(噪声) + Band10(打击)
constexpr double kGateFadeMs  = 100.0;       // output_gate 淡入淡出时长 (ms)
constexpr int   kDryDelay     = kFFTSize - 1; // Dry 的内容延迟口径（2026-09-13 用户批准:
                                             // 与 band 通路对齐; 2026-11-02 起 Dry 由
                                             // 与 band 同源的 2N fifo 产生, 此常量只作文档/
                                             // 测试口径, docs/15 + docs/17）
// ---------- P5.1 增量（D9/D10）----------
constexpr int   kNumCv        = 8;           // Threshold/Spacing/BandSharp/Gate/Blur/Perc/Detail/Tilt

// ---------- D5-A 逐样本摊分 ----------
// 一帧 = 若干"子任务"; process() 每次只推进一个子任务。
// bin 切片: 每调用最多处理 kBinSlice 个 bin 的幅值/相位提取、HPSS、MaskGen。
constexpr int kBinSlice     = 256;
constexpr int kCepSlice     = 512;

// ---------- 运行时可选 FFT size（2026-08-19 用户指示）----------
// 全部为 32 的倍数（rack::dsp::RealFFT / pffft 约束.md §4.2）且
// 为 2 的幂 ⇒ 环形缓冲掩码 / 1/N 缩放与 4096 黄金路径同型。
constexpr int kDefaultFFTSize = kFFTSize;
constexpr int kMinFFTSize     = 1024;
constexpr int kMaxFFTSize     = 8192;
constexpr int kNumFftSizes    = 4;
constexpr int kFftSizes[kNumFftSizes] = {1024, 2048, 4096, 8192};
constexpr int kMaxBins        = kMaxFFTSize / 2 + 1;                 // 4097
constexpr int kMaxBinSlices   = (kMaxBins + kBinSlice - 1) / kBinSlice;  // 17
constexpr int kMaxCepSlices   = kMaxFFTSize / kCepSlice;             // 16（legacy 名, O1 后未用）
constexpr int kMaxHop         = kMaxFFTSize / 4;                     // 2048
constexpr int kSynthFrameSteps = 4;                                  // Synth::kNumSteps

constexpr bool isValidFftSize(int n) {
    return n == 1024 || n == 2048 || n == 4096 || n == 8192;
}
constexpr int fftSizeIndex(int n) {
    return (n == 1024) ? 0 : (n == 2048) ? 1 : (n == 4096) ? 2 : 3;
}
constexpr int hopForFftSize(int n)              { return n / 4; }
constexpr int numBinsForFftSize(int n)          { return n / 2 + 1; }
constexpr int binSlicesForFftSize(int n)        { return (numBinsForFftSize(n) + kBinSlice - 1) / kBinSlice; }
constexpr int cepSlicesForFftSize(int n)        { return n / kCepSlice; }
constexpr int analysisStepsForFftSize(int n)    { return 2 + 2 + binSlicesForFftSize(n); }
constexpr int cepBlocksForFftSize(int n)        { return (n / 2) / kCepBlock; }
constexpr int cepstrumStepsForFftSize(int n)    { return 5 * cepBlocksForFftSize(n); }  // 每块 5 子任务
constexpr int kMaxCepBlocks   = cepBlocksForFftSize(kMaxFFTSize);    // 8
constexpr int frameStepsForFftSize(int n) {
    return analysisStepsForFftSize(n)
         + binSlicesForFftSize(n)                // HpssCore
         + cepstrumStepsForFftSize(n)
         + binSlicesForFftSize(n)                // MaskGen（26.11.08: 帧头锚定在 bin0 内, 不新增子任务）
         + kNumBands * kSynthFrameSteps
         + 1;                                    // pull
}
constexpr int scheduleLatencyForFftSize(int n) { return frameStepsForFftSize(n) - 1; }
constexpr int kMaxFrameSteps      = frameStepsForFftSize(kMaxFFTSize);       // 136
constexpr int kMaxScheduleLatency = scheduleLatencyForFftSize(kMaxFFTSize);  // 135

constexpr int kNumBinSlices = (kNumBins + kBinSlice - 1) / kBinSlice;  // 9
// 倒谱 lifter 切片: 每调用最多处理 kCepSlice 个倒谱点。
constexpr int kNumCepSlices = kFFTSize / kCepSlice;                    // 8

// ---------- 参数集（算法直接消费） ----------
// M4L 26.11.08 运行时默认（prams.maxpat parameter_initial / 各 CHANGELOG）。
// 26.11.08 参数集变化: focus → bandSharp（门的斜率固定 1.0）;
//   Rise → Stability（sm_rel 100..600ms, 无 CV）; Fall → Unused Fall (legacy);
//   新增 anchorOn（Relative/AutoAnchor, 默认开）。
// P5.1 增量（D9/D10）: bandGain[10] 默认 1.0; cvAtt[8] 默认 0（CV 不生效）。
struct DspParams {
    // gen~[hpss]
    float blur = 0.05f;   // hpss_coeff, UI 显示名 Blur,  0.001..0.5
    float perc = 1.5f;    // perc_focus, UI 显示名 Perc,  1..10
    // gen~[main]
    float gate      = 1.75f;  // deno_th, Gate, 0..3（26.11.08 默认 1.75; 无 ==0 短路）
    float threshold = -3.0f;  // mast_th, Threshold, dB（Relative 开时是梯子 trim）
    float spacing   = 6.0f;   // Spacing, dB/倍谐波（gen 钳 1..12）
    float bandSharp = 6.0f;   // Band Sharp, 1..10（gen Param band_sharp 1..20）
    float stabilityMs = 300.0f; // Stability, sm_rel 100..600 ms（起音固定 40ms）
    float tilt      = 0.0f;   // Tilt, dB（−6..6）
    // 26.11.08 M4L: off[0..6] = Band1..7 对数梯子阈值 offset（dB；MaskGen 消费，
    //   Band8 是兜底、无阈值）。2.7.0 VCV 扩展: off[7..9] = Band8 / Band9(Noise) /
    //   Band10(Perc) 输出电平 trim（dB, −24..+24, 默认 0），由 DspEngine 在
    //   OutputGate × bandGain 之后应用；M4L gen~ 无此参数，默认 0 dB ⇒ 逐位不变。
    float off[10]   = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                       0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    // p cepstrum
    float detail = 0.95f;     // Detail, 0..1（26.11.08 默认 0.95, 512 点块流 lifter）
    // 26.11.08: Cepstrum 总开关（默认开）。关时倒谱门恒开（deno_th 不参与），
    // Band9/Residual 稳态精确 0；开关切换经 10ms switch ramp（逐 bin 步进）。
    bool cepstrumOn = true;
    // HPSS/打击分离总开关（默认开 = 与 M4L 26.11.08 默认逐位一致）。
    // 关时旁路谐波/打击分离: 谐波路径 = 本帧原始幅值（不做 hist mix）、
    // 打击掩膜 = 0（Band10 静音, Band1..9 = 全谱）；切换经逐 bin ~10ms 平滑。
    // 2.6.0: Lite 模块 HPSS 开关; 2.8.0 起完整模块面板 **PERC** 按钮同语义
    // （PARAM_PERC_ON）。该语义是 VCV 扩展, M4L 无此开关。
    bool hpssOn = true;
    // 26.11.08: 分层锚定（Relative/AutoAnchor, 默认开）。开时梯子顶端 =
    // mast_th(trim) + 锚定值；关时退回绝对 mast_th。
    // 2.8.0: 完整模块面板取消 REL 按钮 ⇒ 固定 true（参数槽仅兼容旧 patch）。
    bool anchorOn = true;
    // 主设备层（output_gate / dry, docs/00 §2/§7）
    float dry = 0.0f;         // Dry 增益, 0/1（golden 默认关; 模块默认开）
    bool bandOn[kNumBands];   // 各 band 开关（默认全开）
    // P5.1 增量（D9/D10）:
    //   bandGain: per-band 音量, 0..1.5 默认 1.0, 作用于 OutputGate 之后
    //   （D9; Dry 不加）。cvAtt: 双极 attenuator −1..1, 默认 0（D10）;
    //   CV 语义 param = clamp(旋钮 + cv×att×range/20) 在模块层计算
    //   （plugin.cpp cvModulate），此处仅存 attenuator 值。
    float bandGain[kNumBands];
    float cvAtt[kNumCv];      // Threshold/Spacing/BandSharp/Gate/Blur/Perc/Detail/Tilt
    DspParams() {
        for (int b = 0; b < kNumBands; ++b) {
            bandOn[b] = true;
            bandGain[b] = 1.0f;
        }
        for (int c = 0; c < kNumCv; ++c)
            cvAtt[c] = 0.0f;
    }
};

// ---------- P5.1 (D10) CV 语义 ----------
// param = clamp(旋钮值 + cvVoltage × att × range/20, min, max)
//   range = UI 范围（min..max）⇒ CV ±10V 在旋钮位于中位时恰好
//   扫到参数极值。非有限 CV（NaN/Inf）按 0 处理（防 NaN 传播,
//   文档化偏差 —— Rack 正常端口不会输出非有限电压）。
// 默认路径逐位回归: att=0 时 v = knob + 0.0f = knob（IEEE 精确）,
//   clamp 界内为恒等 ⇒ 与 P3 的直读逐位一致。
inline float cvModulate(float knob, float cvVoltage, float att, float min, float max)
{
    if (!std::isfinite(cvVoltage))
        cvVoltage = 0.0f;
    float range = max - min;
    float v = knob + cvVoltage * att * range / 20.0f;
    return std::fmax(std::fmin(v, max), min);
}

} // namespace sdrack
