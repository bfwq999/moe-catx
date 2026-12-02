# 确认区（CHK 澄清 + DEC 决策）：sleep（睡眠模式）

> 门禁：SPEC 设计出口卡点前，本需求分节所有 CHK/DEC 均勾 [x]、答复已回写相关清单与设计、且分节已删除。


本轮新增（20261103_sleep-theme-package，用户纠偏「资源放服务端、由服务端下发」+「主题格式重新设计」）：CHK-8「主题资源权威副本是否只留服务端」答复=**是**（设备端出厂零主题资源、仅双槽占位；权威副本落 `xiaozhi-esp32-server/data/sleep/`）；CHK-9「投放单元形态」采推荐=**单主题单文件容器**（对比：两文件分别下载 / 整包多主题归档 / 复用数字人 XZRG——分别因无原子性、无版本元数据、语义不符被否）；DEC-7「容器格式」=**`SLTP` v1**（头 16 B + 40 B/条索引 + 数据区 + 尾 CRC32，条目名固定 `bg.jpg`/`fx.fxz`/`scene.json`/`meta.json`）；DEC-8「场景定义是否随包下发」=**是**（`scene.json` 条目 + 设备端 PSRAM 动态场景，引擎内置六场景保留为兜底）；DEC-9「旧落地形态处置」=**一并作废**（`SLPK` 整包多主题归档与「底图+动画两文件分别下载」双形态不再保留，避免口径分叉）；DEC-10「场景定义源」=**服务端托管**（`data/sleep/<id>/scene.json`，参考工程 `export_scenes.py` 同构导出后入库；设备端回落链=内置同名场景→静态底图）。以上 CHK/DEC 已回写 `../data-model.md` §5/§6、`./xiaozhi-esp32-server-api.md` §1.1/§1.4/§5、`./xiaozhi-esp32-embedded2-api.md` §1.14/§1.17，经用户 2026-11-03 「继续」授权按推荐方案执行，本分节按门禁删除。

（暂无待澄清/待决策分节。历史澄清与决策已全部闭环并回写：20261021_sleep-mode 建纲轮 CHK-1~7 共 7 条全部答复回写、DEC-1~DEC-6 共 6 条由用户授权「自动进入设计阶段」全部采纳推荐（JPEG 解码采 `espressif/esp_new_jpeg` 16 字节对齐 PSRAM；分区几何 ota_0/ota_1 各 3MB + assets 10.35MB 含「首次必须整片烧录、OTA 不能跨表升级」与回滚步骤；表盘自持双缓冲 base_/fb_ 各 259,200B + 脏矩形并集一次 BlitStrip/FlushFrameRect、qemu 经 PushInFlight() 避让；背光采 board_moe 增补 LEDC PWM（GPIO2，0..100→占空比）+ 框架 DisplayDevice 增 SetBrightness 虚方法（默认空实现，配套 board-moe 小轮补规格）；音频门控采 `XiaozhiApp::SetDownlinkAudioAccepted(bool)` 独立开关；渲染任务 prio 2 / core 0 / 栈 8192 / 默认 15fps 内部 5..30）；20261022_sleep-mode 增轮 CHK-8~11 共 4 条全部采纳推荐（主题清单驱动发现→F-1/AC-9；设备侧 MCP 工具 + 原协议不改动→F-5/AC-10~12；每日固定时刻 + NVS 持久化定时进入→F-7/P-2.5/睡眠配置实体；设备侧切主题 + 上报场景变化、服务端不动则音乐不变记已知限制→AC-12）。NEEDS CLARIFICATION：无（「board_moe 无网络设备致服务端音乐不可达」已作为已知限制与条件项写入 spec/quickstart，非设计未知）。过程看 git 与 `specs/changes/20261021_sleep-mode/`。）

## 20261117_sleep-converge-real（CHK/DEC 已按推荐闭环 · 用户拍板「checklist都按推荐做」）

