# 确认区：clock-theme 钟表组件

> 本文件承载 CHK（需求澄清）与 DEC（设计决策），按需求 ID 分节；设计出口人工卡点前须全部分节闭环（答复回写、分节删除）。本组件当前需求已闭环，决策留痕备查，过程以 git 为准。

## 20261027_rebuild-clock-theme 重做钟表

- 状态：已闭环（本轮技术决策由用户授权按推荐口径直接定稿，结论已回写进 `design.md` / `data-model.md` / `embedded2-api.md` / `xiaozhi-server-api.md`；分节内无待答项，按门禁要求视为已删除分节，过程查 git）。

已定稿的关键决策（留痕，口径以各设计份为准）：

| 编号 | 决策 | 采纳口径 | 落点 |
| --- | --- | --- | --- |
| DEC-1 | 主题包形态 | 单文件容器（magic `CLKP`），单件覆盖替换，不做 A/B 双槽 | `data-model.md` §1 / §4 |
| DEC-2 | 字形来源 | 复用设备已加载的矢量字体，不下发字形位图；渐变由布局取样表逐像素取色 | `design.md` §1.1 / `embedded2-api.md` §1.10 |
| DEC-3 | 分辨率适配 | 360 基准导出，面板不等于基准时居中留边、不缩放 | `design.md` §1.4 / `data-model.md` §2 |
| DEC-4 | 动态层范围 | 只实现发光、眨眼、热气三类（参考实现中其余项本就为空） | `data-model.md` §3 |
| DEC-5 | 送显通路 | 自持 RGB565 画布 + 既有带状写入与子矩形送显原语，框架与板级零改动 | `design.md` §1.3 / `embedded2-api.md` §2.3 |
| DEC-6 | 更新触发 | 复用既有下行通道的通用类型，只新增动作名，不新增消息类型 | `embedded2-api.md` §1.11 / `xiaozhi-server-api.md` §1.1 |
| DEC-7 | scripts 模块独立建模 | 宿主侧打包工具 `build_clock_theme.py` 在 `xiaozhi-esp32-scripts` 工程中独立建模（设计份 `scripts-api.md`），不进固件；纠正原误列在 embedded2 `tools/` 的落点 | `scripts-api.md` 全篇 / `design.md` §1·§3 / `spec.md` 涉及子工程 / `embedded2-api.md` §3.1 / `tasks.md` T-10 |
| DEC-13 | mobile 模块独立建模 + server HTTP 路由补节 | 移动端 `ClockScreen`+`api.ts` 在 `xiaozhi-esp32-mobile` 独立建模（设计份 `mobile-api.md`）；补 `xiaozhi-server-api.md` §1.3 面向移动端的时钟 HTTP 路由（list/update/progress/asset/download）使契约闭环 | `mobile-api.md` 全篇 / `xiaozhi-server-api.md` §1.3 / `design.md` §3 / `spec.md` 涉及子工程 / `integration-test.md` IP-4 / `tasks.md` T-13 |

