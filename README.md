# Spectral Dissector

VCV Rack 2 module — a high-fidelity port of **Spectral Dissector (Max for Live)** by Xiehuo, tracking the
**26.11.08** M4L revision (log-level ladder + anchor, per-band Stability smoothing, fixed ±1-bin band-input
dilation, LOWPASS cepstral lifter, Band Sharp, Relative, Cepstrum default on).

A real-time 10-band spectral dissector: 4096-point STFT by default (Hann, hop 1024, 4x overlap), zero-latency per-bin HPSS, cepstral noise-floor envelope, and cascade masks split the input into 8 harmonic layers (Band 1–8), the gated residual (Band 9), and percussive content (Band 10). **Percussive content is subtracted from Bands 1–9** (`× (1 − perc_mask)`, 26.09.12), so Band 9 no longer duplicates Band 10; per bin `Σ band_mask[1..9] + perc_mask = 1` and per sample `Σ(band1..9) + Band 10 = input`. **Cepstrum is ON by default** (26.11.08 patcher truth — the device's `version.txt` still says "off" but that line is stale): the cepstral gate is active and Band 9 carries the gated residual; turn **Cepstrum** off to force the gate fully open (Band 9 exactly 0). **Dry** is the full-spectrum STFT reconstruction (Nyquist zeroed) sharing the band pipeline, so Dry and Mix are sample-aligned and null on broadband material; on VCV Dry defaults to **on** (documented deviation: the M4L device defaults to off). The FFT window size can be switched from the right-click menu (1024 / 2048 / 4096 / 8192; still Hann, 4x overlap). Default parameter behavior is verified against the golden model under a **tolerance** criterion (golden A/B compares two independent implementations with `rmsRel < 1e-4`-class criteria, not bit-exact equality; 2.5.0 T5: golden self-test 17/17, frame-level A/B 20/20, per-sample A/B 20/20, independent three-way cross-check 32/32, worst rmsRel ≤1.4e-7 — see `CHANGELOG.md` "Verification (T5)"). The shipping build disables Rack's default `-funsafe-math-optimizations` (see **Build**), so the released dylib keeps IEEE floating-point semantics. **VCV Library package contents:** Spectral Dissector (full module) + Spectral Dissector EXP only. The Spectral Dissector Lite modules exist in the source repository but are not part of this Library release. **Version 2.7.0 adds three output-level offset knobs for Band 8 / Noise / Perc** (VCV extension; −24…+24 dB, default 0 dB = sample-exact unchanged; panel: CEP switch moved below REL, the three new knobs fill the per-band offsets row) **and gives the full module's Blur knob a logarithmic taper**. **Version 2.7.1 fixes the spectrum analyzer's left dB scale labels** (they were clipped at the panel edge and read `0 / 0dB / 0dB`). **Version 2.8.1 makes those labels vertical** (rotated −90°, reading bottom-to-top) and narrows the left scale gutter from **26 px (≈8.8 mm) to 13 px (≈4.4 mm)** — the spectrum plot is ≈4.4 mm wider and the dB scale no longer takes a wide silkscreen strip. **Version 2.9.0 restores the Spectral Dissector EXP's Mix R output** (12 outputs again: Dry R / Band 1–10 R / Mix R; the full module's Mix port still goes mono ch0 while an expander is attached). **Version 2.9.0 also carries the release-preparation pass**: the full module's Perc knob is silkscreened **FOCUS** (Rack parameter name **"Perc Focus"**; the percussive-separation switch keeps the **PERC** label), the PERC / NOISE switch labels now sit directly below their own switches, the shipping build disables unsafe-math, and NaN/Inf input cleaning, an allocation-free reset and the Lite Spacing clamp were added (see `CHANGELOG.md` 2.9.0 "Release preparation" and `docs/36_2.9.0_发布前收口.md`). **Version 2.8.0 changes the two right-column switches**: the **REL** button is removed (**Relative is now always on**), its position becomes a **PERC** switch = **percussive-separation master switch** (VCV extension, default on; off = no perc separation, Band 10 silent, percussive energy stays in Bands 1–9), and the **CEP** switch is relabelled **NOISE** (same Cepstrum/denoise-gate function, default on). Original Max for Live device page: https://caohaoxuan.com/project-template.html?project=spectral-dissector