- 状态：**CHK-1~2 / DEC-1~2 已全部裁定并回写**（用户 2026-11-17 「checklist都按推荐做」，条目表格按门禁删除、回写即删）；设计冻结待用户 7c 二次确认，确认前不进 ③ IMPLEMENT。
- 归因：用户对已交付特性的能力/范围纠正，按 I-4.2 回流 SPEC；非规范漏洞、按 feedback skill §0 不登记 feedback。
- 代码位置：需求 worktree `xiaozhi-esp32-sleep`（`codeLocation.state=worktree`），SPEC 文档增量落该分支、实现待卡点通过后派生。
- 裁定结果（全采 AI 推荐）：
  - **CHK-1 = 同步回退屏数文档**——`moecat-app` 屏数口径删 `SleepTheme` 行与相关屏数计数（26 项 → 25 项、套外壳 21 → 20 屏），与「连入口一起删除」一致，避免文档与代码漂移；存量违规文件 `moecat-app/specify/xiaozhi-esp32-mobile-api.md` 按 moecat-app 20261110 冻结口径仍零改动（清理另立需求），`registry.ts` 屏表删行属实现阶段。
  - **CHK-2 = 场景语义中文名、经文案键映射**——档位 id 仍为 `rain`/`fireplace`，显示名与 id 解耦：主题「雨夜/暖光」（`sleep.theme.rain` / `sleep.theme.fireplace`）、白噪音「雨声/壁炉」（`sleep.noise.rain` / `sleep.noise.fireplace`）；旧档位名（星空/月夜/极简/呼吸等）随档位收敛退役。
  - **DEC-1 = 方案 A**——档位 id 直接用真实场景 `rain`/`fireplace`，删 `SLEEP_THEME_SCENE_MAP` 与 `toRealSceneId`，回填去 `fireplace→fire` 归一（UI id = 请求体 = 回填同名）。
  - **DEC-2 = 方案 A**——封面保留 `rain`/`fireplace` 两项、其余 `wave/forest/cafe/purr` 资源文件退役删除；主题缩略 SVG 留两档。
- 回写落点：`spec.md` F-8 能力表 ③④（显示名）、`design.md` 回流节（CHK-1/CHK-2 结论 + 状态）、`xiaozhi-esp32-mobile-ui.md` §1 表 UI-C3/C4 + §6 变更记录、`moecat-app/specify/{data-model.md, xiaozhi-esp32-mobile-ui.md, spec.md, integration-test.md, quickstart.md}`（屏数计数回退 + 各自变更记录追加）。

