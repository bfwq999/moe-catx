# -*- coding: utf-8 -*-
"""唤醒回应分档（20261129_wake-response-policy，IP-28/IT-28 七组断言 + AC-190~195）。

覆盖（integration-test.md IP-28 断言①~⑦）：
  · AC-190：播放中 abort 受理点 `was_speaking` 快照（清 `client_is_speaking` 前写入），
    `listen.detect` 读取后即清；播放中打断强制非久别档（实时"我在"、零大模型）；
  · AC-191：非久别档零大模型、零 wav 快速应答、不写对话历史、合成文本恒"我在"；
  · AC-192：分档阈值边界（≥4h / 跨自然日 ⇒ 久别；首次 / 缺失 / 非整数 / 未来 ⇒ 非久别）；
  · AC-193：久别档上下文含时间戳原样值 + "简短（一两句）"指引 + 保留既有语气约束；
  · AC-194：续听复用既有 `tts stop → listen start(auto)`（服务端零新增下行帧类型）；
  · AC-195：TTS 合成异常回落静默 `tts stop` 不调大模型兜底；既有分支零回归。

装配同构（IP-28 声明）：走生产 `handleAbortMessage` → `ListenTextMessageHandler.handle`
调用序列与既有 TTS 文本直播路径（`speak_txt` 语义：store_tts_text → FIRST/ACTION →
tts_one_sentence → LAST/ACTION）；LLM 以替身 conn.chat 承接、TTS 合成以替身 conn.tts
承接，只对 I/O 缝（ASR 上报 / STT 送显 / TTS 状态帧）打桩，快照读写 / 分档判据 /
路径互斥逻辑不桩；时钟以模块引用注入固定 now，不依赖真实时间流逝。
端口纪律：本组用例不起任何本地服务、不监听端口、不占 8000/8003/8013。
"""
import asyncio
import json
import os
import sys
import time
from types import SimpleNamespace

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, SERVER_ROOT)

import core.handle.textHandler.listenMessageHandler as lmh  # noqa: E402
from core.handle.textHandler.listenMessageHandler import (  # noqa: E402
    ListenTextMessageHandler,
    classify_wake_tier,
    normalize_last_interaction,
)
from core.handle.abortHandle import handleAbortMessage  # noqa: E402

WAKE_WORD = "嘿你好呀"
# 固定"当前时刻"：2025-11-28 12:00:00（本地时区下的固定锚点，供分档边界构造）
NOW = 1764321600


# ── 测试替身（只实现生产路径触达的属性 / 方法；I/O 缝以记录器承接）──────────────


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
    """对话历史替身：记录 put 条目（AC-191：非久别档零写入）。"""

    def __init__(self):
        self.entries = []

    def put(self, msg):
        self.entries.append(msg)


class _TTSQueue:
    """TTS 消息队列替身：记录入队 DTO（FIRST/ACTION 与 LAST/ACTION 见证）。"""

    def __init__(self):
        self.items = []

    def put(self, dto):
        self.items.append(dto)


class _TTSStub:
    """TTS provider 替身：记录文本直播路径四步调用；可注入合成异常（断言⑥）。"""

    def __init__(self, owner):
        self._owner = owner
        self.tts_text_queue = _TTSQueue()  # 生产 speak_txt 使用 conn.tts.tts_text_queue

    def store_tts_text(self, sentence_id, text):
        self._owner.tts_stored.append((sentence_id, text))

    def tts_one_sentence(self, conn, content_type, content_detail=None):
        if self._owner.tts_raise:
            raise RuntimeError("TTS 合成异常注入")
        self._owner.tts_sentences.append(content_detail)


