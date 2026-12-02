# 20261102_moecat-sleep — 睡眠模式（定时 + 白噪音 + 播放控制）

> 原始需求留档：一次性落盘，不随 loop 改写。实现与偏差见同目录报告 `20261102_moecat-sleep_report.md`；
> 组件现状见 `specs/specs/sleep/specify/`（**2026-11-07 并入裁定**：用户拍板「moecat-sleep 应该合并到 sleep 中去，重复了」——独立组件 `specs/specs/moecat-sleep/` 目录撤销，本需求以 `sleep` 组件 **F-8** 承载；第 1~2 轮的独立组件与设计冻结过程见 `changes.md` 本行与报告留档）。**依赖 `20261102_moecat-shell`。**
> 口径注记（SPEC 轮回写，REQ 原文不动，冻结口径随并入迁入）：① REQ-1~3「发 `{"cmd":"…"}` 帧」属原型演示装置、不抄——按机制层冻结口径改写为「常规点击直接调统一请求封装发语义请求」（CHK-1）；② REQ-5 `{"evt":"sleep",…}` 收窄为推送事件名 `sleep` + 载荷均可选（CHK-5）；③ 原型「睡眠主题」区块为摘录遗漏、按原型事实源纳入（CHK-2）；④ 本期 sim 装配验收，真实服务端端点与设备端执行为依赖缺口登记；⑤ CHK-1~6 / DEC-1~4 已按推荐口径全量答复闭环、CHG-01 进度条默认值对齐 AC-15。

## 范围（对应预览屏）

迁移预览 `Sleep.dc.html`（睡眠模式页）。

## REQ

- **REQ-1**：睡眠定时 6 档（15 / 30 / 45 / 60 / 90 / 持续播放），选中态高亮，发 `{"cmd":"sleep_timer","v":m}`（0 = 持续）。
- **REQ-2**：白噪音 6 种网格（雨声 / 海浪 / 森林 / 壁炉 / 咖啡馆 / 呼噜声），选中态高亮，发 `{"cmd":"play_noise","v":id}`。
- **REQ-3**：当前播放条显示噪音名、剩余时间倒计时、进度条，并提供 播放 / 暂停 / 停止 控制
  （发 `noise_resume` / `noise_pause` / `noise_stop`）。
- **REQ-4**：定时倒计时按秒递减（1s tick），到 0 或持续播放时按预览口径呈现。
- **REQ-5**：接收 `{"evt":"sleep","noise","playing","remain"}` 回填播放态与剩余时间。

## 边界

- 白噪音实际音频由设备端播放，App 只下发指令（本期模拟，不播放真实音频）。
- 与现有小智 `SleepScreen`（`20261021_sleep-mode` 的移动端页）：〔用户纠偏 2026-11-02〕口径为**替换**——本页占掉 4 Tab 中的「睡眠」位，旧 `SleepScreen` 随 shell 根入口替换后不再可达；两者属不同产品概念，代码不合并（旧页物理清理另行处理）。

## 纠偏轮（2026-11-07 验收，用户拍板「按 A」）

> 用户原文（针对 `xiaozhi-esp32-mobile-ui.md` §3 UI-C3「『表盘设置』纯导航 `Watch`」）：「这个不是纯导航，睡眠模式有自己的屏幕主题，要自己实现，不是用钟表的」。同轮呈报诊断与方案（A/B/C）后，用户回复「按 A」（睡眠模式自建「睡眠屏幕主题」子屏，注册表新增 `SleepTheme` 行，胶囊改导航到自有屏，彻底删 `Watch` 依赖）。

- **口径 1（能力归属）**：睡眠模式拥有自己的「屏幕主题」设置界面，由本组件（`20261102_moecat-sleep`，承载于 `sleep` 组件 F-8）自行实现，**不引用** `Watch` 钟表表盘屏（归 `20261102_moecat-expr-watch`）。「屏幕主题」胶囊（原「表盘设置」）进入本组件自有 `SleepTheme` 屏（`SleepThemeSettingsScreen.tsx`），零请求纯导航。
- **口径 2（契约影响）**：机制层 `nav/registry.ts` 追加重属本组件的 `SleepTheme` 屏行（SC-1 注册点 ≤2 的既有扩展点，属扩展非修改既有契约）；同步 `moecat-app` 三份契约文档屏数口径（22/23 → 26，含历史滞后补齐）；文案键 `sleep.theme.watchSettings` → `sleep.theme.screenTheme`，新增 `sleep.theme.screenTitle` / `sleep.theme.screenHint`；AC-9 / IT-11⑤ 同步改写。
- **口径 3（范围）**：睡眠屏幕主题 = 四档渲染风格（star/moon/minimal/breath）的自有设置界面，与设备端 `set_sleep_theme` 两层渲染语义一致（风格由本组件设置、内容由设备端按白噪音/定时渲染）；不引入 `Watch` 钟表表盘屏内容、不触及端点与 `sleep` 分区契约。
- **归因**：业务口径纠偏（范围/能力归属），按 I-4.2 回流 SPEC（spec.md F-8 / `mobile-ui.md` / `data-model.md` §7.3 / `integration-test.md` IP-11 / `tasks.md` / `loop-state.json`），用户已显式拍板「按 A」，不重开 CHK/DEC、不登记 feedback。
