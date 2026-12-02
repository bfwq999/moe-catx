# WiFi 配网模式需求台账（合并总工单 20261020_wifi-provisioning）

> 本工单聚合 wifi-provisioning 组件（`specs/specs/wifi-provisioning/`）2026-09-17 ~ 2026-09-21 共**十五轮**同源需求（round 1~15，对应组件 `spec/spec.md` 的 REQ-1~23）+ 1 个结构迁移与实现对齐轮，按时间顺序分节保留原文（照搬旧 `specs/wifi-provisioning/` 四文件结构的需求/验收原文，不丢失追溯）；完成报告见 `20261020_wifi-provisioning_report.md`。组件现状（需求清单 F-1~F-10 / AC-1~37 / 设计 / 任务）以 `specs/specs/wifi-provisioning/` 为准。
>
> 迁移说明（2026-10-21）：本台账由旧四文件结构（`specs/wifi-provisioning/requirements.md`/`spec.md`/`design.md`/`tasks.md` + 旧 `.loop-state.json`，旧文件均原样保留）迁入聚合根五件套时建立。REQ-x 编号为**映射溯源键**（组件 `spec/spec.md` 开头保留 REQ→F 映射表，按能力域重切为 F-1~F-10）；**AC-1~AC-32 原号全部保留、不重排**；AC-33~AC-37 为迁移轮对齐补录新增（旧 `spec.md` 中不存在，其原文出处为组件 `spec/spec.md`，本台账末节单列区分，不冒充旧原文）。旧 `requirements.md`/`spec.md` front-matter 记 `subprojects: [embedded]`、`status: done`——工程实际落点子工程为 `xiaozhi-esp32-embedded2`（embedded2 重构工程），历史标注事实原样留档，组件现状按 embedded2 口径。
>
> **design.md 处理（台账口径）**：旧 `specs/wifi-provisioning/design.md`（87KB，契约 C1~C26、TP-1~TP-20 测试计划、实现偏差记录①–㉑）为超长设计文档，**不整体搬入本台账**——设计现状以 `specs/specs/wifi-provisioning/plan/` 为准（`plan.md` 主纲 / `data-model.md` 数据与协议面 / `embedded2-api.md` **符号单点真源**＋§4 偏差与对齐记录 ㉑–㉞ / `quickstart.md` 命令与纪律 / `checklist.md` 决策区 DEC-1/DEC-2）；本台账只逐字迁 requirements/spec/tasks 中要求的原文（REQ / AC / changelog / 任务证据）。
>
> **U-x 假设**：旧 `requirements.md` **无 U-x 假设节**（该形态系 `20261020_ota` 台账自有）；迁移轮的事实源口径与人工裁定项记于组件 `plan/checklist.md`（DEC-1：AC-31 冲突对齐判已落地；DEC-2：虚拟板配网开关入库取值 → V3）与 `spec/checklists.md`（无残留未答 CHK）。
>
> **轮次对照**：旧 `requirements.md` changelog 十五条目与旧 `tasks.md`/旧 `.loop-state.json` 的 round 1~15 大体对应；其中 **round 3（QEMU 地址修正）在旧 changelog 无对应条目**、**round 9（前端推断成功）在旧 `tasks.md` 无归档小节**，均为迁移轮补记归档位（见对应分节与本工单收尾段）。

## round 1（2026-09-17）初版：配网空壳态变成可运行链路（REQ-1~8）

- 需求 ID：`20261020_wifi-provisioning`（本台账）· 历史轮次 `round 1`
- 创建时间：2026-09-17
- 状态：done（组件现状口径，迁移轮记载；真机运行级条件项记 SKIPPED 不判 FAIL）
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/wifi-provisioning/spec/spec.md`（F-1~F-5 主链路 + AC-1~AC-8 + 工程约束）

#### 背景 / 目标（原文留档）

重构工程 `xiaozhi-esp32-embedded2` 已由 `specs/framework/` 建好配网的**机制骨架**：主轴一级状态含「配网模式」（A2），进入该态的通道齐备（启动无凭据自动进、手动重配网输入、运行态联网失败回退），退出该态的语义事件（`kProvisionOk` / 跳过）也已定义。

但骨架之上**没有任何业务动作**：进入配网态后设备不会开启配置热点、不会给出配网入口信息、用户无处完成配置、也没有任何组件负责保存凭据并驱动退出配网态——配网态是一个空壳，进得去、出不来。

参考工程 `xiaozhi-esp32-embedded` 已有一套成熟的配网模式逻辑：进入配网 → 开启配置热点（AP）→ 在界面呈现「连接热点 + 浏览器访问配置地址」→ 用户完成配置 → 保存凭据 → 退出配网并重新联网。本次要做的，就是在 embedded2 的**事件驱动架构**下把这套逻辑重新落地：

- 状态机仍只负责「状态与迁移」，**不直接执行配网动作**；
- 配网动作由一个**配网服务**承担，它作为普通事件订阅者**监听「进入 / 离开配网模式」的状态变化事件**，据此进入与退出配网模式；
- 配网入口（开启配置热点、暴露热点名与配置页地址）由**网络设备**提供能力，配网服务负责编排与呈现。

目标：让「进入配网模式」从一个空状态变成一条可运行、可退出、可复现的真实业务链路。

#### 范围（原文留档）

- 在范围内：
  - 监听主轴状态变化事件，感知进入 / 离开「配网模式」。
  - 进入配网模式：开启配置热点，取得并呈现配网入口信息（热点名 + 配置页地址）。
  - 通过配置页接收用户提交的网络凭据并保存，使设备后续判定为「已配网」。
  - 保存成功后驱动主轴退出配网模式进入运行态（沿用既有出口语义事件，不新增状态）。
  - 离开配网模式（成功 / 跳过 / 失败）时关闭配置热点、回收资源。
  - 对真实直连联网、不支持配网的设备（如以太网真机 / 4G），给出「不支持配网」的明确判定，不做无效动作。
  - 开发期验证：**QEMU 虚拟板须能模拟配网模式**——其网络设备声明支持配网、AP 启停为空实现（不启动真实热点），使配网链路在无 WiFi 环境下完整可跑（增量 REQ-9）。
- 不在范围内（非目标）：
  - WiFi 站点（STA）联网主链路与真实 WiFi 驱动的完整补齐（当前 waveshare 板 WiFi 设备仍为空桩，STA 连接 / 重连 / 断线处理不在本需求内）。
  - 云端会话、设备绑定、OTA、激活码等其它业务服务。
  - 声波配网、蓝牙（Blufi）配网等其它配网方式；本次只做「配置热点 + 浏览器配置页」一种。
  - 多组凭据（多 SSID）管理、凭据优先级与自动切换。
  - 配网界面的美化（二维码、表情、音效、多语言资源）。
  - QEMU 板的控制台交互任务（REPL）落地——它决定命令是否可达，不属本需求。

#### 原始需求（原文留档）

- REQ-1（监听配网状态事件）：系统须能监听主轴状态变化事件，在主轴**进入配网模式**时感知该变化并触发配网流程；该监听须走既有事件总线的统一订阅机制，不得另造第二套「直接监听状态」的通知通道。
- REQ-2（进入配网模式）：系统须能在进入配网模式时**开启配网入口**——由网络设备启动配置热点，并对外给出「热点名称」与「配置页地址」，使外部设备可接入并完成配置；启动失败须可判定（不静默继续）。
- REQ-3（呈现配网入口信息）：系统须能在配网模式内向用户呈现配网入口信息（至少含热点名与配置页地址），使用户知晓如何完成配网。
- REQ-4（接收并保存凭据）：系统须能通过配置页接收用户提交的网络凭据并**持久化保存**，使设备此后被判定为「已配网」（凭据存在即已配网，语义与既有启动判定一致）。
- REQ-5（配网成功退出）：系统须能在凭据保存成功后，驱动主轴**退出配网模式**进入运行态——沿用既有的「配网成功」应用事件，不新增状态、不改状态机既有出口契约。
- REQ-6（离开配网模式即回收）：系统须能在**离开**配网模式时（成功退出、用户跳过、配网失败等任一路径）关闭配置热点并回收相关资源，不得残留热点。
- REQ-7（不支持配网的设备）：对于直连联网、无需配网的网络设备（如以太网），系统须能判定其**不支持配网**并在进入配网模式时不做无效的开启动作，保持链路可控、可观测。
- REQ-8（分层与契约不变）：配网服务须作为**应用侧**能力实现（消费状态事件、编排流程），配网入口能力须由**网络设备**提供；状态机仍只负责状态与迁移，不得因本需求引入新的主状态或改变既有依赖方向。
  - **归属口径修订（见 REQ-11）**：配网服务的**承载层次**由「应用侧」改为「框架」——其行为职责（消费状态事件、编排流程）与其余约束（入口能力归网络设备、状态机只管状态与迁移、不新增主状态、依赖方向 `main → board_<x> → framework` 不变）继续有效。

> 后续修订（以组件 spec 现状为准）：REQ-8 承载层次被 round 6 REQ-11 修订；REQ-5「保存即成功」出口口径被 round 8 REQ-14 废止（连上才算配网成功，现判据见 F-5）。REQ→F 映射：REQ-1/6→F-2、REQ-2/3/7→F-3、REQ-4→F-4、REQ-5→F-5、REQ-8→F-1。

#### 追加轮 changelog（原文留档）

- 2026-09-17：初版，提取 REQ-1~REQ-8（监听配网状态事件 → 进入配网模式 → 保存凭据 → 退出并回收），参考 `xiaozhi-esp32-embedded` 的配网模式实现逻辑。

#### 完成报告

见同目录 `20261020_wifi-provisioning_report.md` round 1 分节（VERIFY V-1/C-1/C-2，AC-1~AC-8 全 PASS，首轮含偏差 ①–⑥ 回写）。

## round 2（2026-09-18）REQ-9 · QEMU 模拟配网（增量）

- 需求 ID：`20261020_wifi-provisioning` · 历史轮次 `round 2`
- 创建时间：2026-09-18
- 状态：done
- 涉及子工程：xiaozhi-esp32-embedded2（board_qemu 板级）
- 组件现状入口：`specs/specs/wifi-provisioning/spec/spec.md`（F-10 + AC-9）

#### 原始需求（原文留档）

- REQ-9（QEMU 模拟配网，增量）：QEMU 虚拟板须能**模拟配网模式**——其网络设备须声明支持配网（`SupportsProvisioning()==true`），并以**空实现**的 `StartConfigAp()` / `StopConfigAp()`（不启动真实无线热点、仅打印日志并返回 `ESP_OK`）与模拟的热点名 / 配置页地址参与配网流程，使「进入配网态 → 开启配置页 HTTP 服务 + 屏幕呈现 → 退出并回收」链路在无 WiFi 环境下完整可跑，用于开发期验证。

> 后续修订：REQ-7「不支持配网」落点自本轮起转移至「以太网**真机** / 4G 继承默认不支持」（旧档偏差⑦）；模拟配置页地址取值经 round 3 修正为宿主可达回环地址（旧文 `http://192.168.4.1` 期望已换代，现判据归组件 plan）。

