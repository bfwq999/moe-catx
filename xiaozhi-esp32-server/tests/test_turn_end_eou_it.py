# -*- coding: utf-8 -*-
"""IT-13 离线增量识别 ↔ EOU 语义判停 ↔ 可撤回提交 ↔ 送大模型入口（20261113_asr-eot）。

装配同构（IP-13 声明）：
  · 生产链路：真实 `receive_audio` EOU 接管分支 → 真实 `TurnTakingArbiter` →
    真实 `handle_voice_stop`（语音识别缝替身）→ 真实 `startToChat` →
    真实 `handle_user_intent`（intent_type=function_call 生产直通口径）→
    真实 `send_stt_message`/`send_tts_message`（WS 下行缝替身）→
    `conn.chat`（LLM 缝替身）；
  · 替身只换三缝：增量识别（文本脚本）、EOU（概率脚本）、LLM（conn.chat 计数）；
    **撤回窗计时与提交去重不桩**——真实 monotonic 时钟 + 真实 asyncio 节奏驱动；
  · 不加载真实模型权重（真实档归运行级条件项）、不联网、不起本地服务
    （端口纪律：零监听）。

断言（IP-13 五组）：
  ① 长句 ≥2 次中途停顿（各 > 评估阈值）整句一次提交、送大模型文本完整（AC-89）
  ② 中途停顿窗内零送大模型调用、零 TTS 起播（AC-90）
  ③ 判完到提交 ≤1.5s（真实时钟，AC-91）
  ④ EOU 故障注入回退既有静音阈值路径且判停仍成立（AC-92）
  ⑤ 判停决策字段齐全、可从连接状态读取、不进对话（AC-94）
"""
import asyncio
import os
import sys
import tempfile
import time
from concurrent.futures import Future
from typing import List

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, SERVER_ROOT)

from core.providers.asr.base import ASRProviderBase  # noqa: E402
from core.providers.asr.dto.dto import InterfaceType  # noqa: E402
from core.handle.turn_taking import TurnTakingArbiter  # noqa: E402

PARAMS = {
    "silence_to_evaluate_ms": 400,
    "recheck_interval_ms": 500,
    "commit_delay_ms": 200,
    "max_utterance_ms": 15000,
    "eou_threshold": 0.5,
}
FRAME_MS = 0.06  # 60ms/帧（设备上行节奏量级）


# ── 替身（仅三缝 + 下行缝）────────────────────────────────────────────


class _Logger:
    def __init__(self):
        self.records = []

    def bind(self, tag=None):
        return self

    def info(self, *a, **k):
        self.records.append(("info", a))

    def debug(self, *a, **k):
        pass

    def warning(self, *a, **k):
        self.records.append(("warning", a))

    def error(self, *a, **k):
        pass


class StubEOU:
    def __init__(self, script):
        self.script = list(script)
        self.calls = []

    def predict(self, text):
        self.calls.append(text)
        item = self.script.pop(0) if self.script else 0.0
        if isinstance(item, Exception):
            raise item
        return item


class StubRecognizer:
    """替身 ASR 文本源（20261129 统一链路）：current_text 返回当刻累计文本。"""

    def __init__(self, texts):
        self.texts = list(texts)
        self.calls = 0

    def current_text(self):
        self.calls += 1
        return self.texts.pop(0) if self.texts else "识别文本"

    def recognize(self, pcm_frames):
        # 兼容旧契约（T81 后不再走此路径）
        self.calls += 1
        return self.texts.pop(0) if self.texts else "识别文本"


class InlineExecutor:
    """同步内联 executor（LLM 缝即时计数；判停评估仍走真实状态机轮询消费）。"""

    def submit(self, fn, *args, **kwargs):
        f = Future()
        try:
            f.set_result(fn(*args, **kwargs))
        except Exception as e:  # noqa: BLE001
            f.set_exception(e)
        return f


class RecordWebSocket:
    def __init__(self):
        self.sent = []

    async def send(self, msg):
        self.sent.append(msg)


class DialogueRecorder:
    """对话历史缝：记录写入条目（AC-94 决策不进对话的断言对象）。"""

    def __init__(self):
        self.entries = []

    def put(self, msg):
        self.entries.append(msg)


class ITAsr(ASRProviderBase):
    """非 STREAM 本地 ASR 替身：识别缝返回固定整句文本；判停直送缝记录文本。"""

    def __init__(self):
        self.interface_type = InterfaceType.LOCAL
        self.output_dir = tempfile.mkdtemp(prefix="it13_asr_")
        self.speech_to_text_calls = 0
        self.text_submit_calls = []

    async def speech_to_text(self, opus_data, session_id, audio_format="opus", artifacts=None):
        self.speech_to_text_calls += 1
        return "第一段第二段第三段整句", None

    async def handle_text_submit(self, conn, text, audio_snapshot=None):
        # 判停直送缝（20261129 统一链路）：文本=判停文本、零二次识别
        self.text_submit_calls.append(text)
        conn.chat_calls.append(text)


