# 20261127_sync-sleep-pause 交付证据快照

## 任务 → AC → 证据
| 任务 | AC / IT | 证据 |
| --- | --- | --- |
| T1 服务端单测先行 | AC-2~AC-6 | `tests/test_sleep_pause_sync.py`（先跑 4 failed/1 passed；实现后 5 passed） |
| T2 IT-14 集成测试 | IP-14 / IT-14 / AC-1~AC-4 | `tests/it/test_sleep_pause_sync_it.py::TestSleepPauseSyncIT`（4 passed） |
| T3 设备端用户暂停态与两工具 | AC-1, AC-5, AC-6 | `sleep_app.h/.cc`（`UserPause/UserResume/user_paused_` + 两 user_only 工具） |
| T4 设备端恢复门禁 | AC-2 | `SleepApp::Resume()` 首行 `if (user_paused_) return ESP_OK;` |
| T5 服务端下发联动 | AC-3~AC-6 | `sleep_app_handler.py`（`_dispatch_device_control` + `_pause`/`_resume` 时序） |
| T6 服务端上报门禁 | AC-2, AC-3 | `mcp_handler.py`（用户暂停期间忽略 playing/paused 上报） |
| T7 验证总闸 | 全量 | 定向回归 36 passed；`idf.py build` 成功（embedded2.bin 生成）；`integration-test.md` IT-14 已回填 |

## 缺口与移交（④ 代码审核复核）
- `IT-14` 的「设备侧 QEMU 真实交还事件运行观测」未纳入自动化：本轮服务端链路用真实 handler + 真实通知处理函数 + 记录型设备边界（MCP / app WS）通过，设备侧行为以代码 + 编译通过验证。该观测转为人工 UAT，归 `partial`（P2），不冒充已自动覆盖。
- 既有 `test_AC_24_resume_continues_same_pump_without_restart` 断言从「零 MCP 调用」更新为「仅下发 `self.sleep.resume`、不重发 `self.sleep.start`」——AC-24 原意（不从暂停点重新起播）保持，断言按新契约等价收紧而非放宽。
