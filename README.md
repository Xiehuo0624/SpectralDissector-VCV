# Spectral Dissector

VCV Rack 2 module — a high-fidelity port of **Spectral Dissector (Max for Live)** by Xiehuo, tracking the
**26.09.12** algorithm revision (26.08.13 baseline + percussion subtraction from Bands 1–9).

A real-time 10-band spectral dissector: 4096-point STFT by default (Hann, hop 1024, 4x overlap), zero-latency per-bin HPSS, cepstral noise-floor envelope, and cascade masks split the input into 8 harmonic layers (Band 1–8), the gated residual (Band 9), and percussive content (Band 10). **Percussive content is subtracted from Bands 1–9** (`× (1 − perc_mask)`, 26.09.12), so Band 9 no longer duplicates Band 10; per bin `Σ band_mask[1..9] + perc_mask = 1` and per sample `Σ(band1..9) + Band 10 = input`. The FFT window size can be switched from the right-click menu (1024 / 2048 / 4096 / 8192; still Hann, 4x overlap). Default parameter behavior is verified sample-exact against the golden model. Original Max for Live device page: https://caohaoxuan.com/project-template.html?project=spectral-dissector

## I/O

- **Audio IN** — one poly input, `ch0 = L`, `ch1 = R`; mono is duplicated `R = L`.
- **Dry** — poly output, `L/R`.
- **Band 1 … Band 8, Band 9 (Noise), Band 10 (Perc)** — poly outputs, `L/R` each.
- **Mix** — poly output: sum of all bands after the per-band gain faders. Dry is not included.
- **8 CV inputs** — Threshold / Spacing / Focus / Gate / Blur / Perc / Detail / Tilt. Each has a bipolar attenuator (-100%…+100%); at knob mid position, +/-10 V reaches the parameter extremes.

## Controls

- 46 parameters: core DSP controls (Threshold, Spacing, Focus, Tilt, Gate, Blur, Perc, Rise, Fall, Detail, Band 1–7 Offset), Dry switch, 10 band on/off switches, 10 per-band gain faders, 8 CV attenuators.
- Built-in spectrum analyzer: click the legend chips at the bottom to show/hide band layers in the analyzer (audio routing is not affected); right-click the analyzer to switch log/linear scale.
- Dark and light panels: right-click the module and toggle **Panel theme → Use dark panels**. The setting is per-module and saved with the patch; it does not change Rack's global panel theme.
- FFT window size: right-click the module (or the analyzer) and choose **FFT window size → 1024 / 2048 / 4096 / 8192**. Default is 4096 (original 26.08.13 behavior). The choice is saved with the patch.

## Spectral Dissector EXP (right-channel expander)

Place **Spectral Dissector EXP** directly to the right of Spectral Dissector; the two modules link automatically.

- **IN R** — mono audio input for the right channel. When connected, it overrides `ch1` of the main module's poly audio input. When unconnected, the main module keeps its normal input semantics (poly `ch1`, or mono `R = L`).
- **Main outputs become mono when the expander is attached**: all 12 main outputs (Dry / B1–B10 / Mix) output **ch0 (L) only**. The right channel moves to the expander.
- **12 mono outputs** — the right channel of the main module's processed outputs, in the same order as the main module: **Dry R**, **Band 1 R … Band 10 R**, **Mix R**.
- Remove the expander and the main module returns to its normal 2-channel poly outputs (`ch0 = L`, `ch1 = R`).
- Audio only: no parameters, CV inputs, or lights. The expander copies voltages; it runs no DSP of its own and adds no processing latency relative to the main module's own outputs.

## Install

- Download/build the `.vcvplugin` package and copy it into Rack 2's plugins folder, or subscribe to it in the Rack library.
- Compatible with Rack 2.6+ (macOS arm64 build).

## Build

```bash
# 本仓库源码位于仓库根目录；把 Rack SDK 放到 ../sdk（或自行指定 RACK_DIR）
PATH=/opt/homebrew/bin:$PATH make RACK_DIR=../sdk
PATH=/opt/homebrew/bin:$PATH make RACK_DIR=../sdk dist
```

`make dist` requires `tar`, `zstd`, and macOS `rsync`.

## Changelog

See `CHANGELOG.md`.

## License

GPL-3.0-or-later. See `LICENSE` for the full GPLv3 text.

Original device reference: Spectral Dissector 26.09.12 (Max for Live; 26.08.13 baseline plus the
percussion-subtraction revision), by the same author.