> **补充回流 A（20261027_rebuild-clock-theme · scripts 模块设计缺口）**：用户指出本组件缺 scripts 模块设计。经核查，打包工具 `build_clock_theme.py` 早已存在于 `xiaozhi-esp32-scripts`，但 SPEC 设计份从未为其建模，且 `embedded2-api.md` §3.1 与 `tasks.md` T-10 误将落点写为 embedded2 的 `tools/pack_clock_theme.py`。本轮回流已：① 新增 `scripts-api.md` 正式建模 scripts 子工程；② 修正 `design.md` §1 分工边界与 §3 Project Structure 表；③ 修正 `spec.md` 涉及子工程声明（去掉「唯一」，纳入 scripts 与 server）；④ 纠正 `embedded2-api.md` §3.1 与 `tasks.md` T-10 的落点；⑤ 在 `integration-test.md` 新增 IP-3 / IT-7 / U-14（打包产物契约往返）。状态：**已闭环**（用户授权补设计；落点纠正属纠正既有错误表述，不引入新行为）。
>
> **补充回流 B（20261027_rebuild-clock-theme · mobile 模块设计缺口）**：用户进一步指出缺 mobile 端设计。经核查，移动端 `ClockScreen.tsx` 与 `api.ts` 的 `listClocks`/`pushClock`/`getClockProgress` 已存在，是 AC-11 的用户触达侧；其依赖的 server 端时钟 HTTP 路由（`/xiaozhi/clock/{list,update/{id},progress,asset,download/{id}}`）同样未在 `xiaozhi-server-api.md` 建模（该文件原先只写了 `update_clock_theme` 函数工具与文件下载路由）。本轮回流已：① 新增 `mobile-api.md` 正式建模 mobile 子工程；② 补 `xiaozhi-server-api.md` §1.3「面向移动端的时钟 HTTP 路由」并在落点树（现 §0，原 §3.1）补列 `clock_handler.py`，使 mobile→server→device 契约闭环；③ 修正 `design.md` §3 表与 `spec.md` 涉及子工程（纳入 mobile）；④ 在 `integration-test.md` 新增 IP-4 / IT-8 / U-15（移动端下发链路）；⑤ 在 `tasks.md` 新增 T-13（移动端时钟主题页与下发，待 implement 回填测试）。状态：**已闭环**（用户授权补设计）。**回查项**：server 内部 MCP 工具名 `self.clock.update_and_reload` 须与设备侧动作名 `update_clock_theme` 对齐确认（见 `xiaozhi-server-api.md` §1.3 衔接注）。

## 20261027_clock-theme-day-independent 主题与天数无关（用户纠正回流）

- 状态：决策已由用户拍板闭环（纠正原 DESIGN 未显式讨论的「是否按星期轮换底板」这一隐性约束）；结论已回写进 `data-model.md` / `spec.md` / `design.md` / `embedded2-api.md` / `scripts-api.md` / `quickstart.md` / `integration-test.md` / `tasks.md`。
- 触发：用户明确「不要固定天数，不按天数来更新主题，主题是跟时间、天数无关的」。
- 待 implement 处理的遗留（非本文档待答项）：受影响的已完成任务需按新契约回归——T-2（布局去 `days`、加 `weekday`）、T-3（星期→底图映射改为星期文本推导）、T-4（新增星期串）、T-5（去当日口径）、T-7（按名读取条目名由 `bg/<d>` 变 `bg`）、T-9（重装载呈现固定底板；外部装载失败改回落内置默认主题）、T-10（打包产 `bg` 单张 + `layout` 含 `weekday`，并产出编译进固件的默认主题）。
- 本 round（single-story）新增的 implement 待办：① 内置默认主题的固件内嵌方式（rodata 常量数组的生成/构建集成）与其体积预算核算；② `assets` 分区目录占位保留、但不再烘焙 `clock.bin`；③ UT-42（默认主题兜底）与 UT-41 等既有待补用例的落地。相关设备端代码与 `test/clock/*` 尚未按新契约回归验证。

