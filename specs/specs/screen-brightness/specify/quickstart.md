# quickstart.md — screen-brightness 验证命令（单点真源）

> **状态：实现已落（2026-11-06 批 1），本清单为已验证命令**。须在 CHK-1~3 / DEC-1~2 答复、契约冻结、实现落盘后才可执行；通过证据＝统一入口**本次**退出码 0 + **本次**报告产物，二者缺一即视为未执行（工程 `AGENTS.md` 单元测试规范）。

```bash
cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-embedded2

# L1 统一入口（全量；验收只认全量退出码与本次报告）
./test/run_all_host_tests.sh
# 预期：退出码 0；build/test_reports/ 下新增本次 screen_brightness.xml / .ctest.log

# AC-1~AC-4 取值校验、独立键读写、启动恢复、并发末值（host 纯逻辑，测试名带 AC 号）
ctest --test-dir build/host_tests/screen_brightness --output-on-failure

# AC-3/AC-6 独立键与零新增机制结构断言（键名随 DM-CHA-1 改为 brightness）
grep -rn '"brightness"' main components                 # NVS 键字面量（带引号限定）只允许本组件落点命中
grep -rIn 'SendTyped.*(volume|brightness|ambient)' main components   # 数值类新增帧类型须为空（device_state 电量帧为既有）
grep -rIn 'SendTyped.*(volume|brightness|ambient)' main components   # 数值类新增帧类型须为空（device_state 电量帧为既有）
grep -rIn 'settings' main/xiaozhi                      # 统一设置对象须为空

# AC-2/AC-5 启动恢复与板级降级（组件级 QEMU UT，端口限 5590–5599、禁 5555/5557）
bash test/boot/run_boot_test.sh
```

服务端侧（本批零改动，仅验证复用链路未回归）：

```bash
cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-server
pytest tests/test_mcp_hello_tools.py -v
```

IP-1 跨单元断言（IT-1 `BrightnessSettingIT`，已落 `test/screen_brightness/test_brightness_setting_it.cc`，随模块统一入口执行）：

```bash
ctest --test-dir build/host_tests/screen_brightness --output-on-failure   # 含 screen_brightness（AC 派生单测）与 screen_brightness_setting_it（IP-1 断言①~⑦）
```

装配同构：写入/读取/启动恢复路径复用生产同款状态对象与纯逻辑；真实存储门面、工具注册表与硬件缝由 L2 启动链路（`bash test/boot/run_boot_test.sh`）承接。声明见 `integration-test.md`。

**判定原则**：断言指向行为结果（状态快照、存储键集合、回执字段、重启后真值），不以日志出现或源码关键词命中当通过证据；真机目视亮度本期不做，见 `integration-test.md` 本期不做表。

**变更记录**
- 2026-11-06 实现回填：IT-1 落盘并入统一入口；结构断言按实现口径更新；全量 runner 与 `idf.py build` 已跑（证据见交付报告）。
- 20261106_split-device-settings 首轮建份：L1 统一入口、结构断言、启动链路与服务端复用回归命令；本轮零执行、契约已冻结（2026-11-06）。
