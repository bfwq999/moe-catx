# design.md — screen-brightness 技术主纲（现状口径）

> 本份是组件技术方案之纲（结论 + 理由），其余设计份是它某一片面的详展；需求判定见 `spec.md`，符号级契约见 `data-model.md` / `xiaozhi-esp32-embedded2-api.md`，跨单元断言见 `integration-test.md`，验证命令见 `quickstart.md`。
>
> **基线符合性：通过（20261106_split-device-settings · 冻结前已核，冻结后复检）**——按 constitution I-5，三个目标子工程 `AGENTS.md` 均无「跨工程基线（CB）」小节，故只核对工程特有条款与 `docs/`：`xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向 `main → board → framework`；事件归属；声明入 `include/`、裸名引用；可测性优先抽零依赖纯函数；L1 统一入口；QEMU 端口 5590–5599、禁 5555/5557）与 `docs/storage.md`（统一存储门面先 Init 后取用、失败仅降级不阻断）；`xiaozhi-esp32-server/AGENTS.md`（异步优先；pytest 分层 L1/L2/L3；断言证据说话；DB 迁移前向-only——**本批零表变更**）；`xiaozhi-esp32-mobile/AGENTS.md`（现行网络唯一出口经统一请求封装、页面零直接 fetch——**本批零前端改动，仅登记供批 2 引用**）。本方案复用既有能力，零新帧、零新表、零新等待机制，逐条不违。

> **SPEC 增量日志**
> - 2026-11-06 [设计→需求] `D-CHA-02` · **done** · 首轮建立本组件设计份；原因：用户把屏幕亮度拆为独立 spec 并拍板「复用既有能力通道 + 各自独立持久化键」；变更项：§1 方案之纲、§2 上下文、§3 复用举证、§4 批次边界；关联 AC：AC-1~7；batchId：`20261106_split-device-settings-B1`；对端需求份回写结果：`spec.md` 顶部 `F-CHA-01` + F-1/AC-1~7。
> - 2026-11-07 [设计→需求] `D-CHA-03` · **done** · 机制表述补正（文档-only，零代码，AC 判定零改动）：按用户纠偏（用户指出 spec 未写明 MCP 与「通过 WebSocket 获取设备亮度接口」），把「设备能力工具 / 能力帧」补正为 MCP over WebSocket 代码事实——两工具即 MCP 工具（`device.set_brightness` / `device.get_brightness`），工具清单随 hello `mcp_tools` 上报，调用走 WS 既有 `"mcp"` 消息类型（JSON-RPC `tools/call`），服务端经既有 `call_mcp_tool` 代调；机制仍是既有实现零新增；对端 `spec.md` `F-CHA-02`。
> - 2026-11-08 [设计→需求] `D-CHA-04` · **done** · 硬件边界升级（文档-only，代码随各板 worktree 落）：按用户要求「每个硬件真调亮度」，在框架抽象层加 `SetBrightness`/`BrightnessIsReal` 并由三板按硬件能力实做（Waveshare 0x51 / MOE LEDC PWM / QEMU 像素增益仿真）；对端 `spec.md` `F-CHA-03`。

## 1. 技术方案之纲

- **状态归属**：屏幕亮度是本组件唯一持有的设备端状态，写入**专属独立键**，不与其他两数值共用键、不落任何统一设置对象；服务端只代调与回传、零留存。理由：用户明确「各自键、不统一 settings」，且共享设置模型会让三个独立聚合根退化为一张表（AC-3/AC-6）。 [← 20261106_split-device-settings]
- **通道复用**：两个入口（小智直调 / 移动端经服务端代调）**共用同一批 MCP 工具**（`device.set_brightness` / `device.get_brightness`），物理链路是既有 **MCP over WebSocket**：工具清单随 hello 的 `mcp_tools` 字段上报，调用收发走 WS 上既有 `"mcp"` 消息类型（JSON-RPC `tools/call`）；服务端沿用现成的 `call_mcp_tool` 请求-响应与超时，不新增帧类型、不新增等待表、不新增超时策略。理由：as-built 已有完整 MCP Server（`components/framework/mcp/`）与服务端 MCP 代调（`core/providers/tools/device_mcp/mcp_handler.py` 的 Future + 超时 + pending map），另起一套必然双轨漂移且属用户未确认的夹带机制（I-4.3.1 ①；AC-1/AC-6）。 [← 20261106_split-device-settings · D-CHA-03]
- **读写闭环**：写入＝校验 → 写持久化键 → 更新设备侧状态 → 回执实际值；读取＝读设备侧状态（未恢复时先恢复）→ 回执真值。启动自动恢复上次值，键缺失回落明确默认值而非 0 冒充真值（AC-2/AC-4）。 [← 20261106_split-device-settings]
- **硬件边界**：板级百分比背光链路由 20261108 升级实现（方案A）——框架 `DisplayDevice::SetBrightness(int)` + `BrightnessIsReal()` 抽象，逐板按自身硬件实做：Waveshare AMOLED(CO5300) 经 0x51 寄存器真实渐变、MOE(GC9B72) 经 LEDC PWM 驱动 GPIO2 真实渐变、QEMU 虚拟面板无真实背光硬件故按帧缓冲像素增益仿真并诚实标注（`BrightnessIsReal()` 返回 false）；真调且诚实标注，板级不支持时的理论态降级不阻断（AC-5/5a~5c）。 [← 20261108_screen-brightness-hw]
- **不建的份**：本批服务端与移动端零改动，故**不建** `xiaozhi-esp32-server-api.md` 与 `xiaozhi-esp32-mobile-ui.md`；服务端聚合接口、移动端入口与既有 `moecat-ai` 重写统一归批 2，本份只登记依赖、不复制其契约（I-4.5）。 [← 20261106_split-device-settings]
- **平台配置**：本需求不涉及实体 / 字段 / 视图 / 字典 / 菜单等低代码平台配置要素（服务端零表变更、移动端零页面；设备端键值属固件存储而非平台数据模型），vp-config 设计前置查询与 implement 落库发布**均不适用**。 [← 20261106_split-device-settings]

## 2. 技术上下文

| 项 | 结论 |
| --- | --- |
| 主要依赖 | 设备端统一存储门面（既有）、设备端 MCP Server（既有 `components/framework/mcp/`，hello `mcp_tools` 上报 + `"mcp"` 消息类型收发）、服务端 MCP 代调（既有 `mcp_handler.call_mcp_tool` 请求-响应与超时）；本批零新增第三方依赖 |
| 验证层次 | 设备端 L1 host 纯逻辑（取值校验 / 键读写映射）+ L1 组件级 QEMU（设备侧真实读写）；服务端 L1 pytest（回执映射）；跨端链由 IP-1 承接 |
| 约束 | 依赖方向零逆流；框架零业务语义；存储失败仅降级不阻断；服务端零留存；零新增消息类型 |
| 规模 | 批 1/3：仅设备端三个数值之一；不含服务端聚合、移动端界面、方言 |

## 3. 复用举证（零自研基础设施）

| 触发点 | 为什么不需要新机制 | 被否方案与理由 |
| --- | --- | --- |
| 数值传输与请求-响应 | 既有 MCP over WebSocket 通道（hello `mcp_tools` 上报 + `"mcp"` 消息类型 + 服务端 `call_mcp_tool` 的 Future/超时/pending map）已贯通「服务端问设备并等回复」 | 新增独立设置帧类型＋自建 correlation/等待/超时：与既有 MCP 通道双轨并存、回归面大，且属用户未确认的新同步策略 |
| 持久化 | 统一存储门面已有类型化整型读写与自动提交、失败降级 | 自建键值封装或统一设置对象：前者重复造轮子，后者违反「各自键、不统一 settings」 |
| 获取方法 | 既有 MCP 读取型工具形态可直接扩展，无需新协议 | 靠设备主动上报让服务端缓存：与「服务端零留存、主动拉取」口径冲突（批 2 聚合接口亦按拉取） |

## 4. 批次边界与跨批依赖

- 批 1（本组件）：数值状态、独立键、双入口读写、获取方法、本地验证。
- 批 2：`moecat-ai` 重写为薄编排 + 服务端聚合接口（一次返回三值）+ 移动端入口；以本组件冻结的读写契约为输入。
- 批 3：方言 get/set 骨架（暂不实现）。
- 跨批口径遗留：服务端「一次返回三值」是否算被禁的统一 settings（U-6）、方言目标组件 ID（U-7）、移动端范围（U-8）均在对应批次确认区裁定，本批只登记不裁定。

**变更记录**
- 20261106_split-device-settings 首轮建份（`D-CHA-02`）：方案之纲五条、技术上下文、复用举证、批次边界；本轮文档定稿，契约已冻结（2026-11-06）。
- 2026-11-07（`D-CHA-03`）：机制表述补正为 MCP over WebSocket（§1 通道复用 / §2 主要依赖 / §3 复用举证）；文档-only，零代码，AC 判定零改动。
- 2026-11-08（`D-CHA-04`）：硬件边界升级为逐板真调/仿真（§1 硬件边界）；文档-only，代码随各板 worktree 落；对端 `spec.md` `F-CHA-03`。
