# 集成测试设计：moecat-ai（三端链路 · 跨单元耦合）

> 公共一份、按 `## 子工程：<子工程ID>` 分节，跨端场景进 `## 跨子工程`。本份是 ③ IMPLEMENT 写集成测试的唯一输入、阶段 C 判「集成点是否接住」的依据；单元测试不在本份（一律从 `spec.md` 每条 AC 派生、测试名带 AC 号、`grep` 可定位）。
> **状态**：**frozen（契约冻结 2026-11-07，闭环轮 TC-CHA-07：矩阵按「按需拉取 + 响应回填」口径重排为 IP-1~IP-8 / IT-1~IT-8，缺口 0）**；⑤ 验收纠偏回流轮 TC-CHA-08（2026-11-07）：IP-5 只读断言由「显示离线提示」改为「只读视觉 + 零状态文案」，矩阵缺口仍为 0；真实链路轮 TC-CHA-09（2026-11-08）：新增 IP-9 / IT-9【真实链路档】并实跑回填，缺口仍为 0。
> **回链**：`TC-CHA-06`（纠偏轮）→ `TC-CHA-07`（闭环轮改写）→ `TC-CHA-09`（真实链路档，落实 FB-20261107-it-real-link-tier 双档口径与 specify skill `references/integration-test.md` §5.3）。

## 1. 分工与边界

- **单元测试**：从 `spec.md` 每条 AC 派生（AC-1~AC-27），测试名带 AC 号、`grep 'AC-18'` 可定位；本份不登记、不维护用例清单。
- **本份测什么**：跨单元耦合——端点参数 → 设备工具调用的转写契约（TBL-4.F-6）、设备回包文本 → `data` 载荷的解析契约（TBL-4.F-1~F-5）、响应 → 分区 → 屏的逐跳下传、零存储在重进屏 / 重启重放下是否成立、时序（先进屏再取值、先写存储再回确认值）。
- **不测什么**：单控件边界与枚举校验（归单测）、界面观感与真实硬件生效（归 ⑤ UAT / INV-6 本期不做）、LLM 或音频链路（无关）。
- **谁跑**：③ IMPLEMENT 阶段 B 编码时不跑集成测试；阶段 C 交付闸门前按本份 `*IT` 实跑一次。
- **子工程分节**：`xiaozhi-esp32-server` / `xiaozhi-esp32-mobile` / 跨子工程。**`xiaozhi-esp32-embedded2` 零分节**——设备端存取契约已由 `20261106_split-device-settings` 批 1 交付并有 host 测试（`test/sound_volume|screen_brightness|ambient_light/`），本组件设备端零改动，集成测试以**设备连接桩回放已交付工具的真实回包文本格式**（`"60"` / `"100 (default)"` / `"10,20,30"` 等，见 `server-api.md` API-2）代替真机，消费契约由桩忠实回放（D-CHA-04 / CHK-2 口径）。
- **移动端契约归属**：`xiaozhi-esp32-mobile` 不设 `-api.md`；上行端点路径 / body 断言以 `xiaozhi-esp32-server-api.md` API-1 为准，分区与响应载荷以 `data-model.md` TBL-3 / TBL-4 为准，统一请求封装机制以 `moecat-app` 已冻结契约为准。
- **双档口径（强制，TC-CHA-09 起，详见 specify skill `references/integration-test.md` §5.3）**：本份 IT 分两档——**【装配链档·sim 回环】**（IP-1~IP-8 / IT-1~IT-8）：真实装配 + 设备桩 / sim 通道，验移动端消费义务与服务端装配契约（桩回放已交付回包格式），**不验真实设备产出**；**【真实链路档】**（IP-9 / IT-9）：对运行中的真实 `xiaozhi-esp32-server` + 真实 QEMU 固件设备（embedded2，六类 `device.*` 工具 + NVS 真源）+ 真实渲染 AIScreen（真实 fetch / 真实 Bearer JWT）验「服务端产出义务与三端真值一致」（SC-1 全链无桩）。凡「设备真值会是什么」类断言只归属 IT-9；IT-1~IT-8 不得宣称覆盖真实设备行为。

## 2. 集成点矩阵（硬门禁：缺口必须为 0）

