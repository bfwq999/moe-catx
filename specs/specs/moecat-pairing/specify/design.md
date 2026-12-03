# 设计主纲：moecat-pairing（蓝牙配网向导 · 移动端）

> 组件：`moecat-pairing`；需求：`20261202_ble-provisioning`；子工程：`xiaozhi-esp32-mobile`（主责）、`xiaozhi-esp32-embedded2`（只读复用 BluFi，本期零改动）。
> 基线符合性：**通过**（逐条核对 `xiaozhi-esp32-mobile/AGENTS.md` 与其 docs；本组件无「跨工程基线」`CB-n` 条目，按 constitution I-5 只核对工程特有条款——主题令牌零字面量、文案键单源、状态中心单一真源、网络出口唯一、页面对通信零感知的例外仅限配网专用 BLE 通道，均在本份显式声明）；冻结后复检。
> 本份是方案之纲（结论 + 理由），接口/数据/界面/集成点分别下沉到 `data-model.md`、`xiaozhi-esp32-mobile-ui.md`、`integration-test.md`，本份只引用不重复定义。

## SPEC 增量日志

- `20261202_ble-provisioning` [需求→设计]｜状态 `pending-impl-sync`｜batchId `20261202_ble-provisioning-b1`｜方向：新需求｜变更项：技术方案总览 / 技术上下文 / Project Structure / 基线门禁 / 复杂度表｜原因：新建组件首轮设计｜对端同步：`spec.md`（F-CHA 初版）、`xiaozhi-esp32-mobile-ui.md`、`integration-test.md`｜关联 AC-1~AC-16。

## 1. 技术方案总览与设计思想

### 结论 1：界面照原型、协议照标准，两条线严格分离
四屏（Pair1~4）的布局、步骤条、脉冲动画、进度环、成功胶囊**按原型逐屏复刻**（RN 化，不套手机外框）；传输层**不按原型**——原型里的自定义 GATT UUID 与 `wifi_config`/`bind`/`welcome` JSON 命令是演示装置，一律不上线。线路协议采用标准 Espressif BluFi：广播名 `Xiaozhi-Blufi`、NimBLE GATT 由 `esp_blufi` 组件标准提供、ffdhe3072 + SHA-256 + AES-CTR 安全握手、凭据经标准 `ESP_BLUFI_EVENT_RECV_STA_SSID/PASSWD` 事件下发。理由：固件侧 `20261103_moe-bluetooth` 已实现该协议并接入统一凭据出口，复用可做到固件零改动、且密码不经明文（原型未加密，直接采用等于引入安全风险）。

### 结论 2：BLE 直连只在配网阶段开一个受控例外，到期必回收
`moecat-app` 的 INV-10 禁止移动端与设备直连。本需求不推翻该红线，只在配网向导存续期开专用 BLE 通道：进入 Pair1 时建立、扫描/连接/下发/等待结果期间持有、成功进 Pair4 或失败/取消时断开。配网会话关闭后，设备事实仍只由服务端 WebSocket 推送写入 `device` 分区（INV-3 不变）。理由：BLE 是物理直连，服务端无法代理手机蓝牙；把例外限于配网阶段可使红线的其余部分（聊天、睡眠、表情、设备状态）零影响。

### 结论 3：配网成功判据 = 设备连上 Wi-Fi 的事实，不是凭据写入
Pair3 不因凭据写入成功就跳成功页；只消费标准 BluFi 上报的 Wi-Fi 连接状态（成功/失败原因），成功才进 Pair4、失败就地呈现原因。固件侧该事件链已由 `ConnectWifi()` → kNetworkUp → kProvisionOk 闭环提供，界面侧只做订阅与呈现。

### 结论 4：绑定沿用既有服务端注册，不新增设备侧直连协议
原型的 `bind`/`welcome` JSON 命令是演示语义，本期不做；Pair4「开始使用」关闭配网会话后进入 `moecat-device` 的注册/绑定入口，走既有服务端接口。理由：绑定涉及账号归属与服务端台账，设备侧直连绑定会绕过服务端形成第二真源。

