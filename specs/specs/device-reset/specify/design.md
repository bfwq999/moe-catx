# device-reset · 设计主纲（design.md）

> 组件：device-reset。需求：20261202_device-info_align 第二轮（batchId `20261202_device-info-align-03`）。状态：SPEC 设计份已冻结（7a 全按推荐裁定通过）。
> 基线符合性门禁：**通过**——已读 `xiaozhi-esp32-embedded2/AGENTS.md`（分层 `main → board → framework` 不可反转 / 统一存储门面 / 任务栈红线 / 测试纪律）；`xiaozhi-esp32-server/AGENTS.md`（统一响应体 / 异步优先 / 测试端口纪律）。未发现 `MUST` 冲突。

## 1. 总体方案（结论 + 理由）

- **固件（xiaozhi-esp32-embedded2）**：新目录 `main/reset/`（声明头 `main/reset/include/`）——`ResetService` 订阅 `factory_reset` 命令（`MessageChannel::Subscribe`，先例 `xiaozhi_app.cc:410-417`，框架零改动）；执行编排 = 回报先行（`factory_reset_result accepted`）→ `Storage::nvs().EraseAll()`（既有，`nvs_backend.h:94-95`）→ littlefs 分区格式化（框架门面新增 `Format()` 封装，包装 `esp_vfs_littlefs_format("assets")`，DEC-1）→ `esp_restart()`（既有先例 `qemu_console_repl.cc:204`）；任一环节失败 → 回报 `failed[,reason]`、不重启。
- **回报载荷纯函数化**：上行帧载荷构造抽单点纯函数（仿 `device_report_policy.cc` 惯例），host 可测、非法输入不出帧。
- **服务端**：下发语义归 `moecat-device` server 份 S-6（找连接发帧 + future 等待超时，先例 `device_mcp/mcp_handler.py:530-639`）；本组件只定义固件侧帧契约与执行语义，服务端零新增机制。
- **失败语义**：accepted 表示「受理进入清空流程」；清空失败如实回报 failed（设备保持在线、当前状态不变），App 可重试。

## 2. 关键设计决策（DEC 摘要，详单见 checklists.md）

- **D-1 littlefs 清空**：框架存储门面 `file()` 后端新增 `Format()` 封装（保持业务不绕过门面直调 esp_* 的分层纪律）；NVS 清空复用既有 `EraseAll()`。
- **D-2 Format 封装归属**：封装落 `framework` 存储后端（机制层通用能力），`device-reset` 只消费——`framework` 组件 design 侧旁路登记一行，不新增 F/AC（行为内聚于既有存储门面契约）。
- **D-3 回报先行**：App 不等执行完成（清空+重启秒级~十秒级），受理即回执；执行失败经 failed 帧异步呈报。
- **D-4 清空范围**：NVS 全命名空间（用户配置与凭证）+ littlefs 全分区（下载/主题缓存）。业务只清用户域、不擦系统分区（OTA 数据分区等零触碰）。

## 3. Project Structure（本需求新增/修改文件）

```
xiaozhi-esp32-embedded2/
├── main/reset/include/reset_service.h        # 新增：ResetService 声明
├── main/reset/reset_service.cc               # 新增：命令订阅/执行编排/回报
├── main/reset/include/reset_report_policy.h/.cc  # 新增：上行帧载荷单点纯函数（host 可测）
├── main/application.cc                       # 修改：装配 ResetService
└── components/framework/storage/littlefs/    # 修改：file 后端新增 Format() 封装（framework 侧登记）
```

## 4. 复用与依赖（证据）

- 命令订阅范式：`components/framework/message/message_channel.cc:244-315`（Subscribe 即挂）。
- NVS 全擦：`components/framework/storage/nvs/include/nvs_backend.h:94-95`（`EraseAll()` 既有）。
- littlefs 格式化：`esp_vfs_littlefs_format` 未包装（勘查零命中），本增量新增门面封装。
- 重启先例：`components/board_qemu/qemu_console_repl.cc:204`。
- 载荷纯函数惯例：`main/xiaozhi/device_report_policy.cc` + `include/device_report_policy.h:53-72`。

## 5. 复杂度/自研举证表

| 项 | 决策 | 理由 |
| --- | --- | --- |
| littlefs 格式化 | 复用 esp_littlefs 官方 API 经门面封装 | 无自研格式化必要 |
| 命令分发 | 复用既有 MessageChannel Subscribe | 框架零改动 |
| 状态/事务 | 无状态单次执行 | 清空+重启无中间态持久化需求 |

## 6. 变更记录

- `D-CHA-01`｜状态 `done`｜batchId `20261202_device-info-align-03`｜新建本份（方案总纲 + DEC-1~4 摘要 + 落点树 + 复用证据）；7a 全按推荐裁定、回流闭环。
