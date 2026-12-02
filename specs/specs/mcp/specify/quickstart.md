# quickstart.md — mcp 端到端验证指南（现状）

> **测试追溯指针**：本文件标注的 `TP-n` / `UT-n` 编号映射见 `integration-test.md` 末尾「旧 TP/UT → 新落点映射」表。

> 各 AC 的执行命令与环境纪律的**单一归宿**（spec.md 与 integration-test.md 均只留指针，不复制命令）。设备侧命令在工程根 `/home/leiyf/esp/xiaozhi-esp32-event-xiaozhi/xiaozhi-esp32-embedded2` 执行；服务端命令在 `.../xiaozhi-esp32-server` 执行。IDF 环境先 `. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'`（构建类）。

## 1. 宿主 host 门禁（设备侧核心，AC-2/4/5/6/7/8/10/12/13/14/20 · TP-6/5/6/7/11/13/14）

```bash
cd xiaozhi-esp32-embedded2
cmake -S test/mcp -B /tmp/mcp_host && cmake --build /tmp/mcp_host -j"$(nproc)" \
  && ctest --test-dir /tmp/mcp_host --output-on-failure          # 期望退出码 0；Unity FAIL 计数为 0
```
- 判定口径：断言一律指向**产出值**（响应 JSON 字段 / 工具名 / 错误码 / isError），禁止以过程日志作判据。
- 覆盖用例（现码 `test/mcp/test_mcp.cc` 10 项）：`test_initialize`(AC-4) / `test_tools_list`(AC-5/AC-13 裁剪) / `test_tools_call`(AC-6) / `test_unknown_method`+`test_unknown_tool`+`test_tool_exception`(AC-7) / `test_inactive_ignored`(AC-8) / `test_set_volume_tool`(AC-12 夹紧 150→100、30→30) / `test_serialize_tools_json`(AC-13 同源) / `test_serialize_tools_json_limits`(AC-14 空/超限返回空)。
- AC-20 补录健壮面（非 2.0/缺字段/通知/缺参）现由 `test_unknown_method` 邻近用例 + 代码审查双锚；如需运行级穷尽可在 `test/mcp` 追加喂非法信封/缺参报文断言无响应或标准错误（列 tasks 可测性候选）。

## 2. 固件构建主闸 + 回归（AC-1/3/9/10/12/19 · TP-1/20）

```bash
idf.py build                                   # 期望退出码 0，产出 build/embedded2.bin
# 既有宿主回归（不回归）：test/message、test/xiaozhi(2/2)、test/digital_human(13/13)
```

## 3. 结构断言组（静态扫描；符号真源见 xiaozhi-esp32-embedded2-api.md / xiaozhi-esp32-server-api.md / data-model.md）

```bash
cd xiaozhi-esp32-embedded2
# AC-1（UT-1 框架模块与登记）：
grep -nE "class McpServer|GetInstance" components/framework/mcp/include/mcp_server.h
grep -nE "mcp/mcp_tool.cc|mcp/mcp_server.cc|mcp/include" components/framework/CMakeLists.txt
grep -nE "cjson" components/framework/idf_component.yml components/framework/CMakeLists.txt
grep -nE "PRIV_REQUIRES.*esp_app_format" components/framework/CMakeLists.txt
# AC-2/AC-8（注册 + 激活入口）：
grep -nE "void AddTool|AddUserOnlyTool|void Activate|void Deactivate|bool active" components/framework/mcp/include/mcp_server.h
# AC-3（UT-7 对接通道 + 解耦）：
grep -nE "MessageChannel::Instance\(\)\.Send\(\"mcp\"" components/framework/mcp/mcp_server.cc       # 命中
grep -rnE "esp_websocket_client_connect|CreateClient|Application::GetInstance\(\)\.Send" components/framework/mcp  # 须为空
# AC-8（应用层 Connected→激活；订阅点在应用层，见偏差①=D1）：
grep -rnE "kConnected|McpServer::GetInstance\(\)\.Activate|OnMcpMessage|Subscribe\(\"mcp\"" main/xiaozhi
# AC-10（UT-16 host 可编译；ESP 符号仅现于门控段——门控段外扫描须空，见偏差③重述）：
grep -nE "esp_log|esp_app_desc|message_channel|freertos" components/framework/mcp/mcp_server.cc | grep -v "ifdef ESP_PLATFORM"  # 全部命中行须位于 #ifdef ESP_PLATFORM 段内（审查上下文）
# AC-12（UT-10 音量工具 + 落点 + NVS）：
grep -nE "device.set_volume|SetInt<int32_t>\(\"volume\"|GetInt<int32_t>\(\"volume\"|volume_restored_" main/xiaozhi/xiaozhi_app.cc
grep -nE "void SetVolume|void ApplyVolume|kDefaultVolume" components/framework/device/codec.h
grep -rnE "ApplyVolume|esp_codec_dev_set_out_vol|out_volume_scale_" components/board_moe/moe_codec.cc components/board_qemu/qemu_codec.cc
# AC-13/AC-14（TP-11/11 序列化 + provider 挂卸）：
grep -nE "SerializeToolsJson|kHelloToolsMaxJsonBytes|AddHelloProvider|RemoveHelloProvider" components/framework/mcp/mcp_server.cc components/framework/mcp/include/mcp_server.h
grep -nE "AddHelloProvider|RemoveHelloProvider" components/framework/message/include/message_channel.h   # provider 抽象在位（transport 契约）
# AC-20（UT-15 健壮性，审查 mcp_server.cc ParseMessage/DoToolCall）：
grep -nE "jsonrpc|notifications/|Method not implemented|Unknown tool|Missing valid argument" components/framework/mcp/mcp_server.cc
```
- 判定口径：断言以 grep 命中计数与「须为空/须在门控段内」扫描为准；控制流类（未激活忽略、门控段范围、顺序保证）以代码审查双锚，不接受人工目视关键词。

