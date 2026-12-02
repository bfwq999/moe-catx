# quickstart.md — ambient-light 验证命令（单点真源）

> **状态：20261115_ambient-state-off 实现已交付（2026-11-15：只跟表情走——切出灭 `(0,0,0)`、启动不 push、清 `ClearEmotion` 死代码；ambient_light 统一入口 4/4 全绿 + `idf.py build` EXIT=0，证据见 `specs/changes/20261115_ambient-state-off/review/`）**，本清单为验证命令（批 1 RGB 命令恢复有效，`QS-CHA-07` 单值口径已作废）。通过证据＝统一入口**本次**退出码 0 + **本次**报告产物，二者缺一即视为未执行（工程 `AGENTS.md` 单元测试规范）。

```bash
cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-embedded2

# L1 统一入口（全量；验收只认全量退出码与本次报告）
./test/run_all_host_tests.sh
# 预期：退出码 0；build/test_reports/ 下新增本次 ambient_light.xml / .ctest.log

# AC-1~AC-4、AC-8 三分量校验、整组键读写、启动恢复、并发不拼接、MCP 指令获取（host 纯逻辑，测试名带 AC 号）
ctest --test-dir build/host_tests/ambient_light --output-on-failure

# AC-3/AC-6 三个独立分量键与零新增机制结构断言
grep -rn 'ambient_light_' main components                       # 只允许三个分量键命中
grep -rIn 'SendTyped.*(volume|brightness|ambient)' main components   # 数值类新增帧类型须为空（device_state 电量帧为既有）
grep -rIn 'settings' main/xiaozhi                              # 统一设置对象须为空
grep -rIn 'screen_brightness\|volume' main/xiaozhi              # 跨数值键混写须为空

# AC-5 颜色下发与亮灯触发（host 下发桩 + 无灯板降级；板级驱动落点结构断言）
grep -rn 'led_strip' components/board_moe                       # WS2812 驱动封装经 led_strip（RMT）落板级
grep -rn 'SetRgb' components/framework components/board_moe main   # 颜色下发接口链：框架抽象声明 + 板级实现 + 应用调用
ctest --test-dir build/host_tests/ambient_light --output-on-failure   # 含亮灯触发/降级派生用例（AC-5①~⑤：用户写入/表情色亮，状态切换/启动不亮）

# AC-2/AC-5 启动恢复与降级（组件级 QEMU UT，端口限 5590–5599、禁 5555/5557）
bash test/boot/run_boot_test.sh
```

服务端侧（本批零改动，仅验证复用链路未回归）：

```bash
cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-server
pytest tests/test_mcp_hello_tools.py -v
```

IP-1 跨单元断言（IT-1 `AmbientLightSettingIT`，已落 `test/ambient_light/test_ambient_light_setting_it.cc`，批 B3 增补⑧后随模块统一入口执行）：

```bash
ctest --test-dir build/host_tests/ambient_light --output-on-failure   # 含 ambient_light（AC 派生单测）与 ambient_light_setting_it（IP-1 断言①~⑧）
```

IP-2 跨单元断言（IT-2 `AmbientLightLightIT`，已落 `test/ambient_light/test_ambient_light_light_it.cc`，随统一入口执行，断言①~⑤）：

```bash
ctest --test-dir build/host_tests/ambient_light --output-on-failure   # 含 ambient_light_light_it（IP-2 断言①~⑤）
```

装配同构：写入/读取/启动恢复/仲裁路径复用生产同款状态对象与纯逻辑；真实存储门面、MCP 工具注册与硬件缝由 L2 启动链路（`bash test/boot/run_boot_test.sh`）承接；`led_strip` 硬件本体仅真机存在——真机灯效目视为条件项（见 `integration-test.md` 本期不做表）。声明见 `integration-test.md`。

**判定原则**：断言指向行为结果（完整三元组状态快照、三个键集合、回执字段、重启后真值、下发桩调用序列、并发不拼接），不以日志出现或源码关键词命中当通过证据。

**变更记录**
- 2026-11-06 实现回填：IT-1 落盘并入统一入口；结构断言按实现口径更新；全量 runner 与 `idf.py build` 已跑（证据见交付报告）。
- 20261106_split-device-settings 首轮建份：L1 统一入口、整组键结构断言、启动链路与服务端复用回归命令；本轮零执行、契约已冻结（2026-11-06）。
- `QS-CHA-07`（批 B3，2026-11-07）：亮度单值口径——**已作废（waived）**。
- `QS-CHA-08`（批 B3，2026-11-07）：批 1 命令恢复有效；新增 AC-5 下发与共存结构断言（`led_strip`/`SetRgb` 落点扫描）与 IP-2 待落说明；对端 `TC-CHA-08`。
- `QS-CHA-09`（2026-11-15，需求 ID `20261115_ambient-state-off`）：AC-5 注释由"共存"改为"亮灯触发"（用户写入 / 表情色亮、状态切换 / 启动不亮，断言①~⑤）；IP-2 断言①~⑤ 保持命令名、语义按 `TC-CHA-09` 回填（本轮命令不变、实跑待 ③ IMPLEMENT）；对端 `F-CHA-09` / `TC-CHA-09`。
- `QS-CHA-10`（2026-11-22，需求 ID `20261122_user-brightness-two-dimensions`）：**零改动核对**——验证命令与判定原则不受两维度改写影响（断言仍指向下发桩调用序列与状态快照，`not-lit` 标注属回执枚举非命令面）；ambient_light 统一入口 5/5 全绿已实跑回填；对端 `F-CHA-10` / `TC-CHA-10`。
