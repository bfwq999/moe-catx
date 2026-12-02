# 完成报告：20261101_dh-175c-display 175C 真机「唤醒后不显示小智数字人」显示通路修复

> 需求原文见同目录 `requirement.md`；组件现状见 `specs/specs/digital-human/specify/`
> （spec.md / design.md §19 增量节）、`specs/specs/board-waveshare-amoled-175c/specify/spec.md`。

## 第 1 轮 · 2026-11-01（implement + 验证）

- **落盘清单**：
  - `specs/changes/20261101_dh-175c-display/requirement.md`（REQ-1~5、AC-1~5）
  - `specs/changes/20261101_dh-175c-display/20261101_dh-175c-display_report.md`（本文件）
  - `specs/changes/changes.md`（索引行）
  - `specs/specs/digital-human/specify/design.md`、`specs/specs/digital-human/specify/spec.md`、
    `specs/specs/board-waveshare-amoled-175c/specify/spec.md`：**本轮未同步**（见「偏差与遗留」）

- **代码落点**（子工程 `xiaozhi-esp32-embedded2`）：
  - `components/board_waveshare_amoled_175c/waveshare_display.cc`：
    ① 新增 `SendRegion(x0,y0,x1,y1)`（开区间子区域送显：整帧 cache 回写 + 按 `tx_rows_` 分块
       `draw_bitmap`，源按矩形列区间取、仍做 `__builtin_bswap16` 大端上线）；
    ② `Refresh()` 改为 `SendRegion(0,0,width_,height_)`，**新增 `FlushFrameRect()` 覆写**
       （REQ-1：不再退化为整屏）；
    ③ 新增 `LockFrame()/UnlockFrame()`（递归互斥，`Init()` 里 `xSemaphoreCreateRecursiveMutex`），
       `Clear()` / `BlitStrip()` / `BlitText()` / `SendRegion()` 全部纳入（REQ-2）；
    ④ 覆写 `PushInFlight()`（占用期间返回 true，供渲染方避让）。
  - `components/board_waveshare_amoled_175c/include/waveshare_devices.h`：新增
    `FlushFrameRect` / `PushInFlight` 覆写声明与 `send_mutex_` / `send_locked_` 成员。
  - `components/board_waveshare_amoled_175c/`（175C 板）与**`components/board_moe/`（对称补齐）**：
    - `components/board_moe/moe_display.cc` + `include/moe_devices.h`：
      **更正先前判断**——moe **早已实现**真局部送显（`FlushFrameRect` → `PushRegion`，REQ-27 已闭环），
      不存在 175C 那种「整帧退化」；但 moe 同样走 `esp_lcd_new_panel_io_spi`（**事务池无锁**），
      且**缺**帧缓冲互斥与 `PushInFlight` ⇒ 与 175C 第二因同构。故对称补齐：
      ① 新增 `LockFrame()/UnlockFrame()`（递归互斥，`Init()` 里创建），
         `Clear()` / `BlitText()` / `BlitStrip()`（写）与 `PushRegion()`（读+送显）全部纳入；
         `PushRegion()` 有中途 `return` 的错误分支 ⇒ 用 **RAII 守卫**（`FrameLock`）防漏解锁；
      ② 覆写 `PushInFlight()`（占用期间返回 true）。
  - `main/digital_human/digital_human.cc`：
    ① `PresentFrame()`：首帧（`need_clear_`）走 **`FlushFrame()` 整帧一次**（边框一并换成新底色），
       其余帧走 `FlushFrameRect()` **仅推脏区**（REQ-3①）；`clip_buf_` 缺失导致退化为整舞台时
       同样改走整帧，避免边框残留上一位主人的画面；
    ② 渲染循环检查 `rig_render_clip` 返回值：`< 0` 判失败并打 ERROR（失败/恢复各一条，
       不刷屏），修复「静默跳过送显」（REQ-4）。
  - `main/digital_human/rig/rig_render.c` + `rig/rig_render.h`：两个早退分支改为
    **返回负值 + `out_dirty` 显式置零**；头文件补「负值 = 失败」契约（REQ-4）。
  - `main/app/app_manager.cc`：`OnStateChange` 进入新应用时改为
    **先 `Pause` 旧前台 → 赋 `previous_`/`current_` → 再 `next->Start()`**（REQ-3②）。
  - `main/clock/clock_app.cc`：`kTaskJoinWaitMs` 200 → **1000ms**（REQ-3③）。
  - 测试（新增）：`test/digital_human/test_dh_render_early_fail.cc`
    （缺陷驱动回归锁：① 入参非法三类 ⇒ 负值 + 脏区清零；② `acc` 分配失败（注入失败分配器）
    ⇒ 负值 + 脏区清零；③ 正常路径 ⇒ 返回值 ≥ 0 且脏区非零，保证断言有区分力）；
    `test/digital_human/CMakeLists.txt` 登记该用例并加入 `DH_TEST_NEEDS_RIG`。

