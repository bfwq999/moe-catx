# 设计主纲：moecat-remind — 提醒设置

> 配套设计份：`data-model.md`（表/字段/字典/键集）、`xiaozhi-esp32-server-api.md`（服务端接口）、`xiaozhi-esp32-mobile-ui.md`（移动端界面与模块契约）、`integration-test.md`（跨单元集成测试）、`quickstart.md`（落地与机判）。
> 覆盖 AC：AC-1~AC-31（本期不做项 AC-14 / AC-21 / AC-27 / AC-31 已在 `spec.md` 就地标注）。
> **状态**：设计冻结（2026-11-11；含用户纠偏：单表 `t_reminders` / 双写 / 语音 MCP）。CHK-1~17、DEC-1~11 全部裁定并回写；契约冻结，不进入 ③ IMPLEMENT。

## 1. 技术方案总览与设计思想

- **一条上行链路，零设备直连**：页面事件处理器直接调统一请求封装发 HTTP 到服务端语义端点，消费统一响应体；原型脚本的 `set_alarm` / `pomodoro` / `set_reminder` 是演示装置，不迁移。理由：机制层已冻结「上行 HTTP 按实际参数 + 统一响应体、对话对象只有服务端」（`moecat-app` INV-10/11），照抄原型需新建 BLE/设备 WS 直连装配，属重复造且违反契约。[← 20261102_moecat-remind]
- **双写：服务端库为配置真相 + 设备端本地存储为离线副本**：进页一次拉取三类数据写单一 `remind` 分区；每次增改删启停成功后以响应回填；失败回滚。服务端落库为本操作成功判据，设备端同步经既有 MCP 下发链（失败仅告警不阻断）。理由：用户明确要求提醒数据「同步记录到设备端和数据库、设备端离线还能响」，与既有 `t_alarms`+`device_alarm_id`+设备 NVS 语义一致；跨会话保留由服务端库保证、离线响铃由设备副本保证。[← 20261102_moecat-remind]
- **复用既有闹钟能力、不改既有端点**：新增 `/xiaozhi/app/remind/*` 六个语义端点输出统一响应体，内部复用 `Alarm` ORM 与 `call_mcp_tool` 下发链；既有 `/xiaozhi/alarm/*` 四端点保持 `success` 平铺响应体不动。理由：既有四端点有 14 条既有单测与旧消费方，改响应体属无谓回归；而统一响应体是移动端唯一判定源，故以新端点承接。[← 20261102_moecat-remind]
- **DDL 全部自建、前向-only**：单表 `t_reminders`（`kind` 区分 alarm/custom/pomodoro，合并原 `t_alarms`+`t_reminders`+`t_pomodoro_configs`，既有 `t_alarms` 经迁移并入并标记废弃）；迁移落 `sql/migrations/V<时间戳>__*.sql`，`sql/schema.sql` 快照与 `core/user/models.py` ORM 三处同步。**按 workspace 规则「数据库规范：自建表，禁用 VP 实体配置」，本需求不调用 `vp-config`、不建任何 VP 实体/视图/字典/菜单配置**；设计前置的「既有数据模型核对」改以工程内三处事实源（`sql/schema.sql` / `sql/migrations/` / `core/user/models.py`）为准，核对结论：闹钟与两类提醒统一合并为单表（`kind` 区分）。[← 20261102_moecat-remind]
- **原型 1:1 还原但按工程机制改写载体**：几何/交互/文案逐元素对齐 `Remind.dc.html`；文案走 `remind.*` 键集（zh/en 全量必填）、色值走 `remind` 令牌域组、图标走内联 SVG 组件、状态走单一分区。理由：沿用 `20261102_moecat-ai` ⑤ 验收纠偏「按原型开发」先例，同时满足工程「页面零字面量」红线。[← 20261102_moecat-remind]
- **真实触发为显式依赖缺口（2026-11-12 CHK-18~24 已部分交付，2026-11-13 第 5 轮扩为三种）**：闹钟侧 `self.alarm.*` 工具 + 响铃/贪睡状态机已由 F-7 交付（AC-35~AC-40）；第 5 轮将自定义提醒（`self.reminder.*` + 本地存储 + 间隔触发播报，AC-41~AC-43/AC-27）与番茄钟（`self.pomodoro.*` + 本地运行屏显/阶段/结束提醒 + 上行 `evt:pomodoro`，AC-44~AC-46/AC-21）升级为本期交付；设备端三种提醒执行属本组件 F-7 同组件扩展（非跨仓底座），经既有 MCP 下发链 + 设备本地存储/状态机实现，详见 §3.2 / §3.3。[← 20261102_moecat-remind · 2026-11-13 扩]
- **数据与控制流主干**：`我的 → Remind 屏 → 进页拉取 API-1 → 服务端读三表 → 统一响应体 → 写 remind 分区 → 三 Tab 渲染`；`用户操作 → 语义端点 API-2~6 → 参数校验 → 落库（+ 闹钟尝试下发）→ 响应 → 乐观值确认或回滚`；`番茄钟动作 → API-6 受理 → 本地 setInterval 计时 → 阶段/轮次状态机`。[← 20261102_moecat-remind]

