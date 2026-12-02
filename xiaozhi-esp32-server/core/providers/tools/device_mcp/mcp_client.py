"""设备端MCP客户端定义"""

import asyncio
import time
from concurrent.futures import Future
from core.utils.util import sanitize_tool_name
from config.logger import setup_logging

TAG = __name__
logger = setup_logging()

# 半开连接可疑冷却期（秒）：MCP 调用超时未回执后，该连接被标记为可疑并在此期间
# 被 select_device_connection 跳过，避免每次请求都傻等 30s；连接一旦回执即证伪
# （resolve_call_result 清标记）。冷却期过后会重新探测，平衡"偶发抖动"与"死连接
# 快速失效"。
MCP_SUSPECT_COOLDOWN_SECONDS = 120


class MCPClient:
    """设备端MCP客户端，用于管理MCP状态和工具"""

    def __init__(self):
        self.tools = {}  # sanitized_name -> tool_data
        self.name_mapping = {}
        self.ready = False
        self.call_results = {}  # To store Futures for tool call responses
        self.next_id = 1
        self.lock = asyncio.Lock()
        self._cached_available_tools = None  # Cache for get_available_tools
        self.suspect_until = 0.0  # 半开连接可疑截止时间戳（time.monotonic）；0 表示未可疑

    def has_tool(self, name: str) -> bool:
        return name in self.tools

    def get_available_tools(self) -> list:
        # Check if the cache is valid
        if self._cached_available_tools is not None:
            return self._cached_available_tools

        # If cache is not valid, regenerate the list
        result = []
        for tool_name, tool_data in self.tools.items():
            function_def = {
                "name": tool_name,
                "description": tool_data["description"],
                "parameters": {
                    "type": tool_data["inputSchema"].get("type", "object"),
                    "properties": tool_data["inputSchema"].get("properties", {}),
                    "required": tool_data["inputSchema"].get("required", []),
                },
            }
            result.append({"type": "function", "function": function_def})

        self._cached_available_tools = result  # Store the generated list in cache
        return result

    async def is_ready(self) -> bool:
        async with self.lock:
            return self.ready

    async def set_ready(self, status: bool):
        async with self.lock:
            self.ready = status

    async def add_tool(self, tool_data: dict):
        async with self.lock:
            sanitized_name = sanitize_tool_name(tool_data["name"])
            self.tools[sanitized_name] = tool_data
            self.name_mapping[sanitized_name] = tool_data["name"]
            self._cached_available_tools = (
                None  # Invalidate the cache when a tool is added
            )

    def _apply_description_renames(self):
        """把工具描述中的原始工具名替换为 sanitize 后的名称（调用方须持有锁）。

        与 tools/list 逐条 add_tool 路径共用同一口径（REQ-13：两条路径产出一致）。
        """
        for tool_data in self.tools.values():
            if "description" not in tool_data:
                continue
            description = tool_data["description"]
            for sanitized_name, original_name in self.name_mapping.items():
                description = description.replace(original_name, sanitized_name)
            tool_data["description"] = description

    async def adopt_tools(self, tools_data: list):
        """批量采纳工具清单（hello 上报 / 缓存命中路径）并置就绪。

        归一化口径（sanitize / inputSchema / 描述名替换）与逐条 add_tool 完全共用
        （REQ-13：两条路径产出一致），差异仅在**批量入口**；随后置 ready
        （工具一经受理即可供调用，无需额外索取往返，REQ-18）。
        """
        # 延迟导入避免循环依赖（mcp_tool_cache 不依赖本模块，仅为分层清晰）。
        from .mcp_tool_cache import normalize_reported_tools

        tools, name_mapping = normalize_reported_tools(tools_data)
        async with self.lock:
            for sanitized_name, tool_data in tools.items():
                self.tools[sanitized_name] = tool_data
                self.name_mapping[sanitized_name] = name_mapping[sanitized_name]
            self._apply_description_renames()
            self._cached_available_tools = None
            self.ready = bool(self.tools)

    async def get_next_id(self) -> int:
        async with self.lock:
            current_id = self.next_id
            self.next_id += 1
            return current_id

    async def register_call_result_future(self, id: int, future: Future):
        async with self.lock:
            self.call_results[id] = future

    async def resolve_call_result(self, id: int, result: any):
        async with self.lock:
            if id in self.call_results:
                future = self.call_results.pop(id)
                if not future.done():
                    future.set_result(result)
            # 收到任意回执 ⇒ 连接存活，解除可疑标记（半开连接已证伪）
            self.suspect_until = 0.0

    async def reject_call_result(self, id: int, exception: Exception):
        async with self.lock:
            if id in self.call_results:
                future = self.call_results.pop(id)
                if not future.done():
                    future.set_exception(exception)

    async def cleanup_call_result(self, id: int):
        async with self.lock:
            if id in self.call_results:
                self.call_results.pop(id)

    async def mark_suspect(self, cooldown: float = MCP_SUSPECT_COOLDOWN_SECONDS):
        """标记本连接为可疑（半开）：最近一次 MCP 调用超时未回执。

        冷却期内 select_device_connection 会跳过该连接，避免反复 30s 挂死；
        若连接实际存活，下一次成功回执（resolve_call_result）会清掉标记。
        """
        async with self.lock:
            self.suspect_until = max(self.suspect_until, time.monotonic() + cooldown)

    async def is_suspect(self) -> bool:
        """是否已处于可疑冷却期（半开连接）。"""
        async with self.lock:
            return time.monotonic() < self.suspect_until
