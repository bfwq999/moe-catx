import os
import re
import time
import random
import asyncio
import difflib
import traceback
from pathlib import Path
from core.handle.sendAudioHandle import send_stt_message, resolve_tail_wait_ms
from core.handle.chatMusicPump import (
    ChatMusicPump,
    STATE_PENDING,
    REASON_REPLACED,
    REASON_ERROR,
)
from plugins_func.register import register_function, ToolType, ActionResponse, Action
from core.utils.dialogue import Message
from core.providers.tts.dto.dto import TTSMessageDTO, SentenceType, ContentType
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from core.connection import ConnectionHandler

TAG = __name__

MUSIC_CACHE = {}

# 服务端定序（音频队列清空判定）各阶段兜底超时（秒）：TTS 异常时不永久挂起，超时放行起泵。
# 判定本身全部复用既有机制观测，零 TTS 内部改动（server-api C-3：编排单点在工具受理层）。
TTS_DRAIN_ACTIVITY_TIMEOUT = 15.0   # 等待引导语音频活动出现（合成开始出包）
TTS_DRAIN_SENTENCE_TIMEOUT = 8.0    # 等待句子收尾信号（ACTION 包裹路径 LAST 处理完成）
TTS_DRAIN_QUEUE_TIMEOUT = 8.0       # 等待音频队列排空 + 流控队列清空事件
TTS_DRAIN_STABLE_WINDOW = 0.5       # 无句子收尾信号时，队列排空须稳定保持的时长（防合成间隙误判）
DRAIN_POLL_INTERVAL = 0.02

play_music_function_desc = {
    "type": "function",
    "function": {
        "name": "play_music",
        "description": "当用户要求播放音乐、歌曲时调用。",
        "parameters": {
            "type": "object",
            "properties": {
                "song_name": {
                    "type": "string",
                    "description": "歌曲名称，如果用户没有指定具体歌名则为'random', 明确指定的时返回音乐的名字 示例: ```用户:播放两只老虎\n参数：两只老虎``` ```用户:播放音乐 \n参数：random ```",
                }
            },
            "required": ["song_name"],
        },
    },
}


@register_function("play_music", play_music_function_desc, ToolType.SYSTEM_CTL)
def play_music(conn: "ConnectionHandler", song_name: str):
    try:
        music_intent = (
            f"播放音乐 {song_name}" if song_name != "random" else "随机播放音乐"
        )

        # 检查事件循环状态
        if not conn.loop.is_running():
            conn.logger.bind(tag=TAG).error("事件循环未运行，无法提交任务")
            return ActionResponse(
                action=Action.RESPONSE, result="系统繁忙", response="请稍后再试"
            )

        # 受理与曲库校验（server-api C-3 ①，同步执行）：曲库为空 / 指定曲目缺失时
        # 明确失败口径回复、不起泵、不下发任何音乐信令（AC-4）。
        resolved = _resolve_music_request(conn, music_intent)
        if resolved is None:
            return ActionResponse(
                action=Action.RESPONSE,
                result="曲库校验未通过",
                response="抱歉，曲库里没有找到这首歌曲，请换个歌名再试试吧",
            )
        music_path, track = resolved

        # 提交异步任务（受理即回，不等待起播——受理反馈形态不变）
        task = conn.loop.create_task(
            handle_music_command(conn, music_path, track)  # 封装异步逻辑
        )

        # 非阻塞回调处理
        def handle_done(f):
            try:
                f.result()  # 可在此处理成功逻辑
                conn.logger.bind(tag=TAG).info("播放完成")
            except Exception as e:
                conn.logger.bind(tag=TAG).error(f"播放失败: {e}")

        task.add_done_callback(handle_done)

        return ActionResponse(
            action=Action.RECORD, result="指令已接收", response="正在为您播放音乐"
        )
    except Exception as e:
        conn.logger.bind(tag=TAG).error(f"处理音乐意图错误: {e}")
        return ActionResponse(
            action=Action.RESPONSE, result=str(e), response="播放音乐时出错了"
        )


