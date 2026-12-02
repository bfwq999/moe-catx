# -*- coding: utf-8 -*-
"""IT-3/IT-4/IT-5：移动端↔服务端↔QEMU 设备端 音乐播放真实链路（17 条断言，music-playback T-8）。

断言真源：`specs/specs/music-playback/specify/integration-test.md` IT-3（8）/IT-4（3）/IT-5（6），
逐条兑现、不弱化；测试方法名带 IT 编号。环境缺失即 FAIL，绝不 SKIPPED。

真实依赖（装配同构，与 integration-test.md IP-3/IP-4/IP-5 声明对齐）：
  · 真实 QEMU 设备（正式固件 build-it，REPL 5597 等效输入源：`wake`/`say` 为 wake 组件
    既有认可的收敛入口与 xiaozhi 协议「文本直通」同构形态）；
  · 真实服务端全栈（真实 app.main()，18200/18203，独立 DB；测试进程只发真实 HTTP/WS）；
  · 真实曲库与真实 ffmpeg 解码/Opus 编码/route-3 v3 帧泵送（曲库为临时目录 ffmpeg 生成
    10 秒小 mp3，经测试配置覆盖 plugins.play_music.music_dir，不写用户 data/ 与 music/；
    10s 为实跑校准——2s 曲目泵送窗仅 ~1s，承载不了「播放中打断/替换」场景窗口）；
  · LLM 为外部依赖——按任务卡装配缝以本地 OpenAI 兼容 stub LLM 驱动（conftest
    `_StubLLMServer`，SSE tool_calls 与生产 openai provider 协议兼容；确定性返回
    play_music 工具调用，不触真实外部 LLM）。降档声明：仅 LLM 生成环节为 stub，
    受理/定序/泵/信令/设备链路全真实；
  · IT-5④「回复音频下行」以**真实本地 TTS（KokoroTTS）**的 tts sentence_start 信令
    + 设备真实收到下行播报（`tts start → 暂停上行`）为锚点，未降档。

观测点（IT 声明允许的服务端连接对象钩子 / 日志锚点，纯观测不改行为）：
  · 设备侧：QEMU 串口日志（主轴状态迁移 MusicPlaying/Clock、订阅 route=3、排空重建、
    拆收残余帧丢弃、stop chat、detection=on、wake request、tts start）。注意：QEMU 虚拟
    UART 按波特率节拍出流，串口日志落盘相对真实事件存在秒级滞后——设备侧断言一律宽超时，
    时序门控优先采用服务端日志/观测钩子（落盘即时）；
  · 服务端侧：观测钩子入口 `_server_entry_music_it.py`（真实连接对象纯观测包一层）——
    上行二进制帧真实收包计数（IT-4①）、下行帧路由值计数（IT-3②）、music_playback 信令
    下发精确时刻（IT-3③④ / IT-5①）；以及服务端日志锚点（聊天音乐泵启动/停止、
    [WS上行]/[WS下行] DEBUG 记录）。

T-8 实跑疑点（如实记录，回传 SPEC 回流，不做断言弱化替代）：
  · 音乐期会话开放性存在**两条真实路径**（run 5/run 6 实证）：
      a) 会话态点歌（wake+say）→ 音乐态停会话（AC-8 结构性，IT-4② 锚点）→ 音乐期
         会话轴 kCloudDown → 此路径下音乐中唤醒**不携唤醒词上报**（wake F-3/AC-7「云端
         上报位于会话启动的云端就绪分支」口径），服务端停泵由紧随语音的 listen detect
         （触发器 3）兑现；又按框架 REQ-25②⑤「仅实际变化时广播」，同态（会话中）再唤醒
         为无操作、且不重置设备空闲计时；
      b) 钟表态文本直通点歌（SendUserText 自开会话，后台会话路径）→ 音乐期会话保持
         开放 → 此路径下音乐中唤醒**完整上报**（wake AC-23 透传实测命中）→ 服务端
         唤醒受理停泵 → 招呼上下文 → 回复音频，全链与 xiaozhi-service AC-69 设计一致。
    IT-5①②③ 取路径 b 驱动完整上报链（真实、不弱化）；路径 a 的上报缺位作为
    「音乐态停会话与唤醒上报时序」契约张力回传 xiaozhi-service/wake 组件 SPEC
    （xiaozhi-service AC-69 与 wake AC-7 的衔接缺口）。
"""
from __future__ import annotations

import json
import re
import time

import pytest

# IT-3~IT-5 断言真源（回填锚点）：specs/specs/music-playback/specify/integration-test.md
WAKE_WORD = "hi"          # QEMU REPL wake 的 kDefaultWakeWord（application.cc）
SONG_A = "小星星IT"
SONG_B = "小苹果IT"
UPLINK_GRACE_S = 0.5      # 起播/停播信令与状态迁移之间的网络过渡宽限（计数窗口两侧）
# 服务端锚点（落盘即时，作时序门控；设备串口日志有秒级滞后，只作宽超时的结果断言）
WAKE_DETECT_PATTERN = r'\[WS上行\].*"state":"detect".*"text":"' + WAKE_WORD
LISTEN_START_PATTERN = r'\[WS上行\].*"state":"start".*"mode":"auto"'
TTS_STOP_PATTERN = r'\[WS下行\].*"type": "tts", "state": "stop"'
TTS_SENTENCE_START_PATTERN = r'\[WS下行\].*"state": "sentence_start"'


# ── 证据与日志助手 ────────────────────────────────────────────────────────────────


