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
// P3: 26.08.13 DSP 核心移植完成（P2, docs/04/05/06）后的模块接线:
//   22 输出口（Dry/B1..B10 × L/R, 约束.md §5.1）、20 DSP 参数（17 个 M4L +
//   VCV 扩展 B8/Noise/Perc 输出 trim ×3）+ Cepstrum 总开关 + Dry 开关
//   + 10 band 开关 + 10 band gain + 8 CV attenuator、每频带活动灯。
//   2026-11-02 起加 Cepstrum 默认关 / Detail 端点 / Dry 重建。
//   2.8.0: 面板 REL 按钮取消（Relative 固定开）、CEP 标签改 NOISE、
//   原 REL 位置改 PERC 分离总开关（VCV 扩展, 默认开；与 Lite HPSS 开关同义）。
// D5-A 逐样本摊分调度: 每 sample 推 1 样本进 Analysis，帧工作切成
// 92 个子任务摊分到多次 process()（src/Analysis.hpp / DspEngine.hpp）;
// 模块输出流 = golden 输出流整体延迟 91 样本（docs/06 §1.2）。
// 信号 ↔ 电压 1:1 映射（Rack ±5V 音频惯例可直接接）。
#include "plugin.hpp"
#include "DspEngine.hpp"
#include "panel.hpp"

#include <algorithm>
#include <cmath>


Plugin* pluginInstance;

// 右声道 breakout 扩展器（Spectral Dissector R）模型指针。
// 定义在本文件尾部；主模块 process() 仅用其做“右扩展器输入钩子”
// （无扩展器/未连线时行为与 2.0.0 完全一致）。
extern Model* modelSpectralDissectorR;


struct SpectralDissectorModule : Module {
	enum ParamIds {
		PARAM_BLUR,
		PARAM_PERC,
		PARAM_GATE,
		PARAM_THRESHOLD,
		PARAM_SPACING,
		PARAM_FOCUS,
		PARAM_TILT,
		PARAM_RISE_MS,
		PARAM_FALL_MS,
		PARAM_DETAIL,
		PARAM_OFF1,
		PARAM_OFF2,
		PARAM_OFF3,
		PARAM_OFF4,
		PARAM_OFF5,
		PARAM_OFF6,
		PARAM_OFF7,
		PARAM_DRY,          // Dry 开关 0/1（默认 1, 2026-08-18 R2 用户定稿）
		PARAM_BAND1,        // Band 1..10 开关 0/1（默认全开）
		PARAM_BAND2,
		PARAM_BAND3,
		PARAM_BAND4,
		PARAM_BAND5,
		PARAM_BAND6,
		PARAM_BAND7,
		PARAM_BAND8,
		PARAM_BAND9,
		PARAM_BAND10,
		// P5.1 (D9): per-band 音量推子 0..1.5 默认 1.0（Dry 不加）
		PARAM_GAIN1,
		PARAM_GAIN2,
		PARAM_GAIN3,
		PARAM_GAIN4,
		PARAM_GAIN5,
		PARAM_GAIN6,
		PARAM_GAIN7,
		PARAM_GAIN8,
		PARAM_GAIN9,
		PARAM_GAIN10,
		// P5.1 (D10): 双极 attenuator −1..1 默认 0
		// （2026-08-18 R2: TILT 补 CV attenuator ⇒ 8 个）
		PARAM_CVATT_THRESHOLD,
		PARAM_CVATT_SPACING,
		PARAM_CVATT_FOCUS,
		PARAM_CVATT_GATE,
		PARAM_CVATT_BLUR,
		PARAM_CVATT_PERC,
		PARAM_CVATT_DETAIL,
		PARAM_CVATT_TILT,
		// 2026-11-02 M4L: Cepstrum 总开关（0/1）。
		// ★ 必须追加在枚举末尾：Rack 按参数索引存档，插在中间会让旧
		//   patch 的 Dry/band/gain/CV 参数错位。
		PARAM_CEPSTRUM,
		// 26.11.08 M4L: Relative / AutoAnchor 开关（0/1，默认开）。
		// ★ 同样追加在枚举末尾（M4L 是第 41 个 Live 参数，旧 40 个索引不变）。
		// 2.8.0: 面板 REL 按钮取消 —— Relative **固定开**（process 恒写
		// anchorOn=true）；本槽位只为旧 patch 索引兼容保留（值统一归 1）。
		PARAM_ANCHOR,
		// 2.7.0: Band8/Noise(Band9)/Perc(Band10) 输出电平 offset（VCV 扩展：
		// M4L gen~ 只有 off1..7 梯子阈值偏移；这里定义为 OutputGate × bandGain
		// 之后的输出电平 trim，范围 −24..+24 dB、默认 0 dB ⇒ 逐位不变）。
		// ★ 追加在末尾保持旧 patch 参数索引不变。
		PARAM_OFF8,
		PARAM_OFF9,
		PARAM_OFF10,
		// 2.8.0: Perc 分离总开关（原面板 REL 按钮位置；VCV 扩展，与 Lite 的
		// HPSS 开关同语义: 关 = 不做打击分离，Band10 静音、打击能量留在
		// Band1–9）。★ 追加在末尾保持旧 patch 参数索引不变（旧 0..50 不变）。
		PARAM_PERC_ON,
		NUM_PARAMS
	};
	enum InputIds {
		// D19 (2026-08-17 用户定稿): 音频输入 = 1 个 poly 口
		// （ch0=L, ch1=R; mono/单通道时 R=L, 约束.md §5.5 语义保留）
		INPUT_AUDIO,
		// P5.1 (D10): CV 输入（±10V, 各带双极 attenuator）
		// （2026-08-18 R2: TILT 补 CV 输入 ⇒ 8 个）
		INPUT_CV_THRESHOLD,
		INPUT_CV_SPACING,
		INPUT_CV_FOCUS,
		INPUT_CV_GATE,
		INPUT_CV_BLUR,
		INPUT_CV_PERC,
		INPUT_CV_DETAIL,
		INPUT_CV_TILT,
		NUM_INPUTS
	};
	enum OutputIds {
		// D19: 22 个 mono 口 → 11 个 poly 口（每口 2ch = L/R）。
		// Rack 2 poly 线单根上限 16ch, 22 通道装不进单口; 每 band 1 口
		// 与原版 22 声道一一对应（ch0=L, ch1=R; 端口序 Dry=ch1,2 /
		// BandN=ch(2N+1),(2N+2) 语义不变）。
		OUTPUT_DRY,
		OUTPUT_B1,
		OUTPUT_B2,
		OUTPUT_B3,
		OUTPUT_B4,
		OUTPUT_B5,
		OUTPUT_B6,
		OUTPUT_B7,
		OUTPUT_B8,
		OUTPUT_B9,
		OUTPUT_B10,
		// D20 (2026-08-17 用户定稿): MIX 口 = 各 band 推子后（OutputGate
		// × bandGain 之后）全 band 求和, poly 2ch L/R; Dry 不含（D9）;
		// odd/even 开关经用户斟酌后不要。
		OUTPUT_MIX,
		NUM_OUTPUTS
	};
	enum LightIds {
		LIGHT_BAND1,
		LIGHT_BAND2,
		LIGHT_BAND3,
		LIGHT_BAND4,
		LIGHT_BAND5,
		LIGHT_BAND6,
		LIGHT_BAND7,
		LIGHT_BAND8,
		LIGHT_BAND9,
		LIGHT_BAND10,
		NUM_LIGHTS
	};

	// band b(0..9 → Band1..10) 的输出口 id（D19: 每 band 1 个 poly 口）
	static int bandOutput(int b) { return OUTPUT_B1 + b; }

	sdrack::DspEngine engine;
	float lightEnv_[10] = {};   // 每频带活动灯峰值包络（音频线程内推进）
	float lastSampleRate_ = 44100.0f;
	// 2026-08-21: 右扩展器接管 R 输出时的供数缓冲。右扩展器连接后,
	// 主模块 11 个 Dry/Band 输出口只输出 ch0(L); R 声道写入这些字段, 由
	// SpectralDissectorR 在同一样本内读取（主模块先处理, 扩展器后读）。
	// 未连接扩展器时字段不使用, 主模块输出保持 2ch L/R（原行为）。
	// 2.9.0: 恢复 Mix R 供数（用户要求"EXP 的 Mix 加回来"; 2.6.0 曾删除）。
	float expanderDryR_ = 0.0f;
	float expanderBandR_[10] = {};
	float expanderMixR_ = 0.0f;
	// P5.2 (D11): 分析仪显示刻度（右键菜单切换; 默认对数 dB, 参照
	// scope.maxpat spectroscope~ 观感）。纯显示层状态。
	bool spectrumLogScale_ = true;
	// 2026-08-19 用户指示: 分析仪图例 chip 点击只切换该 band 的显示层
	// 可见性（仅图像开关），不再写 PARAM_BAND*，音频通路保持全开。
	bool spectrumBandVisible_[10] = {true, true, true, true, true,
	                                 true, true, true, true, true};
	// 2026-08-18 用户指示: 深浅主题改为每模块独立设置,
	// 不再切换 Rack 全局 preferDarkPanels（原生模块不受影响）。
	bool panelDark_ = true;
	// 2026-08-19 用户指示: FFT window size 入右键菜单。
	// 模块保存用户选择（随 patch 持久化）; engine.requestFftSize() 把
	// 请求交给音频线程下一采样无分配切换（pffft plan 已在 prepare 预分配）。
	int fftSize_ = sdrack::kDefaultFFTSize;
	// 2026-12-09 发布收口: Initialize/ResetEvent 只置标志，由音频线程在下一
	// 样本执行无分配复位（旧实现直接在 UI 线程 prepare()，会在 Engine 独占锁
	// 内重建 45 个 pffft plan/重分配 ~6 MiB，约 0.64 ms）。Rack 保证
	// resetModule 与 process 串行，因此该标志无需额外同步语义上的队列。
	std::atomic<bool> resetRequested_{false};