def _extract_song_name(text):
    """从用户输入中提取歌名"""
    for keyword in ["播放音乐"]:
        if keyword in text:
            parts = text.split(keyword)
            if len(parts) > 1:
                return parts[1].strip()
    return None


def _find_best_match(potential_song, music_files):
    """查找最匹配的歌曲"""
    best_match = None
    highest_ratio = 0

    for music_file in music_files:
        song_name = os.path.splitext(music_file)[0]
        ratio = difflib.SequenceMatcher(None, potential_song, song_name).ratio()
        if ratio > highest_ratio and ratio > 0.4:
            highest_ratio = ratio
            best_match = music_file
    return best_match


def get_music_files(music_dir, music_ext):
    music_dir = Path(music_dir)
    music_files = []
    music_file_names = []
    for file in music_dir.rglob("*"):
        # 判断是否是文件
        if file.is_file():
            # 获取文件扩展名
            ext = file.suffix.lower()
            # 判断扩展名是否在列表中
            if ext in music_ext:
                # 添加相对路径
                music_files.append(str(file.relative_to(music_dir)))
                music_file_names.append(
                    os.path.splitext(str(file.relative_to(music_dir)))[0]
                )
    return music_files, music_file_names


def initialize_music_handler(conn: "ConnectionHandler"):
    global MUSIC_CACHE
    if MUSIC_CACHE == {}:
        plugins_config = conn.config.get("plugins", {})
        if "play_music" in plugins_config:
            MUSIC_CACHE["music_config"] = plugins_config["play_music"]
            MUSIC_CACHE["music_dir"] = os.path.abspath(
                MUSIC_CACHE["music_config"].get("music_dir", "./music")  # 默认路径修改
            )
            MUSIC_CACHE["music_ext"] = MUSIC_CACHE["music_config"].get(
                "music_ext", (".mp3", ".wav", ".p3")
            )
            MUSIC_CACHE["refresh_time"] = MUSIC_CACHE["music_config"].get(
                "refresh_time", 60
            )
        else:
            MUSIC_CACHE["music_dir"] = os.path.abspath("./music")
            MUSIC_CACHE["music_ext"] = (".mp3", ".wav", ".p3")
            MUSIC_CACHE["refresh_time"] = 60
        # 获取音乐文件列表
        MUSIC_CACHE["music_files"], MUSIC_CACHE["music_file_names"] = get_music_files(
            MUSIC_CACHE["music_dir"], MUSIC_CACHE["music_ext"]
        )
        MUSIC_CACHE["scan_time"] = time.time()
    return MUSIC_CACHE


def _track_display_name(relative_music_file):
    """曲目呈现名（data-model.md §1：文件名去扩展名，UTF-8 原样）。"""
    return os.path.splitext(os.path.basename(relative_music_file))[0]


def _refresh_music_cache_if_due(conn: "ConnectionHandler"):
    """曲库缓存周期重扫（沿用既有判定逻辑，与改造前 handle_music_command 一致）。"""
    if time.time() - MUSIC_CACHE["scan_time"] > MUSIC_CACHE["refresh_time"]:
        MUSIC_CACHE["music_files"], MUSIC_CACHE["music_file_names"] = get_music_files(
            MUSIC_CACHE["music_dir"], MUSIC_CACHE["music_ext"]
        )
        MUSIC_CACHE["scan_time"] = time.time()


