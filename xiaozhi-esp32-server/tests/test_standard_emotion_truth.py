# -*- coding: utf-8 -*-
"""跨仓标准表情真源漂移守护（20261116_standard-emotion-set，AC-106 / server-api §1.5）。

真源唯一来源（CHK-5 裁定）：跨仓共享文件
    xiaozhi-esp32-scripts/make_human_assets/data/standard_emotions.json
（标准表情权重表 emotions + 遗留符号兜底表 symbol_fallback）。

本文件断言（同一文件两种读法 + 结构冻结契约）：
  ① 服务端生产读取侧 `expression_catalog.load_standard_emotions()` 与
    直读 scripts 仓文件原文逐键一致（两种读法同一文件、防读取侧私改降级）；
  ② 结构冻结：6 档齐备、权重为有界整数且区间 [-5, +4]、缺省档位权重与
    server-api §1.5 一致（love +4 / joy +3 / surprise +1 / calm 0 / sad -4 /
    angry -5）——清单项缺权重判非法（AC-106）；
  ③ 符号兜底映射：恰 23 兜底键（原 EMOJI_MAP 存量符号集，AC-113 退役后的唯一
    留存形态）、每键恰归 6 档之一（值域合法；缺符号 → 中性，不判非法）。

端口纪律：本组用例不起任何本地服务、不监听端口、不联网、不读写 data/xiaozhi.db
（仅直读跨仓真源文件）。
"""
import json
import os
from pathlib import Path

from core.utils import expression_catalog  # noqa: E402

# server-api §1.5 冻结缺省档位与权重（权重区间 [-5, +4]）
EXPECTED_TIERS = {
    "love": 4, "joy": 3, "surprise": 1, "calm": 0, "sad": -4, "angry": -5,
}
WEIGHT_RANGE = (-5, 4)

# 存量 23 兜底符号（AC-113：EMOJI_MAP 符号集唯一留存形态）
EXPECTED_FALLBACK_COUNT = 23


def _truth_path() -> Path:
    return expression_catalog._truth_path()


def test_AC106_1_truth_source_dual_read_consistent():
    """同一真源两种读法一致：生产 API 读侧 == 直读 scripts 仓文件原文（消费节逐键）。

    load_standard_emotions() 返回其消费的 {"emotions", "symbol_fallback"} 两节；
    对拍按这两节逐键比对（文件顶部的 version 等元数据键不属消费载荷）。
    """
    path = _truth_path()
    assert path.is_file(), f"跨仓真源文件缺失：{path}"
    loaded = expression_catalog.load_standard_emotions()
    raw = json.loads(path.read_text(encoding="utf-8"))
    assert set(loaded) == {"emotions", "symbol_fallback"}, (
        f"生产读侧应仅返回两消费节，实际键：{sorted(loaded)}"
    )
    for section in ("emotions", "symbol_fallback"):
        assert loaded[section] == raw.get(section), (
            f"load_standard_emotions()['{section}'] 与直读文件原文不一致"
            "（读取侧存在私改/降级）"
        )
    # 缺省解析落点 = 工作区 scripts 仓（跨仓唯一真源位置；环境变量显式改道时豁免）
    if not os.environ.get(expression_catalog.STANDARD_EMOTIONS_ENV):
        workspace_root = Path(expression_catalog.__file__).resolve().parents[3]
        assert path == (
            workspace_root / "xiaozhi-esp32-scripts" / "make_human_assets"
            / "data" / "standard_emotions.json"
        ), f"真源应落在 scripts 仓共享数据目录，实际 {path}"


def test_AC106_2_emotions_six_tiers_bounded_weights():
    """结构冻结：6 档齐备、权重有界整数 [-5,+4]、缺省档位权重与 §1.5 一致。"""
    emotions = expression_catalog.load_standard_emotions()["emotions"]
    assert set(emotions) == set(EXPECTED_TIERS), (
        f"标准表情档位漂移：期望 6 档 {sorted(EXPECTED_TIERS)}，"
        f"实际 {sorted(emotions)}"
    )
    bad_weight = {
        name: w for name, w in emotions.items()
        if not isinstance(w, int) or isinstance(w, bool)
        or not (WEIGHT_RANGE[0] <= w <= WEIGHT_RANGE[1])
    }
    assert not bad_weight, (
        f"权重缺项/越界（清单非法，AC-106）：{bad_weight}"
        f"（合法区间 [{WEIGHT_RANGE[0]}, {WEIGHT_RANGE[1]}]）"
    )
    drifted = {n: (w, EXPECTED_TIERS[n]) for n, w in emotions.items()
               if w != EXPECTED_TIERS[n]}
    assert not drifted, f"缺省档位权重与 server-api §1.5 漂移（期望,实际）：{drifted}"


def test_AC106_3_symbol_fallback_23_keys_valid_domain():
    """符号兜底映射：恰 23 兜底键、每键恰归 6 档之一（值域合法）。"""
    truth = expression_catalog.load_standard_emotions()
    fallback = truth["symbol_fallback"]
    tiers = set(truth["emotions"])
    assert len(fallback) == EXPECTED_FALLBACK_COUNT, (
        f"兜底映射键数漂移：{len(fallback)} != {EXPECTED_FALLBACK_COUNT}"
        "（存量 EMOJI_MAP 符号集应完整留存为兜底映射，AC-113）"
    )
    bad_keys = [k for k in fallback if not (isinstance(k, str) and len(k) == 1)]
    assert not bad_keys, f"兜底键应为单符号 emoji：{bad_keys}"
    bad_values = {k: v for k, v in fallback.items() if v not in tiers}
    assert not bad_values, (
        f"兜底归档值越界（须为 6 档之一 {sorted(tiers)}）：{bad_values}"
    )
