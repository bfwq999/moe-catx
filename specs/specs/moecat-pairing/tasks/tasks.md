# 任务清单：moecat-pairing 蓝牙配网向导（在途）

## 20261202_ble-provisioning 蓝牙配网能力

本需求目标：移动端 Pair1–4 四屏从占位变为实装，配网阶段经标准 BluFi 协议（广播名 `Xiaozhi-Blufi`、ffdhe3072/AES-CTR）直连设备下发 Wi-Fi 凭据，固件零改动。
本需求独立验证：`pnpm test` 全绿 + `npx tsc --noEmit` + `pnpm lint` 通过；四屏导航可达、凭据零明文、阶段事件只认 `wifiOk`、失败可重试、Web 不可用时提示引导，由单测（AC 号）与集成测试（IP-1~IP-4）证明。

### 准备与地基

- [ ] T1 新增 BLE 依赖与文案键集登记（准备）
  - 输入：design.md DEC-1（`react-native-ble-plx` + JS 侧 BluFi 帧）；data-model.md §3 文案键集；现有 `i18n/schema.ts`/`nav/i18n-entries.ts` 结构。
  - 输出：`package.json` 增加 `react-native-ble-plx` 依赖；`src/moecat/pairing/i18n-entries.ts` 导出 `PAIR_TEXT_KEYS`（data-model §3 全部键，**不含 remember**）；`i18n/schema.ts` 并入 `MoeCatTextKey`；`zh.ts`/`en.ts` 补译文。
  - 不变量：文案零字面量（只经键）、零色值；`nav.title.Pair1~4` 既有键不重复登记；Web 构建垫片不破坏。
  - 验收点：↔ AC-1；无新增「记住网络」文案键；验证命令见下。
  - 文件范围：允许 `xiaozhi-esp32-mobile/package.json`、`pnpm-lock.yaml`、`src/moecat/pairing/i18n-entries.ts`、`src/moecat/i18n/schema.ts`、`src/moecat/i18n/locales/{zh,en}.ts`；禁止其它文件。
  - 验证命令：`cd xiaozhi-esp32-mobile && pnpm install --offline || pnpm install && npx tsc --noEmit && pnpm test -- --runTestsByPath __tests__/moecat/i18n.test.ts`
  - 依赖：无

- [ ] T2 定义配网运行时类型（地基）
  - 输入：data-model.md §2 全部结构（ProvisionSession/BleDeviceItem/WifiCredential/ProvStageEvent/FailureReason）。
  - 输出：`src/moecat/pairing/types.ts` 导出全部类型与阶段枚举、失败原因枚举。
  - 不变量：字段与 data-model 逐字一致；`password` 仅在内存、无持久化注解；阶段事件枚举不含自定义命令。
  - 验收点：↔ AC-4/AC-5/AC-11（类型支撑）；验证命令见下。
  - 文件范围：允许 `src/moecat/pairing/types.ts`；禁止其它文件。
  - 验证命令：`npx tsc --noEmit`
  - 依赖：无

### 测试任务（前置，先跑失败）

- [ ] T3 单元测试：配网 API 与 BluFi 帧逻辑（AC-4/AC-5/AC-6/AC-8/AC-10/AC-13）
  - 输入：spec.md 上述 AC 判定句；`pairing/api.ts` 契约（§5.3 五签名）；`ProvStageEvent` 字段。
  - 输出：`__tests__/moecat/pairing-api.test.ts`，测试名带 AC 号：`AC-4` 凭据密文下发（抓桩帧断言无明文）、`AC-5` 阶段单调+重复事件幂等、`AC-6` 仅 wifiOk 判成功、`AC-8` 无原型 JSON 命令字面量（静态扫描）、`AC-10` 权限拒绝提示、`AC-13` 失败重试不复用旧连接。
  - 不变量：用例执行真实代码（不 mock `pairing/api.ts` 自身）；断言到帧/调用次数/阶段值层，不用 isNotNull 浅断言；无真实端口/网络。
  - 验收点：↔ AC-4/AC-5/AC-6/AC-8/AC-10/AC-13；先跑失败（实现前）→ 实现后转通过。
  - 文件范围：允许 `__tests__/moecat/pairing-api.test.ts`；禁止改源码（本任务只写测试）。
  - 验证命令：`pnpm test -- --runTestsByPath __tests__/moecat/pairing-api.test.ts`（实现前 expected FAIL）
  - 依赖：T2（类型）

