import json
import time
import asyncio
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from core.connection import ConnectionHandler
from core.utils import textUtils
from core.utils import echo_window
from core.utils.util import audio_to_data
from core.providers.tts.dto.dto import SentenceType
from core.utils.audioRateController import AudioRateController

TAG = __name__
# 音频帧时长（毫秒）
AUDIO_FRAME_DURATION = 60
# 预缓冲包数量，直接发送以减少延迟
PRE_BUFFER_COUNT = 5

# 下行语音帧类型：0=OPUS 音频，1=JSON（与设备端 audio_route.cc 约定一致）
AUDIO_FRAME_TYPE_OPUS = 0x00


def build_audio_frame(opus_packet: bytes, route_id: int = 0) -> bytes:
    """构造带路由标识的下行语音帧（specs/transport REQ-14 / REQ-16）。

    帧布局（v3，与设备端 `components/framework/message/audio_route.cc` 成对演进）：
        type(1)=0(OPUS) | route_id(1) | payload_size(2, 大端) | payload(N)

    route_id=0 为默认路由（等价既有裸流消费者）；其余取值由使用方约定，本函数只负责
    字节布局，不内置任何业务语义。纯函数：便于单测断言字节布局（AC-20①）。
    """
    if not 0 <= route_id <= 255:
        raise ValueError(f"route_id 须在 0~255，收到 {route_id}")
    if not isinstance(opus_packet, (bytes, bytearray)):
        raise TypeError(f"opus_packet 须为 bytes，收到 {type(opus_packet).__name__}")
    payload = bytes(opus_packet)
    if len(payload) > 0xFFFF:
        raise ValueError(f"payload 超长（{len(payload)} > 65535）")
    header = bytes([AUDIO_FRAME_TYPE_OPUS, route_id]) + len(payload).to_bytes(2, "big")
    return header + payload


async def sendAudioMessage(conn: "ConnectionHandler", sentenceType, audios, text, sentence_id=None):
    # 跳过旧句子残留音频
    if sentence_id is not None and sentence_id != conn.sentence_id:
        return

    if conn.tts.tts_audio_first_sentence:
        conn.logger.bind(tag=TAG).info(f"发送第一段语音: {text}")
        conn.tts.tts_audio_first_sentence = False
        # 诊断埋点：端到端分段耗时汇总（debug 级）。起点=VAD 判定说完（无则取判停提交），
        # 逐段差值即各环节耗时：判停等待+解码识别 → 提交LLM → LLM首字 → TTS合成首包 → 下发。
        marks = getattr(conn, "_diag_marks", None)
        if marks:
            now = time.monotonic()
            start_t = marks.get("vad_stop") or marks.get("voice_stop")
            if start_t:
                seg = []
                prev = start_t
                for key, label in (
                    ("asr_done", "ASR完成"),
                    ("llm_submit", "提交LLM"),
                    ("llm_first_token", "LLM首字"),
                    ("tts_first_audio", "TTS首包"),
                ):
                    t = marks.get(key)
                    if t is None:
                        continue
                    seg.append(f"{label}+{(t - prev) * 1000:.0f}ms")
                    prev = t
                seg.append(f"合计={int((now - start_t) * 1000)}ms")
                conn.logger.bind(tag=TAG).debug(
                    "[耗时诊断][端到端] 说完→下发首包音频: " + " → ".join(seg)
                )
        conn._diag_marks = {}  # 清空锚点，避免跨轮残留

    if sentenceType == SentenceType.FIRST:
        # 同一句子的后续消息加入流控队列，其他情况立即发送
        if (
            hasattr(conn, "audio_rate_controller")
            and conn.audio_rate_controller
            and getattr(conn, "audio_flow_control", {}).get("sentence_id")
            == conn.sentence_id
        ):
            conn.audio_rate_controller.add_message(
                lambda: send_tts_message(conn, "sentence_start", text)
            )
        else:
            # 新句子或流控器未初始化，立即发送
            await send_tts_message(conn, "sentence_start", text)

    await sendAudio(conn, audios)
    # 发送句子开始消息
    if sentenceType is not SentenceType.MIDDLE:
        conn.logger.bind(tag=TAG).info(f"发送音频消息: {sentenceType}, {text}")

    # 发送结束消息（如果是最后一个文本）
    # 通话需要维持speaking状态
    if not conn.calling and sentenceType == SentenceType.LAST:
        await send_tts_message(conn, "stop", None)
        if conn.pending_byebye:
            # REQ-12：byebye 收尾只让设备转待命，不关闭常驻连接
            await conn.finish_byebye()