## 20261105 下载基址来源纠正（用户纠偏回流 · 本轮已闭环）
- 状态：CHK/DEC 已答复回写，经用户 2026-11-05 「动手」授权按 B1 + 下发 list_url + 其余推荐执行；本分节按门禁保留为闭环记录。
- CHK-10「主题资源下载基址来源是否为睡眠下发 URL 权威、设备零拼装」答复=**是**——移除 `DeriveSleepDownloadOrigin`/`ThemePackUrl`/`ThemeListUrl`/`SetOrigin`/`ResolvePackUrl` 与 `CONFIG_OTA_URL` 固定基址依赖；下载只走 `EnsureSceneFromUrl`（完整直链）。已回写 `spec.md`（F-5 输入/口径/AC-1、F-1 不变量/变更记录）、`embedded2-api.md` §1.4/§1.14/§1.19、`server-api.md` §1.4、`data-model.md` §5.0、`integration-test.md` IP-10。
- DEC-11「`self.sleep.start` 协议形态」=**协议增量（B1）**：保持 `url` 必填与应答不变，新增可选 `theme_pack_url`（`.sltp` 容器绝对直链，下载地址权威）与可选 `list_url`（清单绝对地址，枚举用）；旧服务端不下发两字段时设备纯时钟兜底、无副作用；不破坏原「逐字不变」中的必填项。
- DEC-12「无下发时回落」=**纯时钟兜底、不再保留 OTA 基址回落**（无下载、不发起任何 GET）。
- DEC-13「`SceneIdFromManifestUrl` 拒绝分支不可达（永不返回空串）」=**顺带修**（空串时 `UpdateThemeFromUrl` 直接拒，不静默回落默认场景）。
> **20261102_moecat-sleep 并入轮（2026-11-07，闭环留档 · 分节已删除）**：该需求先以独立组件 `specs/specs/moecat-sleep/` 走完 SPEC 第 1~2 轮——第 2 轮用户拍板「进入 moecat-sleep 实现」，CHK-1~6 / DEC-1~4 **按清单 AI 推荐口径全量答复闭环**（CHK-1 本期 sim 界面还原 + 真实链路登记依赖缺口；CHK-2 睡眠主题区块纳入；CHK-3 表盘设置纯导航 Watch；CHK-4 初始态 60/rain/star/未播放/剩余 3600 + 本地 1s tick + 回填校准；CHK-5 事件名 `sleep`、载荷 `{noise?,playing?,remain?,theme?}` 均可选；CHK-6 头图与 6 封面 ESM 真实登记、主题缩略图 SVG 绘制；DEC-1 落点 `src/moecat/sleep/`、DEC-2 `sleep` 分区、DEC-3 `sleep.*` 文案域 zh+en、DEC-4 `countdown.ts` 纯函数 + 登记模块单定时器），并按 CHG-01 将播放条进度默认值对齐 AC-15 算式；同日用户拍板「moecat-sleep 应该合并到 sleep 中去，重复了」，独立组件目录撤销、内容并入本组件（`spec.md` F-8 · `mobile-ui.md` · `data-model.md` §7 · `integration-test.md` IP-11 · `quickstart.md` §7），冻结口径随迁、无需重答。答复过程看 `specs/changes/20261102_moecat-sleep/` 台账与 `changes.md` 留档。

## 20261107 验收纠偏回流（睡眠屏幕主题自建 · 用户拍板「按 A」；不重开 CHK/DEC）

- **用户原文**：「这个不是纯导航，睡眠模式有自己的屏幕主题，要自己实现，不是用钟表的」（针对 `xiaozhi-esp32-mobile-ui.md` §3 UI-C3「『表盘设置』纯导航 `Watch`」）。
- **修订对象**：上文闭环留档 **CHK-3**「表盘设置纯导航 Watch」——将「表盘设置」胶囊的目标由 `Watch`（钟表表盘屏，归 `20261102_moecat-expr-watch`）改为本组件自有 `SleepTheme` 屏；**语义仍为零请求纯导航**，仅目标与实现归属变化。
- **归因**：属业务口径纠偏（范围/能力归属），按 I-4.2 回流 SPEC（spec.md F-8 / `mobile-ui.md` / `data-model.md` §7.3 / `integration-test.md` IP-11 / `tasks.md` / `loop-state.json`），**不是规则问题、不登记 feedback**；用户已显式拍板「按 A」落地方案，不重开确认项、分节保持删除态。
- **连带动机**：机制层 `nav/registry.ts` 追加归属本组件的 `SleepTheme` 屏行（SC-1 注册点 ≤2 的既有扩展点，各业务屏早已据此扩表，属扩展非修改既有契约），并同步 `moecat-app` 三份屏数文档（22/23 → 24）；文案键 `sleep.theme.watchSettings` → `sleep.theme.screenTheme` 并新增 `screenTitle` / `screenHint`。

## 20261108_sleep-chip-layout（无待澄清项 · 用户拍板「按 A 执行，删除旧分支重建」）

