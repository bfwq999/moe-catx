# quickstart.md — wifi-provisioning 端到端验证指南（现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 各 AC/UT 的执行命令与环境纪律的**单一归宿**（./integration-test.md 只留指针，不复制命令；符号真源见 `embedded2-api.md` 与 `data-model.md`）。所有命令在工程根（`/home/leiyf/esp/xiaozhi-esp32-event-xiaozhi`）执行；IDF 环境先 `. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'`。
> **本文件是「后续任何改动 wifi-provisioning 或相关板级代码后须重跑」的清单**。迁移轮 `20261020_wifi-provisioning` 只做文档对齐、**未执行任何构建/运行**（§1 与 §8 的历史结果照旧留档，不虚构新结果）；§3、§4 的结构断言本轮已只读复跑，命中情况记 `../.loop-state.json` 的 `last_verify.structure_asserts`。

## 1. 构建主闸与切板纪律（AC-8 / AC-17④ / AC-21 / AC-26 / AC-27 / AC-32；TP-2、TP-8、TP-13、TP-16、UT-25）

现状默认板：`xiaozhi-esp32-embedded2/CMakeLists.txt:11` 为 `set(BOARD "qemu")`（旧「默认即 waveshare」口径已失效，见 embedded2-api 偏差㉒）；`XIAOZHI_BOARD` 环境变量临时覆盖（`:12-14`，不落盘）。

```bash
cd xiaozhi-esp32-embedded2
idf.py build                                   # 默认板（现 qemu）：期望 EXIT=0，产出 build/embedded2.bin

# 另一板判定必须**真实切板**（既往假绿防线，embedded2-api 偏差㉑）：
XIAOZHI_BOARD=waveshare_amoled_175c idf.py reconfigure   # 期望输出含 BOARD = waveshare_amoled_175c
idf.py build
grep -nE 'CONFIG_IDF_TARGET="esp32s3"|CONFIG_BOARD_' build/config/sdkconfig.h | head   # 核对构建产物板宏/目标
# 验后恢复默认板：
idf.py reconfigure && idf.py build
```

- 判定口径：**reconfigure 输出确认板名 + build EXIT=0 + 构建产物配置头核对板宏**三者齐备才算过；仅 `XIAOZHI_BOARD=<x> idf.py build`（有产物时不触发 reconfigure）不作数。
- 板级宏类判据（如 `BOARD_QEMU_PROVISIONING`）须核对 `build/config/sdkconfig.h` 中宏**真的被定义**，仅源码字面量存在不算过（embedded2-api 偏差⑪ 固化的纪律，绑 AC-10）。

## 2. 判定通则（各类断言怎么算过）

- 结构断言：以 `grep` 命中/计数与「须为空」扫描为准；**控制流类**（时序前置、早退、不重连、不投成功、缺失不动作）须配合代码审查双锚，不接受人工目视关键词。
- 双向断言：分层类判据同时给「框架/服务须命中」与「板级/main 须为空」两侧命令（§3、§4）。
- 运行级分两档：虚拟板运行（日志序列 + `curl` 端点）为**可达判据**；真机运行为**可选条件项**，环境不满足（无真机 / 端口被占 / 实例卡 boot）时记 `SKIPPED`，不判 FAIL、不伪造 PASS（宪法 §4）。
- 本文件不定义符号：符号/常量口径看 `embedded2-api.md` §1 与 `data-model.md` §3–§5。

## 3. 承载层次与依赖方向（AC-2 / AC-7 / AC-13 / AC-14 / AC-15 / AC-16；TP-1、TP-5、UT-18）

