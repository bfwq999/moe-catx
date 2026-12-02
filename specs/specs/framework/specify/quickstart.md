# quickstart.md — framework 端到端验证指南（现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 各 AC/UT 的执行命令与环境纪律的**单一归宿**（./integration-test.md 只留指针，不复制命令）。命令在仓库根（`/home/leiyf/esp/xiaozhi-esp32-event-xiaozhi`）执行；符号/路径真源见 `data-model.md` 与 `embedded2-api.md`；TP 编号对齐 `./integration-test.md`。
>
> **纪律**：① 构建/符号类命令（§9）为历史取证双轨——**20261020_framework 迁移轮不执行**，仅保留为复核旧结论的入口；② 运行观测（§10）限 **5590–5599** 端口段，禁 5555/5557（用户侧实例）；③ 零残留类 grep 一律带词边界/转义/作用域口径（假红防线内嵌注释）。

## 1. 工程骨架与落位（AC-1/20/21/38/39/46/53/55/56 · TP-1/3/6/7/8/9/10/12）

```bash
cd xiaozhi-esp32-embedded2
test -f CMakeLists.txt -f sdkconfig.defaults -f main/CMakeLists.txt -f components/framework/CMakeLists.txt   # UT-1
test ! -e components/framework/include && test ! -e components/framework/src                                   # TP-6/TP-7 壳目录
grep -nE '"event/include"|"state/include"|"app/include"|"storage/include"|"provision/include"' components/framework/CMakeLists.txt  # UT-3（INCLUDE_DIRS 真值表见 data-model §7）
grep -rIn 'framework/src/\|framework/event/' components main                                                   # UT-3 旧路径须为空
ls main/state/*.h 2>/dev/null | wc -l   # UT-8 期望 0（声明头全在 main/state/include/）
grep -c 'constexpr framework::MainState' main/state/include/app_states.h   # UT-8 期望 7（6 原始 + kClock，偏差⑥）
test -f main/state/include/app_state_machine.h main/state/app_state_machine.cc main/include/application.h main/application.cc       # UT-9
grep -cE '^class |^struct ' main/main.cc                      # UT-9 期望 0（入口文件零类定义）
grep -rInE '\bdevice_ctx_t\b|app_state_change_listener|app_entry' main components   # TP-10/TP-49 旧名/别名须为空（词边界；app_entry 含注释域）
grep -n 'INCLUDE_DIRS' main/CMakeLists.txt                    # UT-11 判据：含 "include" 与 "state/include"、不含裸 "."（8 项现值见 data-model §7）
```

## 2. 框架零业务（AC-5 · UT-2）

```bash
# 核心层扫描域：device/event/state/app/storage/provision（ws/transport/mqtt/message/mcp/display_font 归跨组件规格，不在本域）
grep -rInE 'AiChatting|kXiaozhi|SleepMode|OtaUpgrading|AlarmRinging|kBoundFlag|XiaozhiService' \
  components/framework/device components/framework/event components/framework/state \
  components/framework/app components/framework/storage components/framework/provision     # 须为空
# 口径注：provision_service / kProvisionEventBase 经 REQ-47 上提为框架在册能力，合法命中（偏差②）；
# MusicState/ChargerState 为框架通用设备状态词汇，非业务「音乐播放服务」语义。
```

## 3. 事件层与发牌（AC-9/27/30/70 · TP-13/24/25/72）

```bash
grep -rln 'enum EventId' components/framework/device   # UT-13 期望恰 6 文件（board/imu/pmu/network/rtc/wake，偏差⑥）
ls components/framework/event/include/*.h | wc -l      # UT-17 期望 9
ls components/framework/event/*.cc | wc -l             # UT-17 期望 4
grep -c 'ESP_EVENT_DECLARE_BASE' components/framework/event/include/event_bases.h   # UT-20 期望 8
grep -c 'ESP_EVENT_DEFINE_BASE'  components/framework/event/event_bases.cc          # UT-20 期望 8（声明/定义成对）
grep -n  'ESP_EVENT_DEFINE_BASE' components/framework/state/state_change.cc main/app_events.cc  # UT-20 状态 base 与应用 base 各 1
grep -rnE 'OTA_URL|kAppEventBase' components/framework --include='*.h' --include='*.cc'  # UT-16 应用语义须为空（kProvision* 豁免见 AC-68/70）
```