- 状态：**无待澄清项、无待决策项**。本轮全部口径——范围（仅睡眠主题卡与白噪音卡、定时卡保持现状）、chip 固定宽度 84px、不换行只排一行、溢出经 RN 既有横向滚动承接且不裁项、需求 worktree 分支删除重建——已由用户 2026-11-08 对完整方案预览显式拍板，按 I-4.3.1「已闭环决策不得二次开箱」不重开 CHK/DEC，本分节保持删除态（此处仅作闭环留档，沿本文件既有先例）。
- 归因：属已交付界面的布局口径纠偏，按 I-4.2 回流需求份 `spec.md`（F-8 能力表、AC-20/AC-21、F-CHA-07）与设计份 `xiaozhi-esp32-mobile-ui.md`（§1 表第 4/5 行、§3 UI-C3/C4、UI-CHA-09）、`design.md`（回流节、D-CHA-08）；`integration-test.md` 零变更（无新增跨单元集成点、矩阵缺口仍 0）。
- 偏差留痕：另按 I-4.4/I-4.6 登记 feedback 候选 `specs/feedback/20261108_sleep-chip-layout-deviation.md`（状态「待挑选」），是否属规范缺判据由用户裁定，AI 未擅自回补任何 SKILL / 总纲 / `CB-n`。

## 20261109_sleep-offline-play-guard（无待澄清项 · 用户拍板「按 A 执行」并逐项定口径）

- 状态：**无待澄清项、无待决策项**。本轮全部口径——判定 `device` 分区 `online === false`（仅明确离线态、未知态不禁用）、播放/暂停钮与停止钮禁用不可点（请求不发出）、离线发生时播放态自动转停止（登记模块既有 `stopSleep()` 口径）、白噪音可点但不触发播放（仅切选中噪音、不置播放态不发请求）、离线提示常驻保留、server / embedded2 零改动——已由用户 2026-11-09 对方案预览显式拍板「按 A 执行」并逐项补充口径，按 I-4.3.1 不重开 CHK / DEC，本分节保持删除态（此处按既有先例作闭环留档）。
- 归因：属用户对已交付特性（20261108_sleep-offline-hint「不禁用、不拦截」口径）的能力口径纠正，按 I-4.2 走「先文档后实现」回流 `sleep` 五件套；非规范漏洞、按 I-4.6「不回流」清单不登记 feedback。
- 偏差留痕：无。

## 20261108_sleep-offline-hint（无待澄清项 · 用户拍板「按 A 执行」）

- 状态：**无待澄清项、无待决策项**。本轮全部口径——方案 A（`device` 分区 `online === false` 时播放条下方常驻离线提示）、未知态不显示、不禁用播放 / 停止按钮、不拦截请求、不纳入「未绑定 / 无默认设备」、文案「设备不在线，无法播放，请检查设备是否联网」、旧分支无领先提交快进后复用——已由用户 2026-11-08 对完整方案预览显式拍板「按 A 执行」，按 I-4.3.1 不重开 CHK / DEC，本分节保持删除态（此处按既有先例作闭环留档）。
- 归因：属纯新需求（新增 UI 提示能力），按 I-8.1 走 I-4.2「先文档后实现」回流 `sleep` 五件套；非规范问题、不登记 feedback。
- 偏差留痕：无。

## 20261101_task-launcher（任务创建点迁移至框架统一门面 · 无待澄清项）
- 状态：无待澄清项（已对照核查）——本组件既有 3 处任务创建点迁移为经框架统一任务门面创建，任务名/栈值/优先级/绑核/放置域原值平移，行为与对外契约零变更；本组件 F/AC 正文零改动，迁移任务落 `../tasks/tasks.md`（机制本体与设计真源见 `../framework/specify/` F-9）。

## 20261110_sleep-playback-controls（CHK/DEC 全闭环 · 设计冻结待确认）

- 状态：**CHK-1~4 / DEC-1~4 全部裁定闭环**（两轮回写见下方「用户裁定回写」与「裁定闭环」）；设计冻结待用户确认，确认前不写实现码。原始需求与取证见 `specs/changes/20261110_sleep-playback-controls/requirement.md`。
- 归因：属用户对已交付特性的能力/行为口径纠正，按 I-4.2 回流 SPEC；非规范漏洞，按 I-4.6「不回流」清单不登记 feedback（同 `20261109_sleep-offline-play-guard` 判例）。
- 代码位置：独立需求 worktree `xiaozhi-esp32-sleep`（`codeLocation.state=worktree`），与 `xiaozhi-esp32-clock-theme` 分开。

