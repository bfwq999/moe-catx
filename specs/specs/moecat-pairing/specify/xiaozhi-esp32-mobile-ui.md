# 移动端 UI 视觉规格：moecat-pairing（蓝牙配网向导 Pair1–4）

> 组件：`moecat-pairing`；子工程：`xiaozhi-esp32-mobile`。事实源：原型 `moe-catx-20261019/moecat-app/preview` 的 `Pair1.dc.html`~`Pair4.dc.html`（界面照原型，协议按标准 BluFi，见 `design.md` 结论 1）。
> 基线符合性：**通过**（同 `design.md` §4）。颜色一律取主题令牌（零色值字面量）、文案一律取 `pair.*` 键（零用户可见文案字面量）、外壳标题/返回由 `moecat-app` 的 `ScreenShell` 提供。
> 本组件 mobile 侧**模块契约**（登记处 / `pairing/api.ts` / 配网会话 / 错误语义）承载于本份 **§5 模块契约附录**；按 2026-11-07 用户裁定，前端子工程不另出独立 `-api.md`。
> 本份覆盖 AC-1~AC-16；文案键集登记见 `data-model.md` §3。

## 1. 页面功能总览

| 页面ID | 页面 | 类别 / pageName | 动作 | 开发方式 | 入口 | 核心控件 | 回链 |
|---|---|---|---|---|---|---|---|
| UI-C1 | Pair1 搜索设备 | sub / `Pair1` | 修改（占位→实装） | 自绘（RN 原型复刻，DEC-3） | 首页添加设备卡 / 离线重新配网 | 脉冲动画 + 设备卡 + 重新搜索 | F-1 / AC-1/2/9 |
| UI-C2 | Pair2 连接 Wi-Fi | sub / `Pair2` | 修改（占位→实装） | 自绘（DEC-3） | Pair1「连接」 | SSID 按钮 + 密码输入 + 显隐 + 2.4GHz 提示 | F-1 / AC-1/3 |
| UI-C3 | Pair3 连接中 | sub / `Pair3` | 修改（占位→实装） | 自绘（DEC-3） | Pair2「下一步」 | 进度环 + 四阶段列表 + 取消 | F-1/F-2 / AC-1/5/6/11/12 |
| UI-C4 | Pair4 配网完成 | sub / `Pair4` | 修改（占位→实装） | 自绘（DEC-3） | Pair3 成功 | 成功图 + 三信息胶囊 + 开始使用 | F-1/F-3 / AC-1/7/14/16 |

> 四屏均为被按钮/事件调起的 sub 屏（`tab: 'home'`，不入底部导航栈），由框架统一外壳提供标题与返回（`moecat-app` ScreenShell）。

## 2. 源码目录结构（落点目录树）

```
src/moecat/pairing/
├── index.ts                  # UI-C1~C4 域出口
├── Pair1Screen.tsx           # UI-C1：脉冲 + 设备卡 + 重新搜索（DEC-3 自绘）
├── Pair2Screen.tsx           # UI-C2：SSID/密码表单 + 2.4GHz 提示
├── Pair3Screen.tsx           # UI-C3：进度环 + 四阶段 + 取消
├── Pair4Screen.tsx           # UI-C4：成功胶囊 + 开始使用
├── types.ts                  # 配网会话/发现项/凭据/阶段事件类型
├── api.ts                    # 模块签名（scan/connect/configure/cancel/status）
├── i18n-entries.ts           # 文案键登记处 pair.*
└── ble/
    ├── blufi.ts              # 标准 BluFi 帧编解码 + 安全握手
    ├── scanner.ts            # 广播名过滤 + 扫描会话
    └── session.ts            # 配网会话生命周期（建立/持有/断开）
src/moecat/nav/registry.ts    # (修改) 四屏接线 + owner 改判
src/moecat/i18n/schema.ts     # (修改) 并入 PAIR_TEXT_KEYS
src/moecat/i18n/locales/{zh,en}.ts # (修改) pair.* 译文
__tests__/it/PairProvisionIT.test.tsx # (新增) 集成测试
```

