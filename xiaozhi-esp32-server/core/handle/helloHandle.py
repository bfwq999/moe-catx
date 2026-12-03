import time
import json
import uuid
import random
import asyncio
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from core.connection import ConnectionHandler
from core.utils.dialogue import Message
from core.utils.util import audio_to_data
from core.providers.tts.dto.dto import SentenceType
from core.utils.wakeup_word import WakeupWordsConfig
from core.handle.sendAudioHandle import sendAudioMessage, send_tts_message
from core.utils.util import remove_punctuation_and_length, opus_datas_to_wav_bytes
from core.api.ai_languages import get_language_ids
from core.wake_words import WAKE_WORD_TEXTS
from core.providers.tools.device_mcp import (
    MCPClient,
    DeviceMcpToolCache,
    send_mcp_initialize_message,
)

TAG = __name__

WAKEUP_CONFIG = {
    "refresh_time": 10,
    "responses": [
        "我一直都在呢，您请说。",
        "在的呢，请随时吩咐我。",
        "来啦来啦，请告诉我吧。",
        "您请说，我正听着。",
        "请您讲话，我准备好了。",
        "请您说出指令吧。",
        "我认真听着呢，请讲。",
        "请问您需要什么帮助？",
        "我在这里，等候您的指令。",
    ],
}

# 创建全局的唤醒词配置管理器
wakeup_words_config = WakeupWordsConfig()

# 用于防止并发调用wakeupWordsResponse的锁
_wakeup_response_lock = asyncio.Lock()


async def handleHelloMessage(conn: "ConnectionHandler", msg_json):
    """处理hello消息"""
    audio_params = msg_json.get("audio_params")
    if audio_params:
        format = audio_params.get("format")
        conn.logger.bind(tag=TAG).debug(f"客户端音频格式: {format}")
        conn.audio_format = format
        conn.welcome_msg["audio_params"] = audio_params
    features = msg_json.get("features") or {}
    if features:
        conn.logger.bind(tag=TAG).debug(f"客户端特性: {features}")
        conn.features = features

    # 聊天输出语言受理（20261121_ai-settings-relocate，CHK-1 落定：hello 协商帧携带）：
    # 握手即定、与会话同步、零额外帧。合法值（清单枚举 zh/en）写入连接上下文
    # client_language（按设备运行时镜像，AC-143 多设备互不串扰），prompt 渲染据此
    # 注入 {{language}}（AC-139）；字段缺失不动（老设备兼容，AC-140 默认中文），
    # 非法值忽略并记日志（AC-141，不抛异常不断连）。零持久化：随连接消失，仅存
    # 连接上下文（AC-142 服务端零存储）。
    reported_language = msg_json.get("language")
    if reported_language is not None:
        if isinstance(reported_language, str) and reported_language in get_language_ids():
            conn.client_language = reported_language
            conn.logger.bind(tag=TAG).info(f"客户端上报聊天输出语言: {reported_language}")
        else:
            conn.logger.bind(tag=TAG).warning(
                f"hello 帧语言值非法，忽略: {reported_language!r}"
            )

    # MCP 工具清单受理（specs/mcp REQ-12~REQ-17，2026-10-18 增量）：
    # ① hello 携带 mcp_tools（非空）⇒ 更新该设备的进程内缓存 + 直接采纳（ready），
    #    不再发送 initialize / tools/list 索取；
    # ② 未携带但该设备有缓存（此前连接上报过）⇒ 采纳缓存，同样零索取往返；
    # ③ 未携带且无缓存（未升级设备）⇒ 既有路径：initialize + tools/list。
    # 缓存 key：device-id 头优先，缺失回落 session_id（对齐声纹的 client_id 惯例）。
    device_id = getattr(conn, "device_id", None) or getattr(conn, "session_id", None)
    reported_tools = msg_json.get("mcp_tools")
    mcp_adopted = False
    if isinstance(reported_tools, list) and reported_tools:
        DeviceMcpToolCache.instance().update(device_id, reported_tools)
        conn.mcp_client = MCPClient()
        await conn.mcp_client.adopt_tools(reported_tools)
        mcp_adopted = True
        conn.logger.bind(tag=TAG).info(
            f"客户端经 hello 上报 MCP 工具 {len(reported_tools)} 个"
            f"（设备 {device_id}），跳过 initialize/tools/list"
        )
    else:
        cached = DeviceMcpToolCache.instance().get(device_id)
        if cached is not None:
            conn.mcp_client = MCPClient()
            await conn.mcp_client.adopt_tools(cached["tools_raw"])
            mcp_adopted = True
            conn.logger.bind(tag=TAG).info(
                f"hello 未携带工具清单，命中设备缓存（{device_id}），跳过索取"
            )
        elif features.get("mcp"):
            conn.logger.bind(tag=TAG).debug("客户端支持MCP")
            conn.mcp_client = MCPClient()
            # 发送初始化
            asyncio.create_task(send_mcp_initialize_message(conn))

    # 工具可见性刷新：func_handler 已就绪则立即刷新（与 tools/list 路径相同调用）；
    # 未就绪时 DeviceMCPExecutor.get_tools() 实时读 conn.mcp_client，后台初始化天然包含。
    if mcp_adopted and getattr(conn, "func_handler", None):
        conn.func_handler.tool_manager.refresh_tools()
        conn.func_handler.current_support_functions()

    # 帧格式声明（specs/transport REQ-14 / REQ-16）：服务端声明支持带 route_id 的下行语音帧，
    # 设备据此在协商后启用带路由解析并注册监听者；未升级的设备忽略该字段，服务端仍按裸流
    # 发送（_do_send_audio 依据 audio_route_enabled 判断），保证单侧升级不断联。
    conn.welcome_msg["audio_route"] = True
    conn.audio_route_enabled = True

    await conn.websocket.send(json.dumps(conn.welcome_msg))