### CHK（需求澄清）

| 编号 | 待澄清问题 | AI 建议 | 备选与利弊 |
| --- | --- | --- | --- |
| CHK-1 | 用户原文「点击暂存」是否即播放条上的「暂停」钮？ | 按「暂停」理解，P-3 与 P-4 分属暂停/终止两个动作 | 若指独立的「暂存/收藏」能力，则本轮不涉及，须另立需求；按暂停处理可覆盖已取证的根因，改动面最小 |
| CHK-2 | 「剩余时间置 0」发生在点暂停后、点终止后，还是两者都发生？期望值是什么？ | 暂停应保留当前剩余；终止按 AC-6 重置为当前档位总秒数（`minutes*60`） | 若用户接受终止后 `remain=0`（现状），则只需修暂停语义；若要求两者都保留档位总秒数，则 `_real_stop` 推帧也要改，影响 AC-14 既有测试 |
| CHK-3 | 「设备端不跟着切换」对主题与白噪音分别期望什么效果？ | 主题：播放态改主题须重新下发并热替换生效；白噪音：播放态改档须按真实场景重发起播链路并重启音乐泵 | 若白噪音只要求「记录选中、下次起播生效」，则改 UI 文案口径即可、服务端零改动（更轻但不满足「跟着切换」字面）；若要求即时生效，须改 `handle_app_noise` 与泵生命周期 |
| CHK-4 | 「终止按钮不反应」指设备端仍在播，还是移动端界面无任何反馈？ | 以「设备端真实停止」为准，并让请求失败时本地状态不被假装成功 | 若只要求界面反馈，可加 toast（但会改 F-2/F-4/F-5「页面不弹错」口径）；两者都做则需 DEC-3 定方案 |

### DEC（设计决策，CHK 裁定后再逐项拍板）

| 编号 | 决策点 | 方案 A（推荐） | 方案 B | 利弊 |
| --- | --- | --- | --- | --- |
| DEC-1 | 暂停与停止语义拆分 | `handle_app_play(playing=false)` 改为真暂停：停泵、保留 `remain` 与 `sleep_state.state="paused"`，推 `playing=false` 不带 `remain`；停止仍走 `/xiaozhi/app/sleep/stop` → `_real_stop` | 保持「暂停转停止」链路，仅把 `_real_stop` 推帧 `remain=0` 改成档位总秒数 | A 语义正确、可恢复继续播放，但需新增恢复路径与相应 AC/测试；B 改动最小、不引入新状态，但暂停后无法续播且语义仍混淆 |
| DEC-2 | 白噪音播放态切换的设备下发位置 | 在 `handle_app_noise` 播放态下复用 `handle_app_play` 既有起播链路（重发 `self.sleep.start` 含 `manifest/theme_pack_url/list_url`、换泵） | 新增 `update_sleep_noise` action，由设备端自行处理场景切换 | A 复用既有链路、设备端零改动，但会短暂停泵重启；B 体验更平滑，但要改设备端契约 + 新增跨端 IT，工作量与风险更高 |
| DEC-3 | 请求失败时的 UI 反馈 | 保持 F-2/F-4/F-5「页面不弹错不等待」，仅由机制层记录失败态 | 失败时回滚本地分区写入并给可见提示 | A 口径零变更、回归网不动；B 用户能感知失败（解决「不反应」观感），但须同步修改 F-2/F-4/F-5、AC 与既有测试 |

> 裁定留痕：CHK/DEC 已全部答复并回写（I-4.2）；下方表格保留 AI 建议与利弊原文供追溯，裁定结果见「用户裁定回写」表。

### 用户裁定回写（2026-11-10，按 I-4.2 逐项回写，答复原文非口头转述）

