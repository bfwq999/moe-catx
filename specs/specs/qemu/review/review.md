# review.md — qemu 代码审核与验证留档（按需求 ID 分节）

> **测试追溯指针**：本留档中的 `UT-n`/`TP-n` 编号保留映射，对照见 `../specify/integration-test.md`「旧 TP/UT → 新落点映射」表；单元测试自 `../specify/spec.md` 各 AC 就地派生。

> ⑦ 代码审核与验证留档（过程审计、非现状五件套，交付不清除）。历史各轮验证结论归档于此；组件现状以 `specify/` 为准。命令判据见 `specify/quickstart.md`。迁移轮不重跑构建/不启 QEMU，历史结论照旧留档、不虚构。

## 首轮：运行环境单一事实源 + REPL 骨架（REQ-1~8，2026-09-22）
- **AI 初审**：`idf.py build` 退出 0；REPL（UART1，AI 侧 5595/5596）连入出现 `qemu> ` 提示符，`help` 列诊断/语义命令；`version`/`heap`/`tasks` 有实质输出、`wake` 投语义事件被消费（round1 运行 PASS）；`restart` 最后做。
- **归属/开关**：`qemu_console_repl.{h,cc}` 落板级、板级无 `main/` 反向依赖；`Kconfig` `BOARD_QEMU_CONSOLE_REPL`(默认 y) + 条件编译 + 未启用空实现；`CMakeLists` 纳入源与 `console`/`esp_driver_uart`/`esp_hw_support`/`esp_app_format`。
- **同源判定**：老工程 `xiaozhi-esp32-embedded/specs/qemu` 经核对属老工程（非误写），保留、不复制其知识库（偏差①）。
- **偏差**：D-1 GPIO 交叉不迁、D-2 trampoline 注入不改框架 `Board`。

## say 中文支持轮（REQ-9，2026-09-26）VERIFY **PARTIAL**
- **实现**：`say <文本>` 支持 UTF-8 中文；初版误写 `CmdSay` 于应用端→回退为板级自持产 `kUserText`（D-6，**该架构后被迁移核实反转**）；`ReplWrite` 直写 UART1。
- **修复链**：D-7（esp_console `split_argv` isspace 吞中文）→ 真因 D-9（linenoise `sanitize()` isprint 过滤 UTF-8）→ 自写 `ReadLine()` 逐字节原样入行 + 空文本回显 usage。
- **BLOCKED**：round3 修复后 BUILD PASS，运行绿 BLOCKED——AI 侧 QEMU 连续 4 次 signal 11 / guest 卡 "Loaded app from partition"（WSL 宿主劣化，非固件）。不判 FAIL、不伪造 PASS。转待补跑（tasks V2 / UT-6）。

## 20261020_qemu 结构迁移 + 实现对齐（2026-10-20）
- **AI 初审**：
  - 五件套齐套（plan/unittest.md/checklists + plan 五份 + tasks + review + .loop-state.json + artifacts 脚本）；REQ-1~9 全量映射 F-1~F-7，AC-1~7 原号零变更，新增 AC-8~10，TP 原号语义保留 + 新增 TP-7~10。
  - 对齐核实（代码为事实源）：
    1. **业务命令归属反转**——`say`/`human` 现为应用注册 `ReplExtension`（`main/xiaozhi/xiaozhi_repl.cc`、`main/digital_human/digital_human_repl.cc`），`RegisterReplExtension` 挂载、`HandleRawLine` 整行 UTF-8 直调 `App::SendUserText`/`HandleHumanCommand`；`main → board_qemu`（仅 qemu 板链接，工程根 CMake `MAIN_BOARD_DEP`/`XIAOZHI_BOARD_QEMU_REPL`）⇒ 偏差⑩/⑪，F-5/F-7 按现状重述、AC-5 不变量收敛为「板级不反向依赖 main」、AC-9 补录扩展通道。
    2. **参数基线漂移**——`-m 16M`/octal 16MB PSRAM/`w25q80 0x1000000`（run 脚本）/双 serial；`.vscode` 现 `0x2000000`(32MB)+单 serial ⇒ 与 run 不一致（偏差⑧），新增 AC-10（`check_qemu_params.sh`）。
    3. **语义命令补 `abort→kUserAbort`**（`qemu_board.cc::ConsoleCommandToEvent`，REQ-22）⇒ AC-8（偏差⑨：Kconfig help 未更新）。
  - 交叉一致性核对：`CONFIG_OTA_URL=10.0.2.2:8003` 与 `specs/specs/ota/` 一致；QEMU 音频 codec MMIO `0x6000F000` 系统声音、boot L2 十二项断言 PARTIAL 归 `specs/specs/xiaozhi-service/`（AC-27/AC-44）；QEMU 空 `StartConfigAp/StopConfigAp`（`qemu_network.cc` 仅打印返 ESP_OK）+ `ScanWifiAps` 固定列表归 `specs/specs/wifi-provisioning/`——均与现码一致，无冲突需上报。
  - 旧状态文件矛盾（三 md 头 `implementing` vs `.loop-state.json` `review`）：统一 implementing，判据口径记 spec 验证状态汇总表（DEC-5）。
