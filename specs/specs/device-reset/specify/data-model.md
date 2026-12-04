# device-reset · 数据模型（data-model.md）

> 组件：device-reset。需求：20261202_device-info-align 第二轮（batchId `20261202_device-info-align-03`）。状态：SPEC 设计份已冻结（7a 全按推荐裁定通过）。
> 平台配置预检：本需求**不涉及** VP 低代码平台实体/视图/字典/菜单（工程规则：全自建表，禁用 VP 实体配置；无需调用 vp-config）。

## 数据表

- **不涉及**：本组件零新增表、零迁移——恢复出厂是设备侧无状态执行动作，服务端不下发持久化状态（下发语义与等待归 `moecat-device` server 份 S-6，内存态、零 DDL）。

## 命令帧字段（协议载荷，非库表）

| 帧 | 字段 | 类型 | 说明 |
| --- | --- | --- | --- |
| `factory_reset`（下行） | — | `{}` | 空载荷（预留扩展位） |
| `factory_reset_result`（上行） | status | `"accepted" \| "failed"` | 受理 / 清空失败 |
|  | reason | string，可选 | failed 时的失败原因 |

- 帧形态遵循既有信封（`type` + `payload`）；上行载荷构造为单点纯函数（非法/缺字段 ⇒ 不出帧）。

## 变更记录

- `DM-CHA-01`｜状态 `done`｜batchId `20261202_device-info-align-03`｜新建本份：显式登记「零表、零迁移」，仅命令帧字段口径；7a 全按推荐裁定、回流闭环。