	SpectralDissectorModule() {
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
		panelDark_ = settings::preferDarkPanels;
		sdpanel::setModuleDark(this, panelDark_);
		// D19: 音频输入 poly 2ch（L/R）; mono 时 R=L 在 process 兜底
		configInput(INPUT_AUDIO, "Audio (L/R poly)");
		// 输出口 = 原版 22 声道映射（约束.md §5.1, D19 poly 化）:
		//   Dry=ch1,2; Band N=ch(2N+1),(2N+2)  N=1..10（Band9=噪声, Band10=打击）
		configOutput(OUTPUT_DRY, "Dry (L/R poly)");
		configOutput(OUTPUT_MIX, "Mix (all bands, post-fader, L/R poly)");
		const char* bandName[10] = {"Band 1", "Band 2", "Band 3", "Band 4", "Band 5",
		                            "Band 6", "Band 7", "Band 8", "Band 9 (Noise)", "Band 10 (Perc)"};
		for (int b = 0; b < 10; ++b)
			configOutput(bandOutput(b), std::string(bandName[b]) + " (L/R poly)");
		// 参数表 = M4L 26.11.08 运行时默认（prams parameter_initial; docs/00 §7 / docs/17）
		// 槽位索引保持 2026-11-02 不变（旧 patch 存档兼容），仅改语义/名称/默认：
		//   PARAM_FOCUS  槽 → Band Sharp（1..10, 默认 6；门斜率已固定 1.0）
		//   PARAM_RISE_MS 槽 → Stability（100..600 ms, 默认 300；无 CV）
		//   PARAM_FALL_MS 槽 → Unused Fall (legacy)（默认 1, 不参与 DSP, 面板隐藏）
		//   PARAM_OFF8..10 → 2.7.0 VCV 扩展: Band8 / Band9(Noise) / Band10(Perc)
		//                    输出电平 trim（−24..+24 dB, 默认 0 = 逐位不变; M4L 无）
		//   PARAM_PERC_ON  → 2.8.0 VCV 扩展: Perc 分离总开关（面板 PERC 按钮，
		//                    默认开; 关 = 无打击分离, 与 Lite HPSS 开关同义）
		//   PARAM_ANCHOR   → 2.8.0 起面板取消（Relative 固定开; 参数槽仅兼容旧 patch）
		configParam(PARAM_BLUR, 0.001f, 0.5f, 0.05f, "Blur", "");
		// 面板丝印 2026-12-09 由 PERC 改为 FOCUS（用户定稿）；参数语义仍是 M4L perc_focus。
		configParam(PARAM_PERC, 1.0f, 10.0f, 1.5f, "Perc Focus", "");
		configParam(PARAM_GATE, 0.0f, 3.0f, 1.75f, "Gate", "");
		configParam(PARAM_THRESHOLD, -70.0f, 12.0f, -3.0f, "Threshold", " dB");
		configParam(PARAM_SPACING, 0.0f, 24.0f, 6.0f, "Spacing", " dB");
		configParam(PARAM_FOCUS, 1.0f, 10.0f, 6.0f, "Band Sharp", "");
		configParam(PARAM_TILT, -6.0f, 6.0f, 0.0f, "Tilt", " dB");
		// 26.11.08: Rise 槽位改为 Stability（sm_rel, 分带输入平滑释放时间）。
		configParam(PARAM_RISE_MS, 100.0f, 600.0f, 300.0f, "Stability", " ms");
		// 26.11.08: Fall 槽位保留但为 legacy 死参数（Live 里也叫 Unused Fall）；
		// 不参与 DSP，面板不显示（右键菜单/参数列表可见）。
		configParam(PARAM_FALL_MS, 0.0f, 4.0f, 1.0f, "Unused Fall (legacy)", "");
		configParam(PARAM_DETAIL, 0.0f, 1.0f, 0.95f, "Detail", "");
		for (int i = 0; i < 7; ++i) {
			std::string name = "Band " + std::to_string(i + 1) + " Offset";
			configParam(PARAM_OFF1 + i, -24.0f, 24.0f, 0.0f, name, " dB");
		}
		// 2.7.0 VCV 扩展: Band8 / Noise(Band9) / Perc(Band10) 输出电平 offset
		// （M4L 无；−24..+24 dB、默认 0 dB ⇒ DSP 逐位不变）。作用于
		// OutputGate × bandGain 之后（DspEngine 逐样本 trim; 与推子串联）。
		configParam(PARAM_OFF8,  -24.0f, 24.0f, 0.0f, "Band 8 Offset", " dB");
		configParam(PARAM_OFF9,  -24.0f, 24.0f, 0.0f, "Band 9 (Noise) Offset", " dB");
		configParam(PARAM_OFF10, -24.0f, 24.0f, 0.0f, "Band 10 (Perc) Offset", " dB");
		// Dry 开关（0/1）。默认 1（开）是 2026-08-18 R2 用户定稿，与
		// 2026-11-02 M4L 的默认关不同，属已记录的模块偏差（docs/17）。
		configSwitch(PARAM_DRY, 0.0f, 1.0f, 1.0f, "Dry");
		for (int b = 0; b < 10; ++b) {
			std::string name = std::string(bandName[b]) + " On";
			configSwitch(PARAM_BAND1 + b, 0.0f, 1.0f, 1.0f, name);
		}
		// 26.11.08 M4L: Cepstrum 总开关（默认开）。关时倒谱门恒开，
		// Band 9 (Noise) 稳态精确为 0；开时恢复 Gate/Detail 的倒谱门。
		// 2.8.0: 面板标签由 CEP 改为 **NOISE**（功能不变）。
		configSwitch(PARAM_CEPSTRUM, 0.0f, 1.0f, 1.0f, "Cepstrum");
		// 26.11.08 M4L: Relative / AutoAnchor（默认开）。开时 Threshold 是
		// 梯子 trim（梯顶 = Threshold + 锚定值）；关时回到绝对刻度。
		// 2.8.0: 面板 REL 按钮取消 ⇒ Relative 固定开；槽位仅兼容旧 patch。
		configSwitch(PARAM_ANCHOR, 0.0f, 1.0f, 1.0f, "Relative (fixed on, legacy slot)");
		// 2.8.0: Perc 分离总开关（面板 **PERC** 按钮，原 REL 位置；VCV 扩展）。
		// 默认开 ⇒ 与 M4L/2.7.x 默认输出逐位一致；关时 DspEngine.hpssOn=false
		// （HpssCore 打击掩膜 = 0：Band10 静音、Band1–9 = 全谱，能量守恒）。
		configSwitch(PARAM_PERC_ON, 0.0f, 1.0f, 1.0f, "Perc Separation");
		// P5.1 (D9): per-band 音量推子（0..1.5, 默认 1.0, OutputGate 之后, Dry 不加）
		for (int b = 0; b < 10; ++b) {
			std::string name = std::string(bandName[b]) + " Gain";
			configParam(PARAM_GAIN1 + b, 0.0f, 1.5f, 1.0f, name, "");
		}
		// P5.1 (D10): 双极 attenuator（−1..1, 默认 0 → CV 不生效）
		configParam(PARAM_CVATT_THRESHOLD, -1.0f, 1.0f, 0.0f, "Threshold CV Att", "%");
		configParam(PARAM_CVATT_SPACING,   -1.0f, 1.0f, 0.0f, "Spacing CV Att", "%");
		// 26.11.08: Focus 槽位 → Band Sharp（CV 仍作用于该槽位参数）
		configParam(PARAM_CVATT_FOCUS,     -1.0f, 1.0f, 0.0f, "Band Sharp CV Att", "%");
		configParam(PARAM_CVATT_GATE,      -1.0f, 1.0f, 0.0f, "Gate CV Att", "%");
		configParam(PARAM_CVATT_BLUR,      -1.0f, 1.0f, 0.0f, "Blur CV Att", "%");
		configParam(PARAM_CVATT_PERC,      -1.0f, 1.0f, 0.0f, "Perc CV Att", "%");
		configParam(PARAM_CVATT_DETAIL,    -1.0f, 1.0f, 0.0f, "Detail CV Att", "%");
		configParam(PARAM_CVATT_TILT,      -1.0f, 1.0f, 0.0f, "Tilt CV Att", "%");
		// P5.1 (D10): 7 个 CV 输入
		configInput(INPUT_CV_THRESHOLD, "Threshold CV");
		configInput(INPUT_CV_SPACING,   "Spacing CV");
		configInput(INPUT_CV_FOCUS,     "Band Sharp CV");
		configInput(INPUT_CV_GATE,      "Gate CV");
		configInput(INPUT_CV_BLUR,      "Blur CV");
		configInput(INPUT_CV_PERC,      "Perc CV");
		configInput(INPUT_CV_DETAIL,    "Detail CV");
		configInput(INPUT_CV_TILT,      "Tilt CV");
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		lastSampleRate_ = e.sampleRate;
		engine.requestFftSize(fftSize_);
		engine.prepare(e.sampleRate);
	}

	void onReset() override {
		// 引擎状态清零（参数值由 Rack 复位; FFT size 选择保留）。
		// 不在 UI 线程重建引擎：只置标志，process() 第一行执行无分配复位
		// （旧实现直接在 Engine 独占锁内 prepare()，需重建 45 个 pffft plan、
		// 重分配约 6 MiB、耗时约 0.64 ms）。
		resetRequested_.store(true, std::memory_order_release);
	}

	void setPanelDark(bool dark) {
		panelDark_ = dark;
		sdpanel::setModuleDark(this, dark);
	}