- [ ] T4 单元测试：四屏组件渲染与交互（AC-1/AC-2/AC-3/AC-7/AC-9/AC-11/AC-12/AC-14）
  - 输入：spec.md UI 功能卡；ui.md §3 四屏控件表与文案键；`helpers/test-utils.ts`。
  - 输出：`__tests__/moecat/pairing-screens.test.tsx`，测试名带 AC 号：`AC-1` 四屏核心控件存在+步骤条、`AC-2` 仅目标设备+连接一次、`AC-3` 表单校验与下一步禁用、`AC-7` Pair4 信息胶囊+开始使用、`AC-9` 空态提示、`AC-11` 三类失败文案、`AC-12` 取消断开回来源、`AC-14` 导航到 DeviceRegister。
  - 不变量：组件测试用 `render`/`textOf`/`findPressable` 工具；BLE 与 api 用桩替身但不桩掉屏组件自身；测试名带 AC 号可 grep。
  - 验收点：↔ AC-1/AC-2/AC-3/AC-7/AC-9/AC-11/AC-12/AC-14；先跑失败 → 实现后转通过。
  - 文件范围：允许 `__tests__/moecat/pairing-screens.test.tsx`；禁止改源码。
  - 验证命令：`pnpm test -- --runTestsByPath __tests__/moecat/pairing-screens.test.tsx`（实现前 expected FAIL）
  - 依赖：T2

- [ ] T5 集成测试：IP-1~IP-4（装配链档）
  - 输入：integration-test.md IP-1~IP-4 链路/真实依赖/断言/装配同构声明。
  - 输出：`__tests__/it/PairProvisionIT.test.tsx`，四条 IT 类/方法（`PairRegistrationIT`/`PairCredentialIT`/`PairProgressIT`/`PairHandoffIT`），断言条数不少于设计；回填 `integration-test.md` 的「测试类」列。
  - 不变量：真实渲染导航装配（IP-1/IP-3/IP-4 不得直喂 props 造通）；注入生产同款 store 注册表与 logger（IP-2）；不连真机/真服务端；无端口。
  - 验收点：↔ IP-1/IP-2/IP-3/IP-4（IT-1~IT-4）；先跑失败 → 实现后转通过。
  - 文件范围：允许 `__tests__/it/PairProvisionIT.test.tsx`、`specs/specs/moecat-pairing/specify/integration-test.md`（仅回填测试类名）；禁止改源码。
  - 验证命令：`pnpm test -- --runTestsByPath __tests__/it/PairProvisionIT.test.tsx`（实现前 expected FAIL）
  - 依赖：T2

### 功能实现

- [ ] T6 实现 BluFi 帧编解码与安全握手（核心）
  - 输入：design.md 结论 1/5、data-model.md §2.4；固件 `board_moe/moe_bluetooth.cc` 的 BluFi 事件链口径（本期不读改固件代码，仅按标准协议实现帧）。
  - 输出：`src/moecat/pairing/ble/blufi.ts`，实现标准 BluFi 帧（控制帧：安全模式、DH 参数、认证、Wi-Fi 模式、SSID/密码、连接状态上报）；`encode`/`decode` + 阶段事件转译（`wifiOk` 仅由 Wi-Fi 连接状态成功上报转译）。
  - 不变量：ffdhe3072 + SHA-256 + AES-CTR 按标准实现，不自研加密；密码在握手前不以明文输出；无原型 JSON 命令。
  - 验收点：↔ AC-4/AC-5/AC-6/AC-8；T3 相关用例转绿。
  - 文件范围：允许 `src/moecat/pairing/ble/blufi.ts`；禁止其它文件。
  - 验证命令：`pnpm test -- --runTestsByPath __tests__/moecat/pairing-api.test.ts && npx tsc --noEmit`
  - 依赖：T2, T3（先红）

- [ ] T7 实现扫描与配网会话（scanner/session）
  - 输入：design.md 结论 1/2/6、data-model §2.1/2.2；`react-native-ble-plx` 扫描 API。
  - 输出：`src/moecat/pairing/ble/scanner.ts`（按 `Xiaozhi-Blufi` 内部过滤、界面传友好名、超时空数组）、`session.ts`（会话生命周期：建立/持有/断开/单次连接幂等）。
  - 不变量：BLE 直连仅配网阶段；退出必断开并停扫描；Web 无原生 BLE 时走提示不降级；重复连接只一次。
  - 验收点：↔ AC-2/AC-9/AC-10/AC-12/AC-13；T3/T4 相关用例转绿。
  - 文件范围：允许 `src/moecat/pairing/ble/scanner.ts`、`src/moecat/pairing/ble/session.ts`；禁止其它文件。
  - 验证命令：`pnpm test -- --runTestsByPath __tests__/moecat/pairing-api.test.ts __tests__/moecat/pairing-screens.test.tsx && npx tsc --noEmit`
  - 依赖：T2, T3, T4（先红）

