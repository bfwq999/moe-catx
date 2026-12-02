# SPEC 完成报告：20261102_moecat-home 首页（状态条 · 心情卡 · 互动 · 入口卡 · 事件条 · 离线态）（需求级变更记录，SPEC 各轮逐轮追加不覆盖）

> 本份只留档「这轮改了什么、能不能进下一阶段」，不承载规格/设计口径；有效现状以 `specs/specs/moecat-home/specify/` 各份为真源。

## 第 1 轮 · 2026-11-05（独立组件新建 · 阻塞在设计出口卡点）

- **触发与归属判定**：用户拍板「写 moecat-home 的需求设计，**单独建 spec**、不要在 moecat-app 上加」——新建独立聚合根 `specs/specs/moecat-home/`（需求 ID `20261102_moecat-home` 不变）；消费 `moecat-app` 机制层契约（该组件 specify/ 八份**零修改**，其 `data-model.md` §7 `Main`/`Offline` 两行 owner 本即本需求 ID）。
- **落盘清单**：
  - 台账三处：`specs/changes/changes.md`（moecat-home 行 → `draft → 进行中`，归属拍板注记）；`specs/specs/specs.md`（**新建组件** `moecat-home` 索引行；moecat-app 行职责段与修订记录补首页归属）；`specs/changes/20261102_moecat-home/requirement.md`（归属纠偏注记，REQ 原文不动）。
  - 需求份：`specify/spec.md`（新建：F-1~F-8、AC-1~AC-28、INV-1~INV-5、P-1~P-4、SC-1~SC-3、术语基线 15 项）；`specify/checklists.md`（新建：CHK-1~CHK-8、DEC-1~DEC-4，全部附推荐、`A:` 留空，**本需求分节未删除**）。
  - 设计份六份（全部新建）：`specify/design.md`（结论 1~9 / 数据流 / 控制流 / 依赖缺口 / §4 基线核对 / §5 复杂度举证）、`specify/data-model.md`（§2 `home` 分区 / §3 `device` 消费字段集与未知判定 / §4 MOOD 档位表 / §5 事件文案映射 / §6 三事件登记 / §7 资源 11 项 / §8 文案键集 / §10 平台配置 N/A）、`specify/xiaozhi-esp32-mobile-api.md`（C-0 边界 / §1 登记处契约五类 / §2 模块契约 `moodTier`+`startHomeEventCollector`+互动请求 / §3 编排 / §4 错误语义与依赖缺口）、`specify/xiaozhi-esp32-mobile-ui.md`（§1 总览 / §2 落点树 / §3 UI-P1+UI-P2 功能卡 / §4 逐跳清单 5 行 / §5 无平台配置变更 / §6 文件清单）、`specify/integration-test.md`（IP-1~IP-4 → IT-1~IT-4，缺口 0）、`specify/quickstart.md`（命令总表 / S-1~S-5 静态扫描 / P-1~P-3 手验 / IT 清单）。
  - `.loop-state.json`（当前态快照：`currentStep=SPEC` / `status=draft` / `designReady=true` / `frozen=false`）。
  - 涉及子工程 **1**：`xiaozhi-esp32-mobile`。目标分支（仅记录）：`feat/20261102_moecat-home`。**未创建/切换任何分支**。