class StubConn:
    def __init__(self, wakeup_words=(WAKE_WORD,), enable_greeting=True):
        self.logger = _Logger()
        self.config = {
            "wakeup_words": list(wakeup_words),
            "enable_greeting": enable_greeting,
            "enable_wakeup_words_response_cache": True,
            "no_voice_byebye_time": 120,
        }
        self.last_interaction = None
        self.was_speaking = None  # abort 受理点快照（AC-190）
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
        # abort 链路触达（handleAbortMessage）
        self.client_abort = False
        self.turn_taking = None  # 无 EOU arbiter（生产可为 None，getattr 兜底）
        self.chat_music_pump = None  # 无活跃音乐泵（幂等空操作）
        # 见证记录
        self.frames = []         # websocket 下行帧（abort 的 tts stop / 回落 stop）
        self.wav_calls = []      # helloHandle.audio_to_data 调用计数（wav 快速应答见证）
        self.chat_calls = []     # 大模型链路入口（conn.chat）调用记录
        self.asr_reports = []    # enqueue_asr_report 记录
        self.stt_sends = []      # send_stt_message 记录
        self.tts_stored = []     # store_tts_text 记录
        self.tts_sentences = []  # tts_one_sentence 合成文本记录
        self.tts_raise = False   # TTS 合成异常注入开关

    def reset_audio_states(self):
        pass

    def reset_vad_judge_states(self):
        pass

    def mark_user_interaction(self):
        pass

    def clear_queues(self):
        pass

    def clearSpeakStatus(self):
        # 生产语义：清说话状态（快照读取的是本方法调用前的值）
        self.client_is_speaking = False

    def chat(self, text):
        """大模型链路替身（LLM fixture）：生产中由 conn.chat 承接一轮生成——恰一次。"""
        self.chat_calls.append(text)
        self.dialogue.put(text)  # 真实 chat 对招呼一轮写一条历史（AC-67 口径）

    async def _send_frame(self, payload):
        self.frames.append(json.loads(payload))


@pytest.fixture
def conn(monkeypatch):
    c = StubConn()

    # 时钟注入：替换 listenMessageHandler 模块引用的 time（localtime/strftime 保留真实现）
    monkeypatch.setattr(
        lmh, "time", SimpleNamespace(time=lambda: NOW, localtime=time.localtime,
                                     strftime=time.strftime)
    )

    # I/O 缝打桩：
    # ① wav 音频物化（helloHandle.audio_to_data）——wav 快速应答的唯一见证点
    import core.handle.helloHandle as hello_handle

    monkeypatch.setattr(
        hello_handle, "audio_to_data",
        lambda *a, **k: c.wav_calls.append("wav") or asyncio.sleep(0),
    )
    # ② ASR 上报（listenMessageHandler 名空间绑定）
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
    # ④ TTS 状态帧（listenMessageHandler 名空间绑定）：记录 ("tts", state) 到 frames
    monkeypatch.setattr(
        lmh, "send_tts_message",
        lambda conn_, state, text=None: c.frames.append({"type": "tts", "state": state})
        or asyncio.sleep(0),
    )
    # ⑤ executor：记录后同步执行 chat 替身（生产为线程池异步，此处确定性串行）
    class _Exec:
        def submit(self, fn, *a):
            fn(*a)

    c.executor = _Exec()
    return c


async def _run_detect(conn, msg_json):
    await ListenTextMessageHandler().handle(conn, dict(msg_json))


async def _run_abort(conn):
    await handleAbortMessage(conn)


def _wake_msg(last_interaction=None):
    msg = {"type": "listen", "state": "detect", "text": WAKE_WORD}
    if last_interaction is not None:
        msg["last_interaction"] = last_interaction
    return msg


# ── 断言①：播放中→abort→detect 序列（AC-190）──────────────────────────────────


@pytest.mark.parametrize("pre_state", [True, False])
def test_ip28_d1_abort_snapshot_sequence(conn, pre_state):
    """播放中（client_is_speaking=True）→ abort → detect：快照写入值 = abort 前
    client_is_speaking、detect 读到后即清、大模型调用 0、合成"我在"提交 1。
    非播放中（pre_state=False）快照为 False、同样走非久别档（按间隔）。"""
    ts = NOW - 60  # 1 分钟前（短间隔，本身即非久别；与快照双保险）
    conn.client_is_speaking = pre_state
    asyncio.run(_run_abort(conn))
    # AC-190：快照在清 client_is_speaking 之前写入，值 = abort 前的播放状态
    assert conn.was_speaking is pre_state
    assert conn.client_is_speaking is False  # 既有 abort 链路已清
    # 既有 abort 行为零回归：下行 tts stop 帧在场（当前播放停止；帧含 session_id，按键子集比较）
    assert any(
        {"type": f.get("type"), "state": f.get("state")} == {"type": "tts", "state": "stop"}
        for f in conn.frames
    )

    asyncio.run(_run_detect(conn, _wake_msg(last_interaction=ts)))
    # 快照读取后即清（连接内瞬时态）
    assert conn.was_speaking is None
    # 强制非久别档：大模型调用 0、"我在"合成提交 1
    assert conn.chat_calls == []
    assert conn.tts_sentences == ["我在"]
    assert len(conn.tts_stored) == 1