- **静态复跑**：quickstart §3 归属/开关/abort/ReplExtension/ReadLine grep 判据、§4 参数一致性（含 .vscode↔run 差异登记）符合现码；**迁移轮不跑构建、不启 QEMU、不重跑 verify 脚本**（其路径仍锚旧布局，重锚列 V1）。
- **遗留（转 tasks 未闭环节）**：V1 脚本重锚、V2 say 运行复验、V3 文档收口、V4 参数三方对齐、V5 遗留符号清理。
- **人工终审**：待用户复核本迁移（结构变更 + 口径对齐；除「业务命令归属反转 / 参数基线对齐」两处现状修正外，需求语义无变更，AC-1~7 原号全保留）。

## 20261025 皮肤复现临时尺寸 + 镜像脚本参数化（2026-10-25，诊断轮）

- **临时改动（待还原）**：`components/board_qemu/include/config.h` `BOARD_DISPLAY_WIDTH/HEIGHT` 466→360——为 clock-theme 花屏排查复现 moe 同几何的裁剪渲染路径。**排查结论后还原 466 并重建 `build_ai_qemu`**。
- **常驻工具项（向后兼容，保留）**：`gen_qemu_flash.sh` 支持 `BUILD` 环境变量指定构建目录（缺省仍 `build/`），供 AI 验证用独立目录（本次 `build_ai_qemu`），不覆盖用户构建产物。
- **验证方式留痕**：无桌面环境下以 `-display vnc=127.0.0.1:2`（非占用 IDE 的 5901）+ RFB 脚本抓屏 PNG 判读，配网经 5597 REPL `skip` 跳过——与 IDE「启动 QEMU」入口（5901）并行不冲突。

## 20261028_specs-rewrite 迁移快照

> 结构重写留档：内容零丢失核验 + 旧→新映射。

- 旧→新映射：
  - `spec/spec.md` → `specify/spec.md`（正文原样；status: implementing 保留；路径引用改写）。
  - `spec/checklists.md` + `plan/checklist.md` → `specify/checklists.md`（合并为「门禁一句话 + 已闭环 DEC/核查留痕」，无待答项）。
  - `plan/plan.md` → `specify/design.md`（原文迁入，宪法门禁结论行保留）。
  - `plan/data-model.md` → `specify/data-model.md`（原样迁入）。
  - `plan/quickstart.md` → `specify/quickstart.md`（原样迁入，命令一字未改）。
  - `plan/unittest.md` → `specify/integration-test.md`（按 IP/IT 改写：IP-1 应用 REPL 扩展通道 / IP-2 参数基线↔sdkconfig / IP-3 语义命令→framework 事件广播；TP-1~TP-10、UT-1~UT-10 编号全保留，映射表见该文件末尾；UT 用例清单不复制，跨单元断言要点已吸收进各 IP 小节；旧「承接版待细化」字段按新规范由「从 AC 派生」机制取代）。
  - `plan/embedded2-api.md` → `specify/xiaozhi-esp32-embedded2-api.md`（改名迁入，偏差①~⑪全保留）。
  - `artifacts/verify_qemu_spec.py`：原样保留不动（内置路径仍锚旧布局，重锚仍列 V1）。
- 核验结论：旧 spec/plan 每个文件均有落点；F-1~F-7 / AC-1~10 / TP-1~10 / UT-1~10 / 偏差①~⑪ / ISSUE-1~9 / DEC-1~5 编号未变；路径改写 54 处（含跨组件 ota/xiaozhi-service/wifi-provisioning/digital-human 共 15 处改指对方 specify/；checklists.md 合并稿与 integration-test.md 改写稿按新路径落盘不计入）；五项自检通过；.loop-state.json 可解析且 status 与 spec.md 头部同值（implementing）。
- 遗留：旧 `spec/`+`plan/` 目录未删（本轮约束：删除留给主控）；V1 verify 脚本重锚仍未做（本轮不改脚本）；V2~V5 沿用 tasks 未闭环节。

## 20261116_qemu-afe QEMU 板 AFE（2026-11-16 ③ IMPLEMENT 交付证据快照 · 任务→AC→证据）

> 交付归档前置快照（tasks 本需求分节清除前的任务→AC→证据映射，供 ④ 代码审核在合并后主干复核）。