| # | 单元 A ↔ 单元 B | 靠什么耦合 | 现状 | IT |
|---|---|---|---|---|
| IP-1 | HTTP set 端点 ↔ 默认设备解析 ↔ 设备写入工具 ↔ 确认值响应 | 入参夹紧 → `TBL-4.F-6` → 工具调用 → `TBL-4.F-2~F-4` | 本轮新增 | IT-1 |
| IP-2 | HTTP GET 聚合 ↔ 设备读取工具 ×3 ↔ 聚合响应 | 回包文本解析 → `TBL-4.F-1` | 本轮新增 | IT-2 |
| IP-3 | 端点参数校验 ↔ 失败态语义 ↔ 零落库 | `INVALID_PARAM`/`SERVER_ERROR`/`UNAUTHORIZED` 与调用数 0 | 本轮新增 | IT-3 |
| IP-4 | 屏控件事件 ↔ 统一请求封装 ↔ 端点参数 | 五路径 / body 字段 / 120ms 合并 / 无乐观更新 | 本轮新增 | IT-4 |
| IP-5 | 响应回填 ↔ 分区校验 ↔ 屏控件 | 响应 `data` → `TBL-3` → 逐跳下传 / 坏载荷不污染 / 离线只读 | 本轮新增 | IT-5 |
| IP-6 | 语言分区 ↔ 方言分支 ↔ 导航跳转 | 只读分区 → 渲染分支 | 本轮新增 | IT-6 |
| IP-7 | 移动端 ↔ 服务端 ↔ 设备桩 三端闭环（契约 fixture） | `TBL-4` 在三个转写点一致 | 本轮新增 | IT-7 |
| IP-8 | 服务端零存储 ↔ 重进屏 / 重启重放取值 | 无本地状态可用，只能靠按需拉取 | 本轮新增 | IT-8 |
| IP-9 | 移动端 ↔ 真实服务端 ↔ 真实设备（QEMU 真固件）三端闭环【真实链路档】 | 真实 HTTP/JWT → 真实按需拉取/转发 → 真实 NVS 真源 → 逐跳回填一致 | 真实链路轮新增（TC-CHA-09） | IT-9 |
| IP-10 | `device` 分区 `online` 在线沿 ↔ AI 域 `state` 事件只读登记 ↔ `fetchAiSettings()` ↔ `aiSettings.reachable` ↔ 三滑块只读视觉 | 设备后上线且页面常驻不重聚焦时，上线沿恰 1 次重取、成功才恢复可编辑、失败保持只读 | 本需求新增，未实现 | IT-10 |
| IP-11 | `devices` 镜像 `currentId` 切换 ↔ AI 域复位订阅 ↔ `aiSettings` 初始态 ↔ 逐设备在线沿（含 comm 回放派发帧）↔ `fetchAiSettings()` ↔ 只读/可编辑视觉 | 切换即复位未知态零上行（AC-31）；逐设备沿记忆隔离、B 首帧触发恰 1 次（AC-32）；回放帧经监听器可见并触发重取（AC-33） | 已实现（IT-11 落地，2026-11-16 T19） | IT-11 |
| IP-12 | 同 device_id 重连注册 ↔ 旧连接 suspect ↔ 新连接未 ready 时连接选择 ↔ 取值端点快速失败/成功 | 注册时旧连接被 suspect、新连接不受影响（AC-37）；旧 suspect + 新未 ready → 选中 None、工具调用数 0（AC-38）；新连接 ready 后三工具各 1 次聚合（AC-39）；不同 device_id 不误伤（AC-40） | 已实现（IT-12 落地，2026-11-28 `TestRegisterInvalidatesStaleConn`） | IT-12 |

**缺口 0**：12 个集成点全部有 IT 承接；无「暂无 IT」「转 UAT 但不登记」的悬空集成点（IP-7 以两侧同构装配 + 设备桩 / sim 通道执行；IP-9 已对真实服务端 + 真实 QEMU 固件设备实跑，见 IT-9 回填；IP-10 由 IT-10 承接；IP-11 由 IT-11 承接，2026-11-16 T19 落地 `MoeCatAiSwitchRecoverIT`；IP-12 由 IT-12 承接）。

### IP-10 设备上线沿 → AI 页自动重取 → 只读恢复【装配链档】｜ P1 ｜ `MoeCatAiOnlineRecoverIT`（20261111_device-switch-online 增量）

- 链路：真实推送通道注入当前默认设备 `state{online:true}` → 机制层帧解码 / 归属过滤 → `device` 分区 → AI 域 `state` 事件登记回调（只读消费）→ 既有 `fetchAiSettings()` → 统一请求封装 / sim 应答 → `applyAiResponse` 回填 `aiSettings` → 真实 `AIScreen` / `SettingSlider` / `DialectCards` ｜ [← 20261111_device-switch-online]
- 真实依赖：真实机制层装配（Store → Comm（`sim`）→ Navigator）、真实 `AIScreen` 常驻挂载（不切走切回、不重挂载）、真实 `fetchAiSettings` 与请求计数桩；网络桩仅计数，不伪造分区写入。
- 断言（4 组）：① 常驻 AI 页注入 `online` 首次 true / false→true 沿 → GET 恰 1 次、成功后 `reachable=true`、三控件 `disabled=false` 与不透明度恢复（AC-28）；② 应答改 `SERVER_ERROR` → 保持只读、四值不变、请求数不增；再注入下一在线沿 → 再发恰 1 次（AC-29）；③ 静态扫描 AI 域零定时器 / 零轮询、`device` 分区写入数 0（AC-30）；④ 上线沿期间另触发一次 Tab 聚焦重取，断言不因双触发把请求数放大到 3 次以上且终值以最后一次成功应答为准（F-10 并发口径）。
- 为什么单元测试抓不到：`fetchAiSettings` 单测与 `AIScreen` 单测各自可全绿，但「AI 是常驻 Tab 不重挂载」「`device.online` 变化是否真被本域消费」「上线沿与聚焦重取并发时的请求次数」只在真实装配 + 真实通道注入下暴露；既有 IP-5⑦ 只覆盖「切走再切回」，不覆盖「设备后上线、页面不动」。
- 装配同构声明：真渲染完整装配链（不桩 Navigator / Store / Comm），帧经真实推送通道注入（不得测试直写分区喂值）；断言跨「分区单例 + 事件登记 + 屏级只读态」三维度。
- 测试类：`MoeCatAiOnlineRecoverIT.test.tsx`（`__tests__/ai/it/`，IP-10 分组）——**PASS（2026-11-12 实跑，真装配 MoeCatApp 全链 + 帧经真实推送通道注入，4/4 全绿）**。
- 变更记录：`20261111_device-switch-online/TC-CHA-17`｜状态 `done`｜方向：用户纠偏→集成测试设计｜batchId `20261111_switch-b1`｜对端需求份：F-10 / AC-28~AC-30。