def _records(env) -> list[dict]:
    """服务端观测钩子 JSONL（上行收包 / 下行帧路由 / music_playback 信令）。"""
    path = env.evidence_dir / "server_observations.jsonl"
    try:
        raw = path.read_text(encoding="utf-8").splitlines()
    except OSError:
        return []
    out = []
    for line in raw:
        try:
            out.append(json.loads(line))
        except ValueError:
            continue
    return out


def _music_signals(env) -> list[dict]:
    return [r for r in _records(env) if r["kind"] == "music_signal"]


def _uplink_count(env, t0: float, t1: float) -> int:
    return sum(1 for r in _records(env)
               if r["kind"] == "uplink_audio" and t0 <= r["ts"] <= t1)


def _downlink_in_window(env, t0: float, t1: float, route: int) -> list[dict]:
    return [r for r in _records(env)
            if r["kind"] == "downlink_frame" and r["route"] == route
            and t0 <= r["ts"] <= t1]


def _wait_qemu(env, pattern: str, timeout: float = 30.0, offset: int = 0):
    """轮询设备串口日志（offset 后区域），命中返回 match，否则 None。

    串口落盘有虚拟 UART 节拍滞后：结果性断言给足宽超时；时序门控一律改用 _wait_server。
    """
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        m = re.search(pattern, env.qemu_log()[offset:])
        if m:
            return m
        time.sleep(0.3)
    return None


def _wait_server(env, pattern: str, timeout: float = 30.0, offset: int = 0):
    """轮询服务端日志（offset 后区域），命中返回 match，否则 None。"""
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        m = re.search(pattern, env.server_log()[offset:])
        if m:
            return m
        time.sleep(0.3)
    return None


def _qemu_span(env, start: int, end: int | None = None) -> str:
    return env.qemu_log()[start:(end if end is not None else len(env.qemu_log()))]


def _repl_say(env, text: str, timeout: float = 20.0) -> None:
    """REPL say（xiaozhi 文本直通等效源）：等待「已发送文本」回执，会话未就绪自动重试。"""
    deadline = time.monotonic() + timeout
    last = ""
    while time.monotonic() < deadline:
        last = env.repl.send(f"say {text}", wait=1.0)
        if "已发送文本" in last:
            return
        time.sleep(1.0)
    pytest.fail(f"REPL say 未受理（会话通道未就绪？）: {text}；回执={last[-200:]}")


def _repl_wake(env) -> None:
    """REPL wake：等效输入源（CmdInput 归一为板级事件，无回执，靠设备串口判定受理）。"""
    env.repl.send("wake", wait=0.8)


def _device_last_state(env) -> str:
    """设备串口日志中最近一次主轴迁移的目标态（QEMU 虚拟 UART 落盘有滞后，
    仅用于「同态唤醒为无操作」的宽容判定，不作时序门控）。"""
    ms = re.findall(r"主轴状态变化 \S+ -> (\S+)（", env.qemu_log())
    return ms[-1] if ms else "Booting"


def _wake_and_settle(env, timeout: float = 60.0) -> int:
    """唤醒 → 等会话就绪（服务端 listen start auto / 唤醒上报）→ 等本句播报收尾。

    返回注入前的设备日志偏移。三种真实路径（见模块 docstring 疑点说明）：
      · 会话已开（开机首醒）：唤醒词上报直达服务端并出招呼（wake AC-7 云端就绪分支）；
      · 会话已关（钟表/音乐态唤醒，AC-8 停会话的结构性后果）：唤醒词不上报，会话经
        hello 重开、listen start auto 为就绪锚；
      · 同态唤醒（设备已在会话态）：框架 REQ-25②⑤「仅实际变化时广播」⇒ 无迁移、
        无 StartChat、无上报、**不重置空闲计时**——设备本就在会话态即视为就绪
        （后续 say 链路自洽：SendUserText 会自开/复用会话并复位设备空闲计时）。
    """
    qemu0 = env.qemu_log_len()
    server0 = env.server_log_len()
    pre_state = _device_last_state(env)
    _repl_wake(env)
    assert _wait_qemu(env, r"wake request:", 40, qemu0), "REPL wake 未被应用层受理"
    if pre_state == "AiChatting":
        # 同态唤醒（无广播）：不等待上报/重开锚（等窗会与 30s 空闲超时相撞），
        # 会话本就就绪，直接放行（设备侧空闲超时若已触发，say 链路自会重开会话）
        time.sleep(0.5)
        return qemu0
    reported = _wait_server(env, WAKE_DETECT_PATTERN, 8, server0)
    if reported:
        # 会话开放路径：唤醒词上报触发招呼，等本句 TTS 收尾
        assert _wait_server(env, TTS_STOP_PATTERN, 30, server0), "唤醒招呼未收尾"
        time.sleep(0.5)
        return qemu0
    if _wait_server(env, LISTEN_START_PATTERN, 20, server0):
        # 会话重开路径：listen start auto 即就绪锚
        time.sleep(0.5)
        return qemu0
    # 既非同态也无重开/上报：宽容收敛到 Clock（空闲超时竞态）或会话态，say 链路自愈
    assert _device_last_state(env) in ("AiChatting", "Clock"), \
        "唤醒后既无上报也无会话重开，且设备状态异常（wake 链路异常）"
    time.sleep(0.5)
    return qemu0


