# 接口设计：xiaozhi-esp32-server 子工程 · mcp 组件（现状）

- 契约来源：本文件即服务端「工具清单随握手上报受理 / 按设备缓存 / 回退」接口契约的定义处（设备侧产出看 `xiaozhi-esp32-embedded2-api.md`；缓存结构看 `data-model.md` §5）。
- 落点：`xiaozhi-esp32-server/core/handle/helloHandle.py`（`handleHelloMessage` 受理分支）、`core/providers/tools/device_mcp/mcp_tool_cache.py`（缓存 + 纯函数）、`core/providers/tools/device_mcp/mcp_client.py`（`adopt_tools`）、`core/providers/tools/device_mcp/mcp_handler.py`（`MCPClient` 单一导入）。
- 边界：hello 报文的解析/拍平（`{**msg_json, **payload}` 把 `mcp_tools` 提到顶层）归 `specs/specs/xiaozhi-service/`（REQ-48，入口零改动）；本组件仅承载清单受理与缓存行为。

## 1. 对外契约接口

### `DeviceMcpToolCache`（`mcp_tool_cache.py`）—— 进程内按设备缓存  [覆盖 AC-15, AC-16]  [稳定性：契约不变]
- `instance()`：进程内单例（锁保护 dict）
- `get(device_id) -> dict | None`：命中返回 `{tools, tools_raw, name_mapping, updated_at}`
- `update(device_id, tools_data) -> dict`：`normalize_reported_tools` 规范化后**整段覆写**、返回规范化结果
- `clear()`：测试用
- key = `conn.device_id or conn.session_id`（device-id 头缺失回落会话标识，AC-16③）
- 兼容策略：仅进程内内存，服务重启即失效、下次连接重新取得（用户拍板不落库）
- 变更记录：
  - `20261018_mcp` 新增（REQ-15/16）
  - `20261020_mcp` 迁移登记

### `normalize_reported_tools(tools_data) -> (tools, name_mapping)`（纯函数）  [覆盖 AC-18③]  [稳定性：契约不变]
- 语义：sanitize 工具名映射 + inputSchema 归一化（缺 `properties`/`required` 补默认），口径与 `MCPClient.add_tool` 逐条一致（同源 REQ-13）
- 可测：纯函数直接断言（AC-18③ 双路径比对）
- 变更记录：
  - `20261018_mcp` 新增（REQ-13/20）；`20261020_mcp` 迁移登记

### `MCPClient.adopt_tools(tools_data)`（`mcp_client.py`）—— 批量采纳就绪  [覆盖 AC-15, AC-16]  [稳定性：契约不变]
- 语义：入口即调 `normalize_reported_tools`（与缓存 update 同一纯函数，偏差⑤=D9-C）→ 批量装配工具 + 描述内工具名替换（复用私有方法，与 tools/list 路径共用）→ `set_ready(True)`
- 差异：相对 tools/list 逐条 `add_tool` 仅多**批量入口**，不改归一化口径
- 变更记录：
  - `20261018_mcp` 新增（REQ-12/15）；`20261020_mcp` 迁移登记（落点修正见偏差③=D9-A）

### `handleHelloMessage(conn, message)` 受理分支（`helloHandle.py`）  [覆盖 AC-15, AC-16, AC-17]  [稳定性：契约不变]
- 入参：拍平后的 hello `msg_json`；出参：无（副作用：设 `conn.mcp_client` + 刷新可见性）
- 三分支（字段存在性协商）：
  ```
  device_id = conn.device_id or conn.session_id
  reported  = msg_json.get("mcp_tools")
  ① isinstance(reported, list) and reported:      # 上报命中
        DeviceMcpToolCache.update(device_id, reported)
        conn.mcp_client = MCPClient(); await adopt_tools(reported)      # ready，不发 initialize
  ② elif cached := cache.get(device_id) is not None: # 缓存命中
        conn.mcp_client = MCPClient(); await adopt_tools(cached["tools_raw"])  # ready，不发 initialize
  ③ elif features.get("mcp"):                      # 未上报且无缓存 ⇒ 既有回退
        conn.mcp_client = MCPClient(); create_task(send_mcp_initialize_message(conn))  # 零改动
  # 采纳后 func_handler 就绪则 refresh_tools() + current_support_functions()（与 tools/list 同调用）
  ```
