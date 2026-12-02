# 跨单元集成测试设计：clock-theme 钟表组件（现状）

> **20261028_specs-rewrite 注记**：按 2026-10-28 版 specify 规范重排为四块结构（分工与边界 / 集成点矩阵 / `### IP-n` 小节 / 本期不做与执行策略）：原 §3 IT 清单并入各 IP 小节；原 §4 单元测试派生登记移除（现行规范不在本份维护单元测试清单，历史版本看 git；存量测试方法名沿用原 UT 编号锚点，可 `grep`）；原 §5 豁免并入「本期不做与执行策略」。服务端解析用例原与 `ClockAppTest` 交还用例撞号 IT-9，现重编号为 **IT-11**（`data-model.md` / `tasks.md` 引用已同步）。内容口径未变。
> 宪法符合性：沿袭 design.md 门禁结论（通过）。
> 端到端运行命令与环境限制见 `quickstart.md`，本份不复述。

## 分工与边界

- **单元测试**：一律从 `spec.md` 每条 AC 就地派生——测试名带 AC 号、`grep` 可定位；本份**不登记、不维护用例清单**（原 U-n/UT-n 派生登记与覆盖对账表已按 2026-10-28 版规范移除，历史看 git）。
- **本份测什么**：跨单元耦合——「设备侧更新流程」与「应用生命周期接管/释放」两类跨模块协作；打包工具 ↔ 设备侧 loader 的生产者—消费者格式契约；移动端→服务端→设备的下发链路；服务端库表 ↔ 磁盘文件一致性。落地为 `*IT` 风格测试类（本组件为 `ClockUpdaterTest` / `ClockAppTest` / `ClockPackRoundtripTest` / `ClockPushFlowTest` 及 server 侧 pytest 用例）。
- **不测什么**：界面观感与真实落库体验（归 ⑥ 用户验收）；单个单元的分支与边界（归单元测试，从 AC 派生）。
- **谁跑**：③ IMPLEMENT 写码与落地；④ CONVERGE 闸门前实跑一次；命令见 `quickstart.md`。
- **参考集覆盖**：渲染确定性用例的底图样本取「纯色底 + 单个 glow 遮罩 + 单个补丁」的合成夹具（非真实美术图）；真实单张美术图构成的出厂包由目标环境运行用例覆盖。
- **层级口径（20261028 收敛轮，DEV-7）**：`ClockAppTest` / `ClockUpdaterTest` 两类原记为目标环境用例，但 `clock_app.cc` / `clock_updater.cc` 依赖 IDF（FreeRTOS 任务、heap_caps、HTTP、文件门面），host 侧无法编译。该轮把**全部判据**收敛到零依赖头文件 `main/clock/include/clock_lifecycle.h`（装载决策 / 默认主题回落 / 暂停交还 / 交还后重建 / 判进去 / 日更触发 / 今日地址解析 / 入口地址推导），设备侧实现与 host 侧测试**共用同一份**；测试文件只把画布、渲染任务、写屏折算成计数替身。因此 IP-1 / IP-2 的用例为 **host 集成层（L1）**，能自动判定；只依赖目标环境的观测项列入「本期不做与执行策略」，转人工验收。打包往返（IT-7）与服务端用例（IT-10 / IT-11）为**真实**跨模块/跨语言集成：前者生产者与消费者均为产品代码，后者使用真实 ORM 与真实打包产物。

## 集成点矩阵（硬门禁：缺口必须为 0）

