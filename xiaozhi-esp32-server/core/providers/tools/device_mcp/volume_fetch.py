"""设备扬声器音量程序化获取（specs/specs/sound-volume AC-8 / API-1 内部能力）。

复用既有 call_mcp_tool（tools/call 下发 + Future + 默认 30s 超时）经 WebSocket
"mcp" 帧调用设备端 device.get_volume，取回执 content[0].text 解析为 0–100
整数返回。零新增帧类型/消息类型/REST 端点/数据库表；服务端对该数值零留存
（无缓存、无落库、无文件写入），每次获取都实时下发指令。
"""

from typing import TYPE_CHECKING

from config.logger import setup_logging

from .mcp_handler import call_mcp_tool

if TYPE_CHECKING:
    from core.connection import ConnectionHandler

TAG = __name__
logger = setup_logging()

# 设备端工具为 device.get_volume；call_mcp_tool 的 has_tool 按客户端内
# sanitize 后的键检索（与 LLM 执行路径 mcp_executor 同一口径），下发帧经
# name_mapping 映射回原始名 device.get_volume。
VOLUME_TOOL_NAME = "device_get_volume"


async def fetch_device_volume(
    conn: "ConnectionHandler", mcp_client, *, timeout: int = 30
) -> int:
    """程序化获取设备扬声器当前音量真值（AC-8 承载实现）。

    Args:
        conn: 设备连接上下文。
        mcp_client: 该连接的设备端 MCP 客户端（须已就绪且含 device.get_volume）。
        timeout: 透传既有 call_mcp_tool 的等待超时（秒）；默认 30 沿用既有口径，
            不新增超时策略。keyword-only 形参仅为测试可自动化触发既有超时路径。

    Returns:
        解析后的音量整数（0–100）。

    Raises:
        RuntimeError: MCP 客户端未就绪 / 设备不在线 / 回执 isError（既有口径透传）。
        ValueError: 工具不存在（既有口径）；回执文本缺失或无法解析为 0–100 整数。
        TimeoutError: 回执超时（既有 30s 默认）。
    """
    raw_text = await call_mcp_tool(
        conn, mcp_client, VOLUME_TOOL_NAME, "{}", timeout=timeout
    )
    value = _parse_volume_text(raw_text)
    logger.bind(tag=TAG).info(f"程序化获取设备音量成功: {value}")
    return value


def _parse_volume_text(raw_text) -> int:
    """把回执文本解析为 0–100 整数；缺失/非整数/越界 ⇒ ValueError，不返回半成品数值。

    设备端整型回执经 std::to_string 序列化（mcp_tool.cc），content[0].text 为
    纯整数字符串（如 "80"）。
    """
    if not isinstance(raw_text, str) or not raw_text.strip():
        raise ValueError(f"音量回执文本缺失，无法解析: {raw_text!r}")
    try:
        value = int(raw_text.strip())
    except (TypeError, ValueError):
        raise ValueError(f"音量回执文本无法解析为整数: {raw_text!r}")
    if not 0 <= value <= 100:
        raise ValueError(f"音量回执值超出 0–100 范围: {value}")
    return value