## 4. 总线与状态机机制（AC-18/25/47/48/49/50 · TP-14/23/31/36/38/39/40/41）

```bash
grep -c 'AttachBus' -r components main                  # UT-18 期望 0（注入链路根除）
grep -n 'static EspEventBus bus' components/framework/event/event_bus.cc    # UT-18 单例唯一定义
grep -n 'kAnyEventBase' components/framework/state/state_machine.cc          # UT-18 通配自订阅
grep -nE 'esp_event_post_to|esp_event_handler_instance_register_with' components/framework/event/esp_event_bus.cc  # UT-15
grep -n 'is_trivially_copyable' components/framework/event/include/*.h       # UT-15 载荷护栏
grep -rnE 'EventFactory|CreateEvent\(' components/framework                  # UT-14 须为空；工厂不存在、发射走 protected Emit/EmitXxx
grep -nE 'class StateMachine : public Subscriber|virtual MainState NextState' components/framework/state/include/state_machine.h  # UT-43
grep -rInE 'dev_sm_|g_main_handler|NetTransitionHandler|net_sm_|SmSubscriber' components main  # TP-38/TP-36 旧机制须为空
grep -rnE '\bnet_state\b' components/framework                               # UT-45 须为空（词边界：'app_net_state' 文件名注释不误伤——主工程文件名含该子串）
test -f components/framework/state/include/wifi_state.h ! -e components/framework/state/include/net_state.h       # UT-45 对偶断言
grep -c 'APP_STATE_WIFI_STATE_H_' components/framework/state/include/wifi_state.h   # UT-46 期望 3
```

## 5. 状态层归属与两级状态（AC-40/41/42/43/44 · TP-37/33/34/35）

```bash
test -d components/framework/state/include && grep -nE '"state/include"' components/framework/CMakeLists.txt    # UT-37
grep -cE 'kPowerOff|kBooting|kRunning|kProvisioning|kScreenOff|kDeviceBindingMode|kLowPower|kFault' components/framework/state/include/main_state.h  # UT-37 一级 8 态
grep -nE 'int32_t|kUserStateBase = 0x100' components/framework/state/include/main_state.h                        # UT-37
grep -nE 'AiChatting|Idle|Sleep|Ota|Alarm|FactoryReset|Clock' components/framework/state/include/main_state.h     # UT-37 业务态名须为空
grep -rInE '\bMainState\b' components/framework/device components/framework/event                                 # UT-39 须为空（词边界防注释污染，AC-42 scoped 口径）
grep -nE 'IsRunningSubState|PrimaryStateOf' components/framework/state/include/main_state.h                       # UT-40
grep -rnE 'NetCtx|CloudState|\bNetState\b' components/framework                                                   # UT-41 须为空（W/C 拆分；\b 防 app_net_state 子串）
test -f main/state/include/app_net_state.h main/state/include/app_device_context.h                                 # UT-41 应用承接
grep -nE 'chat_phase|main_saved' components/framework/state/include/device_context.h                              # UT-38 须为空；派生侧命中见下一行
grep -nE 'chat_phase|main_saved' main/state/include/app_device_context.h                                           # UT-38 应用派生命中
```

## 6. 状态变化事件与入口装配（AC-45/52/63/72 · TP-42/46/47/48/50/53/54）