| IP-n | 单元 A ↔ 单元 B | 靠什么耦合 | 现状 | IT |
| --- | --- | --- | --- | --- |
| IP-1 | embedded2：`ClockUpdater` + `ClockTheme` + 文件/HTTP 门面 | 主题更新全流程（下载→校验→释放→覆盖→重装）多模块串联；失败不留半装载、重复不叠加 | 已覆盖（测试类已回填） | IT-1, IT-2, IT-3 |
| IP-2 | embedded2：`ClockApp` + 应用管理器 + 画布/底图资源 | 应用生命周期接管/释放（离开前台即交还）：进入前台呈现、离开停写屏并就地在 `Pause`/`Stop` 内交还大块资源、再进入重装；单作者写屏、非前台不占大块内存、释放后不永久降级 | 已覆盖（测试类已回填） | IT-4, IT-5, IT-6, IT-9 |
| IP-3 | scripts：`build_clock_theme.py` ↔ embedded2：`ClockContainer`（host 解析） | 打包工具是 CLKP 容器唯一生产者，其输出须被设备侧 loader 原样解析通过（magic/版本/条目边界/CRC/`bg` 单张固定底图存在） | 已覆盖（测试类已回填） | IT-7 |
| IP-4 | mobile：`ClockScreen`+`api.ts` ↔ server：`clock_handler.py` ↔ embedded2：`ClockThemeField` | 移动端 pushClock → server 解析用户/默认设备 → 触发设备侧 update_clock_theme → 设备下载重载全链路；移动端请求拼装、业务码分支、进度轮询终态复位 | 已覆盖（测试类已回填） | IT-8 |
| IP-5 | server：`clock_handler` 今日解析（读 `data/clock/index.json` 的 `packages[]` 内嵌槽位，按 `DM-CHA-01` 索引口径）↔ `data/clock/<theme_id>/clock.bin` ↔ **`handle_download` 响应体** | 索引文件 → 文件 → HTTP：设备绑定包 → 三级优先级解析 → 取主题 `bin_path` → 生成下载地址 → 路由响应字节就是那个容器；解析结果须指向真实存在的合法容器，未绑定包/包内无可用主题时返回错误码而非空地址（设备侧按 AC-17 保持当前主题） | 已覆盖（测试类已回填） | IT-11, IT-12 [← 20261102_clock-download-clkp] |
| IP-6 | server：一次性导入脚本（〔20261108 裁定〕落库流程不采用，`index.json` 直接为运行期真源）↔ `data/clock/` 文件 | `index.json` 即为真源 → 磁盘文件；`bin_path` 指向文件存在且为合法 CLKP、`size_bytes` 与实际一致、被引用的主题不得删除 | 已覆盖（测试类已回填） | IT-10 |
| IP-7 | mobile：`Watch` 屏 ↔ server：`clock_handler` + `t_clock_packages.package_type` ↔ embedded2：`ClockApp` 圆形有效区 | 三端分层链路：上行统一请求封装选 `week`/`normal` 包 → server 按包类型解析并回写绑定 → 设备下载重载并按圆形有效区呈现；另含圆屏像素断言 | 已覆盖（测试类已回填） | IT-13 |
| IP-8 | mobile：`Watch` 屏重写 ↔ 统一外壳头部 ↔ `watch/api.ts` 进度轮询 ↔ server `clock_handler` list/update/progress ↔ `data/clock/` normal 包实例 | §2 契约呈现齐备（预览/开关/列表/角标/进度/超时/banner）+ 屏内零自绘返回 + normal 包可应用 | 本需求新增，已回填（IT-14） | IT-14 [← 20261112_watch-align-themes] |
| IP-9 | mobile：`Watch` 屏重写 ↔ 原型逐元素对齐（圆盘通用 / 自绘卡片开关 / 清单驱动网格 / 三色渐变按钮）↔ server `clock_handler` list（normal 包数动态） | 预览圆盘通用样式 + 两行自绘卡片开关 + week/normal 4 列网格（卡数 == 清单数、不硬编码）+ 三色渐变应用按钮；零款式枚举字段 | 本轮新增，已回填（IT-15） | IT-15 [← 20261113_watch-prototype-align] |
| IP-10 | mobile：`moecat-me` Timezone 屏 ↔ server：`timezone_handler` + `t_devices.timezone_offset` ↔ embedded2：`Device::SetTimezone`（`self.device.set_timezone`） | 移动端保存经统一请求封装上送 → server 落库 + MCP 下发 → 设备应用 TZ + NVS 持久化 + 钟面重渲；上线补发 | 本需求新增，已回填（IT-16） | IT-16 [← 20261114_device-timezone] |

### IP-1 主题更新全流程（下载→校验→释放→覆盖→重装）｜ P1 ｜ `ClockUpdaterTest`（`test/clock`，host 集成层）

- 链路：设备侧收到 update_clock_theme → 下载 → 校验 → 资源释放 → 原子覆盖 → 重装呈现 ｜ [← 20261027_rebuild-clock-theme]
- 真实依赖：host 集成层——判据内核 `clock_lifecycle.h` 为零依赖真实代码；画布/渲染任务/写屏折算为计数替身；下载不可达、超限包体由替身模拟（真实 HTTP 下载转「本期不做」表）。
- 断言（IT-1/IT-2/IT-3，共 5 条）：IT-1 下载地址不可达 → 返回受理后失败、已装载主题内容不变（2 条）；IT-2 包体超过 1MiB → 判失败并删除临时文件（2 条）；IT-3 更新在跑时重复下发 → 第二次被拒绝、不叠加（1 条）。
- 为什么单元测试抓不到：U-9 动作判定与 U-10 判进去逻辑各自单测全绿，但「失败后不留半装载、临时文件清理、重复不叠加」只有把更新流程整链串起来才知道。
- 装配同构声明：测试与生产共用同一判据内核与同一门面接口；仅外部 I/O（HTTP/文件系统副作用）以替身替换并在此声明——不跨命名空间/多租户/会话桶维度，拍平不影响本 IP 结论。

