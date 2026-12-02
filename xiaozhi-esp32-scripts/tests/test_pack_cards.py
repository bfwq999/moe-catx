# -*- coding: utf-8 -*-
"""表情卡打包期校验 + 标准表情跨仓真源文件的单元测试（AC-105 / AC-106，T38-1）。

覆盖：
  · AC-105：pack_rig 打包期对 theme.json 顶层 cards[] 的结构校验
    （symbol 非空且主题内唯一 / name、desc 非空 / expr ∈ expressions /
      standard ∈ 标准表情真源清单；无 cards 放行；
      任一违反 → 打包失败（PACK FAIL，退出码 1）且不留半成品产物）
  · AC-106：标准表情跨仓真源文件 make_human_assets/data/standard_emotions.json
    的结构完备性（直读真实文件，禁 mock）

夹具：整目录复制 paopao 真源主题到临时目录后改写 theme.json，
不写入仓内主题源目录；打包走 pack_rig.main() 端到端（含既有失败路径）。

`esp` 环境未装 pytest 时，本文件附 `__main__` 自跑入口（以退出码表达成败）。
"""

import contextlib
import io
import json
import os
import shutil
import sys
import tempfile
import unittest
from unittest import mock

SCRIPTS_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HUMAN_DIR = os.path.join(SCRIPTS_ROOT, "make_human_assets")
PAOPAO_SRC = os.path.join(HUMAN_DIR, "themes", "paopao")
TRUTH_PATH = os.path.join(HUMAN_DIR, "data", "standard_emotions.json")
sys.path.insert(0, HUMAN_DIR)

import pack_rig  # noqa: E402


def _make_theme_copy(tmp_root, mutate=None, name="paopao_copy"):
    """复制 paopao 真源主题到临时目录，按 mutate(theme_dict) 改写 theme.json。"""
    theme_dir = os.path.join(tmp_root, name)
    shutil.copytree(PAOPAO_SRC, theme_dir,
                    ignore=shutil.ignore_patterns("emote.bin"))
    manifest = os.path.join(theme_dir, "theme.json")
    with open(manifest, encoding="utf-8") as f:
        theme = json.load(f)
    if mutate is not None:
        mutate(theme)
        with open(manifest, "w", encoding="utf-8") as f:
            json.dump(theme, f, ensure_ascii=False, indent=2)
    return theme_dir


def _card(**kw):
    """一张默认合法卡（symbol 唯一 / name、desc 非空 / expr 存在 / standard 在清单内）。"""
    card = {"symbol": "😀", "name": "开心卡", "desc": "开心时播", "expr": "HAPPY",
            "standard": "love"}
    card.update(kw)
    return card


def _run_pack(tmp_root, theme_name, out_path):
    """在临时主题根上跑 pack_rig.main()，返回 (退出码, stdout 文本)。"""
    argv = ["pack_rig.py", "--theme", theme_name, "--out", out_path]
    buf = io.StringIO()
    with mock.patch.object(pack_rig, "THEMES", tmp_root), \
         mock.patch.object(sys, "argv", argv), \
         contextlib.redirect_stdout(buf):
        rc = pack_rig.main()
    return rc, buf.getvalue()