## 3. 页面功能卡

### UI-C1 Pair1 搜索设备

- **页头**：Pair1；类别 sub；入口 = 首页添加设备卡 / 离线重新配网；回链 F-1/AC-1/AC-2/AC-9；动作 = 修改。
- **开发方式**：自绘（DEC-3）——原型为动画 + 设备卡的自绘形态，非列表/表单模板场景；无标准模板可复用。
- **寻址与注册**：无平台菜单/视图（RN 自绘屏）；注册 key `Pair1` 逐字照抄 `registry.ts`；owner 改为 `20261202_ble-provisioning`。
- **核心组件**：① 布局容器 = `ScreenShell`（框架外壳）+ 根视图 `bg`；② 主数据组件 = 设备卡列表（来自 `api.scan()` 结果）；③ 交互控制器 = 扫描 hook（挂载即扫）；④ 弹窗 = 无。
- **按钮**：

| 按钮 | key | 归属 | 显示条件 | 行为 | 目标 | 成功后 | 失败 | 回链 |
|---|---|---|---|---|---|---|---|---|
| 重新搜索 | `pair.search.rescan` | 前端自绘 | 扫描结束（含空态） | 调接口 | `api.scan()`（§5） | 清空列表重扫 | 保持空态提示 | AC-9 |
| 连接 | 设备卡行 | 前端自绘 | 发现未绑定目标设备 | 调接口 + 跳转 | `api.connect(deviceId)` → `Pair2` | 进 Pair2 | 就地提示 | AC-2 |
| 找不到设备？查看帮助 | `pair.search.help` | 前端自绘 | 常驻 | 跳转 | Help 屏（复用） | — | — | AC-1 |

- **交互四态**：加载 = 脉冲动画 + 「正在搜索附近的小泡泡」；空数据 = 「还没有发现设备」+ 重新搜索可点；错误 = 权限拒绝提示（F-2）；无权限 = 权限去向提示（AC-10）。
- **变更记录**：`20261202_ble-provisioning` 由占位改为实装（AC-1/AC-2/AC-9）。

### UI-C2 Pair2 连接 Wi-Fi

- **页头**：Pair2；类别 sub；入口 = UI-C1「连接」；回链 F-1/AC-1/AC-3；动作 = 修改。
- **开发方式**：自绘（DEC-3）。
- **寻址与注册**：注册 key `Pair2`；owner 改判同上。
- **核心组件**：① `ScreenShell` + 根视图 `bg`；② 表单卡（SSID 选择按钮 + 密码 `TextInput` + 显隐按钮）；③ 提交控制器；④ 无弹窗（可选项内联）。
- **表单区**：

| 字段 | 字段 key | 控件类型 | 必填 | 校验 | 联动 |
|---|---|---|---|---|---|
| Wi-Fi 名称 | `ssid` | 选择按钮（可手填/可选设备扫描列表） | 是 | 非空、仅 2.4GHz | 点按展开可选项 |
| Wi-Fi 密码 | `password` | `TextInput`（secure 切换） | 是 | 非空 | 显隐切换不改写实际值 |

- **按钮**：

| 按钮 | key | 归属 | 显示/禁用 | 行为 | 目标 | 成功后 | 失败 | 回链 |
|---|---|---|---|---|---|---|---|---|
| 显隐密码 | `pair.wifi.eye` | 前端自绘 | 常驻 | 本地切换 | — | 文本在明文/掩码间切换 | — | AC-1 |
| 下一步 | `pair.wifi.next` | 前端自绘 | 两字段非空才可点 | 调接口 + 跳转 | `api.configure(ssid,pwd)` → `Pair3` | 进 Pair3（不以写入成功判成功） | 就地提示 | AC-3 |

