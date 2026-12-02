# -*- coding: utf-8 -*-
"""TTS 语言路由单元测试（20261128_tts-language-route）。

测试名带 AC 号，回链 spec.md AC-176~181；先写测试确认红，再随实现转绿。
"""
import copy
import logging

import pytest

from core.utils.tts_language_route import resolve_tts_config_name


def _config(enabled=True, routes=None, default="KokoroMisakiTTS", selected="KokoroMisakiTTS"):
    config = {
        "selected_module": {"TTS": selected},
        "TTS": {"KokoroMisakiTTS": {"type": "kokoro_misaki"}, "KokoroEnTTS": {"type": "sherpa_onnx"}},
    }
    if enabled:
        config["tts_language_route"] = {
            "enabled": True,
            "default": default,
            "routes": routes if routes is not None else {"zh": "KokoroMisakiTTS", "en": "KokoroEnTTS"},
        }
    return config


def test_AC176_route_disabled_or_missing_falls_back_to_selected(caplog):
    """AC-176：开关关闭/缺段时，选择与既有 selected_module.TTS 逐字节一致。"""
    selected = "KokoroMisakiTTS"
    disabled = _config(enabled=False, selected=selected)  # 缺段
    assert resolve_tts_config_name(disabled, "en") == selected
    off = _config(enabled=True, selected=selected)
    off["tts_language_route"]["enabled"] = False  # 有段但关闭
    assert resolve_tts_config_name(off, "en") == selected


def test_AC177_language_maps_to_config_name():
    """AC-177：en 命中映射；zh/缺字段/非法值/无映射回落 default。"""
    config = _config(routes={"zh": "KokoroMisakiTTS", "en": "KokoroEnTTS"}, default="KokoroMisakiTTS")
    assert resolve_tts_config_name(config, "en") == "KokoroEnTTS"
    assert resolve_tts_config_name(config, "zh") == "KokoroMisakiTTS"
    assert resolve_tts_config_name(config, None) == "KokoroMisakiTTS"
    assert resolve_tts_config_name(config, "fr") == "KokoroMisakiTTS"
    no_en = _config(routes={"zh": "KokoroMisakiTTS"})
    assert resolve_tts_config_name(no_en, "en") == "KokoroMisakiTTS"


def test_AC178_same_language_same_result_pure_function():
    """AC-178 的纯函数侧：同语言反复解析结果稳定（会话级选一次由 connection 消费保证）。"""
    config = _config()
    assert [resolve_tts_config_name(config, "en") for _ in range(5)] == ["KokoroEnTTS"] * 5


def test_AC179_invalid_target_falls_back_with_warning(caplog):
    """AC-179：映射名不存在回落 default，warning 日志含语言 id 与失效名。"""
    config = _config(routes={"en": "NotExistsTTS"}, default="KokoroMisakiTTS")
    with caplog.at_level(logging.WARNING):
        result = resolve_tts_config_name(config, "en")
    assert result == "KokoroMisakiTTS"
    assert "en" in caplog.text and "NotExistsTTS" in caplog.text


def test_AC181_no_mutation_of_config():
    """AC-181：路由解析不修改传入配置（零副作用，中文路径零回归）。"""
    config = _config()
    snapshot = copy.deepcopy(config)
    resolve_tts_config_name(config, "en")
    resolve_tts_config_name(config, "zh")
    assert config == snapshot


def test_AC180_local_kokoro_config_static():
    """AC-180 配置静态断言：英文项指向本地 Kokoro v1.0、非云端、非中文音色。"""
    import os
    import yaml

    server_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    with open(os.path.join(server_root, "config.yaml"), encoding="utf-8") as f:
        template = yaml.safe_load(f)
    en_conf = template["TTS"]["KokoroEnTTS"]
    assert en_conf["type"] == "sherpa_onnx"
    assert en_conf["model_type"] == "kokoro"
    assert en_conf["model_dir"] == "models/kokoro-multi-lang-v1_0"
    assert "lexicon-us-en.txt" in str(en_conf["lexicon_files"])
    assert os.path.isdir(os.path.join(server_root, en_conf["model_dir"]))
    route = template["tts_language_route"]
    assert route["enabled"] is False
    assert route["routes"]["en"] == "KokoroEnTTS"
    assert route["default"] == template["selected_module"]["TTS"]


def test_AC180_local_kokoro_english_synthesis():
    """AC-180 本地真实合成：仓库内 Kokoro v1.0 对英文文本产出合法音频（零凭证、无 SKIPPED）。"""
    import asyncio
    import os
    import tempfile
    import time

    import yaml

    from core.providers.tts.sherpa_onnx import TTSProvider

    server_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    with open(os.path.join(server_root, "config.yaml"), encoding="utf-8") as f:
        template = yaml.safe_load(f)
    conf = dict(template["TTS"]["KokoroEnTTS"])
    conf["model_dir"] = os.path.join(server_root, conf["model_dir"])
    conf["output_dir"] = tempfile.mkdtemp(prefix="tts_lang_route_")

    provider = TTSProvider(conf, delete_audio_file=True)
    out = os.path.join(conf["output_dir"], "en.wav")
    text = "I thought you were gone for good. What are we doing this evening?"
    t0 = time.time()
    asyncio.run(provider.text_to_speak(text, out))
    elapsed = time.time() - t0

    assert os.path.isfile(out) and os.path.getsize(out) > 44
    with open(out, "rb") as f:
        head = f.read(44)
    assert head[:4] == b"RIFF" and head[8:12] == b"WAVE"
    # 实测记录（不设 RTF 硬门禁——CPU 冷加载与机器性能相关）
    print(f"\nAC-180 本地 Kokoro 英文合成: file={os.path.getsize(out)}B, elapsed={elapsed:.2f}s, sid={conf['voice']}")

    import shutil
    shutil.rmtree(conf["output_dir"], ignore_errors=True)
