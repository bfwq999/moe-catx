"""设备端 MCP 工具清单缓存（specs/mcp REQ-15 / REQ-16，2026-10-18 增量）。

背景：MCP 工具清单由设备在连接握手（hello）时同步上报（REQ-12），服务端按设备标识
**进程内缓存**、跨连接复用，不再每次连接都反向向设备索取（initialize + tools/list）。

约束：
- 仅进程内内存缓存（用户裁定）：服务重启即失效，由下次连接的 hello 上报重建；不落库；
- 每次收到上报即**覆写**更新，以最近一次为准（REQ-16）；
- 未携带清单的连接回退既有 initialize / tools/list 索取路径（REQ-17，见 helloHandle）。

口径同源：`normalize_reported_tools` 与 `MCPClient.add_tool` 共用同一套 sanitize 名称映射
与 inputSchema 归一化规则（REQ-13），保证「hello 上报」与「tools/list 索取」两条路径
产出完全一致的工具集合。
"""

import threading
import time
from typing import Dict, Optional, Tuple

from core.utils.util import sanitize_tool_name

TAG = __name__


def normalize_reported_tools(tools_data: list) -> Tuple[Dict[str, dict], Dict[str, str]]:
    """把上报的工具清单规范化为 (tools, name_mapping)。

    口径与 `MCPClient.add_tool` 逐字段一致：
    - tools: sanitized_name -> 规范化 tool_data（name / description / inputSchema）；
    - name_mapping: sanitized_name -> 设备侧原始工具名（tools/call 时回译）；
    - inputSchema 归一化：缺 type 补 "object"、缺 properties/required 补空集合，
      required 仅保留字符串元素。
    """
    tools: Dict[str, dict] = {}
    name_mapping: Dict[str, str] = {}
    if not isinstance(tools_data, list):
        return tools, name_mapping
    for tool_data in tools_data:
        if not isinstance(tool_data, dict):
            continue
        name = tool_data.get("name", "")
        if not name:
            continue
        description = tool_data.get("description", "")
        input_schema = {"type": "object", "properties": {}, "required": []}
        if "inputSchema" in tool_data and isinstance(tool_data["inputSchema"], dict):
            schema = tool_data["inputSchema"]
            input_schema["type"] = schema.get("type", "object")
            input_schema["properties"] = schema.get("properties", {})
            input_schema["required"] = [
                s for s in schema.get("required", []) if isinstance(s, str)
            ]
        sanitized_name = sanitize_tool_name(name)
        tools[sanitized_name] = {
            "name": name,
            "description": description,
            "inputSchema": input_schema,
        }
        name_mapping[sanitized_name] = name
    return tools, name_mapping


class DeviceMcpToolCache:
    """进程内按设备标识缓存 MCP 工具清单（线程安全）。"""

    _instance: Optional["DeviceMcpToolCache"] = None
    _instance_lock = threading.Lock()

    def __init__(self) -> None:
        self._lock = threading.Lock()
        # device_id -> {"tools": {...}, "name_mapping": {...},
        #               "tools_raw": [原始上报], "updated_at": float}
        self._entries: Dict[str, dict] = {}

    @classmethod
    def instance(cls) -> "DeviceMcpToolCache":
        # 双检锁单例（进程内唯一缓存）。
        if cls._instance is None:
            with cls._instance_lock:
                if cls._instance is None:
                    cls._instance = cls()
        return cls._instance

    def get(self, device_id: str) -> Optional[dict]:
        """取该设备最近一次上报的缓存；不存在返回 None。"""
        if not device_id:
            return None
        with self._lock:
            entry = self._entries.get(device_id)
            return dict(entry) if entry is not None else None

    def update(self, device_id: str, tools_data: list) -> dict:
        """收到一次上报：规范化后**覆写**该设备缓存（REQ-16），返回规范化结果。"""
        if not device_id:
            return {"tools": {}, "name_mapping": {}, "tools_raw": []}
        tools, name_mapping = normalize_reported_tools(tools_data)
        entry = {
            "tools": tools,
            "name_mapping": name_mapping,
            "tools_raw": list(tools_data) if isinstance(tools_data, list) else [],
            "updated_at": time.time(),
        }
        with self._lock:
            self._entries[device_id] = entry
        return entry

    def clear(self) -> None:
        """清空全部缓存（测试用）。"""
        with self._lock:
            self._entries.clear()
