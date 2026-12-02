# 数据模型：moecat-home（移动端首页 · 结构与登记项）

## 20261111_device-switch-online 增量：`device` 分区归属口径

- `device` 分区仍是机制层注册的单设备摘要（唯一写入点在通信层），但**写入前**须校验 `state` 帧 `d.deviceId` 等于当前默认设备 id（真源 = `devices` 台账镜像 `currentId`）；不等或缺字段即整帧丢弃并留可观察忽略计数，不做逐字段合入（AC-42 / `moecat-app` AC-55）。
- 当前默认设备 id 变化时（切换成功）：清空 `device` 分区中来自旧设备的 `online` / `battery` / `charging` / `mood` / `bound`，按未知态呈现，待新设备 `state` 帧到达后回填（AC-44；口径以 `checklists.md` CHK-2 裁定为准）。
- `imu` / `touch` 事件帧不按设备归属过滤（CHK-3 推荐口径）；`home` 分区事件条流水形状零变更。
- 本期零新增表、零新增字段、零 DDL；服务端进程内 `_state_cache` 仍按 device_id 保留全部绑定设备状态，不做淘汰。
- 变更记录：`20261111_device-switch-online/DM-CHA-03`｜状态 `done`｜方向：用户纠偏→数据模型｜batchId `20261111_switch-b1`｜对端需求份：F-13 / AC-41~AC-44。

> 子工程：`xiaozhi-esp32-mobile` + `xiaozhi-esp32-server` + `xiaozhi-esp32-embedded2`。mobile 侧**无本地持久化**（`home` 分区 `persist:'none'`）；server 侧设备状态按 DEC-5 推翻（2026-11-08）**进程内缓存**（见 `xiaozhi-esp32-server-api.md` §3）；embedded2 侧无持久化。
> 本份定义本组件的**业务结构**：`device` 分区消费字段集声明、`home` 分区结构、MOOD 档位表、事件文案映射、推送事件登记项、资源登记项、文案键集。机制结构（分区注册项形状 / 推送帧形状 / 令牌键集 / 22 屏拓扑）**单点**在 `specs/specs/moecat-app/specify/data-model.md`（§2 / §3 / §5 / §7），本份只引用不复制；设备上报报文与服务端转写的**字段级契约**分别在 `xiaozhi-esp32-embedded2-api.md` §1.3/§1.4 与 `xiaozhi-esp32-server-api.md` §1.5（跨子工程单点，本份不复制字段清单）。
> 字段口径来源：① `specs/changes/20261102_moecat-home/requirement.md` REQ-1~REQ-8（MOOD 档位 90/70/40/20 已由用户确认）；② 机制层已冻结契约（`device` 分区由通信层装配注册、字段集由登记方声明）。无凭名猜测项；原 ⟪待 CHK-n⟫ 载荷形状已随 CHK 答复定稿（2026-11-06 契约冻结）。

## 1. 结构总览

| 结构 | 形态 | 生命周期 | 落点 | 是否持久化 |
|---|---|---|---|---|
| `device` 分区消费字段集 | 本组件对既有分区的**字段集声明**（分区本体归机制层通信装配） | 应用进程内 | `src/moecat/home/slices.ts`（声明）+ 机制层 `device` 分区 | 否 |
| `home` 分区（事件条流水） | 运行期分区（本组件注册，`StoreSliceDef`） | 应用进程内 | `src/moecat/home/slices.ts` | 否（`persist:'none'`） |
| MOOD 档位表 | 编译期常量 + 纯函数 | 模块常量 | `src/moecat/home/mood.ts` | 否 |
| 事件文案映射 | 编译期常量（文案键 + 插值形状） | 模块常量 | `src/moecat/home/events.ts` + `i18n/` | 否 |
| 推送事件登记项 ×3 | 运行期注册表增量 | 模块常量 | 机制层 `src/moecat/comm/registry.ts`（本组件追加登记行） | 否 |
| 服务端设备状态（DEC-5 推翻，2026-11-08） | 设备当前事实 + 心情值 | 服务进程内存（模块级 dict 缓存） | server 侧转发/状态模块 + 进程内缓存 | 否（进程内缓存，不落库） |
| 资源登记项 ×11 | 运行期注册表增量 | 模块常量 | 机制层 `src/moecat/assets/registry.entries.ts`（本组件追加登记行） | 否 |
| 文案键集 `home.*` 域 | 编译期键集 + 按语种取值表增量 | 模块常量 | 机制层 `src/moecat/i18n/{schema,locales/*}.ts`（本组件追加登记行） | 否 |

