# 需求台账：20261112_watch-align-themes

## 1. 需求元信息

- 需求 ID：`20261112_watch-align-themes`
- 名称：时钟表盘屏按原型对齐 + 正式主题包实例交付
- 创建时间：2026-11-12
- 状态：进行中（② SPEC 已按用户拍板先例闭环，见 §4）
- 影响聚合根：`clock-theme`（主：Watch 屏契约 + normal 包实例）、`moecat-app`（Watch 屏统一头部纪律——零 spec 增量，实现欠账随本轮修复）
- 需求分支：`xiaozhi-esp32-clock-theme`（worktree 复用旧分支快进 master 553d356）
- 关联升级条件：解除 `clock-theme/spec.md` AC-23 的「四款 normal 包实例本期不做」升级条件

## 2. 原始需求（用户原文，2026-11-12）

> 1 界面有两个返回
> 2 没有按原型/home/leiyf/esp/moe-catx-20261019/moecat-app 来
> 3 要求做非星期表盘做一两个主题，星期表盘做一套主题，星期表盘已经有资源，非星期表盘，就从星期表盘中抽两个放上去就行
> （附截图：时钟表盘屏——统一头部返回 + 屏内「< 时钟表盘」返回并存、今日表盘 `--` 占位、主题包「暂无主题包」）
> 后续指令：「完成钟表开发后，直接进入下一个 moecat-remind 的实现阶段，记得先合并 master 代码到 moecat-remind worktree 上，然后再开始开发」

## 3. 业务影响面

- 移动端：`Watch` 屏（`src/moecat/watch/`）按 `clock-theme/specify/mobile-api.md` §2 冻结契约补齐呈现（圆形设备屏预览 / 按星期自动切换 / 24 小时制开关 / 包列表 / 应用 + 进度轮询 / banner / 删屏内自绘返回）。
- 服务端：`data/clock/` 新增 ≥2 个正式 `normal` 包实例（从星期主题资源抽取，零新 CLKP 构建），`index.json` 注册；路由零改动（list/update/progress 既有）。
- 设备端：零改动。
- 打包脚本（xiaozhi-esp32-scripts）：零改动（不触发新构建）。

## 4. 未知项与假设（拍板轨迹）

- 用户指令「完成钟表开发」按本项目拍板先例（`moecat-ai进入实现阶段` 2026-11-07 同款）视为：方案 A（范围三块全做）+ 拍1~拍4 按 AI 推荐；拍5（24 小时制落点）预授权在 SPEC 内取证后按推荐闭环（CHK-1）。
- 拍1 需求 ID `20261112_watch-align-themes`、主组件 `clock-theme`、分支 `xiaozhi-esp32-clock-theme`（复用无领先提交旧分支快进 master）。
- 拍2 范围 = 双返回修复 + Watch 屏契约对齐 + normal 包实例交付。
- 拍3 normal 包 2 个：「经典款」「极简款」。
- 拍4 「星期表盘一套主题」= `cat-week-7d` 成套核对即交付（weekdays 1~7 映射齐备，已核实），不新画素材。
- 拍5/CHK-1 24 小时制开关 = App 预览层呈现开关（预览时间文本 24h↔12h），设备端时间格式能力零改动、登记升级条件。
