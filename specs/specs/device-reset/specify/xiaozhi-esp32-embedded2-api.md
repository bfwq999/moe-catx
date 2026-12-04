# device-reset · 固件接口契约（xiaozhi-esp32-embedded2-api.md）

> 组件：device-reset。需求：20261202_device-info-align 第二轮（batchId `20261202_device-info-align-03`）。状态：SPEC 设计份已落盘，契约已冻结（7a 全按推荐裁定通过）。
> 消费方：服务端下发语义归 `moecat-device` server 份 S-6（本份只定义设备侧帧契约与执行编排）。

## C-0 契约边界

| 边界 | 口径 |
| --- | --- |
| 新增能力 | `ResetService`（`main/reset/`）：订阅 `factory_reset` 命令、执行清空编排、回报结果帧 |
| 复用机制（只引用） | 消息通道订阅分发（`MessageChannel::Subscribe`，框架零改动）、存储门面（`EraseAll()` 既有；littlefs `Format()` 新封装落 `framework` 存储，D-2）、`esp_restart()` |
| 不属本契约 | 服务端下发等待/超时语义（`moecat-device` server 份 S-6）、App 交互（`moecat-device` F-12）、配网流程本体（`wifi-provisioning` 零改动） |

## C-1 命令帧契约

| 方向 | type | payload | 语义 |
| --- | --- | --- | --- |
| 服务端→设备 | `factory_reset` | `{}` | 请求设备恢复出厂（清空用户存储并重启） |
| 设备→服务端 | `factory_reset_result` | `{status:"accepted"\|"failed"[,reason]}` | **accepted 先行回报**（先于清空动作）；清空失败回报 failed、不重启 |

## C-2 执行编排契约

1. 收 `factory_reset` → 回报 `accepted`（先于任何清空动作——不变量，AC-1）。
2. 清空 NVS（存储门面 `EraseAll()`，用户命名空间全擦）。
3. 格式化 littlefs 分区（门面 `Format()` 封装，包装 `esp_vfs_littlefs_format("assets")`）。
4. `esp_restart()` → 重启后无 Wi-Fi 凭证 → 既有配网流程接管（`wifi-provisioning` 零改动）。
5. 步骤 2/3 任一失败 → 回报 `failed[,reason]`、**不重启**、设备保持当前状态在线（App 可重试）。

- 载荷构造为单点纯函数（非法/缺字段 ⇒ 返回空串 ⇒ 不出帧，仿 `device_report_policy` 惯例）；宿主可 host 单测。
- **覆盖 AC**：AC-1、AC-2、AC-3。

## C-3 内部模块（非契约）

| 模块 | 职责 | 边界 |
| --- | --- | --- |
| `ResetService` | 命令订阅 + 执行编排 + 回报 | 不含配网逻辑、不含升级逻辑（OTA 归 `ota` F-7） |
| `reset_report_policy`（纯函数） | 上行帧载荷构造 | host 可测、非法输入不出帧 |

## 变更记录

- `API-CHA-01`｜状态 `done`｜batchId `20261202_device-info-align-03`｜新建本份（C-0~C-3）；7a 全按推荐裁定、已冻结。