### IP-2 应用生命周期接管/释放（离开前台即交还）｜ P1 ｜ `ClockAppTest`（`test/clock/test_clock_app.cc`，host 集成层，判据内核 `clock_lifecycle.h`）

- 链路：进入前台（装载 + 解码 + 呈现）→ 离开前台（`Pause`/`Stop` 停写屏并就地交还大块资源）→ 再进入前台（重装） ｜ [← 20261027_rebuild-clock-theme / 20261027_pause-release-heavy]
- 真实依赖：host 集成层——判据内核真实代码；画布/底图/渲染任务/写屏以计数替身记录大块分配与写入次数。
- 断言（IT-4/IT-5/IT-6/IT-9，共 7 条）：IT-4 已进入前台时重复进入 → 任务数与画布数不增长（幂等，2 条）；IT-5 已离开前台再送显 → 不再产生写入（零写屏，1 条）；IT-6 交还资源后再进入前台 → 重新装载并重新解码当日底图后呈现（不永久降级、不复用空底图，2 条）；IT-9 离开前台（`Pause`/`Stop`）即交还 → 暂停后画布与底图均已释放（大块分配计数归零）、渲染任务已退出，且再调一次交还钩子为空操作（幂等；断言 3 条；方法锚点 `#ut45PauseReleasesHeavy` / `#ut45bPauseKeepsWhenTaskAlive`）。
- 为什么单元测试抓不到：装载、暂停、重装各自的决策单测全绿，但「释放后不永久降级、单作者写屏、非前台不占大块内存」是多状态串联后才成立的行为。
- 装配同构声明：判据内核与生产共用同一份头文件，替身只替换画布/任务/写屏三类外部效应并在此声明；不跨命名空间/会话桶维度，拍平不影响本 IP 结论（真机 PSRAM 堆水位另列「本期不做」表）。

### IP-3 打包产物契约往返（生产者—消费者）｜ P1 ｜ `ClockPackRoundtripTest`（`test/clock/test_clock_pack_roundtrip.cc`，消费侧）/ `gen_pack_fixture.py`（生产侧，由 `ctest -R clock_pack_roundtrip` 串联）/ `test_build_clock_theme.py`（scripts 侧契约）

- 链路：`build_clock_theme.py` 的 `pack_container` 产出 clock.bin → 设备侧 `ClockContainer`（host）解析 ｜ [← 20261027_rebuild-clock-theme]
- 真实依赖：生产者与消费者均为产品代码（真实跨语言集成），无替身。
- 断言（IT-7，8 条）：magic=`CLKP`、version=1、条目数与 `bg` 单张固定底图存在、保留位为 0、整包 CRC（header 之后全部字节）与条目 CRC 一致、4 字节对齐、layout 含顶层三区且无 `days`。状态：已写（ctest 9/9 通过；实测捕获并修正「整包 CRC 只覆盖载荷」的生产者缺陷）。
- 为什么单元测试抓不到：打包脚本的单元测试与 loader 的单元测试各自全绿， prove 不了两端的格式口径（字段序、CRC 覆盖范围、对齐）一致——只有真产出、真解析才知道。
- 装配同构声明：两端均为生产同款代码，无装配拍平；不涉及命名空间/会话维度。

### IP-4 移动端下发链路（用户入口→服务端→设备）｜ P1 ｜ `ClockPushFlowTest`（mobile `__tests__/clock.test.tsx`，替身打桩不真连后端）

- 链路：移动端 `pushClock`（传入**包 id**，见 `data-model.md` §5.5）→ server 解析用户/默认设备 → 触发设备侧 update_clock_theme → 返回 task_id → 轮询进度至 completed ｜ [← 20261027_rebuild-clock-theme / 20261027_clock-theme-package-datamodel]
- 真实依赖：移动端真实组件 + 替身打桩的后端响应（用固定 fixture 固定服务端契约一端；任一端改字段即红）。
- 断言（IT-8，4 组）：请求打到 `GET /xiaozhi/clock/update/{id}` 且带 Bearer；`is_default` 项被标记置顶；轮询到 completed 才复位 pushing；枚举 UNAUTHORIZED/NO_DEVICE/DEVICE_OFFLINE 的业务码分支各有 banner。状态：已写（jest 8/8 通过）。
- 为什么单元测试抓不到：请求拼装与轮询状态机各自单测全绿，但「包 id 语义、Bearer 注入、终态才复位」只有整链跑才知道。
- 装配同构声明：后端以替身固定契约（已声明）；移动端侧为真实组件装配，非测试直喂 props。

