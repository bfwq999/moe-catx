# framework（设备/事件/状态框架）完成报告（合并总工单 20261020_framework）

> 本文件按时间分节聚合 framework 组件 2026-09-13 ~ 2026-09-18 各推进轮的完成报告与 2026-10-20 迁移对齐轮（需求原文见 `requirement.md` 对应分节）。VERIFY 判定现状明细见组件 `specs/specs/framework/.loop-state.json` 与 `spec/spec.md` 验证状态汇总段。分节逐轮追加不覆盖；历史构建数字（bin 尺寸/符号地址/端口）均为**当轮存档事实**，迁移轮不重跑构建。

## 20260913_framework（REQ-1~12 首轮波）

#### [implement+verify] 2026-09-13 REQ-8~12 各轮（VERIFY PASS，首轮 converge 后 done）

- **实现**：独立工程 `xiaozhi-esp32-embedded2` 骨架 + `components/framework/` 组件（设备管理 D1–D10 基类 + 事件总线 + 分层状态机骨架 + 迁移注册）；REQ-9 boards 内置（Kconfig choice + 弱兜底/强定义 `CreateBoard()`）→ REQ-12 改为**每板独立组件**（board_qemu / board_waveshare_amoled_175c）、framework 板级无关、`FRAMEWORK_DECLARE_BOARD` 上收公共 API；REQ-10 事件由设备内部产生（`EventBus` 注入 + protected `Emit`，删 public `MakeXxx()` 工厂）；REQ-11 目录分层（device/ 上移、state 下沉 src/）。
- **验证**：REQ-9 轮 AC-12~AC-17 全 PASS；REQ-8 轮 AC-1~AC-11 全 PASS（IDF 交叉 `xtensa-esp-elf-g++ -fsyntax-only` exit 0）；REQ-10 轮 AC-18 PASS + AC-19 exit 0；REQ-11 轮 AC-20/21/22 全 PASS 且 `idf.py build` 首产 `build/embedded2.bin`；REQ-12 轮 AC-12~17+AC-23 与回归 AC-6/AC-19~22 全 PASS，双板各 build 一次、`nm` CreateBoard 唯一强符号 `T`。
- **偏差/缺陷修复**：IDF **两趟执行组件 CMakeLists**、早期趟无 `CONFIG_*` 致 `REQUIRES framework` 丢失——两分支均声明修复（回写旧 design）；AC-20 计数 14→15（REQ-12 上收 `board_declare.h`）。
- **converge**：REQ-1~12 复盘全绿、合规审查 PASS，`review→done`；同日追加 REQ-13 起回 implementing。

## 20260913_framework（REQ-13~21 结构调整波）

#### [implement+verify] 2026-09-13 REQ-13/14/15 轮（VERIFY PASS：AC-24~AC-29 全绿）

- **实现**：状态层迁出框架归 `main/`（REQ-13）；总线换代——复用 `esp_event` 的带载荷多订阅者 `EventBus{Post/Subscribe/Unsubscribe}` + `trivially_copyable` 编译期护栏 + ISR 路径（REQ-14）；删 `InputRouter`/`HandleKey(key, MainState)`，设备只报硬件事实、语义归一归 main（REQ-15）。
- **验证**：AC-24（main/state 7 头 5 cc、框架状态符号 0 命中）/ AC-25（`esp_event_loop_create`/`esp_event_post_to`/`handler_instance_register_with`/`isr_post_to` 命中）/ AC-26 / AC-27（5 设备 base + `kAppEventBase`）/ AC-28（分层回归 + 语法校验全 exit 0）/ AC-29（口径迁移：AC-2/3/6/9/11/19~22 改判重跑；**AC-10 撤销**由 AC-26 取代、AC-4 的 InputRouter 子项并入）全 PASS。**运行期观测按用户要求不做（「只要能编译通过就行」）**——REQ-14② 多订阅者以代码审查+结构断言判定。
- **偏差**：`REQUIRES esp_event` 须接口依赖（构建期发现）；注释字面量致 AC 假红。AC-32 未分配位自此存续。

#### [implement+verify] 2026-09-13 REQ-16/17 轮（VERIFY PASS：AC-30/AC-31 + 回归 AC-19/22/28）