- **执行摘要**：
  - 口径改写 2 处（requirement 原文与机制层已冻结口径的冲突，均立 CHK 待确认）：REQ-4「发 `{"cmd":"interact"}` 帧」→ 互动 = 常规事件直接调统一请求封装发 HTTP 请求 + 服务端 `state(mood)` 帧回填（CHK-2/DEC-2）；REQ-5「下发 `open_page` 帧」→ 入口卡纯导航零请求（CHK-8）。
  - 依赖缺口登记 1 处：互动请求的服务端端点在 `specs/specs/moecat-app/specify/xiaozhi-esp32-server-api.md` 定稿冻结时未定义——归该 server 份**增量定稿**；本期首页以 `sim` 装配回环应答驱动全部验收（SC-2），真实联调随 server 份增量补 IT。
  - AI 自查自改 1 轮，修复 5 处：① spec 边界穷尽「CHK-6②」引用错号 → CHK-7；② design 结论 8 语种范围绕口表述精简（归 CHK-4 附带口径）；③ ui.md §3.5 表格内管道符断裂两处改写；④ quickstart S-1 裸引机制层 AC-49 → 机制层 AC-37 口径；⑤ **IT 覆盖缺口**：AC-17/AC-18（两入口卡导航 + 零网络）无 IT 落点 → IP-1 断言 4 组扩为 5 组（⑤）、quickstart §5 同步。
  - 跨份机检通过：CHK-1~8 / DEC-1~4（本组件）引用闭环；机制层 DEC-5/7/12 与 AC-29+/IP-11 跨组件引用全部带「机制层」限定；对 `moecat-app` 无任何修改类表述；无悬空占位标记。
  - 平台配置判定：**N/A**（React Native 屏，无实体/视图/字典/菜单要素；`design.md` §1.6 / `data-model.md` §10 / `ui.md` §5 三处同口径），无 vp-config 落库项。
  - 本轮为纯设计文档落盘，**未跑构建/测试**（无代码变更；S-1~S-5 与 IT-1~IT-4 的目标代码尚未实现）。
- **AC 覆盖表**（本需求触发 AC 全集 AC-1~AC-28；冻结态一律**未冻结**——CHK-1~8 / DEC-1~4 未答复）：

| AC | 设计条目（单点真源） | 机判手段 | 冻结态 |
|---|---|---|---|
| AC-1 | `xiaozhi-esp32-mobile-ui.md` §3.5 状态条区；`data-model.md` §3 | IT-1 ① | 未冻结（CHK-1） |
| AC-2 | `data-model.md` §3 逐字段；`ui.md` §3.5 | IT-2 ① | 未冻结（CHK-1） |
| AC-3 | `data-model.md` §7 电池三形态；`ui.md` §3.5 | IT-2 ② | 未冻结（CHK-1） |
| AC-4 | `data-model.md` §3 未知判定单点；`api.md` §2.2 | IT-1 ② | 未冻结（CHK-1） |
| AC-5 | `ui.md` §2 令牌/文案取用；`quickstart.md` §3 S-1~S-5 | S-1/S-2/S-5 | 未冻结（CHK-4 附带语种口径） |
| AC-6 | `ui.md` §3.8 按钮表（添加设备）；`api.md` §1.5 | IT-1 ④ | 未冻结（CHK-6） |
| AC-7 | `spec.md` F-2 输出（不自动跳转）；`ui.md` §3.8 | IT-2 ⑤（连同路由不变断言） | 未冻结（CHK-6） |
| AC-8 | `data-model.md` §3（bound 字段）；`ui.md` §3.8 | IT-2 ⑤ | 未冻结（CHK-6） |
| AC-9 | `data-model.md` §4 档位表；`api.md` §2.1 `moodTier` | AC 派生单测（边界十点） | 未冻结（DEC-1） |
| AC-10 | `data-model.md` §4；`ui.md` §3.6 | IT-2 ③ | 未冻结（DEC-1） |
| AC-11 | `data-model.md` §4 配色取用键映射；`quickstart.md` S-2 | AC 派生单测（令牌替换重渲染）+ S-2 | 未冻结（DEC-4） |
| AC-12 | `data-model.md` §3 越界钳制 | AC 派生单测（钳制 + 一次性记录） | 未冻结（CHK-1/INV-5） |
| AC-13 | `api.md` §2.3 互动请求；`ui.md` §3.8 | IT-3 ① | 未冻结（CHK-2/DEC-2） |
| AC-14 | `api.md` §2.3 失败呈现；`api.md` §4 错误语义 | IT-3 ②③ | 未冻结（CHK-2） |
| AC-15 | `api.md` §2.2（`home` 写入单点）；`quickstart.md` S-4 | IT-3 ④ + S-4 | 未冻结（DEC-2/DEC-3） |
| AC-16 | 机制层防抖窗口（API-1）在本屏落地；`api.md` §2.3 | IT-3 ⑤ | 未冻结（CHK-2） |
| AC-17 | `ui.md` §3.8（表情库/表盘入口）；`api.md` §1.5 | IT-1 ⑤ | 未冻结（CHK-8） |
| AC-18 | `ui.md` §3.8（导航零请求） | IT-1 ⑤（网络桩 0） | 未冻结（CHK-8） |
| AC-19 | `data-model.md` §2/§5 事件条目与映射；`api.md` §2.2 | IT-2 ④ | 未冻结（CHK-3/CHK-4） |
| AC-20 | `data-model.md` §2.1 容量上限 | IT-2 ⑥ | 未冻结（CHK-4） |
| AC-21 | `data-model.md` §8 文案键；`quickstart.md` S-1 | IT-2 ④（插值断言）+ S-1 | 未冻结（CHK-4） |
| AC-22 | `data-model.md` §6 三事件登记项；`api.md` §1.1 | AC 派生单测（登记表读取）+ IT-2（真实 registry 前置） | 未冻结（CHK-3） |
| AC-23 | `data-model.md` §3 五字段消费；`ui.md` §3.5/§3.6 | IT-2 ①②③⑤（五字段逐一） | 未冻结（CHK-3） |
| AC-24 | `data-model.md` §6（未登记帧机制层丢弃）；`api.md` §2.2 | IT-2 ⑦ | 未冻结（CHK-3） |
| AC-25 | `ui.md` UI-P2 离线形态；`api.md` §1.5（`Offline` 形态分支口径） | IT-4 ①② | 未冻结（CHK-6） |
| AC-26 | `ui.md` UI-P2；`design.md` 结论 6 | IT-4 ③ | 未冻结（CHK-6） |
| AC-27 | `ui.md` UI-P2 低电量警示；`data-model.md` §3 | IT-4 ④ | 未冻结（CHK-5） |
| AC-28 | `data-model.md` §2（流水保持）；`spec.md` F-8 | IT-4 ⑤ | 未冻结（CHK-4/CHK-6） |

  - 待补：**0 条**。本期不做（均带升级条件，见 `integration-test.md`）：互动端点真实联调（归 moecat-app server 份增量定稿后补 IT）、iOS/Android 真机实跑（归 ⑥ UAT）、像素级视觉还原（原型 HTML 未随工作区交付，归 ⑥ UAT）、心情每日衰减（CHK-7 推荐本期不做）。
  - 集成点缺口数：**0**（IP-1~IP-4 → IT-1~IT-4）。