- **验证证据**：
  - host 主闸：`ctest` **29/29 PASS**（数字人模块；新增 `test_dh_render_early_fail` 在列，
    既有 28 例无回归 —— 其中 `test_rig_render_incremental_preview` /
    `test_digital_human_render_consistency` 仍与预览 golden 一致 ⇒ **渲染输出像素未变**）。
  - 全量 host：`./test/run_all_host_tests.sh` → 11 个模块中 **10 个全绿**；
    `clock` 模块的 `clock_pack_roundtrip` 失败，失败点在**python 生产者脚本**
    （`ModuleNotFoundError: No module named 'build_clock_theme'`，`test/clock/gen_pack_fixture.py`），
    与本轮 C++ 改动**无关联**（本轮未触碰 `test/clock` 与任何 python 脚本），
    属既有环境/路径问题，如实登记为既有失败。
  - 构建：`XIAOZHI_BOARD=waveshare_amoled_175c idf.py build` **PASS**
    （`[1559/1578] Building CXX object esp-idf/board_waveshare_amoled_175c/.../waveshare_display.cc.obj`，
    无 error；`embedded2.bin` 生成成功，app 分区余量 49%）。
  - 另一板编译面：`idf.py build`（默认板 moe）**PASS**（0 error）—— moe 板本轮也改了
    显示并发保护（见落盘清单），编译面已覆盖。
  - **未跑 QEMU 集成测试**：目标环境是 175C **真机**，QEMU 虚拟板不作为本轮验收依据
    （按用户要求「真机环境中不使用 QEMU 测试」）；QEMU 侧仅做编译面确认（`XIAOZHI_BOARD=qemu
    idf.py build` PASS），不作为行为验收。
  - 目标端复核：**未执行**（本环境无 175C 真机）——不伪造 PASS。

- **真机复跑步骤与判据（交用户侧）**：
  1. 烧录 `175C` 固件后开机 → 停留钟表界面 → 喊「你好小智」。
  2. 判据 A（**行为判据**）：日志出现 `[dhuman] render loop: 首帧已提交（接管渲染开始）`，
     且其后每 5s 出现 `[dhuman] 渲染统计: ≈xx fps（送显 N 帧，均脏区 ≈…px²…）`。
  3. 判据 B：屏幕上出现小智数字人（本次唤醒因网络不可达走离线分支，画面为 `crying`/WRONGED 小猫）。
  4. 判据 C（负向）：**不再**出现 `dhuman: Unload：渲染任务未确认空闲`，
     也**不再**出现 `clock_app: 渲染任务未及时退出，本轮保留大块资源`。
  5. 判据 D（旁证）：`cache writeback ok` 之后若数字人增量帧生效，QSPI 实际传输量应显著
     小于整屏 434KB（可用逻辑分析仪/总线计数观察）。
  6. 若判据 A 仍缺：看是否出现新增的 `dhuman: 合成失败（rig_render_clip=-1）`
     —— 若出现，则问题落在 `acc` 连续块（PSRAM 余量），下一步走素材分辨率瘦身（pack 侧）。

- **偏差与遗留**：
  - **真机运行级 SKIPPED（环境不可达）**：AC-3/AC-4 待用户烧录复核。
  - **moe 板对称补齐已落地**（不再是「另立项」）：moe 早就有真局部送显，缺的是并发保护与
    `PushInFlight`，本轮一并补上；两块板现在**同款纪律**（帧缓冲读写互斥 + 送显在途可见）。
    遗留：moe 真机上的**行为**复核（并发不再卡死、画面不撕裂）仍需烧录实测。
  - **cache 回写仍整帧**：行宽 466×2=932B 非 32 字节对齐，子矩形无法按行对齐回写，
    故每帧仍整帧 `esp_cache_msync`（纯内存操作，代价远小于 SPI 传输）。
  - **spec 五件套未同步**：`specs/specs/digital-human/specify/{spec,design}.md` 与
    `specs/specs/board-waveshare-amoled-175c/specify/spec.md` 本轮未补写对应条款
    （F 项 / AC 编号 / design §19 增补），待 converge 阶段一并补齐，避免与本报告口径漂移。
  - **未改产品口径**：离线分支仍是「`crying` 小猫 + 30s 后交还」，与本次显示通路修复无关。

- **VERIFY 判定**：host 与构建侧 **PASS**；真机运行级 **SKIPPED（环境不可达）**——
  需用户烧录后按上述判据 A~D 复核。
