# 需求台账：20261203_mood-init 首页当前心情一直没值（心情初值未写入）

- **需求 ID**：`20261203_mood-init`
- **归属组件**：`moecat-home`（F-10 服务端心情维护；同源增量回原五件套，不新建组件）
- **创建时间**：2026-12-03
- **状态**：已交付（2026-12-03；③ IMPLEMENT 阶段 C 收口，证据见 `specs/specs/moecat-home/review/20261203_mood-init-delivery.md`）
- **分支**：`xiaozhi-esp32-moecat-home`（worktree：`/home/leiyf/esp/xiaozhi-esp32-moecat-home`，`loop-state.json` 的 `codeLocation` 为真源）

## 原始需求（用户原话）

「首页当前心情一直没值，原型〔截图：心情卡呈「❤ 当前心情 … 96 超开心」〕，实际〔截图：心情卡呈「❤ 当前心情 😺 ─ 心情未知」〕，你查一下原因」

（2026-12-03）用户确认：「按工作流（先回 spec 登记、再进实现）落地这个修复」。

## 排查结论（2026-12-03 取证）

- 移动端按契约正确呈现「未知态」：`HomeScreen.selectDeviceView` 以「`mood` 键是否曾出现在 `device` 分区帧」判未知（`HomeScreen.tsx`），快照缺 `mood` 字段即呈「-- / 心情未知」。
- 服务端 `mood` 存进程内缓存 `_state_cache`（DEC-5，2026-11-08 推翻落库）：`_ensure_cache` 创建缓存时 `mood=None`；`MOOD_INITIAL=100` 仅在 `_sync_bump_mood`（首条有效 `device_event`）时作累加基准（`core/api/moecat_home_forward.py`）。
- 契约 §1.6「初始值 100（CHK-9 定稿；**新设备首次绑定时写入**）」在 DEC-5 后失去实现载体——绑定 handler（写 `t_devices`）从不触缓存，「初值写入」实际从未落地。
- 后果：绑定后首次互动前，快照恒缺 `mood` → 心情未知；server 重启后缓存清零，静默设备长期未知（截图形态：电量「--」+「设备在线」+心情未知 = 快照仅含 `{deviceId, bound, online, charging}`）。

## 处置

- 根因判定：实现暴露 SPEC 缺口（契约口径随 DEC-5 失去载体 + 实现未落地），**非规范漏洞，不登记 feedback**，按 I-4.2 走 SPEC 回流（同源增量回原五件套）。
- SPEC 回流：`spec.md` 新增 AC-48（F-CHA-03）；`xiaozhi-esp32-server-api.md` §1.6/§5 改写（API-CHA-20261203_mood-init-01）；`design.md` 增量段（D-CHA-04）；`integration-test.md` IT-7 断言④补 AC-48；`checklists.md` DEC-1 待裁定（A：缓存建立即写 100【推荐】 / B：绑定 handler 写 + 上线钩子兜底）。