def resolve_tail_wait_ms(config, frame_duration_ms):
    """计算 tts stop 前的尾部等待时长（毫秒）。

    前 PRE_BUFFER_COUNT 个包绕过流控队列直接下发，queue_empty_event 只覆盖队列内的
    包，故 stop 前需额外等它们在设备端播完，否则会提前关播放通路截断尾音。
    默认（未配置 / 负值）沿用既有「预缓冲包 + 2 个抖动包」算法，行为零变更；
    配置非负整数后可由部署方按设备缓冲情况收紧收尾延迟。
    """
    config = config or {}
    configured = config.get("tts_audio_tail_wait_ms", -1)
    try:
        value = int(configured)
    except (TypeError, ValueError):
        value = -1
    if value < 0:
        return (PRE_BUFFER_COUNT + 2) * frame_duration_ms
    return value


async def _wait_for_audio_completion(conn: "ConnectionHandler"):
    """
    等待音频队列清空并等待预缓冲包播放完成

    Args:
        conn: 连接对象
    """
    if hasattr(conn, "audio_rate_controller") and conn.audio_rate_controller:
        rate_controller = conn.audio_rate_controller
        conn.logger.bind(tag=TAG).debug(
            f"等待音频发送完成，队列中还有 {len(rate_controller.queue)} 个包"
        )
        await rate_controller.queue_empty_event.wait()

        # 等待预缓冲包播放完成（等待时长可配置，默认口径与旧版一致）
        frame_duration_ms = rate_controller.frame_duration
        tail_wait_ms = resolve_tail_wait_ms(conn.config, frame_duration_ms)
        await asyncio.sleep(tail_wait_ms / 1000.0)

        conn.logger.bind(tag=TAG).debug("音频发送完成")


async def _send_to_mqtt_gateway(
    conn: "ConnectionHandler", opus_packet, timestamp, sequence
):
    """
    发送带16字节头部的opus数据包给mqtt_gateway
    Args:
        conn: 连接对象
        opus_packet: opus数据包
        timestamp: 时间戳
        sequence: 序列号
    """
    # 为opus数据包添加16字节头部
    header = bytearray(16)
    header[0] = 1  # type
    header[2:4] = len(opus_packet).to_bytes(2, "big")  # payload length
    header[4:8] = sequence.to_bytes(4, "big")  # sequence
    header[8:12] = timestamp.to_bytes(4, "big")  # 时间戳
    header[12:16] = len(opus_packet).to_bytes(4, "big")  # opus长度

    # 发送包含头部的完整数据包
    complete_packet = bytes(header) + opus_packet
    await conn.websocket.send(complete_packet)


async def sendAudio(
    conn: "ConnectionHandler", audios, frame_duration=AUDIO_FRAME_DURATION
):
    """
    发送音频包，使用 AudioRateController 进行精确的流量控制

    Args:
        conn: 连接对象
        audios: 单个opus包(bytes) 或 opus包列表
        frame_duration: 帧时长（毫秒），默认使用全局常量AUDIO_FRAME_DURATION
    """
    if audios is None or len(audios) == 0:
        return

    send_delay = conn.config.get("tts_audio_send_delay", -1) / 1000.0
    is_single_packet = isinstance(audios, bytes)

    # 初始化或获取 RateController
    rate_controller, flow_control = _get_or_create_rate_controller(
        conn, frame_duration, is_single_packet
    )

    # 统一转换为列表处理
    audio_list = [audios] if is_single_packet else audios

    # 发送音频包
    await _send_audio_with_rate_control(
        conn, audio_list, rate_controller, flow_control, send_delay
    )


