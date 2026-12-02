# 20261111_device-switch-online 交付证据快照（③ IMPLEMENT 阶段 C 归档，2026-11-12）

> tasks 本需求分节随交付清除，任务→AC→证据快照按 I-8.7 落此留档（任务历史查 git）。

| 任务 | AC/IT | 证据 |
| --- | --- | --- |
| T22 IT-5 jest 段 | AC-17 / AC-18 / AC-43 复用 | `xiaozhi-esp32-mobile/__tests__/it/DeviceSwitchOnlineIT.test.tsx` 3/3（真渲染 Store→Comm→Navigator→DeviceDetailScreen；镜像 currentId 衔接、失败态四处不变、连续切换以最后成功为准） |
| （moecat-home T32）IT-5 pytest 段 | AC-17 / AC-18（server 侧） | `xiaozhi-esp32-server/tests/test_device_switch_snapshot_it.py` 3 passed（`test_AC17_` / `test_AC18_`） |

集成点矩阵：IP-6 由 IT-5 承接、缺口 0（测试类已回填 `DeviceSwitchOnlineIT`；`src/moecat/device/**` 生产码零改动，镜像既有 `applyDevices`/`currentId` 推导语义经 IT 验证）。
