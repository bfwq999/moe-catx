# plan.md — sleep 睡眠模式组件 · 公共主纲（现状）

宪法符合性：通过（技术栈 IDF v6.0.2 / esp32s3 / C++ 符合宪法 §1；分层 `main → board_moe → framework`、sleep 落主工程应用侧、业务语义不沉框架符合 §3；纯逻辑（动画引擎/命令解析）host 可编译符合 §3 质量基线；注释中文符合 §2；20261108 轮复核三子工程 AGENTS.md 工程特有条款（server 异步/配置驱动/DDL 纪律、mobile 唯一网络出口/凭据不入仓、embedded2 QEMU 端口与 slirp 10.0.2.2）均通过，按 I-5 无跨工程基线 CB-n 条目）

## 设计思想

**核心取舍**：睡眠模式在 embedded2 落为「一个二级状态（睡眠态）+ 一个前台应用（表盘）+ 一条外部协议面 + 一份本地可配契约」。表盘动画引擎自参考工程（moe-catx sleep-os）原样移植、适配到框架 `DisplayDevice` 条带/子矩形送显原语（不引入 LVGL 显示栈）；**主题不预制、不硬编码**——主题包（背景 + 动画资源）完全由服务端下发（资产下载路由拉取 / `xiaozhi` 消息 `action=update_sleep_theme` 主动推送），设备运行时动态发现、下载、双槽热替换，新增/更新主题只由服务端投放、无需改代码或重新烧录；无主题包可用时退化为纯时钟呈现（F-1 AC-11）。音频遵循 CHK-1 定稿——**唯一音源是服务端音乐流**；**睡眠音乐通道与小智对话音频通道相互独立**：服务端给音乐帧标记睡眠通道类型（配套服务端小幅改造，同时修复既有裸帧被丢弃的问题），设备在传输层**按通道类型**将音乐帧送入**独立的睡眠音频通道**播放，小智对话音频走其既有通道；两条通道共用同一播放出口，但同一时刻只有睡眠音乐或小智对话其一占用（对话进行中睡眠音乐静默避让）。入口三条并存且汇入同一睡眠态：板级手势（单击=唤起聆听、长按=睡眠切换）、云端可调用工具（语音/小智移动端链路）、本地定时进入（每日固定时刻，NVS 持久化配置）；状态相关方向判定全部在主工程状态机与睡眠应用内完成。呈现互斥沿用既有机制：进入睡眠态时 `AppManager` 暂停原前台应用、数字人 gate 交还画面，表盘在睡眠态独占屏幕；退出时按进入前运行态恢复。

**架构取向与模块分工**：`main/sleep/` 新模块承载四部分——`sleep_fx.c`（纯 C 整数动画引擎，零 IDF 依赖，host 可单测）、`sleep_dial`（场景资源加载/JPEG 解码/`.fxz` 解压/双缓冲合成/脏矩形送显/时间文字叠加，经 `DisplayDevice` 输出）、`sleep_app`（`Application` 接口实现：状态机入口/命令接口/MCP 工具/协议上报/输入转译）、`sleep_console`（USB 串口命令通道，非 qemu 板）。跨组件协作：`board_moe` 提供 BOOT 手势归一（本组件只消费语义事件）；`framework` 增补一个输入语义（睡眠切换）；`xiaozhi-service` 打开睡眠态下行音频门控并挂睡眠态 TTS 守卫查询；状态机规则增量落在 `main/state/app_state_machine.cc`。

**关键不变式**：屏幕单一属主（睡眠态表盘独占，退出无残留）；退出幂等（重复退出不重复上报/不二次迁移/队列必清）；本地状态自动同步服务端（进入/退出/切场景/定时到点均上报）；呈现不依赖云端（表盘可离线运行，音频除外）。

**运行主流程（触发链路）**：① 服务端/移动端 `self.sleep.start`（MCP 工具调用）→ `SleepApp` 受理即应答 → 投应用域进入事件 → 状态机迁睡眠态 → `SleepApp::Start` 按当前/已下载主题加载资源→表盘上屏→上报 playing → 服务端 `music start` + OPUS 帧经既有下行通路持续播放。② 本地长按（板级睡眠切换语义）→ 状态机迁睡眠态 → 表盘上屏 + 上报 playing（无声表盘，等音乐流）。③ 语音/小智入口：云端可调用工具（进工具清单）→ 与 ① 同路径；睡眠态内切音乐 = 切主题 + 上报 scene 变化（换曲由服务端泵决定）。④ 定时进入：NVS 配置（时刻+开关）到点判定（分钟粒度、未校时不触发、会话态跳过）→ 与 ② 同路径。⑤ 退出：长按/`self.sleep.stop`/定时到点/唤醒词/通道断开 → 清音频队列→表盘隐藏→恢复进入前运行态→上报 stopped。⑥ 唤醒词打断：清残留 + 上报 paused(wake) → 会话；对话结束回睡眠态 + 上报 playing(resume)（服务端续泵）。