### IP-5 今日主题解析 → 下载地址 → **下载路由响应体**（库表 → 文件 → HTTP）｜ P1 ｜ `tests/test_clock_package_resolve.py::TestResolveToDownloadUrl`（解析→磁盘文件）+ `::TestDownloadRouteServesContainer`（路由响应体，IT-12）（server `tests/`，内存 SQLite；产物由真实打包器 `pack_container` 生成）

- 链路：设备绑定包（`t_devices.current_clock_package_id` 非空）→ 三级优先级解析 → 取主题 `bin_path` → 生成下载地址 → **设备 GET 该地址拿到的响应字节就是那个容器** ｜ [← 20261027_clock-theme-package-datamodel] ｜ [← 20261102_clock-download-clkp]
- 真实依赖：真实 ORM（内存 SQLite）+ 真实打包器产物文件 + 真实 `ClockHandler.handle_download` / `handle_update` 代码路径。
- 断言（IT-11，原编号 IT-9，7 条）：①节假日内日期②普通周三③既无星期也无节假日映射的日期 分别调用今日解析，依次返回节假日/周三/默认主题的下载地址；每个地址对应的 `bin_path` 文件存在且 magic=`CLKP`；未绑定包时返回 `NO_PACKAGE`、不下发空地址。状态：已写（15/15 通过）。
- 断言（IT-12，本需求新增）：① 无 `filename` 段调 `handle_download` → `FileResponse` 且响应文件前 4 字节 = `CLKP`、总长 = 库表 `size_bytes`（旧实现下拿到 566 字节 JSON，必 FAIL——即本缺陷的精确复现）；② 传**包 id**（`/list` 里包条目的 `url`）同样解析到今日主题容器；③ 库不可用 → 回退 `index.json` + `manifest.bg.path` 仍拿到容器；④ 容器缺失 → 404 且**不得**回退返回 `manifest.json`；⑤ 显式 `filename=manifest.json` 仍返回 manifest（老固件通路不丢）；⑥ `_legacy_items()` / `_package_items()` 给出的每项 `url` 的 `clock_id` 段直接喂给 `handle_download` 必须拿到容器（与 `handle_update` 旧清单分支共用同一构造点 `_theme_container_url`，单一真源，不得再出现 `/manifest.json` 拼接）。状态：已写并实跑通过（2026-11-02，`TestDownloadRouteServesContainer` 6/6；旧实现下 ①②③④⑥ FAIL（拿到 566 字节 JSON）/ ⑤ PASS，即本缺陷的精确复现；同文件 21/21 绿）。
- 为什么单元测试抓不到：解析函数单测全绿证明不了「解析出的地址指向的文件真实存在且为合法容器」——落库与文件是两个单元；而 IT-11 仍只到**磁盘文件**，**地址与响应之间的那一跳无人核验**（本轮缺陷正落在此：同一路径无 `filename` 时返回的是另一个文件）——故本 IP 必须延伸到 `handle_download` 的响应体。
- 装配同构声明：使用真实 ORM 与真实文件产物，无拍平；不涉及命名空间维度。

### IP-6 主题/包落库与包体文件一致性（导入与引用完整性）｜ P1 ｜ `tests/test_clock_package_import.py`（server `tests/`，用例 `test_import_themes_and_packages` / `test_import_then_resolve` / `TestMigrationApplies`）

- 链路：`data/clock/index.json` 一次性导入 → 库表行 → 磁盘文件校验 ｜ [← 20261027_clock-theme-package-datamodel]
- 真实依赖：真实 ORM + 真实打包器产物。
- 断言（IT-10，5 组）：每条 `t_clock_themes.bin_path` 指向的文件存在且为合法 CLKP；`size_bytes` 与实际字节数一致；删除仍被包引用的主题被拒绝（`THEME_IN_USE`）；导入后用固定日期解析结果与映射一致；迁移在空库可应用且与 ORM 字段一致。状态：已写（8/8 通过）。
- 为什么单元测试抓不到：导入脚本与解析/删除逻辑分属不同单元，「库里引用的文件磁盘上真的在、删被引用的会被拒」只有落库后校验才知道。
- 装配同构声明：真实 ORM 与文件系统（临时目录），无拍平；不涉及命名空间维度。