## 4. 服务端门禁（AC-15/16/17/18 · TP-3/9/14/15）

```bash
cd xiaozhi-esp32-server
python -m pytest tests/test_mcp_hello_tools.py -q      # 期望退出码 0
python -m pytest -q                                    # 全量不回归（历史 141 passed 留档，见 xiaozhi-esp32-server-api §4 观察项）
grep -nE "class DeviceMcpToolCache|def normalize_reported_tools" core/providers/tools/device_mcp/mcp_tool_cache.py
grep -nE "def adopt_tools" core/providers/tools/device_mcp/mcp_client.py
grep -nE "mcp_tools|DeviceMcpToolCache|adopt_tools" core/handle/helloHandle.py
grep -nE "^class MCPClient" core/providers/tools/device_mcp/mcp_handler.py  # 须空（单一事实源在 mcp_client.py，偏差③=D9-A）
```
- 覆盖（历史轮 pytest）：① 上报⇒缓存+就绪+不发 initialize；② 覆写不残留；③ 二次不带⇒adopt 缓存不发 initialize；④ 全新设备不带⇒发 initialize；⑤ device-id 缺失回落 session_id；⑥ 字段存在性协商（空 list/非 list/缺失）。

## 5. 契约样例比对（AC-17③ · UT-18）

- `specs/specs/mcp/artifacts/hello-mcp-tools-example.json`（`mcp_tools` 元素 name/description/inputSchema）与 `specs/specs/mcp/artifacts/mcp-protocol-example.json`（tools/list 响应元素）字段集合一致。
- 已知陈旧（观察项，不改判据）：样例 `serverInfo.name` 示例 `"waveshare-amoled-175c"`（现码固定 `"xiaozhi"`，偏差②）、未注册工具文案示例 `"Tool not found"`（现码 `"Unknown tool"`，偏差⑤）；样例为契约示意非判据。

## 6. 虚拟板运行验证（条件项：AC-11/AC-12 运行侧/AC-19 冒烟 · TP-19/17/18）

**前置**：服务端可达 + 空闲 QEMU 实例（AI 自启只用 **5590–5599** 段，禁占用户 5555/5557，AGENTS 端口纪律）。
```
期望日志序列：MCP 通道装配（mcp 订阅建立）→ 连接建立即激活（无 hello 等待）
→ 服务端 tools/list 返回已注册工具（含 device.set_volume）
→ hello 携带 mcp_tools、服务端日志「客户端经 hello 上报 MCP 工具 N 个，跳过 initialize/tools/list」
→ 调 device.set_volume 后日志见持久化音量恢复/落点
```
- 不可达判定：服务端不可达 / 实例卡 boot 无输出时记 `SKIPPED(server-unreachable 或 environment-flaky)` 于 `.loop-state.json`，**不判 FAIL、不伪造 PASS**。2026-10-17/18 各轮运行项均因此 SKIPPED（本环境无可联调服务端实例）。

## 7. L2 启动链路（条件项：AC-9/AC-19 · UT-2）

```bash
cd xiaozhi-esp32-embedded2 && test/boot/run_boot_test.sh   # 12 项断言：零 abort / 零复位循环 / 单轮启动 …
```
- 2026-10-18 轮：10/12 PASS，2 项数字人渲染断言 FAIL 为**既有遗留**（与 2026-10-16 记录同一两项、与 MCP 轮零交集，见 review 与 transport tasks 说明）；provider 挂 Activate/Deactivate 不触碰启动链路。WSL 宿主 QEMU 易劣化（卡 boot / signal 11），环境不满足时记 `SKIPPED(environment-flaky)`。

## 变更记录

- 20261020_mcp 迁移新建：命令自旧 `spec.md`（各 AC 验证方法）+ `tasks.md`（V1~V14）迁入；AC-10 判据按现码重述为门控段外扫描（偏差③）；AC-20 补录健壮性审查判据（UT-15）；运行级/L2 条件项纪律与 SKIPPED 口径照 ota 样板归本节。
