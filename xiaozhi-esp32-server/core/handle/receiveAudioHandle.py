import time
import json
import asyncio
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from core.connection import ConnectionHandler
from core.utils.util import audio_to_data
from core.handle.abortHandle import handleAbortMessage
from core.handle.intentHandler import handle_user_intent
from core.utils.output_counter import check_device_output_limit
from core.handle.sendAudioHandle import send_stt_message, SentenceType

TAG = __name__


async def handleAudioMessage(conn: "ConnectionHandler", audio):
    # S2S 实时翻译模式分流（20261123_s2s-livetranslate）：S2S 激活时音频直接
    # 送实时同传 provider，不再进入 VAD/ASR/LLM/TTS 聊天链路；S2S 未激活
    # （连接未就绪/断开中）则帧照旧走既有链路，行为不劣于未启用 S2S。
    s2s = getattr(conn, "s2s", None)
    if s2s is not None and s2s.active:
        s2s.feed_audio(conn, audio)
        return
    # 当前片段是否有人说话
    have_voice = conn.vad.is_vad(conn, audio)
    # 20261123_interrupt-audio-continuity（AC-160）：移除 just_woken_up 丢帧窗口——
    # 唤醒后帧照常经 VAD 判定进入 ASR 接收链路（丢帧即丢数据，与音频流连续性原则冲突）；
    # just_woken_up 仅保留招呼上下文标记语义（detect+text 消费点不变），
    # 唤醒词尾音误触发由 detect 清缓冲 + VAD/EOU 正常链路兜底。
    # 设备长时间空闲检测，用于say goodbye（byebye 动作）
    await no_voice_byebye_check(conn, have_voice)
    # F-18/新需求：**已真正出声**的播报中收到用户真起音 → 中断旧输出（停 TTS + 让在途 chat
    # 经 token 打断），但**不丢弃**本帧及后续语音：继续送 ASR，使新话轮正常走 VAD→EOU→startToChat，
    # 在 startToChat 内以新消息重发、打断在途 LLM 重新生成（新需求：大模型未返回前用户再输入不丢失）。
    # handleAbortMessage 已将 client_is_speaking 置 False，故本帧之后的语音直接进入下方接收分支。
    # 设备侧已用 AEC 消回声后上行，故服务端 VAD 命中代表用户真起音、不会自激。
    #
    # 2026-11-27 真机复盘：判据追加 `client_audio_started` —— `client_is_speaking` 在
    # tts start 时就置 True（LLM 刚启动、TTS 尚未合成、下行一帧音频都没有），此时 VAD 的
    # 单帧误判会把整轮回复直接 abort（真机：tts start + LLM_START → VAD 0.964 → abort →
    # tts stop，TTS 队列本就为空，用户什么都没听到，随后又静默 25s）。
    # 思考期用户**真**抢话不会丢：本帧起继续送 ASR，成新话轮时仍会在 startToChat 入口
    # （client_is_speaking && listen_mode != manual）打断旧输出，语义不变、只是时机后移。
    if (
        conn.client_is_speaking
        and getattr(conn, "client_audio_started", False)
        and have_voice
    ):
        await handleAbortMessage(conn)
        # 不 return：继续把语音帧送入 ASR 以捕获新输入（F-18 既有 barge-in 仅停 TTS 并丢弃新语音，
        # 新需求要求保留新语音重发，故去掉原先的 return）。
    # 接收音频
    await conn.asr.receive_audio(conn, audio, have_voice)


