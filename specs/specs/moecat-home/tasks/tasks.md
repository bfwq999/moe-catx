# 任务清单：moecat-home 首页（在途）

> `20261102_moecat-home` 分节已随 ③ IMPLEMENT 交付清除（2026-11-06，T1~T26 全 passed）——任务→AC→证据快照落 `../review/review.md`，任务历史查 git；后续新需求在本文件追加新分节（T-n 续号自 27 起）。

## 20261109_moecat-home-online-hook（缺陷回流 · 2026-11-09）

> 需求来源：用户报「QEMU 在线、我的设备在线、App 首页仍离线」。同源增量回原组件，不新建组件；全部产物落在需求 worktree 分支 `xiaozhi-esp32-moecat-home`。

- [x] T27 · SPEC 回流（文档先行）
  - 输入：诊断结论（上线钩子挂在长驻 `handle_connection` 返回之后）、`integration-test.md` IP-7/IT-7「待实现」、`loop-state.json` 失真自述。
  - 输出：`spec.md` / `design.md` / `xiaozhi-esp32-server-api.md` §1.8 / `integration-test.md` 口径修正与带 ID 变更记录。
  - 不变量：已冻结契约零改写；`moecat-app` 八份零修改；不新增表、字段、迁移。
  - 回链 AC：AC-34, AC-38, AC-39, AC-40。
  - 文件范围 / owner：`specs/specs/moecat-home/specify/`（server + mobile 共用）/ 本组件。
  - 验证命令：`grep -rn "20261109_online-hook-01" specs/specs/moecat-home/specify/`。

- [x] T28 · IT-7 集成测试（先复现红）
  - 输入：IP-7 的 4 组断言与「不直调 `set_device_online` 模拟」装配同构声明。
  - 输出：新增 `xiaozhi-esp32-server/tests/test_moecat_home_conn_lifecycle_it.py`（3 用例，真实连接生命周期 + 动态端口 + 临时库）。
  - 不变量：不桩掉 `set_device_online` 与缓存读取；端口由内核动态分配、测毕释放；不读写运行中 `data/xiaozhi.db`。
  - 回链 AC：AC-34, AC-38, AC-39。
  - 文件范围 / owner：`xiaozhi-esp32-server/tests/` / server。
  - 验证命令：`python -m pytest tests/test_moecat_home_conn_lifecycle_it.py -q`（修复前 2 failed / 1 passed）。

- [x] T29 · 修设备 WS 上线钩子
  - 输入：T28 的红色用例。
  - 输出：`core/websocket_server.py` 上线钩子移到认证通过后、长驻 `handle_connection` 之前；`device_id` 取握手头；上线推送异常只记日志不阻断主链路。
  - 不变量：不改握手 / `AuthManager` / 连接索引 / `broadcast`；断开仍只在 `finally` 推 `online:false`。
  - 回链 AC：AC-38, AC-39, AC-40。
  - 文件范围 / owner：`xiaozhi-esp32-server/core/websocket_server.py` / server。
  - 验证命令：`python -m pytest tests/test_moecat_home_conn_lifecycle_it.py tests/test_moecat_home_state.py tests/test_moecat_home_device_state_it.py -q`（定向 5 文件 33 passed；扩大回归余 3 例存量污染失败，见 T30 留痕）。

- [x] T30 · 过程文档自洽与反馈登记
  - 输入：`codeLocation` 缺 `state` 且与真实 worktree 不符、`lastVerify` 声称「钩子接入已完成」、IT-7 未落盘却已进入 IMPLEMENT。
  - 输出：按 I-4.6 登记 `specs/feedback/20261109-moecat-home-online-lifecycle.md`（`status: 待挑选`）；`loop-state.json` 补 `codeLocation.state/worktreePath`、`frozenBatch`、修正 `lastVerify` 与 `pendingSteps`；`changes.md` 重置为进行中。
  - 不变量：AI 不擅自改 skill / 总纲 / `CB-n`；代码位置只由 `loop-state.json` 承载。
  - 回链 AC：流程产出，无独立 AC。
  - 文件范围 / owner：`specs/feedback/`、`specs/specs/moecat-home/loop-state.json`、`specs/changes/changes.md` / 本组件。
  - 验证命令：`git status --short` + `python -c "import json; json.load(open('specs/specs/moecat-home/loop-state.json'))"`。

- [x] T31 · 修复存量测试污染（用户批准推荐项）
  - 输入：扩大回归 3 例 AC-34/IT-5 失败；`tests/test_app_ws_handler.py:23` 模块顶层永久赋值 `fwd._sync_user_device_ids` 且无恢复。
  - 输出：改为 `no_bound_devices` fixture——用例内 `monkeypatch` 打桩、退出自动恢复，用例断言与意图不变。
  - 不变量：不改其它测试文件；该用例仍不查用户库。
  - 回链 AC：AC-34（对端快照路径恢复真实查库）。
  - 文件范围 / owner：`xiaozhi-esp32-server/tests/test_app_ws_handler.py` / server。
  - 验证命令：`python -m pytest tests/ -q --ignore=tests/test_clock_package_import.py`（415 passed；余 7 例打包器缺件 + 2 例迁移链断言 + 12 例三端 IT 夹具陈旧断言均为存量环境失败，与本改动无关）。
