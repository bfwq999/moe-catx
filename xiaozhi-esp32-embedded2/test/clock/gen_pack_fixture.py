#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""生成「生产者 → 消费者」往返夹具（IT-7 / UT-40）。

用**真实的打包器** `build_clock_theme.build_clock_theme` 组装 CLKP 容器
（`pack_container` 是本格式的唯一生产者函数），再交给**真实的设备侧解析器**
`test_clock_pack_roundtrip`（消费 `main/clock/include/clock_container.h`）校验。

媒体编码（JPEG）不在本用例范围：本环境无 Pillow，故 `bg` 用合成载荷占位——
校验的是**容器契约**（头 / 条目表 / 对齐 / CRC / 条目齐备 / 布局顶层键），
JPEG 解码与画面呈现由目标环境观测覆盖（见 integration-test.md §5）。

用法：python3 gen_pack_fixture.py <out.bin>
"""

import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ_ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
PACKER_DIR = os.path.join(
    os.path.dirname(PROJ_ROOT), "xiaozhi-esp32-scripts", "make_clock_assets"
)
sys.path.insert(0, PACKER_DIR)

from build_clock_theme import build_layout_json, pack_container  # noqa: E402

ART = os.path.join(PACKER_DIR, "art")


def png_width(path: str) -> int:
    """只读 PNG 头的 IHDR 宽度（不依赖 Pillow）。"""
    with open(path, "rb") as f:
        head = f.read(24)
    assert head[:8] == b"\x89PNG\r\n\x1a\n", "不是 PNG 文件"
    return struct.unpack(">I", head[16:20])[0]


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: gen_pack_fixture.py <out.bin>")
        return 2

    meta = json.load(open(os.path.join(ART, "meta.json"), "r", encoding="utf-8"))
    src_size = png_width(os.path.join(ART, "clean", "base.png"))
    design = 360
    layout = build_layout_json(meta["1"], design, src_size)

    # 合成载荷：只占位，不参与解码（媒体编码见文件头说明）
    entries = [
        ("layout", json.dumps(layout, ensure_ascii=False).encode("utf-8")),
        ("bg", b"\xFF\xD8\xFF\xE0" + bytes(range(256)) * 4),
        ("anim", struct.pack("<H", 0) + b"\x00" + b"\x00"),  # 无发光 / 无眨眼 / 无热气
    ]

    blob = pack_container(entries, design)
    with open(sys.argv[1], "wb") as f:
        f.write(blob)
    print(f"[ok] 夹具 {sys.argv[1]}：条目 {len(entries)} / 体积 {len(blob)} B")
    return 0


if __name__ == "__main__":
    sys.exit(main())