## 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | C++（应用/ Dial/Console）+ C（动画引擎，`extern "C"` 边界）；ESP-IDF v6.0.2，目标 esp32s3 |
| 主要依赖 | `espressif/esp_new_jpeg`（JPEG 解码，managed_components 已在位，API 与参考 `esp_jpeg_dec.h` 兼容）；`esp_rom` 的 `miniz.h`（ROM `tinfl_decompress_mem_to_mem` 解压 `.fxz`）；框架 `DisplayDevice`/`EventBus`/`App`/`AppManager`；`cjson`（命令/报文）；`display_font`（时间文字） |
| 存储 | 睡眠主题资源落地 assets 分区（littlefs，运行期可写）：出厂不预制主题包，首次由服务端经下载路由下发、运行时下载到预置双槽目录 `/assets/sleep/0|1/`；睡眠配置持久化于 NVS（主题/时长/亮度/自动进入时刻与开关，新增键见 data-model）；无本地音频资源 |
| 测试框架 | host 纯逻辑单测（引擎渲染确定性/命令解析/定时与场景映射，CTest）+ QEMU 运行观测（REPL 注入 + 帧输出 + 上报抓取） |
| 目标平台 | board_moe（MOE-CAT XD，主目标）+ board_qemu（验证载体） |
| 性能目标 | 表盘稳态帧率 ≥ 10fps（默认 15fps）；场景切换（含解码）到首帧 ≤ 3s；单帧脏矩形 union 一次送显 |
| 约束 | OTA 槽缩小（见 data-model 分区变更）；assets 装载率升到 ~83%（含运行期下载主题包空间）；真机音频/点亮为条件项；板无网络设备时服务端音乐路径不可达（睡眠态呈无声表盘）；主题包不可达时呈纯时钟表盘（F-1 AC-11） |
| 规模 | 新增源码约 2800 行（引擎 2186 行原样移植 + Dial/Console/App/配置/主题下载与定时适配约 900 行）+ 资产仅出厂预置双槽占位（KEEP.md，KB 级），主题包运行期由服务端下载（不烤入） |

## Project Structure

| 子工程 | 角色 | 设计份 |
| --- | --- | --- |
| xiaozhi-esp32-embedded2 | 固件主子工程：sleep 模块、状态机增量、睡眠音频按通道类型独立分流、board_moe 输入与分区增量 | `embedded2-api.md`（本目录） |
| xiaozhi-esp32-server | 服务端：睡眠主题包下发与 `update_sleep_theme` 主动推送 + 睡眠音乐帧通道标记（小幅改造） | `xiaozhi-server-api.md`（本目录） |
| xiaozhi-esp32-mobile | 移动端：Moe-Cat 睡眠 Tab 内容页（头图标题 / 定时六档 / 睡眠主题 / 白噪音 / 播放条，`20261102_moecat-sleep` 并入轮整份改写；旧 20261022 睡觉页随 shell 根入口替换不可达） | `mobile-ui.md`（本目录） |

公共数据模型（资产/分区/状态机）见 `data-model.md`；移动端界面见 `mobile-ui.md`；端到端验证见 `quickstart.md`；技术决策见 `checklist.md`（本需求分节答复闭环后删除）。

## 复杂度 / 自研举证表

N/A——本需求无自研基础设施：JSON 用 `cjson`（第三方）、JPEG 解码用 `esp_new_jpeg`（第三方）、解压用 ROM `tinfl`（平台内置）、动画引擎为参考工程特性代码移植（非基础设施能力，且保持纯 C 零依赖以便 host 单测）。

## 20261102_moecat-sleep 并入节：Moe-Cat 移动端睡眠页（2026-11-07）

> 用户拍板「moecat-sleep 应该合并到 sleep 中去，重复了」——独立组件 `specs/specs/moecat-sleep/`（SPEC 第 1 轮）撤销，内容并回本组件。本节为并入轮设计主纲；需求条目见 `spec.md` F-8，数据契约见 `data-model.md` §7，界面规格见 `mobile-ui.md`，测试见 `integration-test.md` IP-11 与 `quickstart.md` §7。

### 一句话方案

在 `xiaozhi-esp32-mobile` 新建归属域目录 `src/moecat/sleep/`，按原型 `Sleep.dc.html`（已随工作区交付，视觉事实源）六区块 RN 化重绘 `SleepScreen`；睡眠状态收敛到状态中心 `sleep` 分区（登记模块唯一写入：交互 + `sleep` 事件回填 + 秒级 tick），呈现值全部经 `sleep/countdown.ts` 倒计时判定单点输出；交互 = 常规点击直接调用统一请求封装发语义请求（本期 `sim` 装配本地回环，真实端点为依赖缺口）；资源 / 文案键 / 推送事件 / 注册表 `Sleep` 行四处登记接入，机制层（moecat-app）零修改。

### 关键结论

| # | 结论 | 理由 / 被否 |
| --- | --- | --- |
| 1 | 独立组件撤销、并入 `sleep` 聚合根（用户拍板） | 睡眠域 mobile 呈现与既有 F-1~F-7 同属睡眠业务域，避免双组件重复；被否：维持独立组件（重复） |
| 2 | 原型 `transport({cmd:…})` 演示装置不抄：点击 → 分区写入 + 统一请求封装语义请求（按实际参数） | 机制层第 7 轮冻结口径（页面零帧感知、无动作层）；被否：抄原型命令帧（违反 INV-11/AC-36，`sim`/`net` 装配无法切换） |
| 3 | 睡眠状态唯一载体 = `sleep` 分区；交互 / 回填 / tick 写入同在登记模块单点 | 切 Tab 返回状态保持零成本、回填与交互两路写不打架；被否：页面 useState 双份状态 |
| 4 | 倒计时判定抽纯函数 `countdown.ts`；tick 定时器只存在登记模块一处 | 单点可逐点单测（F-8/AC-15）、页面零定时器（AC-19 静态可判）；被否：播放条与定时卡各自算进度 |
| 5 | 「睡眠主题」区块纳入还原（CHK-2 定稿） | 原型事实源完整呈现，requirement 摘录遗漏属需求侧缺口；被否：留白缺块 |
| 6 | 真实图片 ESM import 登记（7 张）；主题缩略图 `react-native-svg` 就地绘制 | 图片已交付（CHK-6）；SVG 为矢量图形非照片资源；被否：缩略图截图成 jpg |
| 7 | 底部导航不由本条实现 | 机制层 `MoeCatTabBar` 已承接（`Sleep` 为 main 屏自动呈现）；被否：自绘导航双真源 |