- **T1 QEMU 侧参考通道** ↔ AC-12（QEMU 侧）：自持纯逻辑模块 `hw/xtensa/esp32s3_qemu_audio_ref.{h,c}`（容量 `ESP_AUDIO_REF_RING_BYTES=(1<<15)`、满逐出最旧、奇字节样本对齐、`[mic LE16][ref LE16]` 帧布局）+ 设备接线（CTRL 掩码 `QEMU_AUDIO_CTRL_RW_MASK=0xB`、ref_en 翻转清 rec ring 与 ref 历史、reset 位连带清、`fifo_drain_thread`/pa 回调双旁路点互斥、`qemu_audio_in_cb` ref_en 分支交织写 rec）。证据：`ninja -C /home/leiyf/esp/qemu/build qemu-system-xtensa` EXIT=0；`meson test esp32s3-audio-ref` 6/6 绿（字布局/FIFO 顺序/补零/逐出最旧/奇字节/复位）。
- **T2 固件 codec 探测与交织** ↔ AC-12（固件侧）/AC-14：`QemuCodecDevice::EnsureDetected`（`std::call_once`：签名 + CTRL b3 写后读回协商）+ `input_reference()/input_channels()` 覆写（能力=设备属性常开语义）+ `StartInput` 幂等置位 / `StopInput` 只清 rec_en（流格式恒定）。证据：静态 grep `EnsureDetected/ref_capable_` 命中；L1-QEMU UT AC_12 两用例 PASS。
- **T3 AFE 装配扩板与运行时适配** ↔ AC-12（装配）/AC-14：`main/CMakeLists.txt` 两处 regex 扩 `qemu`（`MAIN_AFE_SRCS`/`XIAOZHI_AEC_CAPABLE` + 注释更新）；`xiaozhi_app.cc` AudioInputTask 通道数编译期常量→运行时 `codec_->input_channels()`（chunk 预分配 2×）+ barge-in 参考资格门 `codec_->input_reference() && ShouldTriggerBargeIn(...)`；`qemu_wake.cc` 核对为零改动（降级不读音频，F-9-CHA-01 ⑥）。证据：`idf.py build` EXIT=0；`nm build/embedded2.elf | grep CreateBoard` 工厂唯一；host `test/xiaozhi`（barge_in/aec_uplink_gate 回归）绿。
- **T4 测试落地** ↔ AC-12/AC-15：`test_codec.cc` 新增 `AC_12_codec_reference_negotiated_interleaved` / `AC_12_codec_reference_capability_persists`（patched 断交织协商、非 patched 分支断退化 false/1，无 Ignored）；QEMU 仓 `tests/unit/esp32s3-audio-ref.c` L5 单测。证据：L1-QEMU UT 14 Tests 0 Failures 0 Ignored（AC_11 三用例复跑含）；meson 6/6。
- **T5 构建与回归闸** ↔ AC-12/14/15（构建面）：固件 build EXIT=0；host 全量 21/22 模块绿（唯一失败 `clock_pack_roundtrip` = 既有环境缺口：`/home/leiyf/esp/xiaozhi-esp32-scripts` 工作区不存在 `ModuleNotFoundError: build_clock_theme`，与本需求零交集）；L2 `run_boot_test.sh` PASS（5597 被残留实例占用 → 按端口纪律改 `REPL_PORT=5598`）。
- **T6 IT-4 运行级** ↔ AC-13/AC-14：boot 冒烟（AI 侧 5598 段）协商日志 `qemu-codec: QEMU 音频设备就绪 @0x6000F000 (16kHz/16bit/mono+AEC参考(交织))` + `afe.engine: AFE 就绪：format=MR 通道=2 参考=1` + `AFE Pipeline: |AEC(FD_LOW_COST, NLP_VERY_AGGRESSIVE)| -> |VAD(WebRTC)|`（探测正例/装配链实证 PASS）；AC-13 ①~③ 音频场景（宿主声卡回放/采集注入 + 可达服务端）与 ④ 旧 QEMU 二进制对照物不可得 → **SKIPPED(env) 留证**，不判 FAIL、不伪造 PASS。
- **实现细化回写**：F-9-CHA-01（design §5/§7 + api §1）：探测点 Init 惰性 call_once + StartInput 幂等；StopInput 保留 ref_en；AudioInputTask 运行时通道；barge-in 参考资格门；ref 容量定值；旁路双点互斥；qemu_wake 零改动结论。

## 20261117_qemu-wake QEMU 板本地唤醒 + MultiNet 称呼命令词（2026-11-18 ③ IMPLEMENT 交付证据快照 · 任务→AC→证据）

> 交付归档前置快照（tasks 本需求分节清除前的任务→AC→证据映射，供 ④ 代码审核在合并后主干复核）。