- **实现**：事件层自足目录 `framework/event/`（声明 include/ + 实现就近、裸名引用）；删除全部 `ESP_PLATFORM` 双态兼容分支，`idf.py build` 为唯一验证手段。
- **验证**：QEMU 与 1.75C 双板 build 成功、nm 唯一 T；AC-30（6 声明/2 实现、旧目录不存在）/ AC-31（`grep ESP_PLATFORM` 空、直接 `<esp_err.h>`、README 无模拟校验路径）全 PASS。
- **教训存档**：**假绿根因确认**——`REQUIRES esp_event` 缺失时主机侧语法校验全程通过、只有真构建暴露；本轮为响应用户即时指令**代码先于 spec 落地**（流程偏差如实记录）。

#### [implement+verify] 2026-09-13 REQ-19~21 轮（REQ-19 转并行线未收敛；REQ-20/21 VERIFY PASS）

- **实现**：REQ-19 板级配置内聚 + 根 CMakeLists 单一选板变量（初稿误编 REQ-13/REQ-18，更正后 **REQ-18 成空号**；REQ-20 初稿误编 REQ-18 并一度误改并行方 status 为 done、即时改回——编号避让史）；REQ-20 删 `include/` 壳（转发头直替 `<esp_err.h>`，AC-38）；REQ-21 删 `src/` 壳（`board.cc`→`device/board.cc`，AC-39）。
- **验证**：REQ-20/21 各轮双板 build + nm 唯一 T + 目录不存在断言 + 旧引用零残留全 PASS；REQ-21 轮起用 `XIAOZHI_BOARD=waveshare_amoled_175c` 切板构建（REQ-19 新机制）。
- **状态口径**：REQ-19（并行方）未收敛，本组件不再越权置 done——自此长期 `implementing`。

## 20260914_framework（REQ-22~36 主波次日）

#### [verify] 2026-09-14 REQ-24 轮（VERIFY PASS：AC-44）

框架只留 W 轴（`WifiState`+`DeviceCtx.wifi`），`CloudState`/`NetState`/`NetCtx`/`net_sm_*` 迁 `main/state/app_net_state.{h,cc}`。框架内五类符号零命中、派生优先级不变；构建 QEMU+1.75C 各一次（`embedded2.bin` **0x260d0** 无警告、nm 唯一 T）。偏差 4 项回写。

#### [verify] 2026-09-14 REQ-25 轮（VERIFY PASS：AC-45 十一组结构断言）

状态变化事件全机制（`kStateEventBase` 发牌、`MainStateChange` 四字段、触发点唯一恰 1、仅变化广播、Primary 两侧取值、防回灌早返回、零新增字段、分层不破）。构建 **0x262b0**、双板 `CreateBoard()`@**42006e24**。〔该双板同址后于 REQ-27 轮被**回溯修正为假绿**（未真正切板；该轮功能与板级无关，结论不受影响）〕。偏差 6 项含任务编号重排避让并行轮。

#### [verify] 2026-09-14 REQ-26 轮（VERIFY PASS：AC-46）

`main/state/` 声明头入 `include/`。QEMU **0x262b0**@42006e24、1.75C 取证式构建 **156800**@**42006e68**。**重大发现**：`XIAOZHI_BOARD=… idf.py build` 在 `sdkconfig` 已存在时不重合并板 defaults → 被选中板源从不参与编译，历史「双板各构建一次」疑似假绿——取证并指向 REQ-19 轮固化有效切板判定。

#### [verify] 2026-09-14 REQ-27/28 轮（VERIFY PASS：AC-47/AC-48）

状态机类化（`framework::StateMachine` 可继承 + 默认设备事实投影实现 + 删注册机制与适配层）+ 上下文唯一无参查询 + 网络轴同构。旧机制七类符号全树 0 命中。QEMU **0x262b0**@**42006de4**；1.75C 有效判定（重建 sdkconfig：板宏 38、波浪编译单元 19）@**42006e28 ≠ QEMU 确认真切板**。偏差 7 项（含 `ToString(MainState)` 漏写链接失败已补、断言精确化两处、演示假业务删除属有意变更、**回溯修正 REQ-25 V30 假绿**）。