> mobile 侧**不新增任何表、字段、索引、迁移**，登记处增量全部是机制层登记文件的**追加行**（不改机制代码，`design.md` §3）；server 侧 DEC-5 已被推翻（2026-11-08）：设备状态走**进程内缓存**、不再落库（`xiaozhi-esp32-server-api.md` §3）；既有 `t_device_state` 迁移保留不删（前向-only 纪律），业务不再写入；**禁止**代码内 `CREATE TABLE`/`ALTER TABLE`、禁止改已应用迁移。

## 2. `home` 分区（事件条流水，本组件注册）

注册项：`id='home'` / `initial={ events: [] }` / `merge=浅合并` / `persist:'none'` / `owner='20261102_moecat-home'`（`StoreSliceDef` 形状见机制层 `data-model.md` §2.1）。

### 2.1 事件条目 `HomeEventItem`

| 字段 | 类型 | 含义·口径 | 必填 | 来源 / 写入落点 |
|---|---|---|---|---|
| `id` | `string` | 条目唯一标识（`帧序号-s` 或自增），渲染 key 用 | 是 | `events.ts` 生成 |
| `kind` | `'imu' \| 'touch'` | 条目类型：设备拿起/摇晃（`imu`）/ 用户触摸**终端设备**（`touch`）；App 侧无 `interact` 类型（互动提示文字零交互，F-4） | 是 | 由帧事件名判定 |
| `textKey` | `string` | 文案键（`home.event.*` 域，§5）；页面渲染时经 `t(textKey, params)` 取文案 | 是 | `events.ts` 按 §5 映射 |
| `params` | `Record<string, string>` | 插值参数（如 `action`）；缺省 `{}` | 否 | 帧载荷（CHK-3 定稿最小集） |
| `at` | `number` | 本地收帧时刻（`Date.now()`），界面格式化为 `HH:MM`（CHK-4 定稿） | 是 | `events.ts` 写入时生成 |

- 写入入口**唯一**：`src/moecat/home/events.ts`（登记/装配侧模块，DEC-3）——页面与其它组件只读（机制层「写按 owner 归属」口径，其 `data-model.md` §2.2）。
- 容量上限：5（CHK-4 定稿）——追加后超限从尾部裁剪（最旧先出）；列表有序、最新在首。
- 零条目即空态（界面呈现空态文案，不报错）。

## 3. `device` 分区消费字段集（本组件声明）

> `device` 分区本体由机制层通信装配注册（初始值不含业务字段、写入入口只有通信层一处，机制层 AC-34）；**字段集由消费需求声明**（机制层口径）。本组件声明消费以下五字段，全部来自 `state` 帧载荷：

| 字段 | 类型 | 有效域 | 未知判定与呈现 | 消费元素 |
|---|---|---|---|---|
| `online` | `boolean` | true/false | 键未出现过 → 「未连接」（不误判离线，F-8） | 状态条徽标 / 离线形态分支 |
| `battery` | `number` | 0–100（越界钳制） | 键未出现过 → `--` | 状态条电量 / 电池警示 / 低电量条 |
| `charging` | `boolean` | true/false | 键未出现过 → 按非充电呈现徽标（但电量仍 `--`） | 状态条徽标 / 电池充电标识 / 低电量豁免 |
| `mood` | `number` | 0–100（越界钳制，INV-5） | 键未出现过 → `--` | 心情卡（档位四要素） |
| `bound` | `boolean` | true/false | 键未出现过 → **按未绑定**（宁可多提示，F-1） | 状态条徽标；**不再**驱动心情卡显隐与添加设备入口（2026-11-08 起 404 卡槽二分判据 = `devices` 台账单点，与 F-2 未绑定判据同源，见 ui.md §3.6） |