| 编号 | 决策 | 采纳口径 | 落点 |
| --- | --- | --- | --- |
| DEC-8 | 底板与星期解耦 | 主题包只含单张固定底图 `bg`，恒常呈现，不随星期/时刻切换；移除容器 header 的 `days` 字段（原 12 偏移改为 4 字节保留位） | `data-model.md` §1.1 / §1.2 |
| DEC-9 | 布局退化为单对象 | `layout` 不再有 `days[7]` 数组，`time`/`date`/`tint` 上提为顶层键 | `data-model.md` §2 |
| DEC-10 | 连续动画保留 | 发光（呼吸）、眨眼、热气属按周期循环播放的视觉特效，本身不依赖日历天，故保留并常驻播放；条目由 `anim/1..7` 收敛为单个 `anim`，遮罩/补丁去星期下标 | `data-model.md` §1.2 / §3 / §1.3.1 / §1.3.2 |
| DEC-11 | 星期信息改文本层 | 星期不再烤进底图，改由系统本地星期推导、作为独立文本层绘制（新增布局键 `weekday`），未校时随文本一起占位 | `data-model.md` §2 / `spec.md` F-1「钟面呈现」/ `embedded2-api.md` §1.10 |
| DEC-12 | 测试随搬迁 | 原「星期→底板下标映射」单元 U-4/UT-11~UT-13 改为「星期文本推导」并改挂 AC-2/AC-7；布局缺键校验 UT-9 由缺 `days` 改为缺必需键 `time` | `integration-test.md` U-3 / U-4 / UT-9 / UT-11~UT-13 |
| DEC-13 | 条目切分纠正（满足 I-8.6） | 原 F-1 底板 / F-2 文本 / F-3 动态合并为单一故事「F-1 钟面呈现」——三者是同一帧画面的合成层、非独立价值切片；动态层降为故事内的增强环节。AC-1~AC-10 就近挂该故事；原 F-4 → F-2、原 F-5 → F-3 | `spec.md` 需求条目 / 切分维度 / P-1~P-3 流程 / `data-model.md` §2 引用 / DEC-11 引用 |
| DEC-14 | 取消纯文本钟面，改用内置默认主题兜底 | 钟面只支持「带主题的动态呈现」一种格式；外部主题缺失/损坏/版本不符/布局缺失时，不再降级为纯文本钟面，而是装载内置默认主题呈现完整钟面。AC-4 据此改写 | `spec.md` 组件契约「默认主题兜底」/ F-1 AC-4 / `data-model.md` §4 / `embedded2-api.md` §1.2 / `quickstart.md` §6 |
| DEC-15 | 内置默认主题的落地形态（我的解释，可复核） | 默认主题以 CLKP 容器字节数组**编译进固件 rodata**，出厂不再向外烘焙主题文件；外部 `/assets/clock/clock.bin` 只承载服务端主题，目录靠占位文件保留以免运行期建目录。理由：兜底路径不能和被兜底对象是同一个文件（否则文件损坏时无解），且避免占用两份 Flash。代价：默认主题计入固件体积，受同一 1 MiB 预算约束。**本条的角色分工已被 DEC-19 收窄**；**「出厂不烘焙」部分被 DEC-22（2026-10-29 用户决策）推翻：出厂内置默认主题文件** | `data-model.md` §4.1 / §4.2 / `design.md` §1 取舍 1 |
| DEC-16 | 每日零点拉取今日主题（设备只拉一个） | 设备每天本地时区 00:00 主动拉取，服务端已算好当天该展示的那一个时钟主题；设备只收到单个 CLKP 容器，不在本地做星期/节假日判断。理由：完全兼容既有单主题格式，且省掉设备端日历维护 | `spec.md` F-2 / AC-16~AC-18 / `embedded2-api.md` §1.11b / `design.md` 日更链路 |
| DEC-17 | 两条获取路径并存 | App 选包触发的被动下发（即时）与零点日更（自动跨天/节假日）并存，共用同一把「判进去」锁；日更依赖已校时，未校时不触发 | `spec.md` F-2 / P-2 / `design.md` |
| DEC-18 | 服务端做三级优先级解析 | 今日主题按 **节假日 > 星期 > 默认** 在用户所选主题包内解析，判定权归服务端；App 端选择单位由「单个主题」改为「主题包」 | `xiaozhi-server-api.md` §1.4 / `mobile-api.md` §0 / 类型 `ClockPackage` / `data-model.md` §5.6 |
| DEC-19 | 内置默认主题收窄为引导兜底 | 内置 rodata 默认主题只用于首次启动/尚无服务端主题时保证有画面；**服务端拉取成功即覆盖本地呈现与本地文件**，不反客为主 | `spec.md` 契约 / AC-18 / `data-model.md` §4.1 |
| DEC-20 | 术语消歧（时钟主题 vs 主题包） | 「时钟主题」= 单个 CLKP 容器（设备消费单位）；「主题包」= 服务端/App 侧的主题集合（用户选择单位）。旧文档里指单个容器的「主题包」一律读作「时钟主题」 | `spec.md` 关键业务实体处的术语消歧 / `data-model.md` §4.1 / `scripts-api.md` §0 |
| DEC-21 | 主题包数据落点（库表 + 文件，混合） | 包/主题元数据、槽内映射与用户绑定落服务端库表（`t_clock_themes` / `t_clock_packages` / `t_clock_package_themes` + `t_devices.current_clock_package_id`），容器字节与封面仍留文件 `data/clock/<theme_id>/clock.bin`，`index.json` 降为一次性导入源。理由：用户选包是跨会话持久、多用户多设备的业务数据，纯 JSON 文件没有绑定落点；代价：需新增三表一列的迁移与 ORM/快照同步（走 `xiaozhi-esp32-server` 迁移纪律） | `data-model.md` §5 / §6.1 / `xiaozhi-server-api.md` §1.3 / `mobile-api.md` §3 |
| DEC-22 | 出厂内置默认主题文件（推翻 DEC-15「出厂不烘焙」部分） | 出厂随 `main/assets/clock/clock.bin` 预置「内置默认主题」CLKP 字节（由 `clock_default_theme.cc` rodata 经 `make_clock_assets/gen_default_clock_bin.py` 提取生成，视觉等同层级 1）。rodata 内置默认主题仍保留作引导兜底（DEC-19 不变）；外部 `clock.bin` 损坏时 `EnsureLoaded` 校验失败→fallback rodata，兜底独立存在，故 DEC-15「兜底不能与被兜底同文件」的担忧不成立。服务端主题优先级更高、覆盖此出厂文件（AC-16 / F-2 不变）。代价：assets 分区额外约 52 KB（受 §4.2 1 MiB 预算约束） | `data-model.md` §4.1 / §4.2 / `embedded2-api.md` §1.2 |