### IP-7 三端链路：`Watch` 屏选包 → 服务端按包类型解析 → 设备圆形有效区呈现｜ P1 ｜ `xiaozhi-esp32-mobile/__tests__/it/WatchClockThemeIT.test.tsx` + `xiaozhi-esp32-server/tests/test_clock_contract_it.py::test_it13_index_contract / test_it13_list_carries_package_type / test_it13_resolve_by_type` + `main/test/test_clock_qemu.cc::clock_round_viewport_on_qemu`（分层执行，TC-CHA-01）

- 链路：mobile `Watch` 屏用统一请求封装选 `week` / `normal` 包 → `GET /xiaozhi/clock/update/{id}` → server 按 `package_type` 分支解析今日主题并回写设备绑定 → 设备下载重载 → 按 360 内切圆有效区送显 ｜ [← 20261102_moecat-expr-watch]。
- 真实依赖：mobile 真实组件 + fixture 固定服务端响应；server 从 `data/clock/index.json` 真实读取（fixture 固定索引登记，含 `package_type`）+ 真实 `ClockHandler` 解析（按 `DM-CHA-01` 索引口径，不读库表）；embedded2 真实 `ClockApp` + fork QEMU 捕获通道。替身只用于固定契约边界，三端自身均为真实装配。
- 断言（IT-13）：① mobile 请求带 Bearer、路径为包 id、请求体无 `cmd`/`net`/`sim` 字面量；选 `week` 时呈现 7 张星期网格卡（统一样式、不区分今天——随 AC-32 清单驱动网格口径，20261113_watch-prototype-align 同批对齐，原「七天预览取自包内 7 主题」随呈现契约改写）；② server `normal` 包在任意日期恒返回默认主题、`week` 包按星期返回对应主题且节假日优先，`/clock/list` 每项含 `package_type`；③ embedded2 圆外像素与背景一致、圆内有底图与文字；④ 旧屏 `ClockScreen` 不在 Moe-Cat 导航栈可达入口内。状态：**三段全部实现并 PASS（2026-11-11 实测）**——mobile 段 `__tests__/it/WatchClockThemeIT.test.tsx` 4 例（真 WatchScreen + 真 comm/request + sim 通道 fixture，含 i18n 键与零硬编码断言，与 `api.test.ts` 合跑 Jest 全绿）；server 段 `tests/test_clock_contract_it.py` 三个 `test_it13_*` 函数（pytest 实测 PASS）；embedded2 段 `main/test/test_clock_qemu.cc::clock_round_viewport_on_qemu` 经 `test/boot/run_clock_ut.sh` 真实 QEMU 实测 PASS（UT 面板 466×466、时钟画布 360 居中送显；断言域=居中画布区：圆外==面板背景、圆内有底图与文字；安全半径落点属主题布局层约束、实测值打印供 ④ 核对）。Bearer 由 `src/moecat/comm/__tests__/request.test.ts` 守护。
- 为什么单元测试抓不到：请求拼装、解析分支、圆形裁切各自单测全绿，证明不了「移动端选的包类型 ↔ 服务端解析口径 ↔ 设备送显形状」三端同构；任一端改字段或改形状即需整链暴露。
- 装配同构声明：三端真实组件装配 + 服务端响应 fixture 固定一端；真实三进程同时跑通转人工 UAT（见本期不做表）。

## 本期不做与执行策略

