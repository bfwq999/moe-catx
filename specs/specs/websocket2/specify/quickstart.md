# quickstart.md — websocket2 端到端验证命令（WebSocket 传输层 · embedded2 framework）

> **测试追溯指针**：本文件命令沿用旧 `UT-n`/`TP-n` 编号锚点，旧编号 → 新落点映射见 `./integration-test.md` 末尾映射表（单元测试已改为从 spec.md 各 AC 就地派生，不另立用例清单）。

> 各 AC/IT 的执行命令与环境纪律的**单一归宿**（integration-test.md 不复制命令）。所有命令在工程根（`/home/leiyf/esp/xiaozhi-esp32-event-xiaozhi`）执行；IDF 环境先 `. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'`。符号真源见 `xiaozhi-esp32-embedded2-api.md` / `data-model.md`。

## 1. 构建主闸（AC-8 / AC-13 · UT-1）

```bash
cd xiaozhi-esp32-embedded2
idf.py build
# 通过判据：退出码 0，无 error；分区表打印 app 剩余空间（2026-10-18 基线：app 剩 56%）
```

## 2. 板级构建与网络接口暴露（AC-1 / AC-18 · UT-2 / UT-15）

```bash
# UT-2（AC-1 QEMU 板扩展点）
cd xiaozhi-esp32-embedded2
grep -n "GetNetworkInterface" components/framework/device/include/device/network_device.h
# 期望：扩展点声明行命中（virtual EspNetwork *GetNetworkInterface() { return nullptr; } —— 默认空）
grep -n "GetNetworkInterface\|EspNetwork esp_network_" components/board_qemu/include/board/network_device.h
# 期望：板级覆写命中（return &esp_network_;）+ 成员 EspNetwork esp_network_; 命中
grep -n "esp-ml307" components/board_qemu/idf_component.yml components/board_qemu/CMakeLists.txt
# 期望：依赖声明命中（esp-ml307）

# UT-15（AC-18 WiFi 板同构 + 该板构建）
grep -n "GetNetworkInterface\|EspNetwork" components/board_waveshare_amoled_175c/include/board/network_device.h
# 期望：同构覆写命中
grep -n "esp-ml307" components/board_waveshare_amoled_175c/idf_component.yml components/board_waveshare_amoled_175c/CMakeLists.txt
# 期望：依赖声明命中
idf.py -B build_waveshare_amoled_175c -DSDKCONFIG_DEFAULTS="sdkconfig.waveshare_amoled_175c.defaults" build
# 期望：退出码 0（或按该板既有构建脚本；见子工程 AGENTS.md）
```

## 3. 结构断言组（TP-2~TP-14、TP-16、TP-18；符号锚点见 xiaozhi-esp32-embedded2-api.md / data-model.md）