## 20261101_task-launcher（任务创建点迁移至框架统一门面 · 无待澄清项）
- 状态：无待澄清项（已对照核查）——本组件既有 3 处任务创建点迁移为经框架统一任务门面创建，任务名/栈值/优先级/绑核/放置域原值平移，行为与对外契约零变更；本组件 F/AC 正文零改动，迁移任务落 `../tasks/tasks.md`（机制本体与设计真源见 `../framework/specify/` F-9）。

## 20261102_clock-download-clkp（下载路由容器契约纠正 · 无待澄清项）
- 状态：无待澄清项（已闭环）——本需求为**契约不一致纠正**，设备侧 F/AC 正文零改动，口径全部落设计份（`data-model.md` §5.5/§5.5.1、`xiaozhi-server-api.md` §1.3、`integration-test.md` IP-5/IT-12、`quickstart.md` §5）。
- 留痕（决策已由用户拍板，原文见 `../../changes/20261102_clock-download-clkp/requirement.md`）：
  - CHK：缺陷归属＝服务端下载路由契约违约（设备「校验失败保持当前主题」为正确行为，不判设备缺陷）→ 采纳。
  - DEC-23 修复范围＝按 `data-model.md` §5.5 全量修（路由返回 CLKP 容器 + `handle_update` ②旧清单分支与 `/list` 的 url 一并改指容器 + 回写过时契约文本 + 登记台账 + 补 pytest），非「只改 ①分支」的最小修 → 采纳。
  - DEC-24 设备侧加固＝**暂不加**（不为本次契约错配在 `clock_updater` 增设细分诊断日志；magic 判定与 AC-12 保持原样）→ 采纳。
  - DEC-25 老固件通路＝不为其适配新口径，仅保留显式 `GET /{id}/manifest.json` 取用通路（组2 已废弃只读）→ 采纳。
| 编号 | 决策 | 采纳口径 | 落点 |
| --- | --- | --- | --- |
| DEC-23 | 修复范围全量修 | 无 `filename` 形态**永不**返回 JSON；容器定位「库表 `bin_path` → 包 id 今日解析 → `index.json` + `manifest.bg.path`（缺省 `clock.bin`）」命中即止；容器缺失 → 404，不回退返 manifest；下发侧 URL 收口到单一构造点 | `data-model.md` §5.5.1 / `clock_handler.py`（T-29/T-30） |
| DEC-24 | 设备侧不改 | embedded2 代码/spec 零改动，「校验失败保持当前主题」即正确行为；`quickstart.md` 增补「地址返回的不是容器」故障注入项供复现核对 | `quickstart.md` §5 |
| DEC-25 | 老固件显式通路保留 | `download/{clock_id}/{filename}` 语义与防穿越不变，老固件仍可显式取 `manifest.json` | `data-model.md` §5.5 路由表 / `xiaozhi-server-api.md` §1.3 |