def test_ip28_d1_snapshot_missing_falls_back_to_interval(conn):
    """快照缺失（未 abort、直唤醒）时按间隔正常分档（server-api §1.15 错误语义）：
    短间隔 ⇒ 非久别档。"""
    conn.was_speaking = None
    asyncio.run(_run_detect(conn, _wake_msg(last_interaction=NOW - 300)))
    assert conn.chat_calls == []
    assert conn.tts_sentences == ["我在"]


def test_abort_then_detect_clears_client_abort_before_brief_reply(conn):
    """20261129 真机复盘（纯 bug 修复回归）：设备唤醒先发 abort（client_abort=True），
    紧随 detect 走非久别档——播放"我在"前必须清打断标志。否则 TTS 文本线程
    （base.tts_text_priority_thread 见 client_abort 即丢帧）会把"我在"静默丢弃，
    设备无任何应答（helloHandle 既有唤醒回复路径同口径：播放前清标志）。
    abort 受理时 clear_queues 已清空队列，清标志不会复活在途旧播报。"""
    asyncio.run(_run_abort(conn))
    assert conn.client_abort is True  # abort 受理点置位（既有行为）
    asyncio.run(_run_detect(conn, _wake_msg(last_interaction=NOW - 60)))
    assert conn.client_abort is False  # brief 档播放前清除（修复点）
    assert conn.tts_sentences == ["我在"]


# ── 断言②：非久别档零 LLM / 零 wav / 零历史（AC-191 / AC-65 改写口径）──────────


@pytest.mark.parametrize("gap_seconds", [30, 600, 3600])  # 频繁 / 正常 / 1 小时
def test_ac191_brief_tier_zero_llm_zero_wav_zero_history(conn, gap_seconds):
    """非久别档（含频繁短间隔 / 正常 wake）：大模型调用 0、wav 快速应答 0、
    对话历史条数不增、合成文本恒"我在"（CHK-3：取消三档，非久别一律"我在"）。"""
    asyncio.run(_run_detect(conn, _wake_msg(last_interaction=NOW - gap_seconds)))
    assert conn.chat_calls == []            # 零大模型（AC-191）
    assert conn.wav_calls == []             # 零 wav 预生成快速应答
    assert len(conn.dialogue.entries) == 0  # 对话历史不增（AC-191）
    assert conn.tts_sentences == ["我在"]   # 合成文本恒"我在"
    # 既有唤醒受理行为保留：ASR 上报仍发生
    assert conn.asr_reports == ["嘿，你好呀"]


# ── 断言③：阈值边界矩阵（AC-192）──────────────────────────────────────────────


def _today_midnight(now_ts):
    """取 now_ts 当地时区当日 00:00:00 的时间戳。"""
    lt = time.localtime(now_ts)
    naive = time.struct_time((lt.tm_year, lt.tm_mon, lt.tm_mday, 0, 0, 0, 0, 0, 0))
    return int(time.mktime(naive))


def test_ac192_threshold_boundary_matrix(conn):
    """纯函数矩阵：3h59m / 同日 / 缺失 / 非整数 / 未来时刻 ⇒ 非久别；
    4h01m / 跨日（短间隔亦久别）/ 恰 4h ⇒ 久别；
    was_speaking=true 强制非久别（即使间隔超阈值，播放中打断优先）。"""
    # 非久别组
    assert classify_wake_tier(NOW, NOW - 3 * 3600 - 59 * 60, False, conn.config) == "brief"
    assert classify_wake_tier(NOW, NOW - 60, False, conn.config) == "brief"
    assert classify_wake_tier(NOW, None, False, conn.config) == "brief"        # 首次/缺失
    assert classify_wake_tier(NOW, NOW + 100, False, conn.config) == "brief"   # 未来时刻
    assert classify_wake_tier(NOW, "abc", False, conn.config) == "brief"       # 非整数（防御）
    # 久别组
    assert classify_wake_tier(NOW, NOW - 4 * 3600 - 60, False, conn.config) == "long"
    assert classify_wake_tier(NOW, NOW - 4 * 3600, False, conn.config) == "long"  # 恰 4h（≥）
    # 跨自然日且间隔仅 2.5 小时 ⇒ 久别（跨日条件独立生效）
    midnight = _today_midnight(NOW)
    assert classify_wake_tier(NOW, midnight - 1800, False, conn.config) == "long"
    # 同日 2.5 小时 ⇒ 非久别（对照）
    assert classify_wake_tier(NOW, NOW - 2 * 3600 - 1800, False, conn.config) == "brief"
    # 播放中打断强制非久别（即使间隔已 2 天）
    assert classify_wake_tier(NOW, NOW - 2 * 24 * 3600, True, conn.config) == "brief"