#### [verify] 2026-09-14 REQ-29 轮（VERIFY PASS：AC-49）

框架 `net_state.{h,cc}`→`wifi_state.{h,cc}` 按域改名、应用侧不动。框架内旧名含注释残留 0；QEMU **0x262b0 / 156336**@42006de4 与上轮完全一致（改名零产物影响双证）；1.75C 有效判定 @42006e28。**教训**：新注释写「（原 `net_state`）」字面量自伤零残留断言，已去掉——「被 grep 断言的路径不得残留于注释」纪律成型。

#### [verify] 2026-09-14 REQ-30 轮（VERIFY PASS：AC-50）

总线单例：`EventBus::Instance()` 全局取用、删全部注入链（AttachBus 计数 0、总线实例声明全树唯一）、状态机通配自订阅 `(kAnyEventBase,kAnyEventId)`、防回灌改机制杜绝。构建 **0x265a0 / 157088**@**42006f60**；1.75C **157552**@**42006fe8**≠QEMU。偏差 7 项：`kAnyEventBase` 设计遗漏新增并以 **IDF `esp_event.c` 行号源码取证**（:790/:797/:917/:992，证 `Emit` 守卫必要非装饰）；4 处注释旧接口字面量假红改中文。

#### [verify] 2026-09-14 REQ-32~36 各轮（VERIFY PASS：AC-52/53/54/55/56，TP 编号为旧文原号）

- REQ-31 追加：删 key 硬件事实层、`Board::EventId` 语义事件收敛 + protected `EmitInput`、板级自持输入源、删 main 语义归一中间层（部分取代 REQ-15②③④）。
- REQ-32 轮（AC-52，TP-46~49）：`framework::App` 入口基类 + 四扩展点 + 上下文二选一唯一 + main 薄化；QEMU **156928**@**42006e6c**、1.75C **157408**@**42006ef4**。偏差 8 项——**nm 精确口径诞生**：`App::CreateBoardInstance` 使 `grep CreateBoard` 不再唯一，统一改 `grep "framework::CreateBoard()"`；词边界 `\bMainState\b` 口径成型。
- REQ-33 轮（AC-53，TP-51~54）：AppStateMachine/App 文件化（app_entry 名规避自指）；产物 **同尺寸同址**零语义双证。偏差含 `.loop-state.json` 追加锚点事故（误插 notes 数组，脚本迁回）。
- REQ-34 轮（AC-54，TP-56~58）：app_entry→application 更名，保护宏 3、旧名全树 0 含注释；产物同址。
- REQ-35 轮（AC-55，TP-59~61）：`device_ctx_t`→`app::DeviceCtx` PascalCase 统一；改名前全量清单 13 文件/23 处（含 11 处注释）处置归零；产物同址；实现自伤（别名 old/new 写反复制两份）即时修正。
- REQ-36 轮（AC-56，TP-62~64）：顶层头入 `main/include/`、撤销裸 `"."`；5 处注释路标补齐；产物同址双证；与并行 REQ-35 交叉处理（口径声明不改写其正文、编号避让 T104~105/V47~48/C21）。

## 20260915_framework（REQ-37~39 spec 追加轮）

#### [specify+implement] 2026-09-15 REQ-37~39（changelog 为追加与实现口径记录）

- **实现**：QEMU 显示通路补成真实上屏（D4 绘制原语 + 应用传入 "hello world"，字形可辨、参数取板级、降级不阻断、双板零影响）；统一存储 `framework/storage/`（NVS 硬依赖 abort + littlefs 降级 + 门面）；NvsBackend 模板化对齐 nvs.h 核心 KV + EraseAll。
- **裁定存档**：`esp_mmap_assets` 定性为 file 后端**消费者**非第三后端；「统一」收敛为两套语义+统一门面而非把 NVS 扮成文件；REQ-37 同源判定回本 spec（设备驱动落地增量）不新建 spec。VERIFY 明细未单独成行于旧 changelog（构建回归由 REQ-41 起的后续轮次双板 build 持续覆盖；本轮无独立存档构建数字——如实留档）。

## 20260916_framework（REQ-40~42 生命周期波）

#### [verify] 2026-09-16 REQ-41 轮（VERIFY PASS：AC-61 六组全绿）

