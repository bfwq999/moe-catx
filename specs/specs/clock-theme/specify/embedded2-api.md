# 接口设计：embedded2 子工程（现状）

- 契约来源：本文件即 embedded2 接口契约的定义处（DDL 与容器格式看 `data-model.md`）
- 宪法符合性：通过（只写「怎么做」；依赖方向 `main → board_<x> → framework` 未被突破，框架与板级零改动）
- 分层：对外契约见 §1（全部落 `main/clock/`）；代码落点（文件结构）见 §0.1；内部模块边界见 §3

## 0.2 圆形有效区契约（本轮新增，AC-19）

- 面板事实：目标板为 2.1" 360×360 **圆形** TFT（GC9B72，`board-moe` 规格）；360 设计基准与 `clock_viewport.h` 的 `kDefaultDesignSize=360` 不变，CLKP 容器与打包工具零改动。
- 有效区：以 360×360 画面的**内切圆**为圆形有效区（圆心 `(180,180)`、半径 `180`）；有效区外像素不绘制、不产生残帧或动态层写入。
- 安全区：时间 / 日期 / 星期文本盒与动态遮罩的作用域须落在安全半径内（默认取 `0.8 × 180`，具体像素值由 `data-model.md` §2 布局缺省坐标约束）；越界坐标按缺省居中回落，不做缩放。
- 送显纪律不变：自持 RGB565 画布 + 脏区带状写入 + 子矩形送显；圆形裁切在合成阶段完成，不新增板级接口、不改框架。
- 验证：QEMU 捕获通道断言「有效区外像素与背景一致、有效区内有底图与文字」，见 `quickstart.md` §0 与 `integration-test.md` IP-7。

## 0. 契约分层与代码落点

- **对外契约**：`app::ClockApp`（供应用装配与生命周期编排）、`app::ClockTheme`（供饮品.exe更新流程消费）、`app::IClockRenderer`（渲染内核宿主可编译接口）。其余一律内部模块。
- **内部模块**：容器读取、JPEG 解码封装、动态层绘制、文本绘制——非契约，随实现微调不触发跨子工程评审。

### 0.1 功能代码文件结构（代码落点）

> 本节列本功能在 `xiaozhi-esp32-embedded2/` 的**代码落点**（as-built，2026-10-27 逐文件核对）；标注约定：`★` = 本需求新增/修改，其余为复用不改动。接口契约见 §1；本节非对外契约，变更不触发跨子工程评审。