#### 追加轮 changelog（原文留档）

- 2026-09-18：增量 REQ-9，QEMU 虚拟板支持模拟配网模式（`StartConfigAp` / `StopConfigAp` 空实现，热点名 / 配置页地址为模拟值），使无 WiFi 环境下配网链路完整可跑。

#### 完成报告

见同目录 report round 2 分节（AC-9 PASS；分层断言回归 0）。

## round 3（2026-09-18）QEMU 配置页地址修正（旧 changelog 无本轮条目 · 迁移轮补记归档位）

- 需求 ID：`20261020_wifi-provisioning` · 历史轮次 `round 3`
- 创建时间：2026-09-18
- 状态：done
- 留档说明：旧 `requirements.md` changelog **无本轮条目**、旧 `tasks.md` 未为本轮立节（组件 `tasks/tasks.md` 迁移轮已补归档位 T-9b）；本轮决策原文仅存于旧 `design.md` 偏差记录第 8 条与旧 `.loop-state.json`——按本台账 design 不整体搬入口径，此处仅如实登记轮次存在与结论：**模拟配置页地址由真机 softAP 网关 `http://192.168.4.1` 改为宿主经端口转发可达的回环地址**（否则浏览器必然打不开），AC-1/AC-6/AC-9/TP-3 的地址期望同步回正；该轮实跑「无凭据→配网态→提交→成功出口→运行态」完整链路，为 round 4 行为项的等价代答依据。现判据归组件 `plan/quickstart.md`（端口纪律 §6）。

#### 完成报告

见同目录 report round 3 分节。

## round 4（2026-09-18）REQ-10 · QEMU 配网模式开关（增量）

- 需求 ID：`20261020_wifi-provisioning` · 历史轮次 `round 4`
- 创建时间：2026-09-18
- 状态：done（AC-10 结构/构建面 PASS；开关**入库取值**现记未置位 → 迁移轮判据重述，差异转 V3 人工裁定，见组件 plan/checklist.md DEC-2）
- 涉及子工程：xiaozhi-esp32-embedded2（board_qemu 板级）
- 组件现状入口：`specs/specs/wifi-provisioning/spec/spec.md`（F-10 + AC-10/AC-35）、`plan/quickstart.md`

#### 原始需求（原文留档）

- REQ-10（QEMU 配网模式开关，增量）：QEMU 虚拟板须提供**可配置的配网模式开关**（sdkconfig 配置项 `CONFIG_BOARD_QEMU_PROVISIONING`，默认开启）：开启时按真实口径——启动读 NVS 有无 WiFi 凭据，无凭据则进入配网态、保留以太网供配置页、不主动连云端，有凭据则进运行态并联网；关闭时以太网直连、永不进配网态（等价于原「以太网直连」设备）。开关须契合工程「板级参数随组件走」规范（Kconfig 定义、sdkconfig.defaults 取值、config.h 映射 `BOARD_*` 宏）。

#### 追加轮 changelog（原文留档）

- 2026-09-18：增量 REQ-10，QEMU 板新增配网模式开关（`CONFIG_BOARD_QEMU_PROVISIONING`，默认开）；开启=真实口径进配网态、关闭=以太网直连永不进配网。

#### 完成报告

见同目录 report round 4 分节（AC-10 PASS；含漏检偏差⑪固化为「板级宏判据必须核对构建产物配置头」纪律）。

## round 5（2026-09-18）bug 修复：进入配网态后屏上看不到配网指南（REQ 语义不变 → AC-11 含判定补充）

- 需求 ID：`20261020_wifi-provisioning` · 历史轮次 `round 5`
- 创建时间：2026-09-18
- 状态：done（迁移轮按现码复核判已落地；旧 `tasks.md` 本轮 T-11~T-13 与 V-4/C-1r4/C-2r4/C-3r5 **全部未勾**而旧文件头已记 `status: done`——旧文件自相矛盾，复核结论见组件 `plan/embedded2-api.md` §4 ㉞ 与 report round 5 分节；① 字形判据载体后被矢量字体引擎换代 ㉖）
- 涉及子工程：xiaozhi-esp32-embedded2（真机板 + QEMU 板显示单元）
- 组件现状入口：`specs/specs/wifi-provisioning/spec/spec.md`（F-3 + AC-11 含判定补充；屏上真实可见归真机条件项 V2/TP-4）

#### 追加轮 changelog（原文留档）

- 2026-09-18：**bug 修复（round 5，不改 REQ 语义）**——用户反馈「进入 Provisioning 后屏幕上没有显示配网指南」。定位为三处实现缺陷：① 真机板字形集只覆盖 `hello world` 所需 8 字符，配网指南文案的字符几乎全缺（缺字形被静默跳过 ⇒ 屏上近乎全黑）；② 真机板 `GetApWebUrl()` 在 AP IP 未就绪时返回空串、未按 C3 回落 `http://192.168.4.1`（指南第三行只剩 `Open `）；③ QEMU 板 `Refresh()` 去重会丢弃「后绘制内容」的送显请求（配网指南这一帧被丢，靠 QEMU 拷贝时机巧合才偶发可见）。三处按 REQ-3/REQ-2 既有语义修复（呈现必须真的可见、地址必须可用、最后一次绘制必达面板），REQ/AC 语义与契约均未变更；明细见 `design.md` 偏差记录第 13 条、`tasks.md` round 5。

#### 完成报告

见同目录 report round 5 分节。

## round 6（2026-09-18）REQ-11 / REQ-12 · 配网服务与出口事件上提 framework（增量）

- 需求 ID：`20261020_wifi-provisioning` · 历史轮次 `round 6`
- 创建时间：2026-09-18
- 状态：done（旧 `tasks.md` T-14~T-18 与 V-5/C-1r5/C-2r5/C-3r6 未勾；迁移轮按现码判**全量已落地**并留痕，见组件 tasks round 6 分节与 report）
- 涉及子工程：xiaozhi-esp32-embedded2（framework + main）
- 组件现状入口：`specs/specs/wifi-provisioning/spec/spec.md`（F-1 + AC-13~AC-16，AC-7 口径自此修订）

#### 原始需求（原文留档）

- REQ-11（配网服务上提框架并默认装配，增量）：系统须把配网服务的**编排能力**（监听配网态变化 → 开配置热点 + 起配置页 + 保存凭据 + 呈现入口信息 → 离开时回收）作为**框架自身能力**承载，而不是主工程业务实现。
  - ① **默认启用**：框架入口装配时须**自动启用**该能力，主工程不再声明、不再启动配网服务（`main` 侧配网服务代码零残留）；
  - ② **板级无关不破**：该能力仍只经网络设备接口开热点（不直接触达无线栈），框架不得引用主工程头，依赖方向 `main → board_<x> → framework` 不变；
  - ③ **行为契约不变**：进入 / 离开配网态的时机、配置页端点与长度限制、成功 / 失败判定口径、配网成功后重新初始化网络设备以完成「配网 → 联网」闭环，均与既有实现一字不变。
- REQ-12（配网出口事件随服务上提框架，增量）：配网服务产生的**服务语义出口事件**（配网成功 / 配网失败）须与其承载者**同域**——由框架定义该事件域并产生事件；主轴状态机据该框架事件域闭合配网停留态出口（成功 ⇒ 运行入口态；失败 ⇒ 停留重试，不新增状态）。
  - ① 订阅与投递仍走**同一事件总线**与 `(base, id)` 两级标识，不得另造第二套通知通道（承 REQ-1 的机制要求）；
  - ② 主工程应用事件域**不再承载**配网成功 / 失败事件（该域只留 OTA / 绑定 / 云端会话等应用服务语义）；
  - ③ 应用侧对配网出口的迁移规则不变（含「失败不新增状态、停留重试」）。

#### 追加轮 changelog（原文留档）

- 2026-09-18：**增量 round 6（REQ-11 / REQ-12，用户要求「配网功能放到 framework 中去」）**——配网服务由应用侧（`main/services/`）上提为**框架能力**（`components/framework/provision/` 的 `framework::ProvisionService`），并由 `framework::App` 默认装配启用；其服务语义出口事件随承载者上提为**框架事件域**（`kProvisionEventBase` + `ProvisionEventId`），应用主轴状态机改订阅该域，主工程应用事件域移除配网出口事件。进入 / 离开配网态时机、配置页端点与长度限制、成功 / 失败判定、配网成功后重初始化网络设备以完成「配网 → 联网」闭环**均一字不变**；REQ-8 的**承载层次**口径被 REQ-11 修订（其余约束继续有效）。

#### 完成报告

见同目录 report round 6 分节。

## round 7（2026-09-19）REQ-13 · 配网页可选 WiFi 列表（增量）

- 需求 ID：`20261020_wifi-provisioning` · 历史轮次 `round 7`
- 创建时间：2026-09-19
- 状态：done
- 涉及子工程：xiaozhi-esp32-embedded2（framework + 双板）
- 组件现状入口：`specs/specs/wifi-provisioning/spec/spec.md`（F-6 + AC-17；页面字面锚点经迁移轮 ㉓ 换代为统一 XHR 封装，URI 注册计数现判据 4）

#### 原始需求（原文留档）

- REQ-13（配网页可选 WiFi 列表，增量）：系统须能在配网页提供**当前环境的 WiFi 列表**供用户选择，同时保留**手动输入** SSID 的能力（与参考工程 `xiaozhi-esp32-embedded` 的配置页体验一致）。
  - ① **扫描能力归网络设备**：扫描须由 `NetworkDevice` 以**板级无关**的接口提供——接口不向框架暴露 `esp_wifi` 类型（框架内 `esp_wifi` 符号计数仍为 0），由板级在各自实现内触达无线栈（QEMU 板无真实无线，返回模拟列表使该交互在无 WiFi 环境下亦可达）；
  - ② **可选 + 可输**：配置页须能读取该列表并呈现为**可选列表**（点选即把 SSID 填入输入框），且 SSID 输入框**始终可手动编辑 / 直接输入**（两者并存，不互斥）；
  - ③ **不阻塞配网**：扫描不可用（设备不支持 / 扫描失败 / 列表为空）时须**退化为纯手动输入**，配网主链路（保存凭据 → 退出配网）与页面可用性不受影响；
  - ④ **契约不变**：`POST /save` 的字段、长度限制、成功 / 失败判定与出口事件，以及进入 / 离开配网态时机、呈现文案**均不因本增量而变**。