### IP-11 设备切换 → AI 分区复位 → 逐设备在线沿 → 自动重取恢复【装配链档】｜ P1 ｜ `MoeCatAiSwitchRecoverIT`（20261115_ai-switch-recover 增量）

- 链路：`devices` 镜像 `currentId` 由 A 变为 B（经 `applyServerList` 真实写入口）→ AI 域复位订阅回调 → `aiSettings` 整分区复位初始态 → B 的 `state{online:true}` 帧（含**先于镜像更新到达被暂存、镜像更新后由 comm 回放派发**的竞态时序，机制层义务见 `moecat-app` IP-18）→ AI 收集器逐设备沿判定 → `fetchAiSettings()` → sim 应答回填 → 真实 `AIScreen` / `SettingSlider` ｜ [← 20261115_ai-switch-recover]
- 真实依赖：真实机制层装配（Store → Comm（sim）→ Navigator）、真实 `AIScreen` 常驻挂载、真实 `fetchAiSettings` 与请求计数桩；镜像更新经业务真实写入口（不得直写分区）；A/B 双设备样本帧序按真实到达时序编排。
- 断言（5 组）：① 镜像切 B 后、B 帧到达前：`aiSettings` 四值 `undefined` + `reachable=false`、三控件未知占位 + 只读视觉、零上行（AC-31）；② B 首帧 `online:true` → GET 恰 1 次、成功后 `reachable=true`、控件恢复可编辑与不透明度（AC-32 主断言）；③ A 在线沿先发生（记忆 true）后切换到 B：B 首帧仍触发恰 1 次——A 的记忆不抑制 B（AC-32 隔离断言）；④ 竞态编排（B 快照帧先到被暂存 → 镜像更新 → comm 回放派发）→ AI 收集器消费该帧触发恰 1 次重取、全程 B 无第二次推送（AC-33）；⑤ 同设备重复 `online:true` 帧不重复触发（AC-32 幂等断言）。
- 为什么单元测试抓不到：沿记忆 Map、复位订阅、回放派发三处各自单测可全绿，但「切换后复位是否真的落分区」「A 的记忆是否抑制 B」「回放帧是否真到达 AI 收集器」只在真装配 + 双设备帧序编排下暴露；既有 IT-10 编排是单设备同机场景，不覆盖跨设备切换。
- 装配同构声明：真渲染完整装配链（不桩 Navigator / Store / Comm），帧经真实推送通道注入、镜像更新经 `applyServerList` 真实写入口；断言跨「分区快照 + 请求计数 + 屏级只读态 + 编排时序」四维度。
- 测试类：`__tests__/ai/it/MoeCatAiSwitchRecoverIT.test.tsx`（IP-11 分组）——已落地（2026-11-16 T19，3 用例：① 切换复位 + 零上行 + B 沿恢复；② 逐设备沿隔离 + 幂等 + A/B 独立；③ 竞态回放可见 + 无第二次推送）。
- 变更记录：`20261115_ai-switch-recover/TC-CHA-07`｜状态 `pending-verify`（2026-11-16 T19 已回填）｜方向：用户缺陷报告→集成测试设计｜batchId `20261115_ai-switch-b1`｜对端需求份：F-10 扩写 / AC-31~AC-33（F-CHA-01）；对端机制份：`moecat-app/specify/integration-test.md`（TC-CHA-08 / IP-18 回放派发义务）。

## 3. IT 小节（一个集成点 = 一个小节）

## 子工程：xiaozhi-esp32-server

### IP-1 set 端点 → 默认设备 → 写入工具 → 确认值 ｜ P1 ｜ `AiSettingsWriteIT`

- 链路：`POST /xiaozhi/ai/settings/<x>` → 夹紧校验 → 绑定设备取 `is_default` → 在线连接与 `mcp_client` 解析 → `device.set_volume|set_brightness|set_ambient_light` 工具调用（sanitize 键经既有 `name_mapping`）→ 回包确认值解析 → 统一响应体 ｜ [← 20261102_moecat-ai]
- 真实依赖：真实 aiohttp 路由与 handler 装配、真实 `call_mcp_tool` 与 `handle_mcp_message` 回包链、设备连接桩（回放已交付工具的真实回包文本格式）、只读 `t_devices` 测试库（既有表，不新增）。
- 断言（7 条）：① 三 set 路径各下发 1 条工具调用且参数与请求体（夹紧后）对应（3 条）② 成功响应 `data` 的确认值等于设备回包值且形状为 `TBL-4.F-2~F-4`（1 条）③ 设备离线返回 `SERVER_ERROR` 且下发数 0、无排队（1 条）④ 全程 DB 写调用数 0（1 条）⑤ 连续两次设置各自独立完成且末次响应为末次确认值（1 条）。
- 为什么单元测试抓不到：handler 单测可桩掉设备查询与连接解析，各端绿但「默认设备解析出的 id 与下发目标是否同一个」「回包确认值有没有被原样透传」只有串起来才知道。
- 装配同构声明：断言跨「用户上下文 → 设备连接索引」维度，测试须用与生产同构的连接解析范式（列表扫描按 `device_id`）与默认设备取数，不得把设备 id 写死进 handler 桩；只读库不拍平成单条硬编码记录。
- 测试类：`TestAiSettingsWriteIT`（`tests/test_ai_settings.py`）——**PASS（2026-11-07 实跑，49 passed 全绿）**。

### IP-2 GET 聚合 → 读取工具 ×3 → 聚合响应 ｜ P1 ｜ `AiSettingsFetchIT`