## 2. 技术上下文

| 项 | 取值 |
| --- | --- |
| 移动端 | React Native 0.86 / React 19.2.3 / TypeScript / React Native StyleSheet / `react-native-svg`；三端（iOS/Android/Web）共用一份代码 |
| 服务端 | Python 3.10 / aiohttp / SQLAlchemy ORM / loguru；HTTP 路径前缀 `/xiaozhi/`；统一鉴权中间件（JWT，`request["user_id"]`） |
| 存储 | SQLite；迁移 `V<yyyymmddHHMMSS>__*.sql` 前向-only，`sql/schema.sql` 最终态快照，ORM 为运行时事实源 |
| 固件 | ESP-IDF v6.0.2 / esp32s3；F-7 设备端闹钟执行（2026-11-12 CHK-18~24 扩范围，§3.1） |
| 测试 | mobile：Jest + `react-test-renderer` + tsc + lint + Web 构建；server：pytest + 独立临时文件库 + 动态端口真实服务 |
| 约束 | 页面零文案/色值字面量；零设备直连；不改机制层实现；不调 `vp-config`；不占常驻端口 8000/8003/8013/8081 |
| 规模 | 1 屏 3 Tab + 1 个共用编辑子屏；6 个语义端点；单表 `t_reminders`；46 条 AC（含 F-7 固件 AC-35~AC-46，第 5 轮新增 AC-41~AC-46） |

## 3. Project Structure（源码目录结构）

