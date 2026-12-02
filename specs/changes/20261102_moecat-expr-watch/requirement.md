# 20261102_moecat-expr-watch — 表情库 · 时钟表盘 · 互动触发表情

> 原始需求留档：一次性落盘，不随 loop 改写。实现与偏差见同目录报告 `20261102_moecat-expr-watch_report.md`；
> 组件现状见 `specs/specs/moecat-app/specify/`。**依赖 `20261102_moecat-shell`，入口来自 `20261102_moecat-home`。**

## 范围（对应预览屏）

迁移预览 `Expr.dc.html`（表情库）、`Watch.dc.html`（时钟表盘）、`Trigger.dc.html`（互动触发表情）三屏。

## REQ

- **REQ-1**：表情库网格展示可选表情，选中 / 下发 `{"cmd":"set_expression","v":...}`（模拟），呈现当前生效表情。
- **REQ-2**：时钟表盘列表展示可选表盘，下发 `{"cmd":"set_watchface","v":...}`（模拟），呈现当前表盘。
- **REQ-3**：互动触发表情页（`Trigger`）展示 IMU / 触摸等事件到表情 / 心情反应的联动说明与预览。
- **REQ-4**：三页从首页入口卡（`moecat-home` REQ-5）可达，返回走 shell 页间栈。

## 边界

- 表情 / 表盘资源与真实下发由设备端 + 现有 xiaozhi 主题体系承载，本 change 只做 Moe-Cat 预览风格的选择 / 下发 UI（模拟）。
- 不接 `/xiaozhi/emoji`、`/xiaozhi/clock` HTTP 接口（与现有 `NekoStyleScreen` / `ClockScreen` 不同源、不复用其 API）。
