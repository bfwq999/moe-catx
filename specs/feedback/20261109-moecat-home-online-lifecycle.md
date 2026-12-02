---
feedbackId: FB-20261109-moecat-home-online-lifecycle
captureStage: REVIEW
triggerSource: 实现暴露（诊断 QEMU 在线但 App 首页显示离线，发现 IT-7 未落盘却已进入 IMPLEMENT 并标 16 用例全绿）
deviationType: 规范漏洞
requirementId: 20261102_moecat-home
component: specs/specs/moecat-home
relatedSkills: implement, specify
status: 待挑选
---

# 连接生命周期类 AC 被内部函数桩冒充验收，IT 缺失仍判交付

## 期望 vs 实际

- 期望：`AC-38`（设备 WS 建立 → 推 `state{online:true}`）应由真实连接生命周期事件验收；`integration-test.md` 的 IP-7/IT-7 标「待实现」时，集成点矩阵缺口非 0，不得进入/交付 IMPLEMENT。
- 实际：`tests/test_moecat_home_state.py:407/430` 直接调用 `fwd.set_device_online("dev1", True/False)` 断言帧形状，被当作 AC-38/39 覆盖；`integration-test.md:101` 明确 IT-7「待实现」（且 `:78` 明令「不直调 `set_device_online` 模拟」），`loop-state.json:34` 却记「钩子接入已完成、16 用例全绿」，`currentStep: IMPLEMENT`、`frozen: true`。最终 `core/websocket_server.py:131-135` 把上线钩子挂在长驻 `handle_connection` 返回之后，设备在线期间永不推上线帧，线上 QEMU 设备「台账在线、首页离线」。

## 根因归因

1. **门禁判据不可执行（规范漏洞）**：现有 `specify`/`implement` 的出口门禁只要求「每条 AC 有带 AC 号的测试方法可 grep」「每条 IT 有 `*IT` 测试类」，未规定「IT 回填表标『待实现』即缺口非 0、不得置已交付」，也未规定「AC 语义涉及连接建立/断开、时序、真实装配时，单测直调内部函数不得单独判为覆盖」。补这两条可执行判据后，同类「用桩冒充机制验收 + IT 缺失仍交付」可在出口卡点被拦下。
2. **执行偏差（非回流项）**：`loop-state.json` 的 `codeLocation` 缺 `state` 字段、自述与代码矛盾，属未遵守既有 I-7/I-8.3 字段骨架，修本次即可，不单独登记。
3. **实现缺陷（非回流项）**：钩子位置错误属纯 Bug 修复，走本次 SPEC 回流后修实现，不登记。

4. **同类存量污染（规范漏洞，待用户批准后单独修）**：`tests/test_app_ws_handler.py:23` 在模块顶层直接赋值 `fwd._sync_user_device_ids = lambda _uid: []` 且无恢复；全量 pytest 收集该模块后，所有 `push_user_snapshot` 快照路径恒返回 0，扩大回归余 3 例既有 AC-34 / IT-5 失败。规范缺「测试模块禁止顶层永久打桩全局 seam，须用 fixture / monkeypatch 且用例内恢复」的可执行判据，补上后同类污染可在审核阶段拦下。2026-11-09 经用户批准后已修复代码侧（tasks.md T31：改为用例内 fixture 打桩）；本候选整体仍待用户挑选（skill 判据回补部分）。

## 回流落点建议（候选，按三层路由）

- 项目无关流程纪律 → `skills/specify/SKILL.md`（SPEC 出口覆盖与变更桥卡点：IT 回填表「待实现」等价集成点矩阵缺口非 0）与 `skills/implement/SKILL.md`（阶段 C 完工检查：连接生命周期/时序类 AC 须有真实事件 IT 承接，禁止仅由直调内部函数的单测判覆盖）。
- 由用户主动挑选后才回补；AI 不擅自改 skill / 总纲 / `CB-n`。本候选落地或否决后同轮删除，不留反向引用。
