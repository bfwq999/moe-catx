# -*- coding: utf-8 -*-
"""唤醒交互记忆与久别差异对白（20261110_record-interaction-memory，IT-9 server 段 / IP-10）。

覆盖（integration-test.md IP-9 断言⑤ + IP-10 断言①~④）：
  · AC-64：有效时间戳**原样**进入大模型上下文（不做间隔换算）；
  · AC-65：唤醒招呼路径 wav 快速应答调用次数 = 0、大模型链路调用次数 = 1、上下文含上次交互时间；
  · AC-66：三类无效值（缺字段 / 非整数 / 未来时刻）均判「无记录」、既有唤醒链路不中断；
  · AC-67：单轮唤醒大模型对白恰生成一次（两路径之和 = 1、对话历史写入 = 1）；
  · AC-68：旧设备不带新字段路径不变；信封 payload 拍平保留新字段（既有 §1.4 零改动）。

装配同构（IP-10 声明）：走生产 detect handler 与 startToChat → handle_user_intent（真实
checkWakeupWords）→ executor.submit 生产链路；LLM 以替身 conn.chat 承接（fixture），只对
**I/O 缝**（ASR 上报 / STT 送显 / wav 音频物化）打桩计数，上下文注入与快速应答禁用两段
不桩。端口纪律：本组用例不起任何本地服务、不监听端口。
"""
import asyncio
import os
import sys
import time

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, SERVER_ROOT)

from core.handle.textHandler.listenMessageHandler import (  # noqa: E402
    ListenTextMessageHandler,
    normalize_last_interaction,
)

WAKE_WORD = "嘿你好呀"
# 有效时间戳（久别：两天前）。20261129_wake-response-policy 分档口径反转后，唤醒词命中
# 走「久别档（≥4h 或跨日）⇒ 大模型招呼 / 非久别档 ⇒ 实时"我在"、零大模型」——本文件
# 的招呼上下文断言须落在久别档方可复验（一小时前已属非久别档）。
VALID_TS = int(time.time()) - 2 * 86400


# ── 测试替身（只实现生产路径触达的属性 / 方法；I/O 缝以计数器承接）──────────────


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
    """对话历史替身：记录 put 次数（AC-67：招呼一轮恰一次写入）。"""

    def __init__(self):
        self.entries = []

    def put(self, msg):
        self.entries.append(msg)


class _TTSQueue:
    """TTS 消息队列替身：记录入队 DTO。"""

    def __init__(self):
        self.items = []

    def put(self, dto):
        self.items.append(dto)


class _TTSStub:
    """TTS provider 替身：承接非久别档"我在"文本直播路径（store→FIRST→one_sentence→LAST），
    记录合成文本供断言（20261129_wake-response-policy AC-191 见证点）。"""

    def __init__(self, owner):
        self._owner = owner
        self.tts_text_queue = _TTSQueue()

    def store_tts_text(self, sentence_id, text):
        pass

    def tts_one_sentence(self, conn, content_type, content_detail=None):
        self._owner.tts_sentences.append(content_detail)


class StubConn:
    def __init__(self, wakeup_words=(WAKE_WORD,), enable_greeting=True, cache_enabled=True):
        self.logger = _Logger()
        self.config = {
            "wakeup_words": list(wakeup_words),
            "enable_greeting": enable_greeting,
            "enable_wakeup_words_response_cache": cache_enabled,
            "no_voice_byebye_time": 120,
        }
        self.last_interaction = None
        self.dialogue = _Dialogue()
        self.tts_sentences = []  # TTS 合成文本记录（非久别档"我在"见证）
        self.tts = _TTSStub(self)
        self.client_have_voice = True
        self.client_is_speaking = False
        self.client_listen_mode = "auto"
        self.need_bind = False
        self.max_output_size = 0
        self.headers = {}
        self.cmd_exit = []
        self.intent_type = "nointent"  # 生产默认（connection.py）；无 intent 服务 ⇒ 意图 LLM 零调用
        self.just_woken_up = False
        self.incoming_call = False
        self.sentence_id = ""
        self.current_speaker = None
        self.wav_calls = []      # helloHandle.audio_to_data 调用计数（wav 快速应答见证）
        self.chat_calls = []     # 大模型链路入口（conn.chat）调用记录
        self.asr_reports = []    # enqueue_asr_report 记录
        self.stt_sends = []      # send_stt_message 记录

    def reset_audio_states(self):
        pass

    def mark_user_interaction(self):
        pass

    def chat(self, text):
        """大模型链路替身（LLM fixture）：生产中由 conn.chat 承接一轮生成——恰一次。"""
        self.chat_calls.append(text)
        self.dialogue.put(text)  # 真实 chat 对招呼一轮写一条历史（AC-67 口径）


@pytest.fixture
def conn(monkeypatch):
    c = StubConn()

    # I/O 缝打桩（不打上下文注入 / 快速应答禁用两段）：
    # ① wav 音频物化（helloHandle.audio_to_data）——wav 快速应答的唯一见证点
    import core.handle.helloHandle as hello_handle

    monkeypatch.setattr(
        hello_handle, "audio_to_data",
        lambda *a, **k: c.wav_calls.append("wav") or asyncio.sleep(0),
    )
    # ② ASR 上报（listenMessageHandler 名空间绑定）
    import core.handle.textHandler.listenMessageHandler as lmh

    monkeypatch.setattr(
        lmh, "enqueue_asr_report", lambda conn_, text, audio: c.asr_reports.append(text)
    )
    # ③ STT 送显（两处名空间绑定）
    import core.handle.receiveAudioHandle as rah

    monkeypatch.setattr(
        rah, "send_stt_message",
        lambda conn_, text: c.stt_sends.append(text) or asyncio.sleep(0),
    )
    monkeypatch.setattr(
        lmh, "send_stt_message",
        lambda conn_, text: c.stt_sends.append(text) or asyncio.sleep(0),
    )
    # ④ executor：记录后同步执行 chat 替身（生产为线程池异步，此处确定性串行）
    class _Exec:
        def submit(self, fn, *a):
            fn(*a)

    c.executor = _Exec()
    return c