	void setFftSize(int n) {
		if (!sdrack::isValidFftSize(n) || n == fftSize_)
			return;
		fftSize_ = n;
		engine.requestFftSize(n);
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "panelDark", json_boolean(panelDark_));
		json_object_set_new(rootJ, "fftSize", json_integer(fftSize_));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		json_t* j = json_object_get(rootJ, "panelDark");
		if (j)
			setPanelDark(json_boolean_value(j));
		j = json_object_get(rootJ, "fftSize");
		if (j && json_is_integer(j))
			setFftSize((int)json_integer_value(j));
		// P1-4 旧 patch 迁移: PARAM_RISE_MS 槽位历史上是 Rise（0..5 ms），
		// 26.11.08 起同一槽位是 Stability（100..600 ms）。Rack 的
		// Param::setValue 不做范围钳位（旧值 0..5 会带进新语义），这里显式夹取。
		// 缺省（无该参数存档）时保持 configParam 默认 300。
		{
			float stab = params[PARAM_RISE_MS].getValue();
			float clamped = math::clamp(stab, 100.0f, 600.0f);
			if (clamped != stab)
				params[PARAM_RISE_MS].setValue(clamped);
		}
		// PARAM_FALL_MS = Unused Fall (legacy)：不参与 DSP；旧 patch 的值无意义，
		// 统一回落到默认 1（面板隐藏，仅参数列表可见）。
		if (params[PARAM_FALL_MS].getValue() < 0.0f
		    || params[PARAM_FALL_MS].getValue() > 4.0f)
			params[PARAM_FALL_MS].setValue(1.0f);
		// 2.8.0: 面板 REL 按钮取消 ⇒ Relative 固定开；旧 patch 里保存的 0
		// 统一归 1（该槽位只为索引兼容保留，不再参与 DSP）。
		if (params[PARAM_ANCHOR].getValue() < 0.5f)
			params[PARAM_ANCHOR].setValue(1.0f);
	}

	void process(const ProcessArgs& args) override {
		// Initialize/ResetEvent 的引擎复位（无分配）在本样本执行；参数已由
		// Rack 的 Module::onReset(e) 基类实现复位。onReset 只置原子标志，
		// 避免在 UI 线程/Engine 锁内做 pffft plan 重建与堆分配。
		if (resetRequested_.exchange(false, std::memory_order_acquire)
		    && engine.isPrepared())
			engine.resetState();

		// onSampleRateChange 尚未到达的兜底（Rack 保证其先于 process 调用）
		if (!engine.isPrepared())
			return;

		sdrack::DspParams& p = engine.params();
		// P5.1 (D10) CV 语义: param = clamp(旋钮 + cv×att×range/20, min, max);
		// range = UI 范围（Threshold 82 / Spacing 24 / BandSharp 9 / Gate 3 /
		// Blur 0.499 / Perc 9 / Detail 1 / Tilt 12）。att=0 默认 → 与直读逐位一致。
		p.blur = sdrack::cvModulate(params[PARAM_BLUR].getValue(),
		                            inputs[INPUT_CV_BLUR].getVoltage(),
		                            params[PARAM_CVATT_BLUR].getValue(),
		                            0.001f, 0.5f);
		p.perc = sdrack::cvModulate(params[PARAM_PERC].getValue(),
		                            inputs[INPUT_CV_PERC].getVoltage(),
		                            params[PARAM_CVATT_PERC].getValue(),
		                            1.0f, 10.0f);
		p.gate = sdrack::cvModulate(params[PARAM_GATE].getValue(),
		                            inputs[INPUT_CV_GATE].getVoltage(),
		                            params[PARAM_CVATT_GATE].getValue(),
		                            0.0f, 3.0f);
		p.threshold = sdrack::cvModulate(params[PARAM_THRESHOLD].getValue(),
		                                 inputs[INPUT_CV_THRESHOLD].getVoltage(),
		                                 params[PARAM_CVATT_THRESHOLD].getValue(),
		                                 -70.0f, 12.0f);
		// Spacing: CV 作用于 UI 范围 0..24, 再走既有 gen~ [1,12] 钳位
		p.spacing = math::clamp(sdrack::cvModulate(params[PARAM_SPACING].getValue(),
		                                           inputs[INPUT_CV_SPACING].getVoltage(),
		                                           params[PARAM_CVATT_SPACING].getValue(),
		                                           0.0f, 24.0f),
		                        1.0f, 12.0f);
		// 26.11.08: PARAM_FOCUS 槽位 = Band Sharp（CV att 同步改名）
		p.bandSharp = sdrack::cvModulate(params[PARAM_FOCUS].getValue(),
		                                 inputs[INPUT_CV_FOCUS].getVoltage(),
		                                 params[PARAM_CVATT_FOCUS].getValue(),
		                                 1.0f, 10.0f);
		p.tilt = sdrack::cvModulate(params[PARAM_TILT].getValue(),
		                            inputs[INPUT_CV_TILT].getVoltage(),
		                            params[PARAM_CVATT_TILT].getValue(),
		                            -6.0f, 6.0f);
		// 26.11.08: PARAM_RISE_MS 槽位 = Stability（sm_rel, 无 CV）
		p.stabilityMs = params[PARAM_RISE_MS].getValue();
		// PARAM_FALL_MS = Unused Fall (legacy)：不参与 DSP（gen~ Param 固定 1）
		p.detail = sdrack::cvModulate(params[PARAM_DETAIL].getValue(),
		                              inputs[INPUT_CV_DETAIL].getVoltage(),
		                              params[PARAM_CVATT_DETAIL].getValue(),
		                              0.0f, 1.0f);
		for (int i = 0; i < 7; ++i)
			p.off[i] = params[PARAM_OFF1 + i].getValue();
		// 2.7.0 VCV 扩展: Band8 / Noise(Band9) / Perc(Band10) 输出电平 trim。
		// 默认 0 dB ⇒ DspEngine 跳过乘法 ⇒ 与 2.6.x 输出逐位一致。
		p.off[7] = params[PARAM_OFF8].getValue();
		p.off[8] = params[PARAM_OFF9].getValue();
		p.off[9] = params[PARAM_OFF10].getValue();
		p.dry = params[PARAM_DRY].getValue();
		p.cepstrumOn = params[PARAM_CEPSTRUM].getValue() >= 0.5f;
		// 2.8.0: 面板 REL 按钮取消 ⇒ Relative 固定开（参数槽不再参与 DSP，
		// 仅为旧 patch 索引兼容保留；dataFromJson 把旧值统一归 1）。
		p.anchorOn = true;
		// 2.8.0: 面板 PERC 按钮 = Perc 分离总开关（hpssOn；默认开 ⇒ 逐位不变）。
		p.hpssOn = params[PARAM_PERC_ON].getValue() >= 0.5f;
		for (int b = 0; b < 10; ++b) {
			p.bandOn[b] = params[PARAM_BAND1 + b].getValue() >= 0.5f;
			p.bandGain[b] = params[PARAM_GAIN1 + b].getValue();
		}
		// attenuator 已在上面的 cvModulate 并入生效值; 原值留档（结构完整）
		for (int c = 0; c < sdrack::kNumCv; ++c)
			p.cvAtt[c] = params[PARAM_CVATT_THRESHOLD + c].getValue();

		// D19: poly 输入 —— ch0=L, ch1=R; 单通道/mono 时 R=L（约束.md §5.5 语义）
		int inCh = inputs[INPUT_AUDIO].getChannels();
		float inL = inputs[INPUT_AUDIO].getPolyVoltage(0);
		float inR = inCh >= 2 ? inputs[INPUT_AUDIO].getPolyVoltage(1) : inL;

		// 2026-08-21 右声道扩展器输入钩子（最小修改）:
		// 仅当右侧是本插件 SpectralDissectorR 且其 IN R 已连线时,
		// 用扩展器输入覆盖 poly 输入 ch1。无扩展器/未连线 → 不进入,
		// 行为与 2.0.0 逐位一致。主模块面板/端口/参数/DSP 设计不变。
		if (Module* re = rightExpander.module) {
			if (re->model == modelSpectralDissectorR && re->inputs[0].isConnected())
				inR = re->inputs[0].getVoltage();
		}

		// 非有限输入清洗：单个 NaN/Inf 会经 HPSS/倒谱/掩膜的有状态平滑永久
		// 污染全部输出（审计实测注入 1 个 NaN 后 90,790/91,200 样本非有限、
		// 不能自恢复，只能 reset/重载）。Rack 正常端口不会产生非有限电压；
		// 此处按 0 处理，全部为有限值时逐位不变（默认路径不受影响）。
		if (!std::isfinite(inL)) inL = 0.0f;
		if (!std::isfinite(inR)) inR = 0.0f;

		// 2026-08-21 用户定稿: 连接右扩展器时, 主模块输出口只输出
		// ch0(L); R 声道由 expander*R_ 字段交给扩展器输出。未连接时
		// 保持 2ch poly 输出（2.0.0 行为）。
		bool rExpanderActive = rightExpander.module
			&& rightExpander.module->model == modelSpectralDissectorR;

		// 逐样本输出（engine 通路 = docs/06 §1.2 口径, 直接透传到端口）
		float dryL = 0.0f, dryR = 0.0f;
		float bandL[10], bandR[10];
		float* bL[10];
		float* bR[10];
		for (int i = 0; i < 10; ++i) {
			bL[i] = &bandL[i];
			bR[i] = &bandR[i];
		}
		engine.process(inL, inR, &dryL, &dryR, bL, bR);

		// D19: poly 输出。无扩展器 = 每口 2ch（ch0=L, ch1=R）;
		// 有扩展器 = 每口 mono ch0（R 走 expander*R_ 字段）。
		outputs[OUTPUT_DRY].setChannels(rExpanderActive ? 1 : 2);
		outputs[OUTPUT_DRY].setVoltage(dryL, 0);
		if (rExpanderActive)
			expanderDryR_ = dryR;
		else
			outputs[OUTPUT_DRY].setVoltage(dryR, 1);
		// D20: MIX = 各 band 推子后全求和（engine 输出已是
		// OutputGate × bandGain 之后; Dry 不含）
		float mixL = 0.0f, mixR = 0.0f;
		for (int b = 0; b < 10; ++b) {
			outputs[bandOutput(b)].setChannels(rExpanderActive ? 1 : 2);
			outputs[bandOutput(b)].setVoltage(bandL[b], 0);
			if (rExpanderActive)
				expanderBandR_[b] = bandR[b];
			else
				outputs[bandOutput(b)].setVoltage(bandR[b], 1);
			mixL += bandL[b];
			mixR += bandR[b];
			// 活动灯: 瞬时攻击 + 指数释放的峰值包络（免锁, 音频线程内）
			float level = std::max(std::fabs(bandL[b]), std::fabs(bandR[b]));
			float& e = lightEnv_[b];
			if (level > e)
				e = level;
			else
				e = std::max(0.0f, e - e * 0.0004f);   // ~57ms 释放时间常数 @44.1k
			lights[LIGHT_BAND1 + b].setBrightness(math::clamp(e * 0.25f, 0.0f, 1.0f));
		}
		// 2.9.0: 恢复向扩展器供 Mix R 数据（EXP 的 MIX R 输出; 2.6.0 曾
		// 删除）。完整模块 Mix 口行为不变: 连扩展器时只输出 ch0(L),
		// 未连接时 2ch L/R（Mix R 由扩展器输出）。
		outputs[OUTPUT_MIX].setChannels(rExpanderActive ? 1 : 2);
		outputs[OUTPUT_MIX].setVoltage(mixL, 0);
		if (rExpanderActive)
			expanderMixR_ = mixR;
		else
			outputs[OUTPUT_MIX].setVoltage(mixR, 1);
	}
};


