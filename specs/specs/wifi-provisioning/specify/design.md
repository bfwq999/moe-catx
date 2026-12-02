# plan.md — wifi-provisioning 公共·主纲（设计现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 本文是 WiFi 配网模式组件的技术主纲（"怎么做"的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`embedded2-api.md`（框架配网服务接口契约 + 网络设备配网能力契约 + 跨接口时序 + 偏差与对齐记录）、`data-model.md`（NVS 键 / HTTP 端点协议面 / 常量与内存结构 / 事件契约）、`quickstart.md`（端到端验证命令与切板纪律）、`checklist.md`（决策确认区，临时，当前无未闭环 DEC）。
>
> 设计前置门禁：已读 `.speckit/constitution.md`（v1.0.0，批准 2026-10-20）与 `xiaozhi-esp32-embedded2/AGENTS.md`。
>
> **宪法符合性：通过**——① §2 文档职责边界：本组件 `./spec.md` 正文只写需求口径与不变量、判据写可观测结果，实现符号（`framework::ProvisionService` / `StopConfigAp` / `kStaConnectTimeoutMs` / `wifi_cred` 等）单点真源在本 plan 目录，执行命令全归 `quickstart.md`；② §3 分层与单向依赖：配网服务落框架、只经 `NetworkDevice` 接口触达无线能力，板级实现各自落 `board_<x>`，业务不下沉、框架不引主工程头；③ §4 质量基线：验收以静态扫描 + 构建 + 虚拟板运行为第一事实源，真机条件项记 `SKIPPED` 不伪造；④ §5 红线：凭据仅落 NVS 不进日志，配置页无鉴权属既有设计取舍（配网态本地开放热点），已在 `embedded2-api.md` §4 观察项显式说明。
> 注：ota 组件迁移时（2026-10-20）宪法尚未生成、以 `AGENTS.md` 为基准；本组件迁移时宪法已入库，故按正式门禁核对。

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | C++（ESP-IDF v6.0.2），框架侧 `framework` 命名空间（配网服务与凭据状态）、板级各自命名空间 |
| 目标平台 | ESP32-S3 真机（waveshare 1.75C AMOLED，板组件 `board_waveshare_amoled_175c`）+ QEMU 虚拟板（`board_qemu`）；工程根 `CMakeLists.txt:11` 现取默认板 **qemu**，`XIAOZHI_BOARD` 环境变量覆盖（`:12-14`，不落盘） |
| 主要依赖 | 框架侧：`esp_http_server`（配置页，随服务上提进 `framework` 的 `REQUIRES`）、`freertos`（事件循环 + `xTimerCreate` 兜底定时器）、`event_bus`（`EventBus` / `PostPayload` / `PayloadAs`）、`device`（`NetworkDevice` / `Board` / `DisplayDevice`）、`state`（`Provision` 凭据状态）；板级侧：`esp_wifi` / `esp_netif` / `esp_event`（仅真机板）|
| 存储 | NVS 三键经统一存储门面 `framework::storage::Storage::nvs()`（`SetInt<uint8_t>` / `SetStr` / `Erase`，setter 内部自带 commit），键语义真源在 `framework/state/include/provision.h` |
| 测试框架 | 结构断言（grep 静态扫描）+ `idf.py build`（双板真实切板）+ QEMU 运行（日志序列 + `curl` 端点取证 + SDL 抓屏）；本组件**无 host 单测**（配网服务与 httpd/事件总线和 ESP 类型强耦合，可测性偏差记入 §4 说明项） |
| 性能/实时约束 | 无量化吞吐目标；扫描为阻塞调用（约 1~4s）⇒ httpd 收发等待放宽 15s；连接总超时 30s、退出自愈兜底 5s、前端轮询 3s（常量真源见 data-model §4） |
| 约束（AGENTS 红线） | ① 依赖方向 `main → board_<x> → framework`，框架内**零无线栈符号**（现核 `esp_wifi` 计数 0）且零主工程头引用；② 板级参数随组件走（Kconfig + 板级 `sdkconfig.defaults` + `config.h` 映射宏），主 `sdkconfig` 不承载板特有参数；③ 状态机只管状态与迁移，业务动作由事件消费者执行；④ 事件带载荷只用既有 POD 载荷机制；⑤ QEMU 端口纪律 5590–5599（避让用户 5555/5557） |
| 规模/范围 | 框架 `components/framework/provision/`（服务声明 + 实现约 658 行，含内嵌配置页 HTML/JS）+ `framework/device/network.h`（配网能力接口）+ `framework/state/provision.{h,cc}`（凭据）+ `framework/event/`（配网事件域）+ `framework/app/`（默认装配）；板级 `board_waveshare_amoled_175c/waveshare_network.cc`（真实 AP/STA/扫描/超时）、`board_qemu/qemu_network.cc`（模拟面）；下游消费方 `main/state/app_state_machine.cc`（出口事件闭合） |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/
│   ├── changes/20261020_wifi-provisioning/      # 需求台账（旧四文件原文按轮留档 + 十五轮 changelog + 完成报告）
│   └── specs/wifi-provisioning/                 # 本组件五件套
└── xiaozhi-esp32-embedded2/                     # 固件工程（唯一部署子工程）· 对应 embedded2-api.md
    ├── components/framework/
    │   ├── provision/                           # framework::ProvisionService（include/provision_service.h + provision_service.cc）
    │   ├── device/network.h                     # NetworkDevice 配网能力/扫描/连接/失败原因/带载荷 EmitNetworkDown
    │   ├── state/{include/provision.h,provision.cc}   # 凭据键与读写（wifi_cred / wifi_ssid / wifi_pass）
    │   ├── event/                               # kProvisionEventBase 发牌 + provision_event.h（成功/失败 id）+ 名称登记
    │   ├── app/                                 # App::Init() 默认装配（先于 SetupEventListeners / board Init）
    │   └── CMakeLists.txt                       # SRCS/INCLUDE_DIRS 增 provision 层、REQUIRES 增 esp_http_server
    ├── components/board_waveshare_amoled_175c/  # 真实配网板：StartConfigAp(APSTA)/StopConfigAp(切模式)/ScanWifiAps/TryStartSta/连接看门狗/断开分类
    ├── components/board_qemu/                   # 模拟配网板：空实现热点 + 模拟列表 + 补投就绪 + BOARD_QEMU_PROVISIONING 开关
    ├── components/board_moe/                    # 未实现网络/配网能力 ⇒ 继承基类「不支持配网」默认分支（REQ-7 落点之一）
    └── main/state/app_state_machine.cc          # 出口事件消费（成功⇒运行入口态、失败⇒停留重试）+ NeedsProvisioning 启动诊断