```bash
cd xiaozhi-esp32-embedded2
# AC-13（服务归框架 + main 零残留 + 构建登记随迁）
test -e components/framework/provision/include/provision_service.h \
  && test -e components/framework/provision/provision_service.cc && echo OK
grep -nE 'class ProvisionService : public Subscriber' components/framework/provision/include/provision_service.h
test ! -e main/services/provision_service.cc && test ! -e main/services/include/provision_service.h && echo GONE
grep -rInE 'provision_service|ProvisionService|provision_svc_' main            # 除框架 app 装配外须为空
grep -nE 'provision/provision_service.cc|provision/include|esp_http_server' components/framework/CMakeLists.txt
grep -nE 'services/provision_service' main/CMakeLists.txt                       # 须为空

# AC-7 / AC-14（框架板级无关：无线栈符号 0；不引主工程头；只经网络设备接口）
grep -rIn 'esp_wifi' components/framework                                        # 须为空
grep -rInE '#include "(app_events|application)' components/framework             # 须为空
grep -cE 'SupportsProvisioning|StartConfigAp|StopConfigAp|GetApSsid|GetApWebUrl' \
  components/framework/provision/provision_service.cc                            # ≥ 5
grep -n 'httpd_register_uri_handler' components/framework/provision/provision_service.cc | wc -l   # = 4

# AC-15（出口事件域在框架、应用状态机订阅、应用事件域已清理）
grep -nE 'ESP_EVENT_DECLARE_BASE\(kProvisionEventBase\)' components/framework/event/include/event_bases.h
grep -nE 'kProvisionEventBase' components/framework/event/event_bases.cc
grep -nE 'enum class ProvisionEventId|kProvisionOk|kProvisionFail' components/framework/event/include/provision_event.h
grep -nE 'kProvisionEventBase|framework::ProvisionEventId::kProvisionOk' main/state/app_state_machine.cc
grep -rInE 'kProvisionOk|kProvisionFail' main/include/app_events.h main/app_events.cc   # 须为空
grep -nE 'kProvisionEventBase' components/framework/event/event_names.cc

# AC-16 / AC-2（默认装配 + 时序：服务启动早于应用订阅钩子、早于板级 Init，故早于 kBootComplete）
grep -nE 'ProvisionService provision_svc_|ProvisionService& Provision\(\)' components/framework/app/include/app.h
grep -nE 'provision_svc_\.Start\(this\)|SetupEventListeners\(\)|board_->Init\(\)|board_ = CreateBoardInstance' components/framework/app/app.cc
#   期望行号序：Start(83) < SetupEventListeners(90) < CreateBoardInstance(94)/board_->Init(99) —— 行号对即判据
grep -nE 'Subscribe\(kStateEventBase|Subscribe\(kNetworkEventBase|xTimerCreate' components/framework/provision/provision_service.cc
```

## 4. 结构锚点组（静态扫描类 AC 判据；符号真源见 embedded2-api.md / data-model.md）

### 4.1 能力接口、凭据与板级实现（AC-1 / AC-3 / AC-9 / AC-10 / AC-17①③ / AC-21 / AC-26 / AC-27 / AC-32①② / AC-34 / AC-35；TP-1、TP-2、TP-12、TP-18）