- [ ] T8 实现配网模块对外签名（api.ts）
  - 输入：ui.md §5.3 五签名；design.md 结论 2/3/7。
  - 输出：`src/moecat/pairing/api.ts` 导出 `scan/connect/configure/cancel/status`（签名逐字按契约）；`close()` 内部用 session 断开；错误统一映射 `FailureReason` 不抛到页面。
  - 不变量：凭据不落本地/日志/状态中心；成功只认 `wifiOk`；不出现原型 JSON 命令；不调用 `fetch`（配对另走服务端注册，api.ts 不含绑定请求）。
  - 验收点：↔ AC-3/AC-4/AC-6/AC-10/AC-11/AC-13/AC-16；T3/T5 相关用例转绿。
  - 文件范围：允许 `src/moecat/pairing/api.ts`；禁止其它文件。
  - 验证命令：`pnpm test -- --runTestsByPath __tests__/moecat/pairing-api.test.ts __tests__/it/PairProvisionIT.test.tsx && npx tsc --noEmit`
  - 依赖：T6, T7

- [ ] T9 实现四屏组件（Pair1~4）
  - 输入：ui.md §3 四屏功能卡、data-model §3 文案键、theme tokens、ScreenShell 由容器统一包裹（屏内不扩头部）。
  - 输出：`src/moecat/pairing/Pair1Screen.tsx`/`Pair2Screen.tsx`/`Pair3Screen.tsx`/`Pair4Screen.tsx`；零色值字面量、文案全走 `useText()`、组件只调 `api.ts`。
  - 不变量：步骤条随屏推进；Pair2 无 remember 控件、密码显隐不改写值；Pair3 四阶段单向、失败分类文案、取消二次确认；Pair4 固件/电量取不到显示「—」；不出现命令发送装置。
  - 验收点：↔ AC-1/AC-2/AC-3/AC-5/AC-7/AC-8/AC-9/AC-11/AC-12/AC-14；T4 相关用例转绿。
  - 文件范围：允许 `src/moecat/pairing/Pair{1,2,3,4}Screen.tsx`；禁止其它文件。
  - 验证命令：`pnpm test -- --runTestsByPath __tests__/moecat/pairing-screens.test.tsx && npx tsc --noEmit && pnpm lint`
  - 依赖：T8, T4（先红）

- [ ] T10 接线导航注册表与域出口
  - 输入：registry.ts 四屏注册项现状（component:null）；ui.md §5.2 登记处契约。
  - 输出：`registry.ts` Pair1~4 的 `component` 改为对应屏组件、`owner` 改为 `20261202_ble-provisioning`；`src/moecat/pairing/index.ts` 导出屏组件与 helper。
  - 不变量：屏 id/kind/tab/header 不变；导航拓扑不变；仅四屏两项字段改动。
  - 验收点：↔ AC-1/AC-14；T4/IP-1 用例转绿。
  - 文件范围：允许 `src/moecat/nav/registry.ts`、`src/moecat/pairing/index.ts`；禁止其它文件。
  - 验证命令：`pnpm test -- --runTestsByPath __tests__/moecat/nav.test.tsx __tests__/it/PairProvisionIT.test.tsx && npx tsc --noEmit`
  - 依赖：T9

### 收尾

- [ ] T11 全量验证与回填证据
  - 输入：全部实现与测试。
  - 输出：`pnpm test` 全绿、`npx tsc --noEmit`、`pnpm lint` 通过；`integration-test.md` 四条 IT 测试类已回填且真实存在；提交说明记录疑点（真机联调列为「本期不做」）。
  - 不变量：覆盖率地板不下降；无跳过/弱化断言；无敏感数据入库。
  - 验收点：↔ 全部 AC + IP-1~IP-4。
  - 文件范围：允许 `specs/specs/moecat-pairing/specify/integration-test.md`（回填）、`loop-state.json`（lastVerify）；禁止改 spec 设计口径。
  - 验证命令：`pnpm test && npx tsc --noEmit && pnpm lint`
  - 依赖：T10

### 阶段 C 补完（AC-15/AC-16 缺口）

