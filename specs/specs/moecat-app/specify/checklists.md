# 确认区（CHK 澄清 + DEC 决策）：moecat-app 移动应用外壳

> 门禁：SPEC 设计出口卡点前，本需求分节所有 CHK/DEC 均勾 `[x]`、答复已回写相关清单与设计、且分节已删除。
> 分工：CHK 只问需求口径（完整性/明确性/一致性/可度量/覆盖）；DEC 只问技术决策与契约取舍。

## 已闭环分节（留痕索引）

> 本文件按需求 ID 分节承载待答项；分节全部人工答复、回写并删除后在此留一行索引（正文口径以组件 `specify/` 各份与需求台账报告为真源，此处不留答案副本）。

- `20261115_ai-switch-recover` 机制层回放派发义务 —— **已闭环删除（2026-11-16）**：本组件侧无独立待裁定项，实现形态取舍随 `moecat-ai` DEC-4 由用户「按推荐全部裁定」拍板（comm 回放合入后补派发帧监听器恰 1 次）；现行口径以 `spec.md` F-10 行为联动 / AC-107 与 `design.md` 增量节为真源。

- `20261102_moecat-shell` Moe-Cat 应用外壳与导航骨架 —— **已闭环删除（2026-11-04，第 12 轮定稿）**：CHK-1/2/3/4/5/6/7/8/9/10/11/17/18/19（CHK-12 第 7 轮作废）与 DEC-1~DEC-9 全部按人工答复闭环；答复轨迹见 `specs/changes/20261102_moecat-shell/20261102_moecat-shell_report.md`。
- `20261104_moecat-i18n` 多语言机制 —— **已闭环删除（2026-11-04，第 12 轮定稿）**：CHK-13~CHK-16 与 DEC-10~DEC-12 全部按推荐口径定稿；见 `specs/changes/20261104_moecat-i18n/20261104_moecat-i18n_report.md`。
- `20261103_moecat-auth` 登录界面与本地登录会话 —— **已闭环删除（2026-11-04，第 12 轮定稿）**：CHK-20~CHK-25 与 DEC-13~DEC-18 全部按推荐口径定稿；见 `specs/changes/20261103_moecat-auth/20261103_moecat-auth_report.md`。
- `20261104_moecat-server-channel`（第 9 轮并入本聚合根）—— server 份 `xiaozhi-esp32-server-api.md` 第 11 轮已定稿冻结（CHK-19①/CHK-11②③/CHK-18/DEC-9 与定稿轮五项，裁决记录见该份 §6）。
- `20261110_moecat-header` 框架层统一头部标题与返回按钮 —— **已闭环删除（2026-11-10）**：CHK-26 / CHK-27 按用户答复「登录页、四个页签屏不套外壳」，CHK-28~CHK-30 与 DEC-19~DEC-21 按推荐口径定稿；定稿口径为 21 屏套外壳 / 5 屏不套外壳，答复轨迹见 `specs/changes/20261110_moecat-header/requirement.md` §4 与各份变更记录。
- `20261111_device-switch-online` 机制层设备事实归属 —— **已闭环删除（2026-11-11）**：DEC-2 / DEC-3 共 2 项由用户「按推荐冻结spec」拍板**均按 AI 推荐口径答复**（DEC-2 `deviceId` 归属过滤落机制层 `device` 分区唯一写入点、全部消费方零改动；DEC-3 `push_user_snapshot` 按 `is_default` 降序、末帧为当前默认设备，推送范围不变）；现行口径以 `spec.md` F-10 / AC-55~AC-56 与各设计份为真源。
- `20261112_device-switch-reset` 切换设备后首页状态复位与快照竞态回放 —— **已闭环删除（2026-11-12）**：CHK-31 / DEC-22 / DEC-23 共 3 项由用户「都按推荐来」拍板**均按 AI 推荐口径答复**（CHK-31 丢弃即 +1、回放不补偿；DEC-22 comm 模块级订阅 devices 分区、device 分区唯一写入者不变；DEC-23 `Map<deviceId, d>` 每设备最近 1 帧、匹配回放即清、无 TTL/无上限）；答复轨迹见 `specs/changes/20261112_device-switch-reset/requirement.md` §4 与各份变更记录。
- `20261112_cross-tab-back` 跨主入口进入子页返回生效 —— **已闭环删除（2026-11-12）**：CHK-32 / DEC-24 共 2 项由用户「都按推荐来」拍板**均按 AI 推荐口径答复**（CHK-32 接受两步定向的过渡呈现代价、呈现动画定制列本期不做；DEC-24 两步定向 dispatch 时序以 IT-17 装配实测定夺、结论回写设计份、改动面恒为 `navigateTo` 单函数）；答复轨迹见 `specs/changes/20261112_cross-tab-back/requirement.md` §4 与各份变更记录。
> **契约冻结状态（2026-11-10 增量）**：`20261110_moecat-header` 本需求分节已删空、CHK/DEC 全部回写；`spec.md` / `design.md` / `data-model.md` / `xiaozhi-esp32-mobile-ui.md` / `integration-test.md` / `quickstart.md` 的本需求增量已冻结，集成点矩阵 14 个 IP 缺口 0；冻结批次记于 `loop-state.json`。
> **契约冻结状态（2026-11-11 增量）**：`20261111_device-switch-online` 本需求增量份（`spec.md` F-10 / `design.md` / 两份 `-api.md` / `integration-test.md` IP-15）已冻结，集成点矩阵 15 个 IP 缺口 0；冻结批次 `20261111_switch-b1` 记于 `loop-state.json`。
> **契约冻结状态（2026-11-12 增量）**：`20261112_device-switch-reset` 本需求增量份（`spec.md` F-10 / `design.md` / `integration-test.md` IP-16）已冻结，集成点矩阵 16 个 IP 缺口 0；冻结批次 `20261112_switch-reset-b1` 记于 `loop-state.json`；**用户指示暂不进入 ③ IMPLEMENT，停在 SPEC 出口**。
> **契约冻结状态（2026-11-12 增量②）**：`20261112_cross-tab-back` 本需求增量份（`spec.md` F-2 跨主入口行为段 / `design.md` / `integration-test.md` IP-17）已冻结，集成点矩阵 17 个 IP 缺口 0；冻结批次 `20261112_cross-tab-b1` 记于 `loop-state.json`；**用户指示暂不进入 ③ IMPLEMENT，停在 SPEC 出口**。
