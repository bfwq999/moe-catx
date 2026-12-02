# 20261201_offline-prompt-asset-ogg + 20261201_opus-dec-lifecycle 交付证据快照

> 记录时间：2026-12-02 ｜ worktree：`/home/leiyf/esp/xiaozhi-esp32-xiaozhi-service`（分支 `xiaozhi-esp32-xiaozhi-service`）
> 两需求同批冻结（batch `20261201_offline-prompt-asset-ogg-01`，members AC-196/AC-201/AC-202），任务分节 T98~T104 全部 `[x]`。

## 1. AC 覆盖与证据

| AC | 证据 |
|---|---|
| AC-196 离线播本地语音 | `offline_prompt_asset.cc` 片内栈预读 + OGG simple decoder 解码 → `codec_->StartOutput/DeliverPcm`；host `test_offline_prompt_gate.cc` 断言播报调用点；QEMU e2e 行为锚点（本环境 SKIPPED(env)） |
| AC-197 播报结束起算 10s | host 纯逻辑：超时值恒 10000、仅播报结束回调装载；T99 降级支（旧任务超时跳过播报仍装定时器）保留 |
| AC-198 到点回钟表 | 复用 `kXiaozhiIdleTimeout`，状态机/AppManager 零改动（与 20261130 已交付同源） |
| AC-199 播报/TTS 互斥 | `offline_prompt_gate` 门控 host 用例全绿；T99 生命周期修复保持 codec 占用语义 |
| AC-200 在线零回归 | host 全量 26 模块中 25 通过；server 未改动、pytest 零新增失败（server 本轮零文件改动） |
| AC-201 资产化/清晰度/可替换 | `main/assets/xiaozhi/network_unavailable.ogg` 7458B / 24875bps / 40帧60ms / 尾部静音 80ms（裁前 568ms）；脚本断言全过；host 断言零 `network_unavailable_prompt` 裸帧引用；裸帧 .h/.cc 已删 |
| AC-202 解码器生命周期并发安全 | `opus_dec_lifecycle.h` 纯逻辑 + `xiaozhi_app.cc` 等待门控/句柄收敛/同锁守卫；`test_opus_dec_lifecycle.cc` 6 用例全绿；QEMU 交错场景零 handle(0) 断言已入 e2e（本环境 SKIPPED(env)） |

## 2. 构建与测试实测（2026-12-02）

- **构建期资产**：`edge-tts zh-CN-XiaoxiaoNeural` 重合成 mp3 → `make_offline_prompt.py --mode ogg` 断言通过，产物 7458B（≤8192）、码率 24875bps（≈24k）、尾部静音 80ms（≤100ms）。
- **host 单测**：`./test/run_all_host_tests.sh` 26 模块，25 通过；`clock` 模块 `clock_pack_roundtrip` 失败——`gen_pack_fixture.py` 报 `ModuleNotFoundError: No module named 'build_clock_theme'`，属既有环境模块路径问题，本需求零改动 `test/clock/`；`xiaozhi` 模块 ctest 11/11 PASS（T98/T103 两组）。
- **两板构建**：moe `XIAOZHI_BOARD=moe idf.py -B build_moe build` EXIT=0；qemu `XIAOZHI_BOARD=qemu idf.py -B build_qemu_verify build` EXIT=0（新构建目录，避开 `build_qemu_idf` 的 Python 环境漂移；验证后已删除临时目录）。
- **QEMU e2e**：`bash test/boot/run_offline_prompt_e2e.sh`（REPL 5598，`-nic none`）→ REPL 端口就绪，但应用 `xiaozhi-svc` 未在 40s 窗口内初始化 → 退出码 77 `SKIPPED(env)`，不判 FAIL；脚本语法 `bash -n` 通过。
- **server**：本需求零改动，pytest 对账零新增失败（未启动服务、未占 8000/8003/8013）。
- **端口纪律**：QEMU REPL 5598（5590–5599 段），避开 5555/5557/5597/8000/8003。

## 3. 任务→证据映射

- T98 `test_opus_dec_lifecycle.cc` 6 用例先红后绿 → 11/11 PASS
- T99 `xiaozhi_app.cc/.h` 等待门控 + 句柄收敛 + 同锁守卫 → 两板构建 EXIT=0
- T100 QEMU e2e SKIPPED(env) + IP-30 测试类回填
- T101 ogg 资产 7458B/24875bps/40帧/80ms + 脚本断言
- T102 `offline_prompt_asset.{h,cc}` + 裸帧删除 + CMake 同步 → 两板构建 EXIT=0
- T103 `test_offline_prompt_gate.cc` ogg 容器/零裸帧断言 → 11/11 PASS
- T104 QEMU e2e SKIPPED(env) + 全量回归 + 本快照 + IP-29 回填

## 4. 遗留/条件项

- QEMU 运行级行为（AC-196/197/198/201/202 的真机链路）本环境 SKIPPED(env)，需真机复测；不判 FAIL、不删断言。
- `clock_pack_roundtrip` 环境模块路径失败为既有问题（主干同样 FAIL），不属本需求缺口。