// 每模块独立主题面板: 背景只跟随本模块 panelDark_,
// 不再跟随 settings::preferDarkPanels（2026-08-18 用户指示）。
struct SpectralThemedSvgPanel : ThemedSvgPanel {
	SpectralDissectorModule* module = nullptr;

	void step() override {
		if (module)
			SvgPanel::setBackground(module->panelDark_ ? darkSvg : lightSvg);
		SvgPanel::step();
	}
};


// ============================================================
// P5.2 (D11): 频谱分析仪 widget —— 多色分层频谱 + band 图例
// ------------------------------------------------------------
// 显示层: 从 engine 的原子发布缓冲读 masks[b][k]×|X[k]|
// （2049 bin, 每帧发布一次 ~23/s）; 按 scope.maxpat 配色把 10 条
// band 分层绘制（非精确复刻, D11）; 图例 = 10 色条 + 开关态
// （关 = 变暗 + 序号仍在）。对数/线性刻度经右键菜单切换
// （模块 spectrumLogScale_）。不进音频路径。
// ============================================================
struct SpectrumAnalyzerWidget : widget::TransparentWidget {
	SpectralDissectorModule* module = nullptr;

	void draw(const DrawArgs& args) override {
		const sdpanel::Theme& t = sdpanel::themeFor(module);
		NVGcontext* vg = args.vg;
		float w = box.size.x;
		float h = box.size.y;

		// 底 + 边框（面板 SVG 已画占位, 这里保证运行时与 SVG 一致）
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0.0f, 0.0f, w, h, 2.5f);
		nvgFillColor(vg, t.analyzerBg);
		nvgFill(vg);
		nvgStrokeColor(vg, t.panelLine);
		nvgStrokeWidth(vg, 1.0f);
		nvgStroke(vg);

		// ---- 布局: 谱区 + 底部图例行（2026-08-17 精致化;
		//      2026-08-18 修订: 谱底与图例之间留 legendGap=11px 空隙
		//      容纳频率刻度文字（100/1k/10k）—— 此前文字 TOP 对齐画在
		//      谱底 +2px, 与图例芯片顶重叠 ~2.5px（用户反馈））
		//      2026-11-15 修订（用户反馈"左侧 dB 刻度显示为 0 / 0dB / 0dB"）:
		//      原实现把 "0"/"-40dB"/"-80dB" 右对齐画在 specX-3（specX=2 ⇒ x=-1）,
		//      即 widget 框外/面板左边界外 ⇒ 被面板 framebuffer 裁掉, 只剩右端可见
		//      （"0"、"0dB"、"0dB"）。改为在谱区左侧预留 dB 刻度槽（标签完整可见）,
		//      标签按真实映射（-80..0 dB ↔ 底..顶; 线性 0..1 ↔ 底..顶）定位:
		//      顶（0dB/1）、中（-40dB/0.5）、底（-80dB/0）。
		//      2026-12-09 修订（用户反馈"左侧丝印部分太宽了, 能否把字纵向标注"）:
		//      刻度文字改为**纵向（旋转 −90°, 自下而上读）**, 刻度槽宽度
		//      axisW 26 → **13 px**（约 4.4mm）, 谱区相应加宽 13px。 ----
		float legendH = std::fmin(13.0f, h * 0.10f);
		float legendGap = 11.0f;                       // 谱底 → 图例顶
		const float axisW = 13.0f;                     // 左侧 dB 刻度槽（px, 纵向文字）
		float specX = 2.0f + axisW;
		float specY = 2.0f;
		float specW = w - specX - 2.0f;
		float specH = h - legendH - legendGap;         // 谱底 = specY+specH
		float chipH = legendH - 5.0f;
		float ly = h - legendH + 2.0f;                 // = specY+specH+legendGap（图例顶）

		// ---- 网格: 电平线 3 条（-20/-40/-60 dB = 25/50/75%）+ 频率竖线（100Hz/1k/10k）----
		nvgBeginPath(vg);
		for (int g = 1; g <= 3; ++g) {
			float gy = specY + specH * g / 4.0f;
			nvgMoveTo(vg, specX, gy);
			nvgLineTo(vg, specX + specW, gy);
		}
		double sr = module ? module->engine.sampleRate() : 0.0;
		// 2026-08-19: 谱区几何随右键选择的 FFT size 变化（bin 数/满幅参照
		// 均取当前 size; 默认 4096 与旧显示逐像素一致）。
		int fftN = module ? module->engine.fftSize() : sdrack::kDefaultFFTSize;
		int bins = sdrack::numBinsForFftSize(fftN);
		float fftRef = (float)(fftN / 4);
		if (sr > 0.0) {
			for (float f : {100.0f, 1000.0f, 10000.0f}) {
				float k = (float)(f * fftN / sr);
				if (k >= bins)
					continue;
				float gx = specX + specW * k / (float)(bins - 1);
				nvgMoveTo(vg, gx, specY);
				nvgLineTo(vg, gx, specY + specH);
			}
		}
		nvgStrokeColor(vg, t.analyzerGrid);
		nvgStrokeWidth(vg, 0.8f);
		nvgStroke(vg);

		// ---- 轴刻度文字（不依赖 module; 对数 = dB, 线性 = 0..1; 2026-12-09 起纵向） ----
		const bool logAxis = module ? module->spectrumLogScale_ : true;
		nvgFontSize(vg, 6.5f);
		nvgFillColor(vg, t.textDim);
		const char* axisTop = logAxis ? "0dB"  : "1";
		const char* axisMid = logAxis ? "-40dB" : "0.5";
		const char* axisBot = logAxis ? "-80dB" : "0";
		// 旋转 −90° 后文字沿 y 方向展开: 用 nvgTextBounds 取未旋转宽度, 供
		// 顶/底标签内缩定位（避免半个字高超出谱区/被裁）。
		auto axisTextHalfW = [&](const char* s) {
			float b[4];
			nvgTextBounds(vg, 0.0f, 0.0f, s, nullptr, b);
			return 0.5f * (b[2] - b[0]);
		};
		auto drawAxisLabel = [&](const char* s, float yCenter) {
			nvgSave(vg);
			nvgTranslate(vg, 2.0f + axisW * 0.5f, yCenter);   // 刻度槽中心
			nvgRotate(vg, -M_PI / 2.0f);                     // 纵向: 自下而上读
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			nvgText(vg, 0.0f, 0.0f, s, nullptr);
			nvgRestore(vg);
		};
		drawAxisLabel(axisTop, specY + 2.0f + axisTextHalfW(axisTop));
		drawAxisLabel(axisMid, specY + specH * 0.5f);
		drawAxisLabel(axisBot, specY + specH - 2.0f - axisTextHalfW(axisBot));
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_BOTTOM);
		if (sr > 0.0) {
			for (float f : {100.0f, 1000.0f, 10000.0f}) {
				float k = (float)(f * fftN / sr);
				if (k >= bins)
					continue;
				float gx = specX + specW * k / (float)(bins - 1);
				const char* lab = (f == 100.0f) ? "100" : (f == 1000.0f) ? "1k" : "10k";
				// 文字底 = 图例顶 − 2.5px ⇒ 整行落在谱底→图例之间的 11px 空隙内,
				// 与芯片零重叠（此前 TOP@谱底+2 与芯片顶重叠 ~2.5px）
				nvgText(vg, gx, ly - 2.5f, lab, nullptr);
			}
		}

		// ---- 10 条 band 分层谱（填色 + 顶部辉光描边） ----
		bool log = logAxis;
		int front = module ? module->engine.spectrumFront() : 0;
		if (module) {
			int cols = std::max(1, (int)specW);
			for (int b = 0; b < 10; ++b) {
				const float* data = module->engine.spectrumData(front, b);
				bool on = module->spectrumBandVisible_[b];
				NVGcolor col = sdpanel::bandColor(b);
				col.a = on ? 0.85f : 0.13f;

				nvgBeginPath(vg);
				nvgMoveTo(vg, specX, specY + specH);
				for (int x = 0; x < cols; ++x) {
					int k0 = x * bins / cols;
					int k1 = (x + 1) * bins / cols;
					float v = sdpanel::spectrumColumnMax(data, k0, k1);
					float y = specY + specH * (1.0f - sdpanel::spectrumLevel(v, log, fftRef));
					nvgLineTo(vg, specX + (float)x + 0.5f, y);
				}
				nvgLineTo(vg, specX + specW, specY + specH);
				nvgClosePath(vg);
				nvgFillColor(vg, col);
				nvgFill(vg);
				// 辉光描边（顶边更亮, 层次感）
				NVGcolor glow = col;
				glow.a = on ? 0.55f : 0.10f;
				nvgStrokeColor(vg, glow);
				nvgStrokeWidth(vg, 1.2f);
				nvgStroke(vg);
			}
		}

		// ---- 底部图例: 10 色条横排（开关态; module 判空 → 全亮） ----
		float gap = 2.0f;
		float chipW = (w - 4.0f - gap * 9.0f) / 10.0f;
		nvgFontSize(vg, std::fmin(7.0f, chipH - 1.0f));
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		for (int b = 0; b < 10; ++b) {
			float x0 = 2.0f + b * (chipW + gap);
			bool on = !module || module->spectrumBandVisible_[b];
			NVGcolor col = sdpanel::bandColor(b);
			if (!on)
				col.a = 0.22f;
			nvgBeginPath(vg);
			nvgRoundedRect(vg, x0, ly, chipW, chipH, 1.5f);
			nvgFillColor(vg, col);
			nvgFill(vg);
			float lum = 0.299f * col.r + 0.587f * col.g + 0.114f * col.b;
			NVGcolor txt = lum > 0.6f ? nvgRGBA(0x20, 0x20, 0x26, 0xcc) : nvgRGBA(0xf2, 0xf2, 0xf8, 0xcc);
			nvgFillColor(vg, txt);
			nvgText(vg, x0 + chipW * 0.5f, ly + chipH * 0.5f,
			        b == 9 ? "P" : (std::to_string(b + 1)).c_str(), nullptr);
		}
	}

	// 交互: 左键点底部图例芯片 = band mute/开关（2026-08-17 用户定稿,
	// 取代 band 条里的 mute 开关）; 右键 = 对数/线性刻度菜单。
	void onButton(const ButtonEvent& e) override {
		if (e.action != GLFW_PRESS)
			return;
		if (e.button == GLFW_MOUSE_BUTTON_RIGHT && module) {
			ui::Menu* menu = createMenu();
			menu->addChild(createMenuLabel("Spectrum analyzer"));
			menu->addChild(createMenuItem("Log scale (dB)", CHECKMARK(module->spectrumLogScale_),
				[=]() { module->spectrumLogScale_ = !module->spectrumLogScale_; }));
			menu->addChild(createMenuItem("Use dark panels", CHECKMARK(module->panelDark_),
				[=]() { module->setPanelDark(!module->panelDark_); }));
			menu->addChild(createMenuLabel("FFT window size"));
			for (int n : sdrack::kFftSizes) {
				menu->addChild(createMenuItem(std::to_string(n), CHECKMARK(module->fftSize_ == n),
					[=]() { module->setFftSize(n); }));
			}
			menu->addChild(createMenuLabel("Legend chip click = analyzer layer show/hide"));
			e.consume(this);
			return;
		}
		if (e.button == GLFW_MOUSE_BUTTON_LEFT && module) {
			// 图例芯片命中测试（与 draw 同几何）
			float legendH = std::fmin(13.0f, box.size.y * 0.10f);
			float ly = box.size.y - legendH + 2.0f;
			float chipH = legendH - 5.0f;
			float gap = 2.0f;
			float chipW = (box.size.x - 4.0f - gap * 9.0f) / 10.0f;
			if (e.pos.y >= ly && e.pos.y <= ly + chipH) {
				int b = (int)((e.pos.x - 2.0f) / (chipW + gap));
				if (b >= 0 && b < 10) {
					// 2026-08-19 用户指示: 图例 chip 只切换分析仪显示层,
					// 不写 PARAM_BAND*, DSP 通路完全不变。
					module->spectrumBandVisible_[b] = !module->spectrumBandVisible_[b];
					e.consume(this);
				}
			}
		}
	}
};


