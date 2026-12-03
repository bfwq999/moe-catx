# -*- coding: utf-8 -*-
"""聊天态音乐泵集成测试（music-playback · IP-1/IT-1 + IP-2/IT-2 装配链档）。

真实依赖（integration-test.md IP-1/IP-2 装配同构声明）：
  · 真实曲库目录与真实音频文件（fixture 用 ffmpeg 在临时目录现场生成 1.5s 小 wav）；
  · 真实 ffmpeg 子进程解码 + 真实 Opus 编码 + 真实帧封装工具（build_audio_frame）；
  · 真实 TTS 队列对象与真实消费线程（TTSProviderBase 派生的测试提供者只把合成 I/O 缝
    换成本地 wav 字节，不触网；队列数据结构 / SentenceType 语义 / 线程消费路径全真实）；
  · 连接对象用真实 ConnectionHandler 骨架（__new__ + 生产属性装配），close / clear_queues /
    reset_audio_states / mark_user_interaction 等均执行生产实现；websocket 发送口拍平为
    收集器（被测行为是"何时发什么"，不是"经网络送达"——IT 声明允许）。

断言覆盖（断言条数与 integration-test.md 设计一致）：
  IT-1（7 条）：① start 严格晚于引导语队列清空事件 ② start 信令字段逐字一致
              ③ route-3 v3 封装 + 帧间隔节拍（2 条）④ 空曲库/缺失曲目异常分支（2 条）
              ⑤ 替换点歌：旧泵 replaced 先于新泵 start；
  IT-2（7 条）：① 打断触发 stop(interrupted) + 既有打断行为不变（2 条）
              ② 唤醒触发 stop(interrupted) + 既有招呼上下文行为不变（2 条）
              ③ 连接关闭静默清理 + 子进程回收（2 条）④ 重复触发空操作（1 条）；
  AC 派生单测：AC-1~AC-5 / AC-9 / AC-11 / AC-12 / AC-13（测试名带 AC 号，grep 可定位）。

数据卫生：曲库 fixture 用临时目录小文件，用后随 tmp 清理；不连真实生产库、不读
data/.config.yaml（测试装配自构 config dict）、不占用户常驻端口 8000/8003/8013/8081。
"""
import asyncio
import io
import json
import math
import queue
import struct
import subprocess
import time
import uuid
import wave
from pathlib import Path

import pytest
from unittest.mock import MagicMock

SERVER_ROOT = str(Path(__file__).resolve().parent.parent)

from core.connection import ConnectionHandler  # noqa: E402
from core.handle.textHandler.abortMessageHandler import AbortTextMessageHandler  # noqa: E402
from core.handle.textHandler.listenMessageHandler import ListenTextMessageHandler  # noqa: E402
from core.providers.tts.base import TTSProviderBase  # noqa: E402
from core.providers.tts.dto.dto import SentenceType, ContentType  # noqa: E402
import plugins_func.functions.play_music as play_music_mod  # noqa: E402
from plugins_func.functions.play_music import play_music  # noqa: E402
from plugins_func.register import Action, ActionResponse  # noqa: E402

# 契约符号（T-2 新模块；缺失即收集期报错——T-1 首跑预期的 FAIL 形态）
from core.handle.chatMusicPump import (  # noqa: E402
    ChatMusicPump,
    CHAT_MUSIC_ROUTE_ID,
    PREBUFFER_BURST_PACKETS,
    MUSIC_FRAME_DURATION_MS,
    STATE_PLAYING,
    STATE_STOPPED,
    REASON_FINISHED,
    REASON_INTERRUPTED,
    REASON_REPLACED,
    REASON_ERROR,
)

WAKE_WORD = "你好小智"  # 匹配集合真源＝core/wake_words.py 词表派生（wakenet.json 默认词）
SONG_A = "小星星"
SONG_B = "小苹果"
MUSIC_SECONDS = 1.5  # 25 帧（60ms/帧）：16 起播突发 + 9 实时节拍帧


# ── 测试装配 ───────────────────────────────────────────────────────────────────


def _make_wav_bytes(seconds=1.0, freq=440.0, rate=16000):
    """本地合成小段合法 wav 字节（正弦波），供 TTS 合成缝使用（不触网）。"""
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        frames = b"".join(
            struct.pack("<h", int(12000 * math.sin(2 * math.pi * freq * i / rate)))
            for i in range(int(seconds * rate))
        )
        w.writeframes(frames)
    return buf.getvalue()


def _gen_wav_file(path: Path, seconds=MUSIC_SECONDS):
    """ffmpeg 现场生成曲库小 wav（泵侧走真实 ffmpeg 解码）。"""
    subprocess.run(
        [
            "ffmpeg", "-y", "-hide_banner", "-loglevel", "error",
            "-f", "lavfi", "-i", f"sine=frequency=440:duration={seconds}",
            "-ar", "16000", "-ac", "1", str(path),
        ],
        check=True, capture_output=True,
    )


@pytest.fixture(scope="session")
def music_lib(tmp_path_factory):
    """真实曲库目录：两首 1.5s wav（fixture 用后随 tmp 清理，不污染用户 music/）。"""
    lib = tmp_path_factory.mktemp("music_lib")
    for name in (SONG_A, SONG_B):
        _gen_wav_file(lib / f"{name}.wav")
    return lib