### 数据流与落点

- 三条支线（交互 / 回填 / 倒计时）与落点树见 `mobile-ui.md` §2、`data-model.md` §7；三条链路对应 `spec.md` P-4~P-6。
- 依赖缺口：① 语义请求真实服务端端点未定义（`data-model.md` §7.5，本期 sim 不阻塞验收，真实联调归 moecat-app server 份增量定稿后补 IT）；② 设备端命令执行 / 音频播放归本组件设备端 F-2/F-3，不在移动端条目重复定义。
- 基线符合性：`xiaozhi-esp32-mobile/AGENTS.md` 工程特有条款逐条核对通过（颜色令牌单源 / 网络只经统一封装 / 新页落 `src/moecat/` 域 + `nav/registry.ts` 单点注册 / 注释中文 / 不改原生工程 / L1~L3 三层测试）；精确色值对照原型校准归 ⑥ UAT。

## 变更日志

| 轮次 | 变更 | 关联 |
| --- | --- | --- |
| 2026-11-07（并入轮） | `20261102_moecat-sleep` 并入本组件（用户拍板）：新增本并入节；子工程表 mobile 行更新；`mobile-ui.md` 整份改写为 Moe-Cat 睡眠页设计、`data-model.md` 新增 §7、`integration-test.md` 新增 IP-11/IT-11、`quickstart.md` 新增 §7、`checklists.md` 新增并入轮分节（CHK-1~6 / DEC-1~4 待答复）；spec.md 新增 F-8 与 P-4~P-6 | 需求 20261102_moecat-sleep、`spec.md` F-8、IP-11 |
| 2026-11-01（实现缺口回流） | 固化「主题资源运行期下载」的落地形态：**睡眠态呈现发现活动槽缺该场景底图 → 后台下载**（成对文件逐文件 GET `<origin>/xiaozhi/sleep/download/<scene>/sleep_<scene>.<ext>`，`<origin>` 由项目级 OTA 基址推导，与时钟「今日主题」同源口径，服务端零改动）→ 校验（底图严格 360×360 **且 4:4:4 采样**、SFXZ 头合法）→ standby 槽落名 → NVS 翻 `sleep_theme_slot` → 到货**热替换重绘**。设计取舍三条：① 下载**不阻塞**睡眠态进入（期间纯时钟兜底呈现，主题包可达性永不成为睡眠态前置条件）；② 失败/校验不通过/离线**一律不翻槽**、保留旧主题；③ `.stpk` 单一归档降为**可选批量形态**（待服务端打包工具就绪后切换，两形态共享同一槽位与校验口径）。新增实测结论：设备解码器 `esp_new_jpeg` 仅接受 4:4:4 采样（4:2:0 底图解析失败、宽高读出 0×0） | 需求 20261021_sleep-mode（实现缺口回流）、任务 T-26、IP-10 |
| 2026-11-05（用户纠偏回流） | **下载基址来源纠正**：原「`<origin>` 由项目级 OTA 基址推导」是编译期固定基址，与服务端运行期实际下发地址（host/端口来自 `server.http_port` + `vision_explain`）分叉，设备会拉错地址。改为：**睡眠主题资源下载地址一律由睡眠下发 URL 权威给出**——`self.sleep.start` 随调下发 `theme_pack_url`（`.sltp` 容器绝对直链）+ 可选 `list_url`（清单绝对地址），设备端**移除 `DeriveSleepDownloadOrigin`/`ThemePackUrl`/`ThemeListUrl`/`SetOrigin`/`ResolvePackUrl` 拼装与 OTA 回落**，下载只走 `EnsureSceneFromUrl`（完整直链）；无下发（`theme_pack_url` 缺省）时纯时钟兜底、不发起任何下载。关联三端（embedded2/server/mobile）同归本 spec。 | 需求 20261105（用户纠偏回流）、tasks 20261105 节、IP-10 |

## 20261108_sleep-real-e2e 三端真实联调回流（用户拍板「按 A 执行，设备端用 qemu」）

### 一句话方案

复用已在跑的真实服务端全栈与已冻结的 app 侧双通道，补齐移动端五个语义端点、统一响应体与 `sleep` 下行事件帧，把 QEMU 真实固件接到服务端设备 WS；新增一条三端真实 E2E 集成测试，以「真实 HTTP 响应 + 真实设备上下行帧 + 真实进程证据」判通过，环境缺任一环即 FAIL。设备端业务代码零改动。

### 架构结论

