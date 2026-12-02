# -*- coding: utf-8 -*-
"""LLM 思考模式参数控制单测（20261101_llm-thinking-config / 组件 llm-provider）。

覆盖：
- AC-1 显式配置 enable_thinking 优先生效（true / false 两分支，含布尔字符串宽松写法）
- AC-2 未显式配置时平台域自动禁用兜底（现状行为不回归）
- AC-3 未显式配置且域名不命中时不携带任何思考参数
- AC-4 response / response_with_functions 两条链路装配行为一致
- AC-5 非法配置值告警并安全回退平台域兜底

运行环境需已安装 server 依赖（openai / pytest）：
    conda activate esp
    pytest tests/test_llm_thinking_config.py -v
"""
import os
import sys

import pytest

# 让 tests/ 能 import core.*
SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if SERVER_ROOT not in sys.path:
    sys.path.insert(0, SERVER_ROOT)

from core.providers.llm.openai.openai import LLMProvider  # noqa: E402

# 典型 base_url：阿里云百炼 MaaS（命中 aliyuncs.com 域兜底）
ALIYUN_MAES_URL = "https://llm-nexg1rikgs9vuf61.cn-beijing.maas.aliyuncs.com/compatible-mode/v1"
BIGMODEL_URL = "https://open.bigmodel.cn/api/paas/v4"
OPENAI_URL = "https://api.openai.com/v1"

DIALOGUE = [{"role": "user", "content": "你好"}]
FUNCTIONS = [{
    "type": "function",
    "function": {"name": "get_weather", "description": "查天气", "parameters": {"type": "object"}},
}]


class _FakeStream:
    """空流桩：请求参数已被捕获，迭代体不产生内容"""

    def __init__(self):
        self._chunks = []

    def __iter__(self):
        return iter(self._chunks)

    def close(self):
        pass


class _FakeCompletions:
    """捕获 create() 请求参数的桩"""

    def __init__(self):
        self.last_kwargs = None
        self._stream = _FakeStream()

    def create(self, **kwargs):
        self.last_kwargs = kwargs
        return self._stream


class _FakeClient:
    def __init__(self):
        self.completions = _FakeCompletions()
        self.chat = type("Chat", (), {})()
        self.chat.completions = self.completions


def make_provider(base_url, enable_thinking=None):
    """构造被测 provider 并替换桩客户端（不发生真实网络请求）"""
    config = {"model_name": "test-model", "api_key": "test-key", "base_url": base_url}
    if enable_thinking is not None:
        config["enable_thinking"] = enable_thinking
    provider = LLMProvider(config)
    fake_client = _FakeClient()
    provider.client = fake_client
    return provider, fake_client


def thinking_body(kwargs):
    """取请求中与思考模式相关的参数键值（无 extra_body 视为空）"""
    return {k: v for k, v in (kwargs.get("extra_body") or {}).items()
            if k in ("enable_thinking", "thinking")}


# ---------------------------------------------------------------------------
# AC-1 显式配置优先生效
# ---------------------------------------------------------------------------
@pytest.mark.parametrize("value,expected", [
    (True, True),
    (False, False),
    ("true", True),
    ("True", True),
    (" yes ", True),
    ("1", True),
    ("false", False),
    ("FALSE", False),
    ("Off", False),
    ("0", False),
])
def test_AC1_explicit_config_overrides_domain(value, expected):
    """AC-1 显式配置（含布尔字符串宽松写法）优先于域兜底，参数取配置值且无兜底参数混入"""
    provider, fake = make_provider(ALIYUN_MAES_URL, enable_thinking=value)
    list(provider.response("sess", DIALOGUE))
    body = thinking_body(fake.completions.last_kwargs)
    assert body == {"enable_thinking": expected}


def test_AC1_explicit_config_on_non_aliyun_domain():
    """AC-1 显式配置在非命中域同样生效（不再有域兜底参数）"""
    provider, fake = make_provider(OPENAI_URL, enable_thinking=True)
    list(provider.response("sess", DIALOGUE))
    assert thinking_body(fake.completions.last_kwargs) == {"enable_thinking": True}


# ---------------------------------------------------------------------------
# AC-2 平台域兜底不回归
# ---------------------------------------------------------------------------
def test_AC2_aliyun_domain_fallback_unchanged():
    """AC-2 未配置时阿里云域仍自动注入 enable_thinking: False（现状行为零变更）"""
    provider, fake = make_provider(ALIYUN_MAES_URL)
    list(provider.response("sess", DIALOGUE))
    assert thinking_body(fake.completions.last_kwargs) == {"enable_thinking": False}


def test_AC2_bigmodel_domain_fallback_unchanged():
    """AC-2 未配置时 bigmodel 域仍注入 thinking.type=disabled（参数形态零变更）"""
    provider, fake = make_provider(BIGMODEL_URL)
    list(provider.response("sess", DIALOGUE))
    assert thinking_body(fake.completions.last_kwargs) == {"thinking": {"type": "disabled"}}


# ---------------------------------------------------------------------------
# AC-3 未命中域零注入
# ---------------------------------------------------------------------------
def test_AC3_no_domain_match_no_thinking_params():
    """AC-3 未配置且域名不命中时请求不携带任何思考模式参数"""
    provider, fake = make_provider(OPENAI_URL)
    list(provider.response("sess", DIALOGUE))
    assert thinking_body(fake.completions.last_kwargs) == {}


# ---------------------------------------------------------------------------
# AC-4 双链路一致
# ---------------------------------------------------------------------------
@pytest.mark.parametrize("base_url,enable_thinking,expected", [
    (ALIYUN_MAES_URL, True, {"enable_thinking": True}),
    (ALIYUN_MAES_URL, None, {"enable_thinking": False}),
    (OPENAI_URL, True, {"enable_thinking": True}),
    (OPENAI_URL, None, {}),
])
def test_AC4_functions_stream_same_semantics(base_url, enable_thinking, expected):
    """AC-4 函数调用链路的思考参数装配与主对话链路口径一致"""
    provider, fake = make_provider(base_url, enable_thinking=enable_thinking)
    for _content, _tool_calls in provider.response_with_functions("sess", DIALOGUE, FUNCTIONS):
        pass
    assert thinking_body(fake.completions.last_kwargs) == expected


# ---------------------------------------------------------------------------
# AC-5 非法配置值安全回退
# ---------------------------------------------------------------------------
@pytest.mark.parametrize("bad_value", ["abc", "", 123, [], None])
def test_AC5_invalid_value_falls_back_to_domain(bad_value):
    """AC-5 非法/空配置值告警并按未配置处理：回退域兜底、请求不携带非法参数"""
    provider, fake = make_provider(ALIYUN_MAES_URL, enable_thinking=bad_value)
    list(provider.response("sess", DIALOGUE))
    body = thinking_body(fake.completions.last_kwargs)
    if bad_value is None:
        # 未配置键与显式 None 等价：走域兜底
        assert body == {"enable_thinking": False}
    else:
        assert body == {"enable_thinking": False}


def test_AC5_invalid_value_no_injection_on_unmatched_domain():
    """AC-5 非法值在未命中域下不产生任何思考参数注入"""
    provider, fake = make_provider(OPENAI_URL, enable_thinking="abc")
    list(provider.response("sess", DIALOGUE))
    assert thinking_body(fake.completions.last_kwargs) == {}