```text
xiaozhi-esp32-embedded2/
├── main/
│   ├── clock/                          ★ 本需求新增（整目录）
│   │   ├── include/
│   │   │   ├── clock_app.h             ★ §1.1~§1.5 生命周期契约（app::ClockApp）
│   │   │   ├── clock_theme.h           ★ §1.6~§1.8 主题契约（app::ClockTheme）
│   │   │   ├── clock_face.h            ★ §1.9 合成内核（header-only，inline 实现）
│   │   │   ├── clock_text.h            ★ §1.10 文本绘制声明
│   │   │   ├── clock_container.h       ★ 容器头/条目表/CRC32（header-only，§3，纯逻辑）
│   │   │   ├── clock_layout.h          ★ JSON 路径取值（header-only，§3，纯逻辑）
│   │   │   ├── clock_viewport.h        ★ 视口映射与星期推导（header-only，§3，纯逻辑）
│   │   │   ├── clock_updater.h         ★ §1.11 更新契约（§1.11b 日更入口 `FetchDailyToday`）
│   │   │   ├── clock_theme_field.h     ★ §1.12 动作判定（header-only，零 IDF 依赖）
│   │   │   ├── clock_lifecycle.h       ★ §1.13 判据内核（header-only，零依赖：装载决策/默认主题回落/暂停交还/交还后重建/判进去/日更触发/今日地址解析/入口地址推导；设备侧与 host 测试共用同一份）
│   │   │   ├── clock_timezone.h         ★ §1.13b 时区设置契约（header-only，零 IDF 依赖：动作判定 + `TZ` 字符串构造 + NVS 落点）
│   │   │   └── clock_default_theme.h   ★ §1.14 内置默认主题字节数组声明（`kDefaultThemeBytes`/`kDefaultThemeSize`）
│   │   ├── clock_app.cc                ★ §1.1~§1.5 实现（EventBus 订阅网络事件、画布/底图 SPIRAM 分配、渲染任务与脏区送显）；§1.13b 启动时读 NVS `timezone_offset` 应用默认/`TZ`、下行消息分流新增 `self.device.set_timezone` 命中转 `ApplyTimezone`
│   │   ├── clock_theme.cc              ★ §1.6~§1.8 实现 + JPEG 解码封装（esp_jpeg_dec→RGB565，§2.1 调用链）
│   │   ├── clock_text.cc               ★ §1.10 实现（逐像素取样表双线性取色，复用 display_font 矢量字形）
│   │   ├── clock_updater.cc            ★ §1.11 实现（复用 framework Http 门面；沿用数字人主题更新纪律——下载不持文件锁、4KB 分块写盘）；§1.11b 日更：先 `GET /xiaozhi/clock/today` 解析今日地址，再复用同一下载链路（20261109_device-http-auth 起：HTTP 经 framework `AuthNetworkInterface` 包装自动携带设备凭证，clock_updater 侧零鉴权代码——today 401 缺陷随之修复）
│   │   ├── clock_timezone.cc            ★ §1.13b 实现（setenv/tzset + NVS 读写 + 钟面重渲触发）
│   │   └── clock_default_theme.cc      ★ §1.14 内置默认主题字节数组本体（rodata，52.9KB，**自动生成勿手改**；生产者 `xiaozhi-esp32-scripts/make_clock_assets/make_default_theme.py`）
│   ├── include/application.h           ★ 修改（L19 include；L163 `UpdateClockTheme(url)` 转发 `ClockApp::UpdateTheme`；L190 `clock_app_` 成员）
│   ├── application.cc                  ★ 修改（L105 `SetApp`、L112 `Init()`、L115 `app_manager_.Register(app::kClock, &clock_app_)` 挂回应用管理器）
│   ├── xiaozhi/xiaozhi_app.cc          ★ 修改（L39 include；L257~266 下行主题消息按 §1.12 动作分流——命中转 `UpdateClockTheme`，空 action 仍归数字人通道；§1.13b 新增 `self.device.set_timezone` 动作分流）
│   ├── xiaozhi/include/xiaozhi_theme_field.h
│   │                                   复用：下行报文 URL 提取（不改动）
│   ├── CMakeLists.txt                  ★ 修改（L90~94 登记 clock 四个 .cc 源；L128 INCLUDE_DIRS 增 `clock/include`；`main/clock/` 目录本身不建独立 CMakeLists）
│   └── assets/clock/
│       └── KEEP.md                     目录占位：出厂**不烘焙**主题文件（`data-model.md` §4.1），保留本文件以确保只读 littlefs 里 `/assets/clock/` 目录存在（运行期不得新建目录）
├── components/framework/
│   ├── device/display.h                复用：带状绘制原语与子矩形送显 `FlushFrameRect`（L46 起、L63，不改动）
│   └── display_font/                   复用：矢量字形门面 `display_font.h`（不改动）
├── test/clock/                         ★ 本需求新增（host 纯逻辑单测，独立 CMake 工程）
│   ├── CMakeLists.txt                  ★ 新增
│   ├── test_clock_container.cc         ★ UT-1~UT-7
│   ├── test_clock_layout.cc            ★ UT-8~UT-10
│   ├── test_clock_viewport.cc          ★ UT-11~UT-13、UT-35、UT-36
│   ├── test_clock_text.cc              ★ UT-14~UT-18
│   ├── test_clock_face.cc              ★ UT-19~UT-25
│   ├── test_clock_theme_field.cc       ★ UT-26~UT-28
│   ├── test_clock_app.cc               ★ UT-32~UT-34、UT-42、UT-45（host 集成层，判据内核 `clock_lifecycle.h`）
│   ├── test_clock_updater.cc           ★ UT-29~UT-31、UT-43、UT-44、UT-51、UT-52（host 集成层）
│   ├── test_clock_pack_roundtrip.cc    ★ IT-7 / UT-40 消费侧（真实 `clock_container.h` 解析）
│   ├── test_clock_timezone.cc           ★ UT-53~UT-55（§1.13b TZ 字符串构造 + NVS 落点 + 越界忽略，host 纯逻辑）
│   ├── gen_pack_fixture.py             ★ IT-7 / UT-40 生产侧（真实 `pack_container`）
│   └── run_pack_roundtrip.cmake        ★ IT-7 串联脚本（生产者 → 消费者，由 ctest 调用）
└── 各板板级实现                        复用：带状写入与子矩形送显已具备（不改动）
```