| # | 结论 | 理由 / 被否 |
| --- | --- | --- |
| 1 | 真实联调归既有 `sleep` 聚合根，不新建组件 | 三端同属睡眠域（同源增量默认回原 SPEC）；被否：另立 e2e 组件（双事实源） |
| 2 | 服务端补 `/xiaozhi/app/sleep/*` 五个 POST 语义端点，内部转调既有真实能力 | 移动端 F-8 的路径登记值即这套端点；被否：改移动端直连 `/xiaozhi/sleep/*`（丢 app 侧 JWT 语义层） |
| 3 | 新端点返回统一响应体 `{ok,code,message,data}`；既有设备/工具侧 `{success,...}` 不动 | 零全局回归面、移动端机制层零改动（DEC-1 按推荐定稿）；被否：改 `BaseHandler._json` 全局归一 |
| 4 | 复用已冻结 app WS 通道产 `sleep` 事件帧，不引入轮询 | 服务端 `/xiaozhi/app/ws` + `moecat_home_forward.push_to_user` 已在位（DEC-2 按推荐定稿）；被否：定时轮询 status |
| 5 | 设备端 = QEMU 真实固件 + slirp `10.0.2.2`；睡眠清单**只登记两个各有真实 `manifest.json` 的场景**，其余四场景砍掉；真机与真机音频仍为条件项 | 用户拍板 + CHK-3 答复；`embedded2/docs/qemu.md` §6 既有纪律 |
| 6 | 三端 E2E 由服务端 pytest 单点编排，**测试进程自行拉起真实服务端全栈与 QEMU 并在结束时停止**（DEC-3 按推荐 / CHK-6 与 DEC-6 用户改判） | 可同时断言 HTTP / 串口帧 / 既有业务库；被否：Jest 编排 / bash 编排 / 只做可达性校验不拉起环境 |
| 7 | 默认设备绑定经既有真实接口写入，DDL 零改动、不调用任何实体配置能力 | 工程数据库规范；被否：测试直连数据库 INSERT（造数据、绕过业务接口） |
| 8 | **打通登录**：设备侧清单与资源下载携带真实登录态，`/xiaozhi/sleep/list` **不加入鉴权白名单** | 用户 CHK-5 改判「要求先登录，必须使用真实场景」；被否：把设备侧清单加白名单匿名放行 |
| 9 | **主题三态下发 + 定时由服务端控制**：起播随调下发主题包直链、播放中改主题自动重新下发、未播放改主题不自动下发；服务端计时到点下发 `self.sleep.stop` | 用户 CHK-1 改判（原推荐把三类语义标本期不做）；移动端与设备端均不自行计时 / 不本地推送 |
| 10 | **设备固件需三处改造以打通登录**：OTA 解析用户 JWT + 清单/下载 HTTP 加 Bearer 头 + WS HMAC token 保留；原「设备端业务代码零改动」作废 | ③ IMPLEMENT 取证发现 `sleep_theme_download.cc` 裸 GET、`ota_handler.py` 的 HMAC token 与用户 JWT 双体系；按 I-4.1 先回改 SPEC 再改码，偏差候选 `FB-20261108-sleep-device-credential-spec-gap` |

### 三端进程与真实证据

| 端 | 真实进程 | 证据形态 |
| --- | --- | --- |
| 服务端 | 既有 `python app.py`（8000 设备 WS + 8003 HTTP，含统一鉴权中间件与 app WS） | 端口探测、真实 HTTP 响应字节、服务端下发日志 |
| 设备端 | QEMU 真实固件（持久化镜像 + `run_qemu_*.sh`，REPL 用 5590–5599 段） | 设备 WS 上下行帧 / 串口日志、`sleep-state-changed`、状态迁移与送显计数 |
| 移动端 | 真实请求通道（JWT 登录 + `fetch` + WS 推送），Web 冒烟归人工 | 真实请求地址与响应、app WS 收到的 `sleep` 帧 |

### 基线符合性门禁（I-5，本轮复核结论）

- `xiaozhi-esp32-server/AGENTS.md`：异步优先、配置驱动、日志 `logger.bind(tag)`、DDL 只走 `sql/migrations`——本轮端点为 async handler、地址取自既有配置、零 DDL，通过。
- `xiaozhi-esp32-mobile/AGENTS.md`：网络只经 `src/moecat/comm/` 统一请求封装、统一响应体、凭据不入仓——本轮只注入真实端点与 `ws.url`，用例零凭据字面量，通过。
- `xiaozhi-esp32-embedded2/AGENTS.md`：QEMU 参数纪律、5555/5557 为用户日常端口（AI 自验用 5590–5599）、slirp 宿主 `10.0.2.2`——本轮按此执行，通过。
- 三工程均无「跨工程基线 `CB-n`」条目，按 I-5 只核对工程特有条款，不阻塞、不新建独立宪法文件。
- **vp-config 豁免**：本轮不新增/扩展实体、字段、视图、字典、菜单；仅既有 `t_devices` 表的数据写入（经业务接口），按工程数据库规范不调用任何实体配置能力，设计前置护栏不触发。

### 复杂度 / 自研举证

无新增基础设施：HTTP/WS 用既有 aiohttp 与 app WS、JWT 用既有中间件、设备绑定用既有接口、测试编排用既有 pytest 与 QEMU 脚本，均属复用；E2E 编排脚本是测试装配而非基础设施能力，不构成自研简化版。需求 worktree 分支 `xiaozhi-esp32-sleep`（按宿主工程 AGENTS.md 分支命名惯例；**已于 2026-11-08 补建并迁入本轮全部产物**，见 `../loop-state.json` 的 `codeLocation`）。

### 20261108_sleep-chip-layout 回流节（界面布局纠偏 · 用户拍板「按 A」）