## I/O

- **Audio IN** — one poly input, `ch0 = L`, `ch1 = R`; mono is duplicated `R = L`.
- **Dry** — poly output, `L/R`. Full-spectrum STFT reconstruction (same Hann/overlap/Nyquist-zero as the bands); at unity gates/gains it nulls against **Mix** sample-exactly, including broadband material.
- **Band 1 … Band 8, Band 9 (Noise), Band 10 (Perc)** — poly outputs, `L/R` each.
- **Mix** — poly output: sum of all bands after the per-band gain faders. Dry is not included.
- **8 CV inputs** — Threshold / Spacing / Band Sharp / Gate / Blur / **Perc Focus** / Detail / Tilt. Each has a bipolar attenuator (-100%…+100%); at knob mid position, +/-10 V reaches the parameter extremes.

## Controls

- **52 parameters**: core DSP controls (Threshold, Spacing, Band Sharp, Tilt, Gate, Blur, **Perc Focus** (panel silkscreen **FOCUS**), Stability, Detail, **Band 1–7 Offset**), **Band 8 / Noise / Perc output-level offsets (2.7.0, VCV extension)**, **Cepstrum master switch (default on; panel button labelled NOISE)**, **Perc separation master switch (2.8.0, VCV extension, default on; panel button PERC)**, Dry switch, 10 band on/off switches, 10 per-band gain faders, 8 CV attenuators. **Relative is always on in 2.8.0** — its old parameter slot is kept hidden as **Relative (fixed on, legacy slot)** only to preserve saved-patch parameter indices (it no longer has any effect). The old **Fall** slot is likewise a hidden **Unused Fall (legacy)** parameter (default 1). Cepstrum / Perc separation / Dry / band on-off are also available from the module right-click menu; the panel has **NOISE** (Cepstrum) and **PERC** (separation) toggles.
- **Perc Focus (2.9.0 panel rename)**: the full module's former **Perc** knob is silkscreened **FOCUS** and its Rack parameter display name is now **"Perc Focus"** (user decision 2026-12-09: "旋钮改名为FOCUS 开关不改"). Parameter ID, range (1–10, default 1.5) and DSP semantics (`perc_focus`) are unchanged, so saved patches are unaffected. The **PERC** switch is unchanged — it is the percussive-separation master switch (2.8.0), not the renamed Perc Focus knob.
- **Blur knob taper (2.7.0)**: the full module's Blur knob uses a **logarithmic taper** (`ThemedLogKnob`) — pointer/drag travel only; the saved value, default (0.05) and CV semantics are unchanged. Stability and Spacing use the M4L ranges (100–600 ms default 300, 0–24 dB default 6.0). **Spacing range note**: the knobs/CV run 0–24 dB, but the DSP (M4L `gen~` contract) clamps to **1–12 dB per harmonic doubling**; since 2.9.0 that clamp lives in the shared engine (`MaskGen::beginFrame`).
- **Band 8 / Noise / Perc output-level offsets (2.7.0, VCV extension)**: the three small knobs in the per-band offset row above the Band 8, Noise and Perc columns are −24…+24 dB output-level trims applied **after the OutputGate and the per-band gain fader** (in series with the fader). They are documented as a VCV extension: the M4L device has only **Band 1–7 offsets** (log-ladder threshold offsets, unchanged here) because Band 8 is the residual and Bands 9/10 are the gated noise / percussive masks, which have no ladder threshold. **Default 0 dB is skipped ⇒ existing patches and all default-parameter output are bit-exact unchanged** (`plugin/test/run_off_trim_check.sh`). **Panel (2.9.0)**: the row of ten knobs at y = 64 mm is intentionally not silkscreened (its meaning is documented here instead): the seven Band 1–7 knobs are the M4L log-ladder threshold offsets, and the three Band 8 / Noise / Perc knobs are output-level trims.
- **Band Sharp** (1–10, default 6; formerly the *Focus* slot) sets the cascade steepness; the denoise-gate slope is now fixed at 1.0, so Band Sharp no longer affects the gate. **Stability** (100–600 ms, default 300; formerly the *Rise* slot) is the release time of the per-bin band-input smoothing (fixed 40 ms attack). **Relative** (fixed on since 2.8.0 — the panel REL button was removed) makes the log ladder follow the loudest partial of the current frame, with Threshold acting as a trim. **Detail** (default 0.95) controls the cepstral lifter, which is a **low-pass lifter computed in 512-point blocks** (the Max default length of a parameterless `ifft~`/`fft~` inside a `pfft~` subpatch, verified by a Max probe; the two transforms add a **2-block MSP stream delay**): `M = spesize = FFT size / 2 = 2048`, `A = 1 + (1 − detail) · 0.25 · M` (default 26.6). With the default Detail **only bins 512–1023 have a non-trivial envelope** — built from the previous frame's block 3 (bins 1536–2047) — while bins 0–511, 1024–1535, 1536–2047 and Nyquist use `env = 1.0`; the cepstral gate therefore degenerates to the absolute-magnitude gate outside bins 512–1023, exactly like the device. Inside such a block, `fft~` runs in real mode and its output frame is **packed-Im**: `env[m] = exp(Re F(m))` for offsets 0–256 and `env[m] = exp(Im F(m))` for offsets 257–511 (`F = FFT(y)` full complex) — at detail 0/1 the block is symmetric so the imaginary part is zero and the tail is exactly 1.0, while at the default Detail the tail is `exp(Im) ≠ 1` (matches real-device env captures). (Documented numerical deviation **D5**: the log input uses a per-frame relative floor instead of M4L's `0 → −inf`; it only affects bins more than −100 dB below the frame peak.)
- **Cepstrum**: on (default) keeps the cepstral denoise gate active; turning it off forces `denoise_gate = 1` (Gate knob inert, Band 9 exactly 0) with a 10 ms per-bin ramp. **Band 9 (Noise) is exactly 0 only when Cepstrum is off**; with the default (on) it carries the gated residual.
- Built-in spectrum analyzer: click the legend chips at the bottom to show/hide band layers in the analyzer (audio routing is not affected); right-click the analyzer to switch log/linear scale. The left **dB scale is drawn live by the analyzer widget** (`nvgText`, rotated −90°; the panel SVG only carries a static placeholder), not silkscreened into the panel: 0dB at top, −40dB middle, −80dB bottom (`1 / 0.5 / 0` in linear mode) in a narrow 13 px gutter (2.8.1).
- Dark and light panels: right-click the module and toggle **Panel theme → Use dark panels**. The setting is per-module and saved with the patch; it does not change Rack's global panel theme.
- FFT window size: right-click the module (or the analyzer) and choose **FFT window size → 1024 / 2048 / 4096 / 8192**. Default is 4096 (original behavior). The choice is saved with the patch.

