# QEMU 音频 codec 输入输出能力单元测试 完成报告（20261030_qemu_audio）

> 本文件为 `20261030_qemu_audio` 的完成报告（需求原文见 `requirement.md`）。VERIFY 判定明细见 `specs/specs/qemu/specify/spec.md` AC-11 验证状态段。已闭环分节追加不覆盖。

## 20261030_qemu_audio 声音输入输出单元测试

#### [specify→implement→converge] 2026-10-30（VERIFY：host 纯逻辑测试全绿；L1-QEMU UT 编译通过）

- **实现**：
  - 抽纯函数 `ClampPcm`/`VolumeToScale` 至 `components/board_qemu/include/codec_pcm.h`（零依赖、可 host 测）；`qemu_codec.cc` 的 `Write` 内联限幅改调 `ClampPcm`、`ApplyVolume` 改调 `VolumeToScale`（行为保持重构，未改运行语义）。
  - host 纯逻辑测试 `test/codec/test_codec_pcm.cc`（CTest，PC gcc + Unity）：精确锁死限幅/缩放边界（32767→32767、-32769→-32768、50% 音量 32767→16383）。
  - L1-QEMU 组件级 UT `components/board_qemu/test/test_codec.cc`（Unity，fork QEMU）：验证 REC/PLAY 设备能力 + 不阻塞 + 不连服务（patched QEMU 下 `StartInput`/`Read`/`Write` 通；非 patched 下降级静音返回 0），复用 `test_display_flush.cc` 单一 `app_main` 入口（避免同一 UT 可执行内 `setUp`/`tearDown` 重复定义）。
  - 注册：`test/codec/CMakeLists.txt` 加 `test_codec_pcm` 可执行 + `add_test`；`components/board_qemu/test/CMakeLists.txt` 的 `SRCS` 加 `test_codec.cc`；`test_display_flush.cc` 的 `app_main` 加 `board_qemu_run_codec_tests()` 转发并补函数声明。
- **验证**：
  - host 纯逻辑测试：`cmake -S test/codec -B /tmp/codec_test && ctest` 全绿——`codec_pcm` Passed、`deliver_pcm` Passed（EXIT=0），已机器核验。
  - L1-QEMU UT：`idf.py -DBUILD_TESTS=1 -B build_ut build` 编译链接通过（EXIT=0）；运行级 REC/PLAY 行为依赖空闲 patched QEMU 实例复测，环境（WSL QEMU 劣化历史）不满足记 `SKIPPED(env)`，不伪造 PASS。
  - AC-11 各判据均已落地守护（测试方法名带 `AC_11_` 标记，`grep 'AC_11'` / 注释含 `AC-11` 可定位，满足 AGENTS「测试名带 AC 号」与 converge 的 AC 号对账）：
    - REC 读到 >0 / 空时返回 0 不阻塞 → `AC_11_codec_rec_play_nonblocking_no_service`（patched 下 `got>=0`；非 patched 下 `Read==0`）。
    - PLAY 写入 / 满时返回已写数不阻塞 → 同上用例（patched 下 `put>=0`；非 patched 下 `Write==0`）。
    - Write 超幅截断 int16 → `AC_11_clamp_pcm_range` / `AC_11_clamp_pcm_passthrough`（经 `ClampPcm`）。
    - ApplyVolume 缩放 → `AC_11_volume_to_scale`（经 `VolumeToScale`）。
    - 不连服务 → `AC_11_codec_init_nonblocking_no_service` + `AC_11_codec_rec_play_nonblocking_no_service`（仅构造 `QemuCodecDevice` 操作 FIFO，不碰 `framework::App`/WebSocket）。
- **AC 覆盖表（SPEC 各轮）**：

  | AC | 判据 | 测试方法（grep 'AC_11' 可定位） | 验证状态 |
  | --- | --- | --- | --- |
  | AC-11① | REC 读到 >0 / 空时返回 0 不阻塞 | `AC_11_codec_rec_play_nonblocking_no_service`（L1-QEMU UT） | patched 下 `got>=0`（运行级 SKIPPED(env)）；非 patched 下 `Read==0` 静态断言可编译 |
  | AC-11② | PLAY 写入 / 满时返回已写数不阻塞 | 同上用例 | patched 下 `put>=0`（运行级 SKIPPED(env)）；非 patched 下 `Write==0` |
  | AC-11③ | Write 超幅截断 int16 | `AC_11_clamp_pcm_range` / `AC_11_clamp_pcm_passthrough`（host） | 机器核验全绿 |
  | AC-11④ | ApplyVolume 缩放(0-100)→[0,1] | `AC_11_volume_to_scale`（host） | 机器核验全绿 |
  | AC-11⑤ | 不连服务 / 不阻塞 | `AC_11_codec_init_nonblocking_no_service` + `AC_11_codec_rec_play_nonblocking_no_service` | 代码审查（UT 不构造会话/WebSocket）+ 编译通过 |

- **边界纪律**：仅改 `specs/specs/qemu/specify/`（spec.md F-8/AC-11 + api.md §1 + tasks T8 + checklists DEC-6）+ 补本台账 + 固件 `components/board_qemu/`（codec_pcm.h / qemu_codec.cc / test/）；未动 xiaozhi-service 会话闭环。
- **遗留**：L1-QEMU UT 运行级 REC/PLAY 实跑依赖空闲 patched QEMU 实例（AI 侧 5590–5599，禁 5555/5557），环境不满足记 `SKIPPED(env)`，转人工/后续复测。

## 20261030_qemu_audio 增量·连续录音播放（2026-10-30）

#### [implement→converge] 2026-10-30（VERIFY：L1-QEMU UT 编译链接通过）

- **实现**：`components/board_qemu/test/test_codec.cc` 新增 `AC_11_codec_continuous_record_playback` 用例（循环 200 轮 `Read`/200 轮 `Write` 不阻塞、PLAY FIFO 满时 `put<请求数` 部分写、非 patched 静音恒 0），注册到 `board_qemu_run_codec_tests` 入口。
- **验证**：`idf.py -DBUILD_TESTS=1 -B build_ut build` 编译链接通过（EXIT=0，日志 `/tmp/ut_build3.log`）；运行级连续 REC/PLAY 行为待空闲 patched QEMU 复测（SKIPPED(env)）。
- **SPEC 回流**：spec.md AC-11 加「连续录音及播放（稳定性）」判据 + 状态/变更记录更新（同源增量回原需求份，未新建组件/需求）。
- **AC 覆盖表增量**：

  | AC | 判据 | 测试方法（grep 'AC_11' 可定位） | 验证状态 |
  | --- | --- | --- | --- |
  | AC-11⑥ | 连续录音：循环 Read 每轮 `got>=0` 不阻塞、可累计样本 | `AC_11_codec_continuous_record_playback` | patched 下编译通过、运行级 SKIPPED(env)；非 patched 静态断言可编译 |
  | AC-11⑥ | 连续播放：循环 Write 每轮 `put>=0`、FIFO 满时 `put<请求数` 不阻塞 | 同上 | 同上 |