```
xiaozhi-esp32-mobile/                       # 子工程 ID: xiaozhi-esp32-mobile
├── App.tsx                                 # 不改（根入口仍渲染 MoeCatApp）
└── src/moecat/
    ├── nav/registry.ts                     # 修改：Remind 行 component: null → RemindScreen + 新增 RemindEditor 行（唯一屏注册点）
    ├── i18n/schema.ts                      # 修改：追加 REMIND_TEXT_KEYS 到 MoeCatTextKey 联合
    ├── i18n/locales/zh.ts                  # 修改：remind.* 中文全量必填
    ├── i18n/locales/en.ts                  # 修改：remind.* 英文全量必填
    ├── theme/schema.ts                     # 修改：声明 remind 域组键集
    ├── theme/values.ts                     # 修改：remind 域组唯一取值
    ├── assets/registry.entries.ts          # 不改（本期零位图资源，DEC-6）
    └── remind/                             # 新增：本组件业务域
        ├── index.ts                        # 新增：幂等装配（注册 remind 分区 + 请求路径常量）
        ├── RemindScreen.tsx                # 新增：UI-C1 三 Tab 主屏（首行 import './index' 触发装配）
        ├── AlarmTab.tsx                    # 新增：闹钟列表 + 开关 + 添加入口
        ├── PomodoroTab.tsx                 # 新增：环形进度 + 档位 + 控制按钮
        ├── CustomReminderTab.tsx           # 新增：自定义提醒列表 + 开关 + 新建入口
        ├── EditorScreen.tsx                # 新增：UI-C2/UI-C3 共用的编辑子屏（注册 key RemindEditor；闹钟/提醒两套字段）
        ├── icons.tsx                       # 新增：SVG 图标（水滴 / 久坐 / 加号 / 返回），描边取 remind 令牌
        ├── api.ts                          # 新增：6 个语义请求的统一请求封装调用 + 响应体归一
        ├── state.ts                        # 新增：remind 分区定义、纯函数状态机（番茄钟/回滚/映射）
        ├── types.ts                        # 新增：闹钟/自定义提醒/番茄钟配置的业务类型
        └── i18n-entries.ts                 # 新增：REMIND_TEXT_KEYS 键集声明（零文案字面量）

xiaozhi-esp32-server/                       # 子工程 ID: xiaozhi-esp32-server
├── core/http_server.py                     # 修改：注册 6 条 /xiaozhi/app/remind/* 路由（含 OPTIONS）
├── core/api/remind_handler.py              # 新增：RemindHandler（6 端点 + 参数校验 + 统一响应体 + 落库编排）
├── core/user/models.py                     # 修改：Alarm 扩 sound 列；新增 Reminder / PomodoroConfig 两个 ORM
├── sql/migrations/V20261110220000__add_remind.sql        # 新增：t_alarms 扩列 + t_reminders + t_pomodoro_configs
├── sql/schema.sql                          # 修改：最终态快照三处同步
└── tests/test_remind.py                    # 新增：端点单测 + IT-2/IT-3/IT-7 服务端段

xiaozhi-esp32-embedded2/                    # 子工程 ID: xiaozhi-esp32-embedded2（F-7 设备端三种提醒执行，CHK-18~24 + 第 5 轮扩）
├── main/alarm/                             # 新增：提醒应用域（业务态，依赖方向 main → framework；判据为 header-only 零依赖内核）
│   ├── include/alarm_core.h                #   闹钟判据内核（AC-35~36/DM-7；host 测试共用同一份代码）
│   ├── include/alarm_ring.h                #   响铃会话判据内核 + 内置铃声合成（AC-37~39/CHK-19）
│   ├── include/reminder_core.h             #   第 5 轮新增：自定义提醒判据内核（AC-41~43/DM-7.1：校验/增删改/JSON/间隔网格推算/到点匹配）
│   ├── include/reminder_store.h            #   第 5 轮新增：/reminder/reminders.json + NVS 两键声明（DM-7.1）
│   ├── include/reminder_app.h              #   第 5 轮新增：ReminderApp 声明（四工具 + 排程 + 到点播报）
│   ├── include/pomodoro_core.h             #   第 5 轮新增：番茄钟判据内核（AC-44~46/DM-7.2：config 校验/JSON + 阶段状态机内联）
│   ├── include/pomodoro_store.h            #   第 5 轮新增：/pomodoro/config.json + NVS 一键声明（DM-7.2）
│   ├── include/pomodoro_app.h              #   第 5 轮新增：PomodoroApp 声明（Application + Subscriber，AppManager 编排）
│   ├── alarm_app.cc                        #   实现：闹钟四工具注册 + 落库编排 + 墙钟校正 + kAlarmRinging 响铃呈现（含 ring_controller 职能，第 4 轮并入）
│   ├── alarm_store.cc                      #   littlefs 闹钟副本 + NVS 元数据（DM-7；同构薄壳）
│   ├── reminder_app.cc                     #   第 5 轮新增：self.reminder.* 四工具注册 + 间隔网格排程 + 到点播报（在线 SendUserText / 离线铃声+表情+屏显文字，DEC-12a）
│   ├── reminder_store.cc                   #   第 5 轮新增：littlefs 自定义提醒副本 + NVS 元数据（DM-7.1）
│   ├── pomodoro_app.cc                     #   第 5 轮新增：self.pomodoro.* 三工具注册 + 1s 节拍阶段推进 + kPomodoro 全屏屏显 + 阶段结束提醒 + evt-pomodoro 上行帧（AC-44~46）
│   └── pomodoro_store.cc                   #   第 5 轮新增：littlefs 番茄钟配置 + NVS 元数据（DM-7.2）
└── components/framework/                   # 零改动：复用 RtcDevice（SetAlarm/kClock）+ 存储门面（nvs+littlefs）+ 状态机 + 事件总线 + app WS 上行
```

### 3.1 固件子工程设计（xiaozhi-esp32-embedded2 · F-7 · CHK-18~24 裁定口径）