### Upgrading from 2.4.0 (parameter migration)

- **Focus → Band Sharp**: same parameter slot/index, but the meaning changed. Old patches that saved
  Focus = 1.0 now load as Band Sharp 1.0 = the *softest* setting; loudness/band separation will differ.
  This cannot be migrated automatically (it is a deliberate 26.11.08 semantic change).
- **Rise → Stability**: same slot, but the range changed from 0–5 ms to **100–600 ms**. Old saved values
  are clamped to `[100, 600]` (M4L does the same); a previously near-instant release now becomes at least
  100 ms. New instances default to 300 ms.
- **Fall → Unused Fall (legacy)**: knob removed; the parameter slot is kept hidden with value 1 and does
  nothing. The saved value is harmless.
- **Relative** is appended at the very end of the parameter list (new in 2.5.0); older patches get the
  new default **on**.
- **Cepstrum** default flipped 0 → 1 (on): old 2.3.0 patches that never stored this switch now load with
  the gate active; 2.4.0 patches keep their saved value.
- Defaults that changed without a slot/name change: Threshold 0 → **−3**, Spacing 5.0 → **6.0**
  (now dB per harmonic doubling), Gate 1.0 → **1.75**, Detail 1.0 → **0.95**.
- Unchanged: FFT size/hop/window, HPSS, perc subtraction, Synth, OutputGate 100 ms, 22-channel mapping,
  Dry reconstruction, VCV extensions (FFT-size switch / 8 CV+attenuators / per-band gains / analyzer),
  and Dry's default-on (VCV deviation since 2.0.0).

