import time
import uuid
import asyncio
from typing import Dict, Any, TYPE_CHECKING

if TYPE_CHECKING:
    from core.connection import ConnectionHandler

from core.utils.dialogue import Message
from core.providers.asr.dto.dto import InterfaceType
from core.handle.receiveAudioHandle import startToChat
from core.handle.reportHandle import enqueue_asr_report
from core.handle.sendAudioHandle import send_stt_message, send_tts_message
from core.handle.textMessageHandler import TextMessageHandler
from core.handle.textMessageType import TextMessageType
from core.utils.util import remove_punctuation_and_length
from core.providers.tts.dto.dto import ContentType, TTSMessageDTO, SentenceType
from core.handle.chatMusicPump import REASON_INTERRUPTED
from core.handle.intentHandler import speak_txt
from core.wake_words import WAKE_WORD_TEXTS


TAG = __name__

# 唤醒回应分档——久别阈值（20261129_wake-response-policy / AC-192）：距上次成功交互
# ≥ 该秒数或跨自然日 ⇒ 久别档（大模型招呼）；否则非久别档（实时"我在"、零大模型）。
# 常量承载、可经配置键 wake_long_absence_seconds 覆盖（server-api §1.15）。
WAKE_LONG_ABSENCE_SECONDS = 4 * 3600


def classify_wake_tier(now_ts: int, last_interaction, was_speaking, config=None) -> str:
    """唤醒回应分档判据（F-13 / server-api §1.15 / AC-192）。

    返回 "brief"（非久别档：实时合成"我在"、零大模型）或 "long"（久别档：
    大模型招呼 + 简短指引）。判据优先级：
    ① was_speaking=True ⇒ 强制 brief（播放中被打断优先，即使间隔超阈值，AC-190）；
    ② last_interaction 无效（缺失 / 非整数 / 未来时刻）⇒ brief（按"首次/无记录"）；
    ③ now - last ≥ 阈值（默认 4 小时，可配 wake_long_absence_seconds）⇒ long；
    ④ 跨自然日（服务端本地时区）⇒ long；⑤ 其余 ⇒ brief。
    """
    # ① 播放中被打断：快照强制非久别档（AC-190）
    if was_speaking:
        return "brief"
    # ② 无有效上次交互记录（normalize_last_interaction 已返回 None；此处再做防御）
    last = last_interaction
    if isinstance(last, bool) or not isinstance(last, int) or last <= 0 or last > now_ts:
        return "brief"
    # ③ 间隔阈值（常量承载、可配覆盖，AC-192）
    threshold = WAKE_LONG_ABSENCE_SECONDS
    if config is not None:
        try:
            threshold = int(config.get("wake_long_absence_seconds", threshold))
        except (TypeError, ValueError):
            threshold = WAKE_LONG_ABSENCE_SECONDS
    if now_ts - last >= threshold:
        return "long"
    # ④ 跨自然日（即使间隔不足阈值也判久别，CHK-2）
    last_lt = time.localtime(last)
    now_lt = time.localtime(now_ts)
    if (last_lt.tm_year, last_lt.tm_yday) != (now_lt.tm_year, now_lt.tm_yday):
        return "long"
    return "brief"


def normalize_last_interaction(raw, now: int = None):
    """设备上报的上次成功交互时间校验（F-13/server-api §1.5 / AC-64、AC-66）。

    缺失 / 非整数（bool 亦视为非法）/ 值为未来时刻（晚于服务端当前时刻）⇒ 判为
    「无有效记录」返回 None；不抛异常、不影响既有唤醒链路。不计算间隔（用户 DEC-2），
    原始时间戳原样保留交由大模型自行判断（AC-64「原样进入上下文」）。
    """
    if raw is None or isinstance(raw, bool) or not isinstance(raw, int):
        return None
    if now is None:
        now = int(time.time())
    if raw <= 0 or raw > now:
        return None
    return raw


