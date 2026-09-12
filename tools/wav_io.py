# Spectral Dissector — VCV Rack 2 plugin
# Copyright (C) 2026 Xiehuo
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# ============================================================
# wav_io.py — WAV 读取与通用数值工具（仅标准库, 供 tools/*.py 复用）
# ------------------------------------------------------------
# 支持 PCM 8/16/24/32-bit 与 IEEE float 32/64-bit
# （含 WAVE_FORMAT_EXTENSIBLE, 即 VCV Recorder / 常见 DAW 导出的格式）。
# ============================================================
import math
import struct


def read_wav(path):
    """返回 (sample_rate, channels, samples)：samples 为按帧交错的 float 列表。"""
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError("不是 RIFF/WAVE 文件: " + path)

    fmt = None
    frames = None
    pos = 12
    while pos + 8 <= len(data):
        cid = data[pos:pos + 4]
        csz = struct.unpack_from("<I", data, pos + 4)[0]
        body = data[pos + 8:pos + 8 + csz]
        if cid == b"fmt ":
            fmt = body
        elif cid == b"data":
            frames = body
        pos += 8 + csz + (csz & 1)
    if fmt is None or frames is None:
        raise ValueError("缺少 fmt/data chunk")
    if len(fmt) < 16:
        raise ValueError("fmt chunk 过短")

    tag, ch, sr, _br, _ba, bits = struct.unpack_from("<HHIIHH", fmt, 0)
    if tag == 0xFFFE and len(fmt) >= 40:          # EXTENSIBLE: 读 sub-format
        tag = struct.unpack_from("<H", fmt, 24)[0]
    if tag not in (1, 3):
        raise ValueError("不支持的 WAV 编码 tag=%d（仅 PCM/float）" % tag)
    if ch < 1:
        raise ValueError("声道数非法: %d" % ch)

    n = len(frames) // (ch * (bits // 8))
    out = [0.0] * (n * ch)
    if tag == 3:                                   # IEEE float
        if bits == 32:
            for i in range(n * ch):
                out[i] = struct.unpack_from("<f", frames, i * 4)[0]
        elif bits == 64:
            for i in range(n * ch):
                out[i] = struct.unpack_from("<d", frames, i * 8)[0]
        else:
            raise ValueError("float 位深仅支持 32/64")
    else:                                          # PCM int
        if bits == 16:
            for i in range(n * ch):
                out[i] = struct.unpack_from("<h", frames, i * 2)[0] / 32768.0
        elif bits == 24:
            for i in range(n * ch):
                b0, b1, b2 = frames[i * 3], frames[i * 3 + 1], frames[i * 3 + 2]
                v = b0 | (b1 << 8) | (b2 << 16)
                if v & 0x800000:
                    v -= 1 << 24
                out[i] = v / 8388608.0
        elif bits == 32:
            for i in range(n * ch):
                out[i] = struct.unpack_from("<i", frames, i * 4)[0] / 2147483648.0
        elif bits == 8:
            for i in range(n * ch):
                out[i] = (frames[i] - 128) / 128.0
        else:
            raise ValueError("PCM 位深仅支持 8/16/24/32")
    return sr, ch, out


def split_channels(sr, ch, inter):
    """按帧交错数据 → 每声道列表 + 帧数。"""
    n = len(inter) // ch
    return [[inter[c::ch][i] for i in range(n)] for c in range(ch)], n


def rms(x):
    if not x:
        return 0.0
    return math.sqrt(sum(v * v for v in x) / len(x))


def energy(x):
    return sum(v * v for v in x)


def to_dbfs(v):
    if v <= 0:
        return -math.inf
    return 20.0 * math.log10(v)