### Upgrading to 2.7.0

- **Band 8 / Noise / Perc output-level offsets** are appended at the very end of the parameter list
  (`PARAM_OFF8/9/10`, after `PARAM_ANCHOR`), so the parameter indices of every older saved patch are
  unchanged. Older patches load with the new offsets at **0 dB**, so they sound and render **exactly** as
  before (`plugin/test/run_off_trim_check.sh` asserts the 0 dB path is bit-exact).
- The full module's **Blur** knob changed to a **logarithmic taper** (UI-only);
  saved values, default (0.05) and CV semantics are unchanged. If you re-open a patch, the Blur pointer may
  appear at a different angle than in 2.6.1 — that is the new taper, not a value change.
- Panel: the **CEP** switch moved directly under **REL**, and the three new offset knobs fill the previously
  empty per-band offsets of Band 8 / Noise / Perc. No other control moved; panel positions are UI-only.

### Upgrading to 2.8.0

- **REL button removed; Relative always on.** The old `PARAM_ANCHOR` slot (index 47) is kept only for saved-patch
  index compatibility and is clamped to 1 on load; it no longer has any effect on the DSP or a UI control.
- **New PERC switch = percussive-separation master switch** (new parameter appended at the very end, index 51;
  default **on**). On = identical to 2.7.x (bit-exact); off = the HPSS percussive branch is bypassed: **Band 10
  silent, Bands 1–9 carry the full spectrum** .
- **CEP button relabelled NOISE** (silkscreen only; still the Cepstrum / denoise-gate switch, default on).
- Panel: the three switches row now reads **PERC** (top, former REL position) and **NOISE** (below it). No
  other control moved.

## Spectral Dissector EXP (right-channel expander)

Place **Spectral Dissector EXP** directly to the right of **Spectral Dissector**; the two modules link
automatically.

- **IN R** — mono audio input for the right channel. When connected, it overrides `ch1` of the main module's poly audio input. When unconnected, the main module keeps its normal input semantics (poly `ch1`, or mono `R = L`).
- **Main outputs become mono when the expander is attached**: all 12 outputs of the full module (Dry / B1–B10 / Mix) output **ch0 (L) only**. The right channel moves to the expander.
- **12 mono outputs** — the right channel of the main module's processed outputs, in the same order as the main module's ports: **Dry R**, **Band 1 R … Band 10 R**, **Mix R**. (Mix R was removed in 2.6.0 and **restored in 2.9.0** on user request.) The full module's Mix output remains on the main module (mono ch0 when an expander is attached).
- **Processing-order note**: the right-channel data reaches the expander through the main module's internal fields (`expanderBandR_[]`, `expanderMixR_`), so it relies on Rack processing the main module **before** the expander within the same sample. The normal left-to-right chain always satisfies this; in the extreme case where Rack processed them in the opposite order, the expander's R outputs could lag by one sample. Documentation note only — no behaviour change.
- Remove the expander and the main module returns to its normal 2-channel poly outputs (`ch0 = L`, `ch1 = R`).
- Audio only: no parameters, CV inputs, or lights. The expander copies voltages; it runs no DSP of its own and adds no processing latency relative to the main module's own outputs.