- 变更面：只改 `xiaozhi-esp32-mobile` 睡眠页两张卡片（睡眠主题四档 / 白噪音六项）的网格布局——每个 chip 固定宽度、不换行、只排一行，溢出经 RN 既有横向滚动承接。`data-model.md`、两份 `-api.md`、`integration-test.md` 零变更：本轮无实体 / 字段 / 字典 / 菜单 / 接口 / 跨单元耦合点变化，`design.md` 三子工程表与复杂度举证表不变。
- 基线符合性复核（I-5）：已读 `xiaozhi-esp32-mobile/AGENTS.md` 工程特有条款——TS + RN `StyleSheet`、色值一律取 `moecat/theme/values.ts` 令牌、页面零网络原语、三端同份代码、`__tests__/` 用例与 `npx tsc --noEmit` / `pnpm test` / `pnpm web:build` 门禁——本次均不违反；该组件无「跨工程基线」小节 `CB-n` 条目，按 I-5 只核对工程特有条款，不阻塞。
- 基础设施（I-8.2）：横向滚动复用 RN 自带 `ScrollView`，零新增第三方依赖，不触发选型门禁。
- 契约冻结：用户已对方案预览显式拍板，确认区本需求分节「无待澄清项」，契约（`xiaozhi-esp32-mobile-ui.md` 布局口径 + 既有接口/数据模型不变）冻结；`integration-test.md` 集成点矩阵缺口仍 0。

### 20261108_sleep-offline-hint 回流节（设备离线播放提示 · 用户拍板「按 A 执行」）

- 方案：常驻提示——`device` 分区 `online === false`（仅明确离线态）时，`SleepScreen` 在当前播放条与睡眠定时卡之间条件渲染一行离线提示；未知态不显示；不禁用 / 不拦截、不改 `state.ts` / `SleepNowPlayingBar.tsx`；server / embedded2 零改动。
- 判据来源与写法：`device` 分区由机制层 comm 装配注册（owner `moecat-comm-装配`）、经 `state` 推送帧写入；页面侧按既有「容忍分区读」模式（home / me 屏先例）读取，仅 `online === false` 判定；页面零写入零帧感知（INV-2 / INV-3 不破坏，读分区与 home 屏同构）。
- 文案与取值：新键 `sleep.now.offlineHint`（`i18n-entries.ts` 追加 + zh / en 全量必填），色值取 `tokens.warn`、字号 `tokens.fontSize.caption`，零字面量。
- 基线符合性复核（I-5）：已读 `xiaozhi-esp32-mobile/AGENTS.md` 工程特有条款——tokens 唯一取值表、文案经 `t()` 键、状态中心读写、`__tests__/` 配套单测（缺陷驱动补测）、`npx tsc --noEmit` / `pnpm test` 门禁——均满足；该组件无「跨工程基线」小节 `CB-n` 条目，按 I-5 只核对工程特有条款，不阻塞、不新建独立宪法文件。
- 基础设施（I-8.2）：无新增第三方依赖，不触发选型门禁。
- 契约：零端点 / 零分区形状 / 零资源 / 零 DDL 变更；`integration-test.md` 集成点矩阵缺口仍 0（离线提示为同进程分区读 + 渲染判定，非跨单元集成点，由 AC-22 派生单测 + IT-11 断言承接）。

### SPEC 增量日志（20261108_sleep-offline-hint · 设计→需求回流）

| ID | 状态 | 方向 | 变更项编号级 | 原因 | 对端需求份回写 |
| --- | --- | --- | --- | --- | --- |
| D-CHA-09 | done | 设计→需求 | 回流节 / 基线符合性结论 / UI-CHA-10 | 用户新增诉求，按 I-4.2 先文档后实现 | spec.md F-8 能力⑦、AC-22、F-9/AC-6、F-CHA-08 |

### 20261109_sleep-offline-play-guard 回流节（设备离线起播封锁 · 用户拍板「按 A 执行」并逐项定口径）

- 方案：起播入口封锁——判定同源 `device` 分区 `online === false`（仅明确离线态，未知态不禁用）。`SleepScreen` 装配层把 `deviceOffline` 下传 `SleepNowPlayingBar` 新 prop `controlsDisabled`（播放/暂停与停止钮 `Pressable disabled` + 灰化样式）；`onTogglePlay` / `onStop` 离线时 no-op（双保险，请求不发出）；`onPickNoise` 离线走登记模块新降级写入口 `selectSleepNoise`（仅写 `noise`、不置播放态、不发请求），在线走既有 `setSleepNoise` + 请求路径不变；自动停止经既有 `stopSleep()` 写入口在 `deviceOffline` 变化时执行一次（播放态转停止、remain 重置为当前档总秒数）。
- 写入纪律（INV-2 / INV-3 不破坏）：全部写入经登记模块既有/新增函数（页面零分区直写）；自动停止为状态响应 effect、非定时器（AC-19 页面零定时器口径不破坏）；新增 `selectSleepNoise` 为登记模块纯写入口，机制层冻结契约零改动。
- 样式纪律：禁用灰化经 `opacity` 数值降级 + 去外发光，零色值字面量（tokens 唯一取值表不新增键）；文案零新增键（复用 `sleep.now.offlineHint`）。
- 基线符合性复核（I-5）：已读 `xiaozhi-esp32-mobile/AGENTS.md` 工程特有条款——tokens 唯一取值表、文案经 `t()` 键、状态中心读写、`__tests__/` 配套单测（缺陷驱动补测）、`npx tsc --noEmit` / `pnpm test` 门禁——均满足；该组件无「跨工程基线」小节 `CB-n` 条目，按 I-5 只核对工程特有条款，不阻塞、不新建独立宪法文件。
- 基础设施（I-8.2）：无新增第三方依赖，不触发选型门禁。
- 契约：零端点 / 零分区形状 / 零资源 / 零 DDL 变更；`integration-test.md` 集成点矩阵缺口仍 0（判定与封锁均为同进程分区读 + 渲染/请求判定，非跨单元集成点，由 AC-22 派生单测 + IT-11 断言承接）。

