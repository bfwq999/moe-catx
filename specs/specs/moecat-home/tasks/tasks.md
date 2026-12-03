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

## 20261203_mood-init 心情初值未写入补全

本需求目标：服务端设备状态缓存首次建立即写 `mood=100`，绑定用户 `state` 快照恒含 `mood`，首页心情卡不再因快照缺字段呈「心情未知」。
本需求独立验证：`python -m pytest tests/test_moecat_home_state.py tests/test_moecat_home_conn_lifecycle_it.py -q` 全绿，且缓存新建场景断言 `mood==100`、快照断言含 `mood` 字段。

- [ ] T32 单测先红：AC-48 缓存初值与快照恒带 mood
  - 输入：AC-48 判定句（缓存首次建立即写 100；绑定用户快照恒含 `mood`）；`tests/test_moecat_home_state.py` 既有 pytest 约定（`__reset_for_test` 清缓存 / 内存桩连接）。
  - 输出：在 `tests/test_moecat_home_state.py` 新增带 `AC-48` 号的测试方法，覆盖①新设备缓存任意入口（上线钩子 / `device_state` / `device_event`）建立后 mood 初值 100；②绑定用户 app 连接快照恒带 `mood` 字段且值为 100（互动后按累加钳制值）。
  - 不变量：断言到值层（`mood == 100` / 快照 `d['mood'] == 100`），不以「键存在」浅断言单独兑 AC；不连真库 / 常驻端口；不桩掉被测缓存读写；本任务只改测试文件，生产代码零改动。
  - 验收点：↔ AC-48。`__reset_for_test` 后、生产实现未改时先跑一次须失败（红），证明用例守住该行为。
  - 文件范围 / owner：允许 `xiaozhi-esp32-server/tests/test_moecat_home_state.py`；禁止 `core/`、`specify/`、`tasks.md`；owner=server。
  - 验证命令：`cd xiaozhi-esp32-server && python -m pytest tests/test_moecat_home_state.py -q -k 'AC_48'`（实现前红、实现后绿）。

- [ ] T33 实现：`_ensure_cache` 新建缓存写心情初值 100
  - 输入：T32 红例；`xiaozhi-esp32-server-api.md` §1.6 定稿口径；`core/api/moecat_home_forward.py` 现状。
  - 输出：`_ensure_cache()` 新建缓存时 `mood` 由 `None` 改为 `MOOD_INITIAL`（100）；`_sync_bump_mood` 与 `_snapshot_d` 既有逻辑保持不变。
  - 不变量：AC-32 累加 `min(+1,100)` 与 120ms 去重口径不变；不落库、不新增 DDL、不改绑定 handler、不改 app 推帧形状（`d` 仍每帧带 `deviceId`）、移动端零改动；仅新建路径写入初值，不清空已维护值。
  - 验收点：↔ AC-48 + AC-32 回归（T32 用例转绿且既有用例不回归）。
  - 文件范围 / owner：允许 `xiaozhi-esp32-server/core/api/moecat_home_forward.py`；禁止测试文件与移动端 / 固件目录；owner=server。
  - 验证命令：`cd xiaozhi-esp32-server && python -m pytest tests/test_moecat_home_state.py tests/test_moecat_home_device_state_it.py -q`。

- [ ] T34 IT-7 回填与交付自洽
  - 输入：`integration-test.md` IT-7 断言④已补的 AC-48 口径（缓存建立即写初值 100、绑定设备快照恒带 `mood`）；T32/T33 绿例。
  - 输出：在 IT-7 的真实连接生命周期测试类补一条断言——app WS 建立/重连 → 绑定用户收到含 `mood=100` 的 `state` 快照；回填 `integration-test.md` IT-7 的测试类（若已回填则补方法名）。
  - 不变量：不桩掉 `set_device_online` / `_snapshot_d` / 缓存读取；动态端口 + 干净临时库；IT-7 现有 4 组断言不删不弱化；集成点矩阵缺口保持 0。
  - 验收点：↔ IP-7 / IT-7 / AC-48。
  - 文件范围 / owner：允许 `xiaozhi-esp32-server/tests/test_moecat_home_conn_lifecycle_it.py`、`specs/specs/moecat-home/specify/integration-test.md`（IT-7 行）；禁止生产代码；owner=server。
  - 验证命令：`cd xiaozhi-esp32-server && python -m pytest tests/test_moecat_home_conn_lifecycle_it.py -q`。

依赖顺序：T32（先红）→ T33（转绿）→ T34（IT-7 回填）；三任务同属 server 子工程、文件范围互不重叠，按串行执行（共享 `_state_cache` 状态、先红后绿需顺序）。
