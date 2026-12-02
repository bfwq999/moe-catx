#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""出厂默认外部主题生成器（派生自内置默认主题）。

背景：固件出厂镜像的 `/assets/clock/` 目录下应当内置一个合法的 `clock.bin`
（CLKP 容器），使 `ClockApp` 启动即走「外部主题」路径（而非打印
"外部主题不可用，改用内置默认" 的告警后 fallback），且该外部主题可被
服务端后续下发的今日主题覆盖（`KEEP.md` 的更新机制）。

内置默认主题字节已固化在 `main/clock/clock_default_theme.cc`
（`kDefaultThemeBytes`，由 `make_default_theme.py` 生成）。本脚本从中提取
字节、校验 CLKP 容器完整性，原样写出为出厂 `clock.bin`，**不重新编码美术
素材**（构建/CI 环境常无 Pillow）。二者视觉完全一致。

用法：
    python3 gen_default_clock_bin.py <clock_default_theme.cc> <out clock.bin>

示例（embedded2 工程根）：
    python3 ../xiaozhi-esp32-scripts/build_clock_theme/gen_default_clock_bin.py \
        main/clock/clock_default_theme.cc main/assets/clock/clock.bin
"""
import re
import sys
import zlib


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    src_path, out_path = sys.argv[1], sys.argv[2]

    src = open(src_path, "r", encoding="utf-8", errors="ignore").read()
    m = re.search(r"kDefaultThemeBytes\[[^\]]*\]\s*=\s*\{(.*?)\};", src, re.S)
    if not m:
        print("NOT FOUND kDefaultThemeBytes array in", src_path)
        return 1
    block = m.group(1)
    hexes = re.findall(r"0x([0-9A-Fa-f]{2})", block)
    data = bytes(int(h, 16) for h in hexes)

    if data[:4] != b"CLKP":
        print(f"bad magic {data[:4]!r}")
        return 1
    header_crc = int.from_bytes(data[24:28], "little")
    body_crc = int.from_bytes(data[20:24], "little")
    if (zlib.crc32(data[:24]) & 0xFFFFFFFF) != header_crc:
        print("header crc mismatch")
        return 1
    if (zlib.crc32(data[32:]) & 0xFFFFFFFF) != body_crc:
        print("body crc mismatch")
        return 1

    open(out_path, "wb").write(data)
    print(f"OK {len(data)} bytes -> {out_path} (CLKP valid, crc ok)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