### SPEC 增量日志（20261109_sleep-offline-play-guard · 设计→需求回流）

| ID | 状态 | 方向 | 变更项编号级 | 原因 | 对端需求份回写 |
| --- | --- | --- | --- | --- | --- |
| D-CHA-10 | done | 设计→需求 | 回流节 / 基线符合性结论 / UI-CHA-11 | 用户对已交付离线口径的纠正（禁用起播），按 I-4.2 先文档后实现 | spec.md F-8 能力⑦改写、AC-22 改写、F-9/AC-6、F-CHA-09 |

### SPEC 增量日志（20261108_sleep-chip-layout · 设计→需求回流）

| ID | 状态 | 方向 | 变更项编号级 | 原因 | 对端需求份回写 |
| --- | --- | --- | --- | --- | --- |
| D-CHA-08 | done | 设计→需求 | 回流节 / 基线符合性结论 / UI-CHA-09 | 已交付界面布局口径纠偏，按 I-4.2 先文档后实现 | spec.md F-8 能力表 ③④、AC-20/AC-21、F-CHA-07 |

### SPEC 增量日志（设计→需求回流）

| ID | 状态 | 方向 | 变更项编号级 | 原因 | 对端需求份回写 |
| --- | --- | --- | --- | --- | --- |
| D-CHA-01 | done | 设计→需求 | 三端真实链路方案 / DEC-1~6 / 基线门禁结论 | 用户纠偏口径落地：集成测试须真实三端，不以 sim / 契约对拍顶替 | spec.md F-8 口径、新增 F-9（AC-1~8）、验收原则 |

### 变更日志追加

| 轮次 | 变更 | 关联 |
| --- | --- | --- |
| 2026-11-08（三端真实联调纠偏回流） | 新增本节：方案之纲、架构结论、三端进程与证据、基线符合性、复杂度举证、增量日志；子工程表不变 | 需求 `20261108_sleep-real-e2e`、spec.md F-9、IP-9/IP-12/IT-12 |

## CHK/DEC 答复结论回写（2026-11-08 · 设计出口卡点闭环）

用户于 `checklists.md` 本需求分节逐条答复 CHK-1~7 / DEC-1~6；结论已回写需求份与设计份，确认区分节按门禁删除（回写即删、不留闭环留痕）。

| 项 | 答复 | 回写落点 |
| --- | --- | --- |
| CHK-1 | 播放时下发主题、播放中改主题自动下发、未播放不自动下发；定时要实现且睡眠时间由服务端控制 | spec.md F-9/AC-9、AC-10 与本期不做项；data-model.md §7.2；server-api.md §1.7；integration-test.md IT-12 |
| CHK-2 | 单元测试用 sim，集成测试必须串通全链路、用真实数据 | spec.md F-9 本期不做项；integration-test.md IT-12 装配同构声明 |
| CHK-3 | 砍掉其余场景，只留两个验证用，都要求有真实 `manifest.json` | spec.md F-9/AC-11；server-api.md §1.7；data-model.md §7.4；integration-test.md IT-12 |
| CHK-4 | 按推荐（真实上行帧 + 状态迁移为主判据，送显计数为增强） | 原设计份不变 |
| CHK-5 | 打通登录、要求先登录、必须使用真实场景；**不采白名单豁免** | server-api.md §1.8；embedded2-api.md §4；spec.md F-9/AC-12 |
| CHK-6 | 要自己启动真实环境 | spec.md F-9/AC-8；quickstart.md §8；integration-test.md IT-12 |
| CHK-7 | 按推荐（运行期注册/登录 + 绑定接口，凭据环境变量注入） | 原设计份不变 |
| DEC-1~5 | 按推荐（新端点统一响应体 / app WS 回填 / pytest 编排 / 只改 `vision_explain` / 绑定走真实接口） | 原设计份不变 |
| DEC-6 | **测试进程拉起服务**（改判） | 架构结论 #6；quickstart.md §8；integration-test.md IT-12 |

### 变更日志追加

| 轮次 | 变更 | 关联 |
| --- | --- | --- |
| 2026-11-08（设计出口卡点闭环） | 按 13 条答复回写：新增 AC-9~12、架构结论 #5/#6 改写、新增 #8/#9、主题三态与服务端定时入契约、两场景与登录打通入契约、测试进程自启动环境；契约冻结 | 需求 `20261108_sleep-real-e2e`；`changes.md` 置设计冻结；`loop-state.json` openBatch 置 frozen |
| 2026-11-09（SLEEP-CHA-1 NVS 键长防回归改名） | 数据模型三键改名：`sleep_brightness`→`sleep_backlight`、`sleep_auto_enter`→`sleep_autoenter`、`sleep_theme_slot`→`sleep_slot`——三旧键各 16 字符超 ESP-IDF NVS 键名上限 15 字符，真实 NVS 读写必败（`SaveConfig` 不查返回值 ⇒ 亮度/自动进入静默不持久；翻槽重启回 0），host 桩存储不校验键长故单测未拦截；新键 ≤15 字符、`static_assert` 编译期防回归、旧键零写入零迁移。机制/链路/AC 零变更 | 缺陷排查（20261109 亮度调节失败与只读问题）；`data-model.md` §4、`integration-test.md` IP-10 链路与条件项、`-api.md` 下发/加载链、`sleep_app.cc` / `sleep_themes.h` |