- [x] T12 补 AC-15/AC-16 带号测试（阶段 C 发现 missing/P2）
  - 输入：AC-15/AC-16 验证手段；IP-4 现有断言未带 AC 号。
  - 输出：`__tests__/it/PairProvisionIT.test.tsx` 追加两个带号 it：`AC-15 配网组件源码无直接写设备分区 + 服务端帧更新状态`、`AC-16 配网向导无 bind/welcome 命令字面量`。
  - 不变量：不降断言、不改 spec 口径；静态扫描覆盖 `src/moecat/pairing/` 全部 ts/tsx。
  - 验收点：↔ AC-15/AC-16；grep 可定位。
  - 文件范围：允许 `__tests__/it/PairProvisionIT.test.tsx`。
  - 验证命令：`pnpm test -- --runTestsByPath __tests__/it/PairProvisionIT.test.tsx`。
  - 依赖：T5

## 可追溯映射

| AC | 任务 | AC | 任务 |
|---|---|---|---|
| AC-1 | T1/T4/T9/T10 | AC-9 | T4/T7/T9 |
| AC-2 | T4/T7/T9 | AC-10 | T3/T7/T8 |
| AC-3 | T4/T8/T9 | AC-11 | T3/T8/T9 |
| AC-4 | T3/T6/T8 | AC-12 | T4/T7/T9 |
| AC-5 | T3/T6/T9 | AC-13 | T3/T7/T8 |
| AC-6 | T3/T6/T8 | AC-14 | T4/T9/T10 |
| AC-7 | T4/T9 | AC-15 | T5/T12（IP-4 静态断言） |
| AC-8 | T3/T6/T9 | AC-16 | T8/T5/T12（IP-4） |

| 集成点 | 任务 | 测试类 |
|---|---|---|
| IP-1 | T5/T10 | PairRegistrationIT |
| IP-2 | T5/T6/T8 | PairCredentialIT |
| IP-3 | T5/T6/T9 | PairProgressIT |
| IP-4 | T5/T8/T10 | PairHandoffIT |

## 提交边界

- T1（依赖+文案）一个提交；T2（类型）一个提交；T3/T4/T5（测试先红）各一个提交；T6/T7/T8/T9/T10（实现）各一个提交；T11（回填证据）一个提交。全部落需求分支 `xiaozhi-esp32-moecat-pairing`。
- 可并行组：{T1, T2}（文件不重叠）；{T3, T4, T5}（测试文件不重叠，均在 T2 后）；依赖顺序：T1,T2 → T3,T4,T5 → T6,T7 → T8 → T9 → T10 → T11。

## 20261203_pair-align 配网四屏按原型对齐
本需求目标：Pair1~4 按 design/project/Pair1~4.dc.html 全量对齐（AC-17~AC-22）+ 入口接线；BluFi 协议链路与固件零改动
本需求独立验证：cd xiaozhi-esp32-mobile && node_modules/.bin/jest src/moecat/pairing __tests__/it/PairProvisionIT.test.tsx --silent 全绿 + node_modules/.bin/tsc --noEmit 零新增错误 + pnpm web:build 通过

- [x] T13 [P] SPEC 增量实现地基：i18n-entries 新增 7 键 + zh/en 译文 + nav.title.Pair1~4 译文改判；types.ts ProvisionSession 加 ssid；api.ts 新增 scanWifi() 签名、configure() 写会话 ssid
  - 输入: DM-CHA-03 / UI-CHA-03；输出: 键集/类型/模块签名齐备；不变量: 不含密码键、既有 pair.* 键零改动；验收点: ↔ AC-18/AC-20/AC-21；文件范围: 允许 pairing/i18n-entries.ts、types.ts、api.ts、locales/zh.ts、locales/en.ts；禁止改 ble/ 协议文件；验证命令: cd xiaozhi-esp32-mobile && node_modules/.bin/tsc --noEmit
  - 依赖: 无
- [x] T14 [P] 新增 StepIndicator 三段步骤条组件（pairing/StepIndicator.tsx）：三段指示条、当前步点亮；Pair1~3 接入（step=1/2/3）
  - 输入: AC-1/AC-17；输出: 组件 + 三屏接入；不变量: 零色值字面量；验收点: ↔ AC-17（步骤条）；文件范围: 允许 pairing/StepIndicator.tsx、Pair1~3Screen.tsx（接入行）；验证命令: 同上
  - 依赖: 无
