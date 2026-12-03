# -*- coding: utf-8 -*-
"""20261203_wakeword-match-source：唤醒词文本匹配集合真源统一（AC-205 / AC-206）。

IP-32 断言①~⑤（server 档，本文件承载）：
① 派生集合含 data/wakenet/wakenet.json 清单全部词文本（AC-205）；
② 非默认词文本（如「嗨喵喵」）detect 命中：唤醒受理路径生效、大模型调用 0（AC-206）；
③ 默认词「你好小智」命中零回归（AC-206，既有唤醒受理行为复验）；
④ 清单外文本走对话链路（startToChat 收到原文，AC-206）；
⑤ 运行时读取 config `wakeup_words` 的代码点为 0（AC-205，静态扫描 core/ + app.py）。

纪律：不联网、不起服务、不占 8000/8003/8013；LLM/TTS 以替身承接（同
test_wake_response_policy 装配先例）；落 tests/ 根级（替身装配、非全栈 IT）。
"""
import asyncio
import json
import sys
from pathlib import Path
from types import SimpleNamespace

import pytest

SERVER_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(SERVER_ROOT))

import core.handle.textHandler.listenMessageHandler as lmh  # noqa: E402
from core.handle.textHandler.listenMessageHandler import (  # noqa: E402
    ListenTextMessageHandler,
)
from core.wake_words import WAKE_WORDS, WAKE_WORD_TEXTS  # noqa: E402

NON_DEFAULT_WORD = "嗨喵喵"  # wakenet.json 清单内非默认词（wn9_himiaomiao_tts）
DEFAULT_WORD = "你好小智"
OUTSIDE_TEXT = "今天天气怎么样"  # 清单外文本：须走对话链路


# ── 替身（同 test_wake_response_policy 先例，仅保留本需求触达面）──────────────


class _Logger:
    def bind(self, tag=None):
        return self

    def info(self, *a, **k):
        pass

    def debug(self, *a, **k):
        pass

    def warning(self, *a, **k):
        pass

    def error(self, *a, **k):
        pass


class _Dialogue:
    def __init__(self):
        self.entries = []

    def put(self, msg):
        self.entries.append(msg)


class _TTSQueue:
    def __init__(self):
        self.items = []

    def put(self, dto):
        self.items.append(dto)


class _TTSStub:
    def __init__(self, owner):
        self._owner = owner
        self.tts_text_queue = _TTSQueue()

    def store_tts_text(self, sentence_id, text):
        self._owner.tts_stored.append((sentence_id, text))

    def tts_one_sentence(self, conn, content_type, content_detail=None):
        self._owner.tts_sentences.append(content_detail)


class StubConn:
    def __init__(self):
        self.logger = _Logger()
        # 契约见证：config 不含 wakeup_words 键（静态键废止，AC-205⑤ 配套）
        self.config = {
            "enable_greeting": True,
            "enable_wakeup_words_response_cache": True,
            "no_voice_byebye_time": 120,
        }
        self.last_interaction = None
        self.was_speaking = None
        self.dialogue = _Dialogue()
        self.tts = _TTSStub(self)
        self.client_have_voice = True
        self.client_is_speaking = False
        self.client_listen_mode = "auto"
        self.need_bind = False
        self.max_output_size = 0
        self.headers = {}
        self.cmd_exit = []
        self.intent_type = "nointent"
        self.just_woken_up = False
        self.incoming_call = False
        self.sentence_id = ""
        self.current_speaker = None
        self.session_id = "test-session"
        self.websocket = SimpleNamespace(send=self._send_frame)
        self.client_abort = False
        self.turn_taking = None
        self.chat_music_pump = None
        # 见证记录
        self.frames = []
        self.chat_calls = []
        self.asr_reports = []
        self.stt_sends = []
        self.tts_stored = []
        self.tts_sentences = []
        self.chat_to_calls = []  # startToChat(conn, text) 记录（对话链路见证）

    def reset_audio_states(self):
        pass

    def reset_vad_judge_states(self):
        pass

    def mark_user_interaction(self):
        pass

    def clear_queues(self):
        pass

    def clearSpeakStatus(self):
        self.client_is_speaking = False

    async def _send_frame(self, payload):
        self.frames.append(json.loads(payload))


@pytest.fixture
def conn(monkeypatch):
    c = StubConn()

    # I/O 缝打桩（同 test_wake_response_policy 先例）：
    monkeypatch.setattr(
        lmh, "enqueue_asr_report", lambda conn_, text, audio: c.asr_reports.append(text)
    )
    monkeypatch.setattr(
        lmh, "send_stt_message",
        lambda conn_, text: c.stt_sends.append(text) or asyncio.sleep(0),
    )
    monkeypatch.setattr(
        lmh, "send_tts_message",
        lambda conn_, state, text=None: c.frames.append({"type": "tts", "state": state})
        or asyncio.sleep(0),
    )
    # 对话链路入口：记录 startToChat 入参（断言④；生产为协程，须以 async 替身承接）
    async def _fake_start_to_chat(conn_, text):
        c.chat_to_calls.append(text)

    monkeypatch.setattr(lmh, "startToChat", _fake_start_to_chat)

    class _Exec:
        def submit(self, fn, *a):
            fn(*a)

    c.executor = _Exec()
    return c


