# 确认区：moecat-ai

> 同文件按需求 ID 分节承载两类条目：`CHK`（需求澄清，问「要什么」）与 `DEC`（设计决策，问「怎么做」）。每条附 **AI 推荐 + 理由/取舍**，`A:` 由人填写；**答复后结论回写对应清单与设计、该条即删**，分节删空则移除。
> **门禁：SPEC 设计出口卡点前，本需求分节所有 CHK/DEC 均答复闭环、结论已回写相关清单与设计、且分节已删除。**

> **20261115_ai-switch-recover 闭环留档（2026-11-16，分节已删除）**：用户「按推荐全部裁定」拍板，DEC-1~DEC-4 共 4 项**均按 AI 推荐口径答复**——DEC-1 切换复位＝整分区复位为初始态（四值 `undefined` + `reachable=false`）；DEC-2 实现落点＝ai 域内登记 `devices` 镜像订阅、经 `writeAiSettings` 复位（机制层不 import 业务域、写入者唯一）；DEC-3 沿记忆＝按帧 `deviceId` 逐设备 Map；DEC-4 回放可见性＝comm 回放合入后补派发帧监听器恰 1 次（机制层落 `moecat-app`，与其组件侧闭环同轮完成）。结论已回写 `spec.md`（F-10 / AC-31~AC-33 / INV-3 / INV-5）、`design.md` 增量节、`data-model.md` TBL-3、`xiaozhi-esp32-mobile-ui.md` §3.7、`integration-test.md` IP-11、`moecat-app` 各份（F-CHA-02 / D-CHA-04 / AC-107 / IP-18）。

> **20261111_device-switch-online 闭环轮（2026-11-11，分节已删除）**：用户指令「按推荐冻结spec，然后进入实现阶段」拍板，CHK-6 / DEC-4 共 2 项**均按 AI 推荐口径答复**——CHK-6 不重试不轮询、只在下一次在线沿再触发恰 1 次；DEC-4 AI 域登记 `state` 事件只读消费（改 INV-5），`device.online` 首次为 true 或 false→true 时触发恰一次 `fetchAiSettings()`，聚合成功才恢复可编辑、零定时器零轮询。回写落点：`spec.md` F-10 / AC-28~AC-30 / INV-4 / INV-5、`design.md`、`xiaozhi-esp32-mobile-ui.md`、`integration-test.md` IP-10/IT-10、`loop-state.json` 冻结批 `20261111_switch-b1`；现行口径以 `spec.md` 与各设计份为真源。