- 链路：`GET /xiaozhi/ai/settings` → 默认设备 → 在线连接 → `device.get_volume` / `device.get_brightness` / `device.get_ambient_light` 各 1 次 → 回包文本解析（`"60"` / `"100 (default)"` / `"10,20,30"` 格式）→ `data:{volume,brightness,rgb:{r,g,b}}` ｜ [← 20261102_moecat-ai]
- 真实依赖：同 IP-1 装配；设备连接桩回放含 `" (default)"` 后缀的真实回包格式。
- 断言（6 条）：① 三读取工具各调用恰好 1 次（1 条）② `data` 三值等于回包解析值且 `rgb` 为 `{r,g,b}` 三通道对象（1 条）③ 带 `" (default)"` 后缀回包解析正确（1 条）④ 任一读取失败 → 整体 `SERVER_ERROR` 且无部分返回、无造值（1 条）⑤ 回包非法文本（非整数 / 缺 text）→ 失败态且不抛未捕获异常（1 条）⑥ 全程 DB 写调用数 0（1 条）。
- 为什么单元测试抓不到：解析函数单测各自造文本，只有串起来才验证「三工具回包有没有被逐项解析进同一个 `data`」「部分失败会不会漏出半截响应」。
- 装配同构声明：三工具调用经真实 `call_mcp_tool` 链路，不得在测试里绕过解析层直接构造 `data`。
- 测试类：`TestAiSettingsFetchIT`（`tests/test_ai_settings.py`）——**PASS（2026-11-07 实跑）**。

### IP-3 端点参数校验 ↔ 失败态 ↔ 零落库 ｜ P1 ｜ `AiSettingsEndpointGuardIT`

- 链路：请求体校验（缺参 / 类型非法 / 越界 / 非枚举 dialect）→ 拒绝且工具调用数 0；鉴权失败 → `UNAUTHORIZED`；方言骨架受理 → 回显且无设备调用 ｜ [← 20261102_moecat-ai]
- 真实依赖：同 IP-1 装配 + JWT 测试令牌。
- 断言（6 条）：① 缺参返回 `INVALID_PARAM` 且下发数 0（1 条）② `v=-1`/`v=101` 夹紧为 0/100 后下发（1 条）③ 非枚举 dialect 返回 `INVALID_PARAM` 且无设备调用、无写入（1 条）④ 无令牌返回 `UNAUTHORIZED`（1 条）⑤ 方言合法值返回 `{ok:true,data:{dialect}}` 且设备调用数 0（1 条）⑥ 全程 DB 写调用数 0（1 条）。
- 为什么单元测试抓不到：校验函数单测各自过参数，「拒绝路径会不会漏发工具调用」「骨架端点会不会误碰设备」只有串起来才知道。
- 装配同构声明：校验发生在真实端点内（不直调校验函数）；越界夹紧断言以**实际下发的工具参数**为准，不以请求体为准。
- 测试类：`TestAiSettingsEndpointGuardIT`（`tests/test_ai_settings.py`，参数化 10 组）——**PASS（2026-11-07 实跑）**。

### IP-12 同 device_id 重连注册 → 旧连接 suspect → 连接选择快速失败/成功 ｜ P1 ｜ `TestRegisterInvalidatesStaleConn`（20261128_ai-settings-switch-timeout 定稿）

- 链路：设备以同一 device_id 重连 → `WebSocketServer.register_connection` 收集同 id 旧连接 → append 新连接 → 锁外 `await old.mcp_client.mark_suspect()` → `select_device_connection(require_mcp=True)` 倒序遍历跳过 suspect 旧连接 → 新连接未 ready 则返回 `None`（端点立即失败）/ ready 则正常聚合 ｜ [← 20261128_ai-settings-switch-timeout]
- 真实依赖：绑定生产 `register_connection` 方法的最小替身（同构 `_connections` 列表 + 锁 + logger）、真实 `MCPClient`（`mark_suspect` / `is_suspect` / `ready` 全真）、真实 `BaseHandler.select_device_connection`（经 `AiSettingsHandler` 实例）、设备连接桩 `DeviceSettingsStub` + `_ReplayingWebSocket`；不桩掉 suspect 判据本身。
- 断言（5 组）：① 注册同 id 新连接后旧连接 `is_suspect()==True`、新连接 False、`_connections` 仍含两条（AC-37）② 旧 suspect + 新未 ready → `select_device_connection` 返回 `None`、工具调用数 0、无 30s（AC-38）③ 新连接 ready 后 `TestAiSettingsFetchIT` 三工具各 1 次、`data` 形状零变更（AC-39）④ 注册 B 不 suspect A（AC-40）⑤ `test_ai_settings.py` 全量 59 例 + keepalive/生命周期回归 4 例全绿、零 DB/移动端变更（AC-41）。
- 为什么单元测试抓不到：注册、suspect 标记、连接选择各自单测可绿，但「重连瞬间旧连接是否被标记」「新连接未 ready 时是否会回退选中旧连接」只在 `register_connection` → `select_device_connection` 串起来时暴露。
- 装配同构声明：绑定生产方法而非重写逻辑、真实 `MCPClient` 状态机、连接索引为列表 + 锁（与生产同构）；断言跨「注册 → suspect → 选择」三维度。
- 测试类：`TestRegisterInvalidatesStaleConn`（`tests/test_ai_settings.py`）——**PASS（2026-11-28 实跑，59 例全绿）**。
- 变更记录：`20261128_ai-settings-switch-timeout/TC-CHA-10`｜状态 `synced`（定稿 + 实测回填）｜batchId `20261128_switch-timeout-b1`｜对端需求份：F-13 / AC-37~AC-41（F-CHA-10）。

## 子工程：xiaozhi-esp32-mobile