class CardPackValidationTests(unittest.TestCase):
    """AC-105：打包期表情卡结构校验。"""

    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="pack_cards_")
        self.addCleanup(shutil.rmtree, self.tmp, True)

    def test_AC105_1_valid_theme_with_cards_passes(self):
        cards = [_card(),
                 _card(symbol="🥰", name="爱心卡", desc="爱心眼时播", expr="HEART_EYES")]
        _make_theme_copy(self.tmp, mutate=lambda t: t.update(cards=cards))
        out = os.path.join(self.tmp, "out.bin")
        rc, log = _run_pack(self.tmp, "paopao_copy", out)
        self.assertEqual(rc, 0, log)
        self.assertIn("PACK OK", log)
        self.assertTrue(os.path.isfile(out), "合法卡主题应产出资源包")

    def test_AC105_2_card_expr_not_in_expressions_rejected(self):
        _make_theme_copy(self.tmp,
                         mutate=lambda t: t.update(cards=[_card(expr="NO_SUCH_EXPR")]))
        out = os.path.join(self.tmp, "out.bin")
        rc, log = _run_pack(self.tmp, "paopao_copy", out)
        self.assertEqual(rc, 1, log)
        self.assertIn("PACK FAIL", log)
        self.assertIn("不存在", log)
        self.assertFalse(os.path.isfile(out), "非法包不得留下半成品产物")

    def test_AC105_3_card_symbol_duplicated_rejected(self):
        cards = [_card(), _card(name="重复符号卡", desc="symbol 与第一张相同")]
        _make_theme_copy(self.tmp, mutate=lambda t: t.update(cards=cards))
        out = os.path.join(self.tmp, "out.bin")
        rc, log = _run_pack(self.tmp, "paopao_copy", out)
        self.assertEqual(rc, 1, log)
        self.assertIn("PACK FAIL", log)
        self.assertIn("重复", log)
        self.assertFalse(os.path.isfile(out), "非法包不得留下半成品产物")

    def test_AC105_4_card_standard_outside_list_rejected(self):
        _make_theme_copy(self.tmp,
                         mutate=lambda t: t.update(cards=[_card(standard="bogus")]))
        out = os.path.join(self.tmp, "out.bin")
        rc, log = _run_pack(self.tmp, "paopao_copy", out)
        self.assertEqual(rc, 1, log)
        self.assertIn("PACK FAIL", log)
        self.assertIn("标准表情清单", log)
        self.assertFalse(os.path.isfile(out), "非法包不得留下半成品产物")

    def test_AC105_5_card_desc_missing_rejected(self):
        card = _card()
        del card["desc"]
        _make_theme_copy(self.tmp, mutate=lambda t: t.update(cards=[card]))
        out = os.path.join(self.tmp, "out.bin")
        rc, log = _run_pack(self.tmp, "paopao_copy", out)
        self.assertEqual(rc, 1, log)
        self.assertIn("PACK FAIL", log)
        self.assertIn("desc", log)
        self.assertFalse(os.path.isfile(out), "非法包不得留下半成品产物")

    def test_AC105_6_theme_without_cards_passes(self):
        # 现状回归：无 cards 键的主题（paopao 真源原样）照常打包
        _make_theme_copy(self.tmp)
        out = os.path.join(self.tmp, "out.bin")
        rc, log = _run_pack(self.tmp, "paopao_copy", out)
        self.assertEqual(rc, 0, log)
        self.assertIn("PACK OK", log)


class StandardEmotionsTruthTests(unittest.TestCase):
    """AC-106：标准表情跨仓真源文件结构完备性（直读真实文件，禁 mock）。"""

    @staticmethod
    def _load_truth():
        with open(TRUTH_PATH, encoding="utf-8") as f:
            return json.load(f)

    def test_AC106_1_standard_emotions_truth_complete(self):
        data = self._load_truth()
        self.assertEqual(data.get("version"), 1)
        emotions = data["emotions"]
        self.assertIsInstance(emotions, dict)
        self.assertEqual(set(emotions),
                         {"love", "joy", "surprise", "calm", "sad", "angry"})
        self.assertEqual(len(emotions), 6)
        for name, weight in emotions.items():
            self.assertIsInstance(name, str)
            self.assertIsInstance(weight, int)
            self.assertNotIsInstance(weight, bool)
            self.assertGreaterEqual(weight, -5)
            self.assertLessEqual(weight, 4)
        self.assertEqual(emotions,
                         {"love": 4, "joy": 3, "surprise": 1, "calm": 0,
                          "sad": -4, "angry": -5})

    def test_AC106_2_symbol_fallback_complete(self):
        data = self._load_truth()
        fallback = data["symbol_fallback"]
        emotions = data["emotions"]
        self.assertIsInstance(fallback, dict)
        self.assertEqual(len(fallback), 23)
        self.assertEqual(
            set(fallback),
            {"😍", "😘", "🤤", "😳",
             "🙂", "😆", "😂", "😎", "😌", "😉", "😜", "😏", "🎵",
             "😲", "😱",
             "😶", "🤔", "📢", "😴",
             "😔", "😭", "🙄",
             "😠"})
        for sym, emo in fallback.items():
            self.assertIsInstance(sym, str)
            self.assertIsInstance(emo, str)
            self.assertIn(emo, emotions)


if __name__ == "__main__":
    unittest.main(verbosity=2)