struct SpectralDissectorWidget : ModuleWidget {
	SpectralDissectorWidget(SpectralDissectorModule* module) {
		setModule(module);
		// D13 + 2026-08-18: 深 + 浅两套 SVG; 主题由本模块 panelDark_
		// 独立控制（不影响 Rack 全局/原生模块）。
		auto* panel = createPanel<SpectralThemedSvgPanel>(
			asset::plugin(pluginInstance, "res/SpectralDissector_light.svg"),
			asset::plugin(pluginInstance, "res/SpectralDissector.svg"));
		panel->module = module;
		setPanel(panel);

		// 2026-08-18 用户指示: 不挂左右上角螺丝（SVG 亦不再绘制）

		// ---- 部件放置（panel_layout.inc, 由 gen_panel.py 从 layout JSON 生成） ----
#include "panel_layout.inc"
	}

	// 2026-08-18 用户指示: 深浅主题切换放入模块右键菜单;
	// 只切换本模块 panelDark_, 不影响 Rack 全局/原生模块。
	// 2026-08-19 用户指示: FFT window size 也入右键菜单。
	void appendContextMenu(ui::Menu* menu) override {
		auto* m = dynamic_cast<SpectralDissectorModule*>(module);
		if (!m)
			return;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuLabel("Panel theme"));
		menu->addChild(createMenuItem("Use dark panels", CHECKMARK(m->panelDark_),
			[=]() { m->setPanelDark(!m->panelDark_); }));
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuLabel("FFT window size"));
		for (int n : sdrack::kFftSizes) {
			menu->addChild(createMenuItem(std::to_string(n), CHECKMARK(m->fftSize_ == n),
				[=]() { m->setFftSize(n); }));
		}
		// 2026-11-02: Dry/band 开关在面板上被用户移除后一直没有可达入口
		// （docs/08 声称"模块右键菜单可调"但未实现）。这里补齐，并同时
		// 提供 Cepstrum 总开关；面板上的 NOISE 开关与 Cepstrum 二者同步。
		// 2.8.0: 面板 REL 按钮取消（Relative 固定开）⇒ 菜单中不再提供
		// Relative 项；新增 Perc 分离开关项（与面板 PERC 按钮同步）。
		auto addSwitch = [&](const std::string& label, int id) {
			menu->addChild(createMenuItem(label, CHECKMARK(m->params[id].getValue() >= 0.5f),
				[=]() { m->params[id].setValue(m->params[id].getValue() >= 0.5f ? 0.0f : 1.0f); }));
		};
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuLabel("Cepstrum / Perc / output switches"));
		addSwitch("Cepstrum (noise gate; panel NOISE)", SpectralDissectorModule::PARAM_CEPSTRUM);
		addSwitch("Perc separation (panel PERC)", SpectralDissectorModule::PARAM_PERC_ON);
		addSwitch("Dry", SpectralDissectorModule::PARAM_DRY);
		for (int b = 0; b < 10; ++b) {
			std::string name = "Band " + std::to_string(b + 1) + " On";
			addSwitch(name, SpectralDissectorModule::PARAM_BAND1 + b);
		}
	}
};


Model* modelSpectralDissector = createModel<SpectralDissectorModule, SpectralDissectorWidget>("SpectralDissector");


// ============================================================
// Spectral Dissector Lite —— 2.6.0 简化版（docs/20 §1）
// ------------------------------------------------------------
// 与完整模块并存的简化版: 暴露 Blur（UI 对数 taper）/ Stability / Spacing
// （各带旋钮 + CV att + CV 输入）与 Cepstrum / HPSS 两个开关; 其余 DSP
// 参数固定为 M4L 26.11.08 运行时默认（docs/20 §1.4, 每块写入 DspParams,
// 不占 patch 存档）。用户 2026-11-07 决定: Blur 旋钮保留（Perc 仍删,
// 固定 1.5）; 末尾槽位先试 Gate, 用户听感评估后改为 Spacing（Gate 恢复
// 固定 1.75）; 输出 8 路 = B1..B5 + RES(引擎 Band8) + NOISE(Band9) +
// PERC(Band10), 无 Dry; 右声道由专用 8 输出扩展器 SpectralDissectorLiteEXP
// 接管。
// 接口: 4 输入（poly 音频 / Blur CV / Stability CV / Spacing CV）
// + 8 输出 + 8 灯。无分析仪、无 band 开关/推子/Offset;
// 完整模块 EXP 不再服务 Lite。
// 注: Spacing（及 CV att/Spacing CV）追加在枚举末尾, 保持旧 patch 参数索引兼容。
// ============================================================
struct SpectralDissectorLiteModule : Module {
	enum ParamIds {
		PARAM_BLUR,            // hpss_coeff, 0.001..0.5, 默认 0.05（UI 对数 taper）
		PARAM_CVATT_BLUR,      // 双极 attenuator −1..1, 默认 0（CV 不生效）
		PARAM_STABILITY,       // 100..600 ms, 默认 300（sm_rel）
		PARAM_CVATT_STABILITY, // 双极 attenuator −1..1, 默认 0（CV 不生效）
		PARAM_CEPSTRUM,        // 0/1 开关, 默认 1（开）
		PARAM_HPSS,            // 0/1 开关, 默认 1（开）
		// 2026-11-07: 末尾暴露 Spacing（原先此槽位试过 Gate, 听感评估后
		// 改为 Spacing; 追加在末尾, 旧 patch 索引不变）。
		PARAM_SPACING,         // 0..24 dB, 默认 6.0
		PARAM_CVATT_SPACING,   // 双极 attenuator −1..1, 默认 0（CV 不生效）
		NUM_PARAMS
	};
	enum InputIds {
		INPUT_AUDIO,          // poly 音频（ch0=L, ch1=R; mono 时 R=L）
		INPUT_CV_BLUR,        // Blur CV（±10V）
		INPUT_CV_STABILITY,   // Stability CV（±10V）
		INPUT_CV_SPACING,     // Spacing CV（±10V; 追加在末尾, 旧 patch 索引不变）
		NUM_INPUTS
	};
	enum OutputIds {
		OUTPUT_B1,      // 引擎 Band 1
		OUTPUT_B2,      // 引擎 Band 2
		OUTPUT_B3,      // 引擎 Band 3
		OUTPUT_B4,      // 引擎 Band 4
		OUTPUT_B5,      // 引擎 Band 5
		OUTPUT_RES,     // 引擎 Band 8（残余/谐波顶）
		OUTPUT_NOISE,   // 引擎 Band 9（噪声）
		OUTPUT_PERC,    // 引擎 Band 10（打击）
		NUM_OUTPUTS
	};
	enum LightIds {
		LIGHT_B1,
		LIGHT_B2,
		LIGHT_B3,
		LIGHT_B4,
		LIGHT_B5,
		LIGHT_RES,
		LIGHT_NOISE,
		LIGHT_PERC,
		NUM_LIGHTS
	};

	// 输出口 i(0..7) → 引擎频带 b(0..9) 的映射:
	//   i=0..4 → B1..B5 (b=0..4); i=5 → RES（特殊处理, 见 process:
	//   = 引擎 Band6+Band7+Band8 之和, 即「提前兜底」的 6 带 harmonic 划分）;
	//   i=6 → NOISE (b=8); i=7 → PERC (b=9)（Band6/7 不出现在 Lite 面板/输出）。
	static int bandForOutput(int i) {
		static const int bands[8] = {0, 1, 2, 3, 4, 7, 8, 9};
		return bands[i];
	}