```bash
grep -nE 'struct MainStateChange|kMainStateChanged' components/framework/state/include/state_change.h             # UT-42 四字段 from/to/primary_from/primary_to
grep -nE 'ctx->main != before' components/framework/state/state_machine.cc | grep -c .                            # UT-42 期望 1（仅变化才广播）
grep -nE 'CreateContext|CreateMainStateMachine|SetupEventListeners|CreateBoardInstance|OnBoardReady' components/framework/app/include/app.h  # UT-48 扩展点 5 项
grep -n 'ctx_ == nullptr' components/framework/app/app.cc | grep -c .                                             # UT-49 二选一守卫
grep -c 'EventBus::Instance()' main/application.cc                                                                # UT-51 期望 0（冗长书写清零，走 App::Bus()/Listen()）
grep -n 'EventBus::Instance()' components/framework/app/app.cc | grep -c .                                        # UT-51 期望 1（框架入口层唯一底层取用点）
grep -nE 'class |new app::App' main/main.cc                                                                       # UT-50 薄化：class 0 命中、构造 1 命中
grep -nE 'Storage::Init|ProvisionService|provision_|SetupEventListeners|SetBoard|OnBoardReady|kBootComplete' components/framework/app/app.cc \
  # UT-52 装配序行序审查：期望先后为 存储→配网服务启动→监听→SetBoard(本轮 106 行)→OnBoardReady(112)→kBootComplete(120)
```

## 7. 选板、板级与设备面（AC-12★/13/14/15/17/23/33/34/35/37/71 · TP-22/15/11/16/17/18/19/20/21/26/28/29/30/32）

```bash
cd xiaozhi-esp32-embedded2
grep -nE 'set\(BOARD |XIAOZHI_BOARD|FATAL_ERROR|sdkconfig_' CMakeLists.txt | head    # TP-22/20/21：单一变量+覆盖+非法值报错+per-board 隔离（偏差⑨）
ls sdkconfig_* 2>/dev/null                                                            # UT-29 每板独立配置态文件
grep -rnE 'BOARD_TYPE_' main sdkconfig.defaults CMakeLists.txt                        # UT-22 须为空（零板型选择符号——与 specs/specs/ota AC-7 交叉判据）
grep -nE 'ST7789|GPIO_NUM|BOARD_DISPLAY|QEMU' main/Kconfig.projbuild                  # UT-22 须为空；仅允许项目级项（现 config OTA_URL，AC-12 允许存在口径）
grep -rn 'idf_component_register' components/board_qemu/CMakeLists.txt                # UT-25 结构判据：该行不在任何 if(CONFIG_…) 块内（审查上下文；裸计数断言已废，偏差④）
ls components/board_qemu/CMakeLists.txt components/board_qemu/include/config.h        # UT-26 件套（配置头在 include/，偏差⑤）
ls -d components/board_qemu components/board_waveshare_amoled_175c components/board_moe   # UT-28 三板集（偏差⑩）
grep -n 'BOARD_DISPLAY_WIDTH' components/board_qemu/include/config.h                  # UT-27 期望字面 466（非 CONFIG_ 展开）
grep -nE 'WIDTH|HEIGHT|IOMUX|GPIO' components/board_qemu/Kconfig 2>/dev/null           # UT-27 须为空（板级 Kconfig 仅行为/调参项，DEC-4 域）
grep -rn '__has_include' components/board_qemu components/board_waveshare_amoled_175c components/board_moe   # UT-34 须为空
grep -rnE 'BOARD_TYPE_' components/board_qemu/include/config.h                        # UT-32 须为空；本板 CONFIG_BOARD_QEMU_* 条件启用为合法（偏差③）
grep -rnE 'BOARD_TYPE_|CONFIG_BOARD_QEMU_' components/board_waveshare_amoled_175c     # UT-32 跨板误用须为空
grep -rInE 'board_|BOARD_TYPE' components/framework | grep -v 'device/board'          # UT-31 框架板级无关（board.cc/board.h/board_declare.h 为设备抽象自身命名，作用域排除）
grep -rln ': public Device' components/framework/device | wc -l                        # UT-21 期望 ≥11（现 15 派生 + device_base 根，16 头清单见 data-model §7）
grep -n 'EmitInput' components/framework/device/board.h                                # UT-24 protected 输入出口
grep -rln 'EmitInput\|ConsoleCommandToEvent\|ButtonEventToEvent' components/board_qemu components/board_waveshare_amoled_175c   # UT-24 板内归一
grep -n '__attribute__((weak))' components/framework/device/board.cc                   # UT-30 弱兜底（强定义链接期判定见 §9 存档）
```