停留态出口闭合（AppEventId 三出口事件 + `kSkip`/`kConfirm` 板级输入 + 出口迁移 + 键常量复用）。构建 QEMU **0x5b770** + 1.75C 有效双板；**行为闭合实证**：QEMU 端口 **5597**（避开 5555/5557），日志 `Booting -> Provisioning` → `Provisioning -> DeviceBindingMode` → `DeviceBindingMode -> RunningSubState`；`kNetworkUp` 仍只投影 W 轴。偏差 3（QEMU 无 REPL 桩改自动投递、ToString 扩展区回落、kNetworkUp 不改造成出口）。诊断存档：「QEMU 卡 A2」非缺陷——缺的是出口事件与配网手段。

#### [verify] 2026-09-16 REQ-42 轮（VERIFY PASS：AC-62 断言 1–7 全绿）

绑定事实与判定归 `app::Binding`、时机改云端就绪（`kCloudUp`）后且仅运行中判定；框架 Provision 删 `IsDeviceBound`/`kBoundKey`、启动分支二分。QEMU 日志 `Booting->Provisioning->RunningSubState`→（cloud up）`DeviceBindingMode`→（bind ok）`RunningSubState`（云端就绪前不进绑定态）；双板构建 QEMU **0x5b7c0**。偏差 5（全限定命名空间、注释污染、`gen_qemu_flash.sh` source+exec 坑、1.75C 有效判定口径）。REQ-40 无独立 changelog 存档行（迁移发现，留档于 requirement.md 对应节）。

## 20260917_framework（REQ-43~45 链路波）

#### [verify] 2026-09-17 REQ-43 轮（VERIFY PASS：AC-63 断言 1–5 全绿）

`App::Bus()` 便捷取用：application.cc 4 处 + app.cc 广播改经 `Bus()`，`static Listen()` 内留唯一底层取用点；构建 QEMU **0x5b720**、1.75C EXIT=0。**顺带修复**：1.75C `waveshare_display.cc` IDF v6.0 esp_lcd API 演进既有编译错误（`esp_lcd_panel_io_tx_param` 未声明、`gpio_num_t` 隐式转换、`use_mipi_interface` 标志）。

#### [verify] 2026-09-17 REQ-44/45 轮（VERIFY PASS：AC-64 断言 1–5 全绿）

W 轴三态可达（`kNetworkConnecting`+`EmitNetworkConnecting`+投影+QEMU 自发；C 轴 `kCloudConnecting` 使 N1 可达；1.75C 不虚拟）+ 配网双源判定（`RequiresProvisioning()` 虚接口默认 `!HasWifiCredential()`、以太网覆写 false；`kEnterProvision` 手动；`kNetworkConnectFailed` 回退）。构建 QEMU **0x5b7c0** 双板。〔旧文该轮记录存在截断/错位——迁移轮按现码补正，见组件 embedded2-api 校正记录(d)〕。

## 20260918_framework（REQ-46~48 + AC-12 口径迁移）

#### [specify+implement] 2026-09-18 REQ-46~48（追加轮；VERIFY 未单独成行，落实现象由 20261020 迁移核实在证）

- REQ-46：QEMU `ETHERNET_EVENT_DISCONNECTED`→`SetUp(false)`+`EmitNetworkDown()` 触发源补齐（死事件激活；1.75C 中文注释占位不虚拟）。迁移核实：`qemu_network.cc` 167/171 行断开发自产在码 [x]。
- REQ-47：`framework::provision/` 服务上提 + `kProvisionEventBase`/`ProvisionEventId` 发牌 + App 默认装配先于 `SetupEventListeners()` 启动 + `esp_http_server` 依赖迁移 + **AC-27 kProvision 判据就地豁免改判**；wifi-provisioning REQ-11/12 归属登记。迁移核实：provision_service.{h,cc} 落 framework/provision、main 侧零残留、event_bases 含 kProvisionEventBase [x]。
- REQ-48：`OnBoardReady()` 第 5 扩展点（板级就绪后、广播前）+ 应用覆写画 `Booting...` + 两板字形补齐（QEMU 补 g；1.75C 补 B/t/i/n/g/.）。迁移核实：扩展点与文案在码 [x]；其「既有显示内容不变/rendered_once_ 不变」断言与现码存在漂移（boot 屏/qemu 七字形面），改判与裁定记 embedded2-api 偏差①/⑥′ + DEC-3。
- **AC-12 口径迁移**（非需求变更）：因 ota REQ-1 需在 `main/Kconfig.projbuild` 落板级无关的 `CONFIG_OTA_URL`，AC-12 由「`test ! -f main/Kconfig.projbuild` 必须不存在」就地修订为「允许项目级 Kconfig.projbuild，但不得出现任何板级参数符号」——核心判据「主工程零板级参数」保留；`ota` 组件 AC-7 引用该修订口径。

