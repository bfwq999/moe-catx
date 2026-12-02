"""tests/test_tts_tail_wait.py — TTS 收尾等待时长解析（2026-11-10 响应速度优化）。

覆盖：默认口径与旧版一致（(预缓冲包数 + 2) × 帧时长）、显式配置生效、
0 值可用、非法值回退默认。纯函数用例，不依赖 WebSocket / 端口 / 数据库。
"""

from core.handle.sendAudioHandle import PRE_BUFFER_COUNT, resolve_tail_wait_ms


def test_default_matches_legacy_formula():
    """未配置 / 负值：沿用 (预缓冲包数 + 2) × 帧时长，60ms 帧时为 420ms。"""
    legacy = (PRE_BUFFER_COUNT + 2) * 60
    assert resolve_tail_wait_ms({}, 60) == legacy
    assert resolve_tail_wait_ms({"tts_audio_tail_wait_ms": -1}, 60) == legacy
    assert resolve_tail_wait_ms({}, 20) == (PRE_BUFFER_COUNT + 2) * 20


def test_configured_value_is_used():
    """显式非负配置覆盖默认算法，字符串数值同样可解析。"""
    assert resolve_tail_wait_ms({"tts_audio_tail_wait_ms": 120}, 60) == 120
    assert resolve_tail_wait_ms({"tts_audio_tail_wait_ms": "200"}, 60) == 200


def test_zero_disables_tail_wait():
    """设 0 允许完全去掉收尾等待（尾音风险由部署方自行承担）。"""
    assert resolve_tail_wait_ms({"tts_audio_tail_wait_ms": 0}, 60) == 0


def test_invalid_value_falls_back_to_default():
    """非法配置不得让 stop 流程抛异常，一律回退默认口径。"""
    legacy = (PRE_BUFFER_COUNT + 2) * 60
    for bad in (None, "abc", object()):
        assert resolve_tail_wait_ms({"tts_audio_tail_wait_ms": bad}, 60) == legacy
    assert resolve_tail_wait_ms(None, 60) == legacy
