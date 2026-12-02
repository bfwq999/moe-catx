# 20261202_sleep-six-scenes — 睡眠主题/白噪音档位开放六档

## 原始需求（用户原文与时序）

1. 用户：将 PAOPAO_SleepOS_按需推送版_20261130 合并到当前项目中，主要合并钟表主题背景（后改口：那就不处理了）。
2. 用户：将睡眠主题的合并到睡眠背景中去 → 经澄清确认「从 PAOPAO 包提取」→ 选定方案 A（开放六档）并「确认」执行。
3. 关联前置：同会话已完成 `day2~day7` 钟表底图去星期字并重打包 6 个 `clock.bin`（clock-theme 域，纯 UI 调整豁免，不在本需求范围）。

## 根因判定与取证

- PAOPAO SleepOS 场景包（6 个 `.spk`，按需推送版 20261130）中 6 张底图与 6 段 `.fxz` 与服务端 `data/sleep/` 现有文件**逐字节相同**（MD5 一致）——无背景差异可合并。
- 真实差距：`20261117_sleep-converge-real` 曾把 App 睡眠页收敛为两档（`rain`/`fireplace`），导致 cafe/forest/ocean/purr 四档虽有完整 jpg/fxz/.sltp 却**无 manifest.json、无音源**（服务端 `_resolve_music` 判不可播）、`index.json` 未登记、移动端硬编码两档。
- PAOPAO `.spk` 内含 6 段 SNZ1 白噪音（Ogg Opus 24kHz 单声道）——四档缺失音源的真实可提取来源。

## 拍板与方案（用户「确认」）

方案 A（完整闭环）：
1. SPEC 回流（本需求）：`sleep` 聚合根需求份/设计份两档→六档。
2. 服务端（零代码）：`index.json` 登记 6 场景；cafe/forest/ocean/purr 补 `manifest.json` + mp3（SNZ1 提取 → ffmpeg 转 24kHz 单声道 48kbps）。
3. 移动端：`state.ts` 三组档位集两档→六档；主题卡 +4 枚缩略 SVG（cafe/forest/ocean/purr）；白噪音封面 +4 张（PAOPAO 底图 240×240）；i18n `sleep.theme.*`/`sleep.noise.*` 各 +4（咖啡馆/森林/海浪/呼噜）。
4. 设备端/固件：零改动（六场景 id 与主题包本就支持）。

回退方式：全部改动在需求分支 `xiaozhi-esp32-sleep` worktree 内，不合并即整体回退。

## 澄清记录（CHK）

- CHK-1（AI 澄清 + 用户答复）：「睡眠主题」所指 = PAOPAO 包睡眠素材；「合并到睡眠背景」实质 = 开放六档并补齐缺口（用户答复「从 D:\...PAOPAO_SleepOS_按需推送版_20261130钟表提取呀」+ 选 A + 确认）。