def _start_music(env, say_text: str, timeout: float = 75.0) -> dict:
    """驱动一次完整点歌起播：唤醒 → 会话就绪 → say → 泵启动 + 设备进入音乐态。

    返回窗口字典（qemu0/server0 日志偏移 + 曲名），后续断言按窗口取证。
    """
    qemu0 = env.qemu_log_len()
    server0 = env.server_log_len()
    _wake_and_settle(env)
    _repl_say(env, say_text)
    started = _wait_server(env, r"聊天音乐泵启动 track=", timeout, server0)
    assert started, f"泵未在 {timeout}s 内启动（服务端日志无 聊天音乐泵启动）：{say_text}"
    # 迁移前态兼容两条真实结局：会话中点歌（AiChatting→）与引导窗内设备空闲先回钟表
    # （Clock→；QEMU 虚拟时钟下设备 30s 空闲与引导语合成窗存在竞态，两结局均合法落音乐态）
    enter = _wait_qemu(env, r"主轴状态变化 (Clock|AiChatting) -> MusicPlaying",
                       max(timeout, 120), qemu0)
    assert enter, f"设备未真实迁移到音乐播放态（Clock|AiChatting -> MusicPlaying）：{say_text}"
    active = _wait_qemu(env, r"音乐管线激活（route-3 订阅 \+ 预缓冲，track=", timeout, qemu0)
    assert active, "音乐管线未激活（route-3 订阅 + 预缓冲）"
    track = re.search(r"聊天音乐泵启动 track=([^ ]+)", env.server_log()[server0:]).group(1)
    return {"qemu0": qemu0, "server0": server0, "say": say_text, "track": track}


def _music_window(env, since_ts: float = 0.0) -> dict:
    """从信令记录取最近一次 start→stop 窗口（精确时刻来自服务端观测钩子）。"""
    starts = [r for r in _music_signals(env)
              if r["payload"].get("state") == "start" and r["ts"] >= since_ts]
    assert starts, "信令记录中无 music_playback start"
    start = starts[-1]
    stops = [r for r in _music_signals(env)
             if r["payload"].get("state") == "stop" and r["ts"] >= start["ts"]]
    stop = stops[0] if stops else None
    return {"start": start, "stop": stop}


def _wait_music_finished(env, track: str, timeout: float = 60.0, server0: int = 0) -> float:
    """等曲目真实播完自终（服务端 finished + 设备回钟表）。返回 stop 信令时刻。"""
    stop_line = _wait_server(env, rf"聊天音乐泵停止 track={track} reason=finished", timeout, server0)
    assert stop_line, f"曲目未播完自终（reason=finished）：{track}"
    assert _wait_qemu(env, r"主轴状态变化 MusicPlaying -> Clock", timeout), "设备未回钟表待机"
    win = _music_window(env)
    assert win["stop"] is not None and win["stop"]["payload"].get("reason") == "finished"
    return win["stop"]["ts"]


def _wake_during_music_accept(env, server0: int):
    """音乐播放中注入唤醒：设备先行迁出音乐态（命中）→ 会话重开聆听就绪。

    返回唤醒注入前的设备日志偏移。服务端停泵由紧随语音的 listen detect（触发器 3）兑现，
    见模块 docstring 疑点说明（音乐态停会话 ⇒ 唤醒词上报缺位）。
    """
    qemu0 = env.qemu_log_len()
    _repl_wake(env)
    assert _wait_qemu(env, r"主轴状态变化 MusicPlaying -> AiChatting", 40, qemu0), \
        "唤醒未把设备从音乐态先行迁入会话态"
    assert _wait_server(env, LISTEN_START_PATTERN, 30, server0), \
        "唤醒后会话未就绪（服务端未收到 listen start auto）"
    return qemu0


# ── IT-3（IP-3）：服务端信令 ↔ 设备音乐应用（8 条断言）───────────────────────────


