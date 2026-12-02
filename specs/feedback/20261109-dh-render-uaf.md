---
feedbackId: FB-20261109-dh-render-uaf
captureStage: REVIEW
triggerSource: 运行日志暴露（QEMU 唤醒会话后 Core 1 LoadProhibited 于 rig_render_clip）
deviationType: SPEC 缺口
requirementId: 20261109_dh-render-uaf
component: specs/specs/digital-human
relatedSkills: specify, implement, code-review
status: 待挑选
---

# 渲染资源热替换缺并发生命周期判据

## 期望 vs 实际

期望：数字人主题与运行时在首次接管、交还、热替换、重复接管等所有路径下，渲染任务都不会访问已释放的主题对象；重复接管只装载一次重量级资源。

实际：2026-11-09 QEMU 日志显示同一主题被完整装载两次，`theme_unload()` 在渲染任务仍处呈现态时释放主题，渲染帧在 `rig_render_clip` 解引用悬空 `t->parts` → `EXCVADDR=0x2260` LoadProhibited 重启。既有五件套只在 `spec.md` F-12 写了「`EnsureLoaded` = 幂等加载」「`Unload` = 先停接管态并等待渲染任务落回空转」，未把「幂等」与「等待空闲」提升为覆盖**所有**卸载/重建路径的可自动判定不变量，也没有对应 AC 与集成测试。

## 根因归因

规范漏洞（设计空白）：既有设计份未定义「任何卸载或重建主题/运行时的路径必须先停渲染、确认无在途帧、先置空引擎全局指针再释放」这一不变量；`ReloadTheme()` 用固定 302ms 延时替代同步、`EnsureLoaded()` 用普通 bool 幂等且无互斥，均属该不变量缺位的具体表现。同类问题此前已在 20261030 IT-7（off→on 重载崩溃）、20261102 崩溃复盘出现 ≥2 次，符合「同类 ≥2 次升级为门禁候选」的准入条件。非一次性环境/数据/工具故障，非 AI 未遵守已有规范。

## 回流落点建议（候选，按 §3 路由矩阵）

- 本次需求内（I-4.2 正常回流）：`specs/specs/digital-human/specify/design.md` §11、`spec.md` AC-95~97、`xiaozhi-esp32-embedded2-api.md` §3.3、`integration-test.md` IP-14/IT-14 —— 已随 `20261109_dh-render-uaf` 回流，属产物增量，不算回补规范。
- 待用户挑选的工程级回补（AI 不擅自改写）：是否把「跨任务共享的渲染资源热替换必须有停渲染/等空闲握手 + 引擎入参一致性防御」升格为 `xiaozhi-esp32-embedded2/AGENTS.md` 的工程红线，或 `skills/code-review/SKILL.md` 的 P0 判据（并发释放共享资源时核有无握手）。