### IP-4 控件事件 → 统一请求封装 → 端点参数 ｜ P1 ｜ `AiScreenRequestIT`

- 链路：`AIScreen` 渲染 → `SettingSlider` / `RgbSliders` / `DialectCards` 常规事件 → 校验夹紧 → `comm.request` → sim 通道桩 ｜ [← 20261102_moecat-ai]
- 真实依赖：真实屏组件树（含中间容器）、真实统一请求封装（仅用 sim 通道替换最外层网络传输）、Jest + RN 测试渲染器。
- 断言（7 条）：① 四个控件各触发 1 次 `request` 且方法 / 路径 / body 与 API-1 对应端点一致（4 条）② 120ms 合并窗口内多次拖动只发 1 次且取末值（1 条）③ 越界 `v` 夹紧后出现在 body、非法 `dialect` 请求数 0（1 条）④ 请求成功应答到达前分区快照不变（无乐观更新，1 条）。
- 为什么单元测试抓不到：控件单测可自造 `vi.fn()` 当请求入口，无法证明「值有没有从叶子控件逐跳传到统一封装」；真实屏装配下才会暴露断链。
- 装配同构声明：**真实渲染 `AIScreen` 中间容器**并让值逐跳下传到叶子控件，不得桩掉父级、不得由测试直接把值喂给叶子控件的 props；统一封装本体真实，仅替换最外层网络通道（不改变被测行为的维度）。
- 测试类：`MoeCatAiScreenIT.test.tsx`（`__tests__/ai/it/`，IT-4 分组）——**PASS（2026-11-07 实跑，真实渲染 AIScreen + sim 通道）**。

### IP-5 响应回填 → 分区校验 → 屏控件 ｜ P1 ｜ `AiSettingsBackfillIT`

- 链路：进屏取值 / 设置应答 → `events.ts` 响应校验（载荷合法性）→ `store.write('aiSettings')` → `AIScreen` 订阅 → 控件取值；坏载荷被忽略 ｜ [← 20261102_moecat-ai]
- 真实依赖：真实状态中心、真实分区注册（同 `id`/`merge`/`persist`）、真实屏组件树；sim 通道注入响应。
- 断言（9 条）：① 进屏触发 1 次聚合取值且到达后三组控件取值等于响应 `data` 三值（1 条）② 单项设置应答只更新对应项、其余保持（1 条）③ `rgb` 缺通道载荷不写入该项（1 条）④ 非法载荷忽略、分区不变、忽略计数 +1（2 条）⑤ 首个响应到达前四组呈未知态（1 条）⑥ 屏外收到应答后再进屏重新取值且首帧即新值（1 条）⑦ 失败态响应后 `reachable=false`、控件 `accessibilityState.disabled=true` 且整卡呈降透明度只读视觉、**页内无 `ai-offline` 状态文案节点**、不产生上行（1 条）⑧ 恢复成功响应后恢复可编辑与不透明度（1 条）。（TC-CHA-08 改写；手势坐标与 thumb 几何属单控件缺陷，按 AC 派生单测补测，不在本份立 IT）
- 为什么单元测试抓不到：分区单测与组件单测各造数据，只有串起来才验证「响应载荷有没有逐跳到达控件」「坏载荷会不会污染分区」「reachable 有没有真的驱动只读态」。
- 装配同构声明：真实渲染 `AIScreen` 与其订阅链，响应经 `events.ts` 校验后写入真实状态中心，**不得直接调用 `store.write` 伪造回填**；状态中心分区注册与生产同构。
- 测试类：`MoeCatAiScreenIT.test.tsx`（`__tests__/ai/it/`，IP-5 分组）——**PASS（2026-11-07 实跑）**。

### IP-6 语言分区 → 方言分支 → 导航 ｜ P2 ｜ `AiDialectLangIT`

- 链路：语言分区（只读）→ `AIScreen` 判定 → `DialectCards` 中文 7 卡 / 非中文提示卡 → 「去语言设置」→ `navigateTo('Lang')` ｜ [← 20261102_moecat-ai]
- 真实依赖：真实语言分区注册、真实导航注册（仅替换跳转终点）、真实屏组件树。
- 断言（5 条）：① 中文时 7 卡且顺序一致 ② 非中文时方言卡数 0、提示卡与按钮各 1 ③ 点按钮调用 `navigateTo('Lang')` 且上行请求数 0 ④ 本特性对语言分区写调用数 0（静态扫描）⑤ 语言分区未注册时按非中文分支渲染且不抛异常。
- 为什么单元测试抓不到：语言判定单测与按钮单测各自造状态，只有串起来才验证「分区取值有没有真的驱动分支」与「有没有偷偷写语言分区」。
- 装配同构声明：语言分区由既有机制注册（与生产同 id `language`），测试只写一次初值驱动分支；不得把语言值直接作为 props 传给 `DialectCards` 绕过分区读取。
- 测试类：`MoeCatAiScreenIT.test.tsx`（`__tests__/ai/it/`，IP-6 分组）——**PASS（2026-11-07 实跑）**。

## 跨子工程

### IP-7 三端设置闭环（契约 fixture 驱动；主责端：`xiaozhi-esp32-server`）｜ P1 ｜ `MoeCatAiSettingsChainIT`