- **T8 统一模型根资产** ↔ AC-23：`main/assets/wake_word/` 目录树（`wn9l_nihaoxiaozhi_tts3/{_MODEL_INFO_,wn9_data,wn9_index}` + `mn6_cn/{_MODEL_INFO_,mn6_data,mn6_index,vocab}` + `fst/commands_cn.txt`，md5 与 esp-sr 2.4.7 原始模型逐文件一致；替代打包二进制形态——F-CHA-05 三轮 UT 实证收敛）。证据：`ls` 目录树在库；md5 对账（wn9_data a9daaf133f / wn9_index e2a1e2c856 / _MODEL_INFO_ 7ef04f5b5e）；三板 assets 容量核算（qemu 余 3.84 / moe、ws 余 1.96 MiB）。
- **T9 降混纯函数 + host 单测** ↔ AC-17：`wake_downmix.h::DecodeMicCh0`（先红后绿）。证据：`test/run_all_host_tests.sh qemu_wake` 4 用例全绿（交织 ch0/边界/奇帧截断/空输入）。
- **T10 L1-QEMU UT 用例先行** ↔ AC-16/AC-21：`components/board_qemu/test/test_wake.cc`（红基线=stub 缺 getter 编译红）。证据：`/tmp/wake_ut_build.log` 编译红记录。
- **T11 qemu_wake 真检测实现** ↔ AC-16~22 代码面：`QemuWakeDevice` 双检测器同采集链（mono 直取/DecodeMicCh0 交织降混）、独立降级、`SetWakeCommand` override、命中 `EmitWakeWord(词值/bot_name)`、`framework::task::Launch`（qemu_wake 8192/优先级5/kInternalFirst——L2 实证 4KB 栈被 wakenet detect 打穿后对齐 moe 口径）。证据：`idf.py build` EXIT=0；`CreateBoard` 唯一。
- **T12 静态断言组 + IT 回填** ↔ IT-5/IT-6：`quickstart.md` §10 grep 组全命中（含 AC-20 `main/` 唤醒链路代码零 diff 实测空）；integration-test IT-5/IT-6 测试类回填。
- **T13 构建与回归闸** ↔ AC-20/AC-23：三板逐板 fullclean 重建 **EXIT=0** 且 flash_args 各归其位（moe/ws assets@0x800000、qemu assets@0x620000——修复 XIAOZHI_BOARD 切换不重配的混态）；`gen_qemu_flash.sh` 几何校验 **PASS**（0x620000+0x9E0000=0x1000000 恰 16MB——既有缺陷随正确 offset 自然解除，role-prompt #7 关闭）；host 全量 23/24（唯一失败 `clock_pack_roundtrip`=既有环境缺口零交集）；L1-QEMU UT **18/18 绿**；**L2 PASS**（12 断言 + REPL 冒烟 + 静态断言）；L3 两项=既有偏差⑧（.vscode 未对齐，2026-10-20 登记）；L4 三处=既有 afe/pmu 代码（`afe_audio_engine.cc:81/134`、`waveshare_pmu.cc:135`，与本需求零交集——qemu_wake 自身经 Launch 且检查返回值）。
- **T14 运行级留证** ↔ AC-16/21（锚点实证）/AC-18/22（升级条件）：UT 锚点「本地语音唤醒已就绪（模型路径 /assets/wake_word）」+「称呼命令词已装载: xiao qi」+「MultiNet(mn6_cn), freq: 16000」；16M 真基线探针：16MB PSRAM 识别 + mn6 真加载 + codec 就绪 + **零复位**；AC-18/22 detect 计算步运行级 = **BLOCKED(sim)**（esp-sr 2.4.7 wakenet9l detect 的 dl_tie728 SIMD 在 fork qemu 确定性 IllegalInstruction，同 PC 0x420b2e82；栈 8192 无变化排除溢出、ee.* 1466 条排除 ISA 全缺）——`StartDetection` 按仿真边界关断 detect 计算步（F-CHA-06），真机板不受影响；升级条件=真机验收轮 / qemu 底座补齐 esp-sr 指令仿真（I-8.5 跨仓回流）。
- **实现细化回写**：F-CHA-05（资产形态 v3 统一模型根 + `CONFIG_MODEL_IN_SDCARD=y`）、F-CHA-06（detect 仿真边界关断 + mn6 PSRAM 余量自适应门三板统一）；发现清单：缺口四分类 missing 0 / partial 0 / contradicts 0 / unrequested 0；**waived 2**（AC-18/AC-22 运行级 detect——升级条件已就地标注）。
- **既有问题登记（零交集，留 ④/后续）**：L3 偏差⑧（IDE 侧 qemuExtraArgs 未对齐）；L4 三处既有 xTaskCreate/vTaskDelete（afe/pmu 代码）；host `clock_pack_roundtrip` 既有缺口。