- **工具注册（AC-35）**：四个 MCP 工具按既有 `self.*` user_only 口径注册（不在 tools/list 上报，服务端 `skip_has_tool=True` 调用）。`add/update` 参数 = `hour/minute/repeat/enabled/label/server_now_epoch_ms`，落盘本地副本后回包 `{slot}`（0–9，服务端回填 `device_slot`）；`delete` 参数 = `{slot}`；`sync` 参数 = `{server_now_epoch_ms, alarms:[…]}` 全量覆盖本地副本。非法参数（时间/掩码越界）回错误、不改副本。
- **墙钟与排程（AC-36/AC-37）**：每次工具调用携带 `server_now_epoch_ms`，设备据此校正本地墙钟（无 NTP 依赖）；repeat 掩码（0=单次 / 127=每天 / 位掩码周几）由设备本地推算下一次触发时刻，经 `RtcDevice::SetAlarm` 排程最近一次；响铃结束后对 repeat 条目本地重算下一次。
- **响铃状态机（AC-37/AC-38）**：RTC `kClock` 到点 → 抢占进入 `kAlarmRinging`（保存原状态，复用 `app_device_context.h` 预留的 A14 抢占口径）→ 亮灯 + 播放本地铃声资源（meow/bird 内置）+ 开心笑表情；触摸关闭 → 恢复原状态；5 分钟无操作重响一次（贪睡 1 次，本地重排程），再未关闭本轮结束。
- **本地存储（CHK-21）**：条目本体走统一存储门面 **littlefs**（`/alarm/alarms.json`，≤10 条，掉电安全）；NVS 只存元数据（副本版本号 / 最后同步时间戳，全量同步比对用）。
- **离线响铃（CHK-22）**：响铃与排程完全不依赖网络；断网期间本地副本照常执行。
- **服务端衔接（AC-36/AC-40）**：设备 MCP 就绪时服务端执行一次 `self.alarm.sync` 全量下发；保存/更新/删除沿用既有下发链，失败记录带结果字段（工具名/设备 id/错误摘要）的告警日志、不阻断保存（CHK-24，静默降级口径仅日志升级）。

### 3.2 自定义提醒设备执行（F-7 · 第 5 轮扩 · AC-41~AC-43 / AC-27）

- **工具注册（AC-41）**：四个 MCP 工具按 `self.*` user_only 口径注册（`self.reminder.add/update/delete/sync`）；`add/update` 参数 = `title/content/interval_minutes/startTime?/endTime?/days/enabled/server_now_epoch_ms`（与冻结契约 C-9 同名：间隔/起止时间用列名风格 `interval_minutes` 等，起止时间为可选段；2026-11-14 笔误对齐：本行原误写 REST 键名 camelCase），落盘本地副本（与闹钟独立的条目集）后回包 `{slot}`（服务端回填 `device_slot`）；`delete` 参数 = `{slot}`；`sync` 参数 = `{server_now_epoch_ms, reminders:[…]}` 全量覆盖。非法参数（间隔 1–1440 越界 / 起止时间 / 掩码 0–127 越界）回错误、不改副本。
- **触发与播报（AC-42）**：每次工具调用携带 `server_now_epoch_ms` 校正本地墙钟；设备按本地墙钟 + `intervalMinutes` + 生效时间段（`startTime`/`endTime`）+ 重复日（`days` 掩码）本地推算下一次触发时刻；到点播报——在线经小智服务 / 大模型返回提示（走既有 TTS 管线），离线本地预置铃声 + 表情 + 屏显提醒文字（DEC-12a 推荐，离线零依赖）；断网期间照常触发（与闹钟同机制，不依赖网络）。
- **存储（AC-43）**：与闹钟共用统一存储门面 **littlefs**（各自独立条目集，自定义提醒上限 **≤10**，DEC-12b，与闹钟同口径）+ NVS 元数据（副本版本 / 最后同步时间戳）；掉电安全。播报形态已裁定（DEC-12a）：在线经小智服务 / 大模型返回提示走既有 TTS 管线，离线本地预置铃声 + 表情 + 屏显提醒文字。

### 3.3 番茄钟设备执行（F-7 · 第 5 轮扩 · AC-44~AC-46 / AC-21）