- 失败语义：`mcp_tools` 缺失/空 list/非 list ⇒ 走回退（不断联，AC-17/REQ-19）；device-id 缺失 ⇒ key 回落 session_id（AC-16③）
- 兼容策略：单侧升级不断联——服务端忽略未知字段即等价回退路径；`DeviceMCPExecutor.get_tools()` 实时读 `conn.mcp_client`，hello 早于 func_handler 就绪亦天然包含（就绪提前 REQ-18）
- 变更记录：
  - `20261018_mcp` 新增三分支（REQ-12/15/16/17/18）；`20261020_mcp` 迁移登记

## 2. 跨接口/全局流程

### 2.1 上报 → 缓存 → 复用/回退（现状）  [覆盖 AC-15, AC-16, AC-17]
- 首次上报（①）⇒ 建缓存 + adopt 就绪；同设备后续不带清单连接（②）⇒ adopt 缓存、零 initialize 往返；再次上报不同清单（①）⇒ 整段覆写、旧项不残留（REQ-16）；全新设备不带（③）⇒ 既有 initialize/tools/list。进程重启缓存清空、下次连接重建（§1 兼容策略）。

## 3. 内部模块边界说明（非对外契约）

- `mcp_handler.py` 不再重复定义 `MCPClient`，改 `from .mcp_client import MCPClient` 单一事实源（偏差③=D9-A 修复既有分叉）；`_apply_description_renames` 等私有方法为两路径共用渲染。

## 4. 偏差与对齐记录

- **偏差①（2026-10-18，回退路径测试替身 = 原 D9-B）**：回退分支（initialize）既有实现读 `conn.config["server"]["auth_key"]` / `conn.headers["device-id"]`（`send_mcp_initialize_message`），故 pytest 替身 conn 需提供 `config` 与 `headers`、并在断言前让出事件循环（`_drain_tasks` 驱动 `create_task`）。均为测试替身补全，产品行为零变更。
- **偏差②（2026-10-18，采纳入口归一化 = 原 D9-C）**：设计原文 `adopt_tools` 为「批量 add_tool」；实现改为入口即调 `normalize_reported_tools`（与缓存 update 同一纯函数），保证 hello 上报路径与 tools/list 路径 inputSchema 归一化逐字段一致（AC-18③ 双路径比对）。
- **偏差③（2026-10-18，重复 MCPClient 死类清除 = 原 D9-A）**：实现期发现 `mcp_handler.py` 内有一份与 `mcp_client.py` 完全重复的 `MCPClient` 死类（历史遗留，包级 `__init__` 实际导出 `mcp_client.py` 版本）；`adopt_tools` 首次误加到副本致 `AttributeError`，经测试暴露后删除副本、改单一导入，`adopt_tools`/`_apply_description_renames` 落在真正使用的 `mcp_client.py`。**属既有分叉修复**（非本 spec 引入），使两路径口径共用有唯一落点。
- **偏差④（2026-10-20，迁移对齐 · 边界回链）**：核对确认服务端入口拍平归 xiaozhi-service REQ-48、hello 多源载荷注入归 transport REQ-17~22；本组件三处接口引用 `specs/specs/xiaozhi-service/`、`specs/specs/transport/` 新路径（迁移时索引指向随旧 `specs/transport`/`specs/xiaozhi-service` 更新，本文件不重复定义被引用契约）。
- 观察项：`tests/test_mcp_hello_tools.py` 2026-10-18 轮记「新增 11/11 PASS、全量 141 passed 不回归」为历史留档事实；本轮不执行 pytest，函数计数与 parametrized 收集数差异以历史留档为准（见 review）。
