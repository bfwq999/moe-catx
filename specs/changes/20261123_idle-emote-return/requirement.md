# requirement.md — 20261123_idle-emote-return 会话静默表情回退

## 1. 需求元信息

| 项 | 值 |
| --- | --- |
| 需求 ID | `20261123_idle-emote-return` |
| 名称 | 会话静默表情回退（说完 10s 回倾听基线，30s 退出钟表沿用既有） |
| 状态 | 已交付（2026-11-24 含真机缺陷修复轮 batch-02，见 `../../specs/specs/xiaozhi-service/review/20261124_idle-emote-fix-delivery.md`） |
| 创建时间 | 2026-11-23 |
| 影响聚合根 | `xiaozhi-service`（主，F-7 会话运行态生命周期追加） |
| 涉及子工程 | `xiaozhi-esp32-embedded2`（固件会话应用）；server / mobile 零改动 |
| 分支 | 首轮 `xiaozhi-esp32-idle-emote`（已合并，git 3f84e62d）；修复轮 `xiaozhi-esp32-idle-emote-fix`（基于 master 0a98f148） |
| 并行需求 | `20261123_fire-red-asr` 同组件另一 worktree 推进中（代码零重叠，loop-state 合并时调和） |

## 2. 原始需求

> 小智聊天语音说完10s后自动回到默认表情，30s自动退出到钟表。

裁定轨迹（2026-11-23 同日两轮）：

- 初轮扩展：每个数字人主题设默认表情 + 移动端主题封面用默认表情。
- **用户终裁**：「改成回退使用 LISTENING 表情，不加默认表情了」——主题模型（theme.json / index.json / RigTheme）、封面（cover_url）零变更；回退目标固定为既有倾听基线 `LISTENING`。

## 3. 业务影响面

- 固件会话应用新增表情静默回退：最后一次会话活跃活动后 10s 静默 → 表情回倾听基线（不退出会话）。
- 30s 空闲退出为既有行为（REQ-15/REQ-22、AC-20/AC-21，OTA 下发 voice_timeout），本需求仅验证零回归、不改机制。
- 表情呈现链、协议、服务端、移动端均零变更；零 DDL、零 vp-config。

## 4. 未知项与假设

- U-1：10s 计时基准＝最后一次会话活跃活动（与 30s 超时同源复位），非严格「TTS 播完」起算——倾听态（无播报）静默同样触发，但该态表情本为倾听基线，回退无可见副作用。待 CHK 确认（CHK-1）。
- U-2：10s 为固件常量、不经 OTA 下发（30s 沿用 OTA voice_timeout 可调）。待 CHK 确认（CHK-2 / DEC-2）。
