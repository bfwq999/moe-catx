# 确认区（CHK 澄清 + DEC 决策）：moecat-home 首页

> 门禁：SPEC 设计出口卡点前，本需求分节所有 CHK/DEC 均勾 `[x]`、答复已回写相关清单与设计、且分节已删除。
> 分工：CHK 只问需求口径（完整性/明确性/一致性/可度量/覆盖）；DEC 只问技术决策与契约取舍。

## 已闭环分节（留痕索引）

> 本文件按需求 ID 分节承载待答项；分节全部人工答复、回写并删除后在此留一行索引（正文口径以组件 `specify/` 各份与需求台账报告为真源，此处不留答案副本）。

- `20261102_moecat-home` 首页（状态条 · 心情卡 · 互动 · 入口卡 · 事件条 · 离线态）—— **已闭环删除（2026-11-06）**：CHK-2 / DEC-2 由用户 2026-11-05 裁定回写；CHK-1、CHK-3~CHK-9 与 DEC-1、DEC-3~DEC-5 共 11 项由用户 2026-11-06 拍板**全部按 AI 推荐口径答复**（未知态 `--`/未连接；`imu{action}`/`touch{}` 最小载荷；事件条 5 条上限 / `HH:MM`；低电量阈值 20%（charging 豁免）；离线 = `Main` 屏内形态分支；每日衰减本期不做；入口卡纯导航零请求；mood 初值 100；DEC-1 `mood.ts` 纯函数 / DEC-3 `events.ts` 搬运模块 / DEC-4 资源登记+占位 / DEC-5 server 落库 `t_device_state`）；答复轨迹见 `specs/changes/20261102_moecat-home/20261102_moecat-home_report.md` 第 4 轮（契约冻结轮）。
- `20261107_device_manage` 增量 CHK-A / CHK-B（入口归位）—— **已闭环删除（2026-11-07）**：经 `20261107_device_manage` CHK-7 批量拍板**均按 AI 推荐口径答复**（设备管理入口与 F-2 衔接不冲突：台账空呈「添加设备」、非空呈当前设备名；`device.entry` 由 `moecat-device` 域单点定义、本组件零新增译文）；随后 `20261107_home-device-entry` 用户裁定把设备管理入口由 `EntryCards` 底部卡上移为首页顶部快捷入口并文案二态化（新增 `device.add` 键），现行口径以 `spec.md` F-2 / F-11 / AC-36、AC-37 为真源。
- `20261111_device-switch-online` 切换默认设备后在线状态归属与 AI 只读恢复 —— **已闭环删除（2026-11-11）**：CHK-1~CHK-5 与 DEC-1 共 6 项由用户「按推荐冻结spec」拍板**全部按 AI 推荐口径答复**（切换成功服务端即重推新默认设备一帧 `state`；未达快照前清空未知态；`imu`/`touch` 照旧全记入；缺 `deviceId` 整帧丢弃 + 忽略计数；设备标识归一化 / MCP 就绪窗口 / 5s↔30s 倒挂本期不修仅登记升级条件；DEC-1 服务端 `set-default` 成功后 `snapshot_state(新设备)`）；现行口径以 `spec.md` F-13 / AC-41~AC-44 与各设计份为真源。

> **契约冻结状态（2026-11-06）**：`data-model.md`、`xiaozhi-esp32-mobile-ui.md` §8 模块契约附录（原 `xiaozhi-esp32-mobile-api.md`，2026-11-07 等价并入）、`xiaozhi-esp32-server-api.md`、`xiaozhi-esp32-embedded2-api.md` 均已冻结；`integration-test.md` 集成点矩阵缺口 0；组件 `specify/` 各份为唯一真源。
> **契约冻结状态（2026-11-11 增量）**：`20261111_device-switch-online` 本需求分节已删空（CHK-1~CHK-5 与 DEC-1 共 6 项由用户 2026-11-11「按推荐冻结spec」拍板全部按 AI 推荐口径裁定回写——切换成功服务端即重推新默认设备一帧 `state`；未达快照前清空未知态；`imu`/`touch` 照旧全记入；缺 `deviceId` 按非默认设备整帧丢弃 + 忽略计数；设备标识归一化 / MCP 就绪窗口 / 5s↔30s 倒挂本期不修仅登记升级条件；DEC-1 服务端 `set-default` 成功后 `snapshot_state(新设备)` 恰推 1 帧）；本需求增量份（`spec.md` F-13 / `design.md` / `data-model.md` / 两份 `-api.md` / `-ui.md` / `integration-test.md` IP-8）已冻结，集成点矩阵 8 个 IP 缺口 0；冻结批次 `20261111_switch-b1` 记于 `loop-state.json`。
- `20261203_mood-init` 心情初值写入时机改定 —— **已闭环删除（2026-12-03）**：DEC-1 由用户答复「1」（即选项 1 / 推荐 A）裁定——心情初值 100 的写入落点取 **A：`_ensure_cache` 缓存首次建立即写 `mood=100`**（单点改动，覆盖设备绑定后首次连接 / 首次上报 / 首次互动与进程重启重建全部路径；绑定设备 `state` 快照恒带 `mood`，效果与「绑定 handler 写 + 上线钩子兜底」等价且少两处改动）；现行口径以 `spec.md` AC-48 与 `xiaozhi-esp32-server-api.md` §1.6/§5 为真源。