> 后续修订（以组件 spec 现状为准）：REQ-13② 的「点选」交互经 round 11 移除可点列表、round 13 恢复，现判据为「两套点选机制并存且不互相覆盖」（AC-28② 重述，编号不动）。扫描的阻塞代价（约 1~4s、信道切换、手机短暂抖动）已写入组件工程约束。

#### 追加轮 changelog（原文留档）

- 2026-09-19：**增量 round 7（REQ-13，用户要求「wifi 名称可以读取当前 wifi 列表、可以选取、也可以自己输入」）**——配网页在既有「SSID 手动输入」之上补齐「扫描当前 WiFi 列表 → 点选填入」，扫描能力经 `NetworkDevice` 新接口 `ScanWifiAps()` 提供（板级无关，框架仍不触达 `esp_wifi`）；新增 `GET /scan` 端点返回列表 JSON，`POST /save` 契约与配网主链路不变；扫描不可用时退化为纯手动输入。

#### 完成报告

见同目录 report round 7 分节。

## round 8（2026-09-19）REQ-14~REQ-17 · 连接验证闭环（同源追加）

- 需求 ID：`20261020_wifi-provisioning` · 历史轮次 `round 8`
- 创建时间：2026-09-19
- 状态：done（结构面；本轮范围裁定只验 waveshare，QEMU 板编译 DEFERRED——由 round 15 真实切板构建闭合；TP-9/TP-10 DEFERRED）
- 涉及子工程：xiaozhi-esp32-embedded2（framework + 双板）
- 组件现状入口：`specs/specs/wifi-provisioning/spec/spec.md`（F-5 + AC-4 重述/AC-18~AC-21 + AC-33/AC-34 补录）

#### 原始需求（原文留档）

- REQ-14（保存后须真连 WiFi、连上才退出配网，增量）：系统须能在用户提交 WiFi 凭据后**真正尝试连接**该 WiFi，并**仅当连接成功（拿到 IP / 链路就绪）时才判定配网成功、退出配网模式**进入运行态；不得仅以「凭据已写入」作为配网成功判据。此条对齐参考工程 `xiaozhi-esp32-embedded` 的 `WifiBoard::TryWifiConnect()` / `Connected` 逻辑（连接成功才退出配网）。
- REQ-15（连接失败须提示原因，增量）：系统须能在 WiFi 连接失败时**向用户呈现具体的失败原因**（如密码错误、连接超时、找不到该网络、认证失败等，由网络设备提供），而非仅给出「配网失败，请重试」这类无信息提示。
- REQ-16（连接失败须回到配置页重配，增量）：系统须能在 WiFi 连接失败时**保持配网模式不退出**（重新呈现配置页 / 热点），使用户可在原流程内重新输入 WiFi 名称与密码再次尝试——形成「配置 → 真连 → 失败回配网页重来」的闭环，而非失败后直接跳出配网。此条对齐参考工程 `WifiBoard::OnWifiConnectTimeout()` → `StartWifiConfigMode()`（超时 / 失败回配网页）。
- REQ-17（连接须有超时，增量）：系统须为「保存凭据后的 WiFi 连接尝试」设置**连接超时**（超时即判定连接失败），超时须走与连接失败相同的提示原因 + 回到配置页重配闭环（REQ-15 / REQ-16），避免无限等待。

> 后续修订（以组件 spec 现状为准）：REQ-17 的超时投递形态经 round 10 变更为「板级广播带 `kTimeout` 分类的断开事实、由框架判失败」（旧锚点 `EmitNetworkConnectFailed` 在板级扫描为空，迁移轮 ㉚）；REQ-14~17 的「保存即成功」旧口径自此废止（AC-4 重述）。

#### 追加轮 changelog（原文留档）

- 2026-09-19：**同源追加 REQ-14~REQ-17（连接验证闭环，用户指出「配网模式没按 embedded 逻辑」）**——原 design（C11 闭环 / provision_service.cc）把「保存凭据」直接等同于「配网成功」（保存后立即 `net->Init()` + 投 `kProvisionOk` 退出），缺「保存后真正连接 WiFi、连接成功才退出、失败提示原因并重回配置页」闭环，偏离参考工程 `WifiBoard::TryWifiConnect()` / `OnWifiConnectTimeout()` 逻辑。追加 REQ-14（真连 + 连上才退出配网）、REQ-15（连接失败提示具体原因）、REQ-16（失败保持配网态、回配置页重配）、REQ-17（连接超时）；spec 置回 `implementing`，待 plan / implement / verify 闭环。

#### 完成报告

见同目录 report round 8 分节（含同轮 AC-22 同源 bug 修复：整页刷新清空输入，改 `/status` 轮询状态条，URI 注册 3→4）。

## round 9（2026-09-20）REQ-18 / REQ-19 · 连接成功提示与继续监听（同源追加 · 旧 tasks 无归档小节，迁移轮补记）

- 需求 ID：`20261020_wifi-provisioning` · 历史轮次 `round 9`
- 创建时间：2026-09-20
- 状态：done（结构面；页面显绿条/橙条的人工确认为可选未跑 → V2）
- 涉及子工程：xiaozhi-esp32-embedded2（framework 配置页）
- 组件现状入口：`specs/specs/wifi-provisioning/spec/spec.md`（F-7 + AC-23~AC-25）

#### 原始需求（原文留档）

- REQ-18（连接成功后前端明确提示，增量）：系统须能在 WiFi 连接成功（配置页随设备退出配网态而不可达、AP 已关闭、网络不通，后端无法再向浏览器推送任何消息）时，由前端**推断**并明确提示「WiFi 配置成功，请确认设备是否已经连网」，而非静默无提示；该提示须在已加载页面上以状态条呈现，且同样适用于 QEMU 模拟连接成功（演示桩或 `ConnectWifi` 补投 `kNetworkUp` → `Exit()` 关闭配置页致 `fetch('/status')` 失败）的场景。
- REQ-19（成功后继续监听、重进配网则提示，增量）：系统须在推断连接成功后**不停止状态监听**——前端须继续周期轮询 `GET /status`；若设备其实未真正连网、又重新进入配网态（AP 重开、`/status` 再次可达），前端须识别并弹出「设备已重新进入配网模式，上次连接可能失败，请重新配置」提示，使失败闭环对用户可见（不依赖用户在失败后才回来重填）。

> 后续修订（以组件 spec 现状为准）：原文中「演示桩」措辞随真实重配网入口落地而失效（迁移轮 ㉙ 按现状重述）；`fetch` 字面锚点随页面载体换代为统一 XHR 封装（㉓）。

#### 追加轮 changelog（原文留档）

- 2026-09-20：**同源追加 REQ-18 / REQ-19（连接成功提示与继续监听，用户指出「连接成功退出后配置页不可达、静默忽略不对，应弹出提示成功」）**——原 round 8 偏差 16 把连接成功后的 `fetch('/status')` 失败 `catch` 静默忽略，偏离「用户须明确知晓配网结果」诉求。修正：连接成功后端无法再推送（AP 已关、网络不通），由前端**推断** `fetch` 失败＝「配置页不可达＝大概率已连网成功」，渲染绿色「WiFi 配置成功，请确认设备是否已经连网」状态条；且**不停止监听**——成功后继续周期轮询，若设备其实未连网、又重新进入配网态（AP 重开、`/status` 复可达），前端识别后渲染橙色「设备已重新进入配网模式，请重新配置」提示，使失败闭环对用户可见。提交改为 AJAX（阻止默认跳转）避免清空已填内容；连接失败红条（REQ-15/AC-22）保持不变。spec 置回 `implementing`，待 implement/verify 闭环。

#### 完成报告

见同目录 report round 9 分节。

## round 10（2026-09-20）REQ-20 / REQ-21 · 连接失败判定上移 framework + 结构化 reason（同源追加）

- 需求 ID：`20261020_wifi-provisioning` · 历史轮次 `round 10`
- 创建时间：2026-09-20
- 状态：done（AC-26~27 结构 + 双板编译 PASS；真机即时红条 TP-14 可选未跑 → V2）
- 涉及子工程：xiaozhi-esp32-embedded2（framework + board_waveshare_amoled_175c）
- 组件现状入口：`specs/specs/wifi-provisioning/spec/spec.md`（F-8 + AC-26/AC-27）

#### 原始需求（原文留档）

- REQ-20（连接失败判定上移 framework，增量）：系统须把「WiFi 连接失败判定」与「断线重连策略」从板级实现**上移到 framework 的配网服务**，而非由 board 在硬件事件回调内直接决定重连 / 投连接失败事件；board 只负责提供连接 API（`ConnectWifi()`）与**广播**底层网络事件（`kNetworkUp` / `kNetworkDown`），不控制重连次数与失败结论。配网服务据 `kNetworkDown` 携带的信息决定「立即判定失败」或「有限次重连」，使板级无关性（框架不触达 `esp_wifi`）与「状态机只管状态、业务动作由事件消费者执行」的分层纪律不变（承 C4 / C17）。
- REQ-21（kNetworkDown 携带结构化 reason，增量）：系统须使 `kNetworkDown` 事件**携带结构化断开原因**（原始 WiFi reason 码 + 板级分类：确定性失败 / 临时断线），由 board 在硬件断开回调内填充、framework 配网服务据其决策；既有的「事件带 POD 载荷」机制（`PostPayload` / `PayloadAs`）须被采用。密码错误（`WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT` / `AUTH_FAIL`）等**确定性失败**须使 framework **立即判定连接失败、不重连**（避免原 5 次重连 + 30s 超时共约 44s 的无效等待，REQ-15 的「提示具体原因」体验才实时可达）；仅信号丢失 / beacon timeout 等**临时断线**才有限次重连。

#### 追加轮 changelog（原文留档）