```bash
cd xiaozhi-esp32-embedded2

# UT-3（AC-9 / AC-2 服务归属与应用侧瘦身）
ls components/framework/ws/include/ws_service.h components/framework/ws/ws_service.cc
# 期望：两文件存在（声明在对外头目录、实现在模块根——布局约束）
grep -rn "WebSocketTransport\|websocket_client" main components/board_qemu components/board_waveshare_amoled_175c 2>/dev/null | grep -v Binary
# 期望：返回空（应用/板级无自建传输客户端符号）

# UT-4（AC-10 / AC-15 / AC-7 启动入口契约：无独立配置入口、签名两参数、末尾起连、框架不读存储）
grep -rn "SetConfig\|set_config" components/framework/ws/ | grep -v Binary
# 期望：返回空（独立配置入口符号全工程为空）
grep -n "void Start" components/framework/ws/include/ws_service.h
# 期望：启动签名命中（两参数：网络接口 + 配置）
grep -n "NVS\|nvs_open\|Preferences\|settings" components/framework/ws/ws_service.cc
# 期望：返回空（框架不读持久化存储）
grep -n "empty()" components/framework/ws/ws_service.cc
# 期望：空地址告警早退分支命中

# UT-5（AC-15 幂等护栏：四处创建全在 !started_ 护栏内）
grep -n -A2 "started_" components/framework/ws/ws_service.cc
# 期望：esp_timer_create / esp_timer_start / event_bus 订阅 / xTaskCreate 四处创建点均位于 !started_ 分支内

# UT-6（AC-16 连接投递动作共用：三处调用同一动作）
grep -n "xTaskNotify\|NotifyConnect\|RequestConnect" components/framework/ws/ws_service.cc
# 期望：显式起连入口 / 链路就绪分支 / 重连定时器回调三处命中 ≥3

# UT-7（AC-17 启动调用点收敛：应用主入口无调用、唯一调用点在非空地址分支后）
grep -rn "WebSocketService\|ws::Service\|GetWebSocketService" main/xiaozhi/xiaozhi_app.cc main/xiaozhi/xiaozhi_protocol.cc 2>/dev/null | grep -v Binary
# 期望：返回空（应用主入口不取用/不启动服务）
grep -n -B3 "ws_service" components/../main/ota/ota_config.cc main/ota/*.cc 2>/dev/null | grep -A3 -B3 "Start"
# 期望：唯一启动调用点位于"取得非空地址"分支之后

# UT-8（AC-5 保活与退避：Ping 控制帧 + 1000→2000→…≤30000ms + 锁外阻塞）
grep -n "WS_EVT_PING\|SendPing\|Ping()" components/framework/ws/ws_service.cc
# 期望：保活分支命中（控制帧 Ping，非 JSON 心跳）
grep -n "1000\|30000\|backoff" components/framework/ws/ws_service.cc
# 期望：退避基数/封顶/翻倍命中
grep -n -B2 -A2 "std::lock_guard\|std::unique_lock" components/framework/ws/ws_service.cc
# 期望：持锁段内无握手/关闭等阻塞调用（人工核对锁范围）

# UT-9（AC-14 失败分支：错误事件 + 退避排定 + 自动重连判定）
grep -n -A4 "OnConnected\|OnDisconnected\|OnError" components/framework/ws/ws_service.cc | grep -E "Emit|Publish|backoff|ScheduleReconnect|auto_reconnect"
# 期望：失败分支命中"错误事件投递 + 退避排定点"；auto_reconnect 判定在锁内读取、排定在锁外

# UT-10（AC-6 / AC-11 业务语义零命中与事件边界）
grep -rn "hello\|opus\|emotion\|theme" components/framework/ws/ | grep -v Binary
# 期望：返回空（无会话协商/音频协议/表情业务语义）
grep -rn "kCloudUp\|kCloudDown\|cloud_up\|cloud_down" components/framework/ws/ | grep -v Binary
# 期望：返回空（框架无应用域事件符号）

# UT-11（AC-4 / AC-12 / AC-20 C 轴翻译点与触发条件；判据按"投递语句"而非关键词，偏差②）
grep -n "Emit\|Publish\|SendEvent" main/xiaozhi/xiaozhi_app.cc | grep -iE "cloud|session"
# 期望：返回空（应用主入口无云端轴事件投递语句；注释文本命中不作反证）
grep -n "kCloudUp\|kCloudDown" main/xiaozhi/xiaozhi_protocol.cc
# 期望：投递点命中 ≥3 处、三类（发起协商 / 协商成功 / 回落）
grep -n "kCloudUp\|kCloudDown" main/state/app_net_state.cc
# 期望：派生点命中（C 轴参与派生"已连接"态）

# UT-12（AC-22 连接执行上下文与失败留痕）
grep -n -A6 "ConnectTask\|xTaskCreate" components/framework/ws/ws_service.cc
# 期望：任务体循环仅做"等通知 + 执行连接"；任务创建失败分支含 ESP_LOGE 且不置 started_

# UT-13（AC-23 握手头契约）
grep -n "Authorization\|Bearer\|Protocol\|Device-Id\|Client-Id" components/framework/ws/ws_service.cc
# 期望：四类头设置点命中（令牌补 Bearer 前缀；设备 id 取 MAC、有线失败回退无线）

# UT-14（AC-24 日志节流）
grep -n "ESP_LOGD\|ESP_LOGI" components/framework/ws/ws_service.cc | grep -iE "recv|text|binary"
# 期望：下行文本帧日志为 ESP_LOGD；二进制分支不逐帧打印；截断缓冲/长度常量命中

# UT-16（AC-21 结构段 6 项：vendor 副本失败路径）
grep -n "override_path" components/board_qemu/idf_component.yml
# 期望：命中 ../78__esp-ml307（vendor 覆盖路径；目录名现状口径见偏差⑤）
grep -n -B2 -A2 "shutdown\|closesocket\|close(" components/78__esp-ml307/src/esp_tcp.cc
# 期望：shutdown 先于 close（实测顺序 110<111 行）
grep -n "SO_RCVTIMEO" components/78__esp-ml307/src/esp_tcp.cc
# 期望：接收超时命中（收数循环可周期检查退出）
grep -n "8192" components/78__esp-ml307/src/web_socket.cc
# 期望：接收任务栈深 ≥8192 命中
grep -c "CloseTransport()" components/78__esp-ml307/src/web_socket.cc
# 期望：≥5（4 处握手失败分支 + 1 处正常关闭）
grep -rn "esp_ml307\|ml307" components/esp-ml307/ --include="*.cc" --include="*.h" -l | xargs git -C xiaozhi-esp32-embedded2 diff --stat -- 2>/dev/null
# 期望：受管目录无未提交改动（一律不就地改）

# UT-18（AC-7 / AC-14 / AC-21 早退不重试 + 收数空闲不误断）
grep -n -B2 -A6 "ETIMEDOUT\|EAGAIN\|EWOULDBLOCK" components/78__esp-ml307/src/web_socket.cc
# 期望：收数空闲三态按非致命处理（不触发断开/错误事件；lwIP 的 ETIMEDOUT 同列，偏差⑧）
grep -n "no_url\|no_interface\|already\|已连接\|kConnected" components/framework/ws/ws_service.cc
# 期望：仅"无地址/无接口/已连接"三类早退不排定重连
```

