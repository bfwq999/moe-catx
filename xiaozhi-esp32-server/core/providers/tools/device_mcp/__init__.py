"""设备端MCP工具模块"""

from .mcp_client import MCPClient
from .mcp_tool_cache import DeviceMcpToolCache, normalize_reported_tools
from .mcp_handler import (
    send_mcp_message,
    handle_mcp_message,
    send_mcp_initialize_message,
    send_mcp_tools_list_request,
    call_mcp_tool,
)
from .mcp_executor import DeviceMCPExecutor
from .volume_fetch import fetch_device_volume
# 服务端 MCP 工具 self.reminder.add（moecat-remind C-7）：与本文件内 self.alarm.*
# 设备工具族同处 device_mcp 域的注册出口；导入即经 @register_function 登记到
# 对话侧函数注册表（all_function_registry），供小智 LLM function call 调用。
from .reminder_tool import MCP_REMINDER_ADD_TOOL, self_reminder_add  # noqa: F401,E402

__all__ = [
    "MCPClient",
    "DeviceMcpToolCache",
    "normalize_reported_tools",
    "send_mcp_message",
    "handle_mcp_message",
    "send_mcp_initialize_message",
    "send_mcp_tools_list_request",
    "call_mcp_tool",
    "DeviceMCPExecutor",
    "fetch_device_volume",
    "MCP_REMINDER_ADD_TOOL",
    "self_reminder_add",
]