### 结论 5：第三方选型已定稿（2026-12-02 用户「其它按推荐」）
- **DEC-1 = 候选 A**：采用 `react-native-ble-plx` + JS 侧按标准 BluFi 协议实现帧编解码与安全握手（ffdhe3072/SHA-256/AES-CTR）。理由：三端同代码、不引入原生工程改动；握手逐帧对齐固件既有实现并真机联调验证（真机联调列本期不做，升级条件见 integration-test.md）。
- **DEC-2 = 候选 A**：Web 端 Pair1 显示不可用提示并引导使用手机端，不实现 Web Bluetooth。理由：Web Bluetooth 对 BluFi 自定义帧与加密握手支持不成熟，先保证原生端可靠。
- **DEC-3 = 候选 A**：四屏全部自绘 RN 组件（逐屏复刻原型），不套一档表单模板。理由：动画/进度环无模板扩展点，逐屏自绘与原型对齐成本最低。
- 上述三项已按用户裁定回流本份、`xiaozhi-esp32-mobile-ui.md`、`data-model.md` 与 `checklist.md`（确认项删除），不再是待拍板项。

### 结论 6：界面友好名与协议广播名分离（2026-12-02 CHK-4）
界面设备卡显示原型文案「Moe-Cat X」，内部扫描过滤按真实广播名 `Xiaozhi-Blufi`；两者映射在点按「连接」时按设备 id 传递，不在界面展示协议名。理由：界面按原型、协议按标准两条线分离（结论 1）。

### 结论 7：成功事件来源与占位口径（2026-12-02 CHK-1/CHK-3）
- 成功判据来源 = 标准 BluFi 的 Wi-Fi 连接状态上报（`ESP_BLUFI_EVENT_REPORT_WIFI_CONNECT_STATE` 成功态）→ 转译为 `ProvStageEvent.stage='wifiOk'`；凭据写入事件只推进阶段 2。
- Pair4 固件版本与电量取自服务端既有设备推送或扫描广播可选字段，取不到显示「—」占位、不伪造数值。

## 2. 技术上下文

| 项 | 取值 |
|---|---|
| 子工程 | `xiaozhi-esp32-mobile`（React Native 0.86 / React 19.2.3 / TypeScript / 三端同代码） |
| 固件复用 | `xiaozhi-esp32-embedded2/components/board_moe/moe_bluetooth.{h,cc}`（Espressif BluFi + NimBLE，广播名 `Xiaozhi-Blufi`）；本期零改动 |
| 配网协议 | 标准 Espressif BluFi（二进制帧）；ffdhe3072 + SHA-256 + AES-CTR 安全握手（板级已实现） |
| BLE 库 | `react-native-ble-plx` + JS 侧标准 BluFi 帧/握手实现（DEC-1 定稿） |
| Web 端 | 不可用提示 + 引导手机端；不实现 Web Bluetooth（DEC-2 定稿） |
| 存储 | 无新增表/字段/字典/菜单（见 `data-model.md`）；配网会话仅内存态 |
| 测试 | Jest（`__tests__/`），单测从 AC 派生、集成点见 `integration-test.md` |
| 基线 | `mobile/AGENTS.md`：主题令牌零字面量、文案键单源、状态中心单一真源、页面对通信零感知（本需求仅配网通道例外） |

## 3. Project Structure（源码目录落点）

```
xiaozhi-esp32-mobile/
├── src/moecat/pairing/                    # 新增：本组件域目录
│   ├── index.ts                           #   域出口（屏组件 + helper 重导出）
│   ├── types.ts                           #   配网会话/阶段/发现项/失败原因类型
│   ├── ble/
│   │   ├── blufi.ts                       #   标准 BluFi 帧编解码 + 安全握手（DEC-1 定落点）
│   │   ├── scanner.ts                     #   广播名过滤 + 扫描会话
│   │   └── session.ts                     #   配网会话生命周期（建立/持有/断开）
│   ├── api.ts                             #   配网模块对外签名（scan/connect/configure/cancel/status）
│   ├── i18n-entries.ts                    #   文案键登记处（pair.*）
│   ├── Pair1Screen.tsx                    #   UI-C1 搜索设备
│   ├── Pair2Screen.tsx                    #   UI-C2 连接 Wi-Fi
│   ├── Pair3Screen.tsx                    #   UI-C3 连接中
│   └── Pair4Screen.tsx                    #   UI-C4 配网完成
├── src/moecat/nav/registry.ts             # 修改：四屏 component 接线 + owner 改判
├── src/moecat/i18n/schema.ts              # 修改：并入 PAIR_TEXT_KEYS
├── src/moecat/i18n/locales/{zh,en}.ts     # 修改：pair.* 译文
└── __tests__/it/PairProvisionIT.test.tsx  # 新增：集成测试（IP-1~IP-4）
```