## 8. 配网/绑定/链路事实 + 存储（AC-58/59/60/61/62/64/65/66/68/69 · TP-53/58/59/60/62/63/64/65/66/70/71/73）

```bash
# 存储（TP-53/58/59/60/73；挂载现值 assets，偏差①）
test -f components/framework/storage/include/storage.h components/framework/storage/storage.cc \
      components/framework/storage/nvs/include/nvs_backend.h components/framework/storage/nvs/nvs_backend.cc \
      components/framework/storage/littlefs/include/file_backend.h components/framework/storage/littlefs/file_backend.cc
grep -n 'nvs_open("nvs"' components/framework/storage/nvs/nvs_backend.cc               # UT-55 固定 namespace、无外部 Open
grep -nE 'SetInt|GetInt|SetStr|GetStr|SetBlob|GetBlob|EraseAll' components/framework/storage/nvs/include/nvs_backend.h components/framework/storage/include/storage.h  # UT-54 类型化面
grep -nE 'commit' components/framework/storage/nvs/nvs_backend.cc                        # UT-54 写路径自动 commit
grep -rnE 'mmap_assets' components/framework/storage                                     # UT-56 须为空（容器非第三后端）
grep -n 'assets' components/framework/storage/storage.cc                                 # TP-56/62 期望标签与基路径均为 assets 域字面
grep -n assets components/board_qemu/partitions.csv components/board_waveshare_amoled_175c/partitions.csv
# 配网服务在册（UT-19，AC-68）
test -f components/framework/provision/include/provision_service.h components/framework/provision/provision_service.cc
grep -n 'kProvisionEventBase' components/framework/provision/provision_service.cc main/state/app_state_machine.cc
# 启动分支与键归属（UT-57，AC-60 修正口径）
grep -nE 'NeedsProvisioning|kProvisioning|kRunning' components/framework/state/state_machine.cc    # 二分支命中（37/140 行域）
grep -n 'wifi_cred' components/framework/state/include/provision.h                                 # 键归框架（另含 wifi_ssid/wifi_pass 明细键）
grep -rn 'wifi_cred\|bound_flag' main --include='*.cc' --include='*.h' | grep -v bound_flag        # main 零凭据键名字面须为空；bound_flag 命中仅 main/state/binding.*（应用在册）
grep -rn 'bound_flag\|Binding' components/framework | grep -v Binary                               # 框架绑定残留须为空（provision 域不含）
# 口径注：main/state/app_state_machine.cc 消费 framework::Provision::HasWifiCredential() 属合法（T-144 设计路径，偏差⑧′）——不作残留判据。
# 出口闭合与链路事实（TP-58/64/65/66/70）
grep -nE 'kProvisionOk|kProvisionFail' components/framework/event/include/provision_event.h        # 框架两项
grep -n 'kBindOk' main/include/app_events.h
grep -nE 'kCloudUp|IsBound|kBindOk|kEnterProvision|kNetworkConnectFailed' main/state/app_state_machine.cc   # 判定时机与回退分支（本轮实证 89/93/107/154/173 行域）
grep -n 'RequiresProvisioning' components/framework/device/network.h components/board_qemu/qemu_network.cc  # 查询虚方法 + QEMU 覆写
grep -nE 'EmitNetworkConnecting|EmitNetworkConnectFailed|EmitNetworkDown' components/framework/device/network.h
grep -nE 'ETHERNET_EVENT_CONNECT|ETHERNET_EVENT_DISCONNECTED|EmitNetworkDown|EmitNetworkUp' components/board_qemu/qemu_network.cc   # TP-60/70 自产（167/171 行域）
grep -rnE 'kCloudConnecting|CloudState' components/framework                                       # C 轴词须为空（分层判据）
grep -rn 'kProvisionOk' components/framework/device components/framework/state                      # 出口语义不入设备/状态层须为空（REQ-47 后作用域收窄读）
```

