#!/usr/bin/env python3
# Spectral Dissector — VCV Rack 2 plugin
# Copyright (C) 2026 Xiehuo
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# ============================================================
# analyze_band_share_wav.py — 实机「打击归属」数值判定（仅标准库）
# ------------------------------------------------------------
# 用途（对应 docs/14 的 T3/T5）: 把两路 band 输出录成 L/R（推荐
#   L = Band 9 (Noise/Residual), R = Band 10 (Perc)），脚本在打击瞬态
#   窗口内比较两路能量占比 —— 26.09.12 修正后打击应**几乎全部**落在
#   Band 10，Band 9 只剩很小残余。
#
# 判定（离线段参考, docs/13 §5.1）:
#   * 混合信号瞬态窗口: Band 9 占两路之和 ≈ 5%（0.22% vs 4.20%）
#   * 纯打击（kick 串）: Band 10 占优（RMS 65.2% vs 34.9%，见 docs/13 §6.1）
#   通过判据（宽松）: **打击通道占瞬态窗口两路能量的 ≥ 80%**。
#
# 输入: 立体声 WAV（L/R = 两路 band 输出，哪路在前都行）。支持 PCM
#       8/16/24/32-bit 与 IEEE float 32/64-bit。
# 两种模式:
#   --mode share（默认）: L/R = 两路 band（如 B9 与 B10），判定"打击是否集中一路"。
#   --mode ratio        : A/B 用。R = 基准（Dry 或 Band 10），L = 待测（如 Band 10
#                         开关关闭后的 Mix = ΣB1..9），输出打击窗口内 L/R 能量比：
#                         ≈ 0 dB ⇒ 打击仍完整留在 L（2.1.1 特征）；
#                         明显负值 ⇒ 打击已被扣除（2.2.0 特征）。
# 用法:
#   python3 analyze_band_share_wav.py <stereo.wav> [--mode share|ratio] [--win N]
#                                     [--min-gap S] [--from S] [--label-l X] [--label-r Y]
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from wav_io import read_wav, rms, energy, to_dbfs  # noqa: E402


def envelope(ch_a, ch_b, n, block):
    """|a|+|b| 的分块 RMS 包络。"""
    env = []
    for i in range(0, n - block + 1, block):
        acc = 0.0
        for j in range(i, i + block):
            v = abs(ch_a[j]) + abs(ch_b[j])
            acc += v * v
        env.append(math.sqrt(acc / block))
    return env


def pick_onsets(env, block, sr, thr, min_gap_s):
    """包络局部极大值 + 不应期 → 起始样本下标。"""
    gap = max(1, int(min_gap_s * sr / block))
    onsets = []
    last = -gap
    for i in range(1, len(env) - 1):
        if env[i] < thr:
            continue
        if env[i] >= env[i - 1] and env[i] > env[i + 1] and (i - last) >= gap:
            onsets.append(i * block)
            last = i
    return onsets