- **落点纪律**：
  1. 契约实现集中在 `main/clock/` 的 `.cc`（clock_app / clock_theme / clock_text / clock_updater / clock_default_theme）；纯逻辑模块（container/layout/face/viewport/theme_field/lifecycle）一律 **header-only + inline**，不产 `.cc`、不挂固件源列表，由 `test/clock/` host 工程直接包含编译——依赖方向 `main → framework` 不变，框架与板级零改动。`clock_default_theme.cc` 是唯一的**数据型** `.cc`（字节数组，rodata），不含逻辑。
  2. 应用装配增量全部落既有文件：`application.h/.cc`（成员 + 生命周期注册）、`xiaozhi_app.cc`（下行消息分流），不新建装配文件。
  3. 源登记集中在 `main/CMakeLists.txt`（SOURCES + INCLUDE_DIRS），`main/clock/` 不设目录级 CMakeLists。
  4. 横切能力一律复用既有实现（`framework::Http`、`display_font`、`device/display.h` 带状原语、EventBus、文件互斥纪律），本功能不改其代码。
- 变更记录：
  - 20261027_rebuild-clock-theme 按规范补 as-built 代码文件结构：逐文件核对落点——纠正原清单三处失实（`clock_face.cc`/`clock_container.cc` 实为 header-only，无独立 `.cc`；`assets/clock/KEEP.md` 未落地，实际仅 `clock.bin`），补入漏列的 `clock_layout.h`/`clock_viewport.h` 与 `xiaozhi_app.cc` 修改点
  - 20261028 收敛轮（CONVERGE）：新增 `clock_lifecycle.h`（判据内核，DEV-7）与 `clock_default_theme.h/.cc`（内置默认主题 rodata）；`assets/clock/` 按 `data-model.md` §4.1 改为只留 `KEEP.md` 占位、不再烘焙 `clock.bin`；`test/clock/` 补三个 host 集成测试文件与往返串联脚本；`clock_theme.cc` 由「7 份 DayLayout + `bg/%d`/`anim/%d`」回归为单份顶层布局 + `bg`/`anim`；`clock_updater.cc` 补 §1.11b 日更入口
  - 20261027_pause-release-heavy（用户纠正回流，`spec.md` 同源 round）：交还大块资源的**主触发点**由「外部内存交还请求」改为「离开前台的 `Pause`/`Stop`」——§1.3 扩为「停写屏 → 等渲染任务退出 → 就地交还」，并规定任务未退出时保留资源不释放（禁止带着在写的画布释放）；§1.4 由「外部调用的独立方法」改述为「生命周期与更新覆盖共用的交还动作」，明确三处调用方，且释放时须一并复位「当日已解码」标志（否则重新装载后会复用空底图）；§2.1 停止条件、§2.3 新增「交还时机」行同步；同日按用户要求将本节由 §3.1 前移至 §0.1（目录结构放前面）

## 1. 对外契约接口

### 1.1 `ClockApp::Init()` —— 订阅一次性资源并建立周期 [覆盖 AC-1, AC-4] [稳定性：换代不回归]

