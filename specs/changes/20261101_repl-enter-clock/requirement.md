# 需求：REPL 增加 human clock 命令并进入钟表应用

- 需求 ID：`20261101_repl-enter-clock`
- 创建时间：2026-11-01
- 状态：draft
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/digital-human/specify/spec.md`（F-14）+ `specs/specs/app-manager/specify/spec.md`（F-12）
- 来源：用户口头需求（一句话）

## 原始需求（原文留档）

> 「repl中增加human clock，进入clock应用」

在开发期 QEMU REPL 控制台中，于既有的 `human` 命令下新增 `clock` 子命令（`human clock`）：用户输入 `human clock` 时，固件须把前台应用切到钟表应用（`kClock` 运行子态），即进入钟面。

- 命令须大小写不敏感（与现有 `human happy` 等命令一致）。
- `human clock` 不得被当作未知情绪名而落到默认表情 HAPPY——须在情绪名解析前拦截。
- 进入钟表应用须复用既有的"状态机驱动应用生命周期"单一入口（与 `wake` 等路径一致），不得绕过 `AppManager` 直接调用应用启停。

## 范围

- 在范围内：REPL `human` 命令新增 `clock` 子命令（命令解析与回显）；应用层新增手动进入钟表应用的入口（`app::App::EnterClockApp()`）并经 `kEnterClock` 应用事件走状态机迁移到 `kClock`（由 `AppManager` 统一 `Start`/`Resume`）；数字人手动接管态下的画面交还；命令 `usage` 与 `GetCommands` 描述补充。
- 不在范围内（防蔓延）：进入其它应用（小智会话 / 待机）的通用 REPL 命令；钟表应用自身绘制 / 校时 / 皮肤（归 clock-theme）；数字人接管策略与开关取值（归 digital-human F-4）。

## 完成报告

（待实现后逐轮追加，不覆盖）