- **下一步就绪**：**不可进 IMPLEMENT**。阻塞点：
  1. CHK-1~CHK-8 未答复（`specs/specs/moecat-home/specify/checklists.md` 本需求分节，全部附 AI 推荐）。
  2. DEC-1~DEC-4 未答复（同分节）。
  3. 依赖缺口：互动请求服务端端点未定义（归 `specs/specs/moecat-app/specify/xiaozhi-esp32-server-api.md` 增量定稿；不阻塞本组件 `sim` 装配验收，但真实联调待其定稿）。
  4. 上述闭环后还需：答复结论回写对应清单与设计 → 删除 `checklists.md` 本需求分节 → 契约（`xiaozhi-esp32-mobile-api.md` + `data-model.md`）评审冻结 → `design.md` §4 冻结后基线复检 → 追加本报告「契约冻结」轮次记录 → 进 tasks/IMPLEMENT。

## 第 2 轮 · 2026-11-05（用户纠偏：轻触是触摸终端，移动端无点击事件 · 仍阻塞在设计出口卡点）

- **触发**：用户裁定「『轻触我，和我互动吧』不是触摸 app，是触摸终端……移动端只是个普通提示文字，没有点击事件」。第 1 轮把 REQ-4 误抽取为 **App 侧可点击互动按钮**（`InteractButton` + `onPress` → HTTP 互动请求 + 失败轻提示 + 连点防抖 + `interact` 事件条目 + 互动端点依赖缺口），本次整体推翻。
- **回写清单**（先需求份后设计份，组件 `specs/specs/moecat-home/specify/` 就地增量）：`spec.md`（头部页面形态 / 状态 / 增量日志第 3 条 / 术语「互动」/ **F-4 整节重写** / F-6 / F-7 / P-1 / P-3 / 关键业务实体两行 / 边界穷尽 / 变更记录）、`checklists.md`（CHK-2、DEC-2 标记已答复并回写口径，头部状态同步）、`design.md`（结论 3 / 数据流 / 控制流 4 / §1.5 依赖缺口 / §3 / §4 / 增量日志）、`xiaozhi-esp32-mobile-api.md`（§2.3 改为零接口 / 删 `appendInteractEvent` / C-0 / §3 编排 / §4 错误语义 / 变更记录）、`xiaozhi-esp32-mobile-ui.md`（§1 按钮 4→3 / §2 `InteractButton.tsx`→`InteractHint.tsx` / §3.4 / §3.7 / §3.8 / §3.10 / §4 逐跳第 3 行 / §7）、`data-model.md`（§2.1 `kind` 去 `interact` / §5 删映射行 / §8 文案键换 `home.hint.interact` / §11）、`integration-test.md`（IP-3 重写、断言 6→4 组、分工与边界 / 矩阵 / 本期不做同步）、`quickstart.md`（新增 S-6 / P-3 / §5 / §6）。`changes.md` 索引与组件 `.loop-state.json` 同步；`requirement.md` 为原始留档、REQ-4 原文不动。
- **口径变化**：App 侧零上行请求、零失败态、零防抖、零 `interact` 事件条目；「互动端点归 server 份增量定稿」依赖缺口**取消**；心情 +1 与事件条只由用户触摸**终端设备**后设备上报、服务端推送 `state(mood)` / `touch` 帧驱动；首页保留 `home.hint.interact` 纯文本提示。
- **AC 覆盖表（本轮 delta，其余 AC 同第 1 轮表）**：