@pytest.fixture(scope="session")
def empty_lib(tmp_path_factory):
    """存在但为空的曲库目录（AC-4 空曲库分支）。"""
    return tmp_path_factory.mktemp("music_lib_empty")


@pytest.fixture(autouse=True)
def _fresh_music_cache():
    """每个用例独立的曲库缓存（MUSIC_CACHE 是模块级全局，必须逐例复位防串味）。"""
    saved = play_music_mod.MUSIC_CACHE
    play_music_mod.MUSIC_CACHE = {}
    yield
    play_music_mod.MUSIC_CACHE = saved


class WsCollector:
    """websocket 发送口收集器（IT 装配声明：拍平网络边界，记录"何时发什么"）。

    记录条目 (monotonic 时刻, 类别, 载荷)：类别形如 json:<type>:<state> / audio_r<route>。
    v3 帧解析按 sendAudioHandle.build_audio_frame 布局：type(1)|route(1)|size(2,BE)|payload。
    """

    def __init__(self):
        self.records = []

    async def send(self, data):
        t = time.monotonic()
        if isinstance(data, (bytes, bytearray)):
            view = bytes(data)
            if len(view) >= 4 and view[0] == 0x00:
                route = view[1]
                size = int.from_bytes(view[2:4], "big")
                self.records.append((t, f"audio_r{route}", view[4:4 + size]))
            else:
                self.records.append((t, "audio_raw", view))
        else:
            try:
                obj = json.loads(data)
            except (TypeError, ValueError):
                obj = {"raw": str(data)}
            self.records.append((t, f"json:{obj.get('type')}:{obj.get('state', '')}", obj))

    async def close(self):
        pass

    def of(self, kind_prefix):
        return [r for r in self.records if r[1].startswith(kind_prefix)]


class StubTTS(TTSProviderBase):
    """测试装配 TTS 提供者：只把合成 I/O 缝换成本地 wav 字节。

    tts_text_queue / tts_audio_queue / 两个消费线程 / opus 编码器 / 字幕映射全部沿用
    TTSProviderBase 生产实现（IP-1 装配同构：真实 TTS 队列对象 + 真实清空判定）。
    """

    def __init__(self, config, delete_audio_file=True):
        super().__init__(config, delete_audio_file)
        self._wav = _make_wav_bytes(1.0)

    async def text_to_speak(self, text, output_file):
        return self._wav


class _SyncExecutor:
    """线程池替身：同步执行（生产为线程池异步，此处确定性串行，同 test_wake_interaction_memory）。"""

    def submit(self, fn, *a, **k):
        fn(*a, **k)

    def shutdown(self, wait=True):
        pass


class _Dialogue:
    def __init__(self):
        self.entries = []

    def put(self, msg):
        self.entries.append(msg)


async def _make_conn(lib_dir: Path, start_threads=True):
    """真实 ConnectionHandler 骨架 + 生产链路触达属性装配（不跑重量级 __init__）。"""
    conn = ConnectionHandler.__new__(ConnectionHandler)
    conn.logger = MagicMock()
    conn.config = {
        "enable_greeting": True,
        "enable_wakeup_words_response_cache": False,  # 关闭 wav 快速应答，招呼一律走大模型（CHK-6 先例）
        "plugins": {
            "play_music": {
                "music_dir": str(lib_dir),
                "music_ext": [".wav"],
                "refresh_time": 60,
            }
        },
    }
    conn.loop = asyncio.get_running_loop()
    conn.session_id = "it-session-music"
    conn.sentence_id = uuid.uuid4().hex
    conn.sample_rate = 16000
    conn.intent_type = "intent_llm"  # 意图模块 ACTION 包裹路径（与生产点歌一致）
    conn.client_abort = False
    conn.stop_event = asyncio.Event()
    conn.websocket = WsCollector()
    conn.max_output_size = 0
    conn.headers = {}
    conn.report_queue = queue.Queue()
    conn.read_config_from_api = False
    conn.need_bind = False
    conn.report_tts_enable = False
    conn.calling = False
    conn.pending_byebye = False
    conn.idle_byebye_done = False
    conn.last_activity_time = time.time() * 1000
    # 生产序镜像：send_stt_message 先于工具受理置位说话状态（句子收尾信号可观测的前提）
    conn.client_is_speaking = True
    conn.client_listen_mode = "auto"
    conn.audio_route_enabled = True  # 既有协商路径：对话下行帧封装 v3 route-0（AC-2 隔离断言对照面）
    conn.conn_from_mqtt_gateway = False
    conn.current_speaker = None
    conn.cmd_exit = []
    conn.intent = None
    conn.last_interaction = None
    conn.just_woken_up = False
    # 注意：audio_rate_controller / audio_flow_control 不预置——生产语义是"首次发送前
    # 属性不存在"（hasattr 判定创建），预置 None 会误入 hasattr=True 分支导致崩溃。
    conn.chat_music_pump = None
    conn.sleep_music_pump = None
    conn.voiceprint_provider = None
    conn.vad = None
    conn.asr = None
    conn.audio_buffer = []
    conn.client_audio_buffer = []
    conn.client_have_voice = False
    conn.client_voice_stop = False
    conn.client_voice_window = []
    conn.last_is_voice = False
    conn.vad_last_voice_time = 0.0
    conn.asr_audio = []
    conn.timeout_task = None
    conn.byebye_task = None
    conn.func_handler = None
    conn.executor = _SyncExecutor()
    conn.dialogue = _Dialogue()
    conn.chat_calls = []

    def _chat(text):
        """大模型链路替身：生产中由 conn.chat 承接一轮生成（招呼上下文见证点）。"""
        conn.chat_calls.append(text)

    conn.chat = _chat
    conn.tts = StubTTS(conn.config, delete_audio_file=True)
    if start_threads:
        await conn.tts.open_audio_channels(conn)  # 真实消费线程 + 真实 opus 编码器
    return conn