> **20261102_moecat-ai 闭环轮（2026-11-07，闭环留档 · 分节已删除）**：用户指令「moecat-ai进入实现阶段」触发设计出口卡点闭环（沿 `20261102_moecat-sleep` 同日先例；如需改口径按 I-4.2 回流）。CHK-1~3/5~8 采用**用户已留答复原文**，CHK-4 未答复采 AI 推荐，DEC-1~4 按 CHK-2 已拍板口径闭环（设备端契约归独立组件）、DEC-5/6 未答复采 AI 推荐。逐条结论与回写落点：
>
> - **CHK-1**（用户答「设备离线 界面不可编辑」）：设备离线时移动端控件**只读不可编辑**；取值来源＝GET 聚合失败即判离线。回写：`spec.md` AC-3/AC-23、`data-model.md` TBL-3 新增 `reachable` 字段、`-ui.md` 交互四态（离线只读 + `ai.offline` 文案键）。〔只读语义不变；`ai.offline` 文案键与页内提示已由 ⑤ 验收纠偏 UI-CHA-08 删除，改纯视觉只读——见下方「⑤ 验收纠偏口径修订」〕
> - **CHK-2**（用户答：三数值拆独立 spec、终端 NVS 存储、MCP+WebSocket 双入口、moecat-ai 服务端写聚合接口供移动端调用、服务端经 websocket 从设备获取数值）：已由 `20261106_split-device-settings` 批 1（设备端三工具 + NVS）/批 2（服务端 `volume_fetch.py` 取数范式）交付落地；本组件设备端**零改动**（`design.md` D-CHA-04 同口径），实现只做服务端聚合 + 移动端呈现。
> - **CHK-3**（用户答「主动拉取」）：设备端**不主动上报**；服务端按需经设备通道读取工具调用拉取当前值。`spec.md` INV-2 / F-6~F-8 / AC-18~AC-23 / P-1~P-4、`server-api.md`（API-2 上报转写、API-3 认证触发快照删除，新增 API-1 GET 聚合）、`integration-test.md` IP 矩阵（帧转写类集成点替换为拉取/回填类）已按此改写；`settings` 推送事件与帧载荷（TBL-4.F-1/F-8~F-11）作废。
> - **CHK-4**（未答复，采 AI 推荐）：本期单设备口径——服务端只解析并返回**默认设备**的值（无帧故无 deviceId 过滤面）；多设备分桶另立需求（INV-4 维持）。
> - **CHK-5**（用户答「不进平台字典」）：维持 `data-model.md` §4——方言 7 选项为移动端前端枚举常量，vp-config N/A。
> - **CHK-6**（用户答「设备离线只读」）：同 CHK-1，离线＝未知态 + 只读。
> - **CHK-7**（用户答「进入页面就主动请求设备数值」）：取值触发点＝**移动端进入 AI 设置屏**；新增 `GET /xiaozhi/ai/settings` 聚合端点（服务端经设备通道向默认设备逐项调用读取工具后聚合返回），移动端进屏即发一次；原「app 认证后服务端请求快照」触发点（API-3）作废。
> - **CHK-8**（用户答「不需要」）：不新增 `DEVICE_OFFLINE` 错误码；设备离线 / 不可达统一 `{ok:false, code:'SERVER_ERROR', message:'设备离线或不可达'}`（moecat-app 已冻结码表既有值）。
> - **DEC-1/DEC-2/DEC-4**（未答复）：设备端设置模块落位 / 工具形态 / NVS 载体——按 CHK-2 用户已拍板口径**归独立组件**：`sound-volume` / `screen-brightness` / `ambient-light` 各自模块与 `device.get/set_volume|brightness|ambient_light` 工具、各自 NVS 键（`volume` / `screen_brightness` / `ambient_light_r|g|b`）已于 2026-11-06 批 1 交付并有 host 测试；本清单原候选 A（`main/settings/` 聚合模块 / 四合一工具 / `moe_ai` 命名空间）随 D-CHA-04 作废，本组件不重开设备端设计。
> - **DEC-3**（未答复，采推荐精神）：服务端落点＝`core/api/ai_settings_handler.py`（5 端点）+ `core/providers/tools/device_mcp/ai_settings_fetch.py`（设备取值/写入聚合，沿 `volume_fetch.py` 范式），复用既有 `call_mcp_tool` 请求-响应机制与默认设备/连接解析范式；原候选 A 中的 notification 转写分支与 `app_push.py` 推送桥随 CHK-3 拉取口径**作废不建**，app WS 通道本组件零改动。
> - **DEC-5**（未答复，采推荐）：`aiSettings` 分区初值四值 `undefined`＝未知态、`persist:'none'`；新增 `reachable`（boolean）表达设备可达性（CHK-1 离线只读的判定位）。
> - **DEC-6**（未答复，采推荐）：上行端点 4 个按项 set 端点（`/volume|brightness|rgb|dialect`）+ CHK-7 回写新增 1 个 GET 聚合端点，共 5 条路由。
>
> 契约冻结批见 `.loop-state.json`（frozenBatch）。过程看 git 与 `specs/changes/20261102_moecat-ai/` 台账。

## ⑤ 验收纠偏口径修订（2026-11-07，用户拍板「按推荐全量对齐」；不重开 CHK/DEC）

