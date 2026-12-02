# 20261202_sleep-ui-merge-scene — 睡眠页主题卡与白噪音卡合并为场景卡

## 原始需求（用户原文）

「重新改睡眠页，将主题和白噪音合并成一个，点白噪音绑定主题，点击白噪音时自动下发主题」→ 确认推荐方案（卡标题保留「白噪音」+ 现有显示名、封面样式不动；点击只发 `/noise`；`sleep.theme` 分区字段保留同写）。

## 根因判定与取证

- 服务端 `handle_app_noise`（`20261112_sleep-switch-effective` 收口）已实现「白噪切换连带切主题」：受理即覆盖主题选择态（pack≡scene），播放中重发起播自动随调下发主题包直链，未播放记录绑定起播时随调下发——**「点白噪音绑定主题 + 自动下发」服务端既成事实，本需求实质为 UI 合并**。
- 独立主题卡（`SleepThemeCard`）与白噪音卡档位 id 同为场景 id，双卡呈现冗余且易误导（两处选择同一维度）。

## 拍板与方案

1. UI 合并：删 `SleepThemeCard` 组件（含四枚缩略 SVG）、`SleepScreen` 删主题卡行、「睡眠主题」标题与 `sleep.theme.*` 文案键退役；白噪音卡成为唯一场景卡，样式不变。
2. 点击行为：恰一次 `/noise` 请求；主题下发走服务端既有链路（UI 不串联 `/theme` 请求，避免播放中重复推包）。
3. 状态分区：`setSleepNoise`/`selectSleepNoise` 同写 `noise` + `theme` 双字段（形状 `{minutes,noise,theme,playing,remain}` 不变，兼容设备推送帧回填与 `/theme` 端点兼容保留）。
4. 服务端/设备端/DDL：零改动。

回退方式：全部改动在需求分支 `xiaozhi-esp32-sleep` worktree 内，不合并即整体回退。

## 澄清记录（CHK）

- CHK-1（AI 提出三取舍 + 用户「确认」）：卡标题保留「白噪音」/点击只发 `/noise`（服务端链路自动绑定主题）/ `theme` 字段保留同写。