```bash
cd xiaozhi-esp32-embedded2
# AC-1（五个配网能力 + 基类默认不支持 + 各板覆写面）
grep -nE 'SupportsProvisioning|StartConfigAp|StopConfigAp|GetApSsid|GetApWebUrl|ConnectWifi|GetLastConnectError|ScanWifiAps|RequiresProvisioning|IsUp' components/framework/device/network.h
grep -nE 'virtual bool SupportsProvisioning\(\) const \{ return false; \}' components/framework/device/network.h
grep -rn 'SupportsProvisioning' components --include=*.h --include=*.cc | grep -v build
#   期望：基类 false + waveshare/qemu 两处 override + 服务内判空调用；board_moe 不出现（继承默认，embedded2-api ㉛）

# AC-9（QEMU 模拟配网：覆写 + 空实现 + 模拟值）
grep -nE 'SupportsProvisioning|GetApSsid|GetApWebUrl|Xiaozhi-QEMU|127\.0\.0\.1:8088' components/board_qemu/include/qemu_devices.h
grep -nE 'StartConfigAp|StopConfigAp|ScanWifiAps|ConnectWifi|GetLastConnectError|Xiaozhi-Demo-' components/board_qemu/qemu_network.cc

# AC-10（QEMU 配网开关三件套 + 宏可见性；取值差异见本节末注）
grep -nA3 'config BOARD_QEMU_PROVISIONING' components/board_qemu/Kconfig        # bool + default y
grep -nE 'BOARD_QEMU_PROVISIONING' components/board_qemu/include/config.h
grep -nE '#include "config.h"|ifdef BOARD_QEMU_PROVISIONING' components/board_qemu/qemu_network.cc
grep -nE 'PROVISIONING' components/board_qemu/sdkconfig.defaults sdkconfig
#   现状（embedded2-api 偏差㉘）：板级 defaults 该行缺省未置、入库主 sdkconfig 为 "is not set"
#   ⇒ 「默认开启」由 Kconfig default y 提供、须 `idf.py reconfigure` 重建后成立；是否恢复入库取值 = 人工裁定（tasks V3）

# AC-3（凭据三键与「全成功才真」）
grep -nE 'kWifiCredKey|kWifiSsidKey|kWifiPassKey|SaveWifiCredential|HasWifiCredential' components/framework/state/include/provision.h
grep -nE 'SetInt<uint8_t>\(kWifiCredKey|SetStr\(kWifiSsidKey|SetStr\(kWifiPassKey' components/framework/state/provision.cc

# AC-17①③ / AC-26 / AC-27（扫描接口板级无关 + 重连与失败判定归框架 + 结构化 reason）——双向断言
grep -nE 'struct WifiApInfo|ScanWifiAps|ESP_ERR_NOT_SUPPORTED|enum class NetworkFailureKind|struct NetworkDownInfo|EmitNetworkDown\(const NetworkDownInfo' components/framework/device/network.h
grep -nE 'ScanWifiAps|esp_wifi_scan_start|WIFI_MODE_APSTA|sta_configured_|MapToFailureKind|EmitNetworkDown\(info\)|kTimeout' components/board_waveshare_amoled_175c/waveshare_network.cc
grep -rInE 'kStaMaxRetry|retry_count_' components/board_waveshare_amoled_175c   # 须为空
grep -nE 'EmitNetworkConnectFailed' components/board_waveshare_amoled_175c/waveshare_network.cc   # 须为空（㉚）
grep -nE 'esp_wifi_connect' components/board_waveshare_amoled_175c/waveshare_network.cc
#   期望仅两处：StopConfigAp 的 !up_ 分支、TryStartSta 末尾（AC-31 判据：已连接分支不得有 connect）
grep -nE 'kNetworkDown|sta_retry_count_|kStaMaxRetry|PayloadAs<NetworkDownInfo>|NetworkFailureKind::kPassword|ConnectWifi\(\)|kNetworkConnectFailed' components/framework/provision/provision_service.cc

# AC-21（连接总超时现状形态）
grep -nE 'kStaConnectTimeoutMs = 30000|StartConnectTimeout|StopConnectTimeout|esp_timer_start_once|last_error_ = "连接超时"' components/board_waveshare_amoled_175c/waveshare_network.cc

# AC-32①②（健康链路守卫，须配合代码审查判「早于」）
grep -nE 'if \(up_\)|skip reconnect and replay up|EmitNetworkUp|StartConnectTimeout|esp_wifi_connect' components/board_waveshare_amoled_175c/waveshare_network.cc
grep -nE 'dev->IsUp\(\)|ignore stale watchdog' components/board_waveshare_amoled_175c/waveshare_network.cc
#   期望：TryStartSta 的 up_ 分支内 EmitNetworkUp + return 行号早于 StartConnectTimeout/esp_wifi_connect；
#         ConnectTimeoutHandler 的 IsUp 命中 return 早于 EmitNetworkDown/last_error_

# AC-34 / AC-35（板级 Init 重入 + STA netif 预建；配网态抑制链路就绪）
grep -nE 'wifi_inited_|重新初始化|sta_netif_ = esp_netif_create_default_wifi_sta' components/board_waveshare_amoled_175c/waveshare_network.cc
grep -nE 'eth_handle_ != nullptr|不投递 kNetworkUp|RequiresProvisioning|补投 kNetworkUp' components/board_qemu/qemu_network.cc
```

### 4.2 配置页、端点与出口时序（AC-14 / AC-17② / AC-18 / AC-19 / AC-22 / AC-23 / AC-24 / AC-25 / AC-28 / AC-29 / AC-30 / AC-31 / AC-33 / AC-36 / AC-37；TP-7、TP-11、TP-15、TP-21、TP-22、TP-25）