| AC | 设计条目（单点真源） | 机判手段 | 冻结态 |
|---|---|---|---|
| AC-13 | `spec.md` F-4；`ui.md` §3.7；`data-model.md` §8 `home.hint.interact` | IT-3 ① + `quickstart.md` S-6 | 未冻结（CHK-2 已裁定，分节未删） |
| AC-14 | `spec.md` F-4；`api.md` §2.3；`ui.md` §3.8 | IT-3 ② + S-6 | 未冻结（CHK-2 已裁定，分节未删） |
| AC-15 | `spec.md` F-4 / F-7；`api.md` §2.2；`quickstart.md` S-4 | IT-3 ③ + S-4 | 未冻结（DEC-2 已裁定，分节未删） |
| AC-16 | `spec.md` F-4 / F-6；`data-model.md` §5 | IT-3 ④（帧注入 + 上行 0） | 未冻结（CHK-2 已裁定，分节未删） |
| AC-19 / AC-20 / AC-21 | `data-model.md` §2/§5（条目类型只余 `imu`/`touch`）；`api.md` §2.2 | IT-2 ④⑥ + S-1 | 未冻结（CHK-3/CHK-4） |

  - 集成点矩阵缺口数：**0**（IP-1~IP-4 → IT-1~IT-4，IP-3 重定义后仍由 IT-3 接住）。
  - 本轮为纯设计文档纠偏，**未跑构建/测试**（无代码变更；S-1~S-6 与 IT-1~IT-4 的目标代码尚未实现）。
- **下一步就绪**：**不可进 IMPLEMENT**。待人工答复 CHK-1、CHK-3~CHK-8 与 DEC-1、DEC-3、DEC-4 → 结论回写 → 删除 `checklists.md` 本需求分节 → 契约冻结 → 追加本报告「契约冻结」轮 → 进 tasks/IMPLEMENT。

## 第 3 轮 · 2026-11-05（用户拍板「按 B 落盘」· 补齐 server / embedded2 能力 · 仍停在设计出口卡点）