| 不做的场景 | 原因 | 什么条件下做（升级条件） |
| --- | --- | --- |
| embedded2 / AC-2（星期文本在跨星期边界 5 秒内更新） | 目标环境无法加速真实时间、host 层无法驱动真机任务调度 | 转 ⑥ 用户验收（真机放置跨零点观察）；设备侧以星期文本推导与重装用例间接背书 |
| embedded2 / AC-11（端到端下载成功并即时呈现） | 依赖真实服务端与网络 | 转 ⑥ 用户验收（真实下发一次）；失败与判进去分支已由 IT-1~IT-3 覆盖 |
| embedded2 / AC-14·AC-15（真实 PSRAM 占用与「交还后堆水位回落」） | host 侧无 PSRAM、无 heap_caps | `ClockAppTest#ut45PauseReleasesHeavy` / `#ut34ReloadAfterRelease` 以判据内核 + 大块计数断言同一份决策；真机堆水位转 ⑥ 用户验收 |
| embedded2 / AC-4·AC-18（真屏像素级人工肉眼确认） | 像素观感属人工验收范畴 | 见下方 QEMU 补充——「装载 + 解码 + 显示 + 不崩 + 堆完整」已在真实 QEMU 自动验证；仅像素级肉眼确认转 ⑥ 用户验收（quickstart §6） |
| embedded2 / AC-16·AC-17（真实 HTTP 下载今日主题并热覆盖） | 依赖真实服务端与网络 | `ClockUpdaterTest#ut43/#ut44/#ut44b/#ut44c` 覆盖触发判据、地址解析、失败保持现状、判进去互斥；真实下载转 ⑥ 用户验收 |
| scripts / UT-40 的**媒体编码**（JPEG 编码 `bg`、缩放、RGB565） | 本构建环境无 Pillow / numpy（离线），打包器的媒体路径无法执行 | 具备媒体依赖的构建环境出现后补真实编码断言；当前往返用例以**真实 `pack_container` + 真实 `clock_container.h` 解析**验证容器契约（头/条目表/对齐/CRC/单条 `bg`/顶层三区），`bg` 用合成载荷占位；不得因缺依赖而静默跳过——`ctest` 中该用例必须真实执行并通过 |
| server / UT-46 对**现网目录** `data/clock/` 的复跑 | 现网产物仍是 REQ-28 的 `esp_mmap_assets` 形态，非 CLKP（见 `tasks/tasks.md` T-27） | 现网数据回归后对真实目录复跑；当前用例以临时目录 + 真实打包器产物覆盖判别逻辑 |
| 三端真实进程**同时**跑通（IT-13 完整形态） | 需 aiohttp server 进程常驻 + IDF/QEMU 镜像 + Jest 同跑；按 I-4.3.1④ AI 不自行拉起使用者侧进程 / 基础设施 | 用户显式授权并指定环境提供方后，在 ③ IMPLEMENT 以 `run_clock_ut.sh` 等既有脚本拉起；否则以三段分层各自 PASS 作交付判据，真同跑转人工 UAT |
| mobile / 四款普通表盘的真实下发实例（AC-23） | 工作区无对应 CLKP 美术资源，本期只做预览占位 | 美术与打包交付 4 个 `normal` 包实例后接入 `/clock/list` 与选包链路 |

> 变更记录：`TC-CHA-01`（20261102_moecat-expr-watch，状态 `pending-impl-sync`，batchId `20261102_moecat-expr-watch-b1`）：新增 IP-7 / IT-13 三端分层链路设计与本期不做两行；矩阵缺口维持 0。受影响 AC-19, AC-20, AC-21, AC-22, AC-23, AC-24；对端 `F-CHA-01` / `D-CHA-01` / `DM-CHA-01` / `API-CHA-01` / `UI-CHA-01`。

- **QEMU 集成补充（AC-4·AC-18，20261028 实测均 PASS）**：`main/test/test_clock_qemu.cc` 含两个 fork QEMU 用例，由 `test/boot/run_clock_ut.sh` 一键构建/合成镜像/跑 QEMU/判定：
  1. `clock_default_theme_loads_and_decodes_on_qemu`：内置默认主题（固件 rodata）装载成功 + 底图 JPEG 解码成功（**DEV-10：输出缓冲 16 字节对齐**）+ 动态层解析成功 + 解码后 PSRAM 堆完整；
  2. `clock_interface_presented_on_qemu`（用户新增「启动后显示钟面」要求）：把真实 `ClockApp` 接到真实 `Board/QemuDisplayDevice`，进入前台渲染、把钟面送显到 QEMU 面板，并用 `QemuDisplayDevice` 的**捕获通道**断言「钟面确实被显示」——实测 360×360 面板：**与背景色不同的像素 = 100.0%**（整屏真实解码底图、非空白 Clear）+ **近白文字像素 = 10.15%**（时钟文字叠加层已渲染）。这才是真正的「启动后显示钟表界面」，且是在真实 QEMU 上断言、不是 host 单测。
  host 侧 `ClockAppTest#ut42DefaultThemeFallback` 同口径背书装载决策。
- **固件构建/运行（本轮补齐，此前遗漏）**：20261027→20261028 收敛轮最初只跑 host 单测，未构建/运行固件（`idf.py build` 标为 SKIPPED）。20261028 在具备 ESP-IDF v6.0.2 的环境将固件真实构建并跑 QEMU（`gen_qemu_flash.sh` 重新合成镜像、`idf.py qemu` 无头抓取 UART0）：确认旧固件重启环（旧代码「降级为纯文本钟面」路径）已不存在，当前代码启动稳定、内置默认主题装载 + 底图解码正常；并捕获 DEV-10（JPEG 对齐）。**用户侧若仍重启：多为刷的是旧镜像——`idf.py build` 后必须重跑 `./gen_qemu_flash.sh` 再启动 QEMU**（脚本为 CRLF，需 `sed 's/\r$//' gen_qemu_flash.sh | bash` 执行）。

