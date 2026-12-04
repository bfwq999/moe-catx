# 跨单元集成测试设计：moecat-pairing

> 组件：`moecat-pairing`；需求：`20261202_ble-provisioning`。本份是跨单元集成测试设计，是 ③ IMPLEMENT 写集成测试的唯一输入；单元测试从 `spec.md` 的 AC 派生（测试名带 AC 号、`grep` 可定位），本份不登记单测。

## 分工与边界

- **单元测试**：从 `spec.md` 每条 AC 派生，测试名带 AC 号，本份不维护清单。
- **本份测什么**：配网模块与导航/状态中心/i18n 的跨单元耦合——四屏接线owner、扫描→连接→下发→进度→完成的数据流、BLE 会话生命周期、失败传播、阶段事件字段契约。
- **不测什么**：BluFi 协议栈自身的加密正确性（板级已实现，固件侧既有测试）/ 界面观感（归 ⑤ UAT）/ 单函数分支（归单测）。
- **谁跑**：③ IMPLEMENT 阶段 B 不跑；阶段 C 交付闸门前跑一次（`*IT` Jest）。
- **子工程分节**：`xiaozhi-esp32-mobile`（主责）/ 跨子工程（board-moe 复用核对）。

## 集成点矩阵（硬门禁：缺口必须为 0）

| # | 单元 A ↔ 单元 B | 靠什么耦合 | 现状 | IT | 档位 |
|---|---|---|---|---|---|
| IP-1 | `registry.ts` 屏接线 ↔ 四屏组件 ↔ 导航栈 | 屏 id / component / owner 三项注册字段 | 未接（component:null） | IT-1 | 装配链档（sim） |
| IP-2 | Pair2 表单 ↔ `pairing/api.configure` ↔ BluFi 下发 | ssid/password 字段 + 凭据不落本地 | 无 | IT-2 | 装配链档（桩 BLE 传输） |
| IP-3 | BluFi 阶段事件 ↔ `pairing/api.status` ↔ Pair3 进度环 | ProvStageEvent.stage 字段 + 重复事件幂等 | 无 | IT-3 | 装配链档（桩阶段事件） |
| IP-4 | Pair4 完成 ↔ 会话关闭 ↔ 设备绑定入口 | 会话释放 + 导航目标 + 设备事实来源 | 无 | IT-4 | 装配链档（真实导航装配） |

> 缺口计数：**0**（四个集成点均有 IT 承接）。凡断言「服务端应返回 X」「设备应回某指令」的外部产出义务 IT 须升真实链路档——本组件不新增服务端/设备契约（固件 BluFi 与服务端注册链路均既有且不在本期改动），故本期四点为装配链档；真机 BLE ↔ 固件 BluFi 握手实跑按「本期不做」登记（升级条件见文末）。

### IP-1 屏注册接线 ｜ P1 ｜ `PairRegistrationIT`

- 链路：`registry.ts` 注册项 → `navigateTo('Pair1'~'Pair4')` → 对应屏组件挂载 ｜ [← 20261202_ble-provisioning]
- 真实依赖：真实 `MOECAT_SCREENS` 注册表 + 真实导航装配（sim 通道即可，不依赖网络）。
- 断言：① 四屏 `component` 非 null ② 四屏 `owner` = `20261202_ble-provisioning` ③ 从添加设备入口导航可达 Pair1 ④ Pair1「连接」→ Pair2 可达（4 条）。
- 为什么单元测试抓不到：单测只看屏组件自身渲染，注册表的 `component` 字段是否正确接线、导航压栈是否可达，只有真实装配才能验证。
- 装配同构声明：断言③「从入口可达」跨**导航容器装配链**维度——测试须渲染真实导航壳（`MoeCatApp`/stack）而非直接喂屏组件 props；否则 owner/component 接错也全绿。
- 档位：装配链档（sim 回环）。

### IP-2 凭据下发与零明文 ｜ P1 ｜ `PairCredentialIT`

- 链路：Pair2 表单 → `api.configure(ssid,pwd)` → 标准 BluFi 下发 → 会话 `configuring` ｜ [← 20261202_ble-provisioning]
- 真实依赖：真实 `pairing/api.ts` 模块 + 桩 BLE 传输（捕获下发帧，不连真机）。
- 断言：① 凭据经安全帧下发（桩捕获帧为密文，非明文密码）② 会话进入 `configuring` ③ 凭据未写入任何状态中心分区 ④ 凭据未写入日志（4 条）。
- 为什么单元测试抓不到：密码是否跨越「表单→模块→传输」三层泄露，只有串起三层并抓取传输层帧才能验证；单看表单或单看模块各自绿。
- 装配同构声明：断言③④跨**状态中心与日志命名空间**——测试须注入与生产同款 store 注册表与 logger，不得用空 store 拍平（否则「写错分区」抓不到）。
- 档位：装配链档（桩 BLE 传输）。

### IP-3 阶段事件到进度环 ｜ P1 ｜ `PairProgressIT`

- 链路：BluFi 阶段事件 → `api.status(listener)` → Pair3 进度环 + 失败文案 ｜ [← 20261202_ble-provisioning]
- 真实依赖：真实 `pairing/api.ts` 订阅机制 + 桩阶段事件流（含成功序列与三类失败）。
- 断言：① 注入 `bleConnected/credentialSent/wifiConnecting/wifiOk` 序列进度达 100% ② 重复 `wifiOk` 不重复推进 ③ 仅 `wifiOk` 事实触发进 Pair4，前置事件停留 Pair3（`wifiOk` 来源 = 标准 BluFi 的 Wi-Fi 连接状态上报；仅有 `credentialSent` 不得判成功）④ 三类失败事件呈现可区分文案（4 条）。
- 为什么单元测试抓不到：进度环是事件订阅消费方，事件形状与订阅退订的正确性只有事件流串起来才暴露。
- 装配同构声明：断言③跨**屏导航装配链**——测试须渲染真实 Pair3 屏幕并接真实导航，不得直接把进度值喂给环组件。
- 档位：装配链档（桩阶段事件）。

