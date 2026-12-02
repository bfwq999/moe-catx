# 交付证据快照 — F-17 表情→氛围灯联动（12 预设表情色驱动）

> 需求：`20261114_emoji-ambient-link`（F-17 · AC-95~99）。本快照随 ③ IMPLEMENT 阶段 C 归档落盘（2026-11-16 归档对账补录）。
> 实施日期：2026-11-14 · 需求分支：`xiaozhi-esp32-xiaozhi-service` · 提交：`cc9e335d`
> 落点工程：`xiaozhi-esp32-embedded2`（固件）。服务端仅按既有 `emote` 链路发情绪名，**零改动**。

## 1. 交付物清单（T-13~T-16）

| 任务 | 内容 | 文件 |
| --- | --- | --- |
| T-13 | 12 预设表情名→RGB 纯函数 `EmotionRgbByName`（header-only，零 ESP/FreeRTOS 依赖，host 可编译；未知名/空串返回无效） | 新增 `main/ambient_light/include/emotion_rgb_map.h` |
| T-14 | `AmbientLightController` 表情色通道（DEC-1-A 优先级：表情色 > 会话态状态色 > 用户空闲态氛围色；新增 `PushEmotion`/`ClearEmotion`；无灯板 `kNoLamp` 降级不变；`OnAmbientWritten` 在表情色活跃时不抢占） | 改 `main/ambient_light/include/ambient_light_light.h`、`main/ambient_light/ambient_light_light.cc` |
| T-15 | `app::App::PushServerEmotion` 解析出 12 预设 `cmd` 后调虚钩子 `OnEmotionColorPushed(cmd)`（基类空默认、零新增依赖）；`XiaozhiApp` 覆写经 `ambient_light_ctrl_->PushEmotion` 下发 | 改 `main/include/application.h`、`main/xiaozhi/include/xiaozhi_app.h`、`main/xiaozhi/xiaozhi_app.cc` |
| T-16 | host ctest（12 条目映射断言 + 仲裁器替身 LampSink 断言）+ CMakeLists 登记 + 静态 grep 证据 | 新增 `test/ambient_light/test_emoji_ambient_link.cc`；改 `test/ambient_light/CMakeLists.txt` |

## 2. 任务 → AC → 证据映射

| 任务 | 回链 | 证据 |
| --- | --- | --- |
| T-13 | AC-95 | host ctest `emoji_ambient_link` 断言 12 条目 == design 定稿 RGB（DEC-2 定稿表）；映射为设备侧单一事实源，服务端不持有（本需求服务端零改动、跨仓零漂移）；纯函数 header-only 零 ESP 依赖 |
| T-14 / T-15 | AC-96 / AC-97 | host ctest 替身 LampSink：会话态 `SetRgb` 入参 == 映射色、退出码 0；空闲态回落用户氛围色或默认灭；无灯板 `kNoLamp` 不阻断；`PushServerEmotion` → 虚钩子 → 仲裁器链路在位（`xiaozhi_app.cc` 经 `EmotionRgbByName` 查色后调 `OnEmotionColorPushed`） |
| T-14 | AC-98 | 源文件 grep 灯色写入点单一：仲裁器 `sink_->SetRgb` 仅 `ambient_light_light.cc`（决策唯一入口）；`xiaozhi_app.cc` 的 `SetRgb` 为 LampSink 桥实现（执行缝转发，非决策点）；构建退出码 0 |
| T-16 | AC-99 | grep `main/ambient_light/` 无新增 NVS 持久化键（既有 `ambient_light.h` 用户色键不变）、无新增 Kconfig；构建退出码 0 |

## 3. AC 覆盖做差（spec.md F-17 全量 AC-95~AC-99）

| AC | 判定 | 守护用例 / 证据 |
| --- | --- | --- |
| AC-95 映射纯函数、跨仓零漂移 | 覆盖 | host ctest `emoji_ambient_link` PASS（2026-11-16 复跑，见 §4）；服务端无独立灯色映射 |
| AC-96 表情切换驱动灯色 | 覆盖（真机灯效待 ⑤） | host ctest PASS；固件构建随 F-18 交付覆盖——waveshare/moe/qemu 三板 `idf.py build` EXIT=0 编译同一 `ambient_light` 表情色代码（见 full-duplex 快照 §4/§8.4） |
| AC-97 空闲回落用户色 | 覆盖 | host ctest 仲裁器状态机断言 PASS |
| AC-98 写入点单一 | 覆盖 | grep 证据 + 构建退出码 0 |
| AC-99 零新增依赖/配置键 | 覆盖 | grep 证据 + 构建退出码 0 |

缺口四分类：**missing 0 / partial 0 / contradicts 0 / unrequested 0**；waived：无。

## 4. 验证命令与结果

| # | 命令 | 结果 |
| --- | --- | --- |
| 1 | `./test/run_all_host_tests.sh ambient_light`（2026-11-16 复跑取证） | **PASS**（`build/test_reports/ambient_light.xml` 含 `emoji_ambient_link` 用例，runner 退出码 0） |
| 2 | `./test/run_all_host_tests.sh codec`（2026-11-16 复跑取证，F-18 同批回归） | **PASS**（`aec_uplink_gate` / `barge_in_abort` 用例在位） |
| 3 | 固件构建（随 F-18 交付构建，编译含 F-17 已合并代码） | waveshare/moe/qemu 三板 `idf.py build` EXIT=0（full-duplex 快照 §4/§8.4） |
| 4 | 静态 grep（AC-98/AC-99） | 写入点单一 + 无新增 NVS 键/Kconfig |

## 5. 归档受阻说明（与 full-duplex 快照 §5 同因）

实施时 worktree 并存 `20261115_xiaozhi-role` 在途 SPEC 产物占用共享文件（`changes.md` / `loop-state.json` / `specify/` 五份），本需求归档同被延后；2026-11-16 由 role-prompt 进入 ③ IMPLEMENT 前的对账批次一并补录（tasks 分节清除、`changes.md` 补行、本快照落盘）。任务→AC→证据快照已固化于本文，tasks.md 本需求分节按阶段 C 口径清除（历史查 git）。