async def _teardown_conn(conn):
    """自起自清：停掉仍活跃的泵（静默）+ 置停止事件让两个消费线程退出。"""
    pump = getattr(conn, "chat_music_pump", None)
    if pump is not None and not pump.stopped:
        try:
            await pump.close()
        except Exception:
            pass
    conn.stop_event.set()
    await asyncio.sleep(0.05)


async def _wait_for(pred, timeout=10.0, interval=0.02):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if pred():
            return True
        await asyncio.sleep(interval)
    return False


@pytest.fixture
def drain_event_recorder(monkeypatch):
    """IT-1 断言① 的清空事件源：生产同款 wait_tts_audio_drained 外包一层事件记录。

    真实清空判定（真实 TTS 队列对象 + 真实判定函数）原样执行，包装层只在完成后追加
    事件记录——不改判定行为，只记录顺序（IT 声明允许的观察缝）。
    """
    real = play_music_mod.wait_tts_audio_drained
    events = []

    async def recorded(conn):
        await real(conn)
        events.append(("tts_drained", time.monotonic()))

    monkeypatch.setattr(play_music_mod, "wait_tts_audio_drained", recorded)
    return events


async def _accept_and_start(conn, song=SONG_A):
    """生产受理链起播：play_music 同步受理 → 异步链（引导语 → 队列清空 → 泵起播），
    等 start 信令出现后返回 (受理反馈, 泵)。"""
    resp = play_music(conn, song)
    started = await _wait_for(
        lambda: any(r[1] == "json:music_playback:start" for r in conn.websocket.records)
    )
    assert started, "泵未在超时内起播（未观测到 music_playback start 信令）"
    pump = conn.chat_music_pump
    assert pump is not None and pump.state == STATE_PLAYING
    return resp, pump


def _music_start(conn, track=None):
    """取 music_playback start 信令记录；指定 track 时匹配该曲目的 start（支持替换场景多条 start）。"""
    items = conn.websocket.of("json:music_playback:start")
    if track is not None:
        items = [r for r in items if r[2].get("track") == track]
    return items[0] if items else None


def _music_stops(conn):
    return conn.websocket.of("json:music_playback:stop")


# ── IT-1（IP-1）：点歌受理 → 引导语定序 → 泵起播（7 条断言）──────────────────


async def test_music_pump_sequencing(music_lib, drain_event_recorder):
    """IT-1 ①②③（#test_music_pump_sequencing，AC-1/AC-2 装配面）：
    受理 → 引导语 TTS 队列 → 队列清空事件 → 泵 pending→playing → start → route-3 帧 → finished。"""
    try:
        conn = await _make_conn(music_lib)
        resp, pump = await _accept_and_start(conn)
        finished = await _wait_for(
            lambda: pump.stopped and pump.stop_reason == REASON_FINISHED, timeout=15
        )
        assert finished, "曲目未在超时内播完（未观测到 stop(finished)）"

        # 断言①：start 信令严格晚于引导语队列清空事件（事件序记录）
        assert drain_event_recorder, "队列清空事件未被记录（清空事件源未执行）"
        start = _music_start(conn)
        assert drain_event_recorder[0][1] < start[0], "start 信令早于引导语队列清空事件（定序被破坏）"

        # 断言②：start 信令字段与 data-model.md §1 完全一致（逐字段严格相等——含"无多余字段"）
        assert start[2] == {
            "type": "music_playback",
            "state": "start",
            "track": SONG_A,
            "session_id": conn.session_id,
        }

        # 断言③a：帧序列全部为 route-3 v3 封装（type=0、route=3、长度自洽）
        frames = conn.websocket.of("audio_r3")
        assert len(frames) > 0, "未观测到任何音乐帧"
        for t, _kind, payload in frames:
            assert isinstance(payload, (bytes, bytearray)) and len(payload) > 0
        # 逐帧头部校验：从原始记录无法回溯头部字节（收集器已拆包），改为总量一致性校验
        # ——收集器解析本身已按 v3 布局校验（type==0 才归入 audio_r*，size 取自头部），
        #   归入 audio_r3 即证明封装合法；此处再断言 route 值与契约一致：
        assert CHAT_MUSIC_ROUTE_ID == 3

        # 断言③b：帧间隔节拍符合配置（16 起播突发达成预缓冲，其后按 60ms 实时节拍）
        assert len(frames) >= PREBUFFER_BURST_PACKETS + 2, "帧数不足以覆盖突发+节拍两段"
        burst_span = frames[PREBUFFER_BURST_PACKETS - 1][0] - frames[0][0]
        assert burst_span <= 1.0, "起播突发段未达预缓冲突发形态"
        paced_ts = [t for t, _k, _p in frames[PREBUFFER_BURST_PACKETS:]]
        intervals = [b - a for a, b in zip(paced_ts, paced_ts[1:])]
        assert intervals, "无实时节拍帧间隔可断言"
        assert all(iv >= 0.04 for iv in intervals), f"节拍间隔过小（未按帧时长 paced）: {intervals}"
        assert sum(intervals) / len(intervals) <= 1.0, "节拍平均间隔过大（远慢于帧时长）"
    finally:
        await _teardown_conn(conn)