async def _run_detect(conn_, text, last_interaction=None):
    msg = {"type": "listen", "state": "detect", "text": text}
    if last_interaction is not None:
        msg["last_interaction"] = last_interaction
    await ListenTextMessageHandler().handle(conn_, msg)


# ── 断言①：派生集合含清单全部词文本（AC-205）────────────────────────────────


def test_ac205_d1_match_set_covers_wakenet_json():
    """匹配集合唯一真源＝core/wake_words.py 词表派生：集合与 wakenet.json 词文本
    逐项一致（随词表演进、重启生效）。"""
    import json as _json

    wakenet_json = SERVER_ROOT / "data" / "wakenet" / "wakenet.json"
    entries = _json.loads(wakenet_json.read_text(encoding="utf-8"))["words"]
    expected = {e["text"] for e in entries}
    assert WAKE_WORD_TEXTS == expected
    assert DEFAULT_WORD in WAKE_WORD_TEXTS
    assert NON_DEFAULT_WORD in WAKE_WORD_TEXTS
    # 清单条目形状见证（{model,text} 与列表数量一致）
    assert len(WAKE_WORDS) == len(entries)


# ── 断言②：非默认词文本命中唤醒受理（AC-206）────────────────────────────────


def test_ac206_d2_non_default_word_wake_accepted_no_llm(conn):
    """设备上报所选唤醒词文本「嗨喵喵」被判定为唤醒：走唤醒受理路径（非久别档
    实时"我在"、零大模型），不再把唤醒词当用户话语送进大模型。"""
    asyncio.run(_run_detect(conn, NON_DEFAULT_WORD, last_interaction=None))
    assert conn.chat_calls == []
    assert len(conn.chat_to_calls) == 0  # 未走对话链路
    assert conn.tts_sentences == ["我在"]  # 唤醒受理（非久别档实时合成）
    assert conn.just_woken_up is True


# ── 断言③：默认词命中零回归（AC-206）────────────────────────────────────────


def test_ac206_d3_default_word_zero_regression(conn):
    """默认词「你好小智」命中零回归：既有唤醒受理行为不变（ASR 上报 +
    非久别档"我在"）。"""
    asyncio.run(_run_detect(conn, DEFAULT_WORD, last_interaction=None))
    assert conn.tts_sentences == ["我在"]
    assert conn.asr_reports == ["嘿，你好呀"]  # 既有唤醒上报口径保留
    assert len(conn.chat_to_calls) == 0


# ── 断言④：清单外文本走对话链路（AC-206）────────────────────────────────────


def test_ac206_d4_outside_text_goes_to_chat(conn):
    """清单外文本不被判为唤醒：走普通对话链路（startToChat 收到原文）。"""
    asyncio.run(_run_detect(conn, OUTSIDE_TEXT, last_interaction=None))
    assert conn.chat_to_calls == [OUTSIDE_TEXT]
    assert conn.tts_sentences == []  # 未走唤醒实时应答
    assert conn.just_woken_up is True  # 既有非唤醒 detect 分支行为保留


# ── 断言⑤：静态 config wakeup_words 运行时读取点清零（AC-205）────────────────


def test_ac205_d5_no_runtime_read_of_static_config_key():
    """全仓运行时代码（core/ + app.py + config/）不再读取 config `wakeup_words`：
    以「带引号的完整键字面量」为判据（不误伤 enable_wakeup_words_response_cache
    等子串）；唯一允许出现处为 config.yaml 模板的废止注释（键本身已删除）。"""
    import re

    key_literal = re.compile(r"[\"']wakeup_words[\"']")
    scan_roots = [SERVER_ROOT / "core", SERVER_ROOT / "config", SERVER_ROOT / "app.py"]
    hits = []
    for root in scan_roots:
        files = (
            [root]
            if root.is_file()
            else [p for p in root.rglob("*.py") if "__pycache__" not in p.parts]
        )
        for f in files:
            text = f.read_text(encoding="utf-8")
            for line_no, line in enumerate(text.splitlines(), start=1):
                stripped = line.strip()
                if key_literal.search(line) and not stripped.startswith("#"):
                    hits.append(f"{f.relative_to(SERVER_ROOT)}:{line_no}")
    assert hits == [], f"运行时仍存在 wakeup_words 读取点: {hits}"