> **锚点换代提示**：页面请求载体已由 `fetch(...)` 改为统一 XHR 封装 `ajax(...)`（偏差㉓）；按钮禁用位为 `btn.disabled=true` / `submitBtn.disabled=false`（偏差㉔）；启动诊断文案为 `启动模式: …`（偏差㉕）；屏上文本走框架矢量字体、无板级字形子集（偏差㉖）。以下即**现状锚点**，旧字面量不得再用作判据。

```bash
cd xiaozhi-esp32-embedded2/components/framework/provision
# 端点集合与服务配置（AC-14/AC-17②/AC-22/AC-25）
grep -c 'httpd_register_uri_handler' provision_service.cc                                  # 期望 4
grep -nE '"/"|"/scan"|"/save"|"/status"|HTTPD_DEFAULT_CONFIG|server_port = 80|httpd_uri_match_wildcard|recv_wait_timeout = 15|send_wait_timeout = 15' provision_service.cc

# 页面请求载体与交互（AC-17②/AC-22/AC-25/AC-28/AC-29/AC-30/UT-10）
grep -nE 'function ajax\(|new XMLHttpRequest|ajax\(.GET.,\.\/scan|ajax\(.GET.,\.\/status|ajax\(.POST.,\.\/save' provision_service.cc
grep -nE 'setInterval\(poll,3000\)|addEventListener\(.submit.|e\.preventDefault\(\)' provision_service.cc
grep -nE 'btn\.disabled=true|submitBtn\.disabled=false' provision_service.cc
grep -nE '<datalist|createElement\(.button.\)|b\.onclick=function|getElementById\(.ssid.\)\.value=ap\.ssid|点击下方任一名称即可自动填入' provision_service.cc   # 两套点选机制并存（AC-30）
grep -nE '保存失败，请重试|WiFi 配置成功，请确认设备是否已经连网|设备已重新进入配网模式|正在连接 WiFi|WiFi 连接失败：' provision_service.cc                       # 四色状态条（AC-22/23/24/28）
grep -nE '静默忽略|location\.reload' provision_service.cc                                    # 须为空（旧整页刷新/静默口径已废止）
grep -nE 'statusbar|kStatusMarker|BuildConfigPage|last_connect_error_|connecting_' provision_service.cc   # AC-19/AC-22 注入点

# 凭据接收上界与失败面（AC-37 / AC-3 / AC-33）
grep -nE 'kSsidMaxLen = 32|kPassMaxLen = 64|kBodyMaxLen = 1024|kStaMaxRetry = 5|kExitingTimeoutMs = 5000' provision_service.cc
grep -nE 'UrlDecode|FormValue|JsonEscape|StripScheme|charset=utf-8|kSaveFailHtml|400 Bad Request' provision_service.cc
grep -nE 'SaveWifiCredential|ConnectWifi\(\)|ESP_ERR_NOT_SUPPORTED|net->Init\(\)|sta_retry_count_ = 0|connecting_ = true' provision_service.cc   # AC-18/AC-33

# 出口时序前置与自愈守卫（AC-31 / AC-32③ / AC-36；控制流须配合代码审查）
grep -nE 'exiting_|exiting_timer_|StopConfigAp|kProvisionOk|xTimerCreate|xTimerStart|xTimerStop|xTimerDelete|OnExitingTimeout|ExitingTimerCb|ConnectWifi' provision_service.cc include/provision_service.h
grep -nE '退出配网|自愈' provision_service.cc
#   期望（流程序，非文件行号序）：首个 kNetworkUp 的 !exiting_ 分支内只有 net->StopConfigAp() + exiting_ = true + xTimerStart，
#         **不投** kProvisionOk；成功投递仅出现在 ① exiting_ 期间的 post-heal kNetworkUp 分支、② OnExitingTimeout 两条放行分支
#         （即「关热点 + 自愈」在流程上先于「切 Running」）；
#         exiting_ 期间的 kNetworkDown 分支直接 ConnectWifi() 且 return（不进 §4.1 的确定性/计数决策）；
#         OnExitingTimeout 内 IsUp() 命中 ⇒ 不调 ConnectWifi、直接投 kProvisionOk；析构内先 xTimerDelete 再 Exit()

# 呈现（AC-6 / AC-11 / AC-12）
grep -nE '配网模式：热点|WiFi Setup|"AP: "|"Open "|StripScheme|GetDisplay\(\)|Clear\(\)|DrawText|Refresh\(\)|kLineH|y = 120' provision_service.cc
grep -nE '启动模式: %s|配网模式|非配网模式|NeedsProvisioning|RequiresProvisioning' ../../../main/state/app_state_machine.cc     # AC-12 现状文案
grep -nE 'kFontScale|display_font|DrawText' ../../board_waveshare_amoled_175c/waveshare_display.cc | head     # AC-11①：矢量字体入口，无板级字形子集
grep -nE 'kDefaultApUrl|192\.168\.4\.1' ../../board_waveshare_amoled_175c/waveshare_network.cc                 # AC-11② 地址回落
grep -nE 'dirty_|while \(dirty_\)|refresh_running_' ../../board_qemu/qemu_display.cc                           # AC-11③ 送显不丢帧

# 手动重配网与跳过入口（P-4 / AC-6 观测量）
grep -nE 'kEnterProvision|kSkip' ../../../main/state/app_state_machine.cc
grep -nE '"prov"|"skip"|"ok"' ../../board_qemu/qemu_console_repl.cc

# 分层回归（AC-7 / AC-14 复跑，任何改动后必跑）
grep -rIn 'esp_wifi' ../../components/framework      # 须为空
```

