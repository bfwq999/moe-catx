---
feature: app-manager
title: 应用生命周期管理 需求澄清确认区
status: done
subprojects: [xiaozhi-esp32-embedded2]
---

# 需求澄清确认区（checklists）

> 本文件为 ② SPECIFY 的澄清留档区。app-manager 已随 `20260921_clock-theme` 同源派生并交付（status: done），澄清已在 specify / plan 阶段闭环，此处无待确认条目。
>
> 历史澄清（已闭环、结论已写入 `spec.md` / `plan/design.md`，按需求 ID 不重复保留）：
> - 2026-09-26 生命周期语义澄清：退出由应用内部触发、恢复由迁回触发（结论落 `spec.md` F-5 / `plan/design.md`）。
> - 2026-10-15 显示层闭环澄清：启动入口不被呈现层自动接管覆盖、wake 会话稳定维持、呈现层不直停会话应用（结论落 `spec.md` F-9 / F-10 / F-11）。
> - 2026-10-20 应用运行入口态归属澄清：运行入口态（钟表 / AI 会话）归 app-manager 应用状态设计（由 clock-theme 迁移并入，落 `spec.md` F-1）。

## 20261101_repl-enter-clock 手动进入钟表应用（kEnterClock） ｜ 已闭环 · 2026-11-01 设计出口签准

- 状态：已闭环——用户 2026-11-01 答复"是"签准设计；结论已回写 `spec.md` F-12 / `design.md` §10 / `digital-human` F-14；对应任务见 `../tasks/tasks.md` T12~T14。
- 范围确认：只增加"手动进入钟表"这一条应用生命周期入口（事件 + App 方法），通用化到"进入任意应用"的 REPL 命令集不属本轮（防蔓延）。[x] 采纳推荐：范围收紧为单入口。

### CHK（需求澄清 · 已采纳）
- CHK-1 经 `kEnterClock` 事件走状态机统一迁移（不直调 `AppManager::StartDefault(kClock)`）——与 `wake` 路径一致；状态驱动应用生命周期单一入口，避免旁路导致检测开关/数字人同步等 `OnStateChange` 副作用遗漏。

### DEC（设计决策 · 已采纳）
- DEC-1 数字人接管态下 `EnterClockApp` 先 `EnterDigitalHuman("off")` 交还，确保钟表真进前台、不与数字人 RenderTask 抢帧缓冲。
- DEC-2 非运行态（配网/启动/OTA）收到 `kEnterClock` 安全忽略（目标态保持），与 `WakeTargetState` 非运行态口径一致，不打断配网等过程。