### 变更记录补充（2026-11-08 实现暴露缺口回改）

- 按取证结果取消「设备端业务代码零改动」，架构结论新增 #10；`embedded2-api.md` §4、`server-api.md` §1.8、`integration-test.md` IT-12 断言⑫、`quickstart.md` §8 同步。属实现前 SPEC 回改，未动实现代码。

## 20261110_sleep-playback-controls 设计回流（播放态控制修正 · 设计冻结待确认）

- 状态机（服务端 `conn.sleep_state.state`）：`stopped` / `playing` / `paused` 三态。`playing --暂停--> paused --恢复--> playing`；两态任一 `--终止--> stopped`。暂停与恢复**共用同一泵实例**（`SleepMusicPump.pause()/resume()` 原生支持，转码循环挂起且 ffmpeg 随管道写满自然阻塞可续），不重建泵、不 seek、不重发 `self.sleep.start`。
- 服务端端点改造：
  - `POST /xiaozhi/app/sleep/play {playing:false}` 由「转 `handle_app_stop`」改为**真暂停**：`pump.pause()` + `_cancel_timer` + `state=paused` + `_push(playing=False)`（不带 `remain`）。`{playing:true}` 且存在 paused 泵时 `pump.resume()` + 按 `remain` 重建 `_timer_fire` + `state=playing` + `_push(playing=True)`；无泵时沿用既有起播链路。
  - `POST /xiaozhi/app/sleep/noise` 播放态下复用 `handle_app_play` 起播链路（重发 `self.sleep.start` 含 `manifest/theme_pack_url/list_url`、换泵）；非播放态维持只映射不下发。
  - `POST /xiaozhi/app/sleep/stop` → `_real_stop` 保持停泵 + MCP `self.sleep.stop` + 取消计时；推帧由 `remain=0` 改为 `remain=当前档位总秒数`（终止按 AC-6 重置，不再把暂停/终止混为「清零」）。
  - `POST /xiaozhi/app/sleep/theme` 播放态改主题：既有 `update_sleep_theme` 推包 URL 保留，补一次真实下发结果校验；未播放维持只记录。
- 计时：`_TIMER_TASKS` 在暂停时取消并记录 `remain`（服务端为唯一计时真源），恢复时按 `remain` 重建任务；终止时取消且不重建。`minutes=0`（持续播放档）不建计时任务。
- 移动端（`SleepScreen.tsx` + `sleep/state.ts`）：点击前读分区快照 → 本地写入 → 统一请求封装 → **失败态响应体**时以快照回滚分区并置屏内错误提示（`sleep.error.*` 文案键，与离线提示同区域、优先级：离线 > 请求失败）；成功态不再额外写分区，以服务端 `sleep` 推帧回填为准。暂停/恢复按钮文案与 `playing` 绑定；终止按钮独立。
- 不变量：`sleep` 分区形状与 `SLEEP_API_PATHS` 路径登记零变更；app WS `sleep` 帧字段集合零新增（仅语义收紧）；设备端 `self.sleep.*` 协议零变更；AC-22 离线守卫口径不变；页面零定时器 / 零分区直写（INV-2/INV-3）不变。
- 顺序铁律：用户确认本设计后，先落按 AC 派生的单测与 IT-13，再改实现；不得先写实现码。

## 20261117_sleep-converge-real 设计回流（档位收敛到真实场景 id + 删屏幕主题子屏 · 设计中）

- 一句话方案：把移动端睡眠页主题/白噪音 UI 档位从「四档/六档 + 暂定映射」收敛为服务端真实清单的两个场景 id `rain`/`fireplace`，取消映射层使 UI id = 请求体值 = 回填值（名实一致、不跳回），并删除「屏幕主题」入口与 `SleepTheme` 子屏；server / embedded2 零改动。
- 关键结论（用户拍板取向 A + 连入口删子屏；夹带决定「档位用真实场景 id」经方案预览批准）：
  - 根因：设备端「主题包≡场景包」，服务端清单仅两真实场景（`rain`/`fireplace`，各一 `manifest.json` 与真实音源），而 UI 给四档主题（前三档全映射 `rain` ⇒ 视觉等价「一个背景」）、六档白噪音（其余四档无音源）；`toRealSceneId` 收敛后服务端推 `noise=rain|fireplace`，回填守卫把 forest/wave 覆盖成 rain、cafe/purr 覆盖成 fire ⇒「跳回默认」。
  - 收敛后：`SLEEP_THEME_IDS`/`SLEEP_NOISE_IDS` 均收敛为 `['rain','fireplace']`；删 `SLEEP_THEME_SCENE_MAP`、`toRealSceneId`；`requestSleepTheme`/`requestSleepNoise` 请求体直接用档位 id；`applySleepEvent` 回填去掉 `fireplace→fire` 归一（id 即 `fireplace`）。
  - 删子屏：`nav/registry.ts` 删 `SleepTheme` 行与屏数回退（CHK-1 定稿：同步回退 `moecat-app` 屏数文档——`data-model.md` §7 表删行与计数 26→25 项、`xiaozhi-esp32-mobile-ui.md` §1.3.1/MC-1/MC-2 与 `spec.md` F-2/AC-50 套外壳计数 21→20 屏、`integration-test.md` IP-13 断言计数同步，各自追加变更记录；存量违规文件 `moecat-app/specify/xiaozhi-esp32-mobile-api.md` 按 moecat-app 20261110 冻结口径零改动）、删 `SleepThemeSettingsScreen.tsx`、`SleepScreen.tsx` 去 `onScreenTheme`、`SleepThemeCard.tsx` 去「屏幕主题」胶囊、i18n 去 `screenTheme`/`screenTitle`/`screenHint`、封面资源保留两场景其余退役。
  - 显示名（CHK-2 定稿）：档位显示名用场景语义中文名、经文案键映射（id 解耦）——主题「雨夜/暖光」（`sleep.theme.rain`/`sleep.theme.fireplace`）、白噪音「雨声/壁炉」（`sleep.noise.rain`/`sleep.noise.fireplace`）；旧档位名与旧键（`star/moon/minimal/breath`、`sleep.noise.fire` 等）随档位收敛退役。
