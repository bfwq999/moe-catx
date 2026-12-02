# 20261102_moecat-home — 首页（在线 / 电量 / 心情 + 表情库·时钟入口 + 离线态）

> 原始需求留档：一次性落盘，不随 loop 改写。实现与偏差见同目录报告 `20261102_moecat-home_report.md`；
> 组件现状见 `specs/specs/moecat-app/specify/`。**依赖 `20261102_moecat-shell`（导航 / 主题 / 桥接层）。**
> 〔用户拍板 2026-11-05〕**组件归属纠正**：本需求新建**独立组件 `specs/specs/moecat-home/`**（不并入 `moecat-app` 聚合根）；上行注记「组件现状见 moecat-app」作废，组件现状以 `specs/specs/moecat-home/specify/` 为准；机制层依赖改为引用 `specs/specs/moecat-app`（导航 / 主题 / 统一请求封装 / 状态中心，该组件已冻结）。

## 范围（对应预览屏）

迁移预览 `Main.dc.html`（首页）与 `Offline.dc.html`（首页 · 离线 / 低电量异常态）。

## REQ

- **REQ-1**：顶部状态条显示设备连接态（在线 / 离线 / 充电中 / 未绑定设备）、电量百分比与电池图形、Wi-Fi 图标。
- **REQ-2**：未绑定设备时显示「未绑定设备」与「添加设备」入口（跳配对流程 `moecat-pairing`），不自动跳转。
- **REQ-3**：心情分卡片显示 0–100 心情值 + 档位标签 + 表情缩略 + 提示语，并按档位换配色渐变；
  MOOD 规则（预览已确认）：90+ 超开心 / 70+ 开心 / 40+ 平静 / 20+ 有点失落 / 0-19 想你了。
- **REQ-4**：「轻触我，和我互动吧」按钮发 `{"cmd":"interact"}` 帧、心情 +1、更新事件文案。
- **REQ-5**：表情库 / 时钟表盘两张入口卡（跳 `moecat-expr-watch`），点击进入并下发 `open_page` 帧（模拟）。
- **REQ-6**：底部事件条展示设备上报（imu / touch）文案与时间。
- **REQ-7**：设备上报驱动：`{"evt":"state"}`（online/battery/charging/mood）与 `{"evt":"imu"}` / `{"evt":"touch"}` 更新首页状态；互动（触摸 / 拿起 / 摇晃等）心情 +1。
- **REQ-8**：离线 / 低电量异常态按 `Offline.dc.html` 呈现。

## 边界

- 心情每日 0 点 -5 衰减：模拟逻辑演示即可，真机由固件维护（本 change 不实现真实定时）。
- 不接真实设备、不发真实帧（走 shell 的模拟 transport）。
