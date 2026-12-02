# 需求规格：QEMU 虚拟板本地语音唤醒能力（真检测）

## 0. 需求元信息
- 变更来源：用户指令「给qemu增加wake能力，qemu能不能直接调用wake模型？」→ 确认「改」→ 归属裁定「spec 放到 qemu 中」+ 联动裁定「A，不在wake那建分支，直接在qemu spec改一下wake spec」。
- 类型：修改已有（在 `qemu` 聚合根就地增量；`wake` 聚合根仅同步 AC-2 口径一处）。
- 关联需求：`20261025_wake-model`（模型资源已出厂预置）、`20261116_qemu-afe`（F-9 已让 `qemu_wake.cc` 从交织帧取 ch0 的准备工作）。
- 影响的聚合根 specs 清单：
  - `specs/specs/qemu/`（**修改**，主：新增 F-10 / AC-16~20，design §5.4 改写，api/IT/checklists/loop-state 增量）。
  - `specs/specs/wake/`（**修改**，仅 AC-2 判定句同步：QEMU 由"恒假"改为"据实返回"，其余零改动）。
- 状态：进行中（完工后由 implement 阶段 C 更新 changes.md 状态为已交付）。
- 分支/变更：需求分支 `xiaozhi-esp32-qemu`（复用既有 merged 分支的 worktree，不带 `-b`；两组件 spec 均在此 worktree 内改，不另建 wake 分支）。

## 1. 原始需求
- 「给qemu增加wake能力，qemu能不能直接调用wake模型？」
- 「改」
- 「spec放到qemu中」
- 「A，不在wake那建分支，直接在qemu spec改一下wake spec」

## 2. 业务影响面

| SPEC ID | 受影响对象 | 类型 | 风险 | 说明 |
| --- | --- | --- | --- | --- |
| qemu | F-10 QEMU 本地唤醒检测（新） | 新增能力 | 中 | QEMU 从"无本地唤醒、靠 REPL wake 语义命令等效输入"升级为"能从宿主麦克风 PCM 真检测唤醒词并报硬件事实"；复用既有 `EspWakeWord` + `/assets/wake_word` 模型 + `QemuCodecDevice` 采集，框架与应用层零改动 |
| qemu | design §5.4 跨板 Read 契约 | 设计修订 | 低 | 原记"`qemu_wake.cc` 零改动、无交织降混落点"作废，改为真检测实现：ref_en 交织时取 ch0（mic）降混喂模型、mono 时直喂 |
| wake | AC-2 静态断言"两板可用性恒假" | 需求口径同步 | 中 | QEMU 由恒假改为据实返回，原"两板恒假"断言与新能力冲突；按用户裁定 A 同步改写，保留 moe 真实检测与第三类板降级的既有口径 |
| xiaozhi-service | 唤醒事件消费链路 | 零改动 | 低 | QEMU 命中经既有 `EmitWakeWord` → 收敛入口 → 会话启动链路送达，与 REPL wake 语义命令共用下游，服务端零改动 |
| asset-build | `/assets/wake_word` 模型打包 | 零改动 | 低 | 模型已由 `20261025_wake-model` 预置，`gen_qemu_flash.sh` 已把 `main/assets` 烤入 assets 分区，QEMU 镜像直接可读 |

合规/资损：无（纯设备端能力）。运行级验证受 QEMU 宿主音频注入条件约束，不可达记 `SKIPPED(env)`、不伪造 PASS。

## 3. 未知项与假设
- U-1 原文未定义"直接调用 wake 模型"的落点；假设：复用工程既有 `components/wake_word` 的 `EspWakeWord`（板级无关、esp-sr WakeNet 封装），不另造检测器；影响 F-10 AC-16；验证方式：design §新节描述 + 实现期 grep 依赖。
- U-2 原文未定义采集来源；假设：复用 `QemuCodecDevice::Read()`（MMIO 0x6000F000 REC FIFO），不新增音频通道；影响 AC-17；验证方式：design §5.4 与 api 契约。
- U-3 原文未定义无模型/无音频后端时行为；假设：沿用框架 `WakeDevice` 降级口径（`IsAvailable()=false`、`Start/StopDetection` 空操作、不产事件、不崩）；影响 AC-19；验证方式：AC-19 静态与运行分支。
- U-4 原文未定义 QEMU 上唤醒词与真机是否一致；假设：同一 `wn9l_nihaoxiaozhi_tts3` 模型、同一 16kHz 单声道口径；影响 AC-16/AC-18；验证方式：运行级宿主注入唤醒词音频观察日志。
- U-5 交织帧降混口径；假设：ref_en 生效时取每帧低 16 位（mic）、mono 时直取样本，与 waveshare/moe 一致；影响 AC-17；验证方式：design §5.4 + host 纯逻辑单测（若抽纯函数）。