- **触发链**：用户质疑「怎么没有 server 端和 embedded 端能力呢，server 端要推送电池、心情这些数据，embedded 要采集并推送电池数据」→ 取证确认上游三段（采集/上报/转写推送）均只有通道契约、无业务实现 → AI 误以「纯消费方」为方案前提 → 用户追问「谁说 moecat 是纯消费方的？」→ 取证 `requirement.md:5` / `report.md:7` 确认用户只拍板「单独建 spec + 复用机制层且 moecat-app 零修改」，「纯消费方」是 AI 在 `design.md:9/13` 等处自封边界，且「加 server/embedded2 份会双源」的判断与 `sleep` 组件既有分份惯例相悖 → AI 收回方案 A，改推荐 B → 用户回「按 B 落盘」（显式拍板，含 B 的默认口径「mood 由服务端维护，固件只上报原始事实」）。
- **落盘清单**（先需求份后设计份，组件 `specs/specs/moecat-home/`）：
  - 新增两份设计份：`specify/xiaozhi-esp32-server-api.md`（C-0 / 现状取证 / §1.1~§1.7 受理与推送契约 / §2 代码落点 / §3 持久化⟪待 DEC-5⟫ / §4 不破坏面 / §5 验证手段 / §6 基线符合性）、`specify/xiaozhi-esp32-embedded2-api.md`（C-0 / 现状取证 / §1.1~§1.5 采集与上行契约 / §2 代码落点 / §3 内部边界 / §4 闭环图 / §5 验证手段含 QEMU 5590–5599 端口纪律 / §6 基线符合性）。
  - `spec.md`：F-9 / F-10、AC-29~AC-35、INV-6 / INV-7、P-5、SC-4、术语 3 项、关键业务实体 3 项、边界穷尽跨端口径、头部三子工程说明、增量日志第 4 条、变更记录第 3 条。
  - `design.md`：结论 1 定位推翻、一句话方案、数据流三段式、§1.5 三条缺口改为本组件内闭环、§3 三端代码落点、§4 增 server/embedded2 AGENTS.md 核对行、§5 复杂度、增量日志第 3 条；`data-model.md`（§1 / §6 / §9 / 头部）、`xiaozhi-esp32-mobile-api.md` C-0、`integration-test.md`（IP-5 / IT-5）、`quickstart.md`（三端命令 + IT-5）、`checklists.md`（CHK-7 措辞、新增 CHK-9 / DEC-5）同步。
  - 索引与状态：`specs/specs/specs.md` 第 45 行、`changes/changes.md` 第 55 行、组件 `.loop-state.json`、本报告第 3 轮。`requirement.md` 原始留档不动；`specs/specs/moecat-app/` 八份零修改。
- **口径**：固件只上报原始事实（`battery`/`charging`/`touch`/`picked`/`shaken`），**不上报 `mood`**；`mood` 由服务端按 `device_event` 累加并钳制 [0,100]，经冻结通道推 `state`；移动端零本地累加。app 通道、鉴权、`{t:'evt',n,s,d}` 帧形状、`d.deviceId`、按用户推绑定设备、重连快照全部引用 moecat-app 冻结契约，本组件只登记业务事件名/载荷与转写映射表（即其 §3.3 留口的定稿内容）。每日衰减本期不做真实定时（CHK-7）。
- **AC 覆盖表（本轮 delta，其余 AC 同第 1/2 轮表）**：

| AC | 设计条目（单点真源） | 机判手段 | 冻结态 |
|---|---|---|---|
| AC-29 | `spec.md` F-9；`xiaozhi-esp32-embedded2-api.md` §1.1 | embedded2 host 单测 + QEMU 集成测试 | 未冻结 |
| AC-30 | `spec.md` F-9/F-10；embedded2 份 §1.3；server 份 §1.1/§1.3/§1.5 | QEMU 抓帧 + server pytest + IT-5 ① | 未冻结 |
| AC-31 | `spec.md` F-9/F-10；embedded2 份 §1.2/§1.4；server 份 §1.2/§1.4 | 同上 + IT-5 ② | 未冻结 |
| AC-32 | `spec.md` F-10；server 份 §1.6 | server pytest + 两端静态扫描 + IT-5 ③ | 未冻结（mood 初值见 CHK-9） |
| AC-33 | `spec.md` F-10；server 份 §1.7 | server pytest 多连接桩 + IT-5 ④ | 未冻结 |
| AC-34 | `spec.md` F-10；server 份 §1.7（引用 moecat-app §3.4） | server pytest + IT-5 ⑤ | 未冻结 |
| AC-35 | `spec.md` F-10；`integration-test.md` IP-5 | mobile `sim` 装配 IT-1~IT-4 全绿 + IT-5 ⑥ | 未冻结 |

  - 集成点矩阵缺口数：**0**（IP-1~IP-5 → IT-1~IT-5）。
  - 本轮为**纯设计文档落盘**，未跑构建/测试（三端实现代码均未落地）；验证手段已写入 `quickstart.md` §1 与两份新设计份 §5。
