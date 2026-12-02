# s2s-voice-chat 评审留档

> 本文件承载交付归档前的任务→AC→证据快照（tasks 与 loop-state 交付即删，过程数据在此留痕）。④ 代码审核与 ⑤ 用户验收在合并后的主干上人工复核。

## 20261123_s2s-voice-chat 交付快照

### 任务→AC→证据

| 任务 | 回链 AC | 证据 |
| --- | --- | --- |
| T1 provider 改造：qwen_livetranslate.py → qwen_audio_realtime.py（人设注入/纯语音/barge-in） | AC-2~AC-8 | `core/providers/s2s/qwen_audio_realtime.py`；单测 8 例带号全绿 |
| T2 旧同传 provider 移除（文件+配置段+运行配置） | AC-9 / AC-10 | 文件已删；全仓 grep 无 `qwen_livetranslate`/`QwenLiveTranslate` 残留（tests 断言工厂抛 ValueError）；config.yaml AC-10 测试绿 |
| T3 测试重写（AC 号单测 + IT 集成） | AC-1~AC-12 / IT-1~IT-3 | `tests/test_s2s_provider.py` 24 例全绿（`pytest tests/test_s2s_provider.py` 24 passed） |
| T4 装配与分流回归 | AC-11 / AC-12 | initialize_s2s 3 例 + IT-1 两向分流全绿 |

### 交付闸门核对

- AC 覆盖：AC-1~AC-12 全部有带号测试可 grep，无一遗漏。
- 集成点覆盖：IP-1（IT-1 ×2）/ IP-2（IT-2）/ IP-3（IT-3 ×2）全部落地为 `test_*_IT` 测试类；`integration-test.md` 矩阵缺口 0。
- 回归：worktree 全量 `pytest tests/ -q`（排除既有收集错误 test_clock_package_import.py）= 13 failed + 26 errors + 890 passed；与主干同口径对照，失败/错误集**逐条一致（差集为空）**，零新增回归。既有失败属主干基线问题（qemu 三端/音乐真实 e2e 环境依赖、db/device_update/tts_stream 既有失败），与本需求无关。
- 真实联调：DashScope 连网端到端留待运维配置 API Key 后人工冒烟（integration-test.md「本期不做」已声明）。

### 完工判定

已交付（2026-11-23，③ IMPLEMENT 交付闸门通过，自动合并主干）。