- 2026-09-20：**同源追加 REQ-20 / REQ-21（连接失败判定上移 framework + kNetworkDown 结构化 reason，用户指出「密码失败重试 5 次太久、密码错误应一下感知」并指出「重连策略应在 framework 控制、board 只广播事件」）**——原 round 8 把重连（`kStaMaxRetry=5` + `retry_count_` + `esp_wifi_connect()`）与连接失败判定（投 `kNetworkConnectFailed`）写在 board 的 `WifiEventHandler`（`waveshare_network.cc`），违反分层纪律（board 只应提供连接 API + 广播事件）。本轮把二者上移 framework 配网服务：board 的 `WIFI_EVENT_STA_DISCONNECTED` / 连接超时只广播 `kNetworkDown`（携带 `NetworkDownInfo{kind}`），不再重连、不再投 `kNetworkConnectFailed`；framework 据 `kind` 决策「确定性失败 → 直接 Post kNetworkConnectFailed（触发现有失败呈现 + 状态机回退）」或「临时断线 → 有限次 `net->ConnectWifi()` 重连」。`kNetworkConnectFailed` 契约保留（仅投出方由 board 改为 framework）。spec 置回 `implementing`，待 implement/verify 闭环。

#### 完成报告

见同目录 report round 10 分节（连带使旧 AC-21「板级超时即投连接失败」措辞失效，迁移轮 ㉚ 对齐）。

## round 11（2026-09-20）配置页脚本 bug 修复 + 去冗余（同源，REQ/契约语义不变 → AC-28）

- 需求 ID：`20261020_wifi-provisioning` · 历史轮次 `round 11`
- 创建时间：2026-09-20
- 状态：done（AC-28① 成立；② 的「不得出现按钮渲染」判据被 round 13 废止，现判据「两套点选机制并存」）
- 涉及子工程：xiaozhi-esp32-embedded2（framework 配置页脚本）
- 组件现状入口：`specs/specs/wifi-provisioning/spec/spec.md`（F-6 + AC-28）

#### 追加轮 changelog（原文留档）

- 2026-09-20：**同源 bug 修复 + 去冗余（round 11，用户要求修复配置页脚本两处，不改 REQ/契约语义）**——① **bug 修复（绑 REQ-15）**：原 `POST /save` 提交的 AJAX 在 400（保存失败 / 参数非法）时仍 `startPoll()` 并置 `phase='connecting'`，但失败分支未设 `connecting_` / `last_connect_error_`，前端 `poll /status` 拿到 `connecting=false, error=""` 后永远显示蓝色「正在连接 WiFi…」、无法自行恢复；改为 `.then` 内检查 `r.ok`，400 时显红条「保存失败，请重试。」并 `stopPoll()`。② **去冗余（绑 REQ-13②）**：原 `scan()`` 同时渲染 `<datalist>` 原生下拉与「可点按钮列表」两套机制（重复），移除按钮列表、仅留 datalist 原生点选（仍满足 REQ-13②「点选即把 SSID 填入」），`aplistbox` 保留文字状态。REQ/契约语义未变，属既定行为修正，按 §⑥ 排查/修复豁免（已有 wifi-provisioning spec 兜底）；双板 `idf.py build` 通过（AC-28）。

#### 完成报告

见同目录 report round 11 分节。

## round 12（2026-09-20）配置页「保存并连接」按钮提交后禁用（同源交互改进 → AC-29）

- 需求 ID：`20261020_wifi-provisioning` · 历史轮次 `round 12`
- 创建时间：2026-09-20
- 状态：done（AC-29 判据经迁移轮 ㉔ 按现状重述：置真于提交前、置回于失败与重配分支，旧 `btn.disabled=false` 字面不存在）
- 涉及子工程：xiaozhi-esp32-embedded2（framework 配置页脚本）
- 组件现状入口：`specs/specs/wifi-provisioning/spec/spec.md`（F-6 + AC-29）

#### 追加轮 changelog（原文留档）

- 2026-09-20：**同源交互改进（round 12，用户要求「点击保存并连接后禁用按钮」，不改 REQ/契约语义）**——在 `POST /save` 提交 AJAX 中将「保存并连接」提交按钮置 `disabled=true`（防重复点击）；保存失败（HTTP 400）时重新置 `disabled=false`（允许重填重试）；成功 / 网络层异常（继续轮询）保持禁用。`POST /save` 契约与 `GET /status` 字段不变。属既定交互的边界补全，按 §⑦ 同源增量回原 spec 追加（AC-29）；双板 `idf.py build` 通过。

#### 完成报告

见同目录 report round 12 分节。

## round 13（2026-09-20）恢复可点击 SSID 列表填充 + 引导语（同源交互修正 → AC-30）

- 需求 ID：`20261020_wifi-provisioning` · 历史轮次 `round 13`
- 创建时间：2026-09-20
- 状态：done
- 涉及子工程：xiaozhi-esp32-embedded2（framework 配置页脚本）
- 组件现状入口：`specs/specs/wifi-provisioning/spec/spec.md`（F-6 + AC-30，AC-28② 判据自此改为「两套机制并存」）

#### 追加轮 changelog（原文留档）

- 2026-09-20：**同源交互修正（round 13，用户实测 `<datalist>` 无法下拉，恢复可点击填充列表）**——round 11 去冗余误判：用户浏览器环境 `<datalist>` 根本不弹出下拉，导致 SSID 无法选择。恢复可点击列表——`scan()` 渲染每 AP 一个 `<button>`，点击 `onclick` 把 `ap.ssid` 填入 `#ssid`，文本走 `textContent` 防 XSS；列表上方加引导语「已扫描到 N 个 WiFi，点击下方任一名称即可自动填入：」。`<datalist>` 保留不冲突。`GET /scan` / `POST /save` 契约不变。属既定交互的修正（回退 round 11 过度简化），按 §⑦ 同源增量回原 spec 追加（AC-30）；双板 `idf.py build` 通过。

#### 完成报告

见同目录 report round 13 分节。

## round 14（2026-09-21）REQ-22 · 退出配网切模式关 AP + STA 自愈 + 切 Running 时序前置（同源追加 · 跨组件交叉项 → AC-31）

- 需求 ID：`20261020_wifi-provisioning` · 历史轮次 `round 14`
- 创建时间：2026-09-21
- 状态：done（结构 + 双板构建判已落地，与 `specs/specs/ota/` 登记证据一致——ota tasks T5 / ota 台账 U-3；运行级 TP-17 **SKIPPED（无真机）** 不构成未落地；旧 AC-31 第①条与现码冲突，迁移轮按现码重写判据 ㉗，见组件 plan/checklist.md DEC-1）
- 涉及子工程：xiaozhi-esp32-embedded2（framework + board_waveshare_amoled_175c）；跨组件：ota（F-5 门控前置依赖）、websocket2
- 组件现状入口：`specs/specs/wifi-provisioning/spec/spec.md`（F-9 + AC-31/AC-36）

#### 原始需求（原文留档）

- REQ-22（退出配网切模式关 AP + STA 自愈 + 切 Running 时序前置，增量）：系统须在退出配网模式、关闭配置热点时**切 WiFi 模式关 AP**（满足 REQ-6「离开配网须关闭热点、不得残留热点」，**不得保持 APSTA 残留开放热点**）；`StopConfigAp()` 同步下发 `set_mode(STA)` 后**立即返回**（`kNetworkDown` 由 WiFi 事件循环**异步**投出，故「函数返回」≠「事件落地」），须在观测到该自伤断线后由 framework `ConnectWifi()` 恢复 STA（**不可**在 `StopConfigAp()` 内同步 `esp_wifi_connect()`——与 `set_mode` 异步断线竞态会被驱动拒为 no-op）；且主状态切到 Running 须**待 `StopConfigAp()` 完成 + STA 重新连上（post-heal `kNetworkUp`）之后**再发生，使虚假 `kNetworkDown` 与真实 `kNetworkUp`（自愈）都落在 Running 之前，避免下游 OTA/WebSocket 在 Running 内被误杀。
  - 来源：用户实测配网成功退出后，日志出现 `WifiUp -> WifiDown`（`state_machine` 无条件将 `kNetworkDown` 置 `WifiDown`），根因为 `StopConfigAp()` 以 `esp_wifi_set_mode(WIFI_MODE_STA)` 切模式关 AP 触发 WiFi 驱动重启、连带断开已连 STA、广播 `WIFI_EVENT_STA_DISCONNECTED` → 板级投 `kNetworkDown`；该 down 发生于配网态内 `kNetworkUp` 之后、运行态之前，既非真实掉网、又因 round 8 偏差 4「只切模式不重连」后 STA 不自动重连而令传输层永久关死。
  - 验收绑定：AC-31

#### 追加轮 changelog（原文留档）

- 2026-09-21：同源追加 REQ-22（退出配网不自伤断网）。来源：ota 生命周期门控（REQ-7~REQ-10）要求退出运行态拆除 OTA/WS，但配网退出时 `StopConfigAp` 切 STA 模式会自伤断开已连 STA、投虚假 `kNetworkDown`，令依赖它的 WebSocket 永久关死；该需求与 REQ-6「关闭热点」存在须在 design 阶段定夺的张力。验收绑定 AC-31。

#### 完成报告

见同目录 report round 14 分节。

## round 15（2026-09-21）REQ-23 · 连接总超时看门狗不得误报健康链路（同源追加 + 收敛 → AC-32）

- 需求 ID：`20261020_wifi-provisioning` · 历史轮次 `round 15`
- 创建时间：2026-09-21
- 状态：done（AC-32 PASS：TP-18 结构 + TP-19 真实切板双板构建；TP-20 真机可选未跑 **SKIPPED** → V1）
- 涉及子工程：xiaozhi-esp32-embedded2（framework + board_waveshare_amoled_175c）
- 组件现状入口：`specs/specs/wifi-provisioning/spec/spec.md`（F-9 + AC-32/AC-36）

#### 原始需求（原文留档）