async def test_music_pump_error_branches(music_lib, empty_lib):
    """IT-1 ④（#test_music_pump_error_branches，AC-4）：空曲库与缺失曲目两异常分支——
    无任何音乐信令、受理回复失败口径、进程不崩。"""
    # 分支一：曲库为空
    try:
        conn_empty = await _make_conn(empty_lib)
        resp_empty = play_music(conn_empty, "random")
        assert isinstance(resp_empty, ActionResponse)
        assert resp_empty.action == Action.RESPONSE
        assert resp_empty.response, "空曲库必须给出明确失败口径回复"
        await asyncio.sleep(0.5)  # 留出异步链可能的非法动作窗口
        assert conn_empty.websocket.of("json:music_playback") == [], "空曲库不得下发任何音乐信令"
        assert getattr(conn_empty, "chat_music_pump", None) is None, "空曲库不得起泵"
        assert conn_empty.loop.is_running()  # 进程不崩
    finally:
        await _teardown_conn(conn_empty)

    # 分支二：指定曲目缺失（曲库只有 小星星，点 两只老虎）
    try:
        conn_miss = await _make_conn(music_lib)
        resp_miss = play_music(conn_miss, "两只老虎")
        assert isinstance(resp_miss, ActionResponse)
        assert resp_miss.action == Action.RESPONSE
        assert resp_miss.response, "指定曲目缺失必须给出明确失败口径回复"
        await asyncio.sleep(0.5)
        assert conn_miss.websocket.of("json:music_playback") == [], "曲目缺失不得下发任何音乐信令"
        assert getattr(conn_miss, "chat_music_pump", None) is None, "曲目缺失不得起泵"
        assert conn_miss.loop.is_running()
    finally:
        await _teardown_conn(conn_miss)


async def test_music_pump_replace(music_lib):
    """IT-1 ⑤（#test_music_pump_replace，AC-5/AC-11 装配面）：替换点歌——旧泵终止信令
    replaced 先于新泵 start，全程无两首叠放。"""
    try:
        conn = await _make_conn(music_lib)
        _resp_a, pump_a = await _accept_and_start(conn, SONG_A)
        await asyncio.sleep(0.1)  # 让 A 泵进入稳定帧泵送段
        # 播放中再次点歌（受理层替换语义：先停旧泵再起新链）
        resp_b = play_music(conn, SONG_B)
        assert isinstance(resp_b, ActionResponse)
        replaced_seen = await _wait_for(
            lambda: any(
                r[2].get("reason") == REASON_REPLACED for r in _music_stops(conn)
            ),
            timeout=5,
        )
        assert replaced_seen, "旧泵未收到 stop(replaced)"
        started_b = await _wait_for(lambda: _music_start(conn, SONG_B) is not None, timeout=10)
        assert started_b, "新曲目未起播"
        pump_b = conn.chat_music_pump
        assert pump_b is not None and pump_b is not pump_a

        stop_a = [r for r in _music_stops(conn) if r[2].get("reason") == REASON_REPLACED][0]
        start_b = _music_start(conn, SONG_B)
        # 断言⑤：旧泵终止信令严格先于新泵 start
        assert stop_a[0] < start_b[0], "旧泵 replaced 晚于新泵 start（替换语义被破坏）"
        # 无叠放：旧曲目最后一帧早于新曲目 start
        frames_a = [r for r in conn.websocket.of("audio_r3") if r[0] < start_b[0]]
        assert frames_a, "旧曲目应有帧下发"
        assert frames_a[-1][0] <= start_b[0], "旧曲目帧晚于新泵 start（两首叠放）"
    finally:
        await _teardown_conn(conn)


# ── IT-2（IP-2）：停泵触发器 ↔ 泵终态与 stop 信令（7 条断言）──────────────────


async def test_pump_trigger_abort(music_lib):
    """IT-2 ①（#test_pump_trigger_abort，AC-9/AC-12）：打断受理触发 → stop(interrupted)
    且既有打断行为（清队列、回播报结束信令）不变。"""
    try:
        conn = await _make_conn(music_lib)
        _resp, pump = await _accept_and_start(conn)
        # 真实受理分发：生产同款 abort 消息处理器全路径（非直调停泵内部方法）
        await AbortTextMessageHandler().handle(conn, {"type": "abort"})
        stopped = await _wait_for(lambda: pump.stopped, timeout=5)
        assert stopped, "打断受理后泵未终止"

        # 断言①a：stop 信令下发且 reason=interrupted（触发器 2 映射）
        stops = [r for r in _music_stops(conn) if r[2].get("reason") == REASON_INTERRUPTED]
        assert stops, "打断受理未下发 stop(interrupted)"

        # 断言①b：既有打断行为不变——回播报结束信令 + 置位打断标志 + 清空队列
        assert conn.client_abort is True
        assert conn.websocket.of("json:tts:stop"), "既有打断的播报结束信令丢失"
        assert conn.tts.tts_audio_queue.qsize() == 0
        assert conn.tts.tts_text_queue.qsize() == 0
    finally:
        await _teardown_conn(conn)