	sdrack::DspEngine engine;
	float lightEnv_[10] = {};   // 每引擎频带活动灯峰值包络（音频线程内推进）
	float lastSampleRate_ = 44100.0f;
	// 右侧 LiteEXP 供数缓冲（8 路 R, 顺序 = B1..B5, RES, NOISE, PERC）。
	// LiteEXP 连接后, Lite 8 个输出口只输出 ch0(L); R 声道写入本字段,
	// 由 SpectralDissectorLiteR 在同一样本内读取（Lite 先处理）。
	float expanderBandR_[8] = {};
	// 2026-08-18: 深浅主题 per-module（构造时跟随 Rack 全局, 右键菜单可改）。
	bool panelDark_ = false;
	// FFT window size（右键菜单; 随 patch 保存; engine 无分配切换）。
	int fftSize_ = sdrack::kDefaultFFTSize;
	// 2026-12-09 发布收口: 同完整模块，Initialize 只置标志，音频线程复位。
	std::atomic<bool> resetRequested_{false};

	SpectralDissectorLiteModule() {
		config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
		panelDark_ = settings::preferDarkPanels;
		sdpanel::setModuleDark(this, panelDark_);
		configInput(INPUT_AUDIO, "Audio (L/R poly)");
		configInput(INPUT_CV_BLUR, "Blur CV");
		configInput(INPUT_CV_STABILITY, "Stability CV");
		configInput(INPUT_CV_SPACING, "Spacing CV");
		static const char* outName[8] = {
			"Band 1", "Band 2", "Band 3", "Band 4", "Band 5",
			"RES (B6+B7+B8 residual)", "NOISE (Band 9)", "PERC (Band 10)"};
		static const char* lightName[8] = {
			"Band 1", "Band 2", "Band 3", "Band 4", "Band 5",
			"RES (B6+B7+B8)", "NOISE (Band 9)", "PERC (Band 10)"};
		for (int i = 0; i < 8; ++i) {
			configOutput(OUTPUT_B1 + i, std::string(outName[i]) + " (L/R poly)");
			configLight(LIGHT_B1 + i, std::string(lightName[i]) + " activity");
		}
		// Blur = HPSS 历史平滑系数（hpss_coeff, 0.001..0.5, 默认 0.05;
		// 用户 2026-11-07 决定 Lite 保留该旋钮, Perc 仍删）。
		configParam(PARAM_BLUR, 0.001f, 0.5f, 0.05f, "Blur", "");
		configParam(PARAM_CVATT_BLUR, -1.0f, 1.0f, 0.0f, "Blur CV Att", "%");
		// Stability = 分带输入平滑落时间（sm_rel, docs/20 §1.2/§1.4）。
		configParam(PARAM_STABILITY, 100.0f, 600.0f, 300.0f, "Stability", " ms");
		configParam(PARAM_CVATT_STABILITY, -1.0f, 1.0f, 0.0f, "Stability CV Att", "%");
		// Cepstrum / HPSS 总开关（默认全开 = M4L 26.11.08 默认音色）。
		configSwitch(PARAM_CEPSTRUM, 0.0f, 1.0f, 1.0f, "Cepstrum");
		configSwitch(PARAM_HPSS, 0.0f, 1.0f, 1.0f, "HPSS");
		// Spacing = dB/倍谐波（0..24, 默认 6.0）；2026-11-07 末尾槽位暴露
		// （原 Gate 槽位; Gate 恢复固定 1.75）。
		configParam(PARAM_SPACING, 0.0f, 24.0f, 6.0f, "Spacing", " dB");
		configParam(PARAM_CVATT_SPACING, -1.0f, 1.0f, 0.0f, "Spacing CV Att", "%");
	}

	void onSampleRateChange(const SampleRateChangeEvent& e) override {
		lastSampleRate_ = e.sampleRate;
		engine.requestFftSize(fftSize_);
		engine.prepare(e.sampleRate);
	}

	void onReset() override {
		// 引擎状态清零（参数值由 Rack 复位; FFT size 选择保留）。
		// 不在 UI 线程重建引擎：只置标志，process() 第一行执行无分配复位
		// （旧实现直接在 Engine 独占锁内 prepare()，需重建 45 个 pffft plan、
		// 重分配约 6 MiB、耗时约 0.64 ms）。
		resetRequested_.store(true, std::memory_order_release);
	}

	void setPanelDark(bool dark) {
		panelDark_ = dark;
		sdpanel::setModuleDark(this, dark);
	}

	void setFftSize(int n) {
		if (!sdrack::isValidFftSize(n) || n == fftSize_)
			return;
		fftSize_ = n;
		engine.requestFftSize(n);
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "panelDark", json_boolean(panelDark_));
		json_object_set_new(rootJ, "fftSize", json_integer(fftSize_));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		json_t* j = json_object_get(rootJ, "panelDark");
		if (j)
			setPanelDark(json_boolean_value(j));
		j = json_object_get(rootJ, "fftSize");
		if (j && json_is_integer(j))
			setFftSize((int)json_integer_value(j));
	}

	void process(const ProcessArgs& args) override {
		// Initialize/ResetEvent 的引擎复位（无分配）在本样本执行；参数已由
		// Rack 的 Module::onReset(e) 基类实现复位。onReset 只置原子标志，
		// 避免在 UI 线程/Engine 锁内做 pffft plan 重建与堆分配。
		if (resetRequested_.exchange(false, std::memory_order_acquire)
		    && engine.isPrepared())
			engine.resetState();

		// onSampleRateChange 尚未到达的兜底（Rack 保证其先于 process 调用）
		if (!engine.isPrepared())
			return;

		// ---- 固定 DSP 参数（M4L 26.11.08 运行时默认, docs/20 §1.4;
		//      每块写入, 不暴露、不占 patch 存档、不可被 CV 修改） ----
		sdrack::DspParams& p = engine.params();
		p.perc = 1.5f;         // perc_focus（Lite 无 Perc 旋钮, 固定 1.5）
		p.gate = 1.75f;        // deno_th（Lite 不暴露 Gate, 固定 M4L 默认 1.75）
		p.threshold = -3.0f;   // mast_th (dB)
		p.bandSharp = 6.0f;
		p.tilt = 0.0f;
		// Lite 不暴露 offset/trim: Band1..7 对数梯子 offset + Band8/Noise/Perc
		// 输出 trim 全部固定 0 ⇒ Lite DSP 行为不变（完整模块的扩展参数不出现在 Lite）。
		for (int i = 0; i < 10; ++i)
			p.off[i] = 0.0f;
		p.detail = 0.95f;
		p.anchorOn = true;     // Relative 常开
		p.cepstrumOn = params[PARAM_CEPSTRUM].getValue() >= 0.5f;
		p.hpssOn = params[PARAM_HPSS].getValue() >= 0.5f;
		p.dry = 1.0f;          // Dry 常开
		for (int b = 0; b < 10; ++b) {
			p.bandOn[b] = true;      // band 全开（无开关）
			p.bandGain[b] = 1.0f;    // 无推子
		}
		// 暴露的连续控制: Blur / Stability / Spacing（各带 CV att + CV 输入）。
		// att=0（默认）时 cvModulate = knob + 0 = knob 逐位一致;
		// 无连线 CV=0 同理。Blur range 0.001..0.5（同完整模块 PARAM_BLUR）。
		p.blur = sdrack::cvModulate(params[PARAM_BLUR].getValue(),
		                            inputs[INPUT_CV_BLUR].getVoltage(),
		                            params[PARAM_CVATT_BLUR].getValue(),
		                            0.001f, 0.5f);
		p.stabilityMs = sdrack::cvModulate(params[PARAM_STABILITY].getValue(),
		                                   inputs[INPUT_CV_STABILITY].getVoltage(),
		                                   params[PARAM_CVATT_STABILITY].getValue(),
		                                   100.0f, 600.0f);
		// Spacing: UI/CV 范围 0..24（同完整模块公式; 引擎侧 gen 内钳 1..12,
		// 完整模块在模块层另做 [1,12] 显式钳位, Lite 按规格直接写 cvModulate 结果）。
		p.spacing = sdrack::cvModulate(params[PARAM_SPACING].getValue(),
		                               inputs[INPUT_CV_SPACING].getVoltage(),
		                               params[PARAM_CVATT_SPACING].getValue(),
		                               0.0f, 24.0f);

		// D19: poly 输入 —— ch0=L, ch1=R; 单通道/mono 时 R=L。
		int inCh = inputs[INPUT_AUDIO].getChannels();
		float inL = inputs[INPUT_AUDIO].getPolyVoltage(0);
		float inR = inCh >= 2 ? inputs[INPUT_AUDIO].getPolyVoltage(1) : inL;

		// 右侧扩展器 = SpectralDissectorLiteEXP（专用 8 输出 R 扩展器）:
		// 其 IN R 已连线时覆盖 poly 输入 ch1; 无扩展器/未连线 → 不进入。
		// 2.6.0: 不再识别完整模块 EXP（modelSpectralDissectorR）。
		bool rExpanderActive = rightExpander.module
			&& rightExpander.module->model == modelSpectralDissectorLiteR;
		if (rExpanderActive && rightExpander.module->inputs[0].isConnected())
			inR = rightExpander.module->inputs[0].getVoltage();

		// 非有限输入清洗（同完整模块；正常端口不会产生 NaN/Inf，默认路径逐位不变）。
		if (!std::isfinite(inL)) inL = 0.0f;
		if (!std::isfinite(inR)) inR = 0.0f;

		// 逐样本输出（engine 通路与完整模块一致; Lite 无 Dry 输出）
		float dryL = 0.0f, dryR = 0.0f;
		float bandL[10], bandR[10];
		float* bL[10];
		float* bR[10];
		for (int i = 0; i < 10; ++i) {
			bL[i] = &bandL[i];
			bR[i] = &bandR[i];
		}
		engine.process(inL, inR, &dryL, &dryR, bL, bR);

		// 8 个输出（无 Dry/Mix）: 无扩展器 = 每口 2ch（ch0=L, ch1=R）;
		// 有 LiteEXP = 每口 mono ch0, R 写入 expanderBandR_[8] 由 LiteEXP 输出。
		// 映射（2026-11-08 用户定稿「提前兜底」）: B1..B5 ← 引擎 Band1..5;
		// **RES ← 引擎 Band6+Band7+Band8 之和**（harmonic 按 6 带划分 B1–B5+RES）;
		// NOISE ← Band9; PERC ← Band10。
		// 这样 8 口求和（OutputGate 稳态, bandGain=1）严格 = 引擎 Dry（= 延迟输入）;
		// 旧实现 RES=Band8 时 Σ8 = 延迟 dry − B6 − B7（110Hz 锯齿谐波实测差 11.5% RMS）。
		// 回归: plugin/test/run_lite_sum_check.sh（A 引擎口径 / B 模块 8 口口径）。
		for (int i = 0; i < 8; ++i) {
			float outL, outR;
			int lightIdx;
			if (i == 5) {   // RES = B6+B7+B8（提前兜底）
				outL = bandL[5] + bandL[6] + bandL[7];
				outR = bandR[5] + bandR[6] + bandR[7];
				lightIdx = 5;
			} else {
				int b = bandForOutput(i);
				outL = bandL[b];
				outR = bandR[b];
				lightIdx = b;
			}
			outputs[OUTPUT_B1 + i].setChannels(rExpanderActive ? 1 : 2);
			outputs[OUTPUT_B1 + i].setVoltage(outL, 0);
			if (rExpanderActive)
				expanderBandR_[i] = outR;
			else
				outputs[OUTPUT_B1 + i].setVoltage(outR, 1);
			// 活动灯: 瞬时攻击 + 指数释放的峰值包络（免锁, 音频线程内;
			// 与完整模块同式: 释放系数 0.0004/样本, 亮度 ×0.25）。
			float level = std::max(std::fabs(outL), std::fabs(outR));
			float& e = lightEnv_[lightIdx];
			if (level > e)
				e = level;
			else
				e = std::max(0.0f, e - e * 0.0004f);   // ~57ms 释放时间常数 @44.1k
			lights[LIGHT_B1 + i].setBrightness(math::clamp(e * 0.25f, 0.0f, 1.0f));
		}
	}
};


