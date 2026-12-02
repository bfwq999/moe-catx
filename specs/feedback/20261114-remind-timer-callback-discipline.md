---
feedbackId: FB-20261114-remind-timer-callback-discipline
captureStage: 用户验收（真机缺陷报告：提醒配置后到点无响应）
triggerSource: 用户实时缺陷报告 + 交付后真机暴露——IT-10/11 全绿但真机到点不触发；根因 = 新 app 在 esp_timer 回调上下文（~4KB 浅栈）同步执行重活（SendUserText→StartChat / PushServerEmotion 读 littlefs / codec 阻塞循环）
deviationType: 规范漏洞
requirementId: 20261114_remind-timer-callback-fix
component: specs/specs/moecat-remind/
relatedSkills: implement, constitution
status: 待挑选
---
# esp_timer 回调浅栈纪律未成规范 + IT Force-seam 绕过真实调度上下文的装配同构盲区

## 期望 vs 实际

- 期望：① 到点类应用（闹钟/提醒/番茄钟）在 esp_timer 回调里只做轻活（匹配/重排程/Post 事件/Launch 任务），重活一律 Launch 进片内栈任务——闹钟第 2 轮已立此先例（alarm_app.cc 注释「esp_timer 任务栈浅禁重载」）；② QEMU IT 对「到点触发」类行为的验证覆盖真实 esp_timer 回调路径，而非只经测试 seam 直调。
- 实际：第 5 轮 ReminderApp::OnTrigger 在 esp_timer 回调里同步调 SendUserText→StartChat（重活，栈开销 16KB/24KB 级），PomodoroApp::OnTick 在 1s 周期回调里跑 PushServerEmotion（读 littlefs）+ codec 阻塞循环——真机在线到点即栈溢出重启（用户报「到点没响应」）。IT-10/11 却全绿：ForceTriggerForTest/ForceTickForTest 从 Unity 主任务（大栈）直调，绕过真实回调上下文，装配同构核验未拦。

## 根因归因

- 规范漏洞（两条同根）：① esp_timer 回调浅栈禁重载的纪律只存在于闹钟代码注释，未沉淀到 `xiaozhi-esp32-embedded2/AGENTS.md`「内存与任务栈纪律」或 implement skill 判据——判据不可执行（AI 写新 app 时读不到）；② implement skill「装配同构核验（防假绿）」只约束「命名空间/文件系统/权限上下文」维度，未覆盖「**真实调度上下文**」——测试 seam（Force/直调）绕过 esp_timer 回调/任务栈时无「须补真实上下文用例或显式论证无影响」的门禁。

## 回流落点建议（候选，按路由矩阵）

- 落点一（工程特有）：`xiaozhi-esp32-embedded2/AGENTS.md`「内存与任务栈纪律」补条目：esp_timer 回调（一次性/周期）在 esp_timer 任务（~4KB 浅栈）上执行，**禁止同步调用**会话协商/codec 阻塞写/读 littlefs 装载链等重活；到点类应用回调内只允许匹配判定/esp_timer 重排/EventBus Post/task Launch，重活一律 Launch 8KB 片内栈任务（沿 AlarmApp 先例）。
- 落点二（流程，项目无关）：`skills/implement/SKILL.md` 阶段 C「装配同构核验」补维度：凡 IT 经测试 seam（Force*/直调）绕过真实调度上下文（定时器回调/任务栈/ISR 底半部）的，必须补一条**走真实上下文**的用例（真实到期/真实投递）或在测试类注释显式论证该上下文不影响被测行为；否则计 `partial`（假绿）。