- REQ-23（连接总超时看门狗不得误报健康链路，增量）：连接总超时看门狗（REQ-17 的 30s `esp_timer`）只对「**正在建立的连接**」计时，不得对**已处于连接态的 STA**（链路事实 `up`、保留既有 IP）生效——板级连接入口（`ConnectWifi()` → `TryStartSta()`）在 STA 已连接时不得重复发起 `esp_wifi_connect()`、不得武装超时定时器；看门狗到期触发时若链路事实已 up，须静默自清（取消定时、不改广播事实），**不得**投 `kNetworkDown` 把健康链路误判为断开。退出配网自愈兜底（`OnExitingTimeout`）在 STA 已连接时同样不得对健康链路重复发起连接。目的：避免「框架网络态被误打成 `WifiDown` → 下游 OTA 不建 WebSocket / 重连逻辑被误挡」的假故障。
  - 来源：用户实测退出配网后 30s 出现 `sta connect timeout after 30000 ms` → `WifiUp -> WifiDown`，但全程**无真实断链**（无 `WIFI_EVENT_STA_DISCONNECTED`，OTA 请求还能收到服务端 RST，证明 IP 层全程连通）。根因链：REQ-22 修复后 `StopConfigAp()` 在 `up_==true` 时特意保留连接不重连 ⇒ 不再有新 got-IP ⇒ post-heal `kNetworkUp` 永远等不到 ⇒ 5s 自愈兜底 `OnExitingTimeout()` 对**已连接**的 STA 再调 `ConnectWifi()`，`TryStartSta()` 无条件武装 30s 看门狗并重复 `esp_wifi_connect()`；已连接状态下重复 connect 不产生新 got-IP（定时器只在 got-IP 时停表）⇒ 看门狗到期误报 `kNetworkDown(kTimeout)`。
  - 验收绑定：AC-32

#### 追加轮 changelog（原文留档）

- 2026-09-21：同源追加 REQ-23（连接总超时看门狗不得误报健康链路）。来源：用户实测 round 14 修复后退出配网 30s 仍出现 `sta connect timeout` → `WifiUp -> WifiDown`，但全程无真实断链（无 `WIFI_EVENT_STA_DISCONNECTED`）——根因为「保留连接 ⇒ 无新 got-IP ⇒ post-heal `kNetworkUp` 永不出现 ⇒ 5s 自愈兜底对已连接 STA 重复 `ConnectWifi()` ⇒ 看门狗误报」。验收绑定 AC-32。
- 2026-09-21：**round 15 收敛（REQ-23 / AC-32 全 PASS，spec 复置 done）**——三重守卫落地：① 板级 `TryStartSta()` 已连接短路（重播 `kNetworkUp`、不武装看门狗、不重复 connect）；② 板级看门狗到期 `IsUp()` 自清（不投 `kNetworkDown`）；③ framework `OnExitingTimeout()` 健康链路跳过重连直接切 Running。VERIFY：TP-18 结构断言全命中；TP-19 双板构建 EXIT=0（waveshare 默认 + `XIAOZHI_BOARD=qemu idf.py reconfigure && build` 真实切板通过，验后恢复默认板）；TP-20 真机可选未跑。另：既往轮次「XIAOZHI_BOARD=qemu idf.py build」存在**未触发 reconfigure、实际仍编 waveshare** 的验证假绿隐患，本轮已改用 `reconfigure` 显式切板并修正口径。

#### 完成报告

见同目录 report round 15 分节。

## 20261020_wifi-provisioning 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_wifi-provisioning`
- 创建时间：2026-10-20（组件侧迁移执行于 2026-10-21）
- 状态：done（组件整体 REQ-1~23 全部已落地；真机运行级条件项 TP-4/TP-10/TP-14/TP-17/TP-20 记 SKIPPED 不判 FAIL，见组件 `spec/spec.md` front-matter 与 `.loop-state.json`）
- 涉及子工程：specs（规格资产），不动固件代码
- 组件现状入口：全组件 `specs/specs/wifi-provisioning/`（spec 五件 + plan 五件 + tasks + review + `.loop-state.json` 共 11 个在册文件；组件五件套含本台账共 12 处交付）

#### 迁移轮工单登记

按新 spec 规范将 wifi-provisioning 自旧四文件结构迁入**聚合根五件套**并按当前实现重新对齐：

- 组织重切：REQ-1~23 按**能力域**单一维度重切 F-1~F-10（REQ→F 映射表含处置理由，见组件 `spec/spec.md`）；AC-1~32 原号零变更、迁移轮补录 AC-33~37（实现已在码而旧清单无 AC 承载：连接不支持回落 / 重初始化幂等与 netif 预建 / 配网态 got-IP 源头抑制 / 退出自愈有界兜底 / SSID 32·密码 64·表单体 1024 三上界）；TP-1~20 原号保留、新增 TP-21~25。
- 实现对齐：以现码为唯一事实源复跑全部结构断言，修正 9 处漂移 + 2 处补记（㉒–㉞，逐条记 `plan/embedded2-api.md` §4）；跨组件交叉项 REQ-22/AC-31 判已落地并与 ota 组件登记证据（T5/U-3）自证一致（DEC-1）；虚拟板配网开关入库取值差异转 V3（DEC-2）。
- 旧档矛盾留痕校正：旧 `tasks.md` round 5/6/8 多项已落地却未勾、round 3 与 round 9 无归档小节、旧头 `status: done` 与未勾项并存——均按现码复核并在组件 `tasks/tasks.md`（勾选口径修正 `[x]/[?]/[ ]`）、`review/review.md`、`.loop-state.json` 留痕。
- 本台账：**T-38 承诺的需求级交付文件**（"requirement.md 十五轮原文 + 迁移轮工单 + AC 原文留档；同名 report 逐轮留档 + `[migration+realignment]` 收尾段"）。时序如实登记：组件侧文件先交付并把本目录当作已交付引用，本目录由后续任务（2026-10-21）补建落地，补齐后引用成立。
- 收口边界（本轮未执行，移交人工）：`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md` 共享索引指向改写与旧 `specs/wifi-provisioning/` 目录处置；旧目录与新目录并存期间权威口径以新路径为准（旧档仅作历史留档，原样保留于 `specs/wifi-provisioning/`）。

#### 完成报告

见同目录 `20261020_wifi-provisioning_report.md` 的 `[migration+realignment]` 收尾节。

## 验收标准原文留档（AC-1~32 旧 `spec.md` 逐字 + 迁移轮新增 AC-33~37 另注）

> 本节逐字留档旧 `specs/wifi-provisioning/spec.md` 的 AC-1~AC-32 原文（含各轮增量小节的原文措辞；旧文件中各增量段为同级 `##` 标题，为不破坏本台账分节层级降为 `###`，文字未动）。**旧 `spec.md` 止于 AC-32**：任务口径所称「AC-1~37」中，AC-33~AC-37 系迁移轮对齐补录、旧原文不存在，其出处与原文另列于本节末（源自组件 `specs/specs/wifi-provisioning/spec/spec.md`，非旧档留档）。现状判据（新目录路径、对齐口径与命令）一律以 `specs/specs/wifi-provisioning/plan/quickstart.md` 为准；下文带 `main/services/`、`http://192.168.4.1`、`fetch(...)`、`btn.disabled=false` 等旧符号/旧锚点者为**当轮历史事实**，换代对照见组件 `plan/embedded2-api.md` §4 ㉒–㉞。

### 验收标准

- AC-1（绑 REQ-2、REQ-7）：`framework::NetworkDevice` 齐备 5 个配网能力虚函数——`SupportsProvisioning()` / `StartConfigAp()` / `StopConfigAp()` / `GetApSsid()` / `GetApWebUrl()`，基类默认 `SupportsProvisioning()` 返回 `false`（直连设备进配网态不做无效动作）；`board_waveshare_amoled_175c` 的 `WifiNetworkDevice` 覆写 `SupportsProvisioning()` 返回 `true` 并实现 AP 启停（热点名形如 `Xiaozhi-3A7F`）；`components/board_qemu/` 的 `QemuNetworkDevice` 覆写为**模拟配网**：`SupportsProvisioning()` 返回 `true`、`StartConfigAp()` / `StopConfigAp()` 空实现、`GetApSsid()` 返回 `"Xiaozhi-QEMU"`、`GetApWebUrl()` 返回 `"http://127.0.0.1:8088"`。验证：TP-1 结构断言（`grep` 命中上述符号，`qemu_network.cc` / `qemu_devices.h` 内 `SupportsProvisioning` 计数 ≥ 1）+ TP-2 双板构建通过。

- AC-2（绑 REQ-1）：`app::ProvisionService` 继承 `framework::Subscriber`，在 `App::SetupEventListeners()` 内订阅 `kStateEventBase`（`kAnyEventId`）；`OnEvent` 以载荷 `framework::MainStateChange` 判定——`to == kProvisioning` 为进入、`from == kProvisioning && to != kProvisioning` 为离开；订阅点在装配顺序上早于板级创建与 `kBootComplete` 广播（即无凭据启动直接进配网态这一次迁移**不会漏**）。验证：TP-1 结构断言 + TP-2 构建 + TP-3 QEMU 日志显示首次进配网态即被服务捕获。

- AC-3（绑 REQ-4）：`framework::Provision` 齐备 `kWifiSsidKey` / `kWifiPassKey` / `SaveWifiCredential()`；`SaveWifiCredential()` 经 `Storage::nvs()` 写 `wifi_cred=1` + `wifi_ssid` + `wifi_pass`，三者全部成功才返回 `true`；`HasWifiCredential()` 判定口径不变（仍只判 `wifi_cred` 是否存在）。验证：TP-1 结构断言（`provision.h` 命中两个新键与 `SaveWifiCredential`，`provision.cc` 命中 3 处写入与 `nvs_commit` 路径）+ TP-2 构建。

- AC-4（绑 REQ-5）：配置页 `POST /save` 校验并保存凭据后，经总线投递 `kAppEventBase` / `AppEventId::kProvisionOk`（成功）或 `AppEventId::kProvisionFail`（失败 / 参数非法）；主轴状态机**不新增**出口分支（既有 `kProvisionOk` → 运行入口态规则原样生效）。验证：TP-1 结构断言（`provision_service.cc` 命中两处 `Bus().Post(kAppEventBase` 与 `kProvisionOk` / `kProvisionFail`；`app_state_machine.cc` 的 `kProvisionOk` 分支未被改动）+ TP-2 构建。

- AC-5（绑 REQ-6）：`Exit()` 内齐备 `httpd_stop()` 与 `StopConfigAp()`，且**只由**「离开配网态」这一分支调用——配网成功（`kProvisionOk`）、用户跳过（`Board::kSkip`）、配网失败三条路径共用同一回收出口。验证：TP-1 结构断言（`Exit` 内两处停止调用；`OnEvent` 内离开分支计数 1）+ TP-3 QEMU 日志出现「退出配网模式」。

- AC-6（绑 REQ-3）：`Present()` 齐备呈现逻辑——打印 `[provision] 配网模式：热点 "<ssid>"，浏览器访问 <url>`，且 `GetDisplay()` 非空时执行 `Clear()` + 两行 `DrawText()` + `Refresh()`、为空时不崩溃。验证：TP-1 结构断言（`Present` 内齐备 `GetDisplay()` 判空 + `Clear` / `DrawText` / `Refresh`）+ TP-3 **QEMU 日志出现** `[provision] 配网模式：热点 "Xiaozhi-QEMU"，浏览器访问 http://127.0.0.1:8088`（QEMU 自 REQ-9 起支持模拟配网，走完整呈现分支）。