def main():
    args = sys.argv[1:]
    if not args:
        print("usage: analyze_band_share_wav.py <stereo.wav> [--win N] [--min-gap S] "
              "[--from S] [--label-l X] [--label-r Y]")
        return 2
    path = args[0]
    win = 2048
    min_gap = 0.15
    from_s = 1.0
    lab_l, lab_r = "L", "R"
    mode = "share"
    i = 1
    while i < len(args):
        if args[i] == "--win":
            win = int(args[i + 1]); i += 2
        elif args[i] == "--min-gap":
            min_gap = float(args[i + 1]); i += 2
        elif args[i] == "--from":
            from_s = float(args[i + 1]); i += 2
        elif args[i] == "--label-l":
            lab_l = args[i + 1]; i += 2
        elif args[i] == "--label-r":
            lab_r = args[i + 1]; i += 2
        elif args[i] == "--mode":
            mode = args[i + 1]; i += 2
        else:
            print("未知参数: " + args[i]); return 2
    if mode not in ("share", "ratio"):
        print("--mode 仅支持 share | ratio")
        return 2

    sr, ch, inter = read_wav(path)
    if ch < 2:
        print("需要立体声（L/R = 两路 band 输出），当前 %d 声道" % ch)
        return 2
    n = len(inter) // ch
    a = inter[0::ch]
    b = inter[1::ch]

    from_i = int(from_s * sr)
    ta = rms(a[from_i:])
    tb = rms(b[from_i:])
    tot = ta + tb

    print("文件        : %s" % path)
    print("格式        : %d Hz, %d ch" % (sr, ch))
    print("整体 RMS    : L(%s)=%.6g (%.2f dBFS)  R(%s)=%.6g (%.2f dBFS)"
          % (lab_l, ta, to_dbfs(ta), lab_r, tb, to_dbfs(tb)))
    if tot > 0:
        print("整体占比    : L=%.2f%%  R=%.2f%%" % (100.0 * ta / tot, 100.0 * tb / tot))

    block = 64
    env = envelope(a, b, n, block)
    if not env:
        print("信号太短"); return 2
    peak = max(env)
    onsets = [o for o in pick_onsets(env, block, sr, 0.30 * peak, min_gap) if o >= from_i]
    onsets = [o for o in onsets if o + win <= n]

    if not onsets:
        print("\n未检测到瞬态（阈值 30%% 包络峰值）。请确认鼓源已触发、电平足够，"
              "或用 --from 调整分析起点。")
        return 1

    e_win_l = e_win_r = 0.0
    pk_l = pk_r = 0.0
    for o in onsets:
        e_win_l += energy(a[o:o + win])
        e_win_r += energy(b[o:o + win])
        pk_l = max(pk_l, max(abs(v) for v in a[o:o + win]))
        pk_r = max(pk_r, max(abs(v) for v in b[o:o + win]))
    pair = e_win_l + e_win_r
    sl = 100.0 * e_win_l / pair if pair > 0 else 0.0
    sr_share = 100.0 * e_win_r / pair if pair > 0 else 0.0

    print("\n瞬态窗口    : 检出 %d 个（窗长 %d 采样 = %.1f ms，起始 ≥ %.2f s）"
          % (len(onsets), win, 1000.0 * win / sr, from_s))
    print("  窗口 RMS  : L(%s)=%.6g  R(%s)=%.6g"
          % (lab_l, math.sqrt(e_win_l / (len(onsets) * win)),
             lab_r, math.sqrt(e_win_r / (len(onsets) * win))))
    print("  窗口峰值  : L(%s)=%.4f  R(%s)=%.4f" % (lab_l, pk_l, lab_r, pk_r))
    print("  窗口能量占比（两路之和 = 100%%）: L(%s)=%.2f%%  R(%s)=%.2f%%"
          % (lab_l, sl, lab_r, sr_share))

    hi = max(sl, sr_share)
    hi_name = lab_r if sr_share >= sl else lab_l
    if mode == "share":
        print("\n判定（打击应集中在一路）:")
        print("  [%s] 打击通道 %s 占瞬态窗口能量 ≥ 80%%（实测 %.2f%%）"
              % ("PASS" if hi >= 80.0 else "FAIL", hi_name, hi))
        print("  参考: 离线混合信号瞬态窗口 Band9 0.22% vs Band10 4.20%"
              "（两路占比 ⇒ Band9 ≈ 5%）")
        return 0 if hi >= 80.0 else 1

    # ---- ratio 模式：L/R 窗口能量比（A/B 用；R 通常为 Dry 或 Band 10 作基准）----
    ratio_db = 10.0 * math.log10(e_win_l / e_win_r) if e_win_r > 0 and e_win_l > 0 else -math.inf
    print("\n判定（ratio 模式：L 相对 R 的打击窗口能量）:")
    print("  窗口能量比 L/R = %.2f dB   （L 占两路 %.2f%%）" % (ratio_db, sl))
    if ratio_db > -1.0:
        print("  → L ≈ R：打击**仍完整留在 L**（26.08.13 / 2.1.1 的特征）")
    elif ratio_db > -3.0:
        print("  → L 略低于 R：差异不明显，请确认 R 是基准信号（Dry / Band 10）、"
              "且 L/R 已按方案接线")
    else:
        print("  → L 明显低于 R：L 中的打击**已被扣除**（26.09.12 / 2.2.0 的特征），"
              "扣除量 ≈ %.1f dB" % (-ratio_db))
    return 0


if __name__ == "__main__":
    sys.exit(main())
