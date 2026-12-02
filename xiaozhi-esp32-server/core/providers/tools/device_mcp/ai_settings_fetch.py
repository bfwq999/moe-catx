"""设备 AI 设置四项取值/写入聚合（specs/specs/moecat-ai API-2 内部能力）。

复用既有 call_mcp_tool（tools/call 下发 + Future + 默认 30s 超时）经 WebSocket
"mcp" 帧调用设备端 device.get_volume / device.get_brightness /
device.get_ambient_light（聚合读取）与 device.set_volume / device.set_brightness /
device.set_ambient_light（单项写入），取回执 content[0].text 解析返回。零新增帧类型/
消息类型/REST 端点/数据库表；服务端对设备设置值零留存（无缓存、无落库、无文件写入），
每次取值/写入都实时下发指令、即时返回（按需拉取 + 响应回填口径，INV-2）。

回包解析口径（API-2）：整型回执为十进制整数字符串（如 "80"），可能带 " (default)"
后缀（设备端未显式设置时标注，解析时剥除）；氛围灯回执为 "<r>,<g>,<b>" 三段文本。
解析失败 / 越界 / 缺 text ⇒ ValueError，由端点层转失败态，不造值。
"""

import json
import re
from typing import TYPE_CHECKING

from config.logger import setup_logging

from .mcp_handler import call_mcp_tool

if TYPE_CHECKING:
    from core.connection import ConnectionHandler

TAG = __name__
logger = setup_logging()

# 设备端工具为 device.get_volume 等；call_mcp_tool 的 has_tool 按客户端内
# sanitize 后的键检索（与 LLM 执行路径 mcp_executor 同一口径），下发帧经
# 既有 name_mapping 映射回原始名。本模块只传 sanitize 键，不碰映射机制。
VOLUME_TOOL_NAME = "device_get_volume"
BRIGHTNESS_TOOL_NAME = "device_get_brightness"
AMBIENT_LIGHT_TOOL_NAME = "device_get_ambient_light"
SET_VOLUME_TOOL_NAME = "device_set_volume"
SET_BRIGHTNESS_TOOL_NAME = "device_set_brightness"
SET_AMBIENT_LIGHT_TOOL_NAME = "device_set_ambient_light"
# 聊天输出语言写入（20261121_ai-settings-relocate，embedded2-api §1.25）：
# 设备端写 NVS language 键并回执确认值（zh/en 字符串）
SET_LANGUAGE_TOOL_NAME = "device_set_language"

# 设备回执可能携带尾注：" (default)"（get 未显式设置）与 " (light=applied|not-lit|
# no-lamp|failed)"（set_ambient_light 硬件生效状态标注，xiaozhi_app.cc 交付实现；
# 20261122 两维度改写：held:session 废止、新增 not-lit＝灯未点亮仅更新亮度系数）。
# 数值本体在标注之前，解析前统一剥除尾注（真实链路 IT-9 回归：QEMU 真机回执格式）。
_ANNOTATION_SUFFIX_RE = re.compile(r"\s*\([^()]*\)\s*$")


def _strip_annotation(text: str) -> str:
    """剥除回执尾部 " (...)" 标注后缀（default / light=… 等），返回数值本体。"""
    return _ANNOTATION_SUFFIX_RE.sub("", text).strip()


async def fetch_device_settings(
    conn: "ConnectionHandler", mcp_client, *, timeout: int = 30
) -> dict:
    """按需聚合读取设备当前音量 / 亮度 / 氛围灯 RGB 真值（AC-18 承载实现）。

    依次调用三个读取工具各 1 次（await 串行）；任一失败即向上抛、不造值、
    不部分返回（AC-18 / AC-23）。方言设备端工具未落地（批 3 升级点，INV-6），
    本函数不读取方言。

    Args:
        conn: 设备连接上下文。
        mcp_client: 该连接的设备端 MCP 客户端（须已就绪且含三个读取工具）。
        timeout: 透传既有 call_mcp_tool 的等待超时（秒）；默认 30 沿用既有口径。

    Returns:
        {"volume": int, "brightness": int, "rgb": {"r": int, "g": int, "b": int}}。

    Raises:
        RuntimeError: MCP 客户端未就绪 / 设备不在线 / 回执 isError（既有口径透传）。
        ValueError: 工具不存在（既有口径）；回执文本缺失或无法解析。
        TimeoutError: 回执超时（既有 30s 默认）。
    """
    volume_text = await call_mcp_tool(
        conn, mcp_client, VOLUME_TOOL_NAME, "{}", timeout=timeout
    )
    volume = _parse_int_text(volume_text, label="音量")

    brightness_text = await call_mcp_tool(
        conn, mcp_client, BRIGHTNESS_TOOL_NAME, "{}", timeout=timeout
    )
    brightness = _parse_int_text(brightness_text, label="亮度")

    rgb_text = await call_mcp_tool(
        conn, mcp_client, AMBIENT_LIGHT_TOOL_NAME, "{}", timeout=timeout
    )
    r, g, b = _parse_rgb_text(rgb_text)

    logger.bind(tag=TAG).info(
        f"聚合读取设备设置成功: volume={volume}, brightness={brightness}, rgb=({r},{g},{b})"
    )
    return {"volume": volume, "brightness": brightness, "rgb": {"r": r, "g": g, "b": b}}


