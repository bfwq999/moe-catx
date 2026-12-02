#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""CLKP 钟表主题容器打包器（唯一生产者，契约见 clock-theme/specify/data-model.md §1）。

提供两类能力：

1. 纯函数 `pack_container(entries, design)` / `build_layout_json(meta, design, source_size)`：
   按 §1.1 组装头部（32 字节）、条目表（每项 32 字节）、4 字节对齐载荷，
   并计算整包 CRC（覆盖头部之后全部字节）与头部 CRC（覆盖前 24 字节）。
   `build_layout_json` 把旧七天布局退化为顶层单对象（time/date/weekday/tint，无 days）。

2. CLI `repack-bg`：以现有 clock.bin 为模板，只替换 `bg` 条目（360×360 baseline JPEG），
   其余条目（layout / mask / patch / anim）原样保留，重算全部 CRC 后写出新 bin。
   用于"仅换底图、不动布局与动画"的美术更新场景。

用法：
    python3 build_clock_theme.py repack-bg --template <旧 clock.bin> --png <360×360 图> --out <新 clock.bin>
"""

import argparse
import io
import json
import struct
import sys
import zlib

MAGIC = b"CLKP"
VERSION = 1
HEADER_SIZE = 32
ENTRY_SIZE = 32
NAME_LEN = 16
DESIGN = 360

_HEADER_FIELDS = "<HHHH"  # version, flags, entry_count, design


def crc32(data: bytes) -> int:
    """返回标准 CRC32（无符号 32 位），与设备侧 zlib.crc32 口径一致。"""
    return zlib.crc32(data) & 0xFFFFFFFF


def pack_container(entries, design: int) -> bytes:
    """把 [(name, payload), ...] 组装为 CLKP 容器（载荷按 4 字节对齐）。"""
    if len(entries) > 0xFFFF:
        raise ValueError("条目数超出 u16 上限")
    table = bytearray()
    payload = bytearray()
    for name, data in entries:
        if not isinstance(name, str):
            raise ValueError("条目名必须是字符串")
        raw = name.encode("ascii")
        if len(raw) > NAME_LEN:
            raise ValueError(f"条目名超过 {NAME_LEN} 字节: {name}")
        if not isinstance(data, (bytes, bytearray)):
            raise ValueError(f"条目 {name} 的载荷必须是 bytes")
        offset = HEADER_SIZE + ENTRY_SIZE * len(entries) + len(payload)
        if offset % 4 != 0:
            raise ValueError("载荷起始偏移未 4 字节对齐")
        table += raw.ljust(NAME_LEN, b"\x00")
        table += struct.pack("<IIII", offset, len(data), crc32(data), 0)  # 末 4 字节保留
        payload += data
        while len(payload) % 4 != 0:
            payload += b"\x00"

    total_size = HEADER_SIZE + len(table) + len(payload)
    header = bytearray(HEADER_SIZE)
    header[0:4] = MAGIC
    struct.pack_into(_HEADER_FIELDS, header, 4, VERSION, 0, len(entries), design)
    # 12..16 保留（days 字段已移除，恒为 0）
    struct.pack_into("<III", header, 16, total_size, 0, 0)
    # 整包 CRC 覆盖头部之后全部字节（条目表 + 载荷）
    body_crc = crc32(bytes(table) + bytes(payload))
    struct.pack_into("<I", header, 20, body_crc)
    # 头部 CRC 覆盖前 24 字节
    struct.pack_into("<I", header, 24, crc32(bytes(header[:24])))
    return bytes(header) + bytes(table) + bytes(payload)


def unpack_container(blob: bytes):
    """解析容器，返回 (design, [(name, payload), ...])；用于按模板重打包。"""
    if blob[:4] != MAGIC:
        raise ValueError("不是 CLKP 容器")
    version, flags, entry_count, design = struct.unpack_from(_HEADER_FIELDS, blob, 4)
    if version != VERSION:
        raise ValueError(f"不支持的 CLKP 版本: {version}")
    entries = []
    for i in range(entry_count):
        off = HEADER_SIZE + i * ENTRY_SIZE
        name = blob[off:off + NAME_LEN].rstrip(b"\x00").decode("ascii")
        o, s, c = struct.unpack_from("<III", blob, off + 16)
        if crc32(blob[o:o + s]) != c:
            raise ValueError(f"条目 {name} CRC 校验失败")
        entries.append((name, blob[o:o + s]))
    return design, entries


def build_layout_json(meta: dict, design: int, source_size: int) -> dict:
    """把源尺寸坐标按 design/source_size 缩放，输出顶层单对象布局字典。"""
    scale = design / float(source_size)

    def box(v):
        x, y, w, h = v[:4]
        return {
            "x": round(x * scale), "y": round(y * scale),
            "w": round(w * scale), "h": round(h * scale),
            "size": round(h * scale), "adv": round(w * scale / 4),
            "adv_colon": round(w * scale / 8), "color": [255, 255, 255],
        }

    time_box = box(meta["time"])
    date_box = box(meta["date"])
    weekday = {k: date_box[k] for k in ("x", "w", "size", "adv", "adv_colon", "color")}
    weekday["y"] = date_box["y"] + date_box["h"]
    weekday["h"] = date_box["h"]
    tint_grid = [[[int(c) for c in cell[:3]] for cell in row] for row in meta["grid"]]
    return {
        "version": 1, "design": design,
        "time": time_box, "date": date_box, "weekday": weekday,
        "tint": {"grid": tint_grid},
    }


def repack_bg(template_path: str, png_path: str, out_path: str) -> None:
    """以模板 bin 为基底，替换 bg 为 360×360 JPEG，其余条目原样保留。"""
    from PIL import Image

    design, entries = unpack_container(open(template_path, "rb").read())
    if design != DESIGN:
        raise ValueError(f"模板 design={design}，预期 {DESIGN}")
    img = Image.open(png_path).convert("RGB")
    if img.size != (DESIGN, DESIGN):
        img = img.resize((DESIGN, DESIGN), Image.LANCZOS)
    buf = io.BytesIO()
    img.save(buf, format="JPEG", quality=92, subsampling=0, optimize=True)
    jpeg = buf.getvalue()

    replaced = False
    new_entries = []
    for name, payload in entries:
        if name == "bg":
            new_entries.append((name, jpeg))
            replaced = True
        else:
            new_entries.append((name, payload))
    if not replaced:
        raise ValueError("模板缺少 bg 条目")
    blob = pack_container(new_entries, design)
    with open(out_path, "wb") as f:
        f.write(blob)
    print(f"OK {out_path}: {len(blob)} bytes (bg {len(jpeg)}B, {len(new_entries)} entries)")


def main() -> int:
    ap = argparse.ArgumentParser(description="CLKP 钟表主题容器打包器")
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("repack-bg", help="仅替换 clock.bin 的 bg 底图")
    p.add_argument("--template", required=True, help="模板 clock.bin")
    p.add_argument("--png", required=True, help="新的 360×360 底图（PNG/JPEG 均可）")
    p.add_argument("--out", required=True, help="输出 clock.bin 路径")
    args = ap.parse_args()
    if args.cmd == "repack-bg":
        repack_bg(args.template, args.png, args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
