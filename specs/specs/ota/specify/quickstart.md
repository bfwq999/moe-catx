# quickstart.md — ota 公共·可运行端到端验证

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./quickstart.md` 平移；历史看 git。）

> 各 AC/TP 的执行命令与环境纪律的**单一归宿**（spec/testpoints 只留指针，不复制命令）。所有命令在工程根（`/home/leiyf/esp/xiaozhi-esp32-event-xiaozhi`）执行；IDF 环境先 `. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'`。

## 1. 构建主闸（AC-6 / TP-1、TP-9、TP-14）

```bash
cd xiaozhi-esp32-embedded2 && idf.py build          # 期望退出码 0，产出 build/embedded2.bin
```

## 2. 配置生效（AC-1 / TP-2、TP-4）

```bash
grep -nE '^CONFIG_OTA_URL=' xiaozhi-esp32-embedded2/sdkconfig        # 命中即配置参与编译
grep -nE 'config OTA_URL' xiaozhi-esp32-embedded2/main/Kconfig.projbuild
grep -rnE 'ST7789|ESP32_S3|GPIO_NUM_|board_' xiaozhi-esp32-embedded2/main/Kconfig.projbuild   # 须为空（framework AC-12 联动，TP-4）
```

## 3. 结构断言组（静态扫描类 AC 判据命令；符号真源见 xiaozhi-esp32-embedded2-api.md / data-model.md）

```bash
cd xiaozhi-esp32-embedded2/main/ota
# AC-1/2/4（TP-3 旧首轮组 + TP-10 回归项）：
grep -nE 'CONFIG_OTA_URL|esp_app_get_description\(\)->version' ota_service.cc
grep -rnE 'api\.xiaozhi\.me|device\.xiaozhi\.me|kFallbackWebSocketUrl|kFirmwareVersion|"1\.0\.0"' .   # 须为空
# AC-3（cJSON 解析）+ TP-14（异常路径审查）：
grep -nE 'cJSON_Parse|cJSON_GetObjectItemCaseSensitive|ESP_LOGE' ota_service.cc
grep -nE 'ReadQuoted|FindFieldInObject' ota_service.cc            # 须为空（手写提取已删，偏差②）
grep -nE 'cjson' ../idf_component.yml ../CMakeLists.txt           # 组件登记 + REQUIRES
# AC-2/AC-18/TP-15（请求契约，POST + header）：
grep -nE 'Device-Id|Client-Id|Device-Version|SetMethod|POST|SetBody' ota_service.cc
# AC-5：客户端创建失败/请求失败两分支 ESP_LOGE 在位（审查 ota_service.cc FetchOtaConfig）
# AC-12/13/14（TP-10）：
grep -nE 'kOtaRetryBaseDelayMs|kOtaRetryMaxDelayMs|vTaskDelay' ota_service.cc   # 常量 1000/30000、退避点在循环内
grep -nE 'ota_running_|ClaimOtaTask|ReleaseOtaTask|exchange' include/ota_service.h ota_service.cc
# AC-15（TP-12/13，装配点唯一 + 顺序）：
grep -nE 'MessageChannel|make_unique' ota_service.cc               # 两点均在 ws.Start 调用之前（代码审查顺序）
grep -rnE 'WebsocketTransport|xiaozhi::Transport' ../xiaozhi ../application.cc  # 须为空
# AC-16（TP-16）：
grep -nE 'no_voice_time|close_connection_no_voice_time|voice_timeout_ms_' ota_service.cc include/ota_service.h
# AC-17（TP-17）：
grep -nE 'binding|bound|SetBound|kBindStateSynced' ota_service.cc  # 字段缺失不动作路径审查
```

- 判定口径：断言以 grep 命中计数与「须为空」扫描为准；控制流类（早退、顺序、缺失不动作）以代码审查双锚，不接受人工目视关键词。
- F-5（AC-8~11 / TP-5~8）**未落地**，本节不提供其判据命令；落地后须补：`armed_`/`Enter`/`Exit`/`kStateEventBase` 订阅与 `WebSocketService::Stop` 调用点断言。

## 4. 宿主机测试

当前**无** host 用例（内部三函数依赖 ESP/cJSON 类型不可独立编译，见 plan.md §4 说明项）。改进候选：解析/URL 拼装抽纯逻辑后走 ctest（参照 xiaozhi-service `test/xiaozhi` 模式）。

## 5. 虚拟板运行验证（条件项：AC-12/13 运行级 / TP-11）

**前置**：空闲 QEMU 实例（用户侧 5555/5557 占用中；AI 自启只用 **5590–5599** 段，AGENTS 端口纪律）；观察「服务端不可达」场景无需服务端在线，反需**断开着陆点**（如 `CONFIG_OTA_URL` 指向不可达端口或拔网线）。

```bash
# 期望日志序列：
#   W ...: ota 第 1 次取址失败，1000 ms 后重试
#   W ...: ota 第 2 次取址失败，2000 ms 后重试
#   W ...: ota 第 3 次取址失败，4000 ms 后重试 ...（间隔递增、封顶 30s，重试期间无任何 WS 建连日志）
# 服务端恢复后：取得 url → 装配传输 → FW-WS connecting/connected
```

- 不可达判定：环境不满足（端口被占 / 实例卡 boot 无输出）时记 `SKIPPED(env)` 于 `.loop-state.json`，**不判 FAIL、不伪造 PASS**。2026-09-27 轮即因此 BLOCKED，为本组件唯一待补运行项。

## 6. 已知环境偏差

- 宿主 QEMU 多实例并存时 5555/5557/8088 常被用户实例占用，AI 侧实例曾卡 boot 无输出（宿主环境劣化，与固件无关）。
- 服务端地址默认私有部署 `192.168.1.3:8003`；AC-16/17 的字段下发依赖该服务端版本。

## 变更记录

- 20261020_ota 迁移新建：命令自旧 `design.md` §6/§9.4/§10.4（TP-1~TP-14）迁入并按 20261020_ota 对齐口径新增 TP-15~17 断言；F-5 未落地项不提供判据。

## 工程约束（自 spec.md「工程约束（构建/验证纪律）」迁入，20261028_specs-rewrite）

- **配置分层红线**：服务端地址配置为板级无关的项目级配置（所有板共用一项）；主工程不得承载任何板特有参数（framework AC-12 修订口径，联动 AC-7）。
- **依赖方向**：装配所需类型经 主工程→框架 方向可达，不得下沉业务语义进框架（embedded2 AGENTS 红线；transport/xiaozhi-service 组件同源约束）。
- **范围边界（非目标）**：固件下载与升级刷写本身、WebSocket 传输层契约（websocket2 组件）、配网与凭据（wifi-provisioning 组件）、会话协议（xiaozhi-service 组件）均不在本组件范围。
- 变更记录：
  - 20261020_ota 新增（原范围章节 + framework 联动，2026-09-18）