## 20261020_framework 结构迁移 + 实现对齐

#### [migration+realignment] 2026-10-20（交付完成 2026-10-21；迁移自检 PASS）

- **交付**：旧四文件（`specs/framework/` requirements/spec/design/tasks）→ 聚合根五件套 `specs/specs/framework/`（spec.md：F-1~F-8 + REQ→F 映射 + AC-1~67 原号处置 + AC-68~72 补录 + 验证状态汇总 + 变更记录①~⑪；unittest.md：统一重编 **TP-1~75**（旧撞号处置存档）；checklists.md：逐 REQ-ID 无待澄清留痕；plan/×5：plan.md/data-model.md/quickstart.md/checklist.md（DEC-1~6）/embedded2-api.md（C-0~C-3 + 偏差①~⑪ + 校正(a)~(g) + 口径迁移台账）；tasks/tasks.md：历史波次归档 + 本轮 T-156~T-163 + 未闭环 V-61~V-69；.loop-state.json）+ 本合并总工单与本报告。
- **对齐修正**（现码为事实源，结构面全实证）：REQ-48「内容不变」类断言按现码漂移改判（DEC-3，font-render AC-11 联动为观察项）；板级 Kconfig「硬件常量 vs 行为开关」二分裁定固化（DEC-4）；REQ-47 上提全链路在证；补录 Board::EventId 8~10 REPL 供给、Charger 2/Music 4/app 业务态 7、INCLUDE_DIRS 13→14 勘正（AC-68~72 + data-model）；TP 统一重编（AC 锚点全保留）。
- **验证**：本轮**不执行 `idf.py build`**（并行环境互踩纪律；历史构建数字 0x260d0~0x5b7c0/156336~157552/42006de4~42006fe8/端口 5597 一律存档口径如实迁移，不冒认新执行结果）；结构 grep 判据按 quickstart §1–§8 全量复跑 PASS（AC-12 板级参数 0 命中、event_bases 8+1+1、装配点行号、storage 常量、字形覆盖等）；「结构 PASS 不冒认运行 PASS」——AC-57④⑤/60/61（REQ-47 后）/65⑦/66/67⑤ 运行结论缺档，如实标未闭环（V-61~V-66）。
- **交叉一致性**：framework AC-12 修订口径 ↔ `specs/specs/ota/` AC-7 引用交叉自证 **PASS**（语义一致、引用不落空）；归属预指组件已全部实际迁至 `specs/specs/<组件>/` 新路径（spec.md 注记已改「已先行迁移」）。
- **状态裁定**：组件整体 `implementing`——结构面全绿但运行闭环缺档 + REQ-19 未收敛历史口径存续；旧文件自相矛盾（requirements 头 done / design 头 implementing；REQ-19 T56/T57/C7 未收敛 vs 当轮记 VERIFY；AC-40 双定义；AC-64 截断）校正留痕于 .loop-state.json migration_note。
- **旧目录处置**：按工单纪律**不删除** `specs/framework/`、**不编辑**共享索引（specs.md/changes.md/README.md）——收口（删旧目录 + 索引切路径）挂起登记 tasks **V-68**，留待全仓收口轮统一执行。
- **遗留（转 tasks 未闭环）**：V-61 AC-57④⑤ 运行面、V-62 构建收口、V-63 REQ-47 后运行重验、V-64 AC-65⑦、V-65 AC-66、V-66 AC-67⑤、V-67 REQ-47 预留位处置、V-68 台账收口、V-69 `HasWifiCredential` 消费面观察项。