async def checkWakeupWords(conn: "ConnectionHandler", text):
    enable_wakeup_words_response_cache = conn.config[
        "enable_wakeup_words_response_cache"
    ]

    # 等待tts初始化，最多等待3秒
    start_time = time.time()
    while time.time() - start_time < 3:
        if conn.tts:
            break
        await asyncio.sleep(0.1)
    else:
        return False

    if not enable_wakeup_words_response_cache:
        return False

    _, filtered_text = remove_punctuation_and_length(text)
    # 匹配集合唯一真源＝core/wake_words.py 词表派生（静态 config wakeup_words 键
    # 已废止；集合随 wakenet.json 词表演进重启生效，恒非空，AC-203）
    if filtered_text not in WAKE_WORD_TEXTS:
        return False

    conn.just_woken_up = True
    await send_tts_message(conn, "start")

    # 获取当前音色（部分 TTS provider 的音色是数字 ID，统一转为字符串）
    voice = str(getattr(conn.tts, "voice", "default") or "default")

    # 获取唤醒词回复配置
    response = wakeup_words_config.get_wakeup_response(voice)
    if not response or not response.get("file_path"):
        response = {
            "voice": "default",
            "file_path": "config/assets/wakeup_words_short.wav",
            "time": 0,
            "text": "我在这里哦！",
        }

    # 获取音频数据
    opus_packets = await audio_to_data(response.get("file_path"), use_cache=False)
    # 播放唤醒词回复
    conn.client_abort = False

    # 将唤醒词回复视为新会话，生成新的 sentence_id，确保流控器重置
    conn.sentence_id = str(uuid.uuid4().hex)

    conn.logger.bind(tag=TAG).info(f"播放唤醒词回复: {response.get('text')}")
    await sendAudioMessage(conn, SentenceType.FIRST, opus_packets, response.get("text"))
    await sendAudioMessage(conn, SentenceType.LAST, [], None)

    # 补充对话
    conn.dialogue.put(Message(role="assistant", content=response.get("text")))

    # 检查是否需要更新唤醒词回复
    if time.time() - response.get("time", 0) > WAKEUP_CONFIG["refresh_time"]:
        if not _wakeup_response_lock.locked():
            asyncio.create_task(wakeupWordsResponse(conn))
    return True


async def wakeupWordsResponse(conn: "ConnectionHandler"):
    if not conn.tts:
        return

    try:
        # 尝试获取锁，如果获取不到就返回
        if not await _wakeup_response_lock.acquire():
            return

        # 从预定义回复列表中随机选择一个回复
        result = random.choice(WAKEUP_CONFIG["responses"])
        if not result or len(result) == 0:
            return

        # 生成TTS音频
        tts_result = await asyncio.to_thread(conn.tts.to_tts, result)
        if not tts_result:
            return

        # 获取当前音色（部分 TTS provider 的音色是数字 ID，统一转为字符串）
        voice = str(getattr(conn.tts, "voice", "default") or "default")

        # 使用链接的sample_rate
        wav_bytes = opus_datas_to_wav_bytes(tts_result, sample_rate=conn.sample_rate)
        file_path = wakeup_words_config.generate_file_path(voice)
        with open(file_path, "wb") as f:
            f.write(wav_bytes)
        # 更新配置
        wakeup_words_config.update_wakeup_response(voice, file_path, result)
    finally:
        # 确保在任何情况下都释放锁
        if _wakeup_response_lock.locked():
            _wakeup_response_lock.release()