## Install

- **Current release: macOS arm64** (Rack 2.6+, Apple Silicon). This repository has no Windows/Linux build.
- If the plugin is published in the **VCV Library**, subscribe to it from the Library; otherwise download the
  `.vcvplugin` package from the **GitHub Release** page and unpack/install it into Rack 2's `plugins-mac-arm64`
  folder.

## Build

```bash
# 本仓库源码位于仓库根目录；把 Rack SDK 放到 ../sdk（或自行指定 RACK_DIR）
PATH=/opt/homebrew/bin:$PATH make RACK_DIR=../sdk
PATH=/opt/homebrew/bin:$PATH make RACK_DIR=../sdk dist
```

`make dist` requires `tar`, `zstd`, and macOS `rsync`.

The shipped build appends `-fno-unsafe-math-optimizations` (see `Makefile`) after the Rack SDK's default
`-funsafe-math-optimizations`: both flags appear on the command line and the `-fno-` form, being last, wins.
This keeps **IEEE floating-point semantics** in the released dylib, which is what makes the golden A/B
evidence apply to the shipped binary.

## Verification

2.9.0 verification (2026-12-09, after a clean build):

- **Build**: `rm -rf build plugin.dylib && make RACK_DIR=../sdk -j8` → **exit 0, 0 warnings, 0 errors**;
  shipping flags include `-fno-unsafe-math-optimizations` (see **Build** above).
- **Regression — 18/18 `plugin/test/run_*.sh` scripts exit 0** (clean build): 12 quick assertion suites
  (**272 `[PASS]`**: off_trim 26 / m261108 37 / perc_split 11 / dry (rc) / host_tree 61 / lite_sum 5 /
  p5_unit 23 / r_expander 40 / hpss_switch 18 / perc_ab 9 / click 3 / fft_sizes 39) + `run_ab.sh` 20/20 PASS +
  `run_ab_stream.sh` 20/20 PASS + `run_ab_prodflags.sh` 20/20 PASS (golden and plugin driver both rebuilt with
  the shipping flags) + `run_cep_check.sh` 26 PASS + `run_sr_long.sh` 3×600 s PASS (worstRel 1.45e-7) +
  `run_bench.sh` (performance measurement only, no assertion, rc 0).
- **Golden comparison**: golden A/B uses **tolerance criteria** (e.g. `rmsRel < 1e-4`; the golden model and the
  plugin are independent implementations), so results are **numerically equivalent within tolerance** — not a
  claim of bit-exact / sample-exact equality. The old (fast-math) dylib is not used as an exactness reference.
- **Rack**: Rack 2.6.6 headless loads the plugin into an isolated user dir (`Loaded plugin Xiehuo 2.9.0`,
  exit 0, 0 error/fatal) and renders all four module panels; the 2.9.0 panel screenshots were checked for the
  FOCUS label, the two new row labels, PERC / NOISE label ownership and the author-signature spacing.
- **CPU** (`run_bench.sh`, performance measurement only): 48 kHz, ≈0.282–0.289 µs/sample/instance at 1×/4×/8×
  FFT sizes ≈ **1.4 %** of one core.

## Changelog

See `CHANGELOG.md`.

## License

GPL-3.0-or-later. See `LICENSE` for the full GPLv3 text.

Original device reference: Spectral Dissector 26.11.08 (Max for Live; log-level ladder + anchor, Stability
smoothing, Band Sharp, Relative, LOWPASS cepstral lifter, Cepstrum default on), by the same author.
The previous release tracked the 2026-11-02 revision (see `CHANGELOG.md` 2.4.0 and `docs/17`).

> **FFT size 扩展**：右键可切换 1024/2048/4096/8192（M4L 固定 4096）。1024（单块）时倒谱流延迟模型退化，按 same-frame 处理（VCV 扩展选择，不参与 M4L 对拍）。