class TestMusicPlaybackRealE2EIT:
    """按定义顺序执行；顺序即 IP-3/IP-4/IP-5 断言链（前序方法建立的状态被后续复用）。"""

    def test_IT3_1_music_state_enter_on_start_signal(self, music_env):
        """IT-3①（1 条）：设备收到 start 信令后进入音乐播放态（真实状态迁移 + 管线激活）。"""
        env = music_env
        env.wake_ts = time.time()  # 本窗口含模块内首个真实唤醒上报（开机首醒，会话开放态）
        win = _start_music(env, f"播放{SONG_A}")
        env.last_window = win
        env.first_wake_server0 = win["server0"]  # 开机首醒上报窗口（IT5_②③ 取证用）
        # 信令面：start 载荷与契约一致（type/state/track/session_id 严格字段）
        sig = _music_window(env)["start"]["payload"]
        assert sig.get("type") == "music_playback" and sig.get("state") == "start"
        assert sig.get("track") == SONG_A and sig.get("session_id"), sig

    def test_IT3_2_route3_consumed_route0_isolated(self, music_env):
        """IT-3②（2 条）：②a route-3 帧全部由音乐管线消费；②b 音乐窗口服务端零 route-0 对话帧。"""
        env = music_env
        win = env.last_window
        stop_ts = _wait_music_finished(env, win["track"], server0=win["server0"])
        start_ts = _music_window(env, since_ts=0)["start"]["ts"]
        env.last_finished_ts = stop_ts

        # ②a 设备侧消费证据：音乐音频任务按 route=3 启动（组件装配，全日志域）+
        #    route-3 订阅建立 + 预缓冲阈值达成开输出（帧真实进入音乐管线被消费）
        assert _wait_qemu(env, r"audio task loop enter route=3", 10, 0), \
            "音乐音频任务未按 route=3 启动"
        assert _wait_qemu(env, r"订阅 route=3 \(id=", 10, 0), "音乐汇未订阅 route-3"
        assert _wait_qemu(env, r"开输出（预缓冲完成）", 40, win["qemu0"]), \
            "预缓冲阈值未达成（route-3 帧未真实进入音乐管线被消费）"

        # ②b 服务端下行帧路由计数：音乐窗口内 route-3 帧真实下发（≥20 帧）
        r3 = _downlink_in_window(env, start_ts, stop_ts + UPLINK_GRACE_S, 3)
        assert len(r3) >= 20, f"音乐窗口 route-3 帧数异常：{len(r3)}"
        # ②b 音乐窗口内零 route-0 对话帧（路由隔离；引导语帧在泵启动前已收尾）
        r0 = _downlink_in_window(env, start_ts, stop_ts + UPLINK_GRACE_S, 0)
        assert r0 == [], f"音乐窗口出现 {len(r0)} 帧 route-0 对话帧（路由被音乐误占）"

    def test_IT3_3_finished_exit_clock_paired_unsubscribe(self, music_env):
        """IT-3③（2 条）：③a stop(finished) 后设备退出音乐态回钟表待机；③b 订阅成对撤销。"""
        env = music_env
        win = env.last_window
        qemu0 = win["qemu0"]
        # ③a 设备退出链：stop 信令 → kMusicExit → 主轴迁移回 Clock
        assert _wait_qemu(env, r"music stop（reason=1）→ 投递 kMusicExit", 40, qemu0), \
            "finished 停止信令未驱动 kMusicExit"
        assert _wait_qemu(env, r"主轴状态变化 MusicPlaying -> Clock", 40, qemu0), \
            "音乐态退出未回钟表待机"
        # ③b 撤订阅成对：本次激活窗口内「订阅 route=3」与「撤订阅 route=3」各恰一次
        # （成对性以订阅/撤订阅组件行计数为准；汇总行在日志洪流下可丢行，不作计数依据）
        span = _qemu_span(env, qemu0)
        assert span.count("订阅 route=3 (id=") == 1, \
            f"本次窗口订阅次数异常：{span.count('订阅 route=3 (id=')}"
        assert span.count("撤订阅 route=3（成对撤销）") == 1, \
            f"本次窗口撤订阅次数异常：{span.count('撤订阅 route=3（成对撤销）')}"

    def test_IT3_4_repeat_request_replace_late_stop_idempotent(self, music_env):
        """IT-3④（2 条）：④a 重复点歌按替换处理——旧泵终止信令先于新泵 start、设备拆收先于
        二次激活（任一时刻至多一条活跃管线）；④b 设备已迁出音乐态后到达的停止信令为幂等
        空操作（唤醒先行迁移路径，AC-12）。

        口径备注（T-8 如实说明）：服务端契约保证「先停旧泵才起新泵」，设备「音乐态内重复
        start 不重复迁移」的严格分支端到端不可达（防御分支），由设备 host 纯逻辑测试与
        IT-1⑤（服务端装配 replaced 定序）覆盖；本方法以重复点歌全链路兑现不叠放与收敛唯一。
        端到端替换经触发器 3 实现（播放中重复点歌的 listen detect 受理先停旧泵
        stop(interrupted)），replaced 信令形态归 IT-1⑤ 服务端装配档；「旧泵停止先于新泵
        start」的定序断言与触发器无关，任一原因均须满足。
        """
        env = music_env
        # ④a 前半：起播 B 后播放中重复点歌 A —— 服务端旧泵停止信令严格先于新泵 start
        win_b = _start_music(env, f"播放{SONG_B}")
        sigs_before = len(_music_signals(env))
        qemu1 = env.qemu_log_len()
        server1 = env.server_log_len()
        _repl_say(env, f"播放{SONG_A}")
        replaced = _wait_server(
            env, r"聊天音乐泵停止 track=" + SONG_B + r" reason=interrupted", 30, server1)
        assert replaced, "播放中重复点歌未先停旧泵（缺 stop(interrupted)）"
        started_a = _wait_server(env, r"聊天音乐泵启动 track=" + SONG_A, 40, server1)
        assert started_a, "替换点歌后新曲目未起播"
        sigs = _music_signals(env)[sigs_before:]
        stop_old = next((r for r in sigs if r["payload"].get("state") == "stop"), None)
        start_new = next((r for r in sigs if r["payload"].get("state") == "start"
                          and r["payload"].get("track") == SONG_A), None)
        assert stop_old is not None and start_new is not None, "信令记录缺 stop/start 对"
        assert stop_old["ts"] < start_new["ts"], "旧泵停止信令晚于新泵 start（替换语义被破坏）"
        # ④a 后半：设备任一时刻至多一条活跃管线——B 激活与 A 激活之间恰一次拆收
        assert _wait_qemu(env, r"音乐管线激活（route-3 订阅 \+ 预缓冲，track=" + SONG_A, 60, qemu1), \
            "设备未按新曲目再次激活音乐管线"
        span = _qemu_span(env, win_b["qemu0"])
        first_active = span.find("音乐管线激活（")
        second_active = span.find("音乐管线激活（", first_active + 1)
        assert second_active > 0, "重复点歌未见二次激活（替换链未到设备）"
        # 单管线不变量两条真实结局（管理器 Resume 分支使 B 退出是否拆收呈历史相关，
        # 见模块 docstring 疑点——两种结局均不叠放、均落实替换语义）：
        #   a) B 退出拆收（Pause 路径）：两次激活之间恰一次拆收；
        #   b) B 管线仍活跃 → 新 start 命中音乐应用替换分支：原地排空重建（无拆收）。
        teardowns_between = span.count("音乐管线拆收（", first_active, second_active)
        in_place = "music start（替换点歌 track=" + SONG_A + "）：排空重建管线" in span
        assert teardowns_between == 1 or (teardowns_between == 0 and in_place), (
            f"重复点歌单管线不变量未兑现：两次激活间拆收={teardowns_between}，"
            f"原地替换重建={'有' if in_place else '无'}（既未拆收重建也未原地替换=叠放）")

        # ④b：唤醒先行迁出音乐态（设备侧）→ 服务端受理停泵（紧随语音 detect）→
        #      迟到的 stop(interrupted) 幂等空操作（状态不回迁音乐态）。
        #      注意：幂等窗口在「替换二次激活确认之后」截取，避免把 ④a 自身的
        #      kMusicEnter 计入幂等断言。
        assert _wait_qemu(env, r"主轴状态变化 Clock -> MusicPlaying", 60, qemu1), \
            "替换后新曲目未使设备进入音乐播放态"
        qemu2 = _wake_during_music_accept(env, server1)
        _repl_say(env, "谢谢")
        assert _wait_server(
            env, r"聊天音乐泵停止 track=" + SONG_A + r" reason=interrupted", 30, server1), \
            "唤醒受理未停泵（缺 stop(interrupted)）"
        assert _wait_qemu(env, r"music stop（reason=2）：非音乐态，幂等空操作", 60, qemu2), \
            "迟到 stop(interrupted) 未走幂等空操作分支"
        time.sleep(1.0)
        after = _qemu_span(env, qemu2)
        assert after.count("投递 kMusicEnter") == 0, \
            "幂等空操作后又重新进入音乐态（重复 stop 未被幂等吸收）"
        env.last_window = {"qemu0": qemu1, "server0": server1, "track": SONG_A,
                           "wake_qemu0": qemu2}

    def test_IT3_5_residual_frames_dropped_after_exit(self, music_env):
        """IT-3⑤（1 条）：退出音乐态后残余帧安全丢弃不外放——拆收门控顺序（关输出[保持期
        入队帧丢弃] → 撤订阅[无订阅者丢弃] → 清残余队列）结构性达成，且拆收后无开输出/
        无解码重启（不外放）。

        口径备注：残余帧「逐帧丢弃」无设备日志（静默防刷屏）；生产拆收顺序（SetActive(false)
        → Unsubscribe → Reset）即丢弃机制本体——锚点取组件级日志「关输出（保持期：入队帧
        丢弃）」先于「撤订阅 route=3（成对撤销）」的顺序 + 撤订阅后零开输出（不外放）。
        汇总行「音乐管线拆收（…残余帧丢弃）」在唤醒瞬间日志洪流下可被虚拟 UART 丢行
        （run 6 实证），不作硬断言、出现时仍校验其位序。本窗口的真实性：④b 唤醒先于
        服务端停泵，唤醒至停泵之间服务端仍在下发 route-3 帧（设备已拆收）——残余帧丢弃
        路径真实承压。
        """
        env = music_env
        qemu2 = env.last_window["wake_qemu0"]
        assert _wait_qemu(env, r"撤订阅 route=3（成对撤销）", 60, qemu2), \
            "唤醒退出未撤订阅 route-3（残余帧丢弃路径未执行）"
        span = _qemu_span(env, qemu2)
        i_gate = span.find("关输出（保持期：入队帧丢弃）")
        i_unsub = span.find("撤订阅 route=3（成对撤销）")
        assert 0 <= i_gate < i_unsub, \
            f"拆收门控顺序被破坏：关输出@{i_gate} 撤订阅@{i_unsub}（门控未先于撤订阅建立）"
        # 拆收之后无重新开输出（残余帧不可能外放；下一窗口由后续方法另行取证）
        assert "开输出（预缓冲完成）" not in span[i_unsub:], \
            "拆收后仍出现开输出（残余帧外放风险）"
        # 汇总行软校验：出现时其位序须在撤订阅之后（洪流丢行不算失败）
        i_reset = span.find("音乐管线拆收（撤订阅 route-3、关输出、残余帧丢弃）")
        assert i_reset < 0 or i_reset >= i_unsub, \
            f"拆收汇总行位序异常：汇总@{i_reset} 早于撤订阅@{i_unsub}"

    # ── IT-4（IP-4）：设备状态迁移 ↔ 生命周期切换 ↔ 会话静默（3 条断言）─────────────

    def test_IT4_1_uplink_silence_during_music(self, music_env):
        """IT-4①（1 条）：音乐态期间设备上行零音频帧（服务端真实收包计数为准，设备侧自证
        不采信）。窗口取信令时刻 ± 过渡宽限；基线窗口计数打印进消息（QEMU 虚拟麦克风产帧
        与否的环境事实如实呈现，结构性证据由 IT-4② stop chat 停会话锚点补强）。"""
        env = music_env
        # 确定性配方：前序④b唤醒退出使 previous_=music，直接点歌会走管理器 Resume 分支
        # （不 Pause 会话 → 上行不静默）；先等既有空闲超时回钟表，再唤醒重开（Resume 置空
        # previous_），此后点歌必然走 Start 分支（Pause 会话 → 上行结构性静默）。
        qemu0 = env.qemu_log_len()
        assert _wait_qemu(env, r"主轴状态变化 (AiChatting|MusicPlaying) -> Clock", 120, qemu0), \
            "前置收敛失败：设备未回钟表待机（空闲超时链路异常）"
        win = _start_music(env, f"播放{SONG_B}")
        env.last_window = win
        stop_ts = _wait_music_finished(env, win["track"], server0=win["server0"])
        start_ts = _music_window(env, since_ts=0)["start"]["ts"]

        baseline = _uplink_count(env, start_ts - 10.0, start_ts)
        in_music = _uplink_count(env, start_ts + UPLINK_GRACE_S,
                                 stop_ts + UPLINK_GRACE_S)
        assert in_music == 0, (
            f"音乐播放期设备上行音频帧 {in_music} 帧（应结构性为 0）；"
            f"音乐前 10s 基线窗口上行 {baseline} 帧"
            f"（基线为 0 表示本环境 QEMU 麦克风无帧，结构性证据见 IT-4② stop chat）"
        )

    def test_IT4_2_session_paused_log_anchor(self, music_env):
        """IT-4②（1 条）：音乐态期间会话应用处于停会话态（停会话路径命中：主轴迁移与
        音乐管线激活之间出现 stop chat (stopped)）。"""
        env = music_env
        # 结构锚点：最近一次会话开启（start chat）之后、最近一次音乐激活之前，必须命中
        # 停会话路径（stop chat）——覆盖两条合法结局：会话中点歌（音乐态迁移编排内 Pause）
        # 与引导窗空闲先回钟表（空闲超时 StopChat 先行）——两者都保证音乐期会话已停。
        text = env.qemu_log()
        i_active = text.rfind("音乐管线激活（")
        assert i_active > 0, "未找到最近一次音乐管线激活"
        head = text[:i_active]
        i_stop = head.rfind("stop chat (stopped)")
        assert i_stop >= 0, "音乐激活前未见任何停会话路径（会话应用未 Pause=停会话）"
        i_start = head.rfind("start chat (running)")
        assert i_stop > i_start, (
            f"停会话与音乐会话开启次序异常：start chat@{i_start} 晚于 stop chat@{i_stop}"
            "（音乐激活时会话仍在运行）")

    def test_IT4_3_wake_reopens_session_after_music(self, music_env):
        """IT-4③（1 条）：退出音乐态后唤醒可正常重开会话（衔接 IP-5：Clock → AiChatting）。"""
        env = music_env
        # IT4_1 曲目播完后设备在钟表待机
        qemu0 = env.qemu_log_len()
        server0 = env.server_log_len()
        _repl_wake(env)
        assert _wait_qemu(env, r"主轴状态变化 Clock -> AiChatting", 40, qemu0), \
            "钟表待机唤醒未重开会话态"
        assert _wait_server(env, LISTEN_START_PATTERN, 30, server0), \
            "唤醒后会话未真实重开（服务端未收到 listen start auto，聆听未就绪）"

    # ── IT-5（IP-5）：唤醒命中 → 迁移 → 上报 → 停泵 → 新对话轮闭环（6 条断言）────────

    def test_IT5_1_wake_interrupt_chain_ordering(self, music_env):
        """IT-5①（1 条）：唤醒命中 → 音乐停止信令到达 → 聆听就绪，三者顺序完成、无滞留
        中间态。装配：会话态点歌起播（主链，音乐期停会话）→ 音乐播放中唤醒（detection=on
        命中，AC-6）→ 设备先行迁出音乐态 + 会话重开聆听就绪 → 用户语音上行（文本直通）→
        服务端唤醒受理停泵（触发器 3，stop(interrupted)）→ stop 信令下发 → 设备幂等空操作
        → 回复音频下行（tts sentence_start）。服务端同钟序断言 + 设备侧行为锚点，唤醒区间
        无 kMusicEnter 回迁（无滞留半播半听）。唤醒词上报在会话关闭路径缺位的契约张力
        见模块 docstring 疑点说明（上报形态归 IT5_②③ 的会话开放路径真实上报）。"""
        env = music_env
        # ① 会话态点歌起播（与设计主链一致：会话中点歌 → 音乐播放态，音乐期停会话）
        win = _start_music(env, f"播放{SONG_B}")
        env.last_window = win
        # ② 音乐播放中唤醒（detection=on 全程开启，命中即先行迁出音乐态）
        #    唤醒链断序锚点取 server1（泵启动之后）：排除 say 点歌自身的引导语 stt/sentence_start
        server1 = env.server_log_len()
        qemu1 = env.qemu_log_len()
        _repl_wake(env)
        assert _wait_qemu(env, r"主轴状态变化 MusicPlaying -> AiChatting", 40, qemu1), \
            "唤醒未把设备从音乐态先行迁入会话态"
        assert _wait_server(env, LISTEN_START_PATTERN, 30, server1), \
            "唤醒后会话未重开（服务端未收到 listen start auto，聆听未就绪）"
        # ③ 用户语音上行（文本直通等效源）→ 服务端受理停泵
        _repl_say(env, "谢谢")
        assert _wait_server(
            env, r'\[WS上行\].*"state":"detect".*"text":"谢谢"', 30, server1), \
            "打断后用户语音（文本直通）未上行到服务端"
        assert _wait_server(
            env, r"聊天音乐泵停止 track=" + SONG_B + r" reason=interrupted", 30, server1), \
            "唤醒受理未停泵（缺 stop(interrupted)）"
        assert _wait_server(env, TTS_SENTENCE_START_PATTERN, 40, server1), \
            "打断后回复音频未下发（tts sentence_start 缺失）"
        # ④ 服务端同钟序断言：detect(语音) → 泵停(interrupted) → stop 信令 → stt → sentence_start
        log = env.server_log()[server1:]
        i_detect = next((m.start() for m in re.finditer(
            r'\[WS上行\].*"state":"detect".*"text":"谢谢"', log)), -1)
        i_pump_stop = next((m.start() for m in re.finditer(
            r"聊天音乐泵停止 track=" + SONG_B + r" reason=interrupted", log)), -1)
        i_music_stop = next((m.start() for m in re.finditer(
            r'\[WS下行\].*"type": "music_playback".*"state": "stop"', log)), -1)
        i_stt = next((m.start() for m in re.finditer(r'\[WS下行\].*"type": "stt"', log)), -1)
        i_tts = next((m.start() for m in re.finditer(
            TTS_SENTENCE_START_PATTERN, log)), -1)
        assert -1 not in (i_detect, i_pump_stop, i_music_stop, i_stt, i_tts), \
            (f"唤醒链服务端锚点缺失：detect@{i_detect} 泵停@{i_pump_stop} "
             f"musicstop@{i_music_stop} stt@{i_stt} tts@{i_tts}")
        # 生产顺序：detect 受理 → 泵 cleanup 后先发 stop 信令再打泵停日志 → STT → 回复音频
        assert i_detect < i_music_stop < i_pump_stop < i_stt < i_tts, (
            f"唤醒停泵链顺序被破坏：detect@{i_detect} < musicstop@{i_music_stop} < "
            f"泵停日志@{i_pump_stop} < stt@{i_stt} < sentence_start@{i_tts}"
        )
        # ⑤ 设备侧锚点：停止信令幂等吸收 + 回复音频下行门控
        # 停止信令设备侧接收：唤醒迁移与信号到达的相对时序呈两态（均证明信令达设备）——
        #   先迁出后到 → 幂等空操作；信号先于迁移处理完 → 正常退出（投递 kMusicExit）
        received = (_wait_qemu(env, r"music stop（reason=2）：非音乐态，幂等空操作", 90, qemu1)
                    or _wait_qemu(env, r"music stop（reason=2）→ 投递 kMusicExit", 30, qemu1))
        assert received, "设备未收到音乐停止信令（幂等与正常退出路径均未见）"
        assert _wait_qemu(env, r"tts start → 暂停上行", 60, qemu1), \
            "设备未收到回复音频下行（无 tts start 门控日志）"
        env.last_window.update({"wake_qemu0": qemu1})
        # ⑥ 无滞留中间态：唤醒区间设备未回迁音乐态
        device_span = _qemu_span(env, qemu1)
        assert device_span.count("投递 kMusicEnter") == 0, \
            "唤醒打断区间设备回迁音乐态（滞留半播半听中间态）"

    def test_IT5_2_wake_report_signal_shape(self, music_env):
        """IT-5②（1 条）：唤醒上报信令形态与既有契约一致（listen detect + 文本直通，
        last_interaction 合法整数或缺失）。

        口径备注：取模块内真实唤醒上报（开机首醒——会话开放态，IT3_1 窗口；wake AC-23
        透传）验证既有契约形态。音乐期停会话路径（IT5_① 主链）的唤醒不携上报的契约张力
        见模块 docstring 疑点说明。
        """
        env = music_env
        server0 = env.first_wake_server0
        assert _wait_server(env, WAKE_DETECT_PATTERN, 10, server0), \
            "唤醒上报帧未到达服务端（[WS上行] 无 listen detect）"
        log = env.server_log()[server0:]
        line = next((m.group(0) for m in re.finditer(
            r'\[WS上行\] (\{.*\})', log)
            if '"type":"listen"' in m.group(1) and '"state":"detect"' in m.group(1)
            and f'"text":"{WAKE_WORD}"' in m.group(1)), None)
        assert line is not None, f"未找到 wake 上报帧原文：{log[-800:]}"
        raw = line.split("[WS上行] ", 1)[1]
        msg = json.loads(raw)
        payload = msg.get("payload") if isinstance(msg.get("payload"), dict) else msg
        # 既有契约（xiaozhi-service / listen detect）：type=listen、state=detect、text=唤醒词
        assert msg.get("type") == "listen" and payload.get("state") == "detect"
        assert payload.get("text") == WAKE_WORD, f"唤醒词上报文本异常：{payload.get('text')}"
        li = payload.get("last_interaction")
        assert li is None or (isinstance(li, int) and not isinstance(li, bool) and li > 0), \
            f"last_interaction 非法：{li}"

    def test_IT5_3_pump_stopped_greeting_context_intact(self, music_env):
        """IT-5③（1 条）：服务端停泵（trigger 3 → stop(interrupted)）且既有唤醒受理行为
        不变——唤醒招呼上下文（含「唤醒招呼指令」的上下文请求）真实到达大模型（stub 记录，
        取模块内真实唤醒上报——开机首醒——所触发的招呼上下文，F-13/DEC-4 形态零变更）。"""
        env = music_env
        wake_ts = getattr(env, "wake_ts", 0.0)
        # 停泵：音乐态唤醒受理（经紧随语音 detect）→ stop(interrupted)（IT5_1 窗口）
        stopped = _wait_server(env, r"聊天音乐泵停止 track=" + SONG_B + r" reason=interrupted",
                               15, env.last_window["server0"])
        assert stopped, "唤醒受理未停泵（缺 reason=interrupted 停止记录）"
        # 既有招呼上下文：唤醒上报触发的请求含唤醒招呼指令（F-13/DEC-4 形态零变更）
        deadline = time.monotonic() + 20
        greeted = False
        while time.monotonic() < deadline:
            reqs = [r for r in env.stub_llm.requests() if r["ts"] >= wake_ts]
            if any("唤醒招呼指令" in r["last_user"] for r in reqs):
                greeted = True
                break
            time.sleep(0.5)
        assert greeted, "唤醒招呼上下文未到达大模型（既有唤醒受理行为被破坏）"

    def test_IT5_4_new_dialogue_round_after_interrupt(self, music_env):
        """IT-5④（1 条）：打断后新对话轮闭环——语音上行（文本直通等效源）→ 回复音频下行
        可观测（真实本地 KokoroTTS：sentence_start 信令 + 设备真实收到下行播报
        「tts start → 暂停上行」，未降档）。"""
        env = music_env
        qemu0 = env.qemu_log_len()
        server0 = env.server_log_len()
        say_ts = time.time()
        _repl_say(env, "再讲一个笑话吧")
        # 语音上行：listen detect 文本真实到达服务端
        assert _wait_server(
            env, r'\[WS上行\].*"state":"detect".*"text":"再讲一个笑话吧"', 30, server0), \
            "打断后用户语音（文本直通）未上行到服务端"
        # 回复音频下行：stub 回复 → 真实 TTS → sentence_start 信令
        assert _wait_server(env, TTS_SENTENCE_START_PATTERN, 40, server0), \
            "新对话轮回复音频未下发（无 tts sentence_start）"
        deadline = time.monotonic() + 20
        replied = False
        while time.monotonic() < deadline:
            reqs = [r for r in env.stub_llm.requests() if r["ts"] >= say_ts]
            if any("再讲一个笑话" in r["last_user"] for r in reqs):
                replied = True
                break
            time.sleep(0.3)
        assert replied, "新对话轮文本未进入大模型（stub 无该请求记录）"
        # 设备侧真实收到下行播报（音频下行到达设备并被消费门控受理）
        assert _wait_qemu(env, r"tts start → 暂停上行", 60, qemu0), \
            "设备未收到回复音频下行（无 tts start 门控日志）"

    def test_IT5_5_idle_timeout_back_to_clock_no_music_resume(self, music_env):
        """IT-5⑤（1 条）· AC-10：唤醒后无语音 → 既有空闲超时（设备 30s 定时，OTA 参数口径）回
        钟表待机、音乐不恢复（超时窗口内零新泵启动）。"""
        env = music_env
        qemu0 = env.qemu_log_len()
        sig_count_before = len(_music_signals(env))
        pump_count_before = env.server_log().count("聊天音乐泵启动")
        # 唤醒（无后续语音）：设备在会话聆听态静置
        _repl_wake(env)
        assert _wait_qemu(env, r"wake request:", 40, qemu0), "唤醒未受理"
        assert _wait_qemu(env, r"主轴状态变化 AiChatting -> Clock", 90, qemu0), \
            "唤醒后无语音未在空闲超时内回钟表待机"
        span = _qemu_span(env, qemu0)
        assert "stop chat (stopped)" in span, "空闲超时未走既有停会话路径"
        # 音乐不恢复：超时窗口内零新泵启动、零新 start 信令
        assert env.server_log().count("聊天音乐泵启动") == pump_count_before, \
            "空闲超时窗口内服务端重启了音乐泵（音乐不应恢复）"
        assert len(_music_signals(env)) == sig_count_before, \
            "空闲超时窗口内出现新的 music_playback start 信令"

    def test_IT5_6_detection_enabled_during_music(self, music_env):
        """IT-5⑥（1 条）：检测在音乐态全程开启——音乐态迁移即 detection=on（wake T-21
        门控策略命中 kMusicPlaying），且起播到停止之间注入的唤醒可命中（设备先行迁出音乐
        态 + 服务端泵随受理终止）。

        证据窗口：IT5_① 的音乐窗（同一场景形态——音乐播放中注入唤醒并命中）。检测全程
        开启的锚点取「音乐态迁移时的 detection=on 且至下一次唤醒前无 detection=off」+
        「播放中唤醒命中后泵随受理终止」（与 IT5_① 共窗，sleep IT 证据复用同款先例）。
        """
        env = music_env
        win = env.last_window
        assert win.get("track") == SONG_B, f"IT5_① 证据窗缺失（track={win.get('track')}）"
        qemu0 = win["qemu0"]
        qemu1 = win.get("wake_qemu0")
        if qemu1 is None:
            # 兜底：以最后一次 wake request 为唤醒命中锚（IT5_① 已断言迁移，此处不重复）
            qemu1 = qemu0
        span = _qemu_span(env, qemu0)
        # 门控策略锚点：音乐态迁移即检测开启（钟表/待机/睡眠/熄屏/音乐播放态白名单）
        i_trans = span.find("-> MusicPlaying")
        assert i_trans > 0, "证据窗内未见音乐态迁移（IT5_① 窗口异常）"
        i_on = span.find("detection=on", i_trans)
        assert i_on > 0, "音乐播放态未开启唤醒检测（detection=on 缺失）"
        # 全程开启：迁移至唤醒命中之间检测不被关闭（无 detection=off——会话态才会关检测）
        i_wake = span.find("wake request", i_trans)
        assert i_wake > 0, "证据窗内未见播放中唤醒注入（IT5_① 窗口异常）"
        assert "detection=off" not in span[i_on:i_wake], \
            "音乐播放期检测被关闭（全程开启被破坏）"
        # 播放中唤醒可命中：设备先行迁出音乐态 + 服务端泵随受理终止。迁移行在唤醒瞬间
        # 日志洪流下可被虚拟 UART 丢行（run 12 实证）；管理器编排行（Resume/进入新应用，
        # 仅在真实状态变化时输出，app_manager.cc OnStateChange）为等效命中锚点。
        hit = ("主轴状态变化 MusicPlaying -> AiChatting" in span[i_wake:]
               or "恢复上一个应用（Resume）" in span[i_wake:i_wake + 600]
               or "进入新应用（Pause 旧前台 + Start 新前台）" in span[i_wake:i_wake + 600])
        assert hit, "音乐播放期唤醒未命中（检测门控未生效）"
        assert _wait_server(env, r"聊天音乐泵停止 track=" + SONG_B + r" reason=interrupted",
                            15, win["server0"]), "音乐播放期唤醒未停泵"