## 20261102_moecat-expr-watch（Watch 屏并入 clock-theme · 用户纠正回流覆盖 DEC-21）

- 状态：已闭环（用户 2026-11-08 授权「按推荐口径全部定稿」并「进入实现阶段」；设计出口卡点已通过，契约冻结）。
- 触发：用户纠正「不新增 `t_clock_package_themes`，主题包元数据跟现在一样取 `server/data/clock` 下的索引文件」——**覆盖 DEC-21 的「库表 + 文件混合、index.json 降为一次性导入源」落点**，主题包真源回归 `data/clock/index.json`；20261028 已落地的库表化运行期方案（models.py 三模型 / `resolve_today_theme` 连 session / `clock_import` 落库 / `clock_handler` 包口径优先）按 `DM-CHA-01` 标注为「待 ③ IMPLEMENT 回退为读索引文件」的历史落地项。
- 设计出口口径（已冻结，落点见各设计份）：圆形 360×360 有效区（AC-19）、主题包 `package_type`（normal/week，AC-20~AC-22）、`Watch` 屏唯一入口 + 统一请求封装上行（AC-23）、三端分层 IT（IP-7/IT-13，AC-24）；四款普通表盘真实 CLKP 实例与真实三进程同跑本期不做（转人工 UAT）。


> **20261112_watch-align-themes 闭环轮（2026-11-12，用户指令「完成钟表开发」拍板先例 · 分节即闭环即删）**：用户指令视为方案 A + 拍1~拍4 按推荐 + 拍5 预授权按推荐闭环（沿 `20261102_moecat-ai` 2026-11-07 同款先例）。逐条结论与回写落点：
>
> - **CHK-1**（24 小时制开关落点，采推荐）：App 预览层呈现开关（预览时间文本 24h↔12h 含上午/下午），零上行、零设备端改动；设备端 12 小时制能力登记升级条件。回写：`spec.md` AC-29、`integration-test.md` IP-8 断言⑤。
> - **CHK-2**（拍3 已定）：normal 包 2 个——「经典款」「极简款」，default_theme_id 取视觉差异化主题（`default` 与 `sunday`）。回写：`spec.md` AC-26。
> - **CHK-3**（拍4 已定）：「星期表盘一套主题」= `cat-week-7d` 成套核对即交付（weekdays 1~7 映射齐备已核实），不新画素材。回写：`spec.md` AC-23 解除注记。
> - **DEC-1**（采推荐）：normal 包零新 CLKP 构建——`index.json` 注册新包复用既有主题目录 `clock.bin` + 各包目录 `cover.jpg`（沿 `cat-wednesday-only` 先例）。
> - **DEC-2**（采推荐）：Watch 屏重写落 `src/moecat/watch/` 域内；`api.ts` 增 `getClockProgress`；屏内头部删除、统一外壳承担返回。
> - **DEC-3**（采推荐）：对齐基准 = `mobile-api.md` §2 冻结契约（非原型 HTML 逐像素）；原型每日指派编辑 UI 不做（冻结契约「选包不选单主题」）。
> - 契约冻结：`spec.md` / `mobile-api.md` / `integration-test.md` 本需求增量已冻结（IP-8 缺口 0）；`data-model.md` / `xiaozhi-server-api.md` / `embedded2-api.md` 零变更；冻结批 `20261112_watch-b1` 记于 `loop-state.json`。

## 20261113_watch-prototype-align（Watch 屏按原型逐元素对齐 · 概念纠正）

- 状态：已裁定闭环（2026-11-13 用户概念纠正，逐条回写、分节删空即移除）。
- 触发：用户纠正「时钟主题没按界面原型来/home/leiyf/esp/moe-catx-20261019/moecat-app/」+ 概念纠正「时钟主题只分两类（7 天模式 / 非 7 天模式）；非 7 天模式的包由服务端主题包清单读取、数量不固定、App 不关心其具体样式」。
- 原型事实源：`design/project/Watch.dc.html`；原型里四个圆盘（经典/极简/指针/晨昏）**只是清单示例、非穷举**。

已裁定（用户口径）：

