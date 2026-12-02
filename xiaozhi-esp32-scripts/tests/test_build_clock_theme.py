# -*- coding: utf-8 -*-
"""打包工具（CLKP 容器唯一生产者）的契约单元测试（UT-40 / IT-7，T-18 / T-25）。

只测**纯函数**（不依赖 Pillow / numpy，无媒体编码）：
  · build_layout_json —— 顶层 time / date / weekday / tint（DEC-9 / DEC-11）
  · pack_container    —— 头 / 条目表 / 4 字节对齐 / 整包 CRC / 条目 CRC（data-model.md §1.1）

跨语言的「生产者 → 消费者」往返（本文件产出 → 设备侧 clock_container.h 解析）由
embedded2 的 `ctest -R clock_pack_roundtrip` 承担，两侧共用同一份契约。

`esp` 环境未装 pytest 时，本文件附 `__main__` 自跑入口（以退出码表达成败）。
"""

import json
import os
import struct
import sys
import unittest
import zlib

SCRIPTS_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PACKER_DIR = os.path.join(SCRIPTS_ROOT, "make_clock_assets")
ART = os.path.join(PACKER_DIR, "art")
sys.path.insert(0, PACKER_DIR)

from build_clock_theme import (  # noqa: E402
    HEADER_SIZE,
    MAGIC,
    NAME_LEN,
    VERSION,
    build_layout_json,
    pack_container,
)

HEADER_FIELDS = "<HHHH"


def crc32(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def entries_of(blob: bytes):
    """按 data-model.md §1.1 解析条目表，返回 [(name, offset, size, crc)]。"""
    (entry_count,) = struct.unpack_from("<H", blob, 8)
    out = []
    for i in range(entry_count):
        off = HEADER_SIZE + i * 32
        name = blob[off:off + NAME_LEN].rstrip(b"\x00").decode("ascii")
        o, s, c = struct.unpack_from("<III", blob, off + 16)
        out.append((name, o, s, c))
    return out


DAY_META = {
    "time": [20, 40, 220, 120],
    "date": [30, 140, 190, 180],
    "digits": [[0, 0], [40, 0]],
    "colon": [10, 20, 30],
    "datecol": [11, 21, 31],
    "grid": [[[i * 51, 0, 0] for i in range(6)] for _ in range(4)],
}


class TestBuildLayoutJson(unittest.TestCase):
    """UT-40a：布局退化为顶层单对象（DEC-9），并补 weekday 盒（DEC-11）。"""

    def test_top_level_keys_only(self):
        layout = build_layout_json(DAY_META, 360, 360)
        self.assertEqual(layout["version"], 1)
        self.assertEqual(layout["design"], 360)
        self.assertIn("time", layout)
        self.assertIn("date", layout)
        self.assertIn("weekday", layout)
        self.assertIn("tint", layout)
        self.assertNotIn("days", layout)

    def test_weekday_box_below_date(self):
        layout = build_layout_json(DAY_META, 360, 360)
        d, w = layout["date"], layout["weekday"]
        self.assertEqual(w["x"], d["x"])
        self.assertEqual(w["y"], d["y"] + d["h"])
        self.assertEqual(w["w"], d["w"])
        self.assertEqual(w["size"], d["size"])

    def test_coords_scaled_by_design(self):
        a = build_layout_json(DAY_META, 360, 720)   # 源尺寸 720 ⇒ 缩放 0.5
        self.assertEqual(a["time"]["x"], 10)
        self.assertEqual(a["time"]["y"], 20)
        b = build_layout_json(DAY_META, 360, 360)   # 源尺寸 360 ⇒ 缩放 1
        self.assertEqual(b["time"]["x"], 20)

    def test_tint_is_top_level_and_4x6x3(self):
        layout = build_layout_json(DAY_META, 360, 360)
        self.assertEqual(len(layout["tint"]["grid"]), 4)
        self.assertEqual(len(layout["tint"]["grid"][0]), 6)
        self.assertEqual(len(layout["tint"]["grid"][0][0]), 3)

    def test_real_meta_produces_parsable_layout(self):
        """用随仓的真实 art/meta.json 构造，断言产出仍是合法顶层布局。"""
        meta_path = os.path.join(ART, "meta.json")
        if not os.path.isfile(meta_path):
            self.skipTest("art/meta.json 不在仓内（素材未随仓）")
        with open(meta_path, "r", encoding="utf-8") as f:
            meta = json.load(f)
        layout = build_layout_json(meta["1"], 360, 360)
        for key in ("time", "date", "weekday", "tint"):
            self.assertIn(key, layout)
        for key in ("x", "y", "w", "h", "size", "adv", "adv_colon", "color"):
            self.assertIn(key, layout["time"])
            self.assertIn(key, layout["date"])
            self.assertIn(key, layout["weekday"])
        self.assertNotIn("days", layout)


class TestPackContainer(unittest.TestCase):
    """UT-40b：容器组装与 data-model.md §1.1 逐字段对齐。"""

    def setUp(self):
        self.entries = [
            ("layout", b'{"version":1}'),
            ("bg", b"\xFF\xD8" + b"\x00" * 1001),   # 奇数长度：用于验证 4 字节对齐填充
            ("anim", b"\x00" * 4),
        ]
        self.blob = pack_container(self.entries, 360)

    def test_header_fields(self):
        b = self.blob
        self.assertEqual(b[:4], MAGIC)
        version, flags, entry_count, design = struct.unpack_from(HEADER_FIELDS, b, 4)
        self.assertEqual(version, VERSION)
        self.assertEqual(flags, 0)
        self.assertEqual(entry_count, len(self.entries))
        self.assertEqual(design, 360)
        self.assertEqual(b[12:16], b"\x00\x00\x00\x00")   # days 字段已移除

    def test_total_size_and_checksums(self):
        b = self.blob
        total_size, total_crc, header_crc = struct.unpack_from("<III", b, 16)
        self.assertEqual(total_size, len(b))
        # 整包 CRC 覆盖 header 之后的全部字节（条目表 + 载荷）
        self.assertEqual(total_crc, crc32(b[HEADER_SIZE:]))
        self.assertEqual(header_crc, crc32(b[:24]))

    def test_entry_table_alignment_and_crc(self):
        table = entries_of(self.blob)
        self.assertEqual([t[0] for t in table], [n for n, _ in self.entries])
        for name, off, size, crc in table:
            self.assertEqual(off % 4, 0, f"{name} 载荷未按 4 字节对齐")
            self.assertLessEqual(off + size, len(self.blob), f"{name} 载荷越界")
            self.assertEqual(crc, crc32(self.blob[off:off + size]), f"{name} 条目 CRC 不符")

    def test_payloads_are_appended_with_padding(self):
        table = {t[0]: t for t in entries_of(self.blob)}
        for name, payload in self.entries:
            off, size = table[name][1], table[name][2]
            self.assertEqual(size, len(payload))
            self.assertEqual(self.blob[off:off + size], payload)

    def test_overlong_entry_name_rejected(self):
        with self.assertRaises(ValueError):
            pack_container([("x" * (NAME_LEN + 1), b"ab")], 360)

    def test_size_budget(self):
        # 单主题预算 1 MiB（data-model.md §4.2）：结构开销本身远小于此
        self.assertLess(len(self.blob), 1024 * 1024)


if __name__ == "__main__":
    unittest.main(verbosity=2)