- AC-7（绑 REQ-8，**口径已被 AC-13 修订**）：分层与依赖方向不变——`components/framework/` 内 `esp_wifi` 符号计数为 0（配网服务上提后 `httpd` **允许**存在：配置页本体随服务入框架，见 AC-13）；`main` 侧不直接调用 `esp_wifi`（开热点只经 `NetworkDevice` 接口）；框架不 `#include` 任何主工程头。验证：TP-1 结构断言（`esp_wifi` 与主工程头两处计数为 0）+ TP-2 双板构建通过。

- AC-8（绑 REQ-1、REQ-2、REQ-6，端到端）：QEMU 运行可观测完整链路——运行态 → 进入配网态（服务捕获并响应）→ 离开配网态（服务回收）→ 回到运行入口态。验证：TP-3（`./gen_qemu_flash.sh` 后以端口 5595 / 5597 启动，**避开**用户占用的 5555 / 5557）日志序列齐备。

- AC-9（绑 REQ-9，QEMU 模拟配网）：QEMU 虚拟板的网络设备须覆写 `SupportsProvisioning()` 返回 `true`，并以空实现 `StartConfigAp()` / `StopConfigAp()`（仅打印、返回 `ESP_OK`）与模拟的热点名 / 配置页地址参与配网流程；QEMU 运行进入配网态后须出现 `[provision] 配网模式：热点 "Xiaozhi-QEMU" ...`（呈现分支走通）、退出时出现 `[provision] 退出配网模式`，且**不**启动任何真实无线热点。验证：TP-1 结构断言（`qemu_network.cc` / `qemu_devices.h` 命中 `SupportsProvisioning` / `StartConfigAp` / `StopConfigAp` / `GetApSsid` / `GetApWebUrl`）+ TP-3 QEMU 日志序列。

- AC-10（绑 REQ-10）：`components/board_qemu/Kconfig` 定义 `BOARD_QEMU_PROVISIONING`（`bool` 默认 `y`）；`sdkconfig.defaults` 含 `CONFIG_BOARD_QEMU_PROVISIONING=y`；`config.h` 映射 `BOARD_QEMU_PROVISIONING` 宏；`qemu_network.cc` 的 `RequiresProvisioning()` 受宏分支——开启（`#ifdef BOARD_QEMU_PROVISIONING`）等价于 `!HasWifiCredential()`、关闭 `return false`。验证：TP-1 结构断言（`Kconfig` 命中 `BOARD_QEMU_PROVISIONING`、`sdkconfig.defaults` 命中 `=y`、`config.h` 命中映射、`qemu_network.cc` 命中 `#ifdef BOARD_QEMU_PROVISIONING`）+ TP-2 双板构建通过（启用 Kconfig 后 QEMU 仍可构建、1.75C 不受影响）。

- AC-11（绑 REQ-3，屏幕呈现细化）：配网态在**有屏设备**上以步骤式精简呈现热点名与访问地址——`Present()` 经 `GetDisplay()` 输出三行：`WiFi Setup` / `AP: <ssid>` / `Open <host:port>`（`<host:port>` 为 `GetApWebUrl()` 去协议前缀），适配小屏（466×466、字高 32px、约 19 字/行）；屏幕点阵仅支持 ASCII，故呈现文案为英文，中文提示仍由 `printf` 日志全量输出。验证：TP-1 结构断言（`Present` 内三处 `DrawText` 调用、含 `AP: ` / `Open ` 字面量、URL 经去协议前缀处理）+ TP-3 QEMU 日志出现 `[provision] 配网模式：热点 "Xiaozhi-QEMU"，浏览器访问 http://127.0.0.1:8088`。

- AC-12（绑 REQ-11）：`main/state/app_state_machine.cc` 的 `AppStateMachine::NeedsProvisioning()` 在返回前打印诊断日志 `[app] 是否需要进入配网模式: 是/否`（覆盖「网络设备 `RequiresProvisioning()`」与「无板回落 NVS 口径」两条分支），且日志为纯观测、不改变启动判定与状态迁移。验证：TP-1 结构断言（`app_state_machine.cc` 命中 `NeedsProvisioning` 内的 `是否需要进入配网模式` 字面量，且位于 `return` 之前）+ TP-2 默认 QEMU `idf.py build` 通过。

- AC-11 判定补充（round 5，「进入配网态后屏上看不到配网指南」缺陷修复；意图不变、只把「呈现必须真的可见」落成可判定项）：
  ① **真机板字形覆盖**：`components/board_waveshare_amoled_175c/waveshare_display.cc` 的 `kGlyphs` 须覆盖 `Present()` 三行文案 + 真机热点名 / 地址所需全部字符（`WiFi Setup` / `AP: ` / `Open ` / `Xiaozhi-` / 大写十六进制 A–F / `192.168.4.1` 的 0–9 与 `.` `:` `-`）；取证脚本比对「文案字符集 − 字形集」须为空。
  ② **真机板地址非空**：`waveshare_network.cc` 的 `GetApWebUrl()` 在 AP netif 为空 / IP 未就绪（`0.0.0.0`）时按 C3 回落 `http://192.168.4.1`（命中字面量），不再返回空串。
  ③ **QEMU 板送显不丢帧**：`components/board_qemu/qemu_display.cc` 的送显须「脏标记 + 任务收尾补帧」——`Refresh()` 只置 `dirty_`，送显任务 `while (dirty_)` 循环到无新内容才退出，并在清 `refresh_running_` 后对交错的脏标记再兜底起一次任务。判定以**面板停留内容**为准（送显次数不必等于绘制次数：任务会把最新帧一次送达）——QEMU 运行（SDL 后端）后，宿主抓屏与 guest 帧缓冲取证须显示**指南三行**（y≈120 / 184 / 248、左对齐 x=0），而非演示文案（单行居中 y≈217）；且日志中 `frame pushed` 出现在 `[provision] 配网模式` **之后**（送的是最后一次绘制的内容）。
  验证：结构断言（字形覆盖脚本 + `grep` 回落字面量 + `dirty_` 补帧分支）+ 双板 `idf.py build` + QEMU 运行取证。

### 验收标准（同源增量，round 6：配网服务上提 framework）

- AC-13（绑 REQ-11）：配网服务归属**框架**、`main` 侧零残留、依赖方向不变。验证：
  - `test -e xiaozhi-esp32-embedded2/components/framework/provision/include/provision_service.h && test -e xiaozhi-esp32-embedded2/components/framework/provision/provision_service.cc` 返回 0；
  - `grep -nE "class ProvisionService : public Subscriber" xiaozhi-esp32-embedded2/components/framework/provision/include/provision_service.h` 命中；
  - `test ! -e xiaozhi-esp32-embedded2/main/services/provision_service.cc && test ! -e xiaozhi-esp32-embedded2/main/services/include/provision_service.h` 返回 0；
  - `grep -rInE "provision_service|ProvisionService|provision_svc_" xiaozhi-esp32-embedded2/main` 返回空（`main` 侧配网服务零残留）；
  - `grep -nE "provision/provision_service.cc|\"provision/include\"|esp_http_server" xiaozhi-esp32-embedded2/components/framework/CMakeLists.txt` 三项全命中；`grep -nE "services/provision_service" xiaozhi-esp32-embedded2/main/CMakeLists.txt` 返回空；
  - `grep -rInE "#include \"(app_events|application)" xiaozhi-esp32-embedded2/components/framework` 返回空（框架不引主工程头）。

- AC-14（绑 REQ-11②③）：配网服务行为契约与板级无关性不变。验证：
  - `grep -cE "SupportsProvisioning|StartConfigAp|StopConfigAp|GetApSsid|GetApWebUrl" xiaozhi-esp32-embedded2/components/framework/provision/provision_service.cc` ≥ 5（开热点只经网络设备接口）；
  - 同文件 `grep -c "httpd_register_uri_handler"` = 2、`grep -c "httpd_stop"` = 1、命中 `kConfigPageHtml` / `UrlDecode` / `FormValue` / `SaveWifiCredential` / `GetDisplay()`（配置页 + 保存 + 呈现判空齐备）；
  - `grep -rIn "esp_wifi" xiaozhi-esp32-embedded2/components/framework` 返回空（框架不触达无线栈）。

- AC-15（绑 REQ-12）：配网出口事件域在框架、应用状态机订阅之、应用事件域已清理。验证：
  - `grep -nE "kProvisionEventBase" xiaozhi-esp32-embedded2/components/framework/event/include/event_bases.h` 与 `.../components/framework/event/event_bases.cc` 各命中；
  - `grep -nE "enum class ProvisionEventId" xiaozhi-esp32-embedded2/components/framework/event/include/provision_event.h` 命中，且同文件命中 `kProvisionOk` / `kProvisionFail`；
  - `grep -nE "kProvisionEventBase" xiaozhi-esp32-embedded2/main/state/app_state_machine.cc` 与 `grep -nE "framework::ProvisionEventId::kProvisionOk" 同文件` 命中；
  - `grep -rInE "kProvisionOk|kProvisionFail" xiaozhi-esp32-embedded2/main/include/app_events.h xiaozhi-esp32-embedded2/main/app_events.cc` 返回空；
  - `grep -nE "kProvisionEventBase" xiaozhi-esp32-embedded2/components/framework/event/event_names.cc` 命中（日志可读性）。

- AC-16（绑 REQ-11①，端到端）：框架默认装配且链路行为不变。验证：
  - `grep -nE "ProvisionService provision_svc_" xiaozhi-esp32-embedded2/components/framework/app/include/app.h` 命中；
  - `grep -nE "provision_svc_.Start\(this\)" xiaozhi-esp32-embedded2/components/framework/app/app.cc` 命中，且行号**早于**同文件 `SetupEventListeners()` 调用行号（订阅早于启动完成广播的时序保证）；
  - TP-2 双板构建通过；TP-3 QEMU 运行日志链路齐备且出现 `kProvisionEventBase::kProvisionOk`。

### 验收标准（同源增量，round 7：配网页可选 WiFi 列表）

