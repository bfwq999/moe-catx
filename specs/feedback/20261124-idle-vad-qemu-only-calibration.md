---
feedbackId: FB-20261124-idle-vad-qemu-only-calibration
captureStage: UAT
triggerSource: 用户实时纠正（原话摘要：要求 10s 无交互退 listen 表情、30s 退钟表，但 moe 真机上没效果）
deviationType: 规范漏洞
requirementId: 20261123_idle-emote-return
component: specs/specs/xiaozhi-service
relatedSkills: specify, implement
status: 待挑选
---

# 环境相关阈值（VAD/能量门控）仅 QEMU 标定即定稿，缺真机标定门禁

## 期望 vs 实际

- **期望**：`20261123_idle-emote-return` 的空闲复位门控（10s 表情档 / 30s 退出档）在真机（board_moe）上按预期生效。
- **实际**：真机上永不生效。根因——`XiaozhiApp::ProcessUplinkFrame` 的语音活动判定用单帧峰值 `> 500` 阈值，该阈值是按 QEMU 虚拟麦克风环境标定的（注释假设"典型环境底噪 <200"）；moe 真机 MIC1 底噪增益后峰值 ≈850~1150，恒超阈值 → 每帧 `has_voice=true` → 空闲计时每 60ms 复位一次，两档永远不到期。

## 根因归因

1. **规范漏洞（主因）**：SPEC/设计阶段对"环境相关参数（VAD 阈值、能量门控、增益等）"没有真机标定门禁——design 只在 QEMU/host 环境验证即冻结，注释里的环境假设（"典型环境底噪 <200"）无真机实测支撑，也未在 spec/design 里标注"该阈值为 QEMU 标定值、真机需复标"的显式边界。
2. **次因**：同一固件内已存在按真机口径校准的软件 VAD（`speech_vad_`，RMS 0.07 + attack/release 滞回），空闲门控却另起了一套单帧峰值阈值——同类判定双口径并存，无"同判定共用同一校准源"的约定。

## 回流落点建议（候选，按路由矩阵）

- **工程规范缺口** → 宿主工程 `xiaozhi-esp32-embedded2/AGENTS.md`（或其 docs/）：候选条款——"凡依赖采集环境（底噪/增益/回声）的阈值型参数，design 须显式标注标定环境与真机复标边界；同一物理量的判定（如语音活动）不得多口径并存，须复用同一校准源"。
- **SPEC 缺口侧** → 本次修复已按 I-4.2 回流 `xiaozhi-service` 设计份（门控机制改 RMS+滞回同口径），不属于本候选范围。