def _build_wake_greeting(conn: "ConnectionHandler") -> str:
    """构造唤醒招呼指令（F-13 / server-api §1.6/§1.15 久别档）：把设备上报的上次交互
    时间作为上下文交给大模型，由大模型决定招呼语气；不发送唤醒词文本，避免
    checkWakeupWords 抢播预生成 wav。时间戳原样注入、不做间隔换算（DEC-2）；
    心情设备不上报，以「无记录」占位（moecat-home INV-6）。
    20261129_wake-response-policy（AC-193）：本函数仅久别档调用，追加「简短（一两句）」
    指令——久别招呼从简，不再引导长篇抱怨；既有语气约束保留。"""
    last = getattr(conn, "last_interaction", None)
    if last:
        last_desc = f"{last}（Unix 秒级时间戳）"
    else:
        last_desc = "无记录（首次交互或时间异常）"
    now_desc = time.strftime("%Y-%m-%d %H:%M:%S")
    return (
        "上下文：\n"
        f"- 当前时间：{now_desc}（Unix 秒级时间戳：{int(time.time())}）\n"
        f"- 用户上一次与小智成功交互的时间：{last_desc}\n"
        "- 上一次交互时小智的心情：无记录\n"
        "\n"
        "唤醒招呼指令：用户刚刚唤醒了你。请根据「上一次交互时间」自然地打招呼：\n"
        "· 若很久没聊（例如超过数天），可以带一点久别重逢的抱怨或撒娇语气，但保持亲切、不生硬；\n"
        "· 若不久前刚聊过，用平常、轻松的打招呼方式即可；\n"
        "· 若是首次交互或上次时间异常，用热情欢迎的语气。\n"
        "· 本次回应务必简短（一两句）即可，不要长篇大论。\n"
        "不要生硬报出时间，像真人寒暄一样自然；不要重复用户刚说的唤醒词。"
    )


