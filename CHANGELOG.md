# Changelog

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