- **工具注册（AC-44）**：三个 MCP 工具按 `self.*` user_only 口径注册（`self.pomodoro.config` / `self.pomodoro.start` / `self.pomodoro.stop`）；`config` 参数 = `focus_minutes/rest_minutes/rounds + server_now_epoch_ms`（与冻结契约 C-10 同名，2026-11-14 笔误对齐：本行原误写 REST 键名 camelCase）；`start` 驱动设备本地运行番茄钟、`stop` 终止；设备离线期间配置副本保留。
- **本地运行与屏显（AC-45）**：设备本地状态机跑专注/休息阶段，作为**独立全屏 app 状态**（类似 `clock_app`，DEC-12d）屏显倒计时（`MM:SS`）+ 阶段文案 + 第 N/rounds 轮；阶段切换本地推算；阶段结束（专注→休息、休息→下一轮专注或第 rounds 轮结束）设备提醒（铃声/表情）；断网照常运行。运行控制：`config` 经 MCP 下发；`start`/`stop` 仅由服务端经既有下发链触发，设备本地不提供番茄钟启停 UI（DEC-12c，符合 INV-2 唯一对话方=服务端）。
- **上行帧（AC-46）**：阶段变化与结束经 app WS 上行 `evt:pomodoro` 帧（含 `phase`/`round`/`remaining`）；该帧仅作状态同步，服务端配置真相仍在 `t_reminders` kind=pomodoro，不依赖此帧；设备上行失败不影响本地运行。

### 3.4 到点播报形态（F-7 · 第 6 轮 DEC-13 · AC-27 / AC-37 / AC-42 / AC-45）

> 本小节统一三类提醒（闹钟 / 自定义提醒 / 番茄钟）的到点播报形态，覆盖 §3.1~§3.3 的「到点 / 阶段结束提醒」口径；`sound` 字段保留为后续铃声扩展位，本期不驱动设备到点提示音。

- **双路径判定（三类同源）**：到点后先尝试在线路径——设备端按类型取预置语气模板，与用户配置内容拼接成一段上行文本，经 `app::App::SendUserText` 走既有会话管线（→ 大模型 → TTS）；返回成功即**以语音为提醒**，不再本地播报、不叠加表情/屏显。失败（离线 / 会话未就绪 / 未绑定 / `SendUserText` 返回 false）立即回退离线路径。判定只在派发任务内执行，不在 esp_timer 回调内。
- **离线路径（统一到点提示音）**：本地「嘀嘀嘀」蜂鸣音 `kToneBeep`（`alarm_ring.h`：16kHz、880Hz 正弦开窗、单声 120ms、间隔 120ms、3 短音 × 2 轮、峰值 40% 满幅、总长 1.44s、确定性渲染），零网络依赖；并按各自既有形态叠加——闹钟进 `kAlarmRinging`（亮灯 + 表情 + 触摸关闭 / 贪睡 1 次，AC-37/38）、自定义提醒叠加表情 + 屏显提醒文字（AC-27/42）、番茄钟叠加表情（AC-45）。
- **语气模板（设备端单点 · 2026-11-30 第 7 轮角色设定化）**：三类在线提示词统一改为**角色设定风格**——先给大模型设定角色与情境，再下达提醒任务，让大模型以该角色口吻生成叫床/提醒语音；闹钟叫床「你现在是一个闹钟，现在时间到了，请元气满满地大声叫主人起床」+ 用户配置 `label`；自定义提醒「你现在是提醒助手，到点了，请提醒主人：」+ 其 `content`；番茄钟按阶段取角色设定模板（专注→休息「你现在是番茄钟，专注时间到了，请温柔地提醒主人休息放松：时间到了，喝口水休息休息一下吧～」、休息→下一轮「你现在是番茄钟，休息结束了，请鼓励主人开始下一轮专注」、全部完成「你现在是番茄钟，全部轮次完成啦，请祝贺主人为自己鼓个掌」）。模板常量落固件 `main/alarm/`，服务端与移动端零改动。
- **闹钟在线循环叫床（AC-47 · §3.5）**：见下节。
- **回调浅栈纪律（沿 AlarmApp / ReminderApp 先例）**：esp_timer 回调（一次性 / 1s 周期）只做匹配判定、重排程、显示原语与任务 Launch；会话协商（`SendUserText→StartChat`）、表情装载链（读 littlefs）、codec 阻塞写一律 Launch 到片内栈任务——闹钟 16KB 分发任务、自定义提醒 16KB 分发任务、番茄钟 8KB alert 任务。
- **不变项**：`evt:pomodoro` 上行帧（AC-46）在在线 / 离线两路径均照常发送；本地存储副本、墙钟校正、排程与 `sync` 全量覆盖（AC-35/36/41~44）口径不变；服务端与移动端零改动。
- **验收映射**：IT-9④（闹钟到点统一蜂鸣）、IT-9⑨⑩（在线循环叫床：15s 重发节奏 + 唤醒词/触摸停止）、IT-10⑥（自定义提醒在线语音 / 离线嘀嘀嘀双路径）、IT-11④（番茄钟阶段结束在线语音 / 离线回退）；单测按 AC-27/37/42/45/47 带号派生。