- **未知判定实现**：机制层分区合并为逐字段浅合并、初始值不含字段——「键从未出现过」即 `Object.keys` 中不存在该键（或独立 `known` 标记，实现取其一、单点在 `HomeScreen` 的 selector，`data-model` 层面两法等价）；判定实现**单点**、不散落各元素（AC-4/AC-12 的共同前置）。
- 越界钳制：`battery`/`mood` 越界值在**呈现层**钳制到 [0,100] 并留一次性可观察记录（AC-12）；分区原值不改写（写入入口唯一性不受影响）。

## 4. MOOD 档位表（INV-2 单点，`mood.ts`）

| 档位 | 心情值域（下界闭区间） | 标签文案键 | 提示语文案键 | 表情缩略资源 id | 配色令牌键（取用键，值仍来自机制层令牌取值表） |
|---|---|---|---|---|---|
| 超开心 | `mood ≥ 90` | `home.mood.label.happy` | `home.mood.tip.happy` | `home.mood.face.happy` | `gradientPrimary` |
| 开心 | `70 ≤ mood < 90` | `home.mood.label.good` | `home.mood.tip.good` | `home.mood.face.good` | `ok` |
| 平静 | `40 ≤ mood < 70` | `home.mood.label.calm` | `home.mood.tip.calm` | `home.mood.face.calm` | `accent` |
| 有点失落 | `20 ≤ mood < 40` | `home.mood.label.low` | `home.mood.tip.low` | `home.mood.face.low` | `warn` |
| 想你了 | `0 ≤ mood < 20` | `home.mood.label.miss` | `home.mood.tip.miss` | `home.mood.face.miss` | `err` |

- 边界 90/70/40/20 为 requirement 已确认口径；五档互斥、并集恰覆盖 [0,100]（AC-9 十点证明）。
- 配色列是**取用键映射**（本组件不新增色值，机制层 INV-4 落地）；档位未知态（`mood` 未收到）不落任何档位、心情卡呈现未知态文案（INV-5）。
- 配色映射为本条设计定稿（原型具体渐变不可取证），像素级还原归 ⑥ UAT；映射键集变更须回本份变更记录。

## 5. 事件条文案映射（`events.ts`）

| 条目 kind | 触发来源 | 文案键 | 插值参数 |
|---|---|---|---|
| `touch` | 推送事件 `touch` | `home.event.touch` | 无 |
| `imu` | 推送事件 `imu`（`action='picked'`） | `home.event.imu.picked` | 无 |
| `imu` | 推送事件 `imu`（`action='shaken'`） | `home.event.imu.shaken` | 无 |
| `imu` | 推送事件 `imu`（其它/缺 `action`） | `home.event.imu.default` | 无 |

> 载荷字段（CHK-3 定稿）：上表按最小集落定（`imu{action}` / `touch{}`）；后续扩充字段时，仅增列与映射行、已登记事件名不变。

## 6. 推送事件登记项（机制层 `comm/registry.ts` 增量，API-8）

| name | params（开发期校验描述） | owner | 载荷消费方 |
|---|---|---|---|
| `state` | `{ online?: boolean; battery?: number; charging?: boolean; mood?: number; bound?: boolean }`（全字段可选，部分字段帧合法） | `20261102_moecat-home` | 机制层通信 → `device` 分区 → §3 各元素 |
| `imu` | `{ action?: 'picked' \| 'shaken' }`（CHK-3 定稿） | `20261102_moecat-home` | `events.ts` → §5 映射 → `home` 分区 |
| `touch` | `{}`（CHK-3 定稿） | `20261102_moecat-home` | `events.ts` → §5 映射 → `home` 分区 |

