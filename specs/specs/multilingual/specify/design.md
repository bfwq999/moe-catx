# design.md — multilingual 公共·主纲（设计现状）

## SPEC 增量日志（需求↔设计回流）

（暂无增量；历史回流轨迹见「变更记录」与 changes 台账。）

## 0. 技术方案总览与设计思想

（待主控归纳）

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `design.md` 重排；章节编号沿袭原文，§0 为新增总览位。）

> 本文是多语言组件的技术主纲（"怎么做"的目标口径，**截至 2026-10-20 未落地**），只引 spec 的 F/AC 编号、不重写需求。分文件：`xiaozhi-esp32-embedded2-api.md`（设备侧加载器/文案取值接口契约 + 语言落地落点 + Codec 播放扩展 + 偏差记录）、`xiaozhi-esp32-server-api.md`（服务端 OTA `language` 下发字段契约，目标·未落地）、`data-model.md`（NVS 键 + `language.json` 字段契约 + 提示音资源清单与 littlefs 打包布局）、`quickstart.md`（端到端验证命令，落地后执行）、`checklists.md`（确认区，含 DEC-1 打包模型）。
>
> 设计前置门禁（constitution §「设计前置必读」）：已读 `.speckit/constitution.md`（v1.0.0，2026-10-20 批准）与 `xiaozhi-esp32-embedded2/AGENTS.md`。
> - constitution 关键约束：§2 spec/plan 职责边界（本 plan 承载全部实现符号，spec 零符号）、§3 依赖方向 `main → board_<x> → framework`（框架/板级不反向依赖主工程、禁业务语义下沉框架）、§4 运行级依赖真环境不可达记 `SKIPPED` 不伪造 PASS。
> - embedded2 AGENTS：分层与单向依赖、模块 `.h` 入 `include/`、可测性优先「能 host 就不 QEMU」、QEMU 端口纪律 5590–5599。
>
> **宪法符合性：通过（以 constitution + embedded2 AGENTS 为基准核对）。** 加载器落应用层、框架仅以默认空实现扩展设备播放接口（不塞业务语义）、不引 JSON 运行时库——均合红线。

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | C++（ESP-IDF v6.0.2，constitution §1），应用侧 `locale` 命名空间（目标） |
| 目标平台 | ESP32-S3（QEMU 虚拟板与真机板共用同一应用层代码） |
| 主要依赖（复用底座，现已在位） | `framework::storage::Storage::file()`（littlefs `/assets` 只读文件后端）、`Storage::nvs()`（`SetStr`/`GetStr`）、`framework::Storage::Init()`（启动挂载 `/assets` + 初始化 nvs）；`framework::App::CreateContext()`（启动早期、`Storage::Init` 之后的应用扩展点）；`framework::CodecDevice` 与 `Board::GetCodec()`；`DisplayDevice::DrawTextCentered` |
| 存储 | **语言落 NVS**：非易失存储 `language` 字符串键（真源见 data-model §1）；**资源落 littlefs**：文案/提示音随固件打包进 `/assets`（见 data-model §3，打包登记依赖 asset-build，批次 B 迁移中） |
| JSON | **不引入 JSON 运行时库**（红线）；文案解析在加载期用轻量字符串扫描注入内存表 |
| 测试框架 | 结构断言（grep 静态扫描）+ `idf.py build` + 资产镜像 + QEMU 虚拟板日志；无独立 host 单测（解析逻辑体量小、依赖 ESP 类型——可测性偏差记 §4） |
| 性能目标 | 无独立量化目标（SC=N/A）；约束：文案查表进程内 `std::map`，提示音缓冲由加载器持有、调用方只读 |
| 约束（红线） | ① 依赖方向不变；② 框架/板级不引主工程头；③ 不引 JSON 库；④ 播放只经 `CodecDevice` 默认空实现扩展；⑤ 资源经统一文件接口读取、不硬编码挂载点 |
| 规模/范围 | 设备侧目标落 `main/locale/`（加载器 + 资源）+ `main/ota/`（语言字段解析与写存储）+ `main/application.cc`（启动读语言 + 启动屏取文案 + 播放触发）+ `components/framework/device/codec.h`（`PlaySound` 默认空实现）；服务端 OTA 响应 `language` 字段属 xiaozhi-service / OTA 契约（本组件仅声明消费，目标见 `xiaozhi-esp32-server-api.md`） |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/
│   ├── changes/20261020_multilingual/           # 需求台账（旧四文件原文 + 定调轮 + 偏差 + 完成报告）
│   └── specs/multilingual/                      # 本组件五件套（spec/plan/tasks/review/.loop-state）
├── xiaozhi-esp32-embedded2/                     # 固件工程（唯一部署子工程）· xiaozhi-esp32-embedded2-api.md（目标·未落地）
│   ├── main/locale/                             # 【目标·未落地】加载器（locale.{h,cc}）+ 应用层落点
│   ├── main/ota/ota_service.cc                  # 【现码在位】OTA 解析（现不含 language，F-1/AC-1 待扩展）
│   ├── main/application.cc                       # 【现码在位】CreateContext / OnBoardReady（现 "Booting..." 硬编码，待改）
│   ├── main/assets/                              # littlefs 资产根（asset-build 打包；本组件拟增 locales/<lang>/ 子目录）
│   ├── main/CMakeLists.txt                       # 待登记加载器源文件与资源
│   ├── components/framework/device/codec.h       # 【现码在位】CodecDevice（现无 PlaySound，F-5/AC-8 待扩展默认空实现）
│   └── components/framework/storage/             # 复用底座：Storage::file()/nvs()、littlefs 挂载 /assets
└── xiaozhi-esp32-server/                         # 服务端（OTA 响应组装；language 字段目标契约见 xiaozhi-esp32-server-api.md，现不下发）
```

## 3. 宪法符合性门禁（沿用迁移前核对结论）
- 分层：加载器落 `main/locale/`、OTA 语言解析落 `main/ota/`、播放调用落 `main/application.cc`——全在应用层；框架仅 `codec.h` 增默认空实现虚函数（无业务语义）——符合 constitution §3 / embedded2 AGENTS 依赖方向红线。
- 不引 JSON 库、统一文件接口读取、不硬编码挂载点——符合 spec 工程约束与旧定调（偏差第 0 条更正）。
- 复用第三方/底座（constitution 未强制自研；总纲 §6.2）：直接复用现成 `framework::Storage` 文件与 NVS 后端、littlefs 打包（asset-build）、`CodecDevice` 设备基类，无自研基础设施。
- 冻结后复检：2026-10-20 迁移对齐轮未引入违反（仅把打包模型漂移由 `EMBED_FILES` 修正为 littlefs，见 checklist DEC-1）。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| 轻量文案解析（无 JSON 库）自研 | 需求红线「不引 JSON 运行时库」（REQ-6/REQ-10），且仅解析单层 `"key":"value"` 键表 | 候选 cJSON 已在 OTA 侧引入，但多语言红线明确不引库以保应用层解耦与体积；解析体量小（单层键表），自研面收敛在加载器一处。属约束驱动的非基础设施自研 |
| 提示音随固件进 littlefs 打包 | 标准固件 OTA 仅刷 app 分区、不动数据分区，若资源仅存内嵌则「固件变资源不变」风险 | 已由 asset-build 统一 littlefs 打包管线承载（随 `idf.py build` 出镜像、随 flash 固化）——本组件只投放 `locales/<lang>/` 子目录、复用打包，不自研打包 |
| `Codec::PlaySound` 默认空实现扩展 | 播放能力板级无关，须由框架设备接口承载、板级重载 | 复用现 `CodecDevice` 基类增虚函数，非新建子系统；QEMU 无真实音频时默认空实现即静默 |

- 可测性现状（**如实记录**）：本组件截至迁移点**无任何代码落地**，无 host 单测可谈；落地后文案解析可抽零依赖纯逻辑走 host ctest（对齐 constitution「纯逻辑优先 host 编译」），列入 tasks 未闭环候选。

## 5. 变更记录

- 20261020_multilingual 自旧 `design.md`（C1~C10 + 测试计划 TP-1~3 + 偏差第 0/1 条）拆分迁入：技术上下文/结构/门禁/自研举证归本文件，加载器与文案接口/Codec 扩展/OTA 落点归 `xiaozhi-esp32-embedded2-api.md`（20261028_specs-rewrite 起更名，原 `embedded2-api.md`），服务端 `language` 下发归 `xiaozhi-esp32-server-api.md`，NVS 键/字段契约/资源清单与打包布局归 `data-model.md`，验证命令归 `quickstart.md`；并**按当前实现重新对齐**：**全量 REQ/AC 未落地**（代码零命中，`rounds: []`），打包模型由旧 `EMBED_FILES` 内嵌漂移修正为「随固件打包进 littlefs」（DEC-1），OTA 落点路径由 `main/services/` 校正为 `main/ota/`，`"hello world"` 硬编码判据据实收敛。设计漂移点逐条见 `xiaozhi-esp32-embedded2-api.md` §偏差与对齐记录。