- **下一步就绪**：**不可进 IMPLEMENT**。待人工答复 CHK-1、CHK-3~CHK-9 与 DEC-1、DEC-3~DEC-5 → 结论回写 → 删除 `checklists.md` 本需求分节 → 契约（mobile-api + data-model + server-api + embedded2-api 四份）评审冻结 → `design.md` §4 冻结后基线复检 → 追加本报告「契约冻结」轮 → 进 tasks/IMPLEMENT。

## 第 4 轮 · 2026-11-06（契约冻结轮：11 项 CHK/DEC 全按推荐答复 · 设计出口卡点通过 · 进 IMPLEMENT）

- **触发**：用户指令「实现moecat-home」→ AI 汇报设计出口卡点（11 项待答复 CHK/DEC），用户显式拍板：① 11 项**全部按 AI 推荐口径答复**；② 实现范围**三端一次全做**（mobile / server / embedded2）。
- **答复口径（回写定稿）**：CHK-1 未知态 `--`/「未连接」；CHK-3 `imu{action?:'picked'|'shaken'}` / `touch{}` 最小载荷；CHK-4 事件条容量 5 条、时间 `HH:MM`（附带语种口径定稿 zh + en）；CHK-5 低电量阈值 20%（`charging=true` 豁免）；CHK-6 离线 = `Main` 屏内形态分支（不导航切屏、`online` 缺失不误切）；CHK-7 每日衰减本期不做；CHK-8 入口卡纯导航零请求；CHK-9 mood 初值 100；DEC-1 `mood.ts` 档位单点纯函数；DEC-3 `events.ts` 事件条搬运模块；DEC-4 资源登记处增量+缺项占位；DEC-5 server 落库 `t_device_state`（Flyway 前向-only 迁移，删「进程内过渡」口径）。
- **回写清单**：`checklists.md`（分节删除、转留痕索引）；`spec.md`（状态改已冻结、F-6/F-7/F-8/F-10 与术语/关键业务实体 ⟪待⟫ 标记替换、增量日志与变更记录各 +1）；`design.md`（头部契约状态、结论 2/5/8、数据流、§1.5、§3 登记处增量表、**§4 基线复检改「已执行」**、增量日志 +1）；`data-model.md`（头部、§1、§2、§5、§6、§8、§9、变更记录 +1）；`xiaozhi-esp32-mobile-api.md`（状态、§1.1、§1.4、§2.2、变更记录 +1）；`xiaozhi-esp32-mobile-ui.md`（状态、§3.9、UI-P2 §3.5、§6、变更记录 +1）；`xiaozhi-esp32-server-api.md`（状态、§1.6、§3 改定稿 A、§6、变更记录 +1）；`xiaozhi-esp32-embedded2-api.md`（状态、变更记录 +1）；`quickstart.md`（状态行常量定稿、变更记录 +1）；`changes.md` 第 55 行状态段追加第 4 轮；组件 `.loop-state.json` 重写（frozen 批 + `currentStep=IMPLEMENT`）。`requirement.md` 原始留档不动；`specs/specs/moecat-app/` 八份零修改。
- **基线复检**：三份子工程 `AGENTS.md` 逐条重读核对——mobile（Moe-Cat 域落点 / 令牌与文案单源 / `__tests__/` 测试约定）、server（Flyway SQLite 方言纯 SQL 迁移 / `t_` 前缀 / 字段避保留字 / 异步优先 / loguru / pytest tests/）、embedded2（`main → board_<x> → framework` / 板参数走板组件 / `test/<module>/` / L1 host 统一入口 `test/run_all_host_tests.sh` / QEMU 端口 5590–5599 / `-DBUILD_TESTS=1` 组件级 UT）——`design.md` §4 表结论全部维持成立，实现期复检项转阶段 C。
- **卡点核验**：CHK/DEC 全部闭环回写并删分节 ✅；四份契约（mobile-api / server-api / embedded2-api / data-model）评审冻结 ✅；`integration-test.md` 集成点矩阵缺口 0（IP-1~IP-5 → IT-1~IT-5）✅；每条 AC 在 `spec.md` 无「本期不做」静默缺口（边界穷尽「不适用」节已列豁免与升级条件）✅；`.loop-state.json` 含 frozen 批 ✅。
- **下一步就绪**：**可进 IMPLEMENT**（阶段 A 拆任务自动派生、无人工门）。