- 链路：移动端控件事件 → `request` → 服务端端点 → 设备工具调用（桩）→ 设备存储写入（桩内记账）→ 确认值回包 → 服务端响应 → 移动端分区 → 控件取值 ｜ [← 20261102_moecat-ai]
- 真实依赖：**两侧各自全链真实装配**——服务端侧：真实路由 + handler + `ai_settings_fetch` + 设备连接桩（回放已交付工具回包格式）；移动端侧：真实屏组件树 + 统一请求封装 + sim responder。两侧断言**同一契约 fixture**（路径 / body / `data` 形状 / 工具回包文本格式各一份常量，双侧引用同源），中间契约不各自手写。
- 断言（7 条）：① 四 set 路径各自完成一次闭环且三值一致（`TBL-4.F-2~F-4` ↔ 桩存储 ↔ 控件值）（4 条中音量/亮度/rgb 3 条 + 方言骨架受理 1 条）② 请求成功到应答前控件值不变（1 条）③ 设备离线时失败态响应体且三端状态均不变（1 条）④ 服务端侧全程 DB 写调用数 0（1 条）。
- 为什么单元测试抓不到：两端单测各自构造对端数据，字段在任何一个转写点被改名 / 丢字段都可能各自绿；只有两侧以同一契约 fixture 串起来才能证明 `TBL-4` 契约在转写点一致。
- 装配同构声明：两侧装配链每一跳都真实（屏 → 封装 → [契约 fixture] → 端点 → fetch → 工具桩回包 → 解析 → 响应 → 校验 → 分区 → 屏），不桩掉任何中间模块；只有设备传输缝用桩、移动端网络缝用 sim；用户 / 设备上下文按生产同构登记，不拍平成单用户单设备硬编码。
- 测试类：服务端侧 `TestAiSettingsWriteIT`（`tests/test_ai_settings.py`，「请求 v == 工具参数 == 桩内设备存储 == 响应确认值」三端闭环断言）＋ 移动端侧 `MoeCatAiSettingsChainIT.test.tsx`（`__tests__/ai/it/`，sim responder 按 TBL-4 契约回包）——**PASS（2026-11-07 实跑；契约 fixture 单点真源 = data-model.md TBL-4，双侧同源）**。

### IP-8 零存储与重进屏 / 重启重放（主责端：`xiaozhi-esp32-server`）｜ P1 ｜ `ZeroStorageReplayIT`

- 链路：移动端首次进屏取值 → 服务端「进程重启」（等价清空全部进程内状态）→ 移动端重进屏取值 → 服务端再次按需拉取 → 移动端再次得到设备真值 ｜ [← 20261102_moecat-ai]
- 真实依赖：真实服务端重放（清空连接登记与全部进程内状态）、真实设备连接桩、真实 handler 装配。
- 断言（5 条）：① 重启前 `data` 三值等于设备桩真值 ② 重启后服务端新增表 / 列 / 迁移数均为 0（静态断言）③ 重启后无任何本地状态被读取（状态缓存访问数 0）④ 重进屏后聚合取值恰好重走一次三工具调用（1 次）⑤ 设备离线时重启后取值为失败态（未知态来源），移动端不显示旧值。
- 为什么单元测试抓不到：「重启后还能拿到值」跨进程生命周期，任何单进程单测都无法覆盖；只有重放才能证明值确实来自设备而非本地缓存。
- 装配同构声明：断言跨「进程生命周期 / 连接重新登记」维度，测试须真实清空进程内状态并重走取值流程，不得复用重启前的连接对象或缓存对象（否则结论降级为单元级）。
- 测试类：`TestZeroStorageReplayIT`（`tests/test_ai_settings.py`）——**PASS（2026-11-07 实跑，真实进程重启重放）**。

### IP-9 三端真实链路闭环（真实服务端 + 真实 QEMU 固件设备）【真实链路档】｜ P1 ｜ `MoeCatAiRealLinkIT`