## 9. 统一任务创建与栈水位监控（AC-74~80 · 20261101_task-launcher 新增，20261105 补 AC-80）

```bash
# AC-74 创建点收口扫描：门面外系统任务创建接口直接调用，白名单=门面实现 + 第三方
cd /home/leiyf/esp/xiaozhi-esp32-event-xiaozhi/xiaozhi-esp32-embedded2
grep -rn "xTaskCreate\|xTaskCreatePinnedToCore\|xTaskCreateStatic\|xTaskCreateWithCaps" \
  components/framework main components/board_qemu components/board_waveshare_amoled_175c components/board_moe \
  | grep -v "components/framework/task/" | grep -v "components/78__esp-ml307/"
# 预期：零命中（白名单外）；命中即 AC-74 FAIL

# AC-75 栈总账聚合：脚本聚合各模块 TaskSpec 输出总账与预算合计（diff design §5.2 基线）
bash test/boot/check_task_caps.sh
# 预期：报表任务集合与 design §5.2 迁移基线一致；外部登记段含第三方六任务

# AC-76 放置决策纯函数 host 单测（ctest，测试名带 AC 号）
ctest --test-dir build/host -R task_launcher   # 覆盖片内充足/回退/双域耗尽/kPsram 不回退四路径

# AC-77/74 QEMU 运行观测（端口纪律 5590–5599，禁 5555/5557）
#   启动自测场景下断言：监控周期日志任务集合 ⊇ 基线「经门面」任务；告警阈值注入（板级 sdkconfig 调高片内阈值构建）触发 ≥1 条告警
bash test/boot/run_boot_test.sh

# AC-79 迁移平移核验：聚合脚本迁移前后各跑一次，diff 为空；Launch 成功日志放置域与基线表一致

# AC-80 注册表生命周期：规则 6 扫描全树自删点，预期零 FAIL
bash test/boot/check_task_caps.sh | grep -A20 '规则6'
# QEMU 行为断言：多轮 off→on 后 TaskMon 周期采样无 LoadProhibited / 无 rst
ROUNDS=8 bash test/boot/run_dh_repl_it7.sh
```

## 10. 构建与符号判定（历史双轨存档 · TP-72/75；**本轮不执行**）

```bash
# ⚠ 纪律：并行环境互踩 + 迁移轮纯文档——以下仅保留为复核旧结论的入口，20261020_framework 未重跑。
. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'
cd xiaozhi-esp32-embedded2 && idf.py build
xtensa-esp32s3-elf-nm -C build/embedded2.elf | grep "framework::CreateBoard()"    # 期望恰 1 行、类型 T（**精确匹配口径**；宽匹配 grep CreateBoard 因 App::CreateBoardInstance 同名子串失效——工程约束）
# 现路径切板判定：直接改 set(BOARD ...) 或 XIAOZHI_BOARD=waveshare_amoled_175c idf.py build（sdkconfig_${BOARD} 自动隔离，AC-71）
# 历史「rm sdkconfig 三连取证」（UT-72 存档口径，仅作复核）：rm sdkconfig && idf.py build 后比对
#   CONFIG_BOARD_WAVESHARE 宏计数 >0、波浪编译单元计数 >0 且不含 qemu_display.cc、CreateBoard() 符号地址与 QEMU 构建互异
```

历史留档数值（如实迁移、未重跑）：双板构建绿（2026-09-13 起历轮）；工厂地址 `0x42006e24/42006e68/42006de4/42006e6c/42006ef4/42006f60/42006fe8`；产物 `0x25e30/0x260d0/0x262b0/0x263c0/0x265a0`、`156928/157408/156800`；REQ-42/43 轮 QEMU 产物 `0x5b7c0`/`0x5b720`。