### IP-8 Watch 屏契约对齐 ↔ 进度轮询 ↔ normal 包实例 ｜ P1 ｜ `MoeCatWatchContractIT`（20261112_watch-align-themes 增量）

- 链路：统一外壳（title-back）→ 真渲染 `WatchScreen` → `watch/api.ts`（list/today/update/progress 经统一请求封装 sim 桩）→ server 契约形状（`index.json` 真源） ｜ [← 20261112_watch-align-themes]
- 真实依赖：真渲染 MoeCatApp 装配链 + 真实 `WatchScreen`（不桩屏）；网络桩仅应答 legacy 形状并计数；包样本含「经典款/极简款/猫娘七天」。
- 断言（5 组）：① 屏内自绘返回/标题头部节点数 0（统一外壳承担，AC-25）；② 页内呈现圆形预览区 + 按星期自动切换开关（week 选中时开 + 七天只读预览）+ 24 小时制开关 + 包列表（is_default 置顶角标）+ 应用按钮（AC-25）；③ 应用 normal 包 → update 恰发 1 次且 task_id 轮询 1s 间隔、按钮内进度呈现、终态复位（AC-28）；④ 120s 无进展 → 超时 banner（AC-28）；⑤ 24h 开关切换仅改预览文本格式、上行请求数 0（AC-29）。
- 为什么单元测试抓不到：屏与外壳的返回职责、轮询节奏与终态复位、开关与请求计数隔离，都在真实装配下才成立。
- 装配同构声明：真渲染全链不桩父级；应答经真实通道注入；不直喂 props。矩阵缺口：0（IP-8 由 IT-14 承接）。
- 测试类回填：已回填——`xiaozhi-esp32-mobile/__tests__/watch/it/MoeCatWatchContractIT.test.tsx`（IT-14 实跑 2026-11-13，5 组断言 5/5 PASS：①屏内零自绘返回/标题节点+统一外壳承担 ②圆屏预览/两开关/包列表置顶角标/应用按钮齐备+week 七天只读预览 ③应用经典款 update 恰 1 次+1s 轮询按钮内进度+completed 终态复位 ④120s 无字节进展超时 banner+停轮询 ⑤24h 开关仅切预览格式+上行请求计数 0；装配同构：真渲染 MoeCatApp 全链不桩屏、应答经真实 sim 通道注入）。
- 变更记录：`20261112_watch-align-themes/TC-CHA-03`｜状态 `done`｜batchId `20261112_watch-b1`｜对端需求份：AC-25, AC-28, AC-29。

### IP-9 Watch 屏按原型逐元素对齐 ↔ 清单驱动网格 ｜ P1 ｜ `MoeCatWatchPrototypeIT`（20261113_watch-prototype-align 增量）

- 链路：统一外壳（title-back）→ 真渲染 `WatchScreen` → `watch/api.ts`（list 经统一请求封装 sim 桩，包样本以**不同 normal 包数**构造：2 个 / 3 个）→ server 契约形状（`index.json` 真源） ｜ [← 20261113_watch-prototype-align]
- 真实依赖：真渲染 MoeCatApp 装配链 + 真实 `WatchScreen`（不桩屏）；网络桩应答 legacy 形状并计数；**不引入款式枚举字段**（CHK-4）。
- 断言（6 组，覆盖 AC-25 / AC-30~AC-33）：① 预览圆盘 `watch-preview-dial` 取通用样式（描边/发光/渐变 token 为固定通用值，不依赖包 id / 款式），内显时间/日期/星期（AC-30 / DEC-5）；② 两行开关为卡片化自绘：存在 `watch-switch-row-auto` / `watch-switch-row-24h` 与自绘 `watch-switch-thumb-*`，`RN Switch 节点数=0`，副标题随态切换文案（AC-31 / DEC-4）；③ 选中 week 包 → `watch-week-grid` 渲染 7 张星期卡、统一样式、不区分今天（AC-25 / AC-32）；④ 选中 normal 包 → `watch-normal-grid` 渲染卡数 **== 服务端 normal 包数**（以 2 个与 3 个两组样本断言，不硬编码 2/3/4）、每卡 `watch-pkg-card-{id}` 含封面缩略 + 包名、选中态描边 + 发光（AC-32 / CHK-4 / CHK-5）；⑤ 底部 `watch-apply-btn` 为三色渐变 token + 圆角 28 + 高 56，点击触发 `applyClockPackage` 上行恰 1 次（AC-33 / AC-23）；⑥ 屏内自绘返回/标题头部节点数 0（统一外壳承担，AC-25，回归 IP-8①）。
- 为什么单元测试抓不到：圆盘样式 token 取值、开关自绘形态、网格卡数与服务端清单的动态一致性、按钮渐变 token，都在真实装配真渲染下才成立。
- 装配同构声明：真渲染全链不桩父级；应答经真实通道注入；不直喂 props。矩阵缺口：0（IP-9 由 IT-15 承接）。
- 测试类回填：`MoeCatWatchPrototypeIT`（`xiaozhi-esp32-mobile/__tests__/watch/it/MoeCatWatchPrototypeIT.test.tsx`，2026-11-14 实跑 7/7 全绿——断言①~⑥ 全落地，④ 以 2 个 / 3 个两组 normal 包样本各一例兑现「卡数 == 清单数、不硬编码」；真装配链不桩父级、应答经真实通道注入、不直喂 props）。
- 变更记录：`20261113_watch-prototype-align/TC-CHA-04`｜状态 `done`（20261113_watch-prototype-align 交付归档）｜batchId `20261113_watch-prototype-b1`｜对端需求份：AC-25, AC-30~AC-33；设计份：mobile-api.md API-CHA-03。
### IP-10 时区设置三端链路（移动端保存 → 服务端存储/下发 → 设备生效）｜ P1 ｜ 分层执行（TC-CHA-04）[← 20261114_device-timezone]

