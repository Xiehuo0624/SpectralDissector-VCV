# Changelog

> **VCV Library package note (from 2.9.0):** the Library package contains **Spectral Dissector** (full module)
> and **Spectral Dissector EXP** only. The Spectral Dissector Lite / Lite EXP modules remain in the source
> repository but are not part of the Library release; building the repository without `SD_LIBRARY_FULL_ONLY`
> produces all four modules (development build).

> **VCV 扩展说明**：FFT size 右键切换（1024/2048/4096/8192）是 VCV 版扩展，M4L 固定 4096。其中 1024（numBlocks=1）时 Cepstrum 的 O1-b 流延迟模型退化，插件按 `kSameFrame`（同帧块）处理；M4L 真机只有 4096，该分支不参与对拍。

## 2.9.0 — 2026-12-09

**Spectral Dissector EXP gets its Mix R output back** (user request: "新版 exp 的 mix 怎么不见了 加回来").

- **Restored the `Mix R` output on the full module's expander** (removed in 2.6.0). The EXP is back to
  **12 mono outputs**: **Dry R**, **Band 1 R … Band 10 R**, **Mix R** (IDs 0–10 unchanged; Mix R is appended
  as output 11, so patches saved with 2.6.0–2.8.1 load unchanged).
- The main module again publishes its right-channel Mix (`expanderMixR_`) to the expander when an EXP is attached;
  the main module's own **MIX** port keeps its documented behaviour (mono `ch0` while an EXP is attached, 2-channel
  poly otherwise). No DSP change: Mix R is the same sum of the per-band gain stages as before 2.6.0.
- EXP panel: two columns of six outputs again — left `DRY / 1–5`, right `6, 7, 8, N, P, MIX` (MIX is the last
  label; panel stays 6 HP × 128.5 mm).
- **Patch compatibility**: output count 11 → 12, new output appended at the end; old patches (11 outputs) load
  without warnings, and 2.3.0-era patches that referenced the old Mix R output work again.
- **Verification**: clean build 0 warnings; `run_host_tree` (EXP 12 outputs / 13 ports / 1 MIX label / runtime
  copy check includes `expanderMixR_`) and `run_r_expander_check` (12 outputs incl Mix R) updated and PASS;
  full regression 12/12 scripts (pre-release-preparation; final **18/18** after the pass below) + golden
  frame-level and stream A/B PASS (audio path unchanged at default settings).
  Evidence: `docs/35_2.9.0_EXP_MixR恢复.md`.
- **Status**: built and installed into the local Rack system directory on user approval (2.8.1 backed up).

### Release preparation (same 2.9.0, 2026-12-09)

Release-readiness pass on top of the Mix R restore; **version stays 2.9.0** (not yet released). No DSP change
at default settings — panel, build flags and robustness only.

- **Panel — Perc knob renamed FOCUS** (user decision 2026-12-09: "旋钮改名为FOCUS 开关不改"): the full
  module's `Perc` knob is silkscreened **FOCUS** and its Rack parameter display name is now **"Perc Focus"**
  (`configParam(PARAM_PERC, ..., "Perc Focus")`); parameter ID, range and M4L `perc_focus` semantics are
  unchanged. The **percussive-separation master switch keeps the PERC label** (2.8.0 semantics untouched).
- **Panel — switch-label ownership**: the `PERC` / `NOISE` labels moved directly below their own switches
  (PERC y 40.5 → **37.5 mm**, NOISE y 56.5 → **53.0 mm**), removing the "PERC label sits between the two
  switches" ambiguity.
- **Panel — author signature**: `Xiehuo` tightened to x **65.6 mm**, sitting directly beside `泻火` (previous 65.5 mm overlapped it).
- **Panel layout**: `layout.json` keeps **100 widgets** (no widget added/removed; 39 ParamWidgets / 21 ports /
  10 LEDs / 64 HP × 128.5 mm / SVG 380 px unchanged). `panel_layout.inc`, dark/light SVGs and `layout.html`
  regenerated from `gen_panel.py` + `layout.html.tpl` (reproducible, byte-identical). Rack 2.6.6 headless
  screenshots re-checked (FOCUS label, PERC/NOISE label ownership, signature spacing, all four module panels).
- **Build flags — unsafe-math disabled**: `plugin/Makefile` now appends
  `EXTRA_FLAGS += -fno-unsafe-math-optimizations`, overriding the Rack SDK's default
  `-funsafe-math-optimizations` (both appear in the build log; the `-fno-` form is last and wins). Reason: the
  golden-comparison contract relies on **IEEE floating-point semantics** — unsafe-math allows
  reassociation/reciprocal approximations. Clean build: **exit 0, 0 warnings / 0 errors**; dylib **263,248 B**,
  SHA-256 **`efa6027d…`** (artifact identifier only; no reproducible-build claim — `LC_UUID`/`OSO` change on
  rebuild, only relinking the same `.o` objects reproduces it).
- **Input robustness — NaN/Inf cleaning**: the `process()` entry of the full module and Lite now maps
  **non-finite inputs to 0** (audit: one injected NaN permanently polluted all stateful DSP — 90,790/91,200
  samples non-finite, no self-recovery). The finite-input path is unchanged.
- **Lite Spacing clamp moved into the shared engine** (`MaskGen::beginFrame`, **1–12 dB/harmonic doubling**):
  previously only the full module clamped at the module layer, so Lite could diverge from M4L/the full module
  at Spacing < 1 or > 12. Default 6.0 and full-module output unchanged.
- **Allocation-free reset**: `onReset()` now only sets an atomic flag; `process()` calls the new
  `DspEngine::resetState()` on the next sample (equivalent to `configureFftSize()`, **no pffft plan rebuild**).
  The old path ran `prepare()` under the engine's exclusive lock, rebuilding 45 pffft plans and re-allocating
  ≈6 MiB (≈0.64 ms). Parameter reset is still done by Rack's base class; audio behaviour unchanged.