- AC-17（绑 REQ-13）：配网页提供「当前 WiFi 列表可选 + SSID 可手动输入」，扫描能力经板级无关的网络设备接口提供。验证：
  - **① 接口板级无关**：`grep -nE "struct WifiApInfo|ScanWifiAps" xiaozhi-esp32-embedded2/components/framework/device/network.h` 命中二者，且同文件 `ScanWifiAps` 默认实现返回 `ESP_ERR_NOT_SUPPORTED`；`grep -rIn "esp_wifi" xiaozhi-esp32-embedded2/components/framework` 返回空（框架仍不触达无线栈）。
  - **② 端点与配置页**：`grep -nE "ScanHandler|\"/scan\"|ScanWifiAps|JsonEscape" xiaozhi-esp32-embedded2/components/framework/provision/provision_service.cc` 四项全命中；`grep -c "httpd_register_uri_handler"` = 4（含同源 bug 修复新增的 /status，见 AC-22）；同文件页面字面量命中 `fetch('/scan')`、`name=\"ssid\"`、`<datalist`（可选列表 + 手动输入并存）；`grep -nE "ScanHandler" .../provision/include/provision_service.h` 命中（声明齐备）。
  - **③ 双板实现**：`grep -nE "ScanWifiAps" xiaozhi-esp32-embedded2/components/board_waveshare_amoled_175c/{include/waveshare_devices.h,waveshare_network.cc}` 各命中，且 `.cc` 命中 `esp_wifi_scan_start` 与 `WIFI_MODE_APSTA`、命中 `sta_configured_`（APSTA 副作用守卫）；`grep -nE "ScanWifiAps" xiaozhi-esp32-embedded2/components/board_qemu/{include/qemu_devices.h,qemu_network.cc}` 各命中，且 `.cc` 命中模拟 SSID 字面量 `Xiaozhi-Demo-`。
  - **④ 构建**：默认 QEMU `idf.py build` 通过；1.75C 按**有效判定**（备份 `sdkconfig` → 删除 → `XIAOZHI_BOARD=waveshare_amoled_175c idf.py build`）通过，验后恢复默认 QEMU。
  - **⑤ QEMU 行为**：空 NVS 镜像自启 QEMU（端口避开用户占用的 5555 / 5557；配置页经 hostfwd 转发到宿主端口）后，`curl GET /scan` 返回合法 JSON 且 `aps` 含模拟 SSID（如 `Xiaozhi-Demo-2G`）；`curl GET /` 返回页面含 `fetch('/scan')` 与 `name="ssid"`；配网态日志**不出现** STA 重连 / 连接失败序列（守卫生效）。

### 验收标准（同源增量，round 8：连接验证闭环 REQ-14~REQ-17）

- AC-18（绑 REQ-14）：配网出口判定须从「凭据写入」改为「WiFi 真正连接成功」。`ProvisionService::SaveHandler` 保存成功须调用 `net->ConnectWifi()` 发起真实连接并返回「连接中」页（不再返回「配网成功」、不投 `kProvisionOk`）；仅在收到 `kNetworkUp`（连接成功）时才投 `kProvisionOk` 退出配网态。验证：TP-7 结构断言（`provision_service.cc` 命中 `ConnectWifi` 调用；`SaveHandler` 保存成功返回路径**不再**出现「配网成功」字面量；`OnEvent` 命中 `kNetworkUp` → `kProvisionOk` 分支）+ TP-9 QEMU 日志序列（保存后先「连接中」、收 `kNetworkUp` 后才 `kProvisionEventBase::kProvisionOk` → 退出）。
- AC-19（绑 REQ-15）：连接失败须向用户呈现具体原因。`NetworkDevice` 须新增 `GetLastConnectError()`（默认空串），waveshare 板从 `WIFI_EVENT_STA_DISCONNECTED` 的 `reason` 映射原因文案（密码错误 / 找不到该 WiFi / 连接超时 / 认证失败等）；配置页 `GET /` 在最近一次失败原因非空时渲染红色提示行。验证：TP-7 结构断言（`network.h` 命中 `GetLastConnectError`；`waveshare_network.cc` 命中 `reason` 映射与覆写；`provision_service.cc` 的 `BuildConfigPage` 命中 `last_connect_error_` 注入）+ TP-10 真机（错误密码 → 页面显示「密码错误」，本轮可选）。
- AC-20（绑 REQ-16）：连接失败须保持配网态、回到配置页重配。`ProvisionService` 收 `kNetworkConnectFailed`（active_ 期间）须存失败原因、重新 `Present()`、**不**投 `kProvisionOk`、不 `Exit()`（配置页 HTTP 服务保持在线）；状态机既有的 `kNetworkConnectFailed` 分支（仅运行态回退 A2）不改、配网态内收到保持当前态。验证：TP-7 结构断言（`OnEvent` 命中 `kNetworkConnectFailed` 分支且**不**含 `kProvisionOk` / `Exit` 调用；`app_state_machine.cc` 的 `kNetworkConnectFailed` 分支未被改动）+ TP-10 真机（错误密码后热点仍在、可重填提交，本轮可选）。
- AC-21（绑 REQ-17）：连接须有超时，超时走「失败 → 提示原因 → 重配」同一闭环。waveshare 板 `TryStartSta()` 发起连接后须启动连接总超时 `esp_timer`（建议 30s），超时未拿到 IP 即投 `kNetworkConnectFailed`（原因「连接超时」）；QEMU 板不触发（无真实失败）。验证：TP-7 结构断言（`waveshare_network.cc` 命中 `esp_timer` 连接超时与 `EmitNetworkConnectFailed`）+ TP-8 双板 `idf.py build` 通过。

- AC-22（同源增量 bug 修复，绑 REQ-15 / REQ-16）：配网页不得整页刷新清空用户输入（round 8 偏差 5 引入的 `location.reload()` 副作用）。配置页以 AJAX（`setInterval(fetch('/status'),3000)`）仅更新顶部状态条（`#statusbar`），不重建表单；`POST /save` 契约与配网主链路不变。`GET /status` 返回 `{"connecting":<bool>,"error":"<原因>"}`（`error` 经 `JsonEscape` 转义）。`BuildConfigPage` 的提示条注入位置由 `<body>` 改为 `#statusbar` 容器（初始 / 提交后显示当前状态，后续由前端轮询续更）；注册 URI 计数由 3（`/` / `/scan` / `/save`）变为 4（+`/status`）。验证：TP-7 结构断言（`provision_service.cc` 命中 `StatusHandler` 声明 + `\"/status\"` 注册 `httpd_register_uri_handler` + 页面字面量 `setInterval` / `fetch('/status')` / `id=\"statusbar\"`；`grep -c "httpd_register_uri_handler"` = 4）+ TP-10 真机（配网态下填写 SSID / 密码过程中页面不自动清空、连接 / 失败状态仍经状态条自动可见，本轮可选）。

### 验收标准（同源增量，round 9：连接成功提示与继续监听）

- AC-23（绑 REQ-18）：连接成功后配置页不可达，前端 `fetch('/status')` 抛错（`catch` 分支）须渲染绿色「WiFi 配置成功，请确认设备是否已经连网。如设备已联网可关闭本页。」状态条（**取代** round 8 偏差 16 的「静默忽略」）；该推断同样覆盖 QEMU 模拟连接成功（演示桩 / `ConnectWifi` 补投 `kNetworkUp` → `Exit()` 关配置页致 `fetch` 失败）。验证：TP-11 结构断言（`provision_service.cc` 页面脚本命中 `catch` 分支的「WiFi 配置成功」与「请确认设备是否已经连网」字面量；`provision_service.cc` 内 `静默忽略` 旧注释已删除或改写）+ 真机/QEMU 行为（提交后连接成功、配置页不可达，浏览器状态条显示成功提示，本轮人工确认可选）。

- AC-24（绑 REQ-19）：前端推断成功后仍持续轮询（`setInterval` 定时器不被清除）；设备重新进入配网态后 `GET /status` 恢复可达，前端须渲染橙色「设备已重新进入配网模式，上次 WiFi 连接可能失败，请重新配置」状态条。验证：TP-11 结构断言（页面脚本命中「重新进入配网」字面量 + 成功后继续轮询逻辑）+ 行为（真机/QEMU：连接成功后使设备重进配网态，浏览器状态条由「成功」转为「重新进入配网」提示，可选）。

- AC-25（绑 REQ-18/REQ-19，接管并取代 AC-22 的 `catch` 静默口径）：配置页提交改为 AJAX（`addEventListener('submit')` + `preventDefault` + `fetch POST /save`），不整页跳转、避免清空已填内容；连接失败仍经 `GET /status` 的 `error` 字段显红条（保持 AC-22 行为）；连接成功 `fetch` 失败显绿条成功提示（AC-23）；成功后继续监听，重进配网显橙条（AC-24）。验证：TP-11 结构断言（页面脚本命中 `addEventListener('submit'` / `preventDefault` / `fetch('/save'` / `fetch('/status'` / 绿条与橙条字面量；`grep -c "httpd_register_uri_handler"` = 4 不变）+ 双板 `idf.py build` 通过。

### 验收标准（同源增量，round 10：连接失败判定上移 framework + kNetworkDown 结构化 reason）

- AC-26（绑 REQ-20）：重连策略与连接失败判定须由 framework 承担、board 不控制。`waveshare_network.cc` 的 `WifiEventHandler`（`WIFI_EVENT_STA_DISCONNECTED`）**不得**含 `esp_wifi_connect()` 重连调用、**不得**含 `EmitNetworkConnectFailed()` 调用；`kStaMaxRetry` / `retry_count_` 须从 board 移除（`grep -rInE "kStaMaxRetry|retry_count_" components/board_waveshare_amoled_175c` 返回空）；`provision_service.cc` 须含 `kNetworkDown` 分支且在该分支内调用 `net->ConnectWifi()`（重连）或 `Post(...kNetworkConnectFailed)`（判失败），`sta_retry_count_` 为 framework 私有成员（`grep -nE "sta_retry_count_|kStaMaxRetry" provision_service.cc` 命中）。验证：TP-12 结构断言 + TP-13 双板 `idf.py build` 通过。
- AC-27（绑 REQ-21）：`kNetworkDown` 须携带结构化 reason。`network.h` 须定义 `struct NetworkDownInfo { uint8_t wifi_reason; NetworkFailureKind kind; }`（`NetworkFailureKind` 为 `uint8_t` 枚举，含 `kPassword` / `kAuth` / `kNoAp` / `kTimeout` / `kTemporary` / `kUnknown`）且 `NetworkDevice` 提供 `EmitNetworkDown(const NetworkDownInfo&)` 重载（承 `PostPayload` 机制）；`waveshare_network.cc` 的断开 / 超时路径须以 `EmitNetworkDown(info)` 投递（含 `kind`），且含 `MapToFailureKind(reason)`；`provision_service.cc` 的 `kNetworkDown` 分支须以 `PayloadAs<NetworkDownInfo>(payload)` 取 `kind` 决策。**密码错误（reason=15）须即时判失败**：`kPassword`（确定性）分支**不**调用 `ConnectWifi()`、直接 `Post(kNetworkConnectFailed)`，使配置页首次刷新即显「WiFi 连接失败：密码错误」。验证：TP-12 结构断言（命中 `NetworkDownInfo` / `EmitNetworkDown(` / `PayloadAs<NetworkDownInfo>` / `kPassword` / `MapToFailureKind`）+ TP-13 双板 `idf.py build` 通过 + 真机/QEMU 行为（错误密码提交后页面即时显红条「密码错误」，不经历 5 次重连，本轮可选）。

