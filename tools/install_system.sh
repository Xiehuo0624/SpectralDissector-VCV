#!/bin/bash
# Spectral Dissector — VCV Rack 2 plugin
# Copyright (C) 2026 Xiehuo
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# ============================================================
# install_system.sh — 把某个 payload 目录覆盖安装到 Rack 系统插件目录（macOS）
# ------------------------------------------------------------
# 用途: 2.2.0 ↔ 2.1.1 快速切换（T13 A/B），或把当前构建装到系统目录。
# 行为:
#   1) 校验 payload 里有 plugin.dylib / plugin.json 并打印版本;
#   2) 把系统目录**现有内容**备份到 <repo>/tmp/backup_system/auto-<版本>-<时间戳>/;
#   3) rsync -a --delete 覆盖安装; 逐文件比对 SHA-256。
# 用法:
#   ./install_system.sh <payload_dir>
# 例（在 plugin/tools/ 下执行）:
#   ./install_system.sh ../../plugin/dist/Xiehuo                   # 当前构建 (2.2.0)
#   ./install_system.sh ../../tmp/backup_system/Xiehuo_2.1.1       # A/B 基准 (2.1.1)
# 注意: 装完必须**完全退出并重开 Rack**才会加载新版本。
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
WS="$(cd "$HERE/../.." && pwd)"
DEST="$HOME/Library/Application Support/Rack2/plugins-mac-arm64/Xiehuo"

if [ $# -lt 1 ]; then
    echo "usage: $0 <payload_dir>"
    echo "  payload_dir 需含 plugin.dylib 与 plugin.json（如 plugin/dist/Xiehuo）"
    exit 2
fi
SRC="$(cd "$1" && pwd)"

[ -f "$SRC/plugin.dylib" ] || { echo "错误: $SRC/plugin.dylib 不存在"; exit 2; }
[ -f "$SRC/plugin.json" ] || { echo "错误: $SRC/plugin.json 不存在"; exit 2; }

VER="$(python3 -c "import json,sys;print(json.load(open(sys.argv[1]))['version'])" "$SRC/plugin.json")"
echo "payload : $SRC"
echo "版本    : $VER"
echo "目标    : $DEST"
echo

# 备份现值
if [ -d "$DEST" ]; then
    CUR="unknown"
    [ -f "$DEST/plugin.json" ] && CUR="$(python3 -c "import json,sys;print(json.load(open(sys.argv[1]))['version'])" "$DEST/plugin.json" 2>/dev/null || echo unknown)"
    BK="$WS/tmp/backup_system/auto-${CUR}-$(date +%Y%m%d-%H%M%S)"
    mkdir -p "$BK"
    cp -R "$DEST/." "$BK/"
    echo "已备份现值 $CUR → $BK"
fi

mkdir -p "$DEST"
rsync -a --delete "$SRC/" "$DEST/"

echo
echo "=== 安装后校验 ==="
( cd "$DEST" && echo "系统目录版本: $(python3 -c "import json;print(json.load(open('plugin.json'))['version'])")" )
S1="$(shasum -a 256 "$SRC/plugin.dylib" | awk '{print $1}')"
S2="$(shasum -a 256 "$DEST/plugin.dylib" | awk '{print $1}')"
echo "payload plugin.dylib SHA-256: $S1"
echo "系统   plugin.dylib SHA-256: $S2"
if [ "$S1" = "$S2" ]; then
    echo "结果: SAME ✓  （重启 Rack 后生效）"
else
    echo "结果: MISMATCH ✗"
    exit 1
fi