## 第 5 轮 · 2026-11-06（③ IMPLEMENT 交付：T1~T26 三端全绿 · 阶段 C 归档）

- **执行方式**：阶段 A 自动派生 26 任务（`tasks/tasks.md`，六要素 + AC 映射 + 并行组）→ 阶段 B 三工程并行（mobile/server/embedded2 各一子代理；因账号并发上限=1，server 端由主会话串行兜底实现、代理恢复后逐件对照冻结契约复核加固）→ 阶段 C 完工检查与归档（机器循环，无人工门）。
- **逐端结论**：
  - mobile（T1~T15）：12 个源文件（`src/moecat/home/`）+ 机制层登记处 6 处增量（三事件 / `home` 分区装配 / 文案 30 键 zh+en / 资源 12 行 / `Main` 屏接线 / 域出口装配行）；`npm test` 39 套件 231 用例 0 失败（基线 159 → +72，机制层既有全绿）、IT-1~IT-4 22 用例、`tsc --noEmit` 0 错、S-1~S-6 静态扫描全 0（`store.write('home'` 恰 1 处=events.ts）。测试先红证据齐（T6/T8/T10 模块不存在即红）。
  - server（T16~T20）：`t_device_state` 迁移三处同步（`V20261106003053`，db_migrate 实跑幂等）+ `device_state`/`device_event` 两 handler（真实 `TextMessageHandlerRegistry` 分发，禁改面零 diff）+ `core/api/moecat_home_forward.py`（转写映射 §1.5 单点、心情维护初值 100/+1 钳制/120ms 去重、app 连接内存 seam——真实通道归 `20261104_moecat-server-channel` 零改动）；定向 17 passed（含先红回放证据）、全量 272 passed。
  - embedded2（T21~T24）：`waveshare_pmu.cc Poll()` 真实采集（AXP2101 寄存器 0xA4/0x01，出处=旧工程公共驱动+数据手册，注释留证）+ `main/xiaozhi/device_report_policy` 纯逻辑单点 + `SendTyped` 清册 +2（信封零改动）+ board_qemu REPL 注入；host 单测 11 用例（AC/INV 号入名，统一 runner OK）、双板 `idf.py build` exit 0、QEMU（端口 5590）抓帧与 IP-5 样本逐字一致、120ms 去重线上验证。
  - 跨端 IT-5（T25）：三端以同一组帧样本串联——server pytest 段（真实 `TextMessageProcessor` 全链 5 用例）+ mobile 段（`MoeCatHomeDeviceStateIT.test.tsx` 4 用例）+ 设备段（QEMU frames.log）。
- **完工检查**：AC-1~AC-35 逐号 grep 全命中（零命中 0 条）；集成点矩阵缺口 0（IP-1~IP-5 → IT-1~IT-5 全回填实跑）；装配同构核验通过（真装配链 + sim 注入 / 真实分发链 / 真实 SendTyped 产物）；缺口四分类全 0（三处超任务字面的改动均有正当理由并留痕）；实现暴露 SPEC 问题 2 处已按 I-4.1/I-4.2 先改文档后改码（资源计数 11→12、S-5 扫描口径校准）。
- **存量环境性失败（与本需求无关）**：server `test_db_migration.py` 2 例（断言被既有 V20261028 打破）、`test_clock_package_*`（打包器脚本不在仓）；embedded2 host `clock_pack_roundtrip`（同因）；mobile lint 203 error 全在 `dist/` 与旧屏（基线既有）。
- **归档动作**：`changes.md` 状态置 IMPLEMENT 交付；tasks 分节清除、`.loop-state.json` 删除（快照先落 `specs/specs/moecat-home/review/review.md`）；本报告追加第 5 轮。
- **下一步就绪**：④ 代码审核（AI 初审 + 人工终审 + C1~C4 复核，在 review.md 续写）→ ⑤ 用户验收测试。