- 链路：mobile `Timezone` 屏保存（经 `comm.request` 上送 `timezone_offset`）→ server `POST /xiaozhi/timezone` 落 `t_devices.timezone_offset` 并对在线设备经 MCP 工具 `self.device.set_timezone` 下发 → embedded2 应用 `TZ` + 写 NVS + 钟面重渲；设备上线由 server 补发 ｜ [← 20261114_device-timezone]
- 真实依赖：mobile 真实组件 + 网络桩；server 真实 `TimezoneHandler` + 真实 ORM（内存 SQLite）落库 + MCP 转发断言；embedded2 `clock_timezone` 纯逻辑（host 直编）+ fork QEMU 钩子断言 `getenv("TZ")` 与钟面截屏。
- 断言（IT-16，分三层，缺口 0）：① mobile 段：保存触发 `comm.request` 命中 `POST /xiaozhi/timezone` 且请求体含 `timezone_offset`，成功回写本地 `timezone` 分区、网络桩计数 ≥1（回链 AC-14 / moecat-me IP-8）；② server 段：`POST /xiaozhi/timezone` 落库值 == 入参、对在线设备产生一次 `self.device.set_timezone` 转发、越界入参返回 `BAD_REQUEST` 且零落库、无默认设备返回 `NO_DEVICE`；设备上线补发用例断言一次补发；③ embedded2 段：`set_timezone(+480)` ⇒ `getenv("TZ")=="UTC-8"` + `tzset` 后 `localtime_r` 偏移 8h、NVS 读回一致、钟面截屏比对；`-300` ⇒ `TZ=="UTC+5"`；越界 ⇒ 维持既有 `TZ`、NVS 不变。
- 为什么单元测试抓不到：保存拼装、落库、TZ 构造、重渲各自单测全绿，证明不了「移动端偏移 → 服务端存储 → 设备 TZ 生效」三端同构；任一端改字段即需整链暴露。
- 装配同构声明：三端真实组件装配 + 服务端响应 fixture 固定一端；真实三进程同时跑通转人工 UAT（同 IP-7 口径）。
- 测试类回填（分层执行，三段各自实跑）：① mobile 段 `xiaozhi-esp32-mobile/__tests__/me/TimezoneScreen.test.tsx`（IT-5 同文件真装配段，5 用例 2026-11-14 实跑 PASS）；② server 段 `xiaozhi-esp32-server/tests/test_timezone_handler.py`（11 用例 2026-11-14 实跑 PASS，AC-32 全断言 + 上线补发值层断言）；③ embedded2 段 `xiaozhi-esp32-embedded2/main/test/test_timezone_it_qemu.cc`（一键 `test/boot/run_timezone_it15.sh`，5 组断言 2026-11-14 实跑 PASS：①+480 TZ/偏移/NVS ②-300 ③越界维持 ④重启恢复与默认 ⑤真实 ClockApp 渲染循环切时区后时间窗像素差异 1235px > 同TZ对照噪声 770px；同二进制 36 Tests 0 Failures）。
- 矩阵缺口：0（IP-10 由 IT-16 承接）。
- 变更记录：`20261114_device-timezone/TC-CHA-04`｜状态 `done`（三段实跑回填）｜batchId `20261114_tz-b1`｜对端需求份：F-3 AC-30~AC-33、moecat-me F-7 AC-13/AC-14。
