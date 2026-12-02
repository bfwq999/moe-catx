# quickstart.md — sound-volume 验证命令（单点真源）

> **状态：实现已落（2026-11-06 批 1 sound-volume），本清单为已验证命令**。通过证据＝统一入口**本次**退出码 0 + **本次**报告产物，二者缺一即视为未执行（工程 `AGENTS.md` 单元测试规范）。

```bash
cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-embedded2

# L1 统一入口（全量；验收只认全量退出码与本次报告）
./test/run_all_host_tests.sh
# 预期：退出码 0；build/test_reports/ 下新增本次 sound_volume.xml / .ctest.log

# AC-1~AC-5 取值校验、独立键读写、启动恢复、并发末值、硬件参数映射（host 纯逻辑，测试名带 AC 号）
ctest --test-dir build/host_tests/sound_volume --output-on-failure

# AC-3/AC-5/AC-6 沿用既有键与既有工具零改判（结构断言，实现后口径）
grep -rn 'device.set_volume\|device.get_volume' main                 # 两工具注册点须唯一（xiaozhi_app.cc）
grep -rn 'SetInt<int32_t>(sound_volume::kVolumeKey' main             # 键写入点须为既有单点
grep -rIn 'SendTyped.*(volume|brightness|ambient)' main components   # 数值类新增帧类型须为空（device_state 电量帧为既有，不属本批）
grep -rIn '"sound_volume"' main components                           # 另造同名持久化键须为空

# AC-2/AC-5 启动恢复与硬件生效（组件级 QEMU UT，端口限 5590–5599、禁 5555/5557）
bash test/boot/run_boot_test.sh
```

服务端侧（复用链路回归 + AC-8 / IP-2 程序化获取）：

```bash
cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-server
pytest tests/test_mcp_hello_tools.py -v          # 既有 MCP 链路回归（零改判）
pytest tests/test_device_volume_fetch.py -v      # AC-8 / IT-2 服务端程序化获取（T-7 先红 → T-8 落地转绿）
```

> **批 2 实际执行结果（2026-11-07，Python 3.10.20 / pytest 9.1.1）**：`test_device_volume_fetch.py` **10 passed**（IT-2 断言①~⑤ 全绿；先红证据＝T-7 落地时 collection 期 `ModuleNotFoundError: volume_fetch`）；`test_mcp_hello_tools.py` **11 passed**（零回归）。全量 `pytest tests` 282 passed / 3 failed——失败为存量问题与本批零交集（`test_db_migration` 期望版本集未随其他需求后续迁移更新、`test_clock_package_resolve`/`test_clock_package_import` 属 clock 域环境问题）。

IP-1 跨单元断言（IT-1 `VolumeSettingIT`，已落 `test/sound_volume/test_volume_setting_it.cc`，随模块统一入口执行）：

```bash
ctest --test-dir build/host_tests/sound_volume --output-on-failure   # 含 sound_volume（AC 派生单测）与 volume_setting_it（IP-1 断言①~⑦）
```

装配同构：写入/读取/启动恢复路径复用生产同款纯逻辑（`sound_volume::*`）；真实存储门面、工具注册表与编解码设备缝由 L2 启动链路（`bash test/boot/run_boot_test.sh`）承接。声明见 `integration-test.md`。

**判定原则**：断言指向行为结果（状态快照、存储键集合、硬件生效参数、回执字段、重启后真值、服务端下发帧与留存调用计数），不以日志出现或源码关键词命中当通过证据；真机听感本期不做，见 `integration-test.md` 本期不做表。

**变更记录**
- 2026-11-06 实现回填：IT-1 `VolumeSettingIT` 落 `test/sound_volume/test_volume_setting_it.cc` 并入统一入口；结构断言按实现口径更新（键写入单点 / 键字面量扫描）；D-CHA-03 口径回流见 `integration-test.md`。
- 20261106_split-device-settings 首轮建份：L1 统一入口、既有工具零改判结构断言、启动链路与服务端复用回归命令；本轮零执行、契约已冻结（2026-11-06）。
- `F-CHA-04` / `D-CHA-05`（批 2，2026-11-06）：新增 AC-8 / IP-2 服务端获取 pytest 命令（`test_device_volume_fetch.py`，待实现，先红后绿）；设备端命令不变。
- 2026-11-07 批 2 实现回填：IT-2 `TestDeviceVolumeFetchIT` 落 `tests/test_device_volume_fetch.py`（10 passed）并回填实际执行结果；获取封装落 `core/providers/tools/device_mcp/volume_fetch.py`（`fetch_device_volume`，经既有 `call_mcp_tool` 以 sanitize 名调用、线帧映射回 `device.get_volume`）。