> 目录结构遵循 `mobile/AGENTS.md` 的 `src/moecat/<域>/` 同构惯例（与 `auth`/`device`/`sleep` 等域一致），不自造新层级。

## 4. 基线符合性门禁

- `xiaozhi-esp32-mobile/AGENTS.md` 工程特有条款：RN 0.86 / 三端同代码 / 主题令牌零色值字面量 / 文案键单源 / 状态中心单一真源 / 网络出口唯一 / 页面对通信零感知——本设计四屏只调 `pairing/api.ts`（不经 `fetch`/`WebSocket`），BLE 直连只在配网阶段例外且显式声明，符合。
- `wifi-provisioning` 既有组件的非目标「蓝牙配网」随本需求升级：本组件独立承接，不改其清单（其范围边界仍成立，真实 BLE 归本组件）。
- 未选中本组件时其它屏零影响（四屏接线仅 owner 改判，机制层不改）。

## 5. 复杂度 / 自研举证表

| 项 | 触发 | 举证 |
|---|---|---|
| 标准 BluFi 帧编解码 | 涉及加密握手，属基础设施 | 复用 Espressif 标准协议，不自研加密；JS 侧按公开协议实现帧编解码（DEC-1 定选型） |
| BLE 库 | 基础设施 | ≥2 候选对比见 DEC-1，交用户拍板 |
| Web 端 | 平台能力边界 | DEC-2 定覆盖策略 |

## 变更记录

- `20261202_ble-provisioning` 新建本份（方案之纲 5 条结论 + 技术上下文 + Project Structure + 基线门禁 + 复杂度表）。
- `20261202_ble-provisioning/D-CHA-02`｜状态 `pending-impl-sync`｜batchId `20261202_ble-provisioning-b1`｜方向：用户裁定回流（DEC-1/2/3 + CHK-1/3/4/5）｜变更项：结论 5 改写为定稿（BLE 库选 A、Web 选 A、四屏自绘选 A）、新增结论 6（友好名 vs 广播名映射）、结论 7（成功事件来源 + 占位口径）、技术上下文两行由 NEEDS CLARIFICATION 改定稿值｜原因：用户「记住网络不要了，其它按推荐」｜对端同步：`spec.md`（F-CHA-02）、`data-model.md`（DM-CHA-02）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-02）、`integration-test.md`（TC-CHA-02）｜关联 AC-1/AC-2/AC-5/AC-6/AC-7。

- `20261203_pair-align/D-CHA-03`｜状态 `pending-impl-sync`｜batchId `20261203_pair-align-b1`｜方向：需求→设计（AC-17~AC-22 界面对齐原型）｜变更项：①新增 `StepIndicator` 三段步骤条组件（Pair1~3 传 step）；②Pair1 脉冲动画用 RN Animated 双环 + SVG 设备图复刻（无登记位图，U-2）；③Pair2 SSID 选择按钮形态（展开手填 + `api.scanWifi` 设备扫描列表，U-3）+ 2.4GHz 启发式校验（SSID 含 5G 关键词阻断，U-1）+ 告警条容器；④Pair3 SVG 渐变进度环（react-native-svg，strokeDashoffset）+ 阶段徽章三态 + 失败「返回 Pair2」；⑤Pair4 会话 `ssid` 展示 + 对勾角标 SVG + 胶囊横排；⑥`nav.title.Pair1~4` 译文改判（添加设备/连接 Wi-Fi/正在连接/连接成功）；⑦`api.scanWifi` 新签名（走既有 ble 传输）；协议链路（帧/握手/阶段事件）零改动、固件零改动（INV-4）｜对端同步：`spec.md`（F-CHA-03）、`data-model.md`（DM-CHA-03）、`xiaozhi-esp32-mobile-ui.md`（UI-CHA-03）、`integration-test.md`（TC-CHA-03）。