### IP-4 完成到绑定衔接 ｜ P1 ｜ `PairHandoffIT`

- 链路：Pair4「开始使用」→ `api.close()` 断开 BLE → 导航到 `DeviceRegister` → 设备事实仍来自服务端推送 ｜ [← 20261202_ble-provisioning]
- 真实依赖：真实导航装配 + 桩 BLE 会话（断言断开调用）+ 桩服务端推送帧。
- 断言：① BLE 断开调用 1 次 ② 当前屏为 `DeviceRegister` ③ 配网组件源码无直接写设备状态分区（静态断言）④ 注入服务端 state 帧后设备状态更新（4 条）。
- 为什么单元测试抓不到：「关闭会话」「导航」「设备事实来源」三件事的先后顺序与副作用，只有串起来才验证。
- 装配同构声明：断言④跨**状态中心分区**维度——测试须注入与生产同款 `device` 分区注册（owner=服务端帧消费方），不得桩掉。
- 档位：装配链档（真实导航装配 + 桩帧）。

## 本期不做与执行策略

| 不做的场景 | 原因 | 什么条件下做 |
|---|---|---|
| 真机 BLE ↔ 固件 BluFi 握手实跑（真实链路档） | 需真机 + 固件烧录，成本高；板级 BluFi 既有测试已覆盖协议栈本身 | 有真机联调环境时，为 IP-2/IP-3 补真实链路档 IT |
| Web 端 Web Bluetooth 实验实现 | 依赖 DEC-2 裁定；默认策略为提示引导原生端 | DEC-2 选「Web 实现」时补 IP-1 Web 档 |
| 服务端注册/绑定真实接口联调 | 契约既有且不变（`moecat-device` 已覆盖） | 绑定流程变更时升级 IP-4 |

- **执行**：IT 一律 `*IT` 后缀（Jest `__tests__/it/`），③ IMPLEMENT 阶段 C 交付闸门前实跑一次。
- **跳过 ≠ 通过**：外部依赖不可达时跳过并登记原因；交付报告写明跳过条数。
- **端口隔离**：本组件不起服务、不监听端口；桩 BLE 传输与桩帧均为内存态，不涉及端口。
- **数据卫生**：无数据库、无持久化；测试产生的内存会话在 `afterEach` 清理；不写运行中的 `data/xiaozhi.db`。

## 测试类落地核对（阶段 C）

- IP-1 `PairRegistrationIT` / IP-2 `PairCredentialIT` / IP-3 `PairProgressIT` / IP-4 `PairHandoffIT`：均位于 `__tests__/it/PairProvisionIT.test.tsx`，7 个 it 全绿（含 AC-15/AC-16 补测）；小节标题即测试类名，无需另设「待回填」列。
- 执行证据：`pnpm test -- --runTestsByPath __tests__/it/PairProvisionIT.test.tsx` → 7 passed。
- 〔20261203_pair-align 完工回填〕AC-17~AC-21 单测落 `src/moecat/pairing/__tests__/PairAlign.test.tsx`（14 用例全绿）；AC-22 集成测试落新文件 `__tests__/it/PairAlignIT.test.tsx`（3 个 it 全绿：真装配 it-utils 链 + sim 通道，未扩展 PairProvisionIT——后者装置为 mock 装配，与本轮「入口可达」真链路语义隔离，断言组⑦~⑫落地该文件）。执行证据：`npx jest src/moecat/pairing __tests__/it/PairAlignIT.test.tsx --silent` → 全绿；全量回归 4 失败套件与基线（stash 对比）完全一致，零新增失败。

## 变更记录

- `20261202_ble-provisioning/TC-CHA-02`｜状态 `pending-impl-sync`｜batchId `20261202_ble-provisioning-b1`｜方向：用户裁定回流（CHK-1 成功判据来源）｜变更项：IP-3 断言③补注「`wifiOk` 来源 = 标准 BluFi Wi-Fi 连接状态上报；仅 `credentialSent` 不得判成功」｜原因：用户「其它按推荐」｜对端同步：`spec.md`（F-CHA-02）、`design.md`（D-CHA-02）、`data-model.md`（DM-CHA-02）｜关联 AC-5/AC-6。

- `20261203_pair-align/TC-CHA-03`｜状态 `impl-synced`｜batchId `20261203_pair-align-b1`｜方向：需求→测试（AC-17~AC-22）｜变更项：`PairProvisionIT` 扩展断言组——⑦入口可达（首页添加设备入口/OfflineForm 重新配网 → 当前屏 Pair1，禁止直跳 Pair2）⑧Pair1 三态标题+foundHeader 分区+help 按钮+防重禁用 ⑨Pair2 SSID 选择按钮形态+5G SSID 阻断+完整双频文案 ⑩Pair3 SVG 环 dashoffset 推进+失败返回 Pair2 ⑪Pair4 会话真实 SSID（configure 注入）+横排胶囊 ⑫外壳标题四键译文｜对端同步：`spec.md`（F-CHA-03）｜完工回填：⑦~⑫实际落新文件 `__tests__/it/PairAlignIT.test.tsx`（真装配隔离），⑧~⑪单测落 `src/moecat/pairing/__tests__/PairAlign.test.tsx`，全绿证据见「测试类落地核对」节。