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
# analyze_identity_wav.py — 26.09.12 实机「恒等式」离线判定（仅标准库）
# ------------------------------------------------------------
# 为什么需要它:
#   插件里 Dry 与 band/Mix 通路**本来就相差 1 个采样**（保真 26.08.13:
#   golden kDryDelay = N 而湿路 = N−1；插件两者同加调度延迟 91 ⇒
#   band/Mix = 4186、Dry = 4187 @4096）。因此 Dry 与 Mix 直接反相相加
#   **永远不会静音**（等价一阶差分 x[n]−x[n−1]：正弦约 −27…−31 dBFS、
#   白噪更响）。正确做法是录音后先对齐再相减 —— 本脚本就是做这件事。
#
# 输入:
#   * 一个立体声 WAV（L/R 分别为待比较的两路信号，哪路在前都行），
#     例如 VCV Recorder 录的 L=Mix、R=Dry（或 DAW 录的两路）。
#   * 支持 PCM 8/16/24/32-bit 与 IEEE float 32/64-bit（含 EXTENSIBLE）。
#
# 输出:
#   * 两路 RMS;
#   * 在 ±max_lag 内搜索使残差最小的整数 lag（**期望 ≈ ±1**，见上）;
#   * 对齐后残差 RMS（dBFS 与相对值）—— 严格恒等判据;
#   * lag=0 残差（直接反相相加的结果，用于对照）。
#
# 判据建议（48 kHz, 4096/1024 默认）:
#   * 最佳 |lag| ≤ 2                          → 延迟结构与 26.08.13 一致
#   * 对齐残差相对值 < 1e-3（正弦等带限激励）  → 恒等式成立
#     （离线 float 参考 1.2e-07；实机 16-bit 录音受量化限制, 实测 2.1e-06）
#   * 白噪等含 Nyquist 能量的激励残差天然较大（golden 置零 spec[N/2]），
#     请用正弦 / 带限激励做严格判定。
#
# 用法:
#   python3 analyze_identity_wav.py <stereo.wav> [--max-lag 16] [--from 0.1]
#                                   [--to 0.9] [--sr 48000]
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from wav_io import read_wav, rms, to_dbfs  # noqa: E402


def residual(pa, pb, lag, i0, i1):
    """a[i] − b[i+lag] 的 RMS 与样本数（下标越界即跳过）。"""
    acc = 0.0
    n = 0
    for i in range(i0, i1):
        j = i + lag
        if 0 <= j < len(pb):
            d = pa[i] - pb[j]
            acc += d * d
            n += 1
    return (math.sqrt(acc / n) if n else float("inf")), n


def main():
    args = sys.argv[1:]
    if not args:
        print("usage: analyze_identity_wav.py <stereo.wav> [--max-lag N] "
              "[--from F] [--to F] [--sr N]")
        return 2
    path = args[0]
    max_lag = 16
    frac_from, frac_to = 0.1, 0.9
    sr_hint = None
    i = 1
    while i < len(args):
        if args[i] == "--max-lag":
            max_lag = int(args[i + 1]); i += 2
        elif args[i] == "--from":
            frac_from = float(args[i + 1]); i += 2
        elif args[i] == "--to":
            frac_to = float(args[i + 1]); i += 2
        elif args[i] == "--sr":
            sr_hint = float(args[i + 1]); i += 2
        else:
            print("未知参数: " + args[i]); return 2

    sr, ch, inter = read_wav(path)
    if ch < 2:
        print("需要立体声（L/R = 两路待比较信号），当前 %d 声道" % ch)
        return 2
    n = len(inter) // ch
    a = inter[0::ch]
    b = inter[1::ch]

    i0 = int(n * frac_from)
    i1 = int(n * frac_to)
    if i1 - i0 < 1000:
        print("有效样本太少（%d），请录更长或调整 --from/--to" % (i1 - i0))
        return 2

    ra = rms(a[i0:i1])
    rb = rms(b[i0:i1])
    print("文件      : %s" % path)
    print("格式      : %d Hz, %d ch%s" % (sr, ch, "（--sr 提示 %.0f Hz）" % sr_hint if sr_hint else ""))
    print("分析区间  : %.3f–%.3f s（%d 样本）" % (i0 / sr, i1 / sr, i1 - i0))
    print("L RMS     : %.6g  (%.2f dBFS)" % (ra, to_dbfs(ra)))
    print("R RMS     : %.6g  (%.2f dBFS)" % (rb, to_dbfs(rb)))

    best_lag, best_res = None, float("inf")
    rows = []
    for lag in range(-max_lag, max_lag + 1):
        r, cnt = residual(a, b, lag, i0, i1)
        rows.append((r, lag, cnt))
        if r < best_res:
            best_res, best_lag = r, lag
    scale = max(ra, rb)
    rel = best_res / scale if scale > 0 else best_res

    print("\n最佳对齐 : lag = %+d 采样（%.4f ms @%.0f Hz）" % (best_lag, 1000.0 * best_lag / sr, sr))
    print("对齐残差 : RMS = %.6g  (%.2f dBFS), 相对信号 = %.3e" %
          (best_res, to_dbfs(best_res), rel))
    r0, _ = residual(a, b, 0, i0, i1)
    print("lag=0 残差: RMS = %.6g  (%.2f dBFS), 相对信号 = %.3e  ← 直接反相相加的结果" %
          (r0, to_dbfs(r0), (r0 / scale if scale else 0.0)))

    print("\n最接近的 5 个 lag:")
    for r, lag, _cnt in sorted(rows)[:5]:
        print("   lag %+4d : 残差 %.6g (%.2f dBFS)  相对 %.3e" %
              (lag, r, to_dbfs(r), (r / scale if scale else 0.0)))

    ok_lag = abs(best_lag) <= 2
    ok_res = rel < 1e-3
    print("\n判定:")
    print("  [%s] |lag| ≤ 2（延迟结构与 26.08.13 一致；4096/hop1024 期望 lag = ±1）"
          % ("PASS" if ok_lag else "FAIL"))
    print("  [%s] 对齐残差相对值 < 1e-3（恒等式成立；离线 float 参考 1.2e-07）"
          % ("PASS" if ok_res else "FAIL"))
    if not ok_res and rel > 1e-2:
        print("  提示: 白噪/含 Nyquist 能量的激励天然残差较大（golden 置零 spec[N/2]），"
              "请改用正弦等带限激励复测。")
    return 0 if (ok_lag and ok_res) else 1


if __name__ == "__main__":
    sys.exit(main())