- **Docs**: README adds the EXP R-channel processing-order caveat (R data travels through the main module's
  internal fields and relies on Rack processing the main module first within a sample; the opposite order
  could lag R by one sample — documentation only), the analyzer dB-scale note (drawn live by the widget, not
  silkscreened), the Spacing UI 0–24 vs DSP 1–12 disclosure, and tolerance-based golden wording.
  Evidence: `docs/36_2.9.0_发布前收口.md`.
- **Verification chain**: `run_click_check.sh` now has **real assertions** and fails via exit code (A threshold
  step: finite + ratio < 2.0 + jump < 0.05; B band fade-in: finite + < 0.02; C dry step: finite + < 0.3,
  D15 documented step) — **3/3 PASS** (measured ratio 1.25, B 0.0101, C 0.184). New
  `plugin/test/run_ab_prodflags.sh` rebuilds golden and plugin driver with the shipping flags
  (`-O3 -fno-unsafe-math-optimizations`) and runs a frame-level A/B: **20/20 PASS** (outputs in
  `plugin/test/out_prod/`; test artifacts, not part of the release). **Full 2026-12-09 regression after clean
  build: 18/18 `run_*.sh` exit 0** = 12 quick assertion suites (**272 [PASS]**: off_trim 26 / m261108 37 /
  perc_split 11 / dry (rc) / host_tree 61 / lite_sum 5 / p5_unit 23 / r_expander 40 / hpss_switch 18 /
  perc_ab 9 / click 3 / fft_sizes 39) + `run_ab` 20/20 + `run_ab_stream` 20/20 + `run_ab_prodflags` 20/20 +
  `run_cep_check` 26 PASS + `run_sr_long` 3×600 s PASS (worstRel 1.45e-7) + `run_bench` (performance only,
  rc 0; 48 kHz 1×/4×/8× ≈0.282–0.289 µs/sample/instance ≈1.4 % of one core). Rack 2.6.6 headless:
  `Loaded plugin Xiehuo 2.9.0`, exit 0, 0 error/fatal, four module screenshots.
- **Wording**: golden A/B is a **tolerance** comparison (golden and plugin are independent implementations;
  `rmsRel < 1e-4`-class criteria) and the old dylib was a fast-math build, so docs now say "numerically
  equivalent (within tolerance) / golden A/B PASS" instead of "sample-exact" / "bit-exact" (except
  same-binary identity assertions explicitly scoped to a test build).