def _resolve_music_request(conn: "ConnectionHandler", music_intent):
    """受理与曲库校验（server-api C-3 ①，同步）：解析待播曲目。

    返回 (绝对路径, 曲目呈现名)；校验失败返回 None（由受理层给出明确失败口径回复）：
      · 曲库目录不存在 / 曲库为空 → None（AC-4）；
      · 指定歌名未命中曲库 → None（AC-4，不回退随机播放）；
      · 随机入口 → 随机选取一首（AC-3）。
    曲库缓存与周期扫描沿用既有（initialize_music_handler / get_music_files）。
    """
    try:
        initialize_music_handler(conn)
        if not os.path.exists(MUSIC_CACHE["music_dir"]):
            conn.logger.bind(tag=TAG).error(
                f"音乐目录不存在: {MUSIC_CACHE['music_dir']}"
            )
            return None
        _refresh_music_cache_if_due(conn)

        clean_text = re.sub(r"[^\w\s]", "", music_intent).strip()
        potential_song = _extract_song_name(clean_text)
        if potential_song:
            # 指定歌名入口：命中曲库才起播，缺失即失败口径（不回退随机）
            best_match = _find_best_match(potential_song, MUSIC_CACHE["music_files"])
            if best_match:
                conn.logger.bind(tag=TAG).info(f"找到最匹配的歌曲: {best_match}")
            else:
                conn.logger.bind(tag=TAG).info(f"指定曲目未命中曲库: {potential_song}")
                return None
            selected = best_match
        else:
            # 随机入口（AC-3）：随机选取一首
            if not MUSIC_CACHE["music_files"]:
                conn.logger.bind(tag=TAG).error("未找到可播放的音乐文件")
                return None
            selected = random.choice(MUSIC_CACHE["music_files"])

        music_path = os.path.join(MUSIC_CACHE["music_dir"], selected)
        if not os.path.exists(music_path):
            conn.logger.bind(tag=TAG).error(f"选定的音乐文件不存在: {music_path}")
            return None
        return music_path, _track_display_name(selected)
    except Exception as e:
        conn.logger.bind(tag=TAG).error(f"曲库校验失败: {e}")
        conn.logger.bind(tag=TAG).error(f"详细错误: {traceback.format_exc()}")
        return None


async def handle_music_command(conn: "ConnectionHandler", music_path, track):
    """受理后的异步收尾：引导语入 TTS 队列 + 注册聊天音乐泵任务（受理即回已在同步层完成）。"""
    await play_local_music(conn, music_path, track)
    return True


def _get_random_play_prompt(song_name):
    """生成随机播放引导语"""
    # 移除文件扩展名
    clean_name = os.path.splitext(song_name)[0]
    prompts = [
        f"正在为您播放，《{clean_name}》",
        f"请欣赏歌曲，《{clean_name}》",
        f"即将为您播放，《{clean_name}》",
        f"现在为您带来，《{clean_name}》",
        f"让我们一起聆听，《{clean_name}》",
        f"接下来请欣赏，《{clean_name}》",
        f"此刻为您献上，《{clean_name}》",
    ]
    # 直接使用random.choice，不设置seed
    return random.choice(prompts)