## 第 6 轮：用户验收纠偏——按界面原型重做（2026-11-07）

- **纠偏事由**：⑤ 用户验收判「moecat-home 没按界面原型实现」。溯源：首轮实现时原型未随工作区交付（ui.md 事实源说明留痕），布局按 requirement.md 自行落成通用深色卡片风。本轮取得原型（Moe-Cat 设计源 `design/project/Main.dc.html` / `Offline.dc.html` + `design/assets/` 位图）后**按原型同构重做呈现层**。
- **三项拍板**（AskUserQuestion 留痕）：①「轻触我」= 纯提示文字，仅按原型 chip 样式（维持 2026-11-05 定稿）；② 事件条 = 单条状态条（最新一条 + 发光绿点 + HH:MM），流水容量 5 与写入逻辑不变；③ 离线卡双按钮都做——「重新连接」为点击置灰「连接中…」约 2.5s 的**纯前端演示态**（零真实网络，INV-4 豁免经用户拍板并已在 data-model §8 / ui.md UI-P2 留痕）。
- **呈现层重做范围**：hero 通栏图（离线灰阶变体，ffmpeg 预生成）打底、品牌区（Moe-Cat X 渐变字标 + 爪印 + 未绑定添加胶囊钮）、问候区、原型状态胶囊、76px 横排心情卡（bound 才呈现，卡槽 sc-if 换虚线添加卡）、带预览图入口卡（表情主题包/时钟表盘）、单条事件条、离线卡（断连圆标 + 检查面板 + 双按钮）+ 橙色低电量警示卡；取值色/字号落入机制层主题 `home` 令牌组（`theme/values.ts`，同 `login` 组先例），原型内联 SVG 以共享 `home/visuals.tsx` 复刻（LoginScreen 先例）。设备管理入口卡（20261107_device_manage 共存改动）保留并对齐原型语言。
- **spec 回流**（I-4.4.1）：`data-model.md` §7 资源 12→16 id（位图真实 ESM 登记）、§8 键 30→46、§11 变更记录；`xiaozhi-esp32-mobile-ui.md` 事实源说明 / §2 树（+`visuals.tsx`）/ §3.5~§3.9 / UI-P2 §3.5 / 两处变更记录。
- **测试对齐**：单测 46 + IT 27 全绿；因呈现变更同步的断言——事件条单条（FrameIT④⑥、DeviceStateIT②replay、OfflineIT⑤ 只断最新一条在屏，流水断言不变）、未绑定冷启动卡槽 = 添加卡（ScreenIT①②、HomeScreen.test）、心情卡 bound 门控（各 mood 用例先注 `bound:true`）、档位 tip 文案对齐原型、AC-11 路径改断 `home-mood-value` 颜色 = `home.moodHappy[0]`。
- **连带修复（非本需求代码，实测踩坑）**：`device/slices.ts` `getDevices()` 回落 `{...EMPTY}` 每调用产生新引用，`useDevices`（useSyncExternalStore）在拓扑穷举导航无限重渲染——改回稳定引用 `EMPTY` 并注释留证；`nav.test.tsx` 两处 `表情库` 文案标记与 AI 屏去标题化断言（另一会话 2026-11-07 改动所引）一并校准。
- **验证**：`npx tsc --noEmit` 过；`npm test` 55 套件 341 用例全绿（7 skipped 为既有跳过）；`eslint` 本轮触达目录（home/theme/assets/device slices）0 告警（仓内 208 error 基线均在 dist 与旧屏，与本轮无关）。
