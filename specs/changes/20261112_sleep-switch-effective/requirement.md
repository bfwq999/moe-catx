# 20261112_sleep-switch-effective 原始需求

## 需求来源与原文说明

用户 2026-11-12 指令：「继续sleep的实现阶段，已经实现了部分了」。

本需求前半程（缺陷取证 + 设备端/服务端第一半修复）在上一会话完成，原始报障原文与会话 ID 因上下文不可恢复而缺失；下述现象按**在途未提交代码的修复注释**（`sleep_app.cc` / `sleep_theme_download.cc` / `sleep_app_handler.py`，注释均标 20261112）与本轮机器取证**如实重建**，供 ④ 代码审核核对。

## 现象拆解与取证（重建）

| 编号 | 现象（用户视角） | 取证 |
| --- | --- | --- |
| P-1 | 睡眠中切换主题/白噪音，设备端不生效，随后跳回纯时钟表盘 | 设备端 `self.sleep.start` 受理后经 `EnsureSceneFromUrl` 挂空回调：下载成功既不刷新 `slot_` 也不重绘；槽位与 NVS 失同步后任何一次 `ShowDial` 找不到新场景资源 → 纯时钟兜底（`sleep_app.cc` 20261112 修复注释） |
| P-2 | 切换后的场景/主题选择重启后丢失 | `self.sleep.start` 受理路径只改内存（`scene_`/`cfg_.theme`）不落 NVS（`sleep_app.cc:388` 修复注释「此前只改内存不落盘，重启丢配置」） |
| P-3 | 主题下载忙时后续切换悬空无反馈 | `SleepThemeDownloader::EnsureSceneFromUrl` 忙时直接 return，不回调 `done`，调用方悬挂（`sleep_theme_download.cc:88` 修复注释） |
| P-4 | 播放态切白噪后主题包与场景名实错配 | 服务端 `_start_scene` 的 `theme_pack_url` 取 `_SELECTED_THEME`（独立维度），manifest 场景取白噪场景——`pack≠scene` 时设备端按错名落盘/找不到资源（`sleep_app_handler.py:402` 修复注释） |

## 本轮续做取证（2026-11-12，上轮修复未覆盖的两个结构性缺口）

| 编号 | 缺口 | 取证 |
| --- | --- | --- |
| G-1 | 起播链路场景恒回落 `"rain"`，与最近选择错配 → 起播即跳纯时钟 | 冻结契约 `server-api.md` §1.7 / `data-model.md` §7.4：`play` 请求体 `{playing}`（无 noise）；真实移动端 `requestSleepPlay` 只发 `{playing}`（`state.ts:251`）；`handle_app_play` 起播场景 `body.get("noise") or "rain"` 恒 rain，`theme_pack_url` 却取 `_SELECTED_THEME` → 最近选择 ≠ rain 时必错配。IT-12/IT-13 全部以 `{"playing":true,"noise":"rain"}`（App 不发的形状）驱动 → 假绿 |
| G-2 | 移动端主题四档（star/moon/minimal/breath）不在真实清单 → 点击必 `SCENE_NOT_FOUND`，切主题不生效 | `state.ts:37` 四档 id + `requestSleepTheme` 原样上送（`state.ts:246`）；服务端清单仅 `['rain','fireplace']`（`data/sleep/index.json`），`handle_app_theme` 对清单外 id 直接拒绝；sim→real 迁移从未对账（mobile-ui.md UI-C3 仍为四档、server-api §1.7 仍为「`{theme}`」无映射口径） |

G-1 同时暴露规范漏洞：IT/E2E 请求形状未对齐真实客户端调用点 → 已按 I-4.6 登记 `FB-20261112-sleep-it-request-shape`（`specs/feedback/`）。

## 本轮裁定记录（两项采推荐项，供 ④ 复核）

用户对两项取向问题未及答复（AskUserQuestion 无返回），按 I-8.7「③ IMPLEMENT 连续自主执行段」与工具指引以**推荐项**继续，逐项留痕：

- **DEC-S1（G-1 修复口径）＝ 服务端单侧收口**：`handle_app_play` 起播场景 = `body.noise`（显式，兼容既有调用）→ `_SELECTED_THEME[key]`（最近一次映射/选定场景）→ `"rain"`（默认）；`theme_pack_url` 恒取同一场景 id（pack≡scene，彻底消除错配类缺陷）。代价：显式 noise 与存量选择不一致时以显式为准（场景单维度语义）。备选「移动端补传 noise」被否：pack 独立取值的错配风险仍在。
- **DEC-S2（G-2 修复口径）＝ 主题四档映射两真实场景（暂定表）**：移动端 `requestSleepTheme` 经单点映射表发真实场景 id（star/moon/minimal→rain，breath→fireplace，按视觉冷暖暂定、表驱动单点可调），服务端零改动、UI 四档结构与 AC-20/21 固定宽度单行契约零变更；选中态仍为本地四档值，服务端回填的场景 id 由既有守卫忽略。备选「主题卡数据源改真实清单」被否：改动面大（AC-7/8/20/21 重写、偏离原型），且与白噪宫格语义重复。

## 回流层级与既有口径（不可误改）

- 属「实现暴露既有五件套设计缺口」，按 I-4.2/I-4.4.1 先改文档再改码；规范侧只登记 feedback、不实时回补。
- 既有口径：F-8/AC-25 播放态切换语义、F-9/AC-9 主题三态、F-9/AC-11 两真实场景清单、F-8/AC-22 离线封锁、AC-20/21 固定宽度单行——均维持不变，本轮只补「起播场景来源」「主题四档映射」两个未定口径。
- 本轮全部文档与代码增量只落需求 worktree `xiaozhi-esp32-sleep`（`/home/leiyf/esp/xiaozhi-esp32-sleep`，分支 `xiaozhi-esp32-sleep`，复用既有 worktree 不重复 add）。