async def play_local_music(conn: "ConnectionHandler", music_path, track):
    """引导语入 TTS 队列（既有路径零变更）+ 定序起泵（server-api C-3 ②③）。

    音乐文件不再作为 FILE 内容入 TTS 队列（本需求根因修复）；改为注册泵任务于
    "TTS 音频队列清空"事件之后，由独立聊天音乐泵经 route-3 下发。
    """
    try:
        global MUSIC_CACHE
        if not os.path.exists(music_path):
            conn.logger.bind(tag=TAG).error(f"选定的音乐文件不存在: {music_path}")
            return

        # 替换点歌（server-api C-2 触发器 4 / AC-5）：先终止旧泵（旧曲目信令与帧先收尾），
        # 再播新引导语与新曲目——全程无两首叠放。旧泵处于 pending（未起播）时静默取消。
        old_pump = getattr(conn, "chat_music_pump", None)
        if old_pump is not None and not old_pump.stopped:
            await old_pump.stop(REASON_REPLACED)
        conn.chat_music_pump = None

        text = _get_random_play_prompt(_track_display_name(os.path.basename(music_path)))
        conn.tts.store_tts_text(conn.sentence_id, text)
        # conn.dialogue.put(Message(role="assistant", content=text))

        if conn.intent_type == "intent_llm":
            conn.tts.tts_text_queue.put(
                TTSMessageDTO(
                    sentence_id=conn.sentence_id,
                    sentence_type=SentenceType.FIRST,
                    content_type=ContentType.ACTION,
                )
            )
        conn.tts.tts_text_queue.put(
            TTSMessageDTO(
                sentence_id=conn.sentence_id,
                sentence_type=SentenceType.MIDDLE,
                content_type=ContentType.TEXT,
                content_detail=text,
            )
        )
        # 音乐文件不再入 TTS 队列（改造前此处的 FILE 消息已移除）
        if conn.intent_type == "intent_llm":
            conn.tts.tts_text_queue.put(
                TTSMessageDTO(
                    sentence_id=conn.sentence_id,
                    sentence_type=SentenceType.LAST,
                    content_type=ContentType.ACTION,
                )
            )

        # 定序起泵（服务端编排，server-api §4）：泵 idle → pending，等待"音频队列清空"
        # 事件后起播；等待期收到打断/新点歌 → 取消/替换（对应 C-2 触发器 2/4）。
        pump = ChatMusicPump(conn, music_path, track)
        conn.chat_music_pump = pump
        pump.mark_pending()
        conn.loop.create_task(schedule_chat_music_pump(conn, pump))

    except Exception as e:
        conn.logger.bind(tag=TAG).error(f"播放音乐失败: {str(e)}")
        conn.logger.bind(tag=TAG).error(f"详细错误: {traceback.format_exc()}")


