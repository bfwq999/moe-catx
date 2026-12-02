# 需求规格：唤醒打断绕开 VAD 时代门控（实现-规格漂移修复）

## 0. 需求元信息

| 项 | 值 |
| --- | --- |
| 需求 ID | `20261125_wake-bargein-bypass-gates` |
| 名称 | 播放期唤醒命中绕开静默窗/feed 超限/回声相关/饱和守卫四道门 |
| 类型 | 缺陷修复（实现未对齐已冻结规格 AC-145~147「不喂入唤醒判定」口径） |
| 关联需求 | `20261125_afe-wake-bargein`（DEC-1/AC-145~147 冻结口径）、`20261124_self-echo-loop`（第六道闸）、`20261125_vad-bargein-cleanup`（VAD 退出打断链路） |
| 状态 | 进行中（② SPEC → ③ IMPLEMENT） |
| 涉及子工程 | `xiaozhi-esp32-embedded2`（仅 `main/xiaozhi/xiaozhi_app.cc` 调用点）；服务端、移动端零改动 |
| 分支/变更 | 需求分支 `xiaozhi-esp32-wake-bypass-gates`，worktree `/home/leiyf/esp/xiaozhi-esp32-wake-bypass-gates` |

## 1. 原始需求

用户真机（moe/waveshare）反馈：**「语音播放时，无法 wake——喊唤醒词播报不停」**（barge-in 打断完全未发生）。

经定位确认为实现-规格漂移：`20261125_afe-wake-bargein` 的 DEC-1 裁定与 AC-145~147 冻结口径为「三道 VAD 误打断门对唤醒路径**不适用、不喂入唤醒判定**」，但 `xiaozhi_app.cc` 打断判定调用点仍把以下门控喂给 `ShouldTriggerBargeIn`：

- AEC 收敛静默窗（起播 1.5s，AC-145）；
- feed 超限丢旧（AC-146）;
- 回声相关峰值 ≥0.5（self-echo-loop 第六道闸，播放期 mic×参考互相关天然偏高，常驻拦截）；
- 饱和守卫（AC-147，独立函数在动作块内调用）。

播放期上述条件常驻成立 → 唤醒命中永远被判 false → 播报停不下来。用户已确认修法：**让唤醒命中绕开这些门**。

## 2. 业务影响面

| SPEC 组件 | 受影响对象 | 类型 | 风险 | 说明 |
| --- | --- | --- | --- | --- |
| `xiaozhi-service` | F-18 / AC-145~147 | 落地对齐 | 中 | 「声明不适用」→「实现不喂入」：调用点恒传放行值（false/false/0.0f），饱和守卫调用块移除；纯函数、常量、host 既有用例全保留（门控资产化，升级条件启用时恢复喂入） |
| `xiaozhi-service` | AC-144 / AC-148 | 零改动 | — | 播放期门（AC-144）与 fetch 提升保留；`already_triggered` 每轮至多一次保留（防播报内容含唤醒词的自打断死循环） |
| 其它组件 | — | 零改动 | — | 音乐态打断走 `MusicPlaybackApp::OnBargeInDetected`（无门控，不受影响）；self-echo-loop 服务端回声窗（AC-164）不涉固件门控，零改动 |

## 3. 未知项与假设

- U-1 绕开第六道闸（回声相关）后，若 TTS 播报内容恰含唤醒词，wakenet 会在回声中检出并自打断一次；假设：可接受——`already_triggered` 保证每轮至多一次、无死循环，且唤醒词出现在播报内容的概率低；升级条件：真机复现即另立需求（AC-145 已预写该场景）。
- U-2 绕开静默窗后，起播 1.5s 内的唤醒命中立即打断；假设：符合用户诉求（此前宁漏勿误过严）；AEC 未收敛期的打断质量由服务端回声窗（self-echo-loop AC-164，服务端 1.2s 窗压 VAD 起音）兜底，与服务端零改动口径不冲突。
- U-3 饱和守卫移除后，mic 饱和期间唤醒命中仍会打断；假设：可接受——饱和不产生虚假唤醒词（wakenet 关键词匹配），饱和只影响音质不影响语义判定。