- 三项经机制层 API-8 `registerEvent` 登记；**本组件登记处不含第四个事件名**（AC-22）。
- 未登记 / 非法帧由机制层整帧丢弃（机制层 AC-22/AC-30 判据），本组件不重复实现、只验「登记正确 + 消费正确」（F-7）。
- `state` 帧由机制层写 `device` 分区；`imu`/`touch` 帧由 `events.ts` 写 `home` 分区——两类写入入口互斥、合计两处（AC-15 静态断言的分界）。
- 三事件的**生产侧**在第 3 轮闭环：帧公共字段 `d.deviceId` 归 `moecat-app` server 份 §3.2/§3.3（已冻结），本表 `params` 只描述**业务载荷**；事件名、载荷与转写映射的服务端单点在 `xiaozhi-esp32-server-api.md` §1.3~§1.5，跨侧一致性由 `integration-test.md` IP-5 断言，本份不复制。

## 7. 资源登记项（机制层 `assets/registry.entries.ts` 增量，DEC-4）

| 资源 id | 用途 | 来源（2026-11-07 起为真实 ESM import） |
|---|---|---|
| `home.hero` | 首页 hero 通栏图（新增 id，原型 blob 位图资产） | `src/assets/images/home/home-hero.jpg`（原型 design/assets 同名资产拷入） |
| `home.icon.battery` | 状态条电池图形（页面以 SVG 复刻承载，登记行待真资产） | 占位 `{uri:''}` |
| `home.icon.battery.low` | 电池警示形态（同上，SVG 复刻换警示填充） | 占位 `{uri:''}` |
| `home.icon.battery.charging` | 电池充电标识形态（同上） | 占位 `{uri:''}` |
| `home.icon.wifi` | 状态条 Wi-Fi 图标（SVG 复刻） | 占位 `{uri:''}` |
| `home.icon.wifi.off` | 离线置灰形态（SVG 复刻，另用于离线卡圆标） | 占位 `{uri:''}` |
| `home.icon.add` | 添加设备入口图标（SVG 复刻） | 占位 `{uri:''}` |
| `home.mood.face.happy` / `.good` / `.calm` / `.low` / `.miss` | 五档表情缩略（与 §4 档位一一对应；原型五档共用一张猫脸图） | `src/assets/images/home/mood-cat.jpg` |
| `home.entry.expr.preview` / `home.entry.watch.preview` | 两张入口卡预览图（新增 id） | `expr-device.jpg` / `clock-device.jpg` |
| `home.offline.illustration` | 离线形态 hero（灰阶暗化变体，替代原独立插画位） | `home-hero-offline.jpg`（ffmpeg 预生成） |

- 共 16 个 id（hero×1 + battery×3 + wifi×2 + add×1 + face×5 + entry.preview×2 + illustration×1；2026-11-07 按原型重做增补 hero 与两张入口预览 id）。全部经 `asset(id)` 取用，页面零资源路径字面量（机制层 AC-15）。
- 位图资产已随原型交付（Moe-Cat 设计源 `design/assets/`），按 DEC-5 ESM import 优先登记；原型内联 SVG（电池 / Wi-Fi / 加号 / 爪印 / 爱心 / 断连 / 低电量电池）按 LoginScreen 先例以页面 SVG 复刻承载，登记行保留待真资产替换。

## 8. 文案键集（`home.*` 域，机制层 `i18n/schema.ts` 增量）

> 键集声明**零文案字面量**（机制层 AC-37）；译文落 `locales/<lang>.ts`（唯一文案出处）；语种范围（CHK-4 附带口径定稿）：**zh + en**。