def _get_or_create_rate_controller(
    conn: "ConnectionHandler", frame_duration, is_single_packet
):
    """
    获取或创建 RateController 和 flow_control

    Args:
        conn: 连接对象
        frame_duration: 帧时长
        is_single_packet: 是否单包模式（True: TTS流式单包, False: 批量包）

    Returns:
        (rate_controller, flow_control)
    """
    # 检查是否需要重置控制器
    need_reset = False

    if not hasattr(conn, "audio_rate_controller"):
        # 控制器不存在，需要创建
        need_reset = True
    else:
        rate_controller = conn.audio_rate_controller

        # 后台发送任务已停止, 则需要重置
        if (
            not rate_controller.pending_send_task
            or rate_controller.pending_send_task.done()
        ):
            need_reset = True
        # 当sentence_id 变化，需要重置
        elif (
            getattr(conn, "audio_flow_control", {}).get("sentence_id")
            != conn.sentence_id
        ):
            need_reset = True

    if need_reset:
        # 创建或获取 rate_controller
        if not hasattr(conn, "audio_rate_controller"):
            conn.audio_rate_controller = AudioRateController(frame_duration)
        else:
            conn.audio_rate_controller.reset()

        # 初始化 flow_control
        conn.audio_flow_control = {
            "packet_count": 0,
            "sequence": 0,
            "sentence_id": conn.sentence_id,
        }

        # 启动后台发送循环
        _start_background_sender(
            conn, conn.audio_rate_controller, conn.audio_flow_control
        )

    return conn.audio_rate_controller, conn.audio_flow_control


def _start_background_sender(conn: "ConnectionHandler", rate_controller, flow_control):
    """
    启动后台发送循环任务

    Args:
        conn: 连接对象
        rate_controller: 速率控制器
        flow_control: 流控状态
    """

    async def send_callback(packet):
        # 检查是否应该中止
        if conn.client_abort:
            raise asyncio.CancelledError("客户端已中止")

        conn.last_activity_time = time.time() * 1000
        await _do_send_audio(conn, packet, flow_control)

    # 使用 start_sending 启动后台循环
    rate_controller.start_sending(send_callback)


async def _send_audio_with_rate_control(
    conn: "ConnectionHandler", audio_list, rate_controller, flow_control, send_delay
):
    """
    使用 rate_controller 发送音频包

    Args:
        conn: 连接对象
        audio_list: 音频包列表
        rate_controller: 速率控制器
        flow_control: 流控状态
        send_delay: 固定延迟（秒），-1表示使用动态流控
    """
    for packet in audio_list:
        if conn.client_abort:
            return

        conn.last_activity_time = time.time() * 1000

        # 预缓冲：前N个包直接发送
        if flow_control["packet_count"] < PRE_BUFFER_COUNT:
            await _do_send_audio(conn, packet, flow_control)
        elif send_delay > 0:
            # 固定延迟模式
            await asyncio.sleep(send_delay)
            await _do_send_audio(conn, packet, flow_control)
        else:
            # 动态流控模式：仅添加到队列，由后台循环负责发送
            rate_controller.add_audio(packet)


async def _do_send_audio(conn: "ConnectionHandler", opus_packet, flow_control):
    """
    执行实际的音频发送
    """
    packet_index = flow_control.get("packet_count", 0)
    sequence = flow_control.get("sequence", 0)

    if conn.conn_from_mqtt_gateway:
        # 计算时间戳（基于播放位置）
        start_time = time.time()
        timestamp = int(start_time * 1000) % (2**32)
        await _send_to_mqtt_gateway(conn, opus_packet, timestamp, sequence)
    elif getattr(conn, "audio_route_enabled", False):
        # 已协商带路由帧格式（REQ-16）：封装 v3 头发送（route 0 = 默认路由）。
        await conn.websocket.send(build_audio_frame(opus_packet))
    else:
        # 未协商（老设备 / 未升级）：直接发送opus数据包，行为与改造前一致。
        await conn.websocket.send(opus_packet)

    # 真正有音频帧下发 ⇒ 本轮播报进入「已在出声」态，barge-in 自此允许生效
    # （2026-11-27：思考期/合成期不算出声，避免 VAD 误判把整轮回复 abort 掉）。
    conn.client_audio_started = True

    # 更新流控状态
    flow_control["packet_count"] = packet_index + 1
    flow_control["sequence"] = sequence + 1


