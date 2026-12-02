# 20261110_sleep-playback-controls 原始需求

## 用户原文（2026-11-10 08:46，会话 `sess_1dba14d8`）

> 睡眠模式中，在播放状态中点击主题、白噪声，设备端并不跟着切换，要求还有点击暂存，剩余时间直接就置0了。点击终止按钮不反应。

（「暂存」疑为「暂停」笔误，待 CHK-1 裁定。）

## 追加要求（2026-11-10 设计出口裁定轮）

> CHK-4：「终止按钮点击后要求终止播放」；DEC-1：「A，同时增加恢复」；DEC-2：「A」；DEC-3：「B」。

- 「同时增加恢复」为**用户主动新增能力**：暂停后须能恢复播放（不是只能停止后重新起播）。取证 `core/handle/sleepMusicPump.py` 的 `SleepMusicPump` 已原生提供 `pause()` / `resume()`（转码循环挂起/恢复、ffmpeg 随管道写满自然阻塞可续），故恢复无需重建泵、无需 seek。
- 逐项裁定口径、派生的 DEC-4（恢复语义与失败提示载体）及仍待裁定的 CHK-1~3 见 `specs/specs/sleep/specify/checklists.md` 本需求分节。

## 现象拆解与代码现状取证（主干 `fcf1ff7`，AI 初判、待裁定）

| 编号 | 现象 | 取证 |
| --- | --- | --- |
| P-1 | 播放态点「主题」，设备端不跟着切换 | `core/api/sleep_app_handler.py::handle_app_theme` 播放中只 `send_xiaozhi(..., action="update_sleep_theme")` 推主题包 URL，未重发 `self.sleep.start`；设备端 `main/xiaozhi/xiaozhi_app.cc:388` 有 `update_sleep_theme` 分支（下载-校验-解包-翻槽热替换），但还须核实 `self._playing(conn)` 判定、包 URL 鉴权与热替换是否真生效 |
| P-2 | 播放态点「白噪音」，设备端不跟着切换 | `handle_app_noise` 只做 `noise → 真实场景 id` 映射并 `{"scene_id","has_music"}` 返回，**无任何设备下发/重发**，属明确缺口 |
| P-3 | 点击「暂存/暂停」，剩余时间直接置 0 | `SleepScreen.tsx::onTogglePlay` → `requestSleepPlay(false)` → `handle_app_play` 见 `playing is False` 转 `handle_app_stop` → `_real_stop` 推 `playing=False, remain=0`；移动端 `applySleepEvent` 把 `remain=0` 回填，覆盖本地 `stopSleep()` 的 `minutes*60`。**暂停被当成停止** |
| P-4 | 点击「终止」按钮不反应 | `onStop` 先本地 `stopSleep()` 再 `requestSleepStop()`；服务端 `_device` 不可达 / `DEVICE_NOT_READY` 时返回失败，移动端按 F-2/F-4/F-5「页面不弹错不等待」忽略 → UI 已停、设备仍在播，用户感知无反应 |

## 既有口径（不可误改）

- F-8 / AC-6：点定时档剩余重置为该档总秒数**属设计**，不是本次缺陷。
- AC-9：播放中改主题，服务端须自动重新下发。
- AC-11：白噪音映射到服务端两个真实场景之一。
- AC-14：停止须发请求；AC-22：明确离线时播放/暂停与停止钮禁用、白噪音仅切选中。

## 归因与回流层级

- 属「用户对已交付特性的能力/行为口径纠正」，按 I-4.2 走「先文档后实现」回流 `specs/specs/sleep` 五件套；按 I-4.6「不回流」清单**不登记 feedback**（同 `20261109_sleep-offline-play-guard` 判例）。
- 本轮独立需求 worktree：`xiaozhi-esp32-sleep`（`/home/leiyf/esp/xiaozhi-esp32.tag/xiaozhi-esp32-sleep`），与 `xiaozhi-esp32-clock-theme` 既有 worktree 分开；本需求全部文档与代码增量只落此处。
- 待答项见 `specs/specs/sleep/specify/checklists.md` 本需求分节（CHK-1~4 / DEC-1~3）；**全部裁定前不改设计份、不写实现码**。

## 第二轮裁定闭环（2026-11-10）

> 用户原文：「推荐，回spec，确认后再进入实现」。

- CHK-1~3 按 AI 建议取 A、DEC-4 按 A；连同首轮 CHK-4 / DEC-1~3，**全部待答项闭环**（逐项回写见 `specs/specs/sleep/specify/checklists.md` 本需求分节）。
- 本轮按「先文档后实现」回写 `specs/specs/sleep/` 五件套增量：需求份 F-8/AC-23~27、设计份 `design.md` / `mobile-ui.md` / `server-api.md` / `data-model.md`、`integration-test.md` IP-13/IT-13、`quickstart.md` §8.6、`tasks/tasks.md` T-P1~6。
- **设计冻结待用户确认**：确认前不写实现码与测试码（用户明确要求）。

## 第三轮用户纠偏：前端子工程只出 UI 设计份（2026-11-10）

> 用户原文：「mobile-api.md，移动端是前端，应该出ui设计度」。

- 规范依据（已存在、非本轮新增）：`constitution/SKILL.md` I-6 与 `specify/SKILL.md` §C——`<子工程>-api.md` 仅面向后端子工程；前端子工程不另出 `-api.md`，其模块契约并入 `<子工程>-ui.md` 的「模块契约附录」。
- 核查结论：本需求增量落在 `specs/specs/sleep/specify/xiaozhi-esp32-mobile-ui.md` §6.3，该目录**无** `mobile-api.md`，落点符合用户口径；`tasks/tasks.md:548` 的历史任务 T-S2 输出描述残留一处 `moecat-app/xiaozhi-esp32-mobile-api.md` 引用（历史留档、指向旧冻结契约，非本轮新增）。
- 存量违规（不在本需求范围、本轮不动）：`clock-theme/specify/mobile-api.md`（6 份文档 21 处引用）、`moecat-app/specify/xiaozhi-esp32-mobile-api.md`（2026-11-04 已冻结契约，多份引用）。清理属文件级范围扩缩 + 已冻结契约变更，按 I-4.3.1 ③ 须用户显式拍板后单独回 ② SPEC 处置。
- 本轮处置：按 I-4.4/I-4.6 同轮登记 feedback 候选 `FB-20261110-mobile-frontend-ui-design`（`specs/feedback/`，治理类文本按 I-8.1 豁免建 spec）；本需求侧仅在此记变更来源，**不改 `specify/` 任一设计份、不写实现码/测试码**。
- 状态不变：仍为「② SPEC 设计冻结待用户确认」，T-P1~6 未启用。