| 文案键 | 用途 | 插值占位 |
|---|---|---|
| `home.status.online` / `.offline` / `.charging` / `.unbound` / `.disconnected` | 状态条连接态徽标五取值（取值对齐原型 onlineText） | 无 |
| `home.status.battery.unknown` | 电量未知 `--` 的可访问文案（视觉直接渲染 `--` 字符） | 无 |
| `home.brand.title` / `home.brand.x` | 品牌字标「Moe-Cat」+ 渐变「X」（分开渲染承载渐变，新增） | 无 |
| `home.greeting.name` / `home.greeting.sub` | 问候区「小泡泡」/「今天也在你身边」（新增） | 无 |
| `home.bound.title` / `home.bound.add` / `home.bound.add.title` / `home.bound.add.hint` | 未绑定提示 / 顶部添加设备钮 / 添加卡标题与副文案 | **2026-11-07 起停用**：添加设备胶囊与卡片已移除（改由自动跳转承接）；文案键保留在注册表以避免破坏键集校验，但首页不再渲染 |
| `home.mood.label.*`（5） / `home.mood.tip.*`（5） / `home.mood.unknown` / `home.mood.title` | 档位标签 / 提示语（取值对齐原型 moodHint）/ 未知态 / 「当前心情」卡标题（新增） | 无 |
| `home.hint.interact` | 互动提示文字（纯文本 chip，引导触摸**终端设备**，零点击事件；取值对齐原型带「～」） | 无 |
| `home.entry.expr` / `.expr.sub` / `home.entry.watch` / `.watch.sub` | 两张入口卡标题 + 副标题（副标题键新增，`expr` 取值改「表情主题包」） | 无 |
| `home.event.*`（§5 四键） | 事件条条目文案（只由 `imu`/`touch` 帧驱动） | 无 |
| `home.event.empty` | 事件条空态 | 无 |
| `home.offline.title` / `home.offline.repair` / `home.offline.reconnect` / `home.offline.reconnecting` | 离线卡标题 / 重新配网 / 重新连接（演示态，2026-11-07 拍板）与「连接中…」（后两键新增） | 无 |
| `home.offline.check.title` / `.item1` / `.item2` / `.item3` | 离线检查面板「可以先检查这几项」3 条（新增） | 无 |
| `home.battery.low` / `home.battery.low.desc` | 低电量警示卡标题 / 描述（desc 新增，取值对齐原型） | 无 |

- 键名一律 `<域>.<语义>` 点分小写英文（机制层 DEC-12 口径）；重复登记按错误口径处理。共 46 键（2026-11-07 按原型重做自 30 键扩表）。

## 9. 迁移与回滚

| 项 | 口径 |
|---|---|
| 迁移 | mobile 侧无库表、无数据迁移，全部为工程内代码与登记行追加；server 侧 DEC-5 已被推翻（2026-11-08）：设备状态走**进程内缓存**、不再落库；既有 `t_device_state` 迁移保留不删（前向-only 纪律），业务不写入、回退无需新迁移 |
| 回滚 | mobile：删除 `src/moecat/home/` + 撤销登记处五处增量行 + 机制层 `nav/registry.ts` 的 `Main`/`Offline` `component` 回 `null`（占位骨架）；server：移除 `core/handle/` 两分支与转发模块，设备状态缓存随进程退出清除（无库表回退）；embedded2：回退板级 `Poll()` 与 `main/` 上报编排（移除 60 s 兜底定时器）；`specs/specs/moecat-app/` 与其它屏零改动 |

## 10. 字典与平台配置

**N/A**：本组件无数据字典、无实体、无视图、无菜单；`vp-config` 前置查询判定为「无数据模型要素」（`design.md` §1.6）。文案键集与取值表属代码内资源（随包发布），不是平台数据字典。

## 11. 变更记录