def test_ac192_long_tier_e2e_llm_one(conn):
    """端到端：间隔 4h01m ⇒ 久别档——大模型调用 1、wav 快速应答 0、不提交"我在"。"""
    asyncio.run(_run_detect(conn, _wake_msg(last_interaction=NOW - 4 * 3600 - 60)))
    assert len(conn.chat_calls) == 1
    assert conn.wav_calls == []
    assert conn.tts_sentences == []


# ── 断言④：久别档简短指引（AC-64 / AC-193 / AC-67）────────────────────────────


def test_ac193_long_greeting_brief_guidance(conn):
    """久别档上下文：时间戳原样注入 + 含"简短"指引句 + 保留既有语气约束
    （亲切、不报时间、不复读唤醒词）+ 大模型对白恰 1 次。"""
    ts = NOW - 2 * 24 * 3600  # 两天前
    asyncio.run(_run_detect(conn, _wake_msg(last_interaction=ts)))
    assert len(conn.chat_calls) == 1
    ctx = conn.chat_calls[0]
    assert str(ts) in ctx            # AC-64：时间戳原样（不换算间隔）
    assert "简短" in ctx             # AC-193：简短（一两句）指引
    assert "唤醒招呼指令" in ctx      # 既有风格指引框架保留
    assert "不要生硬报出时间" in ctx  # 既有语气约束保留（AC-193）
    assert "不要重复用户刚说的唤醒词" in ctx
    assert len(conn.dialogue.entries) == 1  # AC-67：历史恰一条


# ── 断言⑤：续听复用 + 零新增下行帧类型（AC-194）───────────────────────────────


def test_ac194_relisten_reuse_static_and_no_new_frame_types(conn):
    """续听复用既有 `tts stop → listen start(auto)`（F-11，设备侧自发，服务端零新增帧）：
    ① 静态断言——生产 handler 源码不新增下行 listen/自定义帧类型（复用 TTS 队列，
    收尾 tts stop 由既有 TTS 消费循环发出）；② 非久别路径全程下行帧类型 ⊆ 既有集合。"""
    import inspect

    src = inspect.getsource(lmh)
    # 不新增下行帧类型：源码不含直接组包 listen/其它新 type 下行帧
    assert '"type": "listen"' not in src
    assert '"type": "abort"' not in src

    asyncio.run(_run_detect(conn, _wake_msg(last_interaction=NOW - 60)))
    # "我在"经既有 TTS 队列（speak_txt 语义）提交，收尾由既有消费循环发 tts stop
    assert conn.tts_sentences == ["我在"]
    types = {f.get("type") for f in conn.frames}
    assert types <= {"tts", "stt"}  # 零新增帧类型（AC-194）


# ── 断言⑥：TTS 合成异常回落（AC-195 失败语义）────────────────────────────────


def test_ac195_tts_failure_falls_back_to_silent_stop(conn):
    """TTS 合成异常：告警 + 静默 tts stop 回落、不调大模型兜底（守"非久别零 LLM"）、
    唤醒受理不失败（不向调用方抛异常）、会话不中断。"""
    conn.tts_raise = True
    asyncio.run(_run_detect(conn, _wake_msg(last_interaction=NOW - 60)))
    assert conn.chat_calls == []  # 不调大模型兜底
    assert {"type": "tts", "state": "stop"} in conn.frames  # 静默回落 stop


# ── 断言⑦：既有分支零回归（AC-195）────────────────────────────────────────────


def test_ac195_no_greeting_branch_regression(conn):
    """enable_greeting=False：唤醒词命中仍不回应（既有分支零变更）；本分支不产生
    "我在"合成、不调大模型。"""
    conn.config["enable_greeting"] = False
    asyncio.run(_run_detect(conn, _wake_msg(last_interaction=NOW - 60)))
    assert conn.chat_calls == []
    assert conn.tts_sentences == []
    assert len(conn.stt_sends) == 1


def test_ac195_normalize_matrix_regression():
    """normalize_last_interaction 既有矩阵零回归（§1.5 既有契约）。"""
    assert normalize_last_interaction(None, NOW) is None
    assert normalize_last_interaction("abc", NOW) is None
    assert normalize_last_interaction(True, NOW) is None
    assert normalize_last_interaction(NOW + 100, NOW) is None
    assert normalize_last_interaction(-5, NOW) is None
    assert normalize_last_interaction(NOW - 60, NOW) == NOW - 60