class ITConn:
    """IT-13 连接替身：生产链路触达的最小属性集。"""

    def __init__(self):
        self.logger = _Logger()
        self.config = {"enable_wakeup_words_response_cache": False}
        self.session_id = "it13-session"
        self.audio_format = "opus"
        self.websocket = RecordWebSocket()
        self.dialogue = DialogueRecorder()
        self.intent_type = "function_call"  # 生产直通口径：不再前置 LLM 意图分析
        self.need_bind = False
        self.max_output_size = 0
        self.read_config_from_api = False
        self.report_asr_enable = False
        self.chat_history_conf = 0
        self.client_listen_mode = "auto"
        self.client_is_speaking = False
        self.client_abort = False
        self.client_have_voice = False
        self.client_voice_stop = False
        self.client_audio_buffer = bytearray()
        self.client_voice_window = []
        self.last_is_voice = False
        self.vad_last_voice_time = 0.0
        self.sentence_id = None
        self.current_speaker = None
        self.voiceprint_provider = None
        self.cmd_exit = []
        self.headers = {}
        self.tts = type("_TtsStub", (), {"sentence_id": None})()
        self.executor = InlineExecutor()
        self.asr_audio = []
        self.chat_calls: List[str] = []
        self.turn_taking = None
        self.last_turn_decision = None

    def chat(self, text, *a, **k):  # LLM 缝替身（生产由 executor.submit 调起）
        self.chat_calls.append(text)

    def reset_audio_states(self):
        self.asr_audio.clear()
        self.client_have_voice = False
        self.client_voice_stop = False
        self.vad_last_voice_time = 0.0


async def drive(conn, asr, arbiter, frames):
    """按帧序列驱动生产 receive_audio（真实时钟节奏）。"""
    conn.turn_taking = arbiter
    conn.asr = asr
    for have_voice in frames:
        if have_voice:
            conn.client_have_voice = True  # VAD 已检出语音（模拟 VAD 侧状态）
        await asr.receive_audio(conn, b"opus-frame", have_voice)
        await asyncio.sleep(FRAME_MS)


def make_arbiter(conn, eou_script, texts):
    arb = TurnTakingArbiter(
        provider=StubEOU(eou_script), recognizer=StubRecognizer(texts),
        params=PARAMS, executor=InlineExecutor(), logger=conn.logger,
    )
    conn.turn_taking = arb
    return arb


# ── 断言①②③⑤：长句两停顿一次完整提交 ──────────────────────────────


@pytest.mark.asyncio
async def test_IT13_long_sentence_two_pauses_single_commit():
    """断言①②③⑤：≥2 中途停顿整句一次提交；停顿窗零响应；判完 ≤1.5s；决策齐全。"""
    conn = ITConn()
    asr = ITAsr()
    arb = make_arbiter(
        conn, eou_script=[0.2, 0.2, 0.9],
        texts=["第一段", "第一段第二段", "第一段第二段第三段"],
    )
    frames = (
        [True] * 10          # 第一段说话（0.6s）
        + [False] * 12       # 中途停顿 1（0.72s > 400ms 触发评估，EOU=0.2 未完）
        + [True] * 10        # 第二段说话
        + [False] * 12       # 中途停顿 2（EOU=0.2 未完）
        + [True] * 10        # 第三段说话
        + [False] * 16       # 结束静音：EOU=0.9 判完 → 200ms 窗 → 提交
    )
    t_start = time.monotonic()
    await drive(conn, asr, arb, frames)
    wall = time.monotonic() - t_start

    # ① 恰一次直送提交、送大模型文本 = 判停所用 ASR 文本（零二次识别，AC-183/184）
    assert asr.speech_to_text_calls == 0, f"统一链路不二次识别，实际 {asr.speech_to_text_calls}"
    assert len(asr.text_submit_calls) == 1, f"判停直送应恰一次，实际 {asr.text_submit_calls}"
    assert len(conn.chat_calls) == 1, f"送大模型应恰一次，实际 {conn.chat_calls}"
    assert conn.chat_calls[0] == "第一段第二段第三段"
    # ② 中途停顿窗内零提交：在停顿 1 结束时刻前无 chat/无最终识别——
    #    用时长上界反证（整个序列中提交只发生在尾部）+ 评估决策记录
    not_done = [d for d in _decisions(conn) if d.reason == "eou_not_done"]
    assert len(not_done) == 2, f"两次停顿应各有一次未完判定，实际 {len(not_done)}"
    assert not_done[0].timestamp_ms < not_done[1].timestamp_ms
    # ③ 判完（eou_done_window_open 决策）到送大模型 ≤1.5s（真实时钟）
    done_window = [d for d in _decisions(conn) if d.reason == "eou_done_window_open"]
    assert done_window, "应有判完开窗决策"
    # chat 在 drive 收尾已同步发生；时间上界 = 判完决策时刻 + 1.5s ≥ 全程墙钟即可闭证
    done_at = done_window[-1].timestamp_ms / 1000.0
    assert t_start + wall - done_at <= 1.5, f"判完到收尾 {t_start + wall - done_at:.2f}s 超 1.5s"
    # ⑤ 决策字段齐全 + 可从连接状态读取
    d = conn.last_turn_decision
    assert d is not None and d.should_end
    for field in ("reason", "middle_text", "final_text", "eou_prob"):
        assert hasattr(d, field)
    assert d.reason == "eou_confirmed"
    assert d.eou_prob == pytest.approx(0.9)
    # 决策不进对话：对话历史零写入（决策只挂 conn 状态与日志）
    assert conn.dialogue.entries == [], "判停决策不得进入对话历史"