## 11. 虚拟板运行观测（结论级 · TP-71/69/74；未闭环项复跑入口）

**前置**：仅用 5590–5599 段（示例 5597 REPL 通道；AGENTS 端口纪律，禁 5555/5557）。IDF 环境同上。

```bash
# 启动测试（L2：Booting-> 迁移断言 + REPL 冒烟）
bash test/boot/run_boot_test.sh
# 手动观测（复跑未闭环项 TP-71/74 清单时按此路径）：
idf.py qemu                                              # 或等价的 qemu-system-xtensa 自启（串口/监视端口指到 559x 段）
# 期望日志锚点：
#   [app] boot screen on: Booting...                     （AC-67⑤ 上屏回执；行在码已实证，运行归档缺）
#   Booting->Provisioning->DeviceBindingMode->kRunning 迁移序列（AC-61 历史结论形态；REQ-47 迁框架事件域后未重跑——UT-74）
#   REPL（TCP 5597）：skip / ok 出配网停留态；prov 手动进配网（AC-65⑦ 复验入口）
#   断网回调后得 kNetworkDown ⇒ W 轴 kWifiDown（AC-66 运行复验入口）
```

**判定原则**：运行日志为结论级判据；结构 PASS 不冒认运行 PASS。当前 TP-71/74 所列各项**结论缺档**（旧 V49/V50、V-53、V-57、V-58、V-60 未勾选），复跑后回填 `.loop-state.json` 与 tasks。

## 12. 屏幕触摸输入事件面验证命令（AC-80~90 · 20261105_add-touch-events 新增）

> **状态：设计态命令清单，零实现、零执行**。下列命令须在 CHK/DEC 答复、契约冻结、实现落盘后才可执行；通过证据＝统一入口 `test/run_all_host_tests.sh` **本次**退出码 0 + **本次**报告产物 `build/test_reports/touch_gesture.xml`（及 `.ctest.log`），二者缺一即视为未执行（`AGENTS.md` §单元测试规范 L1）。

```bash
cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-embedded2

# L1 统一入口（全量；也可带模块名只跑本模块，但验收只认全量退出码）
./test/run_all_host_tests.sh
# 预期：退出码 0；build/test_reports/ 下新增本次 touch_gesture.xml / touch_gesture.ctest.log

# AC-82 判定纯函数 host 用例（测试名带 AC 号）
ctest --test-dir build/host_tests/touch_gesture -R touch_gesture --output-on-failure
# 覆盖：正常四向 / 位移不足 / 斜向主轴占比不足 / 超时 / 无坐标哨兵

# AC-80/86 事件取值与可读名映射：7 项各恰一次、编号 11 不占用、既有 0~10 零改判
grep -nE 'kTouchDown|kTouchUp|kTap|kSwipeUp|kSwipeDown|kSwipeLeft|kSwipeRight' components/framework/device/board.h
grep -nE 'kTouchDown|kTap|kSwipe' components/framework/event/event_names.cc

# AC-85 发牌面不变（沿用 §3 成对计数口径，本需求零新增 base）
grep -c 'ESP_EVENT_DECLARE_BASE' components/framework/event/include/event_bases.h   # 期望 8
grep -c 'ESP_EVENT_DEFINE_BASE'  components/framework/event/event_bases.cc          # 期望 8
grep -n  'ESP_EVENT_DEFINE_BASE' components/framework/state/state_change.cc main/app_events.cc  # 状态/应用各 1

# AC-83 判定逻辑板级无关、零状态词、零第二套判定实现
grep -rInE 'CONFIG_BOARD_|BoardState|kCloudConnecting|SleepMode' components/framework/device/touch_gesture.h   # 须为空
grep -rIn 'TouchVerdict' components/board_*    # 只允许调用点，不允许第二套判定定义

# AC-81 载荷可平凡拷贝护栏
grep -n 'is_trivially_copyable' components/framework/device/board.h

# AC-84 归一投递纪律：投递点仍在板级内部、无第二处输入构造旁路
grep -rIn 'EmitInput' components/board_*

# AC-89 测试追溯：AC-80~90 每条至少 1 处带号用例
grep -rEn 'AC[-_ ]?(8[0-9]|90)' test/touch_gesture test/boot

# AC-90 零回归：全量统一入口已含既有结构断言；构建（实现轮执行）
. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh' && idf.py build
```