- **Status**: **released** — this clean build is packaged as `Xiehuo-2.9.0-mac-arm64.vcvplugin` (macOS arm64;
  package SHA-256/size recorded in `docs/36` §3), committed and pushed as `v2.9.0` (GitHub `main` + tag, with the
  macOS package attached to the GitHub Release), and the **VCV Library update has been submitted for review**
  (`VCVRack/library` #947). The Lite modules are intentionally excluded from the Library package. Remaining:
  handoff-package regeneration and co-author confirmation.

## 2.8.1 — 2026-12-09

Spectrum-analyzer dB-scale labels are now **vertical** (display-only; no audio/DSP/parameter/panel-layout change).

- **User feedback**: "完整版频谱仪左侧的 dB 单位是否可以把字纵向标注，现在左侧丝印部分太宽了" ⇒ the
  analyzer's left dB-scale gutter was narrowed from **26 px (≈8.8 mm) to 13 px (≈4.4 mm)** and the three
  labels (`0dB` / `-40dB` / `-80dB`, or `1` / `0.5` / `0` in linear mode) are now **rotated −90°** (reading
  bottom-to-top, standard left-axis style) with `nvgTranslate`/`nvgRotate`; top/bottom labels are inset by
  half their rotated length so nothing is clipped. The spectrum area becomes **13 px (≈4.4 mm) wider**
  (≈129.8 → ≈134.2 mm) and the frequency grid shifts accordingly.
- Static analyzer grid in the generated panel SVGs (`gen_panel.py`) and the designer preview
  (`layout.html(.tpl)`) use the same 13 px gutter (the runtime widget paints over the static placeholder;
  this keeps the designer/documentation previews consistent).
- **No changes** to audio path, DSP, parameters (still 52), panel-layout JSON (100 widgets) or Lite/EXP.
- **Verification**: clean Rack SDK build 0 warnings; all 12 plugin/test regressions + golden frame-level and
  per-stream A/B PASS (display-only ⇒ audio bit-exact unchanged); Rack 2.6.6 headless screenshot inspected:
  labels render vertically at x 17–21 px (inside the analyzer, left of the grid start x = 27 px), text extents
  are clearly vertical (h ≈ 16–17 px vs w ≈ 5 px), grid lines start 13 px earlier than in 2.8.0.
- **Status**: built (263,248 B, SHA-256 `ad252d7a…`) and installed into the local Rack system directory on
  user approval (2.8.0 backed up to `tmp/backup_system/auto-2.8.0-20261209-021742`).

## 2.8.0 — 2026-11-15

Full-module panel switch round (user request; no audio-path change at default settings).

- **REL button removed — Relative is now always on** (user: "取消 Relative 按钮 Relative 默认开").
  The old `PARAM_ANCHOR` slot (index 47) is kept hidden as **Relative (fixed on, legacy slot)** only for
  saved-patch parameter-index compatibility: `dataFromJson` clamps old saved `0` values to `1`, the DSP always
  writes `anchorOn = true`, and the right-click menu no longer offers a Relative item.
- **New PERC switch (former REL position) = percussive-separation master switch** (VCV extension; user:
  "Relative 按钮改成 Perc 按钮"). New parameter `PARAM_PERC_ON` appended at the very end (**index 51**,
  `NUM_PARAMS` 51 → **52**), default **on**. On = identical to 2.7.x (**bit-exact**); off = the HPSS
  percussive branch is bypassed: **Band 10 silent, Bands 1–9 carry the full spectrum** (same semantics as the
  Lite module's HPSS switch; smooth ~10 ms per-bin crossfade, energy conservation preserved). Also reachable
  from the module right-click menu ("Perc separation").
- **CEP button relabelled NOISE** (user: "Cep 按钮改名为 Noise"). Silkscreen only — the switch still controls
  the **Cepstrum / denoise gate** (default on; off = gate fully open, Band 9 exactly 0). Right-click menu item
  reads "Cepstrum (noise gate; panel NOISE)".
- Panel layout: the right column now reads STABILITY knob → **PERC** switch → **NOISE** switch (same positions
  the old REL/CEP switches occupied: y = 32 / 48 mm); no other control moved; `layout.json` widget count stays
  100, panel ParamWidget count stays 39.
- **Patch compatibility**: full module 51 → 52 parameters, new switch appended at the end (all old indices
  0..50 unchanged). Old patches load with Relative forced on (as requested) and perc separation on (default) ⇒
  audible behaviour unchanged; only a previously-saved Relative = off patch now behaves with Relative on.
- **Verification**: clean Rack SDK build 0 warnings; full regression PASS (`run_dry_check` extended for the
  PERC/Relative wiring and legacy-slot migration, `run_host_tree` extended for 52 params / PERC switch,
  `run_off_trim_check` updated for index 51, plus m261108 / perc_split / lite_sum / p5_unit / r_expander /
  hpss / perc_ab / click / fft_sizes); golden frame-level A/B (`run_ab.sh`) and per-sample stream A/B
  (`run_ab_stream.sh`) PASS ⇒ default-path audio bit-exact. Evidence: `docs/32_2.8.0_PERCNOISE开关与Relative固定开.md`.
- **Status**: built and installed into the local Rack system directory on user approval (2.7.1 backed up).

## 2.7.1 — 2026-11-15

Spectrum-analyzer axis-label fix (full module only; no audio/DSP/parameter changes).

- **Fixed: the analyzer's left-hand level labels showed as `0` / `0dB` / `0dB` instead of
  `0dB` / `-40dB` / `-80dB`.** Root cause: the three labels were right-aligned at `specX - 3` with the
  spectrum area starting at `specX = 2 px`, i.e. at x = −1 inside the widget — outside the widget and
  outside the panel's left edge, so the panel framebuffer clipped everything except the right end of each
  string (`"0"`, `"0dB"`, `"0dB"`). Fix: the analyzer now reserves a **26 px left dB-scale gutter**
  (`axisW`); the spectrum/frequency grid shifts right accordingly and the labels are drawn fully inside
  the widget. Label positions now follow the real scale mapping (−80…0 dB ↔ bottom…top): **`0dB` top,
  `-40dB` middle, `-80dB` bottom**; the horizontal level grid is 3 lines at 25 / 50 / 75 % (−20 / −40 /
  −60 dB) so the middle line lines up with `-40dB`. In **linear** scale mode the axis now reads
  `1 / 0.5 / 0` instead of misleading dB labels.
- Also synced the static analyzer grid in the generated SVGs (`gen_panel.py`) and the designer preview
  (`layout.html(.tpl)`) with the new gutter/3-line geometry.
- **No changes** to audio path, DSP, parameters, panel layout JSON or the Lite/EXP modules.
- **Verification**: clean build 0 warnings; all plugin/test regressions PASS (host_tree / p5_unit /
  m261108 / perc_split / dry / lite_sum / r_expander / hpss / off_trim / fft_sizes / perc_ab /
  click); Rack 2.6.6 headless module screenshot inspected with pixel-level label-extents check (all three
  labels fully inside the analyzer, widths consistent with 3/5/5 glyphs). Evidence:
  `docs/31_2.7.1_分析仪dB刻度修复.md`.
- **Status**: installed into the local Rack system directory on user approval (2.7.0 backed up).

## 2.7.0 — 2026-11-15

Panel/parameter round for the full module (VCV extensions, defaults sample-exact unchanged).

- **Band 8 / Noise / Perc output-level offset knobs (new, VCV extension)**: three small knobs were added
  in the per-band offset row above the Band 8, Noise and Perc columns (panel row y = 64 mm, x = 279 / 297 /
  315 mm). Each is a **−24…+24 dB output-level trim applied after the OutputGate and the per-band gain
  fader** (`DspParams::off[7..9]`); the M4L `off1..7` ladder-threshold offsets are untouched. M4L itself has
  only Band 1–7 offsets: Band 8 is the residual (no threshold) and Bands 9/10 are the gated noise and
  percussive masks, so for these three bands the offset is defined as an output level trim. **Default 0 dB is
  skipped ⇒ all existing outputs are bit-exact unchanged** (verified in `plugin/test/run_off_trim_check.sh`).
- **Panel layout**: the **CEP** (Cepstrum) switch moved directly below the **REL** (Relative) switch
  (x = 315 mm, y = 48 mm; label at y = 56.5 mm), and the three new offset knobs fill the previously empty
  offsets of Band 8 / Noise / Perc. No other control moved.
- **Blur knob taper now matches the Lite module**: the full module's Blur knob uses the same **logarithmic
  taper** (`ThemedLogKnob`, pointer/drag travel only — saved value, default 0.05 and CV semantics unchanged).
  Stability / Spacing already matched Lite (100–600 ms default 300, 0–24 dB default 6.0).
- **Parameters**: 48 → **51** for the full module. `PARAM_OFF8/9/10` are appended at the very end of the
  parameter list (after `PARAM_ANCHOR`) so saved-patch parameter indices are unchanged; old patches load with
  the new offsets at their 0 dB default and therefore sound identical. Lite/EXP modules are unchanged.
- **Verification**: `run_off_trim_check.sh` (new: default bit-exact identity, −6.0206 dB = ×0.5 per band with
  the other bands/dry bit-exact, module-level wiring, parameter-index compatibility), plus
  `run_m261108_check.sh`, `run_perc_split_check.sh`, `run_dry_check.sh`, `run_host_tree.sh`,
  `run_lite_sum_check.sh`, `run_p5_unit.sh`, `run_r_expander_check.sh`, `run_hpss_switch_check.sh`,
  `run_perc_ab_check.sh`, `run_click_check.sh`, `run_fft_sizes.sh` all PASS; golden frame-level A/B
  (`run_ab.sh`) and per-sample stream A/B (`run_ab_stream.sh`) PASS; Rack SDK build **0 warnings**.
  Old 2.6.1 (48-param) and 2.3.0 (46-param) patches load cleanly in Rack 2.6.6 (`exit 0`, no errors).
  Evidence: `docs/30_2.7.0_完整版面板与offset收口.md`、`tmp/verify_270/VERIFY_270.md`.
- **Status**: built (262,960 B, SHA-256 `ae753b4b…`) and **overwritten into the local Rack system directory**
  on user approval 2026-11-15 (old 2.6.1 backed up to `tmp/backup_system/auto-2.6.1-20261115-112439`; the
  running Rack must be fully restarted to load it). Not committed/pushed; **packaged for release** in the
  release-preparation pass below (2026-12-09).

## 2.6.1 — 2026-11-08

Lite output-semantics fix ("early fold" residual); full module / parameters / expanders unchanged.

- **Spectral Dissector Lite — RES output redefined**: RES is now **engine Band 6 + Band 7 + Band 8
  summed** (the harmonic part is split into **6 bands: Band 1–5 + RES**) instead of Band 8 alone
  (2026-11-08 user decision). Consequence: the 8 Lite outputs now sum **exactly** to the delayed dry
  (settled OutputGate, band gains 1.0). Previously the sum was `delayed dry − B6 − B7` — measured
  **11.46% RMS** on a 110 Hz saw harmonic series (B6+B7 = 1.31% of dry energy), i.e. not a "−122 dB"
  approximation. No engine/DSP, parameter, full-module or EXP changes; Lite EXP's `RES R` carries the
  same new signal.
- **Verification**: new `plugin/test/run_lite_sum_check.sh` — A) engine scope: old 8-output map
  rmsRel 1.146e-1 vs new map 4.9e-8; B) module scope: `SpectralDissectorLiteModule` 8 outputs vs a
  reference `DspEngine` Dry (same params/input) rmsRel **4.9e-8**. Regressions:
  `run_perc_split_check.sh`, `run_dry_check.sh`, `run_host_tree.sh`, `run_m261108_check.sh` all PASS;
  plugin builds with the Rack SDK (0 warnings).