- 链路：真实渲染 `AIScreen`（react-test-renderer + 生产装配链）→ 真实统一请求封装（真实 `fetch` + 真实 Bearer JWT，`createChannel('net', {http:{baseUrl}})`，无 sim responder）→ 真实 `xiaozhi-esp32-server`（8003，独立 IT 库）按需拉取 / 转发 → 真实 QEMU 固件设备（`xiaozhi-esp32-embedded2` qemu 板，device-id `000000000003`，六类 `device.*` 工具 + NVS 真源）→ 确认值 / 聚合值逐跳回填 ｜ [← TC-CHA-09，落实 FB-20261107-it-real-link-tier]
- 真实依赖：运行中的真实 `xiaozhi-esp32-server`（`python app.py`，8000 设备 WS + 8003 HTTP；`XIAOZHI_DATABASE_URL` 指独立可重置 IT 库 `data/moecat_ait.db`；`server.websocket` 临时指 `ws://10.0.2.2:8000/xiaozhi/v1/` 供 QEMU slirp 可达）；QEMU 真固件（`build-qemu-ai/qemu_flash.bin`，串口/转发用 5595/5597/8098/5599，避开用户端口 5555/5557/5556/8088/5901）；测试账号 `13800000003`（任意 6 位 code 即真实登录）+ 真实 bind `000000000003`（首台自动默认）。环境变量未设 `MOECAT_REAL_SERVER_BASE_URL` 时整组 `describe.skip`（SKIPPED(env)）。
- 断言（4 组 + 2 场景编排）：① 真实 login 统一响应体（真实 JWT + 失败语义 `ok:false`+`code`）② 进屏聚合：未知态 → 服务端按需拉取真实设备真值回填，`GET` 独立读回设备 NVS 三端一致（SC-1）③ 真实设置闭环：音量 / 亮度 / RGB（单滑块映射 `{r,g:b}`；真实回执 `"102,102,102 (light=no-lamp)"` 尾注被服务端剥除、数值本体回填）+ 方言骨架回显，`GET` 读回 = 分区值 = 屏值 ④ 设备离线：真实失败态响应体（`SERVER_ERROR` +「设备离线或不可达」）+ 只读视觉 + 零状态文案（`MOECAT_AIT_DEVICE_EXPECT=offline` 档）。场景编排（环境由执行方提供真实状态、断言在 IT 内机器判定）：⑤ 服务端进程重启重放（IP-8 真实链路版：新进程仍从设备取得真值）⑥ 设备冷启动持久读回（AC-15 真实链路版：写过音量后干净重启设备，`GET` 读回持久值）+ 恢复重进屏。
- 为什么装配链档抓不到：sim 桩只能回放**已知**格式——真实固件回执携带 `" (light=no-lamp)"` 尾注、真实 NVS 有键长 15 字符上限、真实音频任务栈落域与 NVS 读有交叉约束，三类跨端缺陷（见下）只有真实链路才暴露；「重启 / 重连后值从哪来」也只有真实进程 / 真实设备重启可证。
- 实测暴露并修复的跨端缺陷（缺陷驱动，IT-9 前置回归）：
  1. 服务端 `_parse_rgb_text` 只剥 `" (default)"`，对真实固件 set 回执 `"r,g,b (light=…)"` 必失败 → 修复为剥任意 `" (...)"` 尾注（`ai_settings_fetch.py`，API-CHA-07），补真实回执格式单测 `TestRealReceiptParseUnit`（7 条）。
  2. 设备端 NVS 键 `screen_brightness` 17 字符超 `NVS_KEY_NAME_MAX_SIZE-1`（15）上限，真实 NVS 写入必败（host 桩存储不校验键长）→ 键改 `"brightness"` + 三数值键头文件补 `static_assert` 键长防回归（screen-brightness 键名契约同步改写，DM 增量）。
  3. 设备端 `audio_input` 任务 `kPsramOnly` 栈（2026-11-07 moe 落域复盘）与 `EnsureCodec` 内音量 NVS **读**交叉——PSRAM 栈任务进 flash 调用即触发 `cache_utils` 断言、开机死循环（仅当 volume 键已存在；键缺失走 RAM 位图提前返回不炸，故出厂镜像不炸、写过一次音量重启必炸，真机同样潜伏）→ 音量恢复挪 `OnBoardReady`（主任务栈），音频任务恢复「零 NVS/Flash」例外条语义；`NvsBackend` 共享单例补同句柄多任务互斥。
- 装配同构声明：除网络缝指向真实服务器、设备缝为真实 QEMU 固件外，移动端装配链与生产逐跳一致（真渲染 `MoeCatApp` → AI Tab 真点击 → `AIScreen` → 真实封装）；环境状态切换（服务端重启 / 设备重启 / 离线）由执行方真实操作，IT 内只做真实观测断言。
- 测试类：`__tests__/ai/it/MoeCatAiRealLinkIT.test.tsx`——**PASS（2026-11-08 实跑：在线闭环 3/3；服务端重启重放复跑 3/3；设备离线档 1/1；设备冷启动持久读回 72/55/(12,34,56) 与恢复后复跑 3/3；服务端 pytest 57 passed、移动端 jest ai 套件 49 passed、embedded2 host 三模块全绿）**。

## 4. 本期不做与执行策略

| 不做的场景 | 原因 | 什么条件下做（升级条件） |
|---|---|---|
| `跨子工程` / 真实设备 + 真实服务端 + **真机 App** 三端网络联调 | 真实链路档已以「真实服务端 + QEMU 真固件设备 + 真实渲染 AIScreen」实跑（IP-9 / IT-9，2026-11-08）；**真机 App（iOS / Android / Web 浏览器点按）** 仍需用户侧环境 | 真机 App 目视归 ⑤ UAT（已满足升级条件的服务端 / 设备 / 移动端装配见 IT-9 真实依赖节，可随时复跑） |
| `xiaozhi-esp32-embedded2` / QEMU 目标端运行级验证与真机硬件生效 | 本组件设备端零改动（D-CHA-04 / CHK-2），设备端测试归独立组件既有 host 测试 | 板级提供亮度 / RGB 硬件设置接口后回本组件追加 AC 与 IT；QEMU 运行级按 `quickstart.md` 条件项执行 |
| `xiaozhi-esp32-mobile` / 三端（iOS / Android / Web）实机目视 | 界面观感属 ⑤ UAT | ⑤ 用户验收测试阶段由人工执行 |
| `跨子工程` / 多设备分桶、状态历史、离线补发队列 | 本期单设备口径（INV-4） | 另立需求后追加 IP 与 IT |

**执行策略**

- 命名：集成测试一律 `*IT` 后缀（RN 侧落 `__tests__/ai/`，服务端落 `tests/test_ai_settings.py` 内 `*IT` 用例组）；③ IMPLEMENT 阶段 C 逐条回填「测试类 + PASS 状态」，本设计期不填。
- 命令：三端命令与条件项见 `quickstart.md`；`npm test` / `pytest` 只跑全量套件（IT 含其中），阶段 C 单独确认 IT 组全绿。
- 跳过 ≠ 通过：外部依赖不可达时按条件项跳过，交付报告须写「跳过 N 条 + 原因」；IP-1~IP-9 中任何一条在阶段 C 前从未实跑，不得判「已覆盖」。
- 数据卫生：服务端只读 `t_devices` 测试库、零写库；移动端测试后释放分区注册；测试不触碰生产库与真实设备。真实链路档（IT-9）以**独立可重置 IT 库**（`XIAOZHI_DATABASE_URL` → `data/moecat_ait.db`）与专用测试账号运行，不触碰用户日常库与真实硬件设备。
- 端口纪律（工程规则）：AI 自行启动 QEMU 验证时**严禁占用用户端口 5555 / 5557**，改用 5590–5599 段；`-serial tcp::<port>` 同样避开（IT-9 实跑采用 5595 / 5597 / 5599 / 8098）。