| 编号 | 议题 | 采纳口径 | 落点 |
| --- | --- | --- | --- |
| CHK-1 | 范围 | **仅移动端 Watch 屏按原型对齐布局/控件/配色体系**；服务端维持现状（normal 包由 `index.json` 清单驱动、零改动）、设备端与打包脚本零改动。原 Q0=b 的「服务端补四款包元数据」经概念纠正已不必要 | `spec.md` F-CHA-02 / `mobile-api.md` §2 |
| CHK-2 | 指针款 | 不做（原型的指针款仅是清单示例，App 不逐款式渲染） | `spec.md` AC-30 |
| CHK-3 | 选择语义 | 维持「选包不选单主题」（AC-20/AC-21/AC-22 不动） | `spec.md` 契约 |
| CHK-4 | 款式归属 | **不引入款式枚举字段**：App 不按 `classic`/`minimal`/`dawn` 分派视觉；每个 non-week 包以通用卡片（封面缩略 `cover` + 包名 `name`）渲染，数量由服务端清单动态决定 | `spec.md` AC-32 / `mobile-api.md` §2 |
| CHK-5 | 非 7 天模式呈现单元 | 动态遍历 `package_type='normal'` 的包 → 4 列网格卡片（每卡 = 一个包，封面缩略 + 包名；选中态高亮）；点击即选中该包（选包语义不变），数量不预设 | `spec.md` AC-32 / `mobile-api.md` §2 |
| CHK-6 | （撤销）晨昏款占位 | 因「不硬编码款式、数量由清单驱动」而撤销；服务端现有哪些 normal 包即显示哪些，App 不绑定具体包名 | — |
| DEC-1 | 对齐基准（**推翻 20261112 DEC-3**） | 对齐基准 = **原型**：界面布局/控件形态/配色体系逐项对照 `Watch.dc.html`；但**内容是清单驱动的、不硬编码款式**——原型四款仅为示例。契约层（选包语义 / 24h 仅预览层 / 下发链路）仍以 `mobile-api.md` 为准 | `mobile-api.md` §2 |
| DEC-4 | 两行开关 | 按原型自绘 52×32 渐变开关（开 `#FF5FD2→#8F7BFF`、关 `#3A2F6E`），弃用 RN `Switch`；现有两个开关的测试断言同步改（IT-15） | `mobile-api.md` §2 / `integration-test.md` IT-15 |
| DEC-5 | 预览圆盘内文本排布 | **不分款式**：预览圆盘 = 实时时钟（时间/日期/星期，统一样式），外框/环色/发光/渐变底按原型通用样式（环取主题色 `accent`）；不随包切换三套排布 | `spec.md` AC-30 / `mobile-api.md` §2 |

> 概念纠正闭环轮（2026-11-13）：用户纠正「时钟主题只分 7 天 / 非 7 天两类；非 7 天的包由清单读取、数量不固定、App 不关心具体样式」。据此推翻本分节初版 CHK-4/5 的「三款固定样式分派」假设与 CHK-6「晨昏款占位」，改判「清单驱动通用渲染 + 不引入款式字段」；DEC-5 由「按款式分派文本排布」改为「统一实时时钟 + 通用圆盘样式」；DEC-3（20261112）被 DEC-1 推翻。受影响：spec.md AC-25 改写 + 新增 AC-30~AC-33；mobile-api.md §2 对齐基准改写 + 逐元素 UI 契约；integration-test.md 新增 IP-9 / IT-15；data-model.md 零变更（服务端清单驱动、无需新增字段）。

## 20261114_device-timezone（设备时区设置 · 已闭环删除 2026-11-14）

- **已闭环删除（2026-11-14）**：用户指令「进入 device-timezone 实现阶段」＝设计出口人工卡点确认（沿 `20261112_watch-align-themes` 用户指令拍板先例）；CHK-1/2/3 与 DEC-1 已按推荐口径回写各设计份（条目正文以 `spec.md` F-3 / `design.md` 取舍 7 / `data-model.md` §5.3.4 / `embedded2-api.md` §1.13 / `xiaozhi-server-api.md` §1.5 为真源），冻结批 `20261114_tz-b1` 已记入 `loop-state.json`，已进 ③ IMPLEMENT。移动端侧 INV-1 破例决策见 `moecat-me` DEC-6 分节留痕。