### 验收标准（同源增量，round 11：配置页脚本 bug 修复 + 去冗余）

- AC-28（同源 bug 修复 + 去冗余，绑 REQ-15 / REQ-13②；REQ / 契约语义未变）：
  - ① **保存失败不再卡在「正在连接」（bug 修复）**：`provision_service.cc` 配置页脚本的 `POST /save` 提交 AJAX 须在 `.then` 内检查响应 `r.ok`——HTTP 400（保存失败 / 参数非法）时渲染红色「保存失败，请重试。」状态条、置 `phase='error'` 并 `stopPoll()`，不再进入「正在连接」并无限轮询；`POST /save` 契约与 `GET /status` 字段**均不变**。验证：`grep -nE "if\(!r\.ok\)|保存失败，请重试" provision_service.cc` 命中。
  - ② **配置页去冗余（绑 REQ-13②）**：移除 `scan()` 内「渲染可点按钮列表」逻辑（与 `<datalist>` 原生下拉重复），仅保留 `<datalist>` 的 `<option>` 填充 + `aplistbox` 文字状态提示；SSID 输入框仍 `list="aplist"` 可原生点选填入、始终可手动输入（REQ-13② 不变）；`GET /scan` / `POST /save` 契约不变。验证：`grep -nE "createElement\('button'\)" provision_service.cc` 返回空；`grep -nE "<datalist|fetch\('/scan'\)" provision_service.cc` 仍命中。

### 验收标准（同源增量，round 12：配置页「保存并连接」按钮提交后禁用）

- AC-29（同源交互改进，绑 REQ-13②/REQ-15；REQ/契约语义未变）：
  - 提交 `POST /save` 后须将「保存并连接」提交按钮置为 `disabled=true`（防重复点击）；保存失败（HTTP 400）时须重新置回 `disabled=false`（允许重填后重试）；成功 / 网络层异常（继续轮询）时保持禁用。`POST /save` 契约与 `GET /status` 字段**均不变**。验证：`grep -nE "btn.disabled=true|btn.disabled=false" provision_service.cc` 命中；`grep -nE "input type=\"submit\"" provision_service.cc` 仍可定位按钮。

### 验收标准（同源增量，round 13：恢复可点击 SSID 列表填充 + 引导语）

- AC-30（同源交互修正，绑 REQ-13②；回退 round 11 去冗余的过度简化）：
  - 实测 `<datalist>` 在用户浏览器环境无法弹出下拉，故恢复 round 11 移除的「可点击 SSID 列表」机制：`scan()` 渲染 `<button>`（每 AP 一个），点击 `onclick` 把 `ap.ssid` 填入 `#ssid`；列表文本走 `textContent`（自动转义，无 XSS 风险）；并在列表上方加引导语「已扫描到 N 个 WiFi，点击下方任一名称即可自动填入：」。`<datalist>` 保留作为补充（不冲突）。`GET /scan` / `POST /save` 契约不变。验证：`grep -nE "createElement\('button'\)|b.onclick=function|getElementById\('ssid'\).value=ap.ssid" provision_service.cc` 命中；`GET /scan` 行为不变。

- AC-31（绑 REQ-22）：退出配网关闭配置热点时不得误伤已连 STA、不得产生永久 `kNetworkDown`，且须时序前置。验证（结构断言 + 运行）：
  - `grep -nE "esp_wifi_set_mode\(WIFI_MODE_STA\)|esp_wifi_connect" xiaozhi-esp32-embedded2/components/board_waveshare_amoled_175c/waveshare_network.cc` 在 `StopConfigAp` 已配网分支内均命中（切 STA 关 AP 后 `esp_wifi_connect` 恢复 STA）；
  - `grep -nE "StopConfigAp|exiting_|kProvisionOk" xiaozhi-esp32-embedded2/components/framework/provision/provision_service.cc` 确认 `StopConfigAp()` 调用位于投 `kProvisionOk` **之前**（时序前置：先关 AP + STA 自愈，post-heal `kNetworkUp` 再切 Running）；`provision_service.h` 命中 `exiting_` 成员；
  - 运行（真机 / QEMU 可模拟）：退出配网后日志不再出现「WifiUp → WifiDown → 永久失联」，STA 短暂断开后恢复 `kNetworkUp`、WS 仍可用（配合 REQ-7~REQ-10 与 REQ-19 闭环）。

### 验收标准（同源增量，round 15：连接总超时看门狗不得误报健康链路）

- AC-32（绑 REQ-23）：连接总超时看门狗只对「正在建立的连接」计时，健康链路不得被误报 `kNetworkDown`。验证（TP-18 结构断言 + TP-19 双板构建）：
  - `grep -n` `waveshare_network.cc` 的 `TryStartSta`：命中 `up_` 已连接守卫分支，且守卫分支内命中 `EmitNetworkUp()` 与 `return`，位于 `StartConnectTimeout()` / `esp_wifi_connect()` **之前**（已连接不重复发起连接、不武装看门狗）；
  - `grep -n` 同文件 `ConnectTimeoutHandler`：命中 `IsUp()`（或 `up_`）守卫，守卫命中路径 `return` 早于 `EmitNetworkDown`（到期时链路已 up 则静默自清，不投 `kNetworkDown`、不设 `last_error_`）；
  - `grep -n` `provision_service.cc` 的 `OnExitingTimeout`：命中 `IsUp()` 守卫，守卫命中路径**不**调 `ConnectWifi()`、直接投 `kProvisionOk`（framework 侧防御：健康链路跳过自愈重连）；
  - 默认 waveshare `idf.py build` EXIT=0；`XIAOZHI_BOARD=qemu idf.py build` EXIT=0。

### 验证手段口径（原文留档；现口径以组件 plan/quickstart.md 为准）

- 结构断言以 `grep -rIn` 对具体符号 / 计数判定（沿用本仓库既有口径）。
- 构建判定：当前 `CMakeLists.txt:11` 硬编码 `set(BOARD "waveshare_amoled_175c")`，故「默认 `idf.py build`」即 **waveshare 板**；QEMU 板须以 `XIAOZHI_BOARD=qemu` 临时覆盖（:12-14，不落盘 CMakeLists.txt）才能编译/构建。双板构建判定 = **默认 waveshare build（EXIT=0）+ QEMU 板判定（EXIT=0）**；旧「默认 QEMU」口径已随工程 BOARD 默认值变更而失效，本轮（2026-09-19）据此修正。**round 15 再修正（2026-09-21）**：`XIAOZHI_BOARD=qemu idf.py build` 在 build 目录已有产物时**不触发 reconfigure**、实际仍编 waveshare（环境变量仅在 reconfigure 时求值，既往轮次存在假绿）——QEMU 板判定必须先 `XIAOZHI_BOARD=qemu idf.py reconfigure`（确认输出 `BOARD = qemu`）再 `idf.py build`，并核对 `build/config/sdkconfig.h` 板宏（如 `CONFIG_BOARD_QEMU_PROVISIONING`）；验后 `idf.py reconfigure && idf.py build` 恢复默认板。1.75C 有效判定等同于默认 build（BOARD 已是 waveshare）。
- 真机配网（手机连热点、浏览器提交）本轮无真机，按 TP-4 列为**可选**，不阻塞收敛。

> 迁移轮注：工程默认板后翻转为 qemu（㉒），上述「默认即 waveshare / 1.75C 备份删 sdkconfig」手段口径失效；现构建纪律（默认板 build + 另一板显式 `reconfigure` 后 build + 构建产物配置头核对板宏）归组件 `plan/quickstart.md` §1。

### AC-33~AC-37（迁移轮对齐补录 · 非旧 `spec.md` 原文，出处为组件 `spec/spec.md`，逐字摘录供台账齐套）

- **AC-33（新增，绑 F-5/REQ-11③）**：无连接能力设备的回落——发起连接返回不支持时，服务改为重新初始化该网络设备以补投链路就绪事实，使「配网 → 联网」闭环不因能力缺失而卡死。**状态：PASS（现码回落分支在位，判据见 quickstart §4）。**
- **AC-34（新增，绑 F-5/REQ-11③ 板级支撑面）**：网络设备重新初始化幂等——已初始化则不重复初始化无线栈/不重建已建链路，并按需补投链路就绪事实（使保存后重初始化可安全重复调用）；STA 数据通路（netif）在首次启动前预建，避免「先开热点再连 STA」时通路为空导致的崩溃。**状态：PASS（现码重入守卫与预建点在位；崩溃面为运行级，随 TP-4/TP-10 真机项）。**
- **AC-35（新增，绑 F-10/REQ-10）**：配网态不主动连云端的源头抑制在位——虚拟板在「仍需配网」时不投递链路就绪事实（保留链路与地址供配置页可达），凭据写入后重新初始化时补投；该抑制使配网态下下游取云端配置动作不被触发。**状态：PASS（现码抑制分支与补投点在位；旧清单仅在偏差记录承载，无 AC——迁移补录）。**
- **AC-36（新增，绑 F-9）**：退出配网自愈**有界**——兜底定时器常量（5000ms 量级）在位并随服务启动创建；门控期间无自愈就绪时到期必切运行态（尽力重连或按健康事实直接放行），配网态不因退出等待而无限滞留；进入配网态时门控与定时器复位。**状态：PASS（现码定时器创建/启动/停止点与超时处理在位，判据见 quickstart §4）。**
- **AC-37（新增，绑 F-4）**：接收面上界与失败判定可观测——SSID/密码/表单体三处上界常量在位且值如正文；任一越界走失败分支（不截断、不静默成功），返回 400 失败页并投失败出口。**状态：PASS（现码三常量 32/64/1024 在位，判据见 quickstart §4）。**
