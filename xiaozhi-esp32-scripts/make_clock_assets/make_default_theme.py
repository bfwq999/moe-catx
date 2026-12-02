#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""内置默认主题生成器（工具脚手架，非产品功能）。

用途：把 DEC-8 / DEC-10 之前产出的「七天轮换」容器，回归为本组件冻结契约下的
**单张固定底板**容器，并输出为固件可直接编译的 rodata 字节数组。

做三件事：
  1. 读旧容器（`bg/1`、`anim/1`、`mask/1/<i>`、`patch/1/eyes`）并把条目名去掉星期下标
     → `bg`、`anim`、`mask/<i>`、`patch/eyes`（`anim` 内部的 mask_name / patch_name 同步改写）；
  2. 取旧 `layout` 的 `days[0]`，把 time / date / tint 上提为顶层键并补 `weekday` 盒（DEC-9 / DEC-11）；
  3. 用 `build_clock_theme.pack_container`（CLKP 唯一生产者的同一份组装代码）重新打包，
     输出 C++ 源文件供 `main/clock/clock_default_theme.cc` 使用。

用法：
    python3 make_default_theme.py --src <旧 clock.bin> --out <clock_default_theme.cc>
"""

import argparse
import json
import struct
import sys

from build_clock_theme import pack_container

HEADER_SIZE = 32
ENTRY_SIZE = 32
NAME_LEN = 16

# anim 二进制段尺寸（data-model.md §3）
GLOW_SEG = 44      # x/y/w/h(8) + color(3) + pad(1) + period/phase/lo/hi(16) + mask_name(16)
EYES_SEG = 32      # x/y/w/h(8) + kind(1) + pad(3) + period(4) + patch_name(16)
STEAM_SEG = 24     # x/y/w/h(8) + patch_name(16)


def parse_container(blob: bytes):
    """解析旧容器，返回 (header, {name: payload})。"""
    assert blob[:4] == b"CLKP", "源文件不是 CLKP 容器"
    entry_count, design = struct.unpack_from("<HH", blob, 8)
    table = {}
    for i in range(entry_count):
        off = HEADER_SIZE + i * ENTRY_SIZE
        name = blob[off:off + NAME_LEN].rstrip(b"\x00").decode("ascii")
        o, s = struct.unpack_from("<II", blob, off + 16)
        table[name] = blob[o:o + s]
    return design, table


def rewrite_anim(anim: bytes) -> bytes:
    """把 anim 内的 mask/1/<i>、patch/1/eyes 改写为 mask/<i>、patch/eyes。"""
    pos = 0
    (glow_count,) = struct.unpack_from("<H", anim, pos)
    pos += 2
    out = bytearray(struct.pack("<H", glow_count))
    for _ in range(glow_count):
        seg = bytearray(anim[pos:pos + GLOW_SEG])
        pos += GLOW_SEG
        nm = bytes(seg[GLOW_SEG - 16:]).rstrip(b"\x00").decode("ascii")
        if nm.startswith("mask/"):
            nm = "mask/" + nm.split("/")[-1]
        seg[GLOW_SEG - 16:] = nm.encode("ascii").ljust(16, b"\x00")
        out += seg

    (has_eyes,) = struct.unpack_from("<B", anim, pos)
    pos += 1
    out += bytes([has_eyes])
    if has_eyes:
        seg = bytearray(anim[pos:pos + EYES_SEG])
        pos += EYES_SEG
        nm = bytes(seg[EYES_SEG - 16:]).rstrip(b"\x00").decode("ascii")
        if nm.startswith("patch/"):
            nm = "patch/" + nm.split("/")[-1]
        seg[EYES_SEG - 16:] = nm.encode("ascii").ljust(16, b"\x00")
        out += seg

    (has_steam,) = struct.unpack_from("<B", anim, pos)
    pos += 1
    out += bytes([has_steam])
    if has_steam:
        seg = bytearray(anim[pos:pos + STEAM_SEG])
        pos += STEAM_SEG
        nm = bytes(seg[STEAM_SEG - 16:]).rstrip(b"\x00").decode("ascii")
        if nm.startswith("patch/"):
            nm = "patch/" + nm.split("/")[-1]
        seg[STEAM_SEG - 16:] = nm.encode("ascii").ljust(16, b"\x00")
        out += seg
    return bytes(out)


def lift_layout(old_json: bytes, design: int) -> bytes:
    """旧 layout（days[7]）→ 顶层单对象布局（time / date / weekday / tint）。"""
    doc = json.loads(old_json.decode("utf-8"))
    day0 = doc["days"][0]
    time_box = dict(day0["time"])
    tint = time_box.pop("tint", None) or {}
    date_box = dict(day0["date"])
    date_box.pop("tint", None)
    weekday = {
        "x": date_box["x"],
        "y": date_box["y"] + date_box["h"],
        "w": date_box["w"],
        "h": date_box["h"],
        "size": date_box["size"],
        "adv": date_box["adv"],
        "adv_colon": date_box["adv_colon"],
        "color": date_box["color"],
    }
    new = {"version": 1, "design": design, "time": time_box, "date": date_box,
           "weekday": weekday, "tint": tint}
    return json.dumps(new, ensure_ascii=False).encode("utf-8")


def emit_cpp(path: str, blob: bytes) -> None:
    lines = [
        "// 内置默认主题（CLKP 容器字节数组，编译进固件 rodata）",
        "//",
        "// 自动生成文件，请勿手改。生产者：",
        "//   xiaozhi-esp32-scripts/build_clock_theme/make_default_theme.py",
        "// 契约：specs/specs/clock-theme/specify/data-model.md §1~§3（单张固定底板 bg，",
        "//       layout 顶层 time/date/weekday/tint，条目无星期下标）。",
        "// 用途：外部主题缺失 / 损坏 / 版本不符 / 布局缺失时兜底呈现完整钟面（AC-4 / AC-18）。",
        "",
        '#include "clock_default_theme.h"',
        "",
        "namespace app {",
        "namespace clock {",
        "",
        f"const size_t kDefaultThemeSize = {len(blob)};",
        "",
        "const uint8_t kDefaultThemeBytes[kDefaultThemeSize] = {",
    ]
    for i in range(0, len(blob), 16):
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in blob[i:i + 16]) + ",")
    lines += [
        "};",
        "",
        "}  // namespace clock",
        "}  // namespace app",
        "",
    ]
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", required=True, help="DEC-8 前的旧七天容器 clock.bin")
    ap.add_argument("--out", required=True, help="输出 C++ 源文件路径")
    ap.add_argument("--bin", default="", help="可选：同时输出回归后的容器 bin")
    args = ap.parse_args()

    old = open(args.src, "rb").read()
    design, table = parse_container(old)

    if "bg/1" in table:
        # DEC-8 之前的七天格式：去掉星期下标并上提布局
        entries = [("layout", lift_layout(table["layout"], design)),
                   ("bg", table["bg/1"]),
                   ("anim", rewrite_anim(table["anim/1"]))]
        i = 0
        while f"mask/1/{i}" in table:
            entries.append((f"mask/{i}", table[f"mask/1/{i}"]))
            i += 1
        if "patch/1/eyes" in table:
            entries.append(("patch/eyes", table["patch/1/eyes"]))
    else:
        # 已是冻结契约下的单底板格式：原样重打包（本工具可重复执行、结果幂等）
        entries = [("layout", table["layout"]), ("bg", table["bg"]), ("anim", table["anim"])]
        i = 0
        while f"mask/{i}" in table:
            entries.append((f"mask/{i}", table[f"mask/{i}"]))
            i += 1
        if "patch/eyes" in table:
            entries.append(("patch/eyes", table["patch/eyes"]))

    blob = pack_container(entries, design)
    if args.bin:
        with open(args.bin, "wb") as f:
            f.write(blob)
    emit_cpp(args.out, blob)

    print(f"[ok] 设计基准 {design} / 条目 {len(entries)} / 体积 {len(blob)} B -> {args.out}")
    for name, data in entries:
        print(f"     - {name:<16} {len(data):>8} B")
    return 0


if __name__ == "__main__":
    sys.exit(main())