async def wait_tts_audio_drained(conn: "ConnectionHandler"):
    """等待引导语 TTS 音频队列清空（服务端定序起播的清空事件，IP-1 断言①事件源）。

    真实清空判定（全部复用既有机制观测，零 TTS 内部改动、零 TTS 队列结构变更）：
      ① 音频活动出现：tts_audio_queue 非空或流控器已有包进/出——排除"合成尚未开始"
         的空队假象（网络 TTS 合成期间队列长时间为空，直接判空会早于引导语起播）；
      ② 句子收尾信号：client_is_speaking 置 False（意图 ACTION 包裹路径下，句子 LAST
         处理完成——引导语全部合成下发 + 尾部等待——才由 clearSpeakStatus 复位）；
      ③ 音频队列排空 + 流控队列清空事件（AudioRateController.queue_empty_event，与
         send_tts_message stop 收尾同源的"全部音频包下发完成"判定）；
      ④ 尾部等待（resolve_tail_wait_ms，与既有 tts stop 收尾同口径）。
    各阶段带兜底超时：TTS 异常时放行起泵并记日志，不永久挂起泵任务。
    """
    tts = getattr(conn, "tts", None)
    if tts is None:
        return
    audio_queue = getattr(tts, "tts_audio_queue", None)
    if audio_queue is None:
        return

    async def _abort_or_stopped():
        return getattr(conn, "client_abort", False) or conn.stop_event.is_set()

    # ① 等待"本句"音频活动出现（合成开始出包）；超时放行（TTS 失败时音乐不永久等待）。
    #    活动判定相对受理时刻取快照增长量——排除上一句（如替换点歌时旧引导语）残留的
    #    流控计数，避免旧计数让本句清空判定提前通过。
    rate_ctrl = getattr(conn, "audio_rate_controller", None)
    base_position = rate_ctrl.play_position if rate_ctrl is not None else 0
    base_queue_len = len(rate_ctrl.queue) if rate_ctrl is not None else 0
    deadline = time.monotonic() + TTS_DRAIN_ACTIVITY_TIMEOUT
    while time.monotonic() < deadline:
        if await _abort_or_stopped():
            return
        rate_ctrl = getattr(conn, "audio_rate_controller", None)
        if (
            audio_queue.qsize() > 0
            or (
                rate_ctrl is not None
                and (rate_ctrl.play_position > base_position or len(rate_ctrl.queue) > base_queue_len)
            )
        ):
            break
        await asyncio.sleep(DRAIN_POLL_INTERVAL)
    else:
        conn.logger.bind(tag=TAG).warning(
            "等待引导语音频活动超时，放弃定序等待直接起泵（TTS 可能异常）"
        )
        return

    # ② 等待句子收尾信号（正信号、无竞态）；无收尾信号场景由稳定窗口兜底
    deadline = time.monotonic() + TTS_DRAIN_SENTENCE_TIMEOUT
    stable_since = None
    while time.monotonic() < deadline:
        if await _abort_or_stopped():
            return
        sentence_done = not getattr(conn, "client_is_speaking", False)
        rate_ctrl = getattr(conn, "audio_rate_controller", None)
        queue_quiet = (
            audio_queue.qsize() == 0
            and (rate_ctrl is None or (rate_ctrl.queue_empty_event.is_set() and len(rate_ctrl.queue) == 0))
        )
        if sentence_done:
            break
        if queue_quiet:
            # 无 LAST 收尾的路径（无 ACTION 包裹）：排空状态须稳定保持一个窗口才放行，
            # 防止合成间隙（包间空档）被误判为播报完成
            now = time.monotonic()
            if stable_since is None:
                stable_since = now
            elif now - stable_since >= TTS_DRAIN_STABLE_WINDOW:
                break
        else:
            stable_since = None
        await asyncio.sleep(DRAIN_POLL_INTERVAL)

    # ③ 音频队列排空 + 流控队列清空事件（"全部音频包下发完成"既有判定）
    deadline = time.monotonic() + TTS_DRAIN_QUEUE_TIMEOUT
    while time.monotonic() < deadline:
        if await _abort_or_stopped():
            return
        if audio_queue.qsize() == 0:
            break
        await asyncio.sleep(DRAIN_POLL_INTERVAL)
    rate_ctrl = getattr(conn, "audio_rate_controller", None)
    if rate_ctrl is not None:
        try:
            await asyncio.wait_for(rate_ctrl.queue_empty_event.wait(), timeout=TTS_DRAIN_QUEUE_TIMEOUT)
        except asyncio.TimeoutError:
            conn.logger.bind(tag=TAG).warning("等待流控队列清空事件超时，继续定序收尾")

    # ④ 尾部等待（与 send_tts_message stop 收尾同口径：预缓冲包设备端播放完成）
    frame_duration = getattr(rate_ctrl, "frame_duration", 60) if rate_ctrl is not None else 60
    tail_ms = resolve_tail_wait_ms(getattr(conn, "config", None) or {}, frame_duration)
    await asyncio.sleep(tail_ms / 1000.0)


async def schedule_chat_music_pump(conn: "ConnectionHandler", pump: ChatMusicPump):
    """泵任务（服务端定序编排，server-api §4）：等"TTS 音频队列清空"后起播。

    等待期收到打断 / 新点歌 → 泵已被终止/替换（stopped），静默退出，
    不发任何音乐信令（C-3 ④）。起播失败按 error 语义终止（未下发 start 信令的
    失败静默处理，已下发的按 error 下发 stop）。
    """
    try:
        await wait_tts_audio_drained(conn)
        if pump.stopped or pump.state != STATE_PENDING:
            return  # pending 期已取消/替换：不产生任何音乐信令
        if getattr(conn, "client_abort", False):
            return
        await pump.start()
    except asyncio.CancelledError:
        raise
    except Exception as e:
        conn.logger.bind(tag=TAG).error(f"聊天音乐泵起播调度失败: {e}")
        if not pump.stopped:
            try:
                await pump.stop(REASON_ERROR)
            except Exception as stop_err:
                conn.logger.bind(tag=TAG).warning(f"起播失败停泵清理失败: {stop_err}")
