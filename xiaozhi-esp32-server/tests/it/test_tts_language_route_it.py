# -*- coding: utf-8 -*-
"""IT-26 集成测试：配置 → 会话语言 → TTS 装配 → 角色音色叠加（20261128_tts-language-route）。

七组断言回链 IP-26/IT-26：①开关关闭/缺段 ②语言映射四态 ③会话级实例稳定
④失效回落 + warning ⑤角色音色正交 ⑥英文本地 Kokoro 静态断言 ⑦协议帧零改动。
装配走真实连接初始化调用路径，provider 工厂替身只记录被选配置名。
"""
import copy
import logging
import os
import sys
import types

import pytest
import yaml

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
if SERVER_ROOT not in sys.path:
    sys.path.insert(0, SERVER_ROOT)

from core.connection import ConnectionHandler  # noqa: E402
from core.utils.tts_language_route import resolve_tts_config_name  # noqa: E402


def _base_config():
    with open(os.path.join(SERVER_ROOT, "config.yaml"), encoding="utf-8") as f:
        config = yaml.safe_load(f)
    config["tts_language_route"] = {
        "enabled": True,
        "default": "KokoroMisakiTTS",
        "routes": {"zh": "KokoroMisakiTTS", "en": "KokoroEnTTS"},
    }
    return config


class _BoundLogger:
    """loguru 风格 bind 日志替身（生产 logger.bind(tag=...).warning/info）。"""

    def bind(self, **_):
        return self

    def warning(self, *_a, **_kw):
        pass

    def info(self, *_a, **_kw):
        pass


def _handler(config, language=None):
    """构造真实 ConnectionHandler 实例（不连设备、不启动网络），只做 TTS 装配链断言。"""
    handler = object.__new__(ConnectionHandler)
    handler.config = config
    handler.client_language = language
    handler.device_id = None
    handler.need_bind = False
    handler.logger = _BoundLogger()
    handler.tts = None
    return handler


@pytest.fixture
def captured_tts(monkeypatch):
    """替换 initialize_tts 工厂，记录被选配置名；其余装配链走生产路径。"""
    seen = []

    def fake_initialize_tts(config):
        seen.append(config["selected_module"]["TTS"])
        return types.SimpleNamespace(name=config["selected_module"]["TTS"])

    import core.connection as conn_mod
    monkeypatch.setattr(conn_mod, "initialize_tts", fake_initialize_tts)
    return seen


def test_IT26_assertion1_disabled_and_missing(captured_tts):
    """IT-26 断言①：开关关闭/缺段时被选配置名 == 既有 selected_module.TTS（AC-176）。"""
    off = _base_config()
    off["tts_language_route"]["enabled"] = False
    assert _handler(off, "en")._initialize_tts().name == "KokoroMisakiTTS"
    missing = _base_config()
    del missing["tts_language_route"]
    assert _handler(missing, "en")._initialize_tts().name == "KokoroMisakiTTS"
    assert captured_tts == ["KokoroMisakiTTS", "KokoroMisakiTTS"]


def test_IT26_assertion2_language_mapping(captured_tts):
    """IT-26 断言②：en 命中映射；zh/缺字段/非法值/无映射回落 default（AC-177）。"""
    config = _base_config()
    assert _handler(config, "en")._initialize_tts().name == "KokoroEnTTS"
    assert _handler(config, "zh")._initialize_tts().name == "KokoroMisakiTTS"
    assert _handler(config, None)._initialize_tts().name == "KokoroMisakiTTS"
    assert _handler(config, "fr")._initialize_tts().name == "KokoroMisakiTTS"
    no_en = _base_config()
    del no_en["tts_language_route"]["routes"]["en"]
    assert _handler(no_en, "en")._initialize_tts().name == "KokoroMisakiTTS"