- **Docs**: `docs/20` (2026-11-08 revision note), `docs/25` §3.2/§5.3/§7.5, README, `plugin.json` (2.6.1).
- **Status**: not packaged / not installed / not pushed (awaiting user approval).

## 2.6.0 — 2026-11-07

Adds a second, simplified module — **Spectral Dissector Lite** — plus a dedicated 8-output right-channel
expander for it, alongside the unchanged full **Spectral Dissector** (whose own EXP loses its Mix R output).

New module **Spectral Dissector Lite** (`SpectralDissectorLite`, 14 HP):
- **Controls**: Blur (0.001–0.5, default 0.05; **logarithmic knob taper**, UI-only — saved value/default/CV
  semantics unchanged), Stability (100–600 ms, default 300) and **Spacing** (0–24 dB, default 6.0;
  level-ladder spacing that re-allocates content across Bands 1–8), each with a bipolar CV attenuator and a
  CV input; **Cepstrum** switch (default on; panel silkscreen `N` = Noise); **HPSS** switch (default on).
  8 parameters / 4 inputs.
- **All other parameters fixed at the M4L 26.11.08 runtime defaults** (not saved in the patch): Perc 1.5,
  Threshold −3 dB, **Gate 1.75**, Band Sharp 6, Tilt 0, Detail 0.95, offsets 0, Relative always on,
  Dry always on, all bands on, band gains 1.0. (Gate was briefly exposed during development but its audible
  effect proved too limited in the Lite context; Spacing is exposed instead.)
- **I/O**: 1 poly audio input (ch0 = L, ch1 = R; mono R = L) + **8 poly outputs — Band 1–5, RES
  (=Band 8 residual), NOISE (=Band 9), PERC (=Band 10)**; 8 band activity lights. **No Dry output and no
  Mix output**; Band 6/7 are computed internally but not exposed (hardware-parity 8-output set: B1–B5 +
  residual + noise + perc, 99.5% energy coverage). No analyzer screen, no band gain faders, no offsets.
- **HPSS on/off**: on = the M4L-default HPSS; off bypasses the harmonic/percussive split (harmonic path =
  raw per-frame magnitude, percussive mask = 0 ⇒ Band 10 silent, Bands 1–9 carry the full spectrum),
  ≈10 ms per-bin crossfade, energy conservation preserved.
- Right-click: panel theme (dark/light) and FFT window size (1024 / 2048 / 4096 / 8192, saved with the
  patch).
- Why Blur is kept and Perc is not: a quantitative sweep (docs/20 §2.4; six representative material
  classes × 6 Blur × 5 Perc settings) shows Blur dominates the harmonic-leakage ↔ percussive-separation
  tradeoff (0.05 → 0.1 makes tonal/voice material 8–23 dB cleaner in Band 10), while Perc mainly sets the
  percussive level. Lite keeps the useful fine control and fixes Perc at the M4L factory default 1.5.