- `20261102_moecat-home` 首轮建立（2026-11-05）：§1~§10 结构 / 字段集 / 档位表 / 事件映射 / 登记项 / 资源 / 文案键 / 迁移回滚 / 平台配置 N/A（受影响 AC-1~AC-28）。
- `20261102_moecat-home` 第 2 轮用户纠偏（2026-11-05）：§2.1 `kind` 去掉 `'interact'`；§5 删「互动请求成功 → `home.event.interact`」映射行；§8 文案键 `home.interact.cta`/`home.interact.failed` 换成单个 `home.hint.interact`（纯提示文字）、`home.event.*` 五键改四键。互动事实只由设备上报帧驱动，App 侧零上行（受影响 AC-13~AC-16, AC-19, AC-21）。
- `20261102_moecat-home` 第 3 轮（2026-11-05，用户拍板「按 B 落盘」）：头部去掉「无服务端表」的绝对表述；§1 增服务端设备状态行（⟪待 DEC-5⟫）；§1 注与 §9 补 server 侧 Flyway 迁移纪律与三端回滚；§6 补 `d.deviceId` 公共字段与生产侧单点引用（受影响 AC-29~AC-35）。
- `20261102_moecat-home` 契约冻结（2026-11-06，11 项 CHK/DEC 全按推荐答复）：全部 ⟪待⟫ 标记替换为定稿口径——§2 容量上限 5 / 时间 `HH:MM`（CHK-4）、§2.1 `params` 与 §5/§6 载荷最小集 `imu{action?}`/`touch{}`（CHK-3）、§1/§9 server 落库 `t_device_state`（DEC-5 定稿 A）、§8 语种 zh+en（CHK-4 附带口径定稿）；本份随四份契约一并冻结（AC 集合不变）。
- `20261102_moecat-home` 实现期对齐（2026-11-06，阶段 B）：§7 资源计数笔误修正——枚举 id 为 12 个（battery×3/wifi×2/add/face×5/illustration），散文「共 11 项」以枚举为准改「共 12 项」；实现已按 12 行登记（归因：文档笔误，非需求变化，不登记 feedback）。
- `20261102_moecat-home` 第 4 轮用户纠偏（2026-11-07，「没按界面原型实现，尊重界面原型」）：原型 `Main.dc.html` / `Offline.dc.html` 及配套位图资产已取得（Moe-Cat 设计源 `design/project/`、`design/assets/`），按原型重做——§7 资源表扩为 16 id（新增 `home.hero` 与两张入口预览，`home.offline.illustration` 改灰阶 hero 变体，位图真实 ESM 登记、原型内联 SVG 页面复刻）；§8 文案键 30 → 46（新增品牌 / 问候 / 入口副标题 / 离线检查面板 / 重新连接演示态等键，状态 / 档位提示 / 入口 / 离线标题取值对齐原型）。呈现层拍板：事件条改**单条状态条**（只呈现最新一条，§2 流水容量 5 与写入逻辑不变）；未绑定冷启动卡槽 = 添加设备大卡（原型 sc-if，心情卡 bound 后呈现）；心情大数字因 RN 无 masked-view 以档位渐变首色实色近似（原设计渐变文字，升级需引入 masked-view 依赖）。
- `20261102_moecat-home` 第 5 轮用户裁定（2026-11-07，「进入首页时，如果没有绑定设备，自动进入设备绑定界面」）：F-2 判据由 `device.bound` 改为跨组件读取本地设备台账 `devices` 分区（owner = `moecat-device`，`getDevices().list.length === 0` = 未绑定）；§3 `bound` 字段不再驱动任何入口、§8 `home.bound.add*` 四键停用（键保留以免破坏键集校验）。新增跨组件数据依赖：`devices` 分区须由 `device/assemble.ts` 模块加载期 `assembleDevices()` 注册并读盘回填（本次一并修复既有装配缺口——缺自调用时分区永不注册、判据恒为空、真机退化为永远跳注册屏；回归网 `DeviceAssembly.test.ts`）。受影响 AC-6/AC-7/AC-8 改写。
- `20261102_moecat-home` 第 6 轮用户验收纠偏（2026-11-08，「有个心情值块没做，表情主题包这块太靠上遮住小泡泡图片了。你看看原型比例」）：§3 `bound` 行消费元素去掉「心情卡显隐」——404 卡槽二分判据收拢为 `devices` 台账单点（台账空 → 添加卡、非空 → 心情卡含未知态「--」，同原型 `noDevice`/`hasDevice` sc-if 二分），消除「`bound` 判心情卡 + 台账空判添加卡」双判据在台账非空、`bound` 未上报象限的塌陷空洞（FB-20261108-home-slot-bound-vs-ledger）。`bound` 消费元素仅剩状态条徽标。
- `2026-11-08` 第 8 轮回流（用户纠偏，推翻 DEC-5 落库）：§1 服务端设备状态行持久化由「是（Flyway 迁移）」改为「否（进程内缓存）」；§1 注脚与 §9 迁移/回滚口径同步为「进程内缓存、不落库、`t_device_state` 迁移保留不删」；头部介绍 DEC-5 落库改为进程内缓存。对端同步：`server-api.md` §3/§1.8、`embedded2-api.md` §1.3/§1.5/§3、spec.md F-12/AC-34/AC-38/AC-39/AC-40、`integration-test.md` IP/IT 增量。