### 3.5 闹钟在线循环叫床机制（AC-47 · 第 7 轮）

> 仅闹钟在线路径启用；离线路径（`kAlarmRinging` 嘀嘀嘀响铃 + 5 分钟贪睡重响一次）本身已是循环，口径不变（AC-38）。番茄钟 / 自定义提醒到点提醒为单次语义，不循环。

- **触发与节奏**：在线叫床首叫成功（`SendUserText` 返回 true）即启动循环——周期 `esp_timer` 每 **15 秒**到期一次，到期回调**只做**「代数校验 + 判停 + 前插投递共享 worker」三件轻量事（回调浅栈纪律沿 §3.4），重发文本经共享 worker 20KB 片内栈任务执行（复用 16KB 分发任务同款投递，`SubmitUrgent` 前插）；自首次到点起上限 **5 分钟**（≈20 次重发），到期即静默收尾、不进响铃态。
- **判停条件（三选一即停）**：① 循环期间收到**唤醒词**（`kWakeWordDetected`）——用户已醒、主动唤起对话；② 收到**触摸**（`kVoiceListening` 语义事件）——用户已醒、物理应答；③ **5 分钟上限**到期。循环期间**另有闹钟到点**则停旧循环、起新到点的叫床 episode（同一时刻仅一个活跃循环）。
- **失败回退**：循环内某次重发 `SendUserText` 失败（会话失效 / 离线恶化）即停止循环并回退离线响铃路径（AC-37 离线口径），保证「到点必有提醒」不断档。
- **状态与代数**：循环状态（活跃标志 / 槽位 / label 副本 / deadline / 呈现代数）持于 `AlarmApp`，与既有响铃 `pres_gen_` 代数同款口径——停止即代数自增使在途任务自行失效，无 join 等待；判停逻辑抽 header-only 零依赖内核纯函数（沿 `alarm_core.h` 先例，host 单测可测）。
- **单次闹钟（repeat=0）**：首叫成功即记 `fired_once_`（本会话不再排程），循环仅覆盖本次 episode、不跨重启。
- **验收映射**：IT-9 新增断言⑨（15s 节奏重发 / 5 分钟上限）与⑩（唤醒词 / 触摸停止循环）；单测按 AC-47 带号派生（判停纯函数 + 节奏参数常量）。

> 三处子工程 ID（设计份文件前缀 / 本树 / 工程目录）一致。`moecat/index.ts` 不改：按既有先例，屏文件首行 `import './index'` 触发本域幂等装配，避免 `nav/registry ↔ 域桶 ↔ nav` 循环未初始化绑定。

## 4. 基线符合性门禁

**基线符合性：通过（草稿前核对，冻结后复检）**。三工程均无「跨工程基线」小节（`CB-n` 条目为空），按 constitution I-5 只核对工程特有条款，不阻塞、不新建独立宪法文件。

| 工程 | 核对的 `AGENTS.md` 条款 | 结论 |
| --- | --- | --- |
| `xiaozhi-esp32-mobile` | §技术栈（RN 0.86 / TS / StyleSheet / svg）、§目录结构（页面落 `src/moecat/<域>/`，`nav/registry.ts` 唯一屏注册点，屏文件首行装配）、§应用入口与路由（新增页面只登记注册表 + 页面文件；视觉取 `tokens`、文案取 `t()`/`useText()`、状态经 `useStore`、上行只经统一请求封装）、§编码规范（零硬编码色值、三端同构）、§单元测试规范（`__tests__/` 带 AC 号、网络打桩、真实根组件装配） | 符合；本期不引入新机制、不改 `App.tsx` |
| `xiaozhi-esp32-server` | §关键约定（异步优先、handler 落 `core/api/`、loguru 标签、schema 演进走纯 SQL 迁移且 `models.py`/迁移/`schema.sql` 三处同步、禁止代码里 `CREATE TABLE`）、§数据库命名规范（`t_` 前缀、避开 MySQL 保留字、对外键与列名可不同）、§测试与验证隔离（独立临时库、动态端口、不碰 `data/xiaozhi.db`）、§单元测试规范（pytest + `conftest` 夹具、缺陷驱动补测、断言指向行为结果） | 符合；`from/to/text` 改名为 `start_time/end_time/content` 规避保留字 |
| `xiaozhi-esp32-embedded2` | §分层与依赖方向（main → framework，框架板级无关）、§统一存储门面（nvs+littlefs）、§状态机机制（`kAlarmRinging` 为既有状态集成员）、§单元测试规范（QEMU 集成档 `-DBUILD_TESTS=1`） | 符合；F-7 业务态落 `main/alarm/`，框架零改动 |
| workspace 规则 | 「数据库规范：自建表，禁用 VP 实体配置」：不调 `vp-config`、不走 REST 改 VP 配置；全部 DDL 只落 `xiaozhi-esp32-server/sql/` | 符合；specify skill 的「设计前置调用 vp-config」在本工程被该用户级规则覆盖，冲突处置已在本份 §1 与 `data-model.md` §10 显式记录 |