**QEMU 注入路径（结论级 · 端口限 5590–5599、禁 5555/5557）**：IP-8/IP-9 的跨单元装配同构断言（`BoardTouchGestureIT` / `QemuTouchInjectIT`）按 `AGENTS.md` §单元测试规范 L5（fork QEMU 的 ESP-IDF Unity）经 `bash test/boot/run_boot_test.sh` 同款启动链路承接，注入命令形态见 `-api.md` C-1 §9；具体 L5 命令在实现轮由测试任务回填本节，本节在设计态不冒认已执行。真机运行级观测按 `integration-test.md`「本期不做与执行策略」表转后续需求。

**变更记录**
- 20261101_task-launcher 新增 §9 统一任务创建与栈水位监控验证命令（AC-74~79）；原 §9/§10 顺延为 §10/§11。
- 20261105_add-touch-events 新增 §12 触摸输入事件面验证命令（AC-80~90；`TC-CHA-05` 对端）：L1 统一入口 + 判定纯函数 ctest + 事件取值/发牌面/载荷/归一/追溯结构断言 + 构建与 QEMU 注入路径；本轮仅文档、零执行，契约未冻结。

## 13. 统一设备凭证与 HTTP 自动鉴权验证命令（AC-91~97 · 20261109_device-http-auth 新增）

> 端口纪律：AI 自起验证服务/QEMU 一律 5590–5599 段（禁 5555/5557 与用户常驻 8000/8003/8013/8081）。

### 13.1 host 单测（AC-91/92/93）

```bash
cd xiaozhi-esp32-embedded2 && cmake -S test/auth -B test/auth/build && \
  cmake --build test/auth/build -j && ctest --test-dir test/auth/build --output-on-failure
# 判定：ctest 退出码 0；用例名带 AC 号（test_auth_http.cc / test_device_token.cc）grep 可定位
```

### 13.2 全消费方扫描（AC-94）

```bash
cd xiaozhi-esp32-embedded2 && grep -rn --include='*.cc' --include='*.h' \
  -e 'CreateHttp' main/ components/framework/ | grep -v 'auth_network_interface\|AuthNetworkInterface\|AuthHttp' 
# 判定：业务侧（main/）直连 CreateHttp 命中为 0；白名单仅 auth/ 包装实现内部与 78__esp-ml307 第三方组件
```

### 13.3 服务端设备凭证分支（AC-95）

```bash
cd xiaozhi-esp32-server && python -m pytest tests/ -q -k device_token
# 判定：退出码 0；aiohttp 进程内测试客户端，不起监听、不触用户常驻端口
```

### 13.4 QEMU 端到端（AC-96，IT-10）

```bash
# 本地 stub 服务（OTA + today，5590 段）+ sdkconfig 覆盖 OTA 指向 10.0.2.2:559x；QEMU 串口走 5595/5597
# 判定：stub 捕获 Authorization/Device-Id 头断言 PASS；设备解析成功、无重启环；环境不满足如实登记缺口
cd xiaozhi-esp32-embedded2 && test/boot/run_device_auth_ut.sh   # 实现轮落地（gen_qemu_flash 同款镜像合成 + fork QEMU）
```

### 13.5 构建与零回归（AC-97）

```bash
cd xiaozhi-esp32-embedded2 && idf.py build            # 判定：退出码 0
cd xiaozhi-esp32-embedded2 && ctest --test-dir test --output-on-failure   # 既有套件零新增失败
```