- **用户原文**：「mocat ai 页，没完全按界面来，进度条都乱的。没绑定设备界面时，也不要搞个『设备离线，控件只读』提示呀，你搞成只读效果就行」。
- **修订对象**：上文闭环留档 **CHK-1** 回写口径中「`-ui.md` 交互四态（离线只读 + `ai.offline` 文案键）」与 **CHK-6** 的「离线＝未知态 + 只读」——**只读语义本身不变**，只把只读的**表达方式**由「页内状态文案 + disabled」改为「纯视觉只读（整卡降透明度 + disabled）+ 零状态文案」；`ai.offline` 文案键自登记处与 locales 删除。
- **归因**：属业务口径纠偏（呈现方式）＋原型保真实现偏离，按 I-4.2 回流 SPEC（F-CHA-05 / D-CHA-08 / UI-CHA-08 / TC-CHA-08），**不是规则问题、不登记 feedback**；用户已显式拍板落地方案，不重开确认项、分节保持删除态。
- **连带动机**：原型几何全量对齐（卡片 / 进度条 / 头图叠放 / 方言卡）与进度条手势坐标缺陷修复；按移动端 `AGENTS.md` 缺陷驱动补测纪律补单测（证明旧实现为何错、新实现为何对）。

> **20261128_ai-settings-switch-timeout 闭环留档（2026-11-28，分节已删除）**：用户经多轮取证（诊断埋点实测 18:08:49 新连接 ready / 18:08:58 旧连接注销 / 18:09:11·13 两次超时）后确认根因＝同 device_id 重连时旧连接未失效、`select_device_connection` 在新连接未 ready 时回退选中残留旧连接；拍板修复＝**新连接注册时把同 device_id 旧连接 mark_suspect**。早期 CHK-1（移动端状态文案）与 DEC-1（独立设置可服务标志）/ DEC-2（set-default 失效连接）/ DEC-3（判据落公共还是私有）全部作废——根因证伪，无需"设置可服务"标志、无需改 set-default、无需改公共判据。结论已回写 `spec.md`（F-13 / AC-37~AC-41 / INV-7）、`design.md` 增量节、`xiaozhi-esp32-server-api.md`（API-CHA-09）、`integration-test.md`（IP-12/IT-12）、`loop-state.json`。实测：`test_ai_settings.py` 59 例 + 回归 4 例全绿。

## 20261121_ai-settings-relocate 聊天输出语言与设置卡迁入（已闭环：CHK-6~8 全部按推荐裁定，2026-11-22 用户拍板「全部按推荐」；结论已回写 spec.md F-4/F-11/F-12 与设计份，本分节答复即删不留痕——CHK-6 读取走聚合端点增 language 字段、CHK-7 角色卡沿用 detail 即选即绑、CHK-8 唤醒词卡复用详情屏选择弹层）

> 门禁：以下 CHK 答复并回写后方可冻结契约、进 TASKS/IMPLEMENT。

- [x] CHK-6 AI 页语言读取走既有 `GET /xiaozhi/ai/settings` 增 `language` 字段、还是新端点？（与 service CHK-2 同一决策）
  推荐：既有聚合端点增字段（不新增端点）；影响 F-4/AC-10、ui/data-model
  A: （按推荐）与 service CHK-2 同口径：聚合端点增 language 字段，已回写 F-4 输入段
- [x] CHK-7 AI 页角色卡进入角色选择屏后，选中即绑（detail）是否沿用设备详情屏既有口径、不另立模式？
  推荐：沿用 detail 即选即绑（零新增模式）；影响 F-11/AC-34
  A: （按推荐）沿用 detail 即选即绑，F-11/AC-34 已按此落盘
- [x] CHK-8 AI 页唤醒词卡的选择弹层是否直接复用设备详情屏行级编辑弹层？
  推荐：复用（零新增弹层组件）；影响 F-12/AC-36
  A: （按推荐）复用既有弹层形态，F-12/AC-36 已按此落盘