// 每模块独立主题面板（参照完整模块 SpectralThemedSvgPanel）:
// 背景只跟随本模块 panelDark_, 不再跟随 settings::preferDarkPanels。
struct SpectralDissectorLiteThemedSvgPanel : ThemedSvgPanel {
	SpectralDissectorLiteModule* module = nullptr;

	void step() override {
		if (module)
			SvgPanel::setBackground(module->panelDark_ ? darkSvg : lightSvg);
		SvgPanel::step();
	}
};


struct SpectralDissectorLiteWidget : ModuleWidget {
	SpectralDissectorLiteModule* liteModule = nullptr;

	SpectralDissectorLiteWidget(SpectralDissectorLiteModule* module) {
		setModule(module);
		liteModule = module;
		// 深 + 浅两套 SVG（res/SpectralDissectorLite*.svg, 由 gen_panel.py
		// 从 Lite 布局 JSON 生成）; 主题由本模块 panelDark_ 独立控制。
		auto* panel = createPanel<SpectralDissectorLiteThemedSvgPanel>(
			asset::plugin(pluginInstance, "res/SpectralDissectorLite_light.svg"),
			asset::plugin(pluginInstance, "res/SpectralDissectorLite.svg"));
		panel->module = module;
		setPanel(panel);

		// 2026-08-18 用户指示: 不挂左右上角螺丝（SVG 亦不再绘制）。

		// ---- 部件放置（panel_layout_lite.inc, 由 gen_panel.py 从 Lite
		//      布局 JSON 生成; 契约 docs/20 §3: 局部变量 module =
		//      SpectralDissectorLiteModule*, 只用 sdpanel 控件、无分析仪） ----
#include "panel_layout_lite.inc"
	}

	// 右键菜单仅两组（docs/20 §1.5）: Panel theme / FFT window size。
	// 无 Dry/band/Cepstrum/Relative 开关项（Cepstrum/HPSS 在面板上）。
	void appendContextMenu(ui::Menu* menu) override {
		SpectralDissectorLiteModule* m = liteModule;
		if (!m)
			return;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuLabel("Panel theme"));
		menu->addChild(createMenuItem("Use dark panels", CHECKMARK(m->panelDark_),
			[=]() { m->setPanelDark(!m->panelDark_); }));
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuLabel("FFT window size"));
		for (int n : sdrack::kFftSizes) {
			menu->addChild(createMenuItem(std::to_string(n), CHECKMARK(m->fftSize_ == n),
				[=]() { m->setFftSize(n); }));
		}
	}
};


Model* modelSpectralDissectorLite = createModel<SpectralDissectorLiteModule, SpectralDissectorLiteWidget>("SpectralDissectorLite");


// ============================================================
// Spectral Dissector R —— 右声道 breakout 扩展器（2026-08-21）
// ------------------------------------------------------------
// 1 输入 + 11 输出（Dry R + Band 1..10 R; 2.6.0 起删 Mix R）,
// 仅音频 I/O, 无参数/CV/灯。
// 2026-08-21 用户定稿: 连接本扩展器后, 主模块 Dry/Band 11 个输出口只
// 输出 ch0(L); R 声道由主模块 expander*R_ 字段交给本模块输出。本模块
// process() 读这些字段（主模块先处理 → 同一采样复制, 无额外延迟）。
// 输入方向: 主模块 IN R 已连线时覆盖 poly ch1; 未连线回退原语义。
// 2.6.0: 本扩展器仅服务**完整模块** SpectralDissector（Lite 使用独立
// 的 SpectralDissectorLiteEXP，按 model 判断 + static_cast，无 dynamic_cast）。
// ============================================================
struct SpectralDissectorRModule : Module {
	enum InputIds {
		INPUT_R,
		NUM_INPUTS
	};
	enum OutputIds {
		OUTPUT_DRY_R,
		OUTPUT_B1_R,
		OUTPUT_B2_R,
		OUTPUT_B3_R,
		OUTPUT_B4_R,
		OUTPUT_B5_R,
		OUTPUT_B6_R,
		OUTPUT_B7_R,
		OUTPUT_B8_R,
		OUTPUT_B9_R,
		OUTPUT_B10_R,
		// 2.9.0: 恢复 Mix R 输出（2.6.0 曾删除; 追加在末尾保持旧 patch
		// 的 output 索引 0..10 不变）。
		OUTPUT_MIX_R,
		NUM_OUTPUTS
	};

	SpectralDissectorRModule() {
		config(0, NUM_INPUTS, NUM_OUTPUTS, 0);
		configInput(INPUT_R, "Audio input (R)");
		configOutput(OUTPUT_DRY_R, "Dry (R)");
		const char* bandName[10] = {"Band 1", "Band 2", "Band 3", "Band 4", "Band 5",
		                            "Band 6", "Band 7", "Band 8", "Band 9 (Noise)", "Band 10 (Perc)"};
		for (int b = 0; b < 10; ++b)
			configOutput(OUTPUT_B1_R + b, std::string(bandName[b]) + " (R)");
		configOutput(OUTPUT_MIX_R, "Mix (R)");
	}

	void process(const ProcessArgs& args) override {
		// 2026-08-21: R 声道不再从主模块输出口 ch1 复制, 改读主模块
		// 专供扩展器的 expander*R_ 字段（主模块连接扩展器时输出口只
		// 写 ch0, 因此 ch1 已无数据）。主模块先处理 → 同一样本读取。
		// 2.6.0: 仅识别完整模块 SpectralDissector（Lite 有独立扩展器）。
		SpectralDissectorModule* left = nullptr;
		if (leftExpander.module && leftExpander.module->model == modelSpectralDissector)
			left = static_cast<SpectralDissectorModule*>(leftExpander.module);

		outputs[OUTPUT_DRY_R].setChannels(1);
		outputs[OUTPUT_DRY_R].setVoltage(left ? left->expanderDryR_ : 0.0f);
		for (int b = 0; b < 10; ++b) {
			outputs[OUTPUT_B1_R + b].setChannels(1);
			outputs[OUTPUT_B1_R + b].setVoltage(left ? left->expanderBandR_[b] : 0.0f);
		}
		// 2.9.0: Mix R（= 完整模块各 band 推子后全求和的 R 声道）
		outputs[OUTPUT_MIX_R].setChannels(1);
		outputs[OUTPUT_MIX_R].setVoltage(left ? left->expanderMixR_ : 0.0f);
	}
};


// 面板: 6HP 纯代码绘制（无 SVG 资产）; 主题跟随左侧完整模块的
// 独立深/浅设置（无左模块/左模块非完整模块时跟随 Rack 全局）。
struct SpectralDissectorRPanel : widget::Widget {
	SpectralDissectorRModule* module = nullptr;

	void step() override {
		if (module) {
			bool dark = settings::preferDarkPanels;
			Module* left = module->leftExpander.module;
			if (left && left->model == modelSpectralDissector)
				dark = static_cast<SpectralDissectorModule*>(left)->panelDark_;
			sdpanel::setModuleDark(module, dark);
		}
		widget::Widget::step();
	}

	void draw(const DrawArgs& args) override {
		const sdpanel::Theme& t = sdpanel::themeFor(module);
		NVGcontext* vg = args.vg;
		nvgBeginPath(vg);
		nvgRect(vg, 0.0f, 0.0f, box.size.x, box.size.y);
		nvgFillColor(vg, t.bg);
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 2.0f, 2.0f, box.size.x - 4.0f, box.size.y - 4.0f, 3.0f);
		nvgStrokeColor(vg, t.panelLine);
		nvgStrokeWidth(vg, 1.5f);
		nvgStroke(vg);
	}
};