class ListenTextMessageHandler(TextMessageHandler):
    """Listen消息处理器"""

    @property
    def message_type(self) -> TextMessageType:
        return TextMessageType.LISTEN

    async def handle(self, conn: "ConnectionHandler", msg_json: Dict[str, Any]) -> None:
        if "mode" in msg_json:
            conn.client_listen_mode = msg_json["mode"]
            conn.logger.bind(tag=TAG).debug(
                f"客户端拾音模式：{conn.client_listen_mode}"
            )
        if msg_json["state"] == "start":
            # 设备从播放模式切回录音模式：仅复位设备侧判停状态（20261123_interrupt-audio-continuity
            # AC-158：listen start 语义修订为聆听状态声明，不清 asr_audio——打断期间已上行
            # 的用户语音保留并参与随后的 ASR 提交，过期静音由预卷机制滚动淘汰）。
            conn.reset_vad_judge_states()
        elif msg_json["state"] == "stop":
            # 收到stop但asr未初始化，跳过处理
            if conn.asr is None:
                return

            conn.client_voice_stop = True
            if conn.asr.interface_type == InterfaceType.STREAM:
                # 流式模式下，发送结束请求
                asyncio.create_task(conn.asr._send_stop_request())
            else:
                # 非流式模式：直接触发ASR识别
                if len(conn.asr_audio) > 0:
                    asr_audio_task = conn.asr_audio.copy()
                    conn.reset_audio_states()

                    if len(asr_audio_task) > 0:
                        await conn.asr.handle_voice_stop(conn, asr_audio_task)
        elif msg_json["state"] == "detect":
            conn.client_have_voice = False
            conn.reset_audio_states()
            # 聊天态音乐泵停泵联动（music-playback server-api C-2 触发器 3 / AC-69）：
            # 唤醒受理（listen detect）即终止活跃聊天音乐泵，音乐随唤醒终止后招呼与聆听
            # 链路正常进行。无活跃泵 / 泵已停止时为空操作（幂等）；失败只记日志不阻断
            # 既有唤醒受理链路（既有招呼上下文行为零变更）。
            pump = getattr(conn, "chat_music_pump", None)
            if pump is not None:
                try:
                    await pump.stop(REASON_INTERRUPTED)
                except Exception as pump_err:
                    conn.logger.bind(tag=TAG).warning(f"唤醒受理停止聊天音乐泵失败: {pump_err}")
                conn.chat_music_pump = None
            if "text" in msg_json:
                # REQ-14：用户说话/唤醒 = 重新交互，刷新时间戳并解除 byebye 收尾态
                conn.mark_user_interaction()
                # 记录设备上报的上次成功交互时间（F-12/F-13：仅作本次会话招呼上下文，不落库）；
                # 缺失 / 非整数 / 未来时刻 ⇒ 无有效记录（None，AC-66），既有唤醒链路不中断。
                conn.last_interaction = normalize_last_interaction(
                    msg_json.get("last_interaction")
                )
                # 唤醒回应分档快照（20261129_wake-response-policy / AC-190）：读取 abort
                # 受理点写入的 was_speaking 后即清（连接内瞬时态）——播放中被打断时
                # 强制走非久别档，快照缺失时按间隔正常分档（server-api §1.15）。
                was_speaking = getattr(conn, "was_speaking", None)
                conn.was_speaking = None
                original_text = msg_json["text"]  # 保留原始文本
                filtered_len, filtered_text = remove_punctuation_and_length(
                    original_text
                )

                # 检查是否是设备呼叫指令 [device_call]
                if original_text.startswith("[device_call]"):
                    # 提取 tag 后的文本
                    call_text = original_text[len("[device_call]"):].strip()
                    conn.logger.bind(tag=TAG).info(f"收到设备呼叫指令: {call_text}")

                    # 标记为来电接听模式
                    conn.incoming_call = True

                    # 准备开始新会话
                    conn.sentence_id = uuid.uuid4().hex

                    await send_stt_message(conn, call_text)

                    # 等待tts初始化，最多等待3秒
                    start_time = time.time()
                    while time.time() - start_time < 3:
                        if conn.tts:
                            break
                        await asyncio.sleep(0.1)

                    if conn.tts:
                        conn.tts.store_tts_text(conn.sentence_id, call_text)
                        conn.tts.tts_text_queue.put(TTSMessageDTO(sentence_id=conn.sentence_id, sentence_type=SentenceType.FIRST, content_type=ContentType.ACTION))
                        conn.tts.tts_one_sentence(conn, ContentType.TEXT, content_detail=call_text)
                        conn.tts.tts_text_queue.put(TTSMessageDTO(sentence_id=conn.sentence_id, sentence_type=SentenceType.LAST, content_type=ContentType.ACTION))

                    # 添加到对话历史，让模型理解上下文
                    conn.dialogue.put(Message(role="assistant", content=call_text))
                    return

                # 识别是否是唤醒词（匹配集合唯一真源＝core/wake_words.py 词表派生，
                # 随 wakenet.json 演进重启生效；静态 config wakeup_words 键已废止，AC-203）
                is_wakeup_words = filtered_text in WAKE_WORD_TEXTS
                # 是否开启唤醒词回复
                enable_greeting = conn.config.get("enable_greeting", True)

                if is_wakeup_words and not enable_greeting:
                    # 如果是唤醒词，且关闭了唤醒词回复，就不用回答
                    await send_stt_message(conn, original_text)
                    await send_tts_message(conn, "stop", None)
                    conn.client_is_speaking = False
                elif is_wakeup_words:
                    conn.just_woken_up = True
                    # 上报纯文字数据（复用ASR上报功能，但不提供音频数据）
                    enqueue_asr_report(conn, "嘿，你好呀", [])
                    # 唤醒回应分档（F-13 改写 / server-api §1.15 / AC-190~193）：
                    # 按距上次成功交互间隔 + 播放中打断快照分两档，两路径调用次数之和恒 1。
                    tier = classify_wake_tier(
                        int(time.time()), conn.last_interaction, was_speaking, conn.config
                    )
                    if tier == "brief":
                        # 非久别档（含播放中打断 / 频繁短间隔 / 正常 wake / 首次）：
                        # 实时 TTS 合成固定"我在"——零大模型、零 wav 预生成、不写对话
                        # 历史（AC-191）；speak_txt 语义走既有文本直播路径（store_tts_text
                        # → FIRST/ACTION → tts_one_sentence → LAST/ACTION），收尾由既有
                        # TTS 消费循环发 tts stop，设备收到后按 F-11 既有 listen start(auto)
                        # 续听（AC-194，服务端零新增帧）。合成异常回落静默 stop，不调
                        # 大模型兜底（AC-195 失败语义），唤醒受理不失败。
                        conn.sentence_id = uuid.uuid4().hex
                        # 20261129 真机复盘（纯 bug 修复）：设备唤醒先发 abort
                        # （abortHandle 置 client_abort=True），TTS 文本线程见该标志会
                        # 丢弃一切入队消息（base.tts_text_priority_thread），brief 档
                        # "我在"会被静默丢弃、无任何下行。播放前清打断标志（helloHandle
                        # 既有唤醒回复路径同口径；abort 受理时 clear_queues 已清空队列，
                        # 无在途旧播报可复活）。
                        conn.client_abort = False
                        try:
                            speak_txt(conn, "我在", record_dialogue=False)
                        except Exception as tts_err:
                            conn.logger.bind(tag=TAG).warning(
                                f"唤醒非久别档\"我在\"合成失败，回落静默停止: {tts_err}"
                            )
                            await send_tts_message(conn, "stop", None)
                    else:
                        # 久别档（≥4 小时或跨自然日）：把上次交互时间作为上下文交给大模型
                        # 生成招呼（追加"简短（一两句）"指引，AC-193）；不发唤醒词文本，
                        # 避免命中 checkWakeupWords 抢播预生成 wav。
                        await startToChat(conn, _build_wake_greeting(conn))
                else:
                    conn.just_woken_up = True
                    # 上报纯文字数据（复用ASR上报功能，但不提供音频数据）
                    enqueue_asr_report(conn, original_text, [])
                    # 否则需要LLM对文字内容进行答复
                    await startToChat(conn, original_text)