- 入参：无
- 出参：`esp_err_t`（`ESP_OK` = 订阅成功）
- 失败语义：事件订阅失败 → 返回错误码并由调用方决定是否降级；**不得抛异常、不得重启**
- 兼容策略：方法签名与返回语义与旧钟表应用一致（应用管理器只依赖四个生命周期方法 + 状态查询）
- 处理逻辑：
  1. 订阅网络链路事件（用于一次性校时）；
  2. 订阅本组件的主题更新消息类型（提取地址与动作名）；
  3. 返回，`Init` 阶段**不得**读取任何主题资源（板级尚未就绪）。

### 1.11b `ClockUpdater::FetchDailyToday()` —— 每日零点拉取今日主题 [覆盖 AC-16, AC-17, AC-18] [稳定性：新增]

- 入参：无（取本地时区的当日日期）
- 出参：`esp_err_t`（受理/调度结果；不等于拉取是否成功）
- 触发条件：**本地时区跨过 00:00 且系统时间已校时**（未校时不触发，避免错误日期取错主题）；由 Web 校时后的统一时钟/定时器事件驱动
- 失败语义：离线 / 网络错 / 服务端错 / 超时 → 保持当前正在呈现的主题不变，仅记录一次失败，不得黑屏、空白或退回无画面；与 §1.11 共用同一把「判进去」锁，更新在跑则本次跳过
- 处理逻辑：
  1. 判进去（已有获取流程在跑则跳过，AC-13 口径）；
  2. 向服务端请求今日主题地址（服务端按节假日>星期>默认解析，见 `xiaozhi-server-api.md` §1.4）；
  3. 下载 → 整包校验 → 释放已装载资源 → 改名覆盖 `/assets/clock/clock.bin` → 重新装载；
  4. 呈现新取到的今日主题，**若此前显示的是内置默认主题则被其覆盖**（AC-16 / AC-18）。
- 注意：本函数只负责取回并呈现，**不在设备侧做星期或节假日判断**。

### 1.2 `ClockApp::Start()/Resume()` —— 进入前台 [覆盖 AC-1, AC-3, AC-14] [稳定性：契约不变]

- 入参：无
- 出参：`esp_err_t`
- 失败语义：外部主题装载失败 → 改用内置默认主题呈现并返回成功（AC-4，不再退化为纯文本钟面）；两条来源都不可用 → 记录一次失败并保持静止，不崩溃；渲染任务创建失败 → 记录一次失败并保持静止，不崩溃
- 兼容策略：与应用管理器的既有四个生命周期方法同名同义
- 处理逻辑：
  1. 置「处于前台」标志（幂等：已在前台则早返回）；
  2. 惰性装载主题：首次进入才读取容器并解析布局——**外部容器装载失败（文件不存在 / magic 不符 / 版本不符 / 条目越界 / 缺必要条目 / 布局缺键）时改为装载内置默认主题**，装载成功与否都不崩、只在首次失败时记一次告警（两条路都不通才算降级，此时保持静止画面，不崩溃）；
  3. 解码固定底图到画布（同一张不重复解码）；
  4. 起渲染任务；立即合成并推送一帧，不等第一个周期到点。

### 1.3 `ClockApp::Pause()/Stop()` —— 离开前台并就地交还大块资源 [覆盖 AC-14] [稳定性：契约不变]

- 入参：无
- 出参：`esp_err_t`
- 失败语义：任务已停 → 幂等返回成功；渲染任务在等待窗口内未退出 → **保留资源不释放**并记一次告警（宁可本轮不交还，也不得带着仍在写的画布释放）
- 处理逻辑：
  1. 清前台标志与运行标志 → 停止一切写屏（不得有残留写入）；
  2. 等渲染任务自行退出（句柄由任务在退出前自行置空，等待上限 200ms）；
  3. 任务已退出 → 就地执行 §1.4 的交还动作，使非前台期间不再占用 PSRAM。

### 1.4 `ClockApp::ReleaseHeavyResources()` —— 交还大块内存（生命周期与更新覆盖共用） [覆盖 AC-14, AC-15] [稳定性：契约不变]