```

- 不在本组件范围：板级显示字形/字体引擎（framework `display_font`，规格在 `specs/specs/font-render/`，已迁入聚合根）、QEMU 控制台 REPL 命令面（`specs/specs/qemu/`）、STA 主链路的板级实现细节（`specs/specs/board-waveshare-amoled-175c/`）、OTA/WS/会话（`specs/specs/ota/`、`specs/specs/websocket2/`、`specs/specs/transport/`、`specs/specs/xiaozhi-service/`）。

## 3. 宪法 / 门禁符合性核对

- **分层**：配网编排落框架、无线栈落板级、出口事件消费落 `main`——三处各自单向依赖，符合 AGENTS 依赖方向红线与宪法 §3（`esp_wifi` 在框架计数 0、`main` 侧配网服务符号计数 0，复跑判据见 quickstart §3）。
- **配置归属**：`CONFIG_BOARD_QEMU_PROVISIONING` 是板级参数 ⇒ 落 `components/board_qemu/Kconfig` + 该板 `sdkconfig.defaults`，由根 `CMakeLists.txt` 按选中板合并，主工程不承载板参数——符合 framework 组件的板级参数红线。
- **文档纪律（宪法 §2 红线）**：本组件迁移把旧 `spec.md` 内嵌的 grep 命令与实现符号从判据句里剥离——命令入 `quickstart.md`、符号入 `embedded2-api.md`/`data-model.md`，spec 正文改述为可观测结果；旧 `design.md` 的 C1~C26 契约与字段口径入 plan，需求清单不再承载落位设计。**未发现需回流 skill 的新违规**（`specify`/`plan`/`tasks` skill 已含分层与命令归宿条款，本次按其执行）。
- **冻结后复检**：迁移轮不动固件代码，故不产生新的分层违反；对齐修正只改文档口径（9 处漂移逐条见 `embedded2-api.md` §4）。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| 配网页内嵌单文件 HTML/JS（含 XHR 封装、轮询、可选列表、四色状态条） | 配网态时设备无云端链路、宿主可能是任意手机浏览器，须零依赖、零外部资源、移动端老内核可用；后端无法在退出后推送，结果只能前端推断 | 候选：现成配网组件库（厂商 smartconfig/blufi、esp-provisioning 示例）——分别绑定声波/蓝牙配网或依赖 `fetch`/Promise 与外置静态资源，均被 REQ 非目标与移动端兼容性排除（页面改用 XHR 而非 `fetch` 的成因见 embedded2-api 偏差⑰）；自研面收敛在服务实现的字符串常量区（不外溢为独立前端工程） |
| 退出配网自愈时序（门控 + 兜底定时器 + 三重健康守卫） | 「关热点必须切 Wi-Fi 模式」与「切模式异步断已连 STA 且不自动重连」是驱动既有行为，无法在热点函数内同步补救（竞态被驱动拒为空操作） | 备选方案 A（保持 APSTA 残留热点）违反 REQ-6；方案 B（板级同步重连）实测失效（round 14 根因）；方案 C（框架观测自伤断开后显式自愈 + 时序前置）为采纳方案，代价是新增一个门控状态与一个定时器——体量小（服务私有成员两点），无现成机制可复用 |
| 断开事实结构化分类（`NetworkFailureKind` + POD 载荷） | 密码错误等确定性失败须即时判定（旧「5 次重连 + 30s」约 44s 体验），而分类语义属无线 reason 码、必须留在板级 | 复用日志文本匹配（脆弱、本地化相关）被否；沿用无载荷事件（无法表达"是否可重试"）被否；采既有事件带载荷机制 + 板级映射表，框架只透传不解释 |
| （说明项，非自研触发）可测性偏差 | 配网服务与 `esp_http_server` / 事件总线 / FreeRTOS 定时器强耦合，当前无 host 单测 | 违 AGENTS「能 host 就不 QEMU」的优先项——表单解析（`UrlDecode`/`FormValue`/`JsonEscape`/长度上界）理论上可抽纯逻辑落 host ctest（参照 `test/xiaozhi` 范式）；本轮迁移不动码，列为 tasks 未闭环节 V4 候选，非任何 AC 判据 |

## 5. 变更记录

- `20261020_wifi-provisioning`（执行 2026-10-21）自旧四文件结构拆分迁入：技术上下文/结构/门禁/自研举证归本文件；接口契约（原 `design.md` C1~C26）归 `embedded2-api.md`；NVS 键 / HTTP 端点 / 常量 / 事件（原「字段产出契约」「注册项」）归 `data-model.md`；验证命令（原 `spec.md` 内嵌命令与「验证手段口径」段、原 TP-1~TP-20 判定）归 `quickstart.md`；十五轮实现偏差 21 条归 `embedded2-api.md` §4。
- **按当前实现重新对齐**（9 处漂移，逐条见 `embedded2-api.md` §4）：① 默认板与切板纪律（现默认 qemu，旧文记 waveshare）；② 配置页请求载体由 `fetch` 换代为 XHR 封装（5 个 AC 的字面锚点失效，语义不变）；③ 真机板字形子集已移除、改走框架矢量字体（AC-11① 载体换代）；④ 启动诊断日志文案变更（AC-12 锚点）；⑤ AC-31「板级同步重连恢复 STA」措辞与现码/跨组件闭环冲突，按实现对齐；⑥ 虚拟板配网开关在入库 `sdkconfig` 为未置位（默认值仍 Kconfig `default y`）；⑦ 手动重配网真实入口（板级输入语义 / 控制台命令）已落地，旧演示桩口径废止；⑧ 失败呈现链路口径（板级投连接失败 ⇒ 框架据分类投）回写 AC-21；⑨ 新增板型 `board_moe` 无网络实现 ⇒ REQ-7「不支持配网」默认分支落点登记。
- 需求语义未因迁移变更：REQ-1~23 全量映射 F-1~F-10（映射表见 spec.md 开头），AC-1~32 原号保留 + 新增 AC-33~37，TP-1~20 原号保留 + 新增 TP-21~25。
