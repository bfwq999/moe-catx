#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""出厂 clock.bin（派生自内置默认主题 rodata）生成与一致性回归测试。

守护 DEC-22 契约：出厂 `main/assets/clock/clock.bin` 必须与固件 rodata 中的
`kDefaultThemeBytes` 完全一致（视觉等同内置默认主题），且是合法 CLKP 容器。
防止将来改了 rodata / 打包脚本却忘重烤出厂文件，导致真机首启落到 fallback 路径。
"""
import os
import re
import subprocess
import sys
import tempfile
import unittest
import zlib

SCRIPT = os.path.join(os.path.dirname(__file__), "..", "make_clock_assets",
                      "gen_default_clock_bin.py")
EMBEDDED2 = os.path.normpath(os.path.join(
    os.path.dirname(__file__), "..", "..", "xiaozhi-esp32-embedded2"))
CC_PATH = os.path.join(EMBEDDED2, "main", "clock", "clock_default_theme.cc")
ASSET_BIN = os.path.join(EMBEDDED2, "main", "assets", "clock", "clock.bin")


def extract_rodata_bytes(cc_text):
    m = re.search(r"kDefaultThemeBytes\[[^\]]*\]\s*=\s*\{(.*?)\};", cc_text, re.S)
    if not m:
        raise AssertionError("kDefaultThemeBytes not found in " + CC_PATH)
    hexes = re.findall(r"0x([0-9A-Fa-f]{2})", m.group(1))
    return bytes(int(h, 16) for h in hexes)


def is_valid_clkp(data):
    if data[:4] != b"CLKP":
        return False
    if (zlib.crc32(data[:24]) & 0xFFFFFFFF) != int.from_bytes(data[24:28], "little"):
        return False
    if (zlib.crc32(data[32:]) & 0xFFFFFFFF) != int.from_bytes(data[20:24], "little"):
        return False
    return True


class GenDefaultClockBinTest(unittest.TestCase):
    def test_script_emits_rodata_bytes_and_valid_clkp(self):
        self.assertTrue(os.path.exists(CC_PATH), "missing " + CC_PATH)
        with open(CC_PATH, "r", encoding="utf-8", errors="ignore") as f:
            cc_text = f.read()
        expected = extract_rodata_bytes(cc_text)
        self.assertGreater(len(expected), 0)

        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "clock.bin")
            r = subprocess.run([sys.executable, SCRIPT, CC_PATH, out],
                               capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            with open(out, "rb") as f:
                got = f.read()
        self.assertTrue(is_valid_clkp(got), "produced file is not valid CLKP")
        self.assertEqual(got, expected,
                         "出厂 clock.bin 必须与内置默认主题 rodata 字节完全一致（DEC-22）")

    def test_checked_in_asset_matches_rodata(self):
        if not os.path.exists(ASSET_BIN):
            self.skipTest("出厂镜像资源不存在：" + ASSET_BIN)
        with open(CC_PATH, "r", encoding="utf-8", errors="ignore") as f:
            cc_text = f.read()
        expected = extract_rodata_bytes(cc_text)
        with open(ASSET_BIN, "rb") as f:
            got = f.read()
        self.assertTrue(is_valid_clkp(got), "已入库 clock.bin 不是合法 CLKP")
        self.assertEqual(got, expected,
                         "main/assets/clock/clock.bin 与 rodata 不一致，需重烤（DEC-22）")


if __name__ == "__main__":
    unittest.main()
