# feedback 候选：SPEC 设计份对「二级态跨任务 mic 所有权交接」只写意图未写机制

- 来源：20261128_speaking-half-duplex-wake 阶段 B 编码期（T60/T61/T73）暴露。
- 现象：§3.16 冻结设计写「会话侧播报期不 Read（codec 输入引用计数让位 wake）」「唤醒命中重走 StartChat」，但未给出：
  ① 一级态 `DetectionEnabledFor` 无法表达会话内 `playing_` 二级态的 wake 启停钩子；
  ② I2S RX 单消费者（moe `rx_mutex_` 只串行化单次 Read、不解决半速碎帧），AudioInputTask 抑制分支仍 Read 排空与 wake 独占 mic 冲突；
  ③ 会话中 `EmitWakeRequest` 只 `SetPendingWakeWord`、主轴目标态仍 kAiChatting 不迁移，不触发 StartChat 重入。
- 影响：编码期必须补一组联动机制（playing_ 边沿 → App 暴露的 public wake 开关 + AudioInputTask 播报期完全不 Read + 会话内直调 StartChat），否则冻结契约无法落地。
- 规范漏洞判断：② specify SKILL 设计份模板/自检清单未强制「二级态×跨任务资源所有权」的机制描述（写了意图不等于可编码）；③ 音频/唤醒类需求的设计门禁未列「单消费者交接」检查项。
- 回流落点建议（不实时回补，待用户挑选）：
  - 项目无关流程纪律 → `specify/SKILL.md` 设计份产出要求增「二级态驱动的资源所有权交接须写明触发钩子与读写双方停启时序」条目；
  - 本项目跨子工程基线 → 各子工程 `AGENTS.md`「跨工程基线」小节增 `CB-n` 音频单消费者交接条款（当前三个子工程均未设 CB 小节，按 I-5 豁免）；具体落 `xiaozhi-esp32-embedded2/AGENTS.md` 音频纪律段；
  - 单工程特有 → embedded2 `docs/audio.md`（当前无该文档，新建需用户裁定）。
- 状态：候选（待用户从 feedback 挑选后按 I-4.4 路由落地）。