- 14 HP panel; silkscreen `N` = noise (Cepstrum switch), `HPSS` = HPSS on/off.

Existing modules:
- **EXP**: Mix R output removed (**12 → 11 outputs**: Dry R + Band 1–10 R). The full-module expander now
  serves only the full **Spectral Dissector** again (the temporary Lite linkage was removed — Lite has its
  own expander).
- **New module `SpectralDissectorLiteEXP` — Spectral Dissector Lite EXP**: right-channel breakout for
  **Spectral Dissector Lite** (1 mono **IN R** + **8 mono outputs: Band 1–5 R, RES R, NOISE R, PERC R**;
  audio only, no parameters/lights; panel theme follows the Lite module).
- **Spectral Dissector (full)**: parameters, ports, DSP and panel unchanged; its Mix output remains.
- `plugin.json` version → **2.6.0** (4 modules).

Compatibility / notes:
- Lite is a **new module** — existing patches keep using the full module. The only breaking changes are on
  the expanders: the full module's EXP lost its **Mix R** output, and Lite's **Dry/Band 6/Band 7** ports are
  not exposed (8-output set: B1–B5 + RES + NOISE + PERC).
- 2.5.0 was built and installed locally but is **not published**; 2.6.0 supersedes it (docs/19, docs/20).
- The VCV extensions (FFT-size switch, HPSS off) and the recorded VCV deviations (Dry default-on etc.) are
  documented in README and docs/20.

### Verification (2.6.0)

All numbers below are from the final frozen v5 tree (8-output Lite: Blur log-taper + Stability + **Spacing**,
Cepstrum/HPSS switches, LiteEXP; plus the Blur double-click reset fix) and the v5 regression run
(2026-11-07); raw logs in `plugin/test/out/regress_v5_*.log`,
`plugin/test/out/full_regression_table_v5.txt`, `tmp/a3_dist_v5.log`, `tmp/rack_load_260v5_prekill.log`,
`tmp/pkg_test_260v5_prekill.log`, `docs/20_2.6.0_简化版Lite设计与HPSS评估.md` (§5.4).

- **Clean build**: `rm -rf build plugin.dylib && make RACK_DIR=../sdk -j8` → **0 warning / 0 error**
  (plugin.dylib 262,976 B; distribution payload 258,288 B after strip/sign).
- **Full module unchanged**: golden self-test **17/17**; frame-level `run_ab.sh` **20/20 PASS**; per-sample
  `run_ab_stream.sh` **20/20 PASS** (shared DSP `hpssOn` defaults to on and is bit-identical when unused);
  all **15** `run_*.sh` suites PASS, 0 FAIL (`run_sr_long` 3×10 min, worstRel 1.45e-7).
- **Lite / LiteEXP / EXP tests**: `host_tree` **58/58 PASS** (Lite 8 params / 4 inputs / 8 outputs / 8 lights;
  widget 8 param / 12 port / 8 light / 0 analyzer; Spacing default 6.0 with CV clamp 24/0 and bit-exact knob
  value; Gate fixed at 1.75; **Blur log knob: double-click resets to 0.05**, reset survives a following
  micro-drag, relative log drag matches the independent formula 0.068221 for a −10 px move, endpoints clamp
  to 0.001/0.5; regular knobs still reset on double-click); `r_expander_check` **40/40 PASS**;
  `hpss_switch_check` **18/18 PASS**.
- **Rack load** (temporary user dir + a 4-module patch): `Loaded plugin Xiehuo 2.6.0`; four
  `Creating module`/`Creating module widget` lines; four panel SVGs loaded; **no plugin error/fatal**.
  The only warning was environmental (`GLFW error 65544 ... display`), so on-screen visual confirmation
  (including the logarithmic Blur feel and double-click reset) remains a user step.
- **Distribution package** (`make dist`, not pushed; re-packaged after the CHANGELOG update):
  `Xiehuo-2.6.0-mac-arm64.vcvplugin` **87,671 B**, SHA-256
  `a88c47f66d7a2e0f5b11c8d3c9e26790a29db672e1bab6f11df9ff7499987b46`; package-config load
  (`.vcvplugin` extracted by Rack) → `Loaded plugin 2.6.0`, 4 modules, 4 SVGs, no plugin errors.
- **CPU** (DspEngine offline bench, 48 kHz, 2ch, 10 bands): 1× ≈**0.28–0.41 µs/sample ≈1.4–1.9 % of
  one core** (machine load varies; 4×/8× same order; target ≤15 %).
- **Version note**: the Rack manifest version must have major = Rack ABI (2); a `3.0.0` manifest is
  rejected at load, hence this release is **2.6.0**.

## 2.5.0 — 2026-11-04

Aligned to the **26.11.08** M4L revision (workspace `Spectral Dissector 26.11.08/`, device md5
`5e1a161e7ce35aa9a4273f68f53ecb87`, 41 Live parameters). Evidence and full audit:
`docs/18_最新M4L_26_11_08_审计与对齐.md` (docs/18).

**This is a full DSP/parameter re-alignment, not a patch release** — 26.11.08 changed the band-splitting
algorithm and most default values, so the sound of existing patches will change.

DSP changes:
- **Log-level ladder + anchor follower** (Band Sharp is independent). `t_b = base_db − spacing·log2(b+0.5)
  + 6.0206 + off_b` for b = 1..7; Band 8 = `max(1−accum, 0)`. `base_db = mast_th + anchor_mix·anc_db`.
  The new **Relative** switch (default on) makes the ladder follow the loudest partial of the current frame
  (peak 400 ms low-pass → trend → release τ, 20 ms attack, ≈200 ms switch crossfade); off = absolute Threshold.
- **Per-band input stabilization**: fixed 40 ms attack / Stability (100–600 ms) release one-pole smoothing
  per bin before band splitting (state kept per bin).