## 5. 配置页行为验证（虚拟板；AC-17⑤ / AC-18 / AC-22 / AC-23 / AC-24 / AC-37 / TP-11、TP-21）

**前置**：§1 已构建默认 qemu 镜像 → `./gen_qemu_flash.sh` 生成空 NVS 镜像 → 按 §6 端口纪律启动（须带 `hostfwd=tcp::8088-:80`，否则配置页不可达）。

```bash
curl -s http://127.0.0.1:8088/            | grep -oE '<datalist|name="ssid"|maxlength="32"|maxlength="64"|XMLHttpRequest|刷新 WiFi 列表|保存并连接' | sort -u
curl -s 'http://127.0.0.1:8088/scan?t=1'  # 期望 {"aps":[{"ssid":"Xiaozhi-Demo-2G","rssi":-45,"authmode":3},…]}（3 条模拟 AP）
curl -s 'http://127.0.0.1:8088/status?t=1'  # 期望 {"connecting":false,"error":""}
curl -s -i -X POST -d 'ssid=&password=x' http://127.0.0.1:8088/save      # 期望 400 + 「配网失败，请重试」（Content-Type 带 charset=utf-8）
curl -s -X POST -d 'ssid=TestAp&password=12345678' http://127.0.0.1:8088/save | grep -oE '正在连接 WiFi|statusbar'   # 无「配网成功」字面（AC-18）
curl -s -o /dev/null -w '%{http_code}\n' -X POST -d "ssid=$(python3 -c 'print("a"*40)')&password=x" http://127.0.0.1:8088/save   # 期望 400（AC-37 越界不截断）
curl -s -o /dev/null -w '%{http_code}\n' http://127.0.0.1:8088/nonexist  # 通配路由下可观测返回码、不崩溃
```

- 期望后续日志序列：`凭据已保存，正在尝试连接 WiFi` → `ConnectWifi (simulated): 补投 kNetworkUp` → `WiFi 连接成功，关闭配置热点并进入自愈等待` → `stop config AP (simulated)` →（5s 内无 post-heal up 时）`退出配网自愈超时，但链路已就绪，直接切运行态` → `kProvisionEventBase::kProvisionOk` → `Provisioning -> …` → `[provision] 退出配网模式`。

## 6. 虚拟板运行与端到端（AC-2 / AC-6 / AC-8 / AC-9 / AC-35 / AC-16；UT-2）

**端口纪律**（AGENTS 约束）：用户实例占用 5555/5557，AI 自启只用 **5590–5599** 段的 telnet/串口；配置页宿主端口固定 **8088**（guest 80 经 hostfwd）。端口被占或实例卡 boot 无输出 ⇒ 记 `SKIPPED(env)`，不判 FAIL。