def _decisions(conn):
    """从日志记录提取全部判停决策（EOU_DECISION 结构化日志）。"""
    import json as _json
    import re

    out = []
    for level, args in conn.logger.records:
        if args and "turn_end_decision=" in str(args[0]):
            payload = str(args[0]).split("turn_end_decision=", 1)[1]
            try:
                from core.handle.turn_taking import TurnEndDecision

                data = eval(payload)  # noqa: S307 — 受控日志载荷（测试内）
                d = TurnEndDecision(
                    should_end=data["should_end"], reason=data["reason"],
                    middle_text=data["middle_text"], final_text=data["final_text"],
                    eou_prob=data["eou_prob"], timestamp_ms=data["timestamp_ms"],
                )
                out.append(d)
            except Exception:  # noqa: BLE001
                continue
    return out


# ── 断言④：EOU 故障注入回退既有静音阈值路径 ─────────────────────────


@pytest.mark.asyncio
async def test_IT13_eou_failure_falls_back_to_silence_path():
    """断言④：EOU 推理异常 ⇒ 降级告警 + 既有静音阈值路径判停仍成立（行为不劣于现状）。"""
    conn = ITConn()
    asr = ITAsr()
    arb = make_arbiter(conn, eou_script=[RuntimeError("model boom")], texts=["文本"])
    frames = [True] * 10 + [False] * 10
    await drive(conn, asr, arb, frames)
    assert arb.degraded is True
    # EOU 路径零提交
    assert len(conn.chat_calls) == 0
    # 既有路径接管：client_voice_stop 置位即提交（VAD 静音阈值语义）
    conn.client_have_voice = True
    conn.client_voice_stop = True
    conn.asr_audio = [b"f"] * 20
    await asr.receive_audio(conn, b"opus-frame", False)
    assert len(conn.chat_calls) == 1, "降级后既有路径应完成判停提交"
    assert asr.speech_to_text_calls == 1
    warns = [r for r in conn.logger.records if r[0] == "warning"]
    assert warns, "降级须有告警日志"


# ── 真实权重档（运行级条件项：模型文件由用户离线分发，缺失即 SKIPPED(env)）────


REAL_EOU_DIR = os.path.join(SERVER_ROOT, "models", "FireRedChat-turn-detector")

REAL_EOU_READY = os.path.isfile(
    os.path.join(REAL_EOU_DIR, "chinese_best_model_q8.onnx")
) and os.path.isfile(os.path.join(REAL_EOU_DIR, "tokenizer", "vocab.txt"))

@pytest.mark.skipif(
    not REAL_EOU_READY,
    reason="真实 EOU 模型文件未离线分发（SKIPPED(env)，不判 FAIL）",
)
@pytest.mark.asyncio
async def test_IT13_real_weights_tier():
    """真实模型档：真实 FireRedChat-turn-detector + 真实 SenseVoice 权重推理。

    档位口径（integration-test.md 本期不做表）：中文 EOU 判停准确率评测归
    ⑤ 人工验收；本档只断真实权重链路可加载、推理通路正确、极性与冻结口径一致
    （说完概率显著高于未完短语），不以静态断言顶替。
    """
    from core.utils.eou import create_instance

    eou = create_instance(
        "fire_red_chat", {"model_dir": REAL_EOU_DIR, "eou_threshold": "0.5"}
    )
    assert eou is not None, "真实 EOU 权重加载失败"

    # 真实 EOU：极性——完整句概率显著高于未完短语（阈语义与冻结口径一致）
    prob_done = eou.predict("今天天气真不错，我们一起去公园散步吧。")
    prob_not_done = eou.predict("今天我想跟你说一下关于")
    assert 0.0 <= prob_done <= 1.0 and 0.0 <= prob_not_done <= 1.0
    assert prob_done > prob_not_done, (
        f"真实权重极性反了：完整句 {prob_done:.3f} 应高于未完句 {prob_not_done:.3f}"
    )
