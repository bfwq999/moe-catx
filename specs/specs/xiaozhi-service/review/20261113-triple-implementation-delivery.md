# 交付证据快照：20261113 三需求实现批（asr-eot / refine-agent-expression / tts-stream）

> ③ IMPLEMENT 阶段 C 收口快照（删 tasks 分节前落证，任务历史查 git）。分支 `xiaozhi-esp32-xiaozhi-service`，worktree `/home/leiyf/esp/xiaozhi-esp32-xiaozhi-service`（组件级复用）。

## 任务 → AC → 证据映射

### 20261113_asr-eot（F-16，AC-89~94）—— T-07~T-12

| 任务 | 回链 AC | 交付证据 |
| --- | --- | --- |
| T-07 EOU Provider（基类/FireRed ONNX/工厂降级） | AC-92 加载段 | `core/providers/eou/{base,fire_red_chat}.py` + `core/utils/eou.py`；tests/test_eou_provider.py 15 例 |
| T-08 离线增量识别器（SenseVoice 节流重跑 + 前缀锁定） | IP-13 中间文本 | `core/providers/eou/incremental_asr.py`；tests/test_turn_prefix_lock.py 16 例 |
| T-09 判停协调器（两级判停/撤回窗/超长兜底/结构化决策） | AC-89/90/91/94 | `core/handle/turn_taking.py`；tests/test_turn_taking.py 17 例 |
| T-10 音频链路接入与回退 | AC-92/93 | asr/base.py 接管分支 + connection/websocket_server 装配；glue 用例 5 例；moecat IT-7 回归修复（3/3） |
| T-11 模板配置段（DEC-3 五参数默认值） | DEC-3 | config.yaml EOU 段（默认不启用）；tests/test_eou_config_template.py 5 例 |
| T-12 IT-13 集成落地 + 回填 | AC-89~94 全覆盖 | tests/test_turn_end_eou_it.py 3 例（含真实权重档）；IP-13 测试类回填；quickstart §8.5 |

真实模型档实测（模型已由用户离线分发 2026-11-14）：FireRedChat-turn-detector 加载 539ms、推理 7~17ms、两类 logits 类1=说完（极性实测完整句≫未完句）；SenseVoice 静音幻觉（「嗯。」）为已知真实行为由 EOU 判停承接。

### 20261113_refine-agent-expression（F-14，AC-70~78）—— T-13~T-15

| 任务 | 回链 AC | 交付证据 |
| --- | --- | --- |
| T-13 A 层提示词重写 | AC-70/71/72 | agent-base-prompt.txt（冲突消解/禁默认 smile/轮内主动性/3 组对照样例/语言段 20→2 行；23 名清单与占位符契约零改动）；tests/test_agent_prompt_render.py 10 例 |
| T-14 B 层按分句同步下发表情 | AC-73~77 | textUtils.send_emote_for_sentence/finish_round_emote + TTSMessageDTO.emote_scan 来源标记；tests/test_emote_per_sentence.py 13 例 |
| T-15 IT-11 集成落地 + 残段修复 + 回填 | AC-70~78 + IP-11 八组 | tests/test_emote_rhythm_it.py 9 例；装配同构实测抓到残段表情泄漏（AC-76 真实缺陷）并修复；IP-11 测试类回填 |

### 20261113_tts-stream（F-15，AC-79~88）—— T-16~T-21

| 任务 | 回链 AC | 交付证据 |
| --- | --- | --- |
| T-16 Piper POC | design §4 选型核实 | piper-tts 1.8.0 定稿：medium RTF=0.042/首块 48~216ms、x_low RTF=0.023；脚本落 tmp/（不入库）；wav 留证 |
| T-17 共享切句单一真源 | AC-82 前置 | core/utils/sentence_split.py（原样提取，口径零变更）；tests/test_sentence_split.py 9 例（含双形态对拍） |
| T-18 Piper 流式 provider | AC-79/80/81/84/85 | core/providers/tts/piper_stream.py（SINGLE_STREAM/增量直送/帧级下发/打断即止/收尾恰一次）；tests/test_piper_stream_provider.py 8 例；真实冒烟 39 帧 2.34s |
| T-19 文本流分叉双消费 | design §3.4 核心线 | 合成侧吃增量 + 表情侧吃共享分句；tests/test_tts_stream_fork_it.py 3 例 |
| T-20 配置切默认 + 首帧可观测 | AC-79/86/88 | config.yaml 默认 TTS=PiperStream（Kokoro/Moss 保留回退）；first_frame_latency_ms 记录；tests/test_tts_stream_config.py 5 例 |
| T-21 IT-12 集成落地 + AC-87 核验 | AC-79~88 全覆盖 | tests/test_tts_stream_it.py 8 过 + 1 xfail（运行期配置跟踪既有卫生问题留痕）；AC-87 改动集断言测试；master...HEAD 无设备侧文件 |

## 交付闸门核对

- **AC 全覆盖**：AC-70~94 grep 对账全有带号测试方法（AC-78 语气感知/AC-88 阈值达标 = spec 标注的本期不做条件项；AC-87 为改动集断言）。
- **集成点全覆盖**：IP-11（9 例）/ IP-12（8+1 xfail）/ IP-13（3 例）测试类全部回填并实跑通过；集成点矩阵缺口 0。
- **全量回归**（最终轮）：673 passed / 2 failed（db_migration×2 主干既有）/ 1 xfailed / 13 errors（sleep IT 环境项×12 + clock 收集×1，均主干既有）——**零新增失败（AC-93 口径达成）**。
- **设备侧零改动（AC-87）**：`git diff master...HEAD -- xiaozhi-esp32-embedded*` 为空。
- **三方一致性对账**：跳过——本工程非 VP 低代码平台体系，server docs 无 §6.2 六项口径（对账真源不存在）。

## 已知遗留与待用户裁定事项

1. **`data/.config.yaml` 在主干即被 git 跟踪**（违反工程 AGENTS.md「不提交运行期敏感文件」红线；IT conftest 程序化改写该文件并留行尾漂移）——处置待用户裁定（git rm --cached + gitignore 或保留）；tts-stream AC-⑦ 以 strict xfail 留痕。
2. **EOU 模型与 Piper 声模型**：已由用户离线分发至 worktree `models/`（二进制不入库 ✓）；worktree 清理时需用户自行迁移或重新分发。
3. **EOU 中文判停准确率 / TTS 真实首帧时延 / 提示词语气感知（AC-78）**：归 ⑤ 人工验收条件项。
4. **worktree 保留**：含用户未跟踪模型资产，收口时按例外处置保留（未 `--force`），④ 审核在合并后的主干进行。