- **交互四态**：加载 = 提交期间按钮禁用；空数据 = 表单空；错误 = 校验失败提示；无权限 = 不适用。
- **变更记录**：`20261202_ble-provisioning` 由占位改为实装（AC-1/AC-3）。

### UI-C3 Pair3 连接中

- **页头**：Pair3；类别 sub；入口 = UI-C2「下一步」；回链 F-1/F-2 / AC-1/5/6/11/12；动作 = 修改。
- **开发方式**：自绘（DEC-3）。
- **核心组件**：① `ScreenShell` + 根视图 `bg`；② 进度环（SVG，`react-native-svg`）+ 四阶段列表；③ 阶段事件订阅控制器（`api.status()`）；④ 取消二次确认弹层。
- **按钮**：

| 按钮 | key | 归属 | 显示条件 | 行为 | 目标 | 成功后 | 失败 | 回链 |
|---|---|---|---|---|---|---|---|---|
| 取消 | `pair.connect.cancel` | 前端自绘 | 进行中 | 二次确认 → 调接口 | `api.cancel()` → 来源页 | 断开 BLE、回来源页 | 保持 | AC-12 |

- **交互四态**：加载 = 进度环推进；空数据 = 不适用；错误 = 红条显示分类原因（认证失败/找不到网络/超时/设备断开）；无权限 = 不适用。
- **变更记录**：`20261202_ble-provisioning` 由占位改为实装（AC-1/5/6/11/12）。

### UI-C4 Pair4 配网完成

- **页头**：Pair4；类别 sub；入口 = UI-C3 成功；回链 F-1/F-3 / AC-1/7/14/16；动作 = 修改。
- **开发方式**：自绘（DEC-3）。
- **核心组件**：① `ScreenShell` + 根视图 `bg`；② 成功图 + 三枚信息胶囊（Wi-Fi / 固件 / 电量）；③ 完成控制器。
- **按钮**：

| 按钮 | key | 归属 | 行为 | 目标 | 成功后 | 回链 |
|---|---|---|---|---|---|---|
| 开始使用 | `pair.done.start` | 前端自绘 | 关闭配网会话 + 导航 | `api.close()` → `DeviceRegister` | 进注册屏 | AC-7/AC-14 |

- **交互四态**：加载/空/错误/无权限 = 不适用（终态成功页）。
- **变更记录**：`20261202_ble-provisioning` 由占位改为实装（AC-1/7/14）。

## 4. 跨容器参数逐跳清单

| # | 发送方 → 接收方 | 传递方式 | 缺这一跳的后果 | 守护 IT |
|---|---|---|---|---|
| 1 | Pair2 表单 → `api.configure()` → 标准 BluFi 下发 | 显式参数（ssid/password） | 凭据不下发 | IP-2 |
| 2 | BluFi 阶段事件 → `api.status()` → Pair3 进度环 | 订阅回调 | 进度环不动 | IP-3 |
| 3 | Pair1 `api.connect()` → 配网会话 → Pair2/Pair3 | 会话上下文（内存） | 后续屏拿不到设备 | IP-1 |

## 5. 模块契约附录（mobile 侧）

> 机制层（导航/状态中心/i18n/主题/资源/统一请求封装）的对外契约单点在 `moecat-app/specify/xiaozhi-esp32-mobile-api.md`（已冻结），本附录只引用不复制。配网专用 BLE 通道是 INV-10 的受控例外，不修改统一请求封装契约。

### 5.1 契约边界

- 本组件对外只暴露 `pairing/api.ts` 的五个签名与 `pairing/index.ts` 的四个屏组件；不修改服务端端点、不写状态中心任何分区、不注册启动守卫。
- 设备事实（在线/电量/固件）不在本组件写入，仍由服务端推送写入 `device` 分区（moecat-app INV-3）。

### 5.2 登记处契约