async def send_tts_message(conn: "ConnectionHandler", state, text=None):
    """发送 TTS 状态消息"""
    if text is None and state == "sentence_start":
        return
    message = {"type": "tts", "state": state, "session_id": conn.session_id}
    if text is not None:
        message["text"] = textUtils.check_emoji(text)

    # TTS播放结束
    if state == "stop":
        # 保存当前的 sentence_id，用于后续判断是否是当前轮次
        current_sentence_id = conn.sentence_id
        # 播放提示音
        tts_notify = conn.config.get("enable_stop_tts_notify", False)
        if tts_notify:
            stop_tts_notify_voice = conn.config.get(
                "stop_tts_notify_voice", "config/assets/tts_notify.mp3"
            )
            audios = await audio_to_data(stop_tts_notify_voice, is_opus=True)
            await sendAudio(conn, audios)
        # 等待所有音频包发送完成
        await _wait_for_audio_completion(conn)

        # 检查是否是当前轮次
        if current_sentence_id != conn.sentence_id:
            return

        # 停止音频发送循环（仅在流控器已初始化时调用）
        if hasattr(conn, "audio_rate_controller") and conn.audio_rate_controller:
            conn.audio_rate_controller.stop_sending()
        conn.clearSpeakStatus()
        # AC-164（20261124_self-echo-loop）：下发 tts stop 记录回声窗起点——
        # 窗内（1200ms，DEC-1）VAD 起音不开新话轮（echo_window.suppress_new_turn，
        # silero.is_vad 消费），治「回声尾被识别成用户语音 → 同句重播」死循环。
        echo_window.mark_tts_stop(conn)

    # 发送消息到客户端（ensure_ascii=False：保留中文原文，设备端日志/显示不再出现 \uXXXX 转义）
    await conn.websocket.send(json.dumps(message, ensure_ascii=False))


async def send_stt_message(conn: "ConnectionHandler", text):
    """发送 STT 状态消息"""
    end_prompt_str = conn.config.get("end_prompt", {}).get("prompt")
    if end_prompt_str and end_prompt_str == text:
        await send_tts_message(conn, "start")
        return

    # 解析JSON格式，提取实际的用户说话内容
    display_text = text
    try:
        # 尝试解析JSON格式
        if text.strip().startswith("{") and text.strip().endswith("}"):
            parsed_data = json.loads(text)
            if isinstance(parsed_data, dict) and "content" in parsed_data:
                # 如果是包含说话人信息的JSON格式，只显示content部分
                display_text = parsed_data["content"]
                # 保存说话人信息到conn对象
                if "speaker" in parsed_data:
                    conn.current_speaker = parsed_data["speaker"]
    except (json.JSONDecodeError, TypeError):
        # 如果不是JSON格式，直接使用原始文本
        display_text = text
    stt_text = textUtils.get_string_no_punctuation_or_emoji(display_text)
    await conn.websocket.send(
        json.dumps({"type": "stt", "text": stt_text, "session_id": conn.session_id}, ensure_ascii=False)
    )
    await send_tts_message(conn, "start")
    # 发送start消息后客户端状态会处于说话中状态，同步服务端状态
    conn.client_is_speaking = True
    # 2026-11-27：此刻 TTS 合成尚未开始、下行音频一帧未发。barge-in 应等「真出声」后才生效，
    # 否则思考期的一帧 VAD 误判就会把整轮回复 abort 掉（见 connection.client_audio_started 注释）。
    conn.client_audio_started = False


async def send_display_message(conn: "ConnectionHandler", text):
    """发送纯显示消息"""
    message = {
        "type": "stt",
        "text": text,
        "session_id": conn.session_id
    }
    await conn.websocket.send(json.dumps(message, ensure_ascii=False))
