# 交付证据快照：20261201_offline-prompt-asset-ogg + 20261201_opus-dec-lifecycle

## 批次与范围

- 冻结批次 `20261201_offline-prompt-asset-ogg-01`（7c 二次确认通过，2026-12-01 用户选「1」），成员 AC-196~AC-202（asset-ogg AC-196~201 + opus-dec-lifecycle bugfix AC-202）。
- 组件 `xiaozhi-service`，子工程仅 `xiaozhi-esp32-embedded2` + 构建期脚本 `xiaozhi-esp32-scripts`；协议帧 / server / mobile / DB 零改动。
- worktree 裁定 A：复用 `xiaozhi-esp32-xiaozhi-service` 分支追加式编辑，两需求并行合并落盘。
- 方案裁定 X：解码器生命周期并发安全——离线提示任务有界等待旧任务退出 + `offline_decoder_` 收敛播报任务栈内 + 会话解码器 close-重建与 decode 同专用互斥。

## AC 覆盖矩阵

| AC | 内容 | 落地 | 验证 |
|---|---|---|---|
| AC-196 | 离线提示音本地播报 | `offline_prompt_asset.{h,cc}` + `StartOfflineHint`/`OfflineHintTask` 改造 | host gate 用例 + 构建期资产断言（容器/体积） |
| AC-197 | 10s 定时器与降级 | `offline_prompt_gate` + `ArmOfflineReturn()`（含资产读取失败 / 等待超时降级） | host ctest：超时常量 10000ms、失败仍装载 |
| AC-198 | 到点回钟表 | 既有状态机 `kXiaozhiIdleTimeout` 链路零改动 | 回归零变化 |
| AC-199 | 播报与 TTS 互斥 | `codec_owner_` CAS 门控零改动 | host ctest：互斥/抢占用例 |
| AC-200 | 既有语义零回归 | 协议 / C 轴 / 两档计时零改动 | 两板 build + 11/11 host 全绿 |
| AC-201 | ogg 资产（24kbps/16kHz/mono/60ms、≤8KB、尾部≤100ms、pre-skip） | `make_offline_prompt.py --mode ogg` + `main/assets/xiaozhi/network_unavailable.ogg` | 构建期断言 7458B/24875bps/40 帧/尾部 80ms；host 容器+零裸帧引用断言 |
| AC-202 | 解码器生命周期并发安全（零 `handle(0)`） | `opus_dec_lifecycle.h`（决策纯函数 + `SessionDecoderGuard`）、`StartOfflineHint` 等待门控、`xiaozhi_app.cc` 同锁 decode | host 6 用例（真线程并发审计）+ QEMU 交错脚本（环境 SKIPPED，见下） |

## 实测结果（2026-12-02）

- **构建期资产**：`python3 make_offline_prompt.py --src <edge-tts mp3> --mode ogg --out-ogg main/assets/xiaozhi/network_unavailable.ogg` → 7458 B ≤ 8192、24875 bps≈24k、40 帧 ×60ms、尾部静音 80ms（裁前 568ms）全部断言通过；`strings build_qemu_idf/assets.bin | grep network_unavailable.ogg` 命中，assets 分区烤入生效。
- **host 纯逻辑**：`cmake -S test/xiaozhi -B /tmp/xz_test && cmake --build /tmp/xz_test && ctest` → **11/11 PASS**（`xiaozhi_opus_dec_lifecycle` 6 例、`xiaozhi_offline_prompt_gate` 5 例含 AC-201 新增两例）。T98 先红已复现：纯逻辑头未建时编译失败。
- **固件两板**：moe（默认 BOARD）`idf.py build` EXIT=0；qemu（`XIAOZHI_BOARD=qemu idf.py -B build_qemu_idf build`）EXIT=0；flash_args 含 assets.bin @0x620000（qemu）。
- **QEMU e2e**：`test/boot/run_offline_prompt_e2e.sh`（REPL 5598，无端口冲突）→ `SKIPPED(env)` 退出码 77，不判 FAIL。过程发现并修复两个脚本环境 bug：① 默认 `-nic none` 不创建 openeth 设备致 `emac_opencores_init()` abort（已改 `-nic user` 无 hostfwd）；② wake 在主轴 Booting 阶段发出被忽略（已加 `主轴状态变化 Booting -> Clock` 锚点等待）。修复后 REPL/应用/主轴均就绪且 wake 已触发，但本环境设备未绑定（`ws_token` 空）走绑定/OTA 分支未进 `kCloudDown` 离线播报，行为锚点超时 → 按既有 SKIPPED(env) 口径记录，真机复现待人工执行。

## IP/IT 回填

- IP-29/IT-29：测试类回填 `test_offline_prompt_gate.cc`（AC-201 资产与零裸帧引用）+ `run_offline_prompt_e2e.sh`（环境 SKIPPED）。
- IP-30/IT-30：测试类回填 `test_opus_dec_lifecycle.cc`（6 例，AC-202①②③）+ `run_offline_prompt_e2e.sh` 重复唤起交错场景（断言④，环境 SKIPPED）。
- 矩阵缺口 0；断言⑤既有 AC-196~201 零回归由 11/11 host + 两板构建覆盖。

## 已知缺口与后续

- QEMU 运行级 AC-196/197/198/201/202 行为锚点未在本次环境实测通过（设备未绑定 → 离线分支未触发）；脚本已具备完整断言与真机复现路径，建议人工在已绑定设备/QEMU 镜像复跑一次。
- `main/music_playback/` 与 `main/sleep/` 各自持有独立解码器实例，同类并发加固未在本次范围（AC-202 仅覆盖会话解码器与离线播报解码器）。
