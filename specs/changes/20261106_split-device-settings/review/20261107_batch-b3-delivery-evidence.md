# 批 B3 交付证据快照 — ambient-light（WS2812 硬件生效 + 状态灯共存 + MCP 指令获取写实）

> 需求：`20261106_split-device-settings` · 批 B3（2026-11-07）。本快照随 implement 阶段 C 归档落盘（tasks 分节与 loop-state 删除前留证，过程数据不留痕、任务历史查 git）。

## 交付物清单

| 类别 | 内容 |
| --- | --- |
| framework（跨组件登记） | `components/framework/device/lamp.h`：`LampDevice::SetRgb(r,g,b)` 带默认实现返回 false（DEC-4）；spec/design 已登记 |
| board_moe（跨组件登记） | `moe_rgb.cc` + `include/moe_devices.h`（`RgbLedDevice`，led_strip RMT：GPIO43、GRB、`BOARD_RGB_LED_COUNT=1`）+ `moe_board.cc`（聚合 + `GetLamp()`）+ `config.h` + `CMakeLists.txt` + `idf_component.yml`（`espressif/led_strip ~3.0.2`）；spec 已登记（RGB 行升格 + 依赖表） |
| ambient_light | `ambient_light_light.{h,cc}`：`AmbientLightController` 共存仲裁单点（DEC-5）+ `SessionOccupied` + `LightOutcome` 四态（DEC-6）+ `AmbientLightSink` 缝；`main/CMakeLists.txt` 注册 |
| 接线 | `main/xiaozhi/xiaozhi_app.{h,cc}`：set 工具经仲裁下发 + 回执标注（` (light=applied/held:session/no-lamp/failed)`）；订阅 `kMainStateChanged`（回空闲补发恰一次）；启动恢复补发（板级就绪后按恢复值幂等一次）；`light_mutex_` 单写入者串行化 |
| 测试 | `test_ambient_light_light.cc`（AC-5 派生 8 例）、`test_ambient_light_light_it.cc`（IT-2 断言①~⑤）、`test_ambient_light_setting_it.cc`（IT-1 断言①~⑧增补，⑧走真实 `McpServer::OnMessage` JSON-RPC `tools/call` 链） |
| 文档 | 六份规格冻结修订（spec/design/data-model/api/integration-test/quickstart）+ checklists 分节删除 + integration-test 回填 IT-2 测试类 |

## 任务 → AC → 证据映射

| 任务 | 回链 | 证据（本次实跑） |
| --- | --- | --- |
| T9 framework LampDevice 扩 SetRgb | AC-5② | `idf.py build` 退出码 0（2026-11-07）；QEMU/175c 板未覆写 ⇒ 默认 false 降级 |
| T10 仲裁纯逻辑 + AC-5 单测 | AC-5①②③④⑤ | `ctest ambient_light_light` 8/8 PASS（`build/test_reports/ambient_light.xml` 本次产物） |
| T11 board_moe RgbLedDevice | AC-5（硬件落点） | `idf.py build` 退出码 0；结构断言：`led_strip` 落 board_moe、`SetRgb` 链 framework→board_moe→main 三落点 |
| T12 XiaozhiApp 接线 | AC-5①④ / AC-8 | `idf.py build` 退出码 0；回执标注四态与 DEC-6 一致；单写入者互斥 |
| T13 IT-1⑧ + IT-2 落地回填 | AC-8 / IP-1⑧ / IP-2①~⑤ | `ctest ambient_light_setting_it` 9/9、`ambient_light_light_it` 5/5 PASS；`integration-test.md` 已回填测试类名 |
| T14 全量验证 | AC-1~AC-8 / SC-1 | ① `./test/run_all_host_tests.sh` 全量：15 模块 14 过（**clock 为既有失败** `clock_pack_roundtrip`，与本批零触碰域，同批 1 基线）；② `idf.py build` 退出码 0；③ `bash test/boot/run_boot_test.sh`：启动核心断言全过（零 abort/单轮启动/Booting→运行入口态/PSRAM/OTA/零任务创建失败），主题加载与数字人就绪 2 项为**既有在途改动域失败**（与 2026-11-06 批 1 lastVerify 记录同签名，clock 主题横纹修复在途）；④ 服务端零改动回归 `pytest tests/test_mcp_hello_tools.py` **11 passed**（conda esp 环境）；⑤ 结构断言：`ambient_light_` 键仅三分量键、`SendTyped.*(volume|brightness|ambient)` 空、`settings` 统一对象无 |

## AC 覆盖做差（spec.md 全量 AC-1~AC-8）

| AC | 判定 | 守护用例（grep 可定位） |
| --- | --- | --- |
| AC-1 | 覆盖 | `test_AC1_*` + IT-1①④ |
| AC-2 | 覆盖 | `test_AC2_*` + IT-1②③ |
| AC-3 | 覆盖 | `test_AC3_*` ×2 + IT-1②⑦ |
| AC-4 | 覆盖 | `test_AC4_*` + IT-1⑤ |
| AC-5 | 覆盖 | `test_AC5_*` ×8 + IT-2①~⑤（真机灯效目视＝条件项，本期不做表登记） |
| AC-6 | 覆盖 | `test_AC6_*` + IT-1⑦ + 结构断言 + server 回归 11 passed |
| AC-7 | 覆盖 | `test_AC7_*` + 本次对账：AC-1~AC-8 均有带号用例 |
| AC-8 | 覆盖 | `test_AC8_IP1_8_*` ×2（真实 JSON-RPC `tools/call` 分发链） |

缺口四分类：**missing 0 / partial 0 / contradicts 0 / unrequested 0**；waived：真机灯效目视（依赖真机，升级条件见 integration-test.md 本期不做表）、整机多灯珠灯效（待 BOM，`BOARD_RGB_LED_COUNT` 只改配置）。

## 覆盖面统计

- AC：8/8 做差核验；集成点：IP-1/IP-2 共 13 条断言全落地；IT 测试类回填：IT-1（增补⑧）+ IT-2（新落）。
- 基线核对：`xiaozhi-esp32-embedded2/AGENTS.md` 工程特有条款（依赖方向/声明分离/裸名引用/可测性抽纯函数/L1 统一入口/QEMU 端口纪律）逐条不违；跨工程基线（CB）小节三个子工程均未设立（I-5 豁免口径，不阻塞）。
- 修复循环：单元测试失败 3 次（聚合括号初始化 C++17 兼容 ×2、无灯板+会话态期望值仲裁优先级 ×1、⑧ 装配捕获错位 ×1——均测试侧装配错误，生产码零改判），≤5 次上限内收敛。
- 平台配置（vp-config）：不适用（design.md §1 已声明零平台配置要素）。