## 4. vendor 失败路径运行级（AC-21 运行段 · UT-17；**条件项**）

前置：镜像须基于当前源码重新合成（vendor 副本改动后**必须**重建，否则 QEMU 跑的是旧镜像——实测教训）。

```bash
cd xiaozhi-esp32-scripts
./gen_qemu_flash.sh ../xiaozhi-esp32-embedded2/build/xiaozhi.bin
# 期望：生成 build/flash_image.bin（成功日志：合成偏移与大小）
cd ../xiaozhi-esp32-embedded2
qemu-system-xtensa -M esp32s3 ... -serial tcp::5590,server -serial tcp::5597,server
# 端口纪律：AI 自起 QEMU 严禁占用用户端口 5555/5557，改用 5590–5599 段
# 期望：正常启动并自动建连（日志见 §6）；此时制造服务端不可用窗口（停服务端）≥5 次失败后恢复，
# 期望：恢复后 ≤60s 内自动重连成功（服务端日志出现该设备 id 连接与协商消息）
# 期望：全过程 "Failed to wait for receive task exit" 出现 0 次
```

> **AC-19（F-4 显式停止与使能门控 / TP-21~TP-22）未落地，本节不提供其判据命令**——AC-19 落地后在 spec F-4 补目标判据，并同步解除 `specs/specs/ota/` F-5 门控的阻塞。

## 5. 宿主机测试

当前**无** host 用例（本模块与 FreeRTOS / 互斥锁 / 传输栈类型强耦合，不可独立编译，见 design.md §4 说明项）。改进候选：退避计算 / 握手头拼装 / 令牌前缀补全抽零依赖纯逻辑后走 ctest（参照 xiaozhi-service `test/xiaozhi` 模式）。

## 6. 运行级期望日志序列（AC-3 / AC-8 / AC-14 / AC-18 / AC-21 运行段 · UT-19；**条件项**）

前置：QEMU 实例（自起用 5590–5599 段端口，禁占 5555/5557）+ 可控/可停服务端（服务端归 `xiaozhi-esp32-server`，会话契约见 `specs/specs/xiaozhi-service/`）；服务端地址由 `specs/specs/ota/` 的构建期配置项决定。

```bash
# 期望序列（monitor 输出，标签以现码为准——首轮文案已废止，见偏差③）：
# I (xxx) FW-WS: ws service start              # 启动（链路就绪 + 已取址）
# I (xxx) FW-WS: connecting to ws://...        # 建连尝试
# I (xxx) FW-WS: websocket connected           # 建连成功
# I (xxx) FW-WS: connection closed             # 服务端停 ⇒ 断开
# I (xxx) FW-WS: reconnect in 1000ms           # 退避排定（1s→2s→4s…封顶 30s）
# E (xxx) FW-WS: connect failed (code=...)     # 首连失败分支错误事件（AC-14）
# 链路断开（停 QEMU 网络适配器）：
# W (xxx) FW-WS: link down, force close        # 强制关闭 + 禁自动重连，其后无 reconnect 日志（AC-3/AC-8）
# AC-21 段：连续 ≥5 次建连失败 → 恢复服务端 → ≤60s 内 connected；全程无 "Failed to wait for receive task exit"
```

> 环境不满足（无实例/无服务端/镜像未重合成）时按 spec 验收原则记 `SKIPPED`，不判 FAIL、不伪造 PASS。

## 7. 常见坑（实测教训）

- **vendor 目录名**：`78__esp-ml307`（与受管组件同名，CMake 短名别名才不失配）；`override_path` 从**板组件**的 `idf_component.yml` 指入（偏差⑤）。
- **改源码后必须重合成镜像**：`gen_qemu_flash.sh` 只打包 `build/xiaozhi.bin`，不自动触发 `idf.py build`（§4 前置）。
- **日志文案以现码为准**：首轮文案口径已废止，勿按旧台账原文匹配日志（偏差③）。

---

## 变更记录

- 20261020_websocket2 新增：命令自旧 `specs/websocket2/spec.md` 各 AC 内联判据与 `design.md` §6 测试计划收拢为单一归宿；并按 20261020_websocket2 对齐口径修正三处路径（`main/ota/`、`components/78__esp-ml307/`）；补录 UT-12~UT-14 与 UT-16~UT-18 的判据命令。
- 20261028_specs-rewrite 结构重写：自 `plan/quickstart.md` 迁入 specify/，所有命令一字未改；仅改文件名引用（`embedded2-api.md` → `xiaozhi-esp32-embedded2-api.md`、`plan.md` → `design.md`、`plan/unittest.md` 指针 → `./integration-test.md` 映射表）。