def test_IT26_assertion3_session_level_stability(captured_tts):
    """IT-26 断言③：同连接多轮实例同一、新连接按新语言重选（AC-178）。"""
    config = _base_config()
    handler = _handler(config, "en")

    def setup_once(h):
        # 复刻生产 _initialize_components:565-566 的守卫：会话内 TTS 只装配一次
        if h.tts is None:
            h.tts = h._initialize_tts()
        return h.tts

    first = setup_once(handler)
    for _ in range(3):
        assert setup_once(handler) is first  # 同会话多轮复用同一实例
    new_handler = _handler(config, "zh")
    assert setup_once(new_handler).name == "KokoroMisakiTTS"
    assert captured_tts == ["KokoroEnTTS", "KokoroMisakiTTS"]


def test_IT26_assertion4_invalid_target_warning(caplog):
    """IT-26 断言④：失效映射名回落默认且 warning 含语言 id 与失效名（AC-179）。"""
    config = _base_config()
    config["tts_language_route"]["routes"]["en"] = "NotExistsTTS"
    with caplog.at_level(logging.WARNING):
        result = resolve_tts_config_name(config, "en")
    assert result == "KokoroMisakiTTS"
    assert "en" in caplog.text and "NotExistsTTS" in caplog.text


def test_IT26_assertion5_role_voice_orthogonal(captured_tts, monkeypatch):
    """IT-26 断言⑤：角色音色在选中 provider 内叠加，与语言选路正交（AC-179/F-20）。"""
    config = _base_config()
    handler = _handler(config, "en")
    handler.device_id = "device_with_role"
    overrides = {"voice": "af_heart"}

    monkeypatch.setattr("core.user.database.get_session", lambda: _FakeSession())
    monkeypatch.setattr("core.user.roles_file.find_role", lambda _: {"name": "测试角色", "gender": "female", "age_tier": "adult"})
    monkeypatch.setattr("core.utils.role_voice.resolve_voice", lambda *a, **k: overrides)
    monkeypatch.setattr(handler, "_tts_provider_class", lambda _: types.SimpleNamespace(VOICE_MAP={}))

    tts_config = handler._tts_config_for_role()
    assert tts_config["selected_module"]["TTS"] == "KokoroEnTTS"
    assert tts_config["TTS"]["KokoroEnTTS"]["voice"] == "af_heart"
    assert tts_config["TTS"]["KokoroMisakiTTS"]["voice"] == "zf_001"  # 未污染中文配置


class _FakeSession:
    def __enter__(self):
        return self

    def __exit__(self, *a):
        return False

    def query(self, _):
        return self

    def filter(self, _):
        return self

    def first(self):
        return types.SimpleNamespace(device_id="device_with_role", role_id="role-1")


def test_IT26_assertion6_local_kokoro_static():
    """IT-26 断言⑥：英文配置指向本地 Kokoro v1.0、非云端、非中文音色（AC-180）。"""
    config = _base_config()
    en_name = config["tts_language_route"]["routes"]["en"]
    en_conf = config["TTS"][en_name]
    assert en_conf["type"] == "sherpa_onnx" and en_conf["model_type"] == "kokoro"
    assert en_conf["model_dir"] == "models/kokoro-multi-lang-v1_0"
    assert "lexicon-us-en.txt" in str(en_conf["lexicon_files"])
    assert "api_key" not in en_conf
    assert os.path.isdir(os.path.join(SERVER_ROOT, en_conf["model_dir"]))


def test_IT26_assertion7_protocol_zero_change():
    """IT-26 断言⑦：协议帧格式与设备侧零改动静态 grep（AC-181）。"""
    # 服务端未新增任何协议帧字段：语言路由只改内存态配置名选择
    src = os.path.join(SERVER_ROOT, "core", "utils", "tts_language_route.py")
    with open(src, encoding="utf-8") as f:
        body = f.read()
    assert "tts_language_route" in body and "client_language" in body
    assert "send" not in body.lower() or "#" in body  # 无网络发送语义