```bash
cd xiaozhi-esp32-embedded2
./gen_qemu_flash.sh
# 以工程既有 QEMU 启动方式运行（含 -nic user,hostfwd=tcp::8088-:80，串口/telnet 取 5590–5599 空闲端口；
# VS Code QEMU 任务或 run_qemu_*.sh 均可；AI 自启须在 tmux 会话内，命名见 AGENTS）
# 期望日志序列（空 NVS 首启）：
#   app: 启动模式: 配网模式
#   [provision] 配网模式：热点 "Xiaozhi-QEMU"，浏览器访问 http://127.0.0.1:8088
#   qemu-net: 配网态：保留链路（ip=…），不投递 kNetworkUp（不触发 WifiUp）      ← AC-35
#   （无 OTA 取址 / 无 WS 建连日志）                                          ← 配网态不连云端
# REPL 观测手动重配网与跳过（P-4）：prov → 回配网态；skip → 离线降级进运行入口态；ok → 确认
```

## 7. 真机（waveshare 1.75C）可选人工项（TP-4 / TP-10 / TP-14 / TP-17 / TP-20）

无真机时一律记 `SKIPPED`，**不判 FAIL、不伪造 PASS**。有人值守时按序观测：

1. 手机连 `Xiaozhi-<MAC 末两字节大写十六进制>` 开放热点 → 浏览器自动/手动开 `http://192.168.4.1` → 屏上三行指南（`WiFi Setup` / `AP: …` / `Open 192.168.4.1`）完整可见（AC-11，走框架矢量字体）。
2. 页面点选扫描列表与手输并存、填写过程中不被清空（AC-17 / AC-22 / AC-30）。
3. 错误密码提交 → **即时**红条「WiFi 连接失败：密码错误」（AC-19 / AC-27；不再经历 5 次重连 + 30s）。
4. 正确密码 → 退出配网后日志**不出现** `WifiUp -> WifiDown -> 永久失联`，STA 短暂断开后恢复、OTA/WS 可用（AC-31 运行级；与 `specs/specs/ota/` 的 F-5 门控前置观测同源）。
5. 退出配网后 30s 内**不出现** `sta connect timeout after 30000 ms` 误报（AC-32 运行级）。

## 8. 历史验证结果留档（不在本轮复跑，不得当作本轮结果引用）

- round 1~15（2026-09-17~09-21）：各轮双板构建 EXIT=0 与结构断言全 PASS；虚拟板实测过 `/scan` 三条模拟 JSON、`/save` 成功 → `kProvisionOk` → 退出序列、配网态无 STA 重连噪声；曾记真机板固件体积 `0xdcd40`（约 904KB / 1MB app 分区，round 1 时代）。**旧轮「默认板 = waveshare」的构建标签按 §1 现状口径重新理解**（偏差㉒）。
- round 15 UT-25：`XIAOZHI_BOARD=qemu idf.py reconfigure && idf.py build` 真实切板通过，验后恢复默认板（§1 纪律出处）。
- 未跑项：TP-4 / TP-10 / TP-14 / TP-17 / TP-20（真机可选）；C-2r3（QEMU 开关宏行为验证）当时标可选未实跑，现由 §1「构建产物配置头核对宏」覆盖为可达判据。

## 9. 已知环境偏差

- 宿主 QEMU 多实例并存时 5555/5557/8088 常被用户实例占用；AI 侧实例曾卡 boot 无输出（宿主环境劣化，与固件无关）⇒ 运行级判定受阻时记 `SKIPPED(env)`。
- 入库主 `sdkconfig` 中 `CONFIG_BOARD_QEMU_PROVISIONING` 现为未置位（§4.1 末注，tasks 未闭环节 V3 人工裁定）。
- `.gitignore` 中 `# sdkconfig` 为注释 ⇒ `sdkconfig` 确被跟踪，其取值改动会进 diff，切板验证后须恢复默认板配置。

## 变更记录

- 20261020_wifi-provisioning 迁移新建：命令自旧 `design.md` 测试计划（TP-1~TP-20）与旧 `spec.md`「验证手段口径」迁入并按现状重排；锚点按现码对齐（XHR 封装替代 `fetch`、`btn`/`submitBtn.disabled`、`启动模式:` 文案、`kTimeout` 分类投递、板级无 `EmitNetworkConnectFailed`、呈现走框架矢量字体）；构建口径按「默认板 = qemu」重述并固化真实切板纪律；本文件不承载符号定义（归 embedded2-api.md / data-model.md）。