## 5. 变更记录

- `20261128_ai-settings-switch-timeout/TC-CHA-10`｜状态 `synced`（定稿 + 实测回填）｜方向：用户缺陷报告→集成测试设计｜batchId `20261128_switch-timeout-b1`｜变更项：矩阵 IP-12 / IT-12 按取证后根因重写（重连注册 suspect 旧连接）；5 组断言覆盖旧连接 suspect、新未 ready 快速失败、正常聚合、不同设备不误伤、零变更核对；`TestRegisterInvalidatesStaleConn` 3 例 + 全量 59 例 PASS｜原因：诊断埋点实测推翻早期推测口径｜对端需求份：F-CHA-10。

- `20261115_ai-switch-recover/TC-CHA-07`｜状态 `pending-impl-sync`｜方向：用户缺陷报告→集成测试设计｜batchId `20261115_ai-switch-b1`｜变更项：矩阵新增 IP-11 / IT-11（缺口维持 0）；新增 IP-11 五组断言（切换复位 / 逐设备沿 / 隔离 / 回放可见 / 幂等）｜原因：F-10 扩写设备切换场景（AC-31~AC-33）需跨单元集成点承接｜对端同步：`spec.md`（F-CHA-01）、`moecat-app` 测试设计份（TC-CHA-08）。

- `20261102_moecat-ai` 真实链路轮（2026-11-08，TC-CHA-09，用户指令「moecat-ai 要起真实服务，完整跑通三端集成测试、不要模拟数据」触发 IP-7 条件项升级）：按 FB-20261107-it-real-link-tier 双档口径新增 **IP-9 / IT-9【真实链路档】**（`MoeCatAiRealLinkIT`，移动端真实渲染 + 真实 fetch/JWT → 真实服务端 → QEMU 真固件设备），矩阵 IP-1~IP-9 / IT-1~IT-9、缺口 0；§1 补双档口径（装配链档 IT-1~IT-8 不宣称覆盖真实设备行为）；§4 条件项首行改写（真实链路档已实跑，真机 App 目视仍归 ⑤）。实跑暴露并修复三类跨端缺陷（详见 IP-9 节缺陷清单）：服务端 RGB 回执尾注解析、设备端 NVS 键长超限、设备端 PSRAM 栈任务 NVS 读（开机死循环）——均为真实链路才能暴露，装配链档既有断言无一弱化。**IT-9 已实跑全绿并回填。**

- `20261102_moecat-ai` ⑤ 用户验收纠偏回流（2026-11-07，TC-CHA-08）：IP-5 断言⑦ 由「显示离线提示」改为「`disabled` + 整卡降透明度只读视觉 + 页内零 `ai-offline` 状态文案节点 + 零上行」，断言⑧ 补「恢复不透明度」；矩阵 IP-1~IP-8 / IT-1~IT-8 不变、缺口仍为 0。进度条手势坐标与 thumb 几何属单控件实现缺陷（用户「进度条都乱的」），按工程 `AGENTS.md` 缺陷驱动补测纪律以 AC 派生单测承接（证明旧实现为何错、新实现为何对），不新增集成点、不弱化既有断言。

- `20261102_moecat-ai` 闭环轮（2026-11-07，TC-CHA-07，CHK-3/CHK-7 用户答复回写）：矩阵按「按需拉取 + 响应回填」重排——原 IP-1（设备写入→上报）/ IP-2（开机恢复→全量上报）随「设备主动上报」口径作废（设备端归独立组件、零改动，其测试已交付）；原 IP-4（上报→帧扇出）/ IP-5（认证→快照）随「无推送帧」作废；重排为 IP-1~IP-3（服务端三条）/ IP-4~IP-6（移动端三条）/ IP-7~IP-8（跨子工程），IT-1~IT-8 一一对应；embedded2 分节撤销并说明桩回放口径；「本期不做」表同步改写。**矩阵缺口 0**。
- `20261102_moecat-ai` 纠偏轮重做（2026-11-05，TC-CHA-06）：集成点由「仅移动端 sim 装配 IP-1~IP-6」扩为三端 10 个集成点（IP-1~IP-10 / IT-1~IT-10）。（历史口径，已由闭环轮改写）
- `20261102_moecat-ai` 首轮建立（2026-11-05）：仅移动端 6 个集成点；该轮产物已按上条整份重做，历史看 git。

## 20261121_ai-settings-relocate 集成点增量（SPEC 步骤 4 · CHK 待裁定）

- **IP-9 语言设置链路**：移动端语言卡 → 语言清单校验 → 服务端转 `device.set_language` → 设备 NVS 写入 + 确认值回填 → 选中态更新；**IP-10 角色卡链路**：AI 页角色卡 → 角色选择屏 detail → 绑定接口 → 刷新镜像 → 返回；**IP-11 唤醒词卡链路**：AI 页唤醒词卡 → 词表 → 设备更新 → 回显。
- **IT-9/10/11**（待 TASKS 派生测试类）：分别覆盖 AC-10~12 / AC-34~35 / AC-36。
- TC-CHA-08（20261121_ai-settings-relocate · 状态 `pending-sync`）· batchId `20261121_ai-settings-relocate-01`。
- 缺口 0（2026-11-22 CHK-6 落定：读取走 `GET /xiaozhi/ai/settings` 增 `language` 字段）。