- 屏接线：`registry.ts` 四屏 `component` 由 null 改为对应屏组件，`owner` 改为 `20261202_ble-provisioning`；不改屏 id、不改导航拓扑。
- 文案键：`pairing/i18n-entries.ts` 导出 `PAIR_TEXT_KEYS`，由 `i18n/schema.ts` 并入 `MoeCatTextKey`；`zh.ts`/`en.ts` 补译文。
- 无新增资源、无新增状态分区、无新增推送事件。

### 5.3 模块契约（导出签名）

| 函数 | 签名 | 语义 |
|---|---|---|
| `scan` | `() => Promise<BleDeviceItem[]>` | 按广播名过滤扫描，超时返回空数组 |
| `connect` | `(deviceId: string) => Promise<void>` | 建立配网 BLE 连接并创建会话 |
| `configure` | `(ssid: string, pwd: string) => Promise<void>` | 经标准 BluFi 安全下发凭据 |
| `cancel` | `() => Promise<void>` | 断开 BLE、结束会话、清理扫描 |
| `status` | `(listener: (e: ProvStageEvent) => void) => () => void` | 订阅阶段事件，返回退订函数 |

### 5.4 编排与错误语义

- 编排：scan → connect → configure → status（阶段推进）→ `close`/`cancel`；成功以 `wifiOk` 事实为准。
- 错误语义：所有失败以 `FailureReason` 返回（不抛异常到页面），由 F-2 映射为可读文案；未知原因走 `unknown` 通用提示。

### 5.5 变更记录

- `20261202_ble-provisioning` 新建本附录（契约边界 / 登记处 / 五签名 / 编排 / 错误语义）。
- `20261202_ble-provisioning/UI-CHA-02`｜状态 `pending-impl-sync`｜batchId `20261202_ble-provisioning-b1`｜方向：用户裁定回流（CHK-2 取消 + CHK-3/4 + DEC-1/2/3 定稿）｜变更项：对账表删「记住这个网络」行；UI-C2 表单区确认无 `remember` 字段（SSID/密码均不暂存）；UI-C1 设备卡界面显示友好名、内部按 `Xiaozhi-Blufi` 过滤（CHK-4）；UI-C4 固件/电量取不到显示「—」（CHK-3）；DEC-3 四屏自绘、DEC-2 Web 提示引导已定稿｜原因：用户「记住网络不要了，其它按推荐」｜对端同步：`spec.md`（F-CHA-02）、`design.md`（D-CHA-02）、`data-model.md`（DM-CHA-02）｜关联 AC-1/AC-2/AC-3/AC-7。

### 5.6 用户纠偏回写（20261203_pair-align，UI-CHA-03）

- **状态** `pending-impl-sync`｜**batchId** `20261203_pair-align-b1`｜方向：用户验收纠正→UI（用户「配网屏对齐」）。
- **变更项**：UI-C1 补三态标题/副文案/foundTitle 分区/help 按钮/脉冲动画/信号·绑定真实态/描边重新搜索小按钮；UI-C2 SSID 选择按钮形态（图标+值+2.4GHz 绿徽章+箭头，展开手填与扫描列表）/副文案/完整双频告警条/眼睛图标/渐变下一步；UI-C3 SVG 渐变进度环+阶段徽章三态+失败返回 Pair2；UI-C4 对勾角标+胶囊横排+会话真实 SSID；四屏外壳标题改判「添加设备 / 连接 Wi-Fi / 正在连接 / 连接成功」（§6 `nav.title.Pair1~4` 译文同步改）；**新增文案键**：`pair.search.subtitle`、`pair.search.found_title`、`pair.search.found_header`、`pair.wifi.subtitle`、`pair.wifi.band_hint_full`、`pair.connect.stage_doing`、`pair.connect.back`、设备卡副文拆分键 `pair.search.card_bluetooth`/`pair.search.signal_strong`/`pair.search.signal_weak`/`pair.search.not_bound`（原 pair.search.found 静态整句退役，2026-12-03 实现期拆分补登记；zh/en 两译文）。
- **对端同步**：`spec.md`（F-CHA-03 / AC-17~AC-22）、`design.md`（D-CHA-03）、`integration-test.md`（TC-CHA-03）。