async def test_pump_trigger_wake(music_lib):
    """IT-2 ②（#test_pump_trigger_wake，AC-69 对端）：唤醒受理触发 → stop(interrupted)
    且既有招呼上下文行为不变。
    20261129_wake-response-policy 同步：构造久别场景（上次交互 2 天前）使唤醒走大模型
    招呼档——分档改造后非久别档改走实时"我在"（零大模型），故本用例须带久别时间戳
    方可复验「招呼上下文恰一次进入大模型」的既有行为。"""
    try:
        conn = await _make_conn(music_lib)
        _resp, pump = await _accept_and_start(conn)
        await asyncio.sleep(0.1)
        # 真实受理分发：生产同款 listen detect 处理器全路径（久别唤醒 → 招呼上下文）
        await ListenTextMessageHandler().handle(
            conn,
            {
                "type": "listen",
                "state": "detect",
                "text": WAKE_WORD,
                "last_interaction": int(time.time()) - 2 * 86400,
            },
        )
        stopped = await _wait_for(lambda: pump.stopped, timeout=5)
        assert stopped, "唤醒受理后泵未终止"

        # 断言②a：stop 信令下发且 reason=interrupted（触发器 3 映射）
        stops = [r for r in _music_stops(conn) if r[2].get("reason") == REASON_INTERRUPTED]
        assert stops, "唤醒受理未下发 stop(interrupted)"

        # 断言②b：既有招呼上下文行为不变——久别唤醒恰一次走大模型且带招呼指令上下文
        assert conn.just_woken_up is True
        assert len(conn.chat_calls) == 1, "唤醒招呼对大模型的调用次数改变"
        assert "唤醒招呼指令" in conn.chat_calls[0], "招呼上下文模板缺失（既有行为被破坏）"
        assert conn.websocket.of("json:stt"), "唤醒受理的 STT 送显丢失"
    finally:
        await _teardown_conn(conn)


async def test_pump_trigger_close(music_lib):
    """IT-2 ③（#test_pump_trigger_close，AC-13）：连接关闭 → 泵静默清理、无 stop 信令
    下发、子进程回收。"""
    try:
        conn = await _make_conn(music_lib)
        _resp, pump = await _accept_and_start(conn)
        await asyncio.sleep(0.1)
        proc_ref = pump.proc
        assert proc_ref is not None
        # 真实连接关闭全路径（生产 ConnectionHandler.close）
        await conn.close()
        assert pump.stopped and pump.state == STATE_STOPPED

        # 断言③a：静默清理——不下发任何音乐停止信令（对端已失联）
        assert _music_stops(conn) == [], "连接关闭仍下发了音乐停止信令"

        # 断言③b：子进程回收（ffmpeg 终止并被收尸）+ 连接对象引用清空
        assert proc_ref.returncode is not None, "ffmpeg 子进程未被回收"
        assert pump.proc is None, "泵未清理解码子进程引用"
        assert getattr(conn, "chat_music_pump", None) is None
    finally:
        await _teardown_conn(conn)


async def test_pump_trigger_idempotent(music_lib):
    """IT-2 ④（#test_pump_trigger_idempotent）：泵已停止后重复触发为空操作（幂等）。"""
    try:
        conn = await _make_conn(music_lib)
        _resp, _pump = await _accept_and_start(conn)
        await AbortTextMessageHandler().handle(conn, {"type": "abort"})
        first_count = len(_music_stops(conn))
        assert first_count == 1
        # 泵已停止（受理联动已置空引用）后重复触发：空操作、不抛错、不产生新信令
        await AbortTextMessageHandler().handle(conn, {"type": "abort"})
        await asyncio.sleep(0.2)
        # 断言④：重复触发后音乐停止信令仍只有首次那一条
        assert len(_music_stops(conn)) == first_count, "重复触发产生了新的停止信令（非幂等）"
    finally:
        await _teardown_conn(conn)


# ── AC 派生单测（测试名带 AC 号）──────────────────────────────────────────────


async def test_ac1_start_only_after_tts_drain(music_lib, drain_event_recorder):
    """AC-1：引导语播报完成后音乐才起播——起播信令与首包音乐帧均晚于引导语队列清空
    事件与最后一包引导语帧。"""
    try:
        conn = await _make_conn(music_lib)
        _resp, pump = await _accept_and_start(conn)
        await _wait_for(lambda: pump.stopped, timeout=15)

        start = _music_start(conn)
        # 清空事件（生产同款判定完成时刻）严格早于 start 信令
        assert drain_event_recorder and drain_event_recorder[0][1] < start[0]
        # 最后一包引导语帧（route-0）严格早于 start 信令（音乐压过引导语即为本需求根因镜像）
        guide_frames = conn.websocket.of("audio_r0")
        assert guide_frames, "引导语未走 TTS 通道下发"
        assert guide_frames[-1][0] < start[0], "start 信令早于最后一包引导语帧"
        # 首包音乐帧同样不得早于引导语收尾
        music_frames = conn.websocket.of("audio_r3")
        assert music_frames[0][0] >= start[0], "首包音乐帧早于 start 信令"
    finally:
        await _teardown_conn(conn)


