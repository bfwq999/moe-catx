# 交付证据快照：20261106_split-device-settings（tasks→AC→证据）

> 快照于 2026-11-07 交付归档前落盘（归档动作④：删 tasks 分节与 loop-state 前取证）。
> 任务历史查 git；本快照覆盖批 1（三组件 T-1~T-6）与批 2（sound-volume T-7/T-8）。

## 批 1 · xiaozhi-esp32-embedded2（三组件，2026-11-06 交付）

验证口径（三组件同）：`./test/run_all_host_tests.sh` 全量 host 测试 15 模块 14 过（clock 既有失败与本批零交集）；`idf.py build` 退出码 0；三模块单测 + IP-1 集成测试全绿；L2 启动链路（`bash test/boot/run_boot_test.sh`）启动核心断言全过。证据：`build/test_reports/*.xml`（2026-11-06 当次）。

| 组件 | 任务 | AC 回链 | 证据 |
| --- | --- | --- | --- |
| sound-volume | T-1 host 单测先红→绿 | AC-1~AC-7（`test_AC1_..AC7_*` 函数名带号） | `test/sound_volume/test_sound_volume.cc` 全绿 |
| sound-volume | T-2 IP-1/IT-1 集成测试 | IT-1 `VolumeSettingIT` 断言①~⑦ | `test/sound_volume/test_volume_setting_it.cc` 全绿 |
| sound-volume | T-3 纯逻辑抽取 | AC-1/2/3/4/6 | `main/sound_volume/`，键 `volume` 单点 |
| sound-volume | T-4 工具就地扩展+新增读取 | AC-1/4/5/6 | `device.set_volume` 零改判、`device.get_volume` 注册，整型回执 std::to_string |
| sound-volume | T-5 启动恢复/硬件生效/降级 | AC-2/AC-5 | 启动链路断言过 |
| sound-volume | T-6 结构断言/文档回填 | AC-6/AC-7 | 结构 grep 命中口径（quickstart） |
| screen-brightness | T-1~T-6（同构六任务） | AC-1~AC-7 + IT-1 `BrightnessSettingIT` | 全绿；键 `screen_brightness` 默认 100 |
| ambient-light | T-1~T-6（同构六任务） | AC-1~AC-7 + IT-1 `AmbientLightSettingIT` | 全绿；三键 `ambient_light_r/g/b` 整组写 |

## 批 2 · xiaozhi-esp32-server（sound-volume 增量，2026-11-07 交付）

| 任务 | AC / IT 回链 | 结果 | 证据 |
| --- | --- | --- | --- |
| T-7 服务端集成测试先红 | ↔ IP-2 / IT-2（↔ AC-8①②③） | 先红达成 | collection 期 `ModuleNotFoundError: volume_fetch` |
| T-8 获取封装落地 | ↔ AC-8（连带 AC-6 零新增机制结构不变量） | 转绿 | `pytest tests/test_device_volume_fetch.py -v` **10 passed**（IT-2 断言①~⑤） |

- 零回归：`pytest tests/test_mcp_hello_tools.py -v` **11 passed**。
- 全量：`pytest tests`（除存量收集错误文件）**282 passed / 3 failed**——失败均为存量与本批零交集（`test_db_migration` 期望版本集未随其他需求后续迁移更新；`test_clock_package_resolve`/`test_clock_package_import` 属 clock 域）。
- 本批代码足迹（3 文件，均属任务文件范围）：`core/providers/tools/device_mcp/volume_fetch.py`（新增）、`core/providers/tools/device_mcp/__init__.py`（导出）、`tests/test_device_volume_fetch.py`（新增）。`mcp_handler.py`/LLM 路径零修改；零新增帧/端点/表（结构扫描 0 命中）。

## 阶段 C 六步取证结论（2026-11-07）

1. 集成点矩阵缺口 0（IP-1 已落批 1；IP-2 已落批 2）。
2. IT 测试类定位：IT-1 `VolumeSettingIT`（embedded2）；IT-2 `TestDeviceVolumeFetchIT`（server，非空、无跳过）。
3. 断言未降标准：IT-2 五组断言齐（帧结构精确相等 / 返回 int 值+类型 / RuntimeError / TimeoutError / ValueError 参数化 5 例 / 留存计数 0 + 无残留 Future）。
4. 装配同构：真实 `MCPClient`+`call_mcp_tool`+`handle_mcp_message`（生产接收路径回放设备回执），桩仅设备远端 conn/websocket（设计允许）；链路中间无桩、无直连回调。
5. 单测断言深度：AC-8 产物断到值类型层（`isinstance(int)`、`==80`、params 字典精确相等、计数 `==0`），过变异判红自检。
6. AC 按号对账：AC-1~AC-7 → embedded2 `test_ACn_*`（AC1..AC7 全命中）；AC-8 → server 测试注释+用例 ID（`test_ac8_*`）双锚点。无 missing。

缺口四分类：missing 0 / partial 0 / contradicts 0 / unrequested 0。
疑点（已按最小合理实现处理，待 ④ 人审复核）：① 封装增加 keyword-only `timeout` 透传（默认 30s 沿用既有，仅为 IT-2③ 可自动化触发既有超时路径）；② `call_mcp_tool` 以 sanitize 名 `device_get_volume` 调用（`has_tool` 须生效以兑现 API-1「工具不存在 ⇒ ValueError」语义），线帧经既有 `name_mapping` 映射回 `device.get_volume`（IT-2① 帧断言守此跳）。

## 交付闸门核对

AC 全覆盖 ✓ ｜ 集成点全覆盖 ✓ ｜ IT 全部落地且实跑通过 ✓ ｜ 交付物清单齐备 ✓（业务代码 + 测试代码 + 接口契约 `xiaozhi-esp32-server-api.md` + 文档回填 quickstart/integration-test）
④ 代码审核（P0–P2 关闭）与 ⑤ UAT（真实跨端获取，本期不做表有升级条件）为后置节点。