async def _run_detect(conn, msg_json):
    await ListenTextMessageHandler().handle(conn, dict(msg_json))


def _wake_msg(last_interaction=None, with_payload=False):
    payload = {"state": "detect", "text": WAKE_WORD}
    if last_interaction is not None:
        payload["last_interaction"] = last_interaction
    if with_payload:
        return {"type": "listen", "payload": payload}  # 信封形态（§1.4 拍平）
    return {"type": "listen", **payload}  # 平铺形态（既有）


# ── AC-66：三类无效值均判「无记录」、链路不中断（IP-9 server 段断言⑤）────────────


@pytest.mark.parametrize(
    "raw", [None, "abc", int(time.time()) + 100000, 1.5, True, -5],  # +100000s：恒未来时刻
)
def test_ac66_invalid_values_no_record(conn, raw):
    """缺字段（None）/ 非整数（str/float/bool）/ 未来时刻（含负值）⇒ 无有效记录，
    唤醒链路不中断。20261129_wake-response-policy 分档口径反转：无记录 ⇒ 非久别档，
    固定应答"我在"（零大模型），不再走大模型招呼（AC-191/AC-192）。"""
    msg = _wake_msg(last_interaction=raw)
    asyncio.run(_run_detect(conn, msg))
    assert conn.last_interaction is None
    assert len(conn.chat_calls) == 0            # 非久别档零大模型
    assert conn.tts_sentences == ["我在"]        # 固定应答"我在"恰一次


def test_ac66_missing_field_entirely(conn):
    """旧设备不带新字段（AC-68）：路径与既有完全一致——无记录 ⇒ 非久别档"我在"
    （20261129_wake-response-policy 分档口径反转，CHK-6「一律大模型」已作废）。"""
    asyncio.run(_run_detect(conn, _wake_msg()))
    assert conn.last_interaction is None
    assert len(conn.chat_calls) == 0
    assert conn.tts_sentences == ["我在"]
    # 既有唤醒链路不退化：ASR 上报仍发生
    assert conn.asr_reports == ["嘿，你好呀"]


# ── AC-64 / AC-65：时间戳原样进上下文 + wav=0、大模型=1（IP-10 断言①②）──────────


def test_ac64_valid_timestamp_into_context(conn):
    ts = VALID_TS
    asyncio.run(_run_detect(conn, _wake_msg(last_interaction=ts)))
    assert conn.last_interaction == ts  # 原始值挂接（不计算间隔，DEC-2）
    assert len(conn.chat_calls) == 1
    assert str(ts) in conn.chat_calls[0]  # 时间戳原样进入大模型上下文（不做换算）
    assert "唤醒招呼指令" in conn.chat_calls[0]  # 风格指引注入（server-api §1.6 模板）
    assert "当前时间" in conn.chat_calls[0]  # §1.6 模板含当前时间行


def test_ac65_wav_zero_llm_one_context_has_timestamp(conn):
    ts = VALID_TS
    asyncio.run(_run_detect(conn, _wake_msg(last_interaction=ts)))
    # wav 快速应答在唤醒招呼路径调用次数 = 0（音频物化缝零命中）
    assert conn.wav_calls == []
    # 大模型链路调用次数 = 1
    assert len(conn.chat_calls) == 1
    # 上下文含上次交互时间
    assert str(ts) in conn.chat_calls[0]


# ── AC-67：单轮恰一次生成、历史恰一条（IP-10 断言③）────────────────────────────


def test_ac67_single_generation_single_history(conn):
    asyncio.run(_run_detect(conn, _wake_msg(last_interaction=VALID_TS)))
    assert len(conn.chat_calls) == 1           # 两路径之和恒为 1（只有大模型路径）
    assert len(conn.dialogue.entries) == 1     # 对话历史写入条数 = 1（不重复播报/写入）


# ── AC-68：信封 payload 拍平保留新字段（§1.4 既有拍平零改动、新字段透传）──────────


def test_ac68_envelope_payload_flatten_preserves_field(conn):
    envelope = _wake_msg(last_interaction=VALID_TS, with_payload=True)
    # 既有 textMessageProcessor 拍平口径：{**msg_json, **payload}（原样复用，不另造格式）
    msg_json = {**envelope, **envelope["payload"]}
    asyncio.run(_run_detect(conn, msg_json))
    assert conn.last_interaction == VALID_TS
    assert len(conn.chat_calls) == 1


# ── normalize_last_interaction 纯函数边界（§1.5 处理逻辑单点）──────────────────


def test_normalize_matrix():
    now = int(time.time())
    assert normalize_last_interaction(None, now) is None            # 缺字段
    assert normalize_last_interaction("abc", now) is None           # 非整数
    assert normalize_last_interaction(1.5, now) is None             # 浮点
    assert normalize_last_interaction(True, now) is None            # bool 视为非法
    assert normalize_last_interaction(now + 100000, now) is None    # 未来时刻
    assert normalize_last_interaction(-5, now) is None              # 非法负值
    assert normalize_last_interaction(0, now) is None               # 零值
    assert normalize_last_interaction(now - 60, now) == now - 60    # 有效：原样透传