async def test_ac1_guide_wraps_action_and_music_not_enqueued(music_lib):
    """AC-1/T-3 受理不变量：引导语仍走既有 TTS 文本队列（意图 ACTION 包裹 + 字幕映射
    零变更），音乐文件不再作为 FILE 内容入 TTS 队列（本需求根因修复点）。"""
    try:
        # 不启动消费线程：本例静态检视受理入队形态（队列内容不被消费线程抢走）
        conn = await _make_conn(music_lib, start_threads=False)
        conn.client_abort = True  # 阻止泵任务起播（本例只检视受理入队形态）
        music_path = str(music_lib / f"{SONG_A}.wav")
        await play_music_mod.play_local_music(conn, music_path, SONG_A)
        await asyncio.sleep(0.2)  # 留泵任务退出（client_abort 即退）

        items = []
        while True:
            try:
                items.append(conn.tts.tts_text_queue.get_nowait())
            except queue.Empty:
                break
        # 意图 ACTION 包裹零变更（intent_llm）：FIRST/MIDDLE/LAST，中间为引导语文本
        types = [(m.sentence_type, m.content_type) for m in items]
        assert types == [
            (SentenceType.FIRST, ContentType.ACTION),
            (SentenceType.MIDDLE, ContentType.TEXT),
            (SentenceType.LAST, ContentType.ACTION),
        ]
        assert SONG_A in items[1].content_detail
        # 音乐文件不再作为 FILE 内容入队
        assert all(m.content_type != ContentType.FILE for m in items)
        assert all(m.content_file is None for m in items)
        # 字幕映射零变更（引导语文本仍登记）
        assert conn.tts.get_tts_text(conn.sentence_id) is not None
    finally:
        await _teardown_conn(conn)


async def test_ac1_pending_abort_no_music_signal(music_lib):
    """AC-1/C-3 ④：清空等待期收到打断 → 取消泵，不发任何音乐信令（起播定序的取消分支）。"""
    try:
        conn = await _make_conn(music_lib)
        resp = play_music(conn, SONG_A)
        assert isinstance(resp, ActionResponse)
        # 等泵注册进入 pending（引导语定序等待中），随后打断（清空等待期取消分支）
        pump_registered = await _wait_for(lambda: getattr(conn, "chat_music_pump", None) is not None)
        assert pump_registered, "受理后泵未注册进入 pending"
        pump = conn.chat_music_pump
        assert pump.state == "pending"
        await AbortTextMessageHandler().handle(conn, {"type": "abort"})
        cancelled = await _wait_for(lambda: pump.stopped, timeout=5)
        assert cancelled, "pending 期打断未取消泵"
        await asyncio.sleep(1.5)  # 留出"若误起播"的暴露窗口
        assert conn.websocket.of("json:music_playback") == [], "pending 期打断仍下发了音乐信令"
        assert conn.websocket.of("audio_r3") == [], "pending 期打断仍下发了音乐帧"
        # 泵已被受理联动终止（stop 记录原因但静默，不下发信令）
        assert pump.stopped and getattr(conn, "chat_music_pump", None) is None
    finally:
        await _teardown_conn(conn)


async def test_ac2_music_frames_route3_isolated(music_lib):
    """AC-2（服务端面）：音乐帧全部经独立路由 route-3 下发；引导语帧全部走对话路由
    route-0；两路由零互串。"""
    try:
        conn = await _make_conn(music_lib)
        _resp, pump = await _accept_and_start(conn)
        await _wait_for(lambda: pump.stopped, timeout=15)

        start = _music_start(conn)
        guide = conn.websocket.of("audio_r0")
        music = conn.websocket.of("audio_r3")
        assert guide and music
        # 音乐路由零对话帧：start 之后不得再出现 route-0 音频帧
        assert all(t < start[0] for t, _k, _p in guide), "对话路由出现了 start 之后的音频帧"
        # 对话路由零音乐帧：route-3 帧全部出现在 start 之后（start 信令先于帧序列）
        assert all(t >= start[0] for t, _k, _p in music), "音乐帧早于 start 信令"
        # 音乐路由值契约：与睡眠音乐 route-2 互不共用
        assert CHAT_MUSIC_ROUTE_ID == 3 and CHAT_MUSIC_ROUTE_ID != 2
    finally:
        await _teardown_conn(conn)


async def test_ac3_random_entry_same_pipeline(music_lib):
    """AC-3：随机入口与指定入口同管线起播；受理反馈形态不变（受理即回 ActionResponse）。"""
    try:
        conn = await _make_conn(music_lib)
        resp = play_music(conn, "random")
        # 受理反馈形态不变：受理即回 RECORD，不等待起播
        assert isinstance(resp, ActionResponse)
        assert resp.action == Action.RECORD
        assert resp.response == "正在为您播放音乐"
        started = await _wait_for(
            lambda: any(r[1] == "json:music_playback:start" for r in conn.websocket.records)
        )
        assert started, "随机入口未起播"
        pump = conn.chat_music_pump
        assert isinstance(pump, ChatMusicPump)
        start = _music_start(conn)
        # 随机选取命中曲库内曲目（呈现名 = 文件名去扩展名）
        assert start[2]["track"] in {SONG_A, SONG_B}
        # 播完 finished 自终（先等终态再断言帧管线，避免帧尚未产出即断言）
        done = await _wait_for(
            lambda: pump.stopped and pump.stop_reason == REASON_FINISHED, timeout=15
        )
        assert done, "随机入口曲目未按管线播完自终"
        # 同管线：同样走 route-3 独立路由帧下发
        assert conn.websocket.of("audio_r3"), "随机入口未走音乐泵帧管线"
    finally:
        await _teardown_conn(conn)