- 数据流与落点：仅 `xiaozhi-esp32-mobile/src/moecat/sleep/`（`state.ts` / `SleepThemeCard.tsx` / `SleepNoiseCard.tsx` / `SleepScreen.tsx` / `index.ts` / `i18n-entries.ts` / `locales/{zh,en}.ts` / `nav/registry.ts`）及其单测/IT-11 界面装配回归；`data-model.md` §7 档位合法集、`xiaozhi-esp32-mobile-ui.md` §1~§6.4、`integration-test.md` 2026-11-17 节同步。
- 基线符合性门禁（I-5）：核对宿主 `AGENTS.md`（分支命名 `xiaozhi-esp32-{组件spec名}`、worktree 平级、`xiaozhi-esp32-sleep` 同名分支历史已合并故新建）、`xiaozhi-esp32-mobile/AGENTS.md`（RN 0.86 三端、状态中心分区、零色值/零文案字面量、字体与导航机制）——仅移动端改、不触 mechanism 冻结契约；三者无「跨工程基线」小节，按 I-5 只核对工程特有条款。**本需求零 DDL、零 vp-config**（workspace 规则「自建表、禁用 VP 实体配置」），不新增实体/字段/视图/字典/菜单，不触发 vp-config 前置查询，实现期亦禁调。
- 复杂度/自研举证：删映射层、收敛常量集、删子屏均为删减/简化，未引入第三方基础设施、未自研新机制，无需 DEC 选型对比（档位 id 口径已由方案预览批准）。
- 本期不做（升级条件）：服务端场景清单扩容（新增真实音源/主题包后按 `20261112` DEC-S2 升级条件的另一条路径重对齐，本期不扩容）；设备端主题包改动（固件侧本轮零改动）；像素级视觉校准（⑥ UAT）。
- 状态：CHK/DEC（CHK-1~2 / DEC-1~2）已全部裁定闭环（2026-11-17 用户「checklist都按推荐做」，结论已回写本节与需求份）；设计冻结待用户 7c 二次确认，确认前按 I-4.2 严禁进 ③ IMPLEMENT。

### SPEC 增量日志（20261117_sleep-converge-real · 设计→需求回流）

| ID | 状态 | 方向 | 变更项编号级 | 原因 | 对端需求份回写 |
| --- | --- | --- | --- | --- | --- |
| D-CHA-11 | pending-impl-sync | 设计→需求 | 本回流节 / 基线门禁 / UI-CHA-12 / DM-CHA-04 / TC-CHA-02 | 用户对已交付档位口径纠正（收敛真实能力 + 删子屏），按 I-4.2 先文档后实现 | spec.md F-8 能力表 ③④、AC-7~12、AC-28、F-CHA-10 |

## 20261127_sync-sleep-pause 设计增量（用户暂停意图端到端同步 · 待 7a 裁定）
- 设计触发点：`spec.md` F-10/AC-1~AC-6（F-CHA-11）；反向影响面：F-2 睡眠音频避让、F-5 上报通道、F-8/F-9 播放控制链路、设备端呈现层自动恢复入口。
- 方案之纲：服务端在移动端口径上新增「先下发设备、再联动本地泵与推帧」的时序；设备端在 `SleepApp` 增加会话级用户暂停态位与两个 user_only MCP 工具，暂停原因参数化（`pause` vs `wake`）；设备端自动恢复入口统一查询用户暂停态位，置位时早退、不恢复音频/表盘、不上报 playing。不改数字人组件契约，不新增 NVS 键与迁移。
- 后台联动：服务端 `_handle_sleep_state_changed` 对设备上报的 `playing/resume` 在用户暂停态期间不再触发泵续播（依据：用户意图权威高于设备呈现层自动恢复）；实现细节落 `server-api.md` §1.11 与 tasks。
- 基线门禁：复核三子工程 AGENTS.md 工程特有条款（server 异步优先/配置驱动/DDL 纪律；embedded2 分层 main→board→framework、注释中文；mobile 唯一网络出口）通过；本需求无实体/字段/视图/字典/菜单变更，不触发 vp-config 前置查询；无自研基础设施。
- 变更记录：`20261127_sync-sleep-pause` 新增本回流节（D-CHA-12；对端 `spec.md` F-CHA-11、`xiaozhi-esp32-embedded2-api.md` §1.20、`xiaozhi-esp32-server-api.md` §1.11、`integration-test.md` IP-14）。
- 7a 裁定留痕（2026-11-28 用户「确认」全按推荐）：D-CHA-13 / done——CHK-1 内存态不持久化、CHK-2 停表盘动画、CHK-3 reason 区分、DEC-1 两专用工具、DEC-2 先设备后泵时序、DEC-3 用户暂停态位统一拦截；结论均已在初稿按推荐落位，checklists 分节删空移除。