async def set_device_volume(
    conn: "ConnectionHandler", mcp_client, v: int, *, timeout: int = 30
) -> int:
    """下发音量写入并返回设备回包确认值（AC-1/AC-2；确认值以设备回执为准）。"""
    raw_text = await call_mcp_tool(
        conn, mcp_client, SET_VOLUME_TOOL_NAME, json.dumps({"volume": int(v)}), timeout=timeout
    )
    value = _parse_int_text(raw_text, label="音量")
    logger.bind(tag=TAG).info(f"设置设备音量成功，设备确认值: {value}")
    return value


async def set_device_brightness(
    conn: "ConnectionHandler", mcp_client, v: int, *, timeout: int = 30
) -> int:
    """下发亮度写入并返回设备回包确认值（AC-4；确认值以设备回执为准）。"""
    raw_text = await call_mcp_tool(
        conn, mcp_client, SET_BRIGHTNESS_TOOL_NAME, json.dumps({"brightness": int(v)}), timeout=timeout
    )
    value = _parse_int_text(raw_text, label="亮度")
    logger.bind(tag=TAG).info(f"设置设备亮度成功，设备确认值: {value}")
    return value


async def set_device_ambient_light(
    conn: "ConnectionHandler", mcp_client, r: int, g: int, b: int, *, timeout: int = 30
) -> tuple:
    """下发氛围灯 RGB 三通道整体写入并返回设备回包确认值三元组（AC-7/AC-8）。"""
    raw_text = await call_mcp_tool(
        conn,
        mcp_client,
        SET_AMBIENT_LIGHT_TOOL_NAME,
        json.dumps({"r": int(r), "g": int(g), "b": int(b)}),
        timeout=timeout,
    )
    value = _parse_rgb_text(raw_text)
    logger.bind(tag=TAG).info(f"设置设备氛围灯成功，设备确认值: ({value[0]},{value[1]},{value[2]})")
    return value


async def set_device_language(
    conn: "ConnectionHandler", mcp_client, language: str, *, timeout: int = 30
) -> str:
    """下发聊天输出语言写入并返回设备回包确认值（AC-10/AC-12，embedded2-api §1.25）。

    设备端校验 zh/en 后写 NVS language 键并回执确认值字符串；非法值由设备端拒绝
    （服务端端点层已先行清单校验，双重防护）。确认值以设备回执为准，不造值。
    """
    raw_text = await call_mcp_tool(
        conn, mcp_client, SET_LANGUAGE_TOOL_NAME, json.dumps({"language": str(language)}), timeout=timeout
    )
    confirmed = (raw_text or "").strip() if isinstance(raw_text, str) else ""
    if not confirmed:
        raise ValueError("语言设置回执文本缺失，无法确认")
    logger.bind(tag=TAG).info(f"设置设备聊天输出语言成功，设备确认值: {confirmed}")
    return confirmed


def _parse_int_text(raw_text, *, label: str = "数值") -> int:
    """把整型回执文本解析为 0–100 整数；缺失/非整数/越界 ⇒ ValueError，不返回半成品数值。

    设备端整型回执经 std::to_string 序列化（mcp_tool.cc），content[0].text 为纯整数
    字符串（如 "80"）；未显式设置时设备端追加 " (default)" 标注（get_brightness 等），
    解析前剥除尾注。
    """
    if not isinstance(raw_text, str) or not raw_text.strip():
        raise ValueError(f"{label}回执文本缺失，无法解析: {raw_text!r}")
    text = _strip_annotation(raw_text.strip())
    try:
        value = int(text)
    except (TypeError, ValueError):
        raise ValueError(f"{label}回执文本无法解析为整数: {raw_text!r}")
    if not 0 <= value <= 100:
        raise ValueError(f"{label}回执值超出 0–100 范围: {value}")
    return value


def _parse_rgb_text(raw_text) -> tuple:
    """把 "<r>,<g>,<b>" 回执文本解析为三通道 0–255 三元组；缺失/段数不符/越界 ⇒ ValueError。

    设备端氛围灯回执为三段十进制整数逗号拼接（xiaozhi_app.cc 已交付实现），可追加
    " (default)" 或 " (light=applied|not-lit|no-lamp|failed)" 标注，解析前剥除
    尾注（真实固件 set 回执携带 light 硬件生效状态，数值本体在标注之前）。
    """
    if not isinstance(raw_text, str) or not raw_text.strip():
        raise ValueError(f"氛围灯回执文本缺失，无法解析: {raw_text!r}")
    text = _strip_annotation(raw_text.strip())
    parts = text.split(",")
    if len(parts) != 3:
        raise ValueError(f"氛围灯回执文本须为三段 r,g,b: {raw_text!r}")
    channels = []
    for part in parts:
        try:
            value = int(part.strip())
        except (TypeError, ValueError):
            raise ValueError(f"氛围灯回执通道无法解析为整数: {raw_text!r}")
        if not 0 <= value <= 255:
            raise ValueError(f"氛围灯回执通道值超出 0–255 范围: {raw_text!r}")
        channels.append(value)
    return (channels[0], channels[1], channels[2])