## 5. 复杂度 / 自研举证表

| 项 | 判定 | 举证 |
| --- | --- | --- |
| 时间选择器（DEC-10） | 业务 UI 自绘，非自研基础设施 | 用户 2026-11-13 裁定回归「滚轮数字选择器」：自建 hour（0–23）/ minute（0–59）双列数字滚轮组件，零外部依赖、贴合原型 INV-5；不引入 `@react-native-community/datetimepicker`（原生模块、Web 需另写变体且样式无法按原型还原）；属界面形态自绘，不涉及调度/存储等基础设施能力 |
| 秒级计时（DEC-11） | 语言运行时内置能力，非自研调度器 | `setInterval` + `useEffect` 清理 + 时间戳校正为 JS 运行时基础能力；`react-native-background-timer` 需原生链接且本期明确「页面卸载即停」，引入属过度依赖 |
| 表迁移机制 | 复用既有，零自研 | 沿用 `core/db_migrate.py` + Flyway 风格纯 SQL 迁移链，不引入新迁移框架 |
| 统一请求 / 响应体 / 状态中心 / i18n / 主题 / 资源 | 复用机制层，零自研 | 全部来自 `moecat-app` 已交付机制，本组件只在登记处追加 |
| 自建表 2 张 | 业务核心数据，非基础设施 | 提醒与番茄钟配置属本组件业务实体；按 workspace 规则必须自建、不得用 VP 实体配置 |

## 变更记录

