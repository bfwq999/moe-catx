# 20261124_idle-emote-fix 交付快照（20261123_idle-emote-return 真机缺陷修复轮 · batch-02）

## 缺陷与根因

- **现象**：moe 真机（board_moe）上「10s 无交互退 listen 表情、30s 退出到钟表」均不生效。
- **取证**（2026-11-24 串口日志）：静默期每个 50 帧（3s）窗口的最大增益后峰值 850~16384，**全部超旧阈值 500** → `has_voice` 恒真 → `ResetIdleTimer()` 每 60ms 执行，两档永不到期。交叉验证：`moe.codec` 安静段 MIC1 增益前峰值 438~576 ×4 编码增益 ×50% 固件增益 ≈ 850~1150，完全吻合。
- **根因**：单帧峰值>500 为 QEMU 标定值（注释假设"典型环境底噪 <200"），真机不成立；且与固件内已按真机校准的呈现 VAD（`speech_vad`）形成双口径。

## 任务 → AC → 证据

| 任务 | 内容 | 关联 AC | 证据 |
| --- | --- | --- | --- |
| T63 | `has_voice = speech_vad_.speaking` 同口径改码，废弃 `kVoiceActivityThreshold`/frame_peak 判活路径 | AC-154 | commit `bff83df8`；`idf.py build` EXIT=0 |
| T64 | IT-22⑥ host 用例 `test_ac154_noise_floor_never_resets_idle`（speech_vad.c 并入测试目标） | AC-154 | commit `6d71f96a`；ctest 7/7 目标全绿（`test_xiaozhi_idle_two_stage` 9 用例） |
| T65 | 完工归档与自动合并 | AC-154~157 | 本快照 + `changes.md` 置已交付 + 过程数据清理 |

## AC 覆盖核验（spec.md AC-154~157 全量做差）

- **AC-154**：IT-22①② 既有用例 + 新增 IT-22⑥（底噪不构成活跃/真语音照常复位/释放不悬挂）→ 带号用例 `test_ac154_*`（3 个）PASS。
- **AC-155**：`test_ac155_emote_fallback_never_exits_session` PASS（两档机制零变更）。
- **AC-156**：`test_ac156_recover_then_fallback_again` PASS（零变更）。
- **AC-157**：`test_ac157_*`（3 个）PASS（零变更）；30s voice_timeout 链路零改动。

集成点：IP-22 / IT-22①~⑥ 全部由 `test_idle_two_stage.cc` 机制侧承载，缺口 0；**真机复验为运行级条件项**（静默 10s 出 `wake: emote=LISTENING`、30s 出 `stop chat` 回钟表）→ 留 ⑤ 用户验收执行。

## 变更文档回链

- `specify/spec.md`：AC-154 真机口径 + F-CHA-04。
- `specify/design.md`：§3.12「空闲复位活跃判定同口径」+ D-CHA-04。
- `specify/integration-test.md`：IT-22⑥ + TC-CHA-02。
- `changes/changes.md`：状态置已交付（含修复轮说明）。

## 遗留

- feedback 候选 `FB-20261124-idle-vad-qemu-only-calibration` 待用户挑选（环境相关阈值真机标定门禁）。
- moe worktree（`/home/leiyf/esp/xiaozhi-esp32-moe`，含本地未提交 AFE 改动）需并入本修复后重刷固件，真机复验交用户。