| 编号 | 用户答复原文 | 落地口径 |
| --- | --- | --- |
| CHK-4 | 「终止按钮点击后要求终止播放」 | 验收以**设备端真实终止播放**为准：停本地音乐泵 + MCP `self.sleep.stop` + 取消服务端计时 + 推 `playing=false`；不只是界面变了。与 DEC-3 B 呼应：失败时不得伪装已停止 |
| DEC-1 | 「A，同时增加恢复」 | 采用方案 A：`handle_app_play(playing=false)` 改为**真暂停**——`SleepMusicPump.pause()`（`core/handle/sleepMusicPump.py` 原生支持，转码循环挂起且 ffmpeg 随管道写满自然阻塞可续）、`conn.sleep_state.state="paused"`、推 `playing=false` 且**不带 `remain`**（保留剩余）；停止仍走 `/xiaozhi/app/sleep/stop` → `_real_stop`。**新增恢复路径**：`playing=true` 且存在 paused 泵时 `pump.resume()` + 按剩余秒数重建计时任务 + `state="playing"` + 推 `playing=true`；无泵时沿用既有起播链路 |
| DEC-2 | 「A」 | `handle_app_noise` 播放态下复用 `handle_app_play` 起播链路：按真实场景重发 `self.sleep.start`（含 `manifest` / `theme_pack_url` / `list_url`）、换泵；设备端零改动。非播放态维持「只映射、不下发」 |
| DEC-3 | 「B」 | 请求失败时**回滚本地分区写入**并给**可见提示**：改 F-2/F-4/F-5「页面不弹错不等待」口径，同步 AC 与既有测试；回滚与提示的载体见新增 DEC-4 |
| CHK-1 | 「推荐」（按建议 A） | 「暂存」= 播放条上的「暂停」钮 |
| CHK-2 | 「推荐」（按建议 A） | 暂停保留当前 `remain`；终止按 AC-6 重置为档位总秒数 `minutes*60`（`_real_stop` 推帧不再为 `remain=0`） |
| CHK-3 | 「推荐」（按建议 A） | 主题与白噪音播放态切换均要求**即时生效** |
| DEC-4 | 「推荐」（按 A） | 恢复 = 从暂停点续播（`pump.resume()`，不重发 `self.sleep.start`、音乐不从头）；失败提示走新增 `sleep.error.*` 文案键 + 屏内一行文本，不引入 Toast |

### DEC-4（由 DEC-1「同时增加恢复」派生 · 已裁定按 A）

| 决策点 | 方案 A（推荐） | 方案 B | 利弊 |
| --- | --- | --- | --- |
| 恢复语义与失败提示载体 | 恢复 = 从暂停点继续同一首（复用 `pump.resume()`，不重发 `self.sleep.start`、不重置剩余）；暂停期间服务端计时任务取消，恢复时按 `remain` 重建；失败提示统一走新增 `sleep.error.*` 文案键 + 屏内一行文本（沿用离线提示范式），请求前先读快照、失败时写回快照 | 恢复 = 按当前场景重新起播（重发 `self.sleep.start` + 新泵、音乐从头开始）；提示用 Toast/Alert（引入新组件依赖） | A 体验连贯、零新增依赖、与既有 `sleep` 分区/推帧口径一致；B 实现更直白但音乐从头、且 Toast 在 Web 端需额外适配。两者都要改 `state.ts` 的请求包装与 `SleepScreen.tsx` |

### 裁定闭环（2026-11-10 第二轮 · 用户回「推荐，回spec，确认后再进入实现」）

- 用户答复原文：「推荐，回spec，确认后再进入实现」。按 I-4.3.1 属对完整方案预览的明确拍板，逐项映射见上表补行（CHK-1~3 / DEC-4）。
- **CHK-1~4 与 DEC-1~4 已全部答复并回写本分节**，设计出口人工卡点闭环（I-4.2）。
- 门禁更新：用户明确「确认后再进入实现」——本轮只回写 SPEC 五件套与过程态；**设计冻结待用户确认**，确认前严禁进入 ③ IMPLEMENT 各动作（含写实现码 / 测试码）。