# 需求规格：蓝牙配置网络能力（移动端 Pair1–4 + 标准 BluFi 协议）

## 0. 需求元信息

- 变更来源：用户「按原型 `home\leiyf\esp\moe-catx-20261019\moecat-app\preview` 增加蓝牙配置网络能力」；两轮拍板——① 落点「两端都做」；② 协议「复用现有 BluFi」；③ 澄清「不管原型，界面按原型，但协议什么的按标准的来，不按原型」。
- 类型：新建（承接 `20261102_moecat-pairing` 台账明确预留的「真实 BLE/Wi-Fi 传输层另立需求」）
- 关联需求：`20261102_moecat-pairing`（四屏 UI 纯模拟 predecessor）、`20261103_moe-bluetooth`（固件 BluFi 已实现，本期复用零改动）、`20261107_device_manage`（绑定沿用其服务端注册流程）
- 影响的聚合根 specs 清单：
  - `specs/specs/moecat-pairing/`（**新建**）
  - `specs/specs/moecat-app/`（**修改**：INV-10 例外 + 四屏 owner 改判）
  - `specs/specs/board-moe/`（**只读核对**：本期零改动）
- 状态：进行中（完工后由 implement 阶段 C 更新 `changes.md` 状态为已交付）
- 分支/变更：需求分支 `xiaozhi-esp32-moecat-pairing`（仅记录）

## 1. 原始需求

> 以下保留用户原话，不拆分、不掺技术方案。

- 「按原型home\leiyf\esp\moe-catx-20261019\moecat-app\preview增加蓝牙配置网络能力。」
- 裁定一（落点）：两端都做（移动端实现 Pair1–4 四屏 + 配网专用 BLE 直连通道；固件侧复用已实现的 BluFi）。
- 裁定二（协议）：复用现有 BluFi（固件已有 Espressif BluFi + DH/AES 加密，改动最小；但二进制协议，需改原型预览与 App 端对接）。
- 裁定三（澄清）：「不管原型，界面按原型，但协议什么的按标准的来，不按原型。」

## 2. 业务影响面

| SPEC ID | 受影响对象 | 类型 | 风险 | 说明 |
| --- | --- | --- | --- | --- |
| moecat-pairing | 首次使用配网向导四屏（搜索设备 / 连接 Wi-Fi / 连接中 / 绑定成功） | 新建 | 中 | 原型四屏现为 `component: null` 占位，接线后成为可达的真实配网流程 |
| moecat-app | INV-10「零设备直连」红线 | 修改 | **高** | 为配网开专用 BLE 例外，须限定在配网阶段、不得外溢到其余业务屏 |
| moecat-device | 绑定流程 | 复用不动 | 低 | 原型「云端 token 绑定 + welcome」为演示语义，本期不做，绑定沿用服务端注册流程 |
| board-moe | BluFi 配网通道 | 复用不动 | 低 | 固件 `Xiaozhi-Blufi` 广播与凭据落地已实现，本期零改动；仅做只读核对 |
| 用户旅程 | 「添加设备 → 配网 → 绑定 → 开始使用」 | 变更 | 中 | 从纯模拟向导变成可真实下发 Wi-Fi 凭据的通道；失败时须可重试而不误判成功 |

## 3. 未知项与假设

- U-1 原文未定义：移动端用哪个 BLE 库、协议栈落在 JS 还是原生；假设：以 DEC-1 交用户拍板（推荐 `react-native-ble-plx` + JS 侧 BluFi 帧实现）；影响：AC-2/AC-5；验证方式：设计份落定后按选型做技术验证。
- U-2 原文未定义：Web（react-native-web）端是否必须支持 BLE；假设：以 DEC-2 交用户拍板（推荐 Web 端走「不可用提示 + 引导用原生端」）；影响：AC-1；验证方式：Web 构建与冒烟。
- U-3 原文未定义：原型 `{"cmd":"bind"}` / `welcome` 是否实现；假设：本期不做（演示语义），绑定沿用 `moecat-device` 服务端注册；影响：AC-11；验证方式：集成测试断言无新增设备直连绑定指令。
- U-4 原文未定义：固件是否需改动；假设：零改动（BluFi 已实现）；影响：AC-10；验证方式：只读核对 `board-moe` 源码，本期不产生固件 diff。
- U-5 原文未定义：Wi-Fi 密码保护方式；假设：完全遵循 BluFi 标准 ffdhe3072 + SHA-256 + AES-CTR 握手，不自研加密；影响：AC-5；验证方式：设计份与集成测试断言无明文密码写入。