- [x] T15 [P] 测试先红：pairing 屏单测按 AC-17~AC-21 新增带 AC 号用例；PairProvisionIT 扩展 AC-22 入口可达 + 断言组⑦~⑫；先跑确认失败〔完工回填 2026-12-03：AC-22 集成测试落新文件 __tests__/it/PairAlignIT.test.tsx（真装配 + sim 通道，与 PairProvisionIT 的 mock 装置隔离），integration-test.md TC-CHA-03 断言组⑦已回填指向该文件〕
  - 输入: AC-17~AC-22；输出: 失败态测试；不变量: 断言到文本/节点/导航层；验收点: ↔ AC-17~22（先红）；文件范围: 允许 src/moecat/pairing/__tests__/、__tests__/it/PairProvisionIT.test.tsx；禁止改生产码；验证命令: cd xiaozhi-esp32-mobile && node_modules/.bin/jest src/moecat/pairing __tests__/it/PairProvisionIT.test.tsx --silent（期望红）
  - 依赖: 无
- [x] T16 Pair1 改版（转绿）：三态状态标题 + 副文案 + found_header 分区 + help 按钮 + Animated 双环脉冲 + SVG 设备图 + 设备卡（rssi→强/弱、bound、独立渐变连接按钮）+ 扫描期防重禁用
  - 输入: T13/T14/T15 地基 + AC-17；输出: Pair1 对齐原型；不变量: 零色值/零文案字面量、上行只经 api.ts；验收点: ↔ AC-17；文件范围: 允许 Pair1Screen.tsx；验证命令: node_modules/.bin/jest src/moecat/pairing/__tests__/ -q
  - 依赖: T13, T14, T15
- [x] T17 Pair2 改版（转绿）：SSID 选择按钮形态（展开手填 + scanWifi 列表）+ 副文案 + 完整双频告警条容器 + 眼睛图标 + 渐变下一步 + 5G 关键词阻断校验
  - 输入: T13 地基 + AC-18；输出: Pair2 对齐原型；不变量: 凭据不落本地（INV-3）、显隐不改写值；验收点: ↔ AC-18；文件范围: 允许 Pair2Screen.tsx；验证命令: 同上
  - 依赖: T13, T14, T15
- [x] T18 Pair3 改版（转绿）：SVG 渐变进度环（dashoffset）+ 中央大百分比 + 阶段徽章三态（✓/进行中…/暗圈数字）+ 失败红条 + 返回 Pair2 按钮
  - 输入: T13 地基 + AC-19；输出: Pair3 对齐原型；不变量: 阶段单向推进、wifiOk 才进 Pair4（AC-6 不变）；验收点: ↔ AC-19；文件范围: 允许 Pair3Screen.tsx；验证命令: 同上
  - 依赖: T13, T14, T15
- [x] T19 Pair4 改版（转绿）：对勾角标 SVG + 设备图 + 三胶囊横排 + Wi-Fi 名读会话 ssid（零硬编码）
  - 输入: T13 地基 + AC-20；输出: Pair4 对齐原型；不变量: 固件/电量「—」占位不变（CHK-3）、目的地 DeviceRegister 不变（AC-14）；验收点: ↔ AC-20；文件范围: 允许 Pair4Screen.tsx；验证命令: 同上
  - 依赖: T13, T15
- [x] T20 入口接线（moecat-home 旁路）：首页添加设备入口 → Pair1；OfflineForm 重新配网 → Pair1（修直跳 Pair2 反向偏差）
  - 输入: AC-22；输出: 两入口可达 Pair1；不变量: moecat-home 其余零改动、不经 Pair2；验收点: ↔ AC-22；文件范围: 允许 moecat/home/OfflineForm.tsx 与首页添加设备入口文件（探查后定）；验证命令: node_modules/.bin/jest __tests__/it/PairProvisionIT.test.tsx -q
  - 依赖: T16
- [x] T21 完工自检：pairing 单测 + PairProvisionIT 全绿、tsc 零新增错误、web:build 通过、全量回归与基线一致；IT 回填证据、loop-state 置交付
  - 输入: T16~T20；输出: 全绿证据；不变量: 不弱化断言；验收点: ↔ AC-17~22 全覆盖；文件范围: 允许 specs/specs/moecat-pairing/{tasks,integration-test,loop-state.json}；验证命令: cd xiaozhi-esp32-mobile && node_modules/.bin/jest src/moecat/pairing __tests__/it/PairProvisionIT.test.tsx --silent && node_modules/.bin/tsc --noEmit && pnpm web:build
  - 依赖: T20

可并行组：{T13, T14, T15} → {T16, T17, T18, T19} → T20 → T21