- 入参：无
- 出参：无
- 失败语义：未装载时为空操作；重复调用幂等
- 处理逻辑：释放已解码底图、动态遮罩与补丁、画布；**把「已尝试装载」与「当日已解码」标志一并复位**，使下一次进入前台会重新装载容器并重新解码当日底图（既不得因只尝试一次而永久降级，也不得复用已被释放的空底图）。
- 调用方（三处，前两处为主）：
  1. `Pause()/Stop()`（§1.3）——**主路径**：离开前台即交还，不再依赖外部另发一次请求；
  2. 更新 / 日更覆盖正式路径前的旧资源交还（§1.11 步 4）——**仍在前台、无 Pause 可挂**，必须先放掉旧容器句柄再改名覆盖；
  3. 画面接管者对已暂停前台的幂等补调（数字人 `App::EnterDigitalHuman`）——此时 §1.3 已交还过，本调用为空操作。

### 1.5 `ClockApp::State()` —— 归属状态 [覆盖 AC-14] [稳定性：契约不变]

- 入参：无
- 出参：该应用对应的界面态（与既有状态迁移一致）
- 失败语义：无

### 1.6 `ClockTheme::Load(path)` —— 装载主题容器 [覆盖 AC-4] [稳定性：契约不变]

- 入参：`path:string`（资源分区内的容器路径）
- 出参：`bool`（是否装载成功）
- 失败语义：文件不存在 / magic 不符 / 版本不符 / 头校验不符 / 条目越界 / 缺必要条目 → 返回 false，**不改变当前已装载内容**
- 处理逻辑：
  1. 读头并校验 magic 与版本；
  2. 校验前 24 字节头校验值；
  3. 读入条目表并逐项核对偏移与长度不越界；
  4. 读取并解析 `layout`（`layout` 为必需条目，缺失即判装载失败）；
  5. 记录容器句柄；此步**不**扫描整包 CRC（整包校验在下载更新侧进行，装载侧避免长时间阻塞）。

### 1.7 `ClockTheme::ReadEntry(name, out)` —— 按名惰性读取 [覆盖 AC-4, AC-10] [稳定性：契约不变]

- 入参：`name:string`（条目名）；`out:byte*`
- 出参：`bool` + 写入字节数
- 失败语义：条目不存在 / 长度不符 / 条目标称 CRC 不符 → 返回 false
- 处理逻辑：查表 → 定位于偏移 → 读载荷 → 逐条 CRC 校验 → 拷贝。

### 1.8 `ClockTheme::Unload()` —— 释放常驻 [覆盖 AC-15] [稳定性：契约不变]

- 入参：无；出参：无
- 处理逻辑：释放布局解析结果与任何缓存的载荷；幂等。

### 1.9 `ClockFace::RenderFrame(now_ms)` —— 合成一帧到画布（纯逻辑） [覆盖 AC-6, AC-8, AC-9, AC-10] [稳定性：契约不变]

- 入参：`now_ms:uint32`（毫秒，用于相位推进）；画布与其尺寸由构造时给定
- 出参：脏区矩形（本次实际改写的区域；无动态且文本未变时返回空矩形）
- 失败语义：底图为空 → 返回空矩形（不绘制）；动态条目读取失败 → 该层按无动态处理并**只告警一次**，不得刷屏
- 处理逻辑（**严格顺序，不得调换**）：
  1. 把固定底图整块拷入画布（背景基线，保证每帧从干净状态起）；
  2. 依次绘制动态层：先发光，再热气，最后眨眼补丁（顺序决定观感，与参考一致）；
  3. 叠加时间、日期与星期文本（始终处在动态层之上，永不被染色）；
  4. 汇总本帧改动区域返回给调用方用于脏区送显。

### 1.10 `ClockText::Draw(layout, tm)` —— 文本绘制 with 渐变 [覆盖 AC-5, AC-6, AC-7] [稳定性：契约不变]