def test_ac4_empty_library_fail_reply_only(empty_lib):
    """AC-4（空曲库）：明确失败口径回复、不起泵、不下发任何音乐信令、不崩溃。"""
    lib = empty_lib
    conn = ConnectionHandler.__new__(ConnectionHandler)
    conn.logger = MagicMock()
    conn.config = {"plugins": {"play_music": {"music_dir": str(lib), "music_ext": [".wav"], "refresh_time": 60}}}
    conn.chat_music_pump = None
    resp = play_music(conn, "random")
    assert isinstance(resp, ActionResponse)
    assert resp.action == Action.RESPONSE and resp.response
    assert getattr(conn, "chat_music_pump", None) is None  # 不起泵


def test_ac4_missing_track_fail_reply_only(music_lib):
    """AC-4（指定曲目缺失）：同空曲库口径——失败回复、不起泵、不回退随机播放。"""
    conn = ConnectionHandler.__new__(ConnectionHandler)
    conn.logger = MagicMock()
    conn.config = {
        "plugins": {"play_music": {"music_dir": str(music_lib), "music_ext": [".wav"], "refresh_time": 60}}
    }
    conn.chat_music_pump = None
    resp = play_music(conn, "不存在的歌曲")
    assert isinstance(resp, ActionResponse)
    assert resp.action == Action.RESPONSE and resp.response
    assert getattr(conn, "chat_music_pump", None) is None  # 不起泵、不回退随机


async def test_ac5_replace_stop_precedes_new_start(music_lib):
    """AC-5：播放中再次点歌，当前曲目先终止（终止信令下发）后新曲目起播，无叠放。"""
    try:
        conn = await _make_conn(music_lib)
        _resp_a, pump_a = await _accept_and_start(conn, SONG_A)
        await asyncio.sleep(0.1)
        play_music(conn, SONG_B)
        await _wait_for(
            lambda: any(r[2].get("reason") == REASON_REPLACED for r in _music_stops(conn)),
            timeout=5,
        )
        await _wait_for(
            lambda: _music_start(conn, SONG_B) is not None,
            timeout=10,
        )
        stop_a = [r for r in _music_stops(conn) if r[2].get("reason") == REASON_REPLACED][0]
        start_b = _music_start(conn, SONG_B)
        assert stop_a[0] < start_b[0]
        assert pump_a.stop_reason == REASON_REPLACED
    finally:
        await _teardown_conn(conn)


async def test_ac9_abort_stops_music_and_broadcast_end(music_lib):
    """AC-9：打断信令送达后服务端音乐流终止并回播报结束信令（服务端面）。"""
    try:
        conn = await _make_conn(music_lib)
        _resp, pump = await _accept_and_start(conn)
        await AbortTextMessageHandler().handle(conn, {"type": "abort"})
        await _wait_for(lambda: pump.stopped, timeout=5)
        # 音乐流终止：stop(interrupted) 下发
        stops = [r for r in _music_stops(conn) if r[2].get("reason") == REASON_INTERRUPTED]
        assert stops, "音乐流未随打断终止"
        assert pump.stop_reason == REASON_INTERRUPTED
        # 播报结束信令（既有打断链路的 tts stop）仍下发
        assert conn.websocket.of("json:tts:stop"), "播报结束信令丢失"
    finally:
        await _teardown_conn(conn)


async def test_music_pump_refreshes_last_activity_time(music_lib):
    """20261129 真机复盘（纯 bug 修复回归）：聊天音乐泵逐帧刷新 conn.last_activity_time
    （与 TTS 下行同一单一活动机制）——播放期间不再被闲置 byebye 当作"无交互 30s"
    强制下发 listen stop 切回 idle；播完曲目后计时自然从最后一帧起算。
    顺带约束：connection 侧 byebye 判定零改动（不存在音乐态豁免开关）。"""
    try:
        conn = await _make_conn(music_lib)
        _resp, pump = await _accept_and_start(conn)
        # 等首包音乐帧：引导语已收尾，此后唯一持续发送者就是泵
        await _wait_for(lambda: len(conn.websocket.of("audio_r3")) > 0, timeout=10)
        base_ms = conn.last_activity_time
        # 实时 paced 段推进（曲目 1.5s = 突发 16 帧 + 节拍 9 帧），时间戳应随帧前移
        advanced = await _wait_for(
            lambda: conn.last_activity_time > base_ms, timeout=5
        )
        assert advanced, "播放期间活动时间戳未随帧下发刷新"
        # 播完（finished）后不低于基准：闲置计时从最后一帧起算
        await _wait_for(lambda: pump.stopped, timeout=15)
        assert conn.last_activity_time >= base_ms
    finally:
        await _teardown_conn(conn)


