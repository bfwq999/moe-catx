# 20261102_moecat-remind 交付证据快照（③ IMPLEMENT 阶段 C 归档，2026-11-13）

> tasks 本需求分节随交付清除，任务→AC→证据快照按 I-8.7 落此留档（任务历史查 git；含第 1/2 轮全量交付 + master 并入 cdf273e）。

## 任务→AC→证据

| 流 | 任务 | AC/IT | 证据 |
| --- | --- | --- | --- |
| server | T1~T6（前轮交付，本轮核验）+ T22 | AC-1~9/16~20/36/40、IT-4/IT-5/IT-8 | t_reminders 单表迁移 V20261110220000、六端点 + self.reminder.add MCP、全量同步/告警单点；`tests/test_remind.py` **48 passed**（38 基线 + 9 T22 带号 + AC-33 锚）、`test_alarm.py` 14 passed |
| mobile | T7~T17（round-1 交付）+ T23（本轮 UI-CHA-02/03） | AC-10~15/22~26/28~30/32、IT-1/2/3/6 | 12 套件 96 passed；EditorModal→EditorScreen 导航子屏（RemindEditor 注册 27 行、navigateTo 逐跳、取消零残留）；RemindScreen 双返回修复；IT-1⑥⑦按 TC-CHA-03 改写回填 |
| 固件 | T19/T20/T21 | AC-35~39 + DM-7、IT-9【QEMU 档】 | `self.alarm.*` 四工具 + littlefs 副本（NVS `alarm.copy_ver`/`alarm.sync_ms`）+ kAlarmRinging（触摸关闭/贪睡 1 次/离线响铃）；host 测试 15+7 全绿；QEMU IT-9 31 Tests 0 Failures（端口 5590，5555/5557 未触碰）；`idf.py build` moe 板 PASS |
| 收口 | T18 | IT-7【真实链路】 | server 段 1/1（8 断言）+ mobile 段 4/4（真实 login/JWT/fetch，动态端口 45783）；四门禁全绿：tsc 基线 35 零新增、lint 零新增、`pnpm web:build` 成功、S-1~S-6 机判 0；全量回归 server 542 passed / mobile 625 passed 均基线相等零新增 |

## AC 覆盖对账（40 条）

- 带号测试命中 37 条（`grep 'AC-n'`：server/mobile/固件三处测试）；**waived 3 条**（spec.md AC 行就地标注「本期不做 + 升级条件」）：AC-21 番茄钟设备屏显、AC-27 TTS 缓存、AC-31 app WS 多端推送。
- 集成点矩阵：IP-1~IP-9 缺口 0，IT-1~IT-9 全部落地实跑并回填测试类。

## 实现期偏差记录（最小合理实现，留待 ④ 复核）

1. 固件 MCP 框架最小扩展（`mcp_server.cc` ~15 行）：int64/数组参数经字符串参数 JSON 透传，服务端零改动。
2. NVS 键收窄：DM-7 字面键 `alarm.last_sync_ms` 超 NVS 15 字符硬限 → `alarm.sync_ms`（语义不变）。
3. littlefs `/alarm/` 目录经出厂 assets 镜像预置（运行期 mkdir 触发既有 assert）。
4. IT-9 墙钟相对匹配（QEMU 时基比例失配的装配适配；墙钟校正由断言③独立验证）。
5. IT-7 jest 需 `--runInBand --forceExit`（多 worker 与真实网络互锁）——执行口径注记。
6. AC-5 contentTop=176：UI-CHA-03 后屏体起点由外壳决定，绝对视觉位归 ⑤ UAT。
