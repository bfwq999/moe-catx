# 确认区（CHK 澄清 + DEC 决策）：music-playback 聊天态音乐播放与播放期语音唤醒
> 门禁：SPEC 设计出口卡点前，本需求分节所有 CHK/DEC 均已人工答复、结论回写相关清单与设计、并逐条删除（回写即删、不留 `[x]`/闭环留痕表），分节删空后一并移除。
> 确认区命名口径（20261111_music-wakeup DEC-5 已裁定，既定事实）：新组件按 specify SKILL 用 `checklist.md`（单数）；既有组件沿用其既有 `checklists.md`（复数）追加分节、不改名（重命名留待独立治理项）。

## 20261111_music-wakeup 聊天态音乐播放期间可语音唤醒

- 状态：已全部裁定并回写（2026-11-12 用户「按推荐全部裁定」；CHK-1~6 / DEC-1~7 结论回写 spec.md / design.md / 两份 api.md / data-model.md / integration-test.md 后逐条删除，本分节删空移除——过程只查 git 与各份变更记录，无闭环留痕表）。
- 本需求当前无在途确认项。

## 20261125_afe-wake-bargein AFE 打断改为唤醒词才打断
- 状态：无待澄清项（本组件仅删实现层曾加入的 VAD→打断回调、回归 F-2 原规格「唤醒词唯一触发源」；AC-6~AC-10 判据零改动；关键裁定 CHK-1/CHK-2/DEC-1/DEC-2 归主组件 `xiaozhi-service` 确认区，本组件不重复开项）。