## 6. 文案/资源键集对账表

> 事实源：原型 Pair1~4 逐屏可见文案。片段类型逐类核对，G1~G3 缺口计数须全为 0。

| 片段类型 | 所属屏 / 控件 | 原型可见文案 | 键 | 键集登记处 | 追溯表行 |
|---|---|---|---|---|---|
| 导航标题 | Pair1~4 外壳 | 添加设备 / 连接 Wi-Fi / 正在连接 / 连接成功 | `nav.title.Pair1~4` | moecat-app NAV 登记处（既有） | §1 页头 |
| 状态文案 | Pair1 扫描中 | 正在搜索附近的小泡泡… | `pair.search.scanning` | data-model §3 | UI-C1 |
| 空态 | Pair1 | 还没有发现设备 | `pair.search.empty` | data-model §3 | UI-C1 |
| 行标题 | Pair1 设备卡 | Moe-Cat X | 设备名（动态，非文案键） | — | UI-C1 |
| 行副文 | Pair1 设备卡 | 蓝牙 · 信号强 · 未绑定 | `pair.search.found` | data-model §3 | UI-C1 |
| 按钮 | Pair1 | 重新搜索 | `pair.search.rescan` | data-model §3 | UI-C1 |
| 步骤说明 | Pair1 三条 | 用 Type-C 线给小泡泡通电 / 顺时针扭动背后音量开关… / 屏幕出现蓝牙图标… | `pair.search.hint1~3` | data-model §3 | UI-C1 |
| 按钮 | Pair1 底部 | 找不到设备？查看帮助 | `pair.search.help` | data-model §3 | UI-C1 |
| 分区标题 | Pair2 | 让小泡泡连上家里的网络 | `pair.wifi.title` | data-model §3 | UI-C2 |
| 行标题 | Pair2 | Wi-Fi 名称 / Wi-Fi 密码 | `pair.wifi.ssid` / `pair.wifi.password` | data-model §3 | UI-C2 |
| 输入占位 | Pair2 | 请输入 Wi-Fi 密码 | `pair.wifi.password` | data-model §3 | UI-C2 |
| 注记 | Pair2 告警条 | 不支持 5GHz 网络… | `pair.wifi.band_hint` | data-model §3 | UI-C2 |
| 按钮 | Pair2 | 下一步 | `pair.wifi.next` | data-model §3 | UI-C2 |
| 状态文案 | Pair3 | 40% / 请保持手机靠近小泡泡… | 动态百分比 + `pair.connect.hint` | data-model §3 | UI-C3 |
| 行标题 | Pair3 四阶段 | 蓝牙已连接 / 发送网络信息 / 设备连接 Wi-Fi / 绑定到你的账号 | `pair.connect.stage1~4` | data-model §3 | UI-C3 |
| 按钮 | Pair3 | 取消 | `pair.connect.cancel` | data-model §3 | UI-C3 |
| 成功文案 | Pair4 | 连接成功！/ 小泡泡已经连上你家的 Wi-Fi… | `pair.done.title` / `pair.done.subtitle` | data-model §3 | UI-C4 |
| 信息胶囊 | Pair4 | Wi-Fi · Home_2.4G / 固件 v1.0.0 / 电量 100% | `pair.done.wifi` / `pair.done.firmware` / `pair.done.battery` | data-model §3 | UI-C4 |
| 按钮 | Pair4 | 开始使用 | `pair.done.start` | data-model §3 | UI-C4 |

| 编号 | 判据 | 计数 |
|---|---|---|
| G1 | 片段无键 | 0（设备名/动态百分比为动态值，非文案片段） |
| G2 | 键未登记 | 0（全部在 data-model §3 登记） |
| G3 | 追溯表未覆盖 | 0 |
