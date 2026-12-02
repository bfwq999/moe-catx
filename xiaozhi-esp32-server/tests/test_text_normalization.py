# -*- coding: utf-8 -*-
"""TTS 中文数字归一化（阿拉伯数字 -> 中文读法）单测。

被测对象：`core/utils/textUtils.normalize_cn_numbers`

背景：部分 TTS 引擎把阿拉伯数字按英文朗读（如"13点16分"读成
thirteen sixteen）。该归一化在 TTS 文本送入引擎前把数字转成中文读法，
仅改变朗读文本，字幕仍用原始文本。

覆盖：
  · 时间/计数/温度/百分比等中文语境数字正确转中文；
  · 英文标识符（GPT4 / v2 / 4G）、版本号（1.2.3）不被误转；
  · 超长纯整数串（手机号/证件号）逐位读，避免读成天文数值；
  · "第N名"等序数场景正确。

端口纪律：本组用例不起任何本地服务、不监听端口、不联网。
"""
import pytest

from core.utils.textUtils import normalize_cn_numbers as norm  # noqa: E402


@pytest.mark.parametrize(
    "src, expected",
    [
        # 用户原始场景：闹钟时间
        ("已为你设置13点16分的闹钟", "已为你设置十三点十六分的闹钟"),
        ("明天早上8点叫我起床", "明天早上八点叫我起床"),
        # 计数
        ("我有3只猫和12条狗", "我有三只猫和十二条狗"),
        ("第1名是小明", "第一名是小明"),
        # 小数 / 温度
        ("温度36.5度", "温度三十六点五度"),
        ("计算3.14乘以2", "计算三点一四乘以二"),
        # 百分比
        ("完成了50%", "完成了百分之五十"),
        # 普通金额（按数值读）
        ("价格是10000元", "价格是一万元"),
        ("1100000000 users", "十一亿 users"),  # 10 位按数值读
        ("12345678901 users", "一二三四五六七八九零一 users"),  # 11 位逐位读
        # 受保护：英文标识符 / 版本号
        ("版本1.2.3已发布", "版本1.2.3已发布"),
        ("使用GPT4和v2接口，下载4G文件", "使用GPT4和v2接口，下载4G文件"),
        # 超长纯整数串逐位读（电话/证件号）
        ("联系电话13800138000", "联系电话一三八零零一三八零零零"),
    ],
)
def test_normalize_cn_numbers(src, expected):
    assert norm(src) == expected


def test_normalize_empty():
    # 空串直接返回；函数对 None 也做了 not 短路保护
    assert norm("") == ""
    assert norm(None) is None


def test_normalize_pure_english_untouched():
    # 纯英文不应被改动（也没有数字可读）
    assert norm("hello world") == "hello world"