- 入参：布局；本地时间结构体（含本地星期推导）
- 出参：无（直接写画布）
- 失败语义：未校时 → 写占位串（与时间串等宽，布局不跳动）；取样表缺失 → 用布局兜底纯色
- 处理逻辑：
  1. 取时间行、日期行与星期行的格式串（时分、月日、本地星期如「周一」）；未校时替换为等宽占位串；
  2. 逐个字符：取矢量字形位图 → 按步进推进笔位 → 逐像素 alpha 合成，**颜色取该像素在取样表上的双线性插值**（同一字符内颜色连续）；
  3. 冒号与斜杠用各自的窄步进。

### 1.11 `ClockUpdater::Update(url)` —— 主题更新 [覆盖 AC-11, AC-12, AC-13] [稳定性：契约不变]

- 入参：`url:string`（下载地址）
- 出参：`bool`（是否受理成功，不等于完成时是否成功）
- 失败语义：空地址 / 已在更新中（含日更流程占用同一把锁） → 返回 false；下载失败 / 校验失败 / 超限 → 保持当前主题、记录一次失败
- 处理逻辑：
  1. 判进去（已有更新在跑则拒绝，AC-13）；
  2. 后台下载到临时文件（单次上限 1 MiB，超限即失败）；
  3. 整包 CRC 校验；失败则删临时文件并结束；
  4. 通知前台应用释放已装载资源；
  5. 改名覆盖正式路径；
  6. 重新装载并解码固定底图 → 立即呈现（新包不可用则回落内置默认主题）。

### 1.12 更新动作判定 `clock_theme_action_is_update(action)` —— 纯逻辑 [覆盖 AC-11] [稳定性：契约不变]

- 入参：`action:string`
- 出参：`bool`
- 处理逻辑：**仅当显式等于**约定的更新动作名（忽略 ASCII 大小写）→ true；空串与其余动作名 → false。
- 兼容性纪律：既有数字人主题下发把「空 action」也判为更新（既有函数语义），本组件**不认空串**，否则同一条下发会被两条通道同时认领，造成误更新。
- 该函数零平台依赖、可 host 直编（不依赖任何 IDF 头）。

### 1.13 `Device::SetTimezone(timezone_offset)` —— 时区设置（新增 MCP 工具 `self.device.set_timezone`）〔20261114_device-timezone · 覆盖 F-3 AC-30~AC-33〕

- 用途：设备侧认领服务端下发的 `self.device.set_timezone` 动作，按 `timezone_offset`（分钟，东为正）应用时区并持久化；配置界面不归本组件（归 `moecat-me` F-7）。
- 入参：`timezone_offset:int`（分钟，东为正，范围 [-86400, 86400]）。
- 出参：`bool`（是否受理成功）。
- 失败语义：越界/非法 → **忽略并维持既有 `TZ`**（不得崩溃、不得写坏 NVS，AC-33）；NVS 写失败 → 仍应用本次 `TZ`（内存生效）但记录一次失败、下次重启回退默认。
- 处理逻辑：
  1. 校验范围（不在 [-86400, 86400] → 忽略返回 false）；
  2. 由 `timezone_offset` 构造 newlib `TZ` 字符串：`sign = offset>=0 ? '-' : '+'`（POSIX `TZ` 的 offset 是「本地加到 UTC」的取反），`abs` 分钟拆 `hh[:mm]`；如 +480 ⇒ `TZ="UTC-8"`、-300 ⇒ `TZ="UTC+5"`、+330 ⇒ `TZ="UTC-5:30"`；
  3. `setenv("TZ", str, 1)` + `tzset()`；
  4. 写 NVS 键 `timezone_offset`（int32，与启动时读取同一键）；
  5. 若处于钟表界面态 → 立即触发一次钟面重渲（按新时区分解 `localtime_r`）。
