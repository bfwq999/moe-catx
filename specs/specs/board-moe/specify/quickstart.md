# quickstart.md — board-moe 端到端验证指南（现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 各 AC/UT 的执行命令与环境纪律的**单一归宿**（plan/unittest.md 只留指针，不复制命令）。构建/烧录类命令在 `xiaozhi-esp32-embedded2/` 内执行；IDF 环境先 `. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'`。**本轮（20261020_board-moe 迁移）按并行批次纪律只执行 §3~§6 静态断言，不执行 §1/§2 构建与任何烧录**——构建级以历史轮 PASS + 本迁移轮结构面复跑双轨记状态（见 spec 验证状态汇总）。

## 1. 选板构建主闸（AC-1 / AC-10 构建级 / UT-1）【环境前提：idf v6.0.2 + 空闲构建目录】

```bash
cd xiaozhi-esp32-embedded2
XIAOZHI_BOARD=moe idf.py -B build_moe build
# 期望：退出码 0；日志含 `BOARD = moe  (components/board_moe)` 与
#       `SDKCONFIG = .../sdkconfig_moe（板级隔离配置）`（AC-14 联动）；
#       分区表解析含 assets @0x860000/0x7a0000；Project build complete；
#       链接期无 CreateBoard() multiple definition（AC-10）。
```

## 2. 回归构建（AC-2 / AC-10 qemu 段 / UT-2）【环境前提同上】

```bash
cd xiaozhi-esp32-embedded2
idf.py build        # 默认 BOARD=qemu（工程根 set(BOARD "qemu") 未动）
# 期望：退出码 0；REPL 命令（say/human）注册路径保留（XIAOZHI_BOARD_QEMU_REPL 定义在位，见 §5）。
```

## 3. 板级身份 / 分层 / 引脚常量（AC-3 / AC-4 / AC-5 / TP-3、TP-4、UT-4）

```bash
cd xiaozhi-esp32-embedded2/components/board_moe
grep -n 'BOARD_TYPE_NAME' include/config.h                                # AC-3 = "moe-cat-xd"
grep -n 'FRAMEWORK_DECLARE_BOARD' moe_board.cc                            # AC-3 强定义导出
grep -nE 'REQUIRES' CMakeLists.txt && grep -n 'main' CMakeLists.txt       # AC-5 REQUIRES 无 main（后者命中仅允许出现在注释）
grep -rn '#include' moe_board.cc moe_display.cc moe_codec.cc include/ | grep -E 'application|app_events|main/' # AC-5 须为空
# AC-4：include/config.h 的 BOARD_PIN_*/常量 与 ./data-model.md §1 硬件契约表逐项比对
#   （历史轮曾对仓外 board_pins.json 脚本比对 22 项全等——2026-10-14；该文件不在仓，U-2）
```

## 4. 构建配置随板 + 按板隔离（AC-9 / AC-14 / AC-21 / TP-10、TP-15）

```bash
cd xiaozhi-esp32-embedded2
grep -nE 'assets.*littlefs|ota_0' components/board_moe/partitions.csv                # AC-9 / AC-21（20261025_wake-model 后 ota_0=0x3F0000、assets=0x800000,0x800000）
grep -nE 'FLASHSIZE_16MB|PARTITION_TABLE_CUSTOM(_FILENAME)?|SPIRAM(_MODE_OCT|_SPEED_80M)?=' \
    components/board_moe/sdkconfig.defaults                                           # AC-9 三组开关
grep -nE '^CONFIG_(PARTITION_TABLE_CUSTOM_FILENAME|ESPTOOLPY_FLASHSIZE|SPIRAM_MODE_OCT)=' sdkconfig_moe
#   AC-14：期望分别 = components/board_moe/partitions.csv / "16MB" / y（板级默认真正生效未被旧值压住）
grep -n 'sdkconfig_${BOARD}\|sdkconfig_<BOARD>\|STREQUAL "qemu"' CMakeLists.txt       # AC-14 隔离逻辑
grep -nE 'FREERTOS_USE_TRACE_FACILITY|FREERTOS_USE_STATS_FORMATTING_FUNCTIONS|LV_COLOR_DEPTH_32|SPIRAM_IGNORE_NOTFOUND' sdkconfig.defaults  # AC-14 四项=4 命中
grep -n 'moe' CMakeLists.txt                                                          # AC-1 选板注释行
# AC-21（20261025_wake-model）：构建 + assets 镜像生成锚点
idf.py -B build_moe build   # 退出码 0；日志含 'assets partition @ 0x800000 (0x800000 bytes)' 且 mkstorageimg 无超限报错
```

## 5. REPL 条件化（AC-10 / UT-2 qemu 段、UT-8）

```bash
cd xiaozhi-esp32-embedded2
grep -nE 'MAIN_BOARD|XIAOZHI_BOARD|set\(BOARD' main/CMakeLists.txt | head             # 两段自探测（环境变量→工程根字面量）
grep -nE 'MAIN_REPL_SRCS|MAIN_BOARD_DEP|XIAOZHI_BOARD_QEMU_REPL' main/CMakeLists.txt  # 条件源/条件依赖/条件宏三点
grep -rln 'XIAOZHI_BOARD_QEMU_REPL' main/application.cc main/include/application.h \
    main/xiaozhi/xiaozhi_app.cc main/xiaozhi/include/xiaozhi_app.h                    # 守卫四文件齐（AC-10）
grep -rn 'CONFIG_BOARD_QEMU_CONSOLE_REPL' main/                                      # 须为空（旧守卫已被取代，D-5）
```

## 6. 显示与音频结构断言（AC-6 / AC-7 / AC-8 / AC-11 / AC-12 / AC-13 / TP-7~TP-9、TP-12~TP-14）