struct SpectralDissectorRWidget : ModuleWidget {
	SpectralDissectorRWidget(SpectralDissectorRModule* module) {
		setModule(module);

		auto* panel = new SpectralDissectorRPanel;
		panel->module = module;
		panel->box.size = mm2px(Vec(6.0f * 5.08f, 128.5f));
		setPanel(panel);

		auto addLabel = [&](const std::string& text, float cx, float y, float w, float fontSize) {
			auto* lw = new sdpanel::LabelWidget;
			lw->text = text;
			lw->fontSize = fontSize;
			lw->center = true;
			lw->module = module;
			float h = fontSize * 1.6f;                 // px 高度（与 gen_panel.py 同口径）
			lw->box.pos = mm2px(Vec(cx - w * 0.5f, y));
			lw->box.size = Vec(w * 75.0f / 25.4f, h);
			addChild(lw);
		};

		addLabel("DISSECTOR R", 15.24f, 1.8f, 30.48f, 8.0f);
		addLabel("IN R", 15.24f, 7.6f, 12.0f, 6.5f);
		addInput(createInputCentered<sdpanel::ThemedPort>(
			mm2px(Vec(15.24f, 16.0f)), module, SpectralDissectorRModule::INPUT_R));

		// 2.9.0: 12 个输出（恢复 Mix R; 用户要求）两列 6+6 ——
		//   左列 DRY, 1..5; 右列 6, 7, 8, N(Noise), P(Perc), MIX。
		// 右列相对左列下移半行（与 2.5.0/2.3.0 面板一致）。
		// 面板宽度保持 6HP（高 128.5mm）。
		static const char* leftNames[6] = {"DRY", "1", "2", "3", "4", "5"};
		static const char* rightNames[6] = {"6", "7", "8", "N", "P", "MIX"};
		static const int leftIds[6] = {
			SpectralDissectorRModule::OUTPUT_DRY_R,
			SpectralDissectorRModule::OUTPUT_B1_R,
			SpectralDissectorRModule::OUTPUT_B2_R,
			SpectralDissectorRModule::OUTPUT_B3_R,
			SpectralDissectorRModule::OUTPUT_B4_R,
			SpectralDissectorRModule::OUTPUT_B5_R,
		};
		static const int rightIds[6] = {
			SpectralDissectorRModule::OUTPUT_B6_R,
			SpectralDissectorRModule::OUTPUT_B7_R,
			SpectralDissectorRModule::OUTPUT_B8_R,
			SpectralDissectorRModule::OUTPUT_B9_R,
			SpectralDissectorRModule::OUTPUT_B10_R,
			SpectralDissectorRModule::OUTPUT_MIX_R,
		};
		for (int r = 0; r < 6; ++r) {
			float y = 31.0f + 15.0f * r;
			addOutput(createOutputCentered<sdpanel::ThemedPort>(
				mm2px(Vec(8.0f, y)), module, leftIds[r]));
			addLabel(leftNames[r], 8.0f, y + 5.6f, 8.0f, 6.5f);
			// 右列 6 口相对左列垂直居中（偏移半行 = 7.5mm）; 最下一个为 MIX。
			float ry = y + 7.5f;
			addOutput(createOutputCentered<sdpanel::ThemedPort>(
				mm2px(Vec(22.5f, ry)), module, rightIds[r]));
			addLabel(rightNames[r], 22.5f, ry + 5.6f, 8.0f, 6.5f);
		}
	}
};


Model* modelSpectralDissectorR = createModel<SpectralDissectorRModule, SpectralDissectorRWidget>("SpectralDissectorEXP");


// ============================================================
// Spectral Dissector Lite EXP —— Lite 专用 8 输出 R 扩展器（2026-11-07）
// ------------------------------------------------------------
// 1 输入 + 8 输出（B1..B5 / RES / NOISE / PERC 的 R 声道）, 仅音频 I/O,
// 无参数/CV/灯。连接本扩展器后, Lite 8 个输出口只输出 ch0(L);
// R 声道由 Lite 的 expanderBandR_[8] 字段交给本模块输出（Lite 先处理
// → 同一采样复制, 无额外延迟）。输入方向: 本模块 IN R 已连线时由 Lite
// process 覆盖其 poly ch1。
// ============================================================
struct SpectralDissectorLiteRModule : Module {
	enum InputIds {
		INPUT_R,
		NUM_INPUTS
	};
	enum OutputIds {
		OUTPUT_B1_R,
		OUTPUT_B2_R,
		OUTPUT_B3_R,
		OUTPUT_B4_R,
		OUTPUT_B5_R,
		OUTPUT_RES_R,
		OUTPUT_NOISE_R,
		OUTPUT_PERC_R,
		NUM_OUTPUTS
	};

	SpectralDissectorLiteRModule() {
		config(0, NUM_INPUTS, NUM_OUTPUTS, 0);
		configInput(INPUT_R, "Audio input (R)");
		static const char* outName[8] = {
			"Band 1 (R)", "Band 2 (R)", "Band 3 (R)", "Band 4 (R)", "Band 5 (R)",
			"RES (Band 8, R)", "NOISE (Band 9, R)", "PERC (Band 10, R)"};
		for (int i = 0; i < 8; ++i)
			configOutput(OUTPUT_B1_R + i, outName[i]);
	}

	void process(const ProcessArgs& args) override {
		// 读左侧 Lite 模块的 expanderBandR_[8]（Lite 先处理 → 同一样本）。
		// model 判断 + static_cast（音频线程禁用 dynamic_cast）。
		SpectralDissectorLiteModule* left = nullptr;
		if (leftExpander.module && leftExpander.module->model == modelSpectralDissectorLite)
			left = static_cast<SpectralDissectorLiteModule*>(leftExpander.module);

		for (int i = 0; i < 8; ++i) {
			outputs[OUTPUT_B1_R + i].setChannels(1);
			outputs[OUTPUT_B1_R + i].setVoltage(left ? left->expanderBandR_[i] : 0.0f);
		}
	}
};


// 面板: 6HP 纯代码绘制（无 SVG 资产）; 主题跟随左侧 Lite 模块的
// 独立深/浅设置（无左模块/左模块非 Lite 时跟随 Rack 全局）。
struct SpectralDissectorLiteRPanel : widget::Widget {
	SpectralDissectorLiteRModule* module = nullptr;

	void step() override {
		if (module) {
			bool dark = settings::preferDarkPanels;
			Module* left = module->leftExpander.module;
			if (left && left->model == modelSpectralDissectorLite)
				dark = static_cast<SpectralDissectorLiteModule*>(left)->panelDark_;
			sdpanel::setModuleDark(module, dark);
		}
		widget::Widget::step();
	}

	void draw(const DrawArgs& args) override {
		const sdpanel::Theme& t = sdpanel::themeFor(module);
		NVGcontext* vg = args.vg;
		nvgBeginPath(vg);
		nvgRect(vg, 0.0f, 0.0f, box.size.x, box.size.y);
		nvgFillColor(vg, t.bg);
		nvgFill(vg);
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 2.0f, 2.0f, box.size.x - 4.0f, box.size.y - 4.0f, 3.0f);
		nvgStrokeColor(vg, t.panelLine);
		nvgStrokeWidth(vg, 1.5f);
		nvgStroke(vg);
	}
};


struct SpectralDissectorLiteRWidget : ModuleWidget {
	SpectralDissectorLiteRWidget(SpectralDissectorLiteRModule* module) {
		setModule(module);

		auto* panel = new SpectralDissectorLiteRPanel;
		panel->module = module;
		panel->box.size = mm2px(Vec(6.0f * 5.08f, 128.5f));
		setPanel(panel);

		auto addLabel = [&](const std::string& text, float cx, float y, float w, float fontSize) {
			auto* lw = new sdpanel::LabelWidget;
			lw->text = text;
			lw->fontSize = fontSize;
			lw->center = true;
			lw->module = module;
			float h = fontSize * 1.6f;                 // px 高度（与 gen_panel.py 同口径）
			lw->box.pos = mm2px(Vec(cx - w * 0.5f, y));
			lw->box.size = Vec(w * 75.0f / 25.4f, h);
			addChild(lw);
		};

		// 标题两行 + IN R。
		addLabel("DISSECTOR", 15.24f, 1.8f, 30.48f, 8.0f);
		addLabel("LITE EXP", 15.24f, 6.2f, 30.48f, 7.0f);
		addLabel("IN R", 15.24f, 10.4f, 12.0f, 6.5f);
		addInput(createInputCentered<sdpanel::ThemedPort>(
			mm2px(Vec(15.24f, 19.0f)), module, SpectralDissectorLiteRModule::INPUT_R));

		// 8 个输出两列 4+4: 左列 B1..B4; 右列 B5, RES, NOISE, PERC。
		static const char* leftNames[4] = {"B1", "B2", "B3", "B4"};
		static const char* rightNames[4] = {"B5", "RES", "NOISE", "PERC"};
		for (int r = 0; r < 4; ++r) {
			float y = 40.0f + 20.0f * r;
			addOutput(createOutputCentered<sdpanel::ThemedPort>(
				mm2px(Vec(8.0f, y)), module, SpectralDissectorLiteRModule::OUTPUT_B1_R + r));
			addLabel(leftNames[r], 8.0f, y + 5.6f, 8.0f, 6.5f);
			addOutput(createOutputCentered<sdpanel::ThemedPort>(
				mm2px(Vec(22.5f, y)), module, SpectralDissectorLiteRModule::OUTPUT_B5_R + r));
			addLabel(rightNames[r], 22.5f, y + 5.6f, 8.0f, 6.5f);
		}
	}
};


Model* modelSpectralDissectorLiteR = createModel<SpectralDissectorLiteRModule, SpectralDissectorLiteRWidget>("SpectralDissectorLiteEXP");


void init(Plugin* p) {
	pluginInstance = p;

	// 完整版 + 其 EXP：VCV Library 发布包只包含这两个模块。
	p->addModel(modelSpectralDissector);
	p->addModel(modelSpectralDissectorR);
#ifndef SD_LIBRARY_FULL_ONLY
	// Lite / Lite EXP 是源码内保留的本地/实验模块，**不进 VCV Library 发布包**
	// （用户 2026-12-09 决定：线上只更新完整版与其 EXP）。
	// Library 发布树在 Makefile 里定义 SD_LIBRARY_FULL_ONLY，其 plugin.json
	// 只列 2 个模块。⚠ Rack 的 Plugin::modulesFromJson 要求运行时注册的 model
	// 与 manifest 一一对应（多/少都会抛异常导致插件整体加载失败），所以发布
	// 树的"2 模块"必须同时满足：manifest 2 条 + 本宏生效。
	p->addModel(modelSpectralDissectorLite);
	p->addModel(modelSpectralDissectorLiteR);
#endif
}
