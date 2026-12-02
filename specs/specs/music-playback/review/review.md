# review.md — music-playback 评审留档（过程审计 · 交付不清除）

> ④ 代码审核与 ⑤ 用户验收在合并后的主干上进行（constitution I-7）。本文件由 ③ IMPLEMENT 阶段 C 归档时写入：任务→AC→证据快照 + 实跑发现，供 ④ 复核与 ⑤ 验收使用。

## 20261111_music-wakeup 交付证据快照（2026-11-12 归档时点）

### 任务→AC→证据

| 任务 | 状态 | 证据 | 覆盖 AC |
| --- | --- | --- | --- |
| T-1 服务端测试先行 | passed | `tests/test_chat_music_pump_it.py` 首跑 collection FAIL（模块不存在）→ 终态 20 passed | AC-1~5、AC-9、AC-13 派生 |
| T-2 ChatMusicPump 泵模块 | passed | IT-1 定序/字段/节拍断言全绿（`test_music_pump_sequencing` 等） | AC-1、AC-2、AC-11、AC-12 |
| T-3 play_music 改造 | passed | 定序起播/替换/空库/缺失全绿 | AC-1、AC-3、AC-4、AC-5 |
| T-4 停泵触发器（打断/关闭） | passed | `test_pump_trigger_abort/close/idempotent` 全绿 | AC-9、AC-13 |
| T-11 唤醒受理停泵联动 | passed | `test_pump_trigger_wake` + `test_ac69_*` 全绿 | AC-69 |
| T-5 设备端测试先行 | passed | host ctest music_playback 2/2（AC-11/12/14 命名） | AC-11、AC-12、AC-14 |
| T-6 二级态接线 | passed | host 构建 + ctest 绿；迁移 case 对齐睡眠先例 | AC-11、AC-12、AC-13 |
| T-7 音乐应用与音频汇 | passed | 固件 build_qemu_mp exit=0；host 绿 | AC-2、AC-11、AC-12、AC-14 |
| T-21 wake 检测门控 | passed | DetectionEnabledFor 加音乐态成员；QEMU IT-5⑥ `detection=on` 实测 | AC-29 |
| T-8 真实三端 E2E | passed | `tests/it/test_music_playback_real_e2e.py` 14 用例 17 断言全绿（310.88s，exit 0）；双板固件构建 exit=0（build-it / build_moe） | AC-6~AC-10（IT-5）、AC-8（IT-4）、AC-2/11/12/14（IT-3） |

### AC 覆盖对账（grep 锚点）

AC-1~AC-14 全部有带 AC 号的测试锚点（服务端 `tests/test_chat_music_pump_it.py` + `tests/it/test_music_playback_real_e2e.py`、设备端 `test/music_playback/test_music_playback_signal.cc` / `test_music_playback_state.cc`）；wake AC-29 / xiaozhi-service AC-69 锚点在各自组件测试与 music-playback IT 内。

### 实跑发现（交 ④ 代码审核复核，非本需求 AC 缺口）

1. **AppManager Resume 分支跳过前台 Pause**（`main/app/app_manager.cc:30`，存量行为）：previous_ 命中时仅 Resume 后台、不 Pause 前台——影响「会话中点歌进音乐态」等迁移路径的编排完备性。本需求以单管线不变量两结局兼容断言兜住（IT-3④/IT-4），AC 行为全部达成；但该分支属 app-manager 组件机制缺口，建议后续按 I-4.2 向 app-manager 聚合根提需求修复（不在本需求范围扩围）。
2. **音乐期唤醒上报的到达路径差异**：主链（会话态点歌）下音乐期停会话，唤醒词上报按 wake AC-7 云端就绪分支口径不即时可达，停泵由紧随语音 detect（同一 listen 受理链路、触发器 3）兑现——AC-69/AC-9 的可观测结果（唤醒受理→音乐终止）成立；上报缺位的语义衔接留给 ④ 复核裁定是否需要 SPEC 澄清。
3. IT 装配注记：LLM 为本地 OpenAI 兼容 stub（点歌/招呼链路确定性），TTS 为真实 KokoroTTS；设备侧 bash 骨架（`test/music_playback/test_music_playback_e2e.sh`）为无驱动自检形态（SKIP(env)），全量断言以 pytest IT 为准。

### 交付物清单

- 业务代码：服务端 `core/handle/chatMusicPump.py`（新增）、`plugins_func/functions/play_music.py`（改造）、`core/handle/abortHandle.py` / `core/connection.py` / `core/handle/textHandler/listenMessageHandler.py`（联动）；设备端 `main/music_playback/**`（新增 4 头 2 实现）、`main/state/include/app_states.h` / `main/include/app_events.h` / `main/state/app_state_machine.cc` / `main/application.cc`（增量）
- 测试：服务端 `tests/test_chat_music_pump_it.py`（20 用例）+ `tests/it/test_music_playback_real_e2e.py`（14 用例 17 断言）+ `_server_entry_music_it.py`（IT 专用服务端入口）；设备端 `test/music_playback/`（host 2 程序 + e2e 骨架）
- 数据库脚本：无（零 DDL）；平台配置：无（零 vp-config）
- 接口文档：`specify/xiaozhi-esp32-server-api.md` / `specify/xiaozhi-esp32-embedded2-api.md` / `specify/data-model.md`（已冻结）