- `20261102_moecat-remind` [设计 第 7 轮需求增量 · 用户裁定] `D-CHA-07`：`batchId=20261130_remind-voice-loop`；方向 用户→设计份；①§3.4 语气模板改角色设定风格（闹钟「你现在是一个闹钟…叫主人起床」/ 自定义提醒「你现在是提醒助手…」/ 番茄钟按阶段角色设定）；②新增 §3.5 闹钟在线循环叫床机制（15s 周期 esp_timer + SubmitUrgent 前插重发、上限 5 分钟、唤醒词/触摸/上限三判停、失败回退离线响铃、同刻单活跃循环、判停抽 header-only 内核纯函数）；对端 `spec.md` F-CHA-08 + AC-37/42/45 改写 + AC-47 新增、`integration-test.md` TC-CHA-06（IT-9 断言⑨⑩）。范围仅 `xiaozhi-esp32-embedded2` 固件。状态 `pending-impl-sync`。
- `20261102_moecat-remind` [设计→需求 初始同步] `D-CHA-01`：`batchId=20261110_moecat_remind_spec_01`；方向 设计份→需求份；确立「一条上行链路 / 服务端为真相 / 复用既有四端点不动 / DDL 自建且禁用 vp-config / 原型 1:1 但改载体 / 真实触发为依赖缺口」六条结论；对端需求份 `spec.md` 的 F-1~F-5 / AC-1~AC-31 / INV-1~INV-5 同步落盘；状态 `pending-impl-sync`。
- `20261102_moecat-remind` [设计 第 1 轮修订 · 用户纠偏] 双写口径：`spec.md` INV-4 / `checklist.md` DEC-3 / `data-model.md` DM-1·DM-2·DM-3 / `xiaozhi-esp32-mobile-ui.md` 模块契约附录 / `quickstart.md` 头部，由「服务端唯一真相」改为「服务端库 + 设备端本地存储双写，设备端为离线可执行副本」；新增 CHK-15（番茄钟是否也双写设备）/ CHK-16（本期设备端同步落地程度）；feedback 候选已登记 `FB-20261110-remind-dual-write`（宿主工程 `specs/feedback/`，待挑选）。
- `20261102_moecat-remind` [设计 第 2 轮修订 · 用户纠偏] `D-CHA-03`：`batchId=20261112_moecat_remind_editor_page_01`；方向 用户→设计份；闹钟/自定义提醒编辑器由「页面私有弹层（RN `Modal`）」改为「导航注册子屏 `EditorScreen.tsx`」（注册 key `RemindEditor`，`navigateTo` 跳转 + `goBack` 返回 + UI-C1 焦点刷新回传），删除二次确认保留页内小型确认 `Modal`；对端 `spec.md` F-2/F-4 表述同步、`xiaozhi-esp32-mobile-ui.md` UI-C2/UI-C3 重写为编辑页、`integration-test.md` IP-1 逐跳改导航 params。状态 `pending-impl-sync`。
- `20261102_moecat-remind` [设计 第 4 轮修订 · 用户拍板扩范围] `D-CHA-04`：`batchId=20261112_moecat_remind_editor_page_01`；方向 用户→设计份；CHK-18~24 全按推荐裁定，固件子工程从「零改动」改为「F-7 设备端闹钟执行」：新增 §3.1 固件设计（四 MCP 工具 user_only 注册 / littlefs 本地副本 + NVS 元数据 / 墙钟校正 + repeat 本地推算 + `RtcDevice` 排程 / `kAlarmRinging` 响铃·触摸关闭·贪睡一次 / 离线响铃 / 服务端 sync 全量下发 + 失败日志带结果字段）；对端 `spec.md` F-7 + AC-35~40、`data-model.md` DM-7、`server-api.md` C-8、`integration-test.md` IP-9/IT-9、`quickstart.md` 施工顺序同步。状态 `pending-impl-sync`。
- `20261102_moecat-remind` [设计 第 6 轮需求增量 · 用户裁定] `D-CHA-06`：`batchId=20261114_remind-voice_fix`；方向 用户→设计份；DEC-13 播报形态升级回流：离线统一嘀嘀嘀（kToneBeep，含闹钟）、在线触发小智带感情播报（设备端语气模板 + content/label 拼接经既有会话管线上行，成功即以语音为提醒）、番茄钟阶段结束新增在线语音提醒（AC-45 扩展）；新增 §3.4；闹钟到点分发任务化（在线判定移出 esp_timer 回调，沿 ReminderApp 先例）。对端 `spec.md` F-CHA-07 + AC-27/37/42/45、`integration-test.md` TC-CHA-05（第 6 轮变更记录，避让第 4 轮既有 TC-CHA-04）。状态 `done`（2026-11-14 第 6 轮交付）。
- `20261102_moecat-remind` [设计 第 5 轮范围升级 · 用户裁定] `D-CHA-05`：`batchId=20261113_moecat_remind_b3_device_exec`；方向 用户→设计份；DEC-12a~d 裁定回流：自定义提醒设备端播报＝在线经小智服务/大模型返回提示（既有 TTS 管线）、离线本地铃声+表情+屏显文字（≤10 条，DEC-12b）；番茄钟 `config` 经 MCP 下发、`start`/`stop` 仅由服务端经下发链触发（DEC-12c）；番茄钟独立全屏 app 状态屏显倒计时/阶段/轮次（DEC-12d）；新增 §3.2 自定义提醒设备执行（`self.reminder.*` 四工具 + `/reminder/reminders.json` 副本 + 间隔/时段/重复日本地推算触发）与 §3.3 番茄钟设备执行（`self.pomodoro.*` 三工具 + `/pomodoro/config.json` + 阶段状态机 + `evt:pomodoro` 上行帧）；移动端时间输入回归滚轮数字选择器（DEC-10）；服务端番茄钟下行 + 自定义提醒下行解除静默降级兜底（AC-40 口径收口）。对端 `spec.md` F-CHA-06 + AC-41~AC-46、`data-model.md` DM-CHA-04（DM-7.1/DM-7.2）、`server-api.md` API-CHA-05（C-9/C-10）、`integration-test.md` TC-CHA-03（IP-10/IP-11）。状态 `pending-impl-sync`（2026-11-14 重冻结）。