async def startToChat(conn: "ConnectionHandler", text):
    # 检查输入是否是JSON格式（包含说话人信息）
    speaker_name = None
    language_tag = None
    actual_text = text

    try:
        # 尝试解析JSON格式的输入（ASR+声纹合并格式：{"speaker":..., "content":...}）
        if text.strip().startswith("{") and text.strip().endswith("}"):
            data = json.loads(text)
            if "speaker" in data and "content" in data:
                speaker_name = data["speaker"]
                language_tag = data["language"]
                # 只取识别文本进入后续链路（意图分析/STT送显/记忆查询均用纯文本）；
                # 说话人不拼进文本，由 conn.current_speaker 在 conn.chat 写入对话
                # 历史时以「[当前说话人：X]」前缀带给大模型
                actual_text = data["content"]
                conn.logger.bind(tag=TAG).info(f"解析到说话人信息: {speaker_name}")
    except (json.JSONDecodeError, KeyError):
        # 如果解析失败，继续使用原始文本
        pass

    # 保存说话人信息到连接对象
    if speaker_name:
        conn.current_speaker = speaker_name
    else:
        conn.current_speaker = None

    if conn.need_bind:
        await check_bind_device(conn)
        return

    # 如果当日的输出字数大于限定的字数
    if conn.max_output_size > 0:
        if check_device_output_limit(
            conn.headers.get("device-id"), conn.max_output_size
        ):
            await max_out_size(conn)
            return

    # manual 模式下不打断正在播放的内容
    if conn.client_is_speaking and conn.client_listen_mode != "manual":
        await handleAbortMessage(conn)

    # 首先进行意图分析，使用实际文本内容
    intent_start = time.monotonic()
    intent_handled = await handle_user_intent(conn, actual_text)
    # 诊断埋点：意图分析耗时（本地关键词命中应为毫秒级，走 LLM 判意图则可达秒级）
    conn.logger.bind(tag=TAG).debug(
        f"[耗时诊断] 意图分析: {time.monotonic() - intent_start:.3f}s (handled={intent_handled})"
    )

    if intent_handled:
        # 如果意图已被处理，不再进行聊天
        return

    # 意图未被处理，继续常规聊天流程，使用实际文本内容
    await send_stt_message(conn, actual_text)

    # LLM_START：开始调用 LLM（排查"音频到但 LLM 没反应"）
    conn.logger.bind(tag="LLM_START").info("开始调用 LLM 进行对话")

    # 诊断锚点：提交 chat 任务时刻（直接赋值：每轮覆盖，防打断/多轮残留）
    marks = getattr(conn, "_diag_marks", None)
    if marks is None:
        marks = {}
        conn._diag_marks = marks
    marks["llm_submit"] = time.monotonic()

    # 发起新一轮生成：分配生成序号（token）并自增，使在途的旧一代 chat 经 token 不匹配而中断，
    # 新代 chat 入口清除遗留打断标志成为当前生效代。支撑"大模型未返回前用户再输入 → 打断在途
    # LLM + 以新消息重发重新生成"（新需求）。注意：不再在此处清 client_abort——由新代 chat 入口
    # 在确认为当前代时清除，避免过早解除对旧代的打断。
    # 向后兼容：chat_seq 由 ConnectionHandler.__init__ 初始化；老测试替身（StubConn.chat(text)
    # 仅单参、无 chat_seq）不具备 token 机制，沿用旧的单参提交，避免破坏既有调用方。
    if hasattr(conn, "chat_seq"):
        new_seq = conn.chat_seq + 1
        conn.chat_seq = new_seq
        conn.executor.submit(conn.chat, actual_text, 0, new_seq)
    else:
        conn.executor.submit(conn.chat, actual_text)


async def no_voice_byebye_check(conn: "ConnectionHandler", have_voice):
    """无语音超时判定 → 触发 byebye 动作（REQ-12 / REQ-13）。

    这是"设备正在推流"场景下的快速检测；设备停止推流后不再有音频帧，
    由 ConnectionHandler._check_idle_byebye 的独立定时任务兜底。
    无论是否播报告别语，都**不关闭连接**——只让设备转待命（listen stop）。
    """
    if have_voice:
        # REQ-14：用户恢复交互，统一走该入口（刷时间戳 + 撤销待播/已收尾的 byebye）
        conn.mark_user_interaction()
        return
    # 只有在已经初始化过时间戳的情况下才进行超时检查
    if conn.last_activity_time > 0.0:
        no_voice_time = time.time() * 1000 - conn.last_activity_time
        no_voice_byebye_time = int(conn.config.get("no_voice_byebye_time", 120))
        if (
            not conn.pending_byebye
            and not conn.idle_byebye_done
            and no_voice_time > 1000 * no_voice_byebye_time
        ):
            conn.client_abort = False
            await conn.trigger_byebye()


async def max_out_size(conn: "ConnectionHandler"):
    # 播放超出最大输出字数的提示
    conn.client_abort = False
    text = "不好意思，我现在有点事情要忙，明天这个时候我们再聊，约好了哦！明天不见不散，拜拜！"
    await send_stt_message(conn, text)
    file_path = "config/assets/max_output_size.wav"
    opus_packets = await audio_to_data(file_path)
    conn.tts.tts_audio_queue.put((SentenceType.LAST, opus_packets, text))
    conn.pending_byebye = True


async def check_bind_device(conn: "ConnectionHandler"):
    if conn.bind_code:
        # 确保bind_code是6位数字
        if len(conn.bind_code) != 6:
            conn.logger.bind(tag=TAG).error(f"无效的绑定码格式: {conn.bind_code}")
            text = "绑定码格式错误，请检查配置。"
            await send_stt_message(conn, text)
            return

        text = f"请登录控制面板，输入{conn.bind_code}，绑定设备。"
        await send_stt_message(conn, text)

        # 播放提示音
        music_path = "config/assets/bind_code.wav"
        opus_packets = await audio_to_data(music_path)
        conn.tts.tts_audio_queue.put((SentenceType.FIRST, opus_packets, text))

        # 逐个播放数字
        for i in range(6):  # 确保只播放6位数字
            try:
                digit = conn.bind_code[i]
                num_path = f"config/assets/bind_code/{digit}.wav"
                num_packets = await audio_to_data(num_path)
                conn.tts.tts_audio_queue.put((SentenceType.MIDDLE, num_packets, None))
            except Exception as e:
                conn.logger.bind(tag=TAG).error(f"播放数字音频失败: {e}")
                continue
        conn.tts.tts_audio_queue.put((SentenceType.LAST, [], None))
    else:
        # 播放未绑定提示
        conn.client_abort = False
        text = f"没有找到该设备的版本信息，请正确配置 OTA地址，然后重新编译固件。"
        await send_stt_message(conn, text)
        music_path = "config/assets/bind_not_found.wav"
        opus_packets = await audio_to_data(music_path)
        conn.tts.tts_audio_queue.put((SentenceType.LAST, opus_packets, text))