```bash
cd xiaozhi-esp32-embedded2/components/board_moe
# AC-6（UT-5）：初始化表 61 条 + 收尾像素格式/显示开启 + 背光放行次序
grep -c '{0x' moe_display.cc; grep -nE '\{0x3A, 1, 0, \{0x05\}\}|\{0x29, 0, 20' moe_display.cc
#   （历史轮曾与原始工程 gc9b72_t210b10.c 逐条核对 61=61——原始文件不在仓，U-2）
# AC-7（UT-14）：PSRAM 32B 对齐帧缓冲 + 缓存回写 + SRAM 中转 + 16 行分块
grep -nE 'heap_caps_aligned_alloc\(32|MALLOC_CAP_SPIRAM|esp_cache_msync|MALLOC_CAP_INTERNAL|kBlockRows = 16' moe_display.cc
grep -n 'max_transfer_sz' moe_display.cc   # 审查：单笔传输粒度按块（≤16 行），无整帧单笔
# AC-12（UT-10）：帧缓冲恒不暴露 + 原语覆写全集
grep -nE 'void\* Gc9b72DisplayDevice::GetFramebuffer' -A4 moe_display.cc   # 期望 return nullptr
grep -nE 'BlitStrip|FlushFrame|SetBacklight|DrawText|Refresh' include/moe_devices.h
# AC-8（UT-6）：音频引脚/地址/电平
grep -nE 'BOARD_PIN_I2C_SDA|BOARD_PIN_I2S_MCLK|BOARD_I2C_ADDR_ES8311|BOARD_I2C_ADDR_ES7210|BOARD_PIN_AUDIO_PA|BOARD_PIN_AUDIO_SEL|BOARD_AUDIO_SEL_ESP_LEVEL' moe_codec.cc
grep -nE 'EnablePa\(false\)|EnablePa\(!audio_muted_\)' moe_codec.cc   # 停止/静音拉低功放
# AC-11（UT-9）：音量应用点
grep -nE 'ApplyVolume|esp_codec_dev_set_out_vol' moe_codec.cc
# AC-13（UT-11）：采集容错
grep -nE 'esp_codec_dev_new\(IN\) failed|mic unavailable|esp_codec_dev_set_in_gain' moe_codec.cc
```

## 7. 实机验证（运行级 · 条件项 UT-15：AC-6/AC-8 运行段）【环境前提：MOE-CAT XD 实物 + USB 烧录口】

```bash
# 历史与本轮均未执行（无实物/QEMU 无 GC9B72、ES8311 模型，不可代验；禁伪造 PASS）：
#   XIAOZHI_BOARD=moe idf.py -B build_moe flash   # 需接实物
# 判据：屏幕点亮无花屏（61 条表生效）、背光可控、440Hz 测试音从扬声器出声（PA/SEL 电平正确）、
#       上行采集有数据；GPIO3(strapping) 启动行为无异常（工程约束复核项）。
# 环境不满足时在 .loop-state.json 记 SKIPPED(no-hardware)，不判 FAIL。
```

## 8. 已知环境限制与偏差

- **并行批次禁构建窗口**：多 agent 并行迁移期间不得执行 idf.py 构建/烧录（互毁构建目录）；2026-10-20 迁移轮因此仅复跑 §3~§6 静态断言，§1/§2 记未复跑。
- 构建产物目录约定：moe 用 `-B build_moe` 与 qemu 默认 `build/`（或 `sdkconfig` 隔离）并行存在时须显式指定，避免跨板 cache 污染。
- 外部硬件参考资料：产品规格书 docx 已入组件 `artifacts/`；`board_pins.json` 与 `gc9b72_t210b10.c` 原件在用户侧原始硬件测试工程（不在仓），核对判据以 `data-model.md` §1 转录表为准。

## 9. 触摸输入结构断言（AC-22 / 20261025_touch-wake / TP-17）

```bash
cd xiaozhi-esp32-embedded2/components/board_moe

# 触摸驱动接入（三通道创建 / 标定 / 回调→任务 / 降级）：
grep -nE 'touch_sensor_new_controller|touch_sensor_new_channel|BOARD_PIN_TC1|BOARD_PIN_TC2|BOARD_PIN_TC3' moe_touch.cc
grep -nE 'touch_sensor_config_filter|trigger_oneshot_scanning|touch_sensor_reconfig_channel|kThreshBmRatio' moe_touch.cc
grep -nE 'touch_sensor_register_callbacks|on_active|on_inactive|vTaskNotifyGiveFromISR|SetOnClick|on_click_' moe_touch.cc
grep -nE 'RegisterClick|click_count_|last_click_us_|kTripleClickWindowUs' moe_touch.cc   # 三击判定（单点/双击不触发，20261025_touch-triple）
grep -nE 'ESP_LOGW|usable_' moe_touch.cc                               # 失败告警降级分支（审查不早退阻断）
grep -nE 'touch_\.SetOnClick|kVoiceListening|touch_\.Init|GetTouch\(\)' moe_board.cc   # 板级装配与语义归一
grep -nE 'moe_touch\.cc|esp_driver_touch_sens' CMakeLists.txt          # 源注册与驱动依赖
```

## 变更记录

- 20261020_board-moe 迁移新建：命令自旧 `design.md` §6 测试计划（5 手段行→TP-1~TP-5）与 `spec.md` changelog 各轮判据迁入，按新目录路径重写；新增 TP-6~TP-15 结构断言（补录 AC-11~14 判据首次成文）；§7 实机段维持「从未执行」如实口径。
- 20261025_touch-wake：新增 §9（AC-22 触摸输入结构断言）。