async def test_ac69_wake_acceptance_stops_music_greeting_intact(music_lib):
    """AC-69（xiaozhi-service 对端，T-11）：唤醒受理时聊天态音乐流随受理终止——
    唤醒上报受理后设备收到音乐流停止信令（reason=interrupted），随后招呼与聆听链路
    正常进行；既有招呼上下文行为零变更；无活跃泵时为空操作。"""
    try:
        conn = await _make_conn(music_lib)
        _resp, pump = await _accept_and_start(conn)
        await asyncio.sleep(0.1)
        # 生产同款唤醒受理全路径：久别唤醒（上次交互 2 天前，20261129_wake-response-policy
        # 分档口径——非久别档不再走大模型，须带久别时间戳复验招呼上下文链路）
        await ListenTextMessageHandler().handle(
            conn,
            {
                "type": "listen",
                "state": "detect",
                "text": WAKE_WORD,
                "last_interaction": int(time.time()) - 2 * 86400,
            },
        )
        stopped = await _wait_for(lambda: pump.stopped, timeout=5)
        assert stopped, "唤醒受理后音乐流未终止"
        # 音乐流停止信令到达（设备侧据此退出音乐态）
        stops = [r for r in _music_stops(conn) if r[2].get("reason") == REASON_INTERRUPTED]
        assert stops, "唤醒受理未下发音乐流停止信令"
        assert pump.stop_reason == REASON_INTERRUPTED
        # 既有招呼与聆听链路正常进行：招呼上下文恰一次进入大模型、STT 送显、受理引用已清
        assert len(conn.chat_calls) == 1 and "唤醒招呼指令" in conn.chat_calls[0]
        assert conn.websocket.of("json:stt"), "唤醒受理的 STT 送显丢失"
        assert getattr(conn, "chat_music_pump", None) is None

        # 无活跃泵的二次唤醒：空操作、不抛错（幂等）
        await ListenTextMessageHandler().handle(
            conn,
            {
                "type": "listen",
                "state": "detect",
                "text": WAKE_WORD,
                "last_interaction": int(time.time()) - 2 * 86400,
            },
        )
        assert len(conn.chat_calls) == 2  # 招呼链路照常进行
        assert len(stops) == len([r for r in _music_stops(conn) if r[2].get("reason") == REASON_INTERRUPTED])
    finally:
        await _teardown_conn(conn)


async def test_ac11_single_instance_replacement(music_lib):
    """AC-11（服务端单实例）：连接级至多一个活跃泵，重复点歌按替换处理。"""
    try:
        conn = await _make_conn(music_lib)
        _resp_a, pump_a = await _accept_and_start(conn, SONG_A)
        await asyncio.sleep(0.1)
        play_music(conn, SONG_B)
        await _wait_for(lambda: _music_start(conn, SONG_B) is not None, timeout=10)
        pump_b = conn.chat_music_pump
        # 单实例：连接上挂的活跃泵只有新泵一个，旧泵已终止
        assert pump_b is not None and pump_b is not pump_a
        assert pump_a.stopped and pump_a.stop_reason == REASON_REPLACED
        assert pump_b.state in (STATE_PLAYING, STATE_STOPPED)
        assert pump_b is getattr(conn, "chat_music_pump")
    finally:
        await _teardown_conn(conn)


async def test_ac12_termination_reasons_mapping(music_lib):
    """AC-12（服务端面）：泵终止仅由触发器集合驱动——播完 finished、打断 interrupted，
    且已停止泵的重复终止为空操作（幂等）。"""
    # 分支一：曲目播完 → finished
    try:
        conn = await _make_conn(music_lib)
        _resp, pump = await _accept_and_start(conn)
        done = await _wait_for(
            lambda: pump.stopped and pump.stop_reason == REASON_FINISHED, timeout=15
        )
        assert done, "播完未自终 finished"
        assert pump.state == STATE_STOPPED
        stops_before = len(_music_stops(conn))
        # 泵已停止后重复终止：空操作（幂等），不产生新信令
        await pump.stop(REASON_INTERRUPTED)
        await asyncio.sleep(0.1)
        assert len(_music_stops(conn)) == stops_before
        assert pump.stop_reason == REASON_FINISHED  # 幂等：首次原因不被覆盖
    finally:
        await _teardown_conn(conn)

    # 分支二：打断受理 → interrupted
    try:
        conn2 = await _make_conn(music_lib)
        _resp2, pump2 = await _accept_and_start(conn2)
        await AbortTextMessageHandler().handle(conn2, {"type": "abort"})
        await _wait_for(lambda: pump2.stopped, timeout=5)
        assert pump2.stop_reason == REASON_INTERRUPTED
    finally:
        await _teardown_conn(conn2)


async def test_ac13_close_silent_cleanup(music_lib):
    """AC-13：音乐播放中连接断开，服务端音乐流随连接关闭终止且静默清理（不下发信令）。"""
    try:
        conn = await _make_conn(music_lib)
        _resp, pump = await _accept_and_start(conn)
        await asyncio.sleep(0.1)
        proc_ref = pump.proc
        await conn.close()
        assert pump.stopped
        assert _music_stops(conn) == []  # 静默：无停止信令
        assert proc_ref.returncode is not None  # 子进程回收
    finally:
        await _teardown_conn(conn)