- **Band-input dilation**: fixed ±1 bin max-dilation using the **previous frame's** spectrum (2×2049 double
  buffer), replacing the old `slide(mag_harmonic)` smoothing; the internal `rise/fall` values are fixed at 1
  (the knobs are gone).
- **Cepstrum rewritten to the real M4L model** — the parameterless `ifft~`/`fft~` inside
  `p cepstrum` use **Max's default N = 512 (interval 512)**, not 2048/4096 (verified by a Max 9 probe:
  sync peak 511/511; control `ifft~ 2048` = 2047). With `M = spesize = fftSize/2 = 2048`, `B = 512`,
  `A = 1 + (1−detail)·0.25·M` (default 26.6), each frame is transformed as **4 consecutive 512-bin
  blocks** (even symmetry inside a block): `x = log(harmRaw+eps)` → `r = (1/B)·Re(FFT_B(x))[min(m,B−m)]`
  → `y = w[m]·r`, `w[m] = (m < A)` → `F = FFT_B(y)` (full complex) → packed-Im env (O1-c, see below).
  **Block alignment has a 2-block MSP stream latency (O1-b)**: `ifft~` and `fft~` each delay one
  512-block (interval 512), so their series delays two blocks. For output frame n:
  `env[0..511] = 1.0`; `env[512..1023]` is built from the **previous frame's block 3 (bins 1536–2047)**
  (`w ⊙ Re IFFT_B(x[n−1][1536..2047])`); `env[1024..1535] = 1.0` (non-trivial only when `detail == 0`:
  `A = 513` ⇒ `w` passes only `m = 0`, using the current frame's block 0); `env[1536..2047] = 1.0`;
  `env[2048] = 1.0` (Nyquist); first frame's block 1 = 1.0.
  **O1-c: `fft~` real-mode output is a packed-Im frame, not a truncated one** — the real outlet frame is
  `[Re F(0..B/2)] ++ [Im F(B/2+1..B−1)]` with `F = FFT_B(y)` full complex, so for every non-trivial block
  `env[m] = exp(Re F(m))` for `m = 0..256` and `env[m] = exp(Im F(m))` for `m = 257..511`.
  When `detail` is 0 or 1, `y` is symmetric ⇒ `Im ≡ 0` ⇒ the tail is exactly 1.0 (which is why it earlier
  looked like a 257-point cut); at the default detail 0.95 the tail is `exp(Im) ≠ 1` (real-device
  `tail[0] = 1.005375` vs predicted `1.005365`, whole-block correlation 0.9997, `tmp/audit26/maxoracle2/env_dump/`,
  `tmp/audit26/review/fit_max_oracle.py`). `env[m≤B/2] = exp(Re F(m))` and `env[m>B/2] = exp(Im F(m))`.
  Consequence: with the default detail **only bins 512–1023 have a non-trivial envelope**; every other
  segment has env exactly 1.0 (`dbtoa~(0) = 1`), i.e. the cepstral gate degenerates to the absolute
  magnitude gate there. `detail = 1` ⇒ the first half of that segment is a constant block geometric mean
  and the tail is exactly 1.0 (Im ≡ 0).
  The old 4096-point whole-frame + symmetric-mirror model, the "same-frame block 0 (bins 0–511) is the
  non-trivial one" assumption, and the "257-point truncation / tail approximated as 1.0" reading are all
  obsolete (as are `spesize = 2049` and the symmetric band-stop branches). O1-b/O1-c are confirmed by
  real-device env dumps (non-trivial envelope in block 1, block 0 exactly 1.0, packed-Im tail fit with
  whole-block correlation 0.9997); the 2-block latency is further backed by the measured fft512→ifft512
  step of ~20 ms ≈ 2N = 23.2 ms and the MSP docs (`convolution-workshop.maxpat` comment "two-frame delay
  inherent in real-time FFT processing"; `fft~`/`ifft~` refpages "output begins after all the points received").
- **Deviation D5 (approved)**: the cepstrum log input uses a per-frame relative floor
  `framePeak = max(harmRaw[0..numBins−2])`, `floor = max(1e-10, 1e-5·framePeak)`,
  `x = log(max(harm, floor) + eps)` instead of M4L's `atodb~(0) = −inf` + float noise floor (not
  unambiguously reproducible). It only affects bins more than −100 dB below the frame peak, and it keeps
  golden/plugin A/B well-defined (`tmp/audit26/maxoracle/report.md`; docs/18 §1.2(b), §1.4 A7/A9, §5 D5).
- **Denoise gate**: slope fixed at 1.0 (`clean_conf = norm_mag − deno_th`; Focus/Band Sharp no longer
  affects the gate); the `deno_th == 0 → gate = 1` short-circuit is removed; the Cepstrum on/off crossfade
  is a 10 ms per-bin ramp (`switch_mix`).
- Unchanged: STFT 4096 / hop 1024 / Hann / 4×, zero-latency HPSS (gen~ obj-19), perc subtraction /
  `harm_mask`, cascade structure + Band 8 fallback, phase-preserving reconstruction, OutputGate 100 ms,
  22-channel mapping, Dry full-spectrum reconstruction, energy conservation
  (`Σ band_mask[1..9] + perc_mask = 1`, `Σ band1..10 = input`), scheduling latency 91 @4096, Dry delay 4186.

Parameters (47 → 48):
- `Focus` slot → **Band Sharp** (1–10, default 6); CV/label renamed, same index.
- `Rise` slot → **Stability** (100–600 ms, default 300; no CV); `Fall` slot → hidden **Unused Fall (legacy)**
  (default 1, no DSP effect) — the slot is kept only to preserve saved-patch parameter indices.
- New **Relative** (0/1, default 1) appended at the end of the parameter enumeration.
- New defaults: Threshold **−3**, Spacing **6.0** (now dB per harmonic doubling), Gate **1.75**,
  Detail **0.95**, **Cepstrum on** (M4L `prams.maxpat` `parameter_initial=1`; the `version.txt` "off" text
  is stale — docs/18 §1.4 A1). Dry stays default **on** (existing VCV deviation, unchanged);
  Blur / Perc / Tilt / Offset 1–7 unchanged.
- Migration: old Rise values (0–5 ms) are clamped to [100, 600]; old Focus 1.0 becomes the softest
  Band Sharp (deliberate semantic change, not auto-migratable); the saved Fall value is ignored; older
  patches get Relative = on. Details in README "Upgrading from 2.4.0".

Also: `plugin/plugin.json` version → 2.5.0 and module description updated; panel parameter labels and
controls updated (Band Sharp / Stability / Relative, Fall removed, REL toggle) — see docs/18 §3.4.

Resolved fidelity items (docs/18 §5 O1/O1-b/O1-c): the cepstrum transform length was settled by a real Max 9
probe (512-point blocks), the block alignment as a **2-block MSP stream delay** (the non-trivial segment is
bins 512–1023 fed from the previous frame's block 3, not the same-frame block 0), and the **O1-c real-mode
output layout as packed Im** (`env[m≤B/2] = exp(Re F(m))`, `env[m>B/2] = exp(Im F(m))`, confirmed against
real-device env dumps); see the DSP bullet above. Deviation D5 is documented in the same section.

### Verification (T5, independent)

All numbers below come from the frozen tree's independent T5 verification (clean rebuild, no T3/T4/T6
authors involved); raw evidence in `tmp/audit26/verify/verification_report.md` and `tmp/audit26/verify/assets/`.

- **Clean rebuild**: plugin `rm -rf build && make -j8` **0 warning / 0 error**; golden rebuild 0 warning;
  `test_golden` self-test **17/17 PASS**.
- **A/B**: frame-level `run_ab.sh` **20/20 PASS**, per-sample `run_ab_stream.sh` **20/20 PASS**
  (0 FAIL; no reliance on absfloor exceptions).
- **All 14 `run_*.sh` suites PASS**, including the new `run_m261108_check.sh`; `sr_long` 3×10 min at
  44.1/48/96 kHz PASS (worstRel 1.22/1.45/1.39e-7).
- **Three-way cross-check** (independent model ↔ golden ↔ plugin, 16 cases × 2 sides): **32/32 PASS**,
  worst rmsRel ≤ **1.4e-7**; the `kSameFrame` negative test FAILs as intended (rmsRel 0.20–0.54,
  maxAbs up to 1.0) ⇒ the O1-b assertion is discriminative.
- **Real-device ground truth** (`env_dump2`, 37 consecutive frames): meanRel **1.37e-3** at shift 0 vs
  **8.5e-3** at ±1 frame; `kSameFrame` **0.265** (193× worse); packed-Im tail **2.86e-3** vs truncation
  **3.14e-2** vs Re-tail **0.415**.
- **Numerics**: per-bin mask sum max |err| ≤ 8.96e-8; per-sample identity rmsRel 1.27–1.39e-7; Dry true
  null 5.87e-8; no NaN/Inf; Nyquist zeroed; Band 9 non-zero by default (Cepstrum on) and exactly 0 when off.
- **FFT size**: 2048/4096/8192 cepstral envelopes match the independent model (worst ≤2.7e-8); 1024 uses
  the documented VCV-only same-frame fallback and is not part of the M4L A/B (see README "FFT window size").
- **Rack / CPU**: `Loaded plugin Xiehuo 2.5.0`, 0 warn/error/fatal (both SVGs loaded); CPU bench
  1× **0.311 µs/sample ≈ 1.5 % of one core** @48 kHz, 2ch, 10 bands (4× 2.3 %/instance, 8× 2.8 %/instance;
  target ≤15 %).
- **Adversarial review (T7)**: **P0 = 0 / P1 = 0**.

Note on the env comparator: the `maxAbs` tolerance was raised **1e-3 → 1e-2 for the env field only**
(rmsRel / maxRel / absfloor rules unchanged). Rationale (T5-reproduced): the log-sweep case `stim1` is
numerically sensitive across FFT implementations — env maxAbs 2.64e-3 @ frame 85 / bin 842 (relative
6.2e-4), rmsRel 4.1e-5, maxRel(>5 % peak) 9.1e-4, and it is the **only** one of 14 frame cases above 1e-3
(next largest 1.68e-4); its downstream masks all PASS (m1..m9 rmsRel 7.2e-7..9.0e-6, maxAbs ≤2.8e-4).
No DSP formula change is involved (log-domain cancellation in the cepstral block + float implementation
differences in the Im-tail region).

## 2.4.0 — 2026-11-02

Aligned to the latest M4L revision (`/Users/xiehuo/Desktop/Spectral Dissector`, build 2026-11-02).
Evidence and full audit: `docs/17_最新M4L_2026_11_02_审计与对齐.md`.

- **Cepstrum master switch (new, default OFF).** Matches the M4L device's 40th parameter. When off, the
  cepstral denoise gate is forced fully open (`denoise_gate = 1`, the Gate knob is inert) and
  **Band 9 (Noise) outputs exactly 0**; Bands 1–8 + Band 10 still sum to the input. When on, the previous
  cepstral gate behaviour is restored. Added a panel `CEP` toggle and a module context-menu entry.
- **Detail endpoint fix.** The lifter boundary is now `A = 1 + (1 − detail) · 0.25 · spesize` (was
  `A = (1 − detail) · 0.25 · spesize`). The `q = 0` cepstral term is always kept, so `detail = 1.0` yields
  the geometric-mean envelope instead of the degenerate `env ≡ 1`; the knob no longer has an endpoint
  singularity. The old `abs~` rectifier was already absent here (this plugin used `exp(Re F(k))`, which the
  new M4L revision now matches); the explicit 1/N normalisation was already present as `invN_`.
- **Dry is now the full-spectrum STFT reconstruction** (sum of the 10 band reconstructions, Nyquist zeroed),
  exactly like the M4L revision which routes Dry back through the same `pfft~`. Dry/Mix remain at the same
  4186-sample delay and phase, and `Dry − Mix` is now a true null on broadband material too
  (white-noise `rmsRel = 4.1e-08`; previously the direct-delay dry left a Nyquist-only residual of
  `9.5e-03`, ≈ −40 dB).
- **Context menu now exposes Dry, Band 1–10 and Cepstrum switches.** The panel switches had been removed
  from the user layout while `docs/08` still claimed the context menu could change them; it now can.
- Removed a leftover `TEMP-DIAG` INFO log from the analyzer draw path.
- Tests: new `cepstrum_check` (Gate inert when off, Band 9 exactly 0, detail=1 geometric mean, runtime
  0→1 toggle), new `--cep-off` / `--detail1` frame-comparator checks, Cepstrum-on stream cases, and fixes to
  two stale `sr_long` assertions (dry delay 4095+latency; identity must include Band 10).
- No change to: FFT size/hop/window, HPSS, perc subtraction, cascade masks, OutputGate, ports, panel layout
  geometry (only a CEP switch was added), CV semantics, or scheduling latency (91 @4096).
- Golden model (`reference/`) updated in lockstep; default `Cepstrum OFF` changes the default sound of
  existing patches (Band 9 becomes silent). Enable **Cepstrum** to restore the 2.3.0 residual behaviour.

## 2.3.0 — 2026-09-13

- **Dry is now sample-aligned with the band/Mix path** (approved deviation; evidence `docs/15`).
  Dry delay changed from `N + 91 = 4187` to `(N-1) + 91 = 4186` samples, so `Dry` and `Mix` are
  exactly in phase and `Dry − Mix` is a true null (offline `rmsRel = 1.14e-07`). Previously the fixed
  1-sample offset made an in-box null impossible (the difference was a first difference, ≈ −27…−31 dBFS
  on a sine). The original 26.08.13 behavior (dry one sample later than the wet path) is intentionally
  dropped.
- No change to: STFT/HPSS/cepstrum/masks/OutputGate, ports, parameters, panel, routing, or any latency
  other than Dry's (band/Mix stay at 4186, scheduling latency stays 91).
- Golden model (`reference/`) updated in lockstep; test expectations (dry 4187 → 4186) and the new
  true-null assertion in `plugin/test/run_perc_ab_check.sh` added.

## 2.2.0 — 2026-09-12

- **DSP algorithm fix (26.09.12): Band P (percussion) is now subtracted from Bands 1–9.**
  Bands 1–9 are reconstructed as `original spectrum × band mask × harm_mask`
  (`harm_mask = 1 − clamp(perc_mask, 0, 1)`, taken from the same frame — no extra FFT and no lookahead);
  Band 10 keeps `perc_mask`. Previously Bands 1–9 summed to the complete original spectrum, so percussive
  content was output twice (once inside Band 9/Residual, once as Band 10).
  Invariants now: per bin `Σ band_mask[1..9] + perc_mask = 1`; per sample `Σ(band1..9) + Band 10 = input`
  (measured rmsRel 1.2e-07 on Nyquist-free stimuli).
- No change to: STFT size/hop/window, HPSS core, cepstrum, noise gate, cascade thresholds, OutputGate,
  port layout, parameters, panel, routing, or latency (`scheduleLatency` stays 91; wet delay stays `N−1+91`).
- Band names are unchanged (`Band 9 (Noise)`, `Band 10 (Perc)`); only the Band 9/Residual content changed
  (it no longer contains percussive content).
- New regression test `plugin/test/run_perc_split_check.sh` (identity, per-bin mask sum, click train,
  steady sine, latency). A/B comparators updated to the new conservation identity.
- Evidence: `docs/13_算法修正_26_09_12_Perc分离.md`. Golden model (`reference/`) and the Max reference
  (`Spectral Dissector 26.09.12/`) updated in the same change.

## 2.1.1 — 2026-08-21

- Renamed the expander module from **Spectral Dissector R** to **Spectral Dissector EXP** (slug: `SpectralDissectorEXP`).
- While **Spectral Dissector EXP** is attached, the main module's 12 outputs now switch to mono `ch0` (L-only) and the right channel is routed to the expander; removing the expander restores the normal 2ch poly outputs. This avoids accidental L+R downmixing in mono destinations that sum poly channels.

## 2.1.0 — 2026-08-21

- New expander module **Spectral Dissector R**: place it to the right of Spectral Dissector for a mono right-channel input and 12 mono right-channel outputs (Dry R / Band 1–10 R / Mix R). Audio only; the main module receives a minimal, no-effect-when-absent right-expander input hook.

## 2.0.0 — 2026-08-18

- Initial public release for VCV Rack 2.
- 10-band spectral dissection with per-band gain and MIX output.
- Poly audio I/O: 1 input, 12 outputs (Dry / B1–B10 / Mix).
- 8 CV inputs with bipolar attenuators (Threshold / Spacing / Focus / Gate / Blur / Perc / Detail / Tilt).
- Built-in spectrum analyzer with interactive legend chips for analyzer show/hide and log/linear scale.
- Right-click menu: selectable FFT window size (1024 / 2048 / 4096 / 8192, Hann + 4x overlap). Default remains 4096 (original 26.08.13 behavior). Saved with the patch.
- Per-module dark/light panel setting, saved with the patch.
- Dual-theme SVG panel resources and layout designer tooling.
