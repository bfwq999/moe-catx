# device-reset · 需求清单（spec.md）

> 组件：device-reset（设备恢复出厂设置能力域）
> 需求 ID：20261202_device-info-align（第二轮增量，2026-12-03，batchId `20261202_device-info-align-03`）
> 状态：**SPEC 已冻结（7a 全按推荐裁定、7b 回流闭环、7c 用户授权进实现）**；新建聚合根（用户 2026-12-03 确认切分方案：恢复出厂独立成组件，与 ota 升级域分离）。
> 关联组件：moecat-device（App 侧按钮交互与服务端下发接口契约承载方）、wifi-provisioning（恢复出厂后设备重新配网，既有流程零改动接管）、websocket2/transport（连接与信封，只引用）、ota（同需求升级链路，独立演进互不依赖）。

## 范围与边界

- **管什么**：设备「恢复出厂设置」能力域——服务端下发命令帧契约（`factory_reset` / `factory_reset_result`）、固件执行编排（回报先行 → 清空用户存储 NVS + littlefs → 重启进配网）、端到端可恢复性。
- **不管什么**：App 按钮/确认弹层呈现与三接口契约（归 `moecat-device` server 份 S-6 与其 F-12）；OTA 升级链路（归 `ota` F-7）；配网流程本体（归 `wifi-provisioning`）；存储门面接口本身（归 `framework`，本组件消费其 `EraseAll()` 并推动新增 `Format()` 封装——设计落 `framework` 侧登记，见 design.md）。

## 功能条目（F-n）

### F-1 恢复出厂命令执行（固件侧）

设备收到服务端下发的 `factory_reset` 命令后：先行回报受理，再清空用户存储（NVS 用户命名空间全擦 + littlefs 分区格式化），完成后重启；重启后设备无 Wi-Fi 凭证，由既有配网流程接管。

- **输入**：下行命令帧 `{"type":"factory_reset","payload":{}}`（经既有消息通道分发，框架零改动）；存储门面（`EraseAll()` 既有 + littlefs `Format()` 新封装，见变更记录）。
- **输出**：上行帧 `factory_reset_result {status: accepted|failed[, reason]}`——**accepted 先行回报**（回报先于清空动作，App 不等执行完成）；清空任一环节失败 → `failed[,reason]` 且不重启；成功 → `esp_restart`；重启后无 Wi-Fi 凭证 → 既有配网流程（`wifi-provisioning` 零改动）。
- **执行次序（不变量）**：回报先于清空；清空先于重启；NVS 与 littlefs 清空均完成才重启（任一失败不重启、如实回报 failed）。
- **变更记录**：`20261202_device-info-align/F-CHA-01`｜状态 `done`｜batchId `20261202_device-info-align-03`｜方向：新需求输入→需求（用户 2026-12-03 裁定真做「恢复出厂设置」，切分方案 A 独立组件）｜变更项：新建本条（受影响 AC-1~AC-3）｜契约影响：embedded2-api 命令帧契约（见该份 §1）｜对端同步：`moecat-device`（F-CHA-09）、`framework`（Format 封装登记，D-2）、`moecat-app`（推送帧旁路登记）。

**验收标准**

- **AC-1（受理回报先行）**：收到 `factory_reset` → 先回报 `accepted` 再执行清空；回报帧字段与 embedded2-api §1 契约逐字段一致。（验证手段：QEMU 集成测试帧序列断言）
- **AC-2（清空与重启）**：accepted 后清空 NVS 与 littlefs → `esp_restart`；重启后设备无 Wi-Fi 凭证、进入配网态（既有配网流程零改动接管）；清空任一环节失败 → 回报 `failed[,reason]`、不重启。（验证手段：QEMU 集成测试断言帧序列、重启行为、重启后配网入口；失败样本注入）
- **AC-3（端到端可恢复）**：恢复出厂 → 设备重新配网上线 → App 重新绑定成功、设备重新可服务（链路恢复）。（验证手段：QEMU 端到端集成测试）

## 流程描述（P-n）

- P-1 恢复出厂流程：App（moecat-device F-12）二次确认 → POST factory-reset（moecat-device server 份 S-6）→ 服务端归属/在线校验 → 下发 `factory_reset` → 设备回报 accepted → 响应 issued → 设备清存储重启进配网 → 设备离线属预期；App 侧终态经 `moecat-app` 推送帧（OTA/维护状态帧族）或设备重新上线快照感知。

## 成功度量（SC）

- SC-1：本组件 AC 全部可经 QEMU 集成测试 / host 纯逻辑单测断言（不依赖读源码关键词）；有效判定项 3 条（AC-1~AC-3，本期全部必做，无「本期不做」项）。

## 变更记录（需求级）

- `F-CHA-01`｜状态 `done`｜batchId `20261202_device-info-align-03`｜新建本组件五件套（F-1 + AC-1~AC-3 + P-1）；对端同步：`moecat-device`（F-CHA-09）、`xiaozhi-esp32-embedded2-api.md`（本组件 §1）、`design.md`、`integration-test.md`（IP-1~IP-2/IT-1~IT-2）、`checklists.md` 分节。