- 落地：`main/clock/clock_timezone.h`（★ header-only，§1.13 动作判定 + TZ 构造 + NVS 落点，零 IDF 依赖）+ `clock_timezone.cc`（★ 实现：setenv/tzset + NVS 读写 + 钟面重渲触发）；`clock_app.cc`（★ 修改：启动时读 NVS `timezone_offset` 应用默认/`TZ`、下行消息分流新增该动作命中）+ `xiaozhi_app.cc`（★ 修改：下行消息动作分流新增 `self.device.set_timezone`）。
- 兼容性纪律：沿用既有 xiaozhi 通道（动作名区分），不新增消息类型；与 `self.clock.update_and_reload` 互不误判。

## 2. 跨接口 / 全局流程

### 2.1 呈现主循环（触发源 → 入口 → 终态）

- **触发源**：应用管理器在进入钟表界面态时调用 §1.2（进入前台）。
- **入口方法**：`ClockApp::Start()`。
- **关键调用链**：`Start` → 惰性 `ClockTheme::Load` → `ClockTheme::ReadEntry("bg")` → JPEG 解码到画布 → 合成 `ClockFace::RenderFrame` → 文本 `ClockText::Draw` → 脏区带状写入 → 子矩形送显 → 渲染任务按固定间隔重复「合成—送显」直到 `Pause`/`Stop`。
- **顺序约束**：(a) 必须先 `Load` 再解码底图；(b) 每帧必须从底图快照重画（不得在上一帧结果上累加，否则动态层无限叠加）；(c) 文本绘制必须在动态层之后；(d) 送显必须在整帧合成完成后进行一次。
- **停止条件**：`Pause`/`Stop` 被调用（清标志 → 停任务 → 等任务退出 → 交还大块资源），或渲染任务内部检测到前台标志已清。

### 2.2 更新全局流程（触发源 → 入口 → 终态）

- **触发源**：服务端下行消息到达，按类型分派到本应用的处理器。
- **入口方法**：`ClockUpdater::Update(url)`。
- **关键调用链**：消息到达 → 提取地址 → 动作判定（§1.12，未知动作忽略）→ `Update` 判进去 → 下载到临时文件 → 整包校验 → `ReleaseHeavyResources` → 改名覆盖 → 重新装载 → 解码固定底图 → 呈现新主题（终态：无需重启）。

### 2.3 任务与内存边界（非契约，但为 AC-14/AC-15 的实现依据）

| 项 | 口径 |
| --- | --- |
| 渲染任务 | 单一实例、随进入创建一次、离开即停；周期按 20fps 上限换算 |
| 画布与底图 | 均分配自外部扩展内存（`MALLOC_CAP_SPIRAM`）；禁止用片内内存承载像素 |
| 交还时机 | 离开前台（`Pause`/`Stop`）等渲染任务退出后就地交还；更新/日更覆盖前（仍在前台）再交还一次；两者共用同一交还动作，重复调用幂等 |
| 更新任务 | 后台执行、不得阻塞渲染与刷新；同一时刻仅一个更新流程 |
| 文件访问 | 所有触碰资源分区的访问串行化（走既有文件互斥纪律） |

## 3. 内部模块边界说明（非对外契约）

- `clock_container`：**header-only**（`include/clock_container.h`，全 `inline`）——容器头/条目表解析与 CRC32（纯逻辑，host 直编）。
- `clock_layout`：**header-only**（`include/clock_layout.h`）——手写 JSON 路径取值（无 JSON 组件依赖，纯逻辑，host 直编；单测以取值函数为单位）。
- `clock_face`：**header-only**（`include/clock_face.h`）——动态层绘制与整帧合成（整数/浮点内联运算、零 IDF 依赖，host 直编）。
- `clock_viewport`：**header-only**（`include/clock_viewport.h`）——面板/设计稿视口映射与本地星期推导（纯逻辑，host 直编）。
- `clock_text`：矢量字形取色与 alpha 合成（`clock_text.h/.cc`，依赖既有字体门面 `display_font.h`）。
- `clock_updater`：下载—校验—替换（`clock_updater.h/.cc`，依赖既有 `http.h` 与文件门面）。

### 3.1 功能代码文件结构（代码落点）

见 §0.1（唯一真源，as-built 逐文件清单）。
