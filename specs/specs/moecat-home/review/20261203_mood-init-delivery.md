# ③ IMPLEMENT 交付证据快照：20261203_mood-init

- 需求：首页当前心情一直没值（心情初值未写入补全）
- 分支 / worktree：`xiaozhi-esp32-moecat-home` / `/home/leiyf/esp/xiaozhi-esp32-moecat-home`（基于主干 `3f79b4f4`）
- 交付时间：2026-12-03
- 裁定：DEC-1 取 A（缓存首次建立即写 `mood=100`，DEC-1 经用户答复「1」、7c 二次确认通过）

## 任务 → AC → 证据

| 任务 | 回链 | 证据 |
|---|---|---|
| T32 单测先红 | AC-48 | `tests/test_moecat_home_state.py`：先红 4 failed / 1 passed（初值缺失、快照缺 mood），实现后转绿；`test_AC_48_cache_creation_seeds_mood_initial_100` 参数化四入口 + `test_AC_48_bound_user_snapshot_always_carries_mood` 值层断言 |
| T33 实现 | AC-48 / AC-32 | `core/api/moecat_home_forward.py` `_ensure_cache` 新建写 `MOOD_INITIAL=100`；定向 26 passed |
| T34 IT-7 回填 | IP-7 / IT-7 / AC-48 | `tests/test_moecat_home_conn_lifecycle_it.py` `test_IT_7_3...` 补 `mood==100` 快照断言（真实连接生命周期、动态端口、临时库）；`integration-test.md` IT-7 回填测试类；定向 29 passed |
| T35 阶段 C 缺口 | AC-48 / AC-41 / AC-55 | 全量回归 vs 基线新增 2 failed（既有快照 IT 断言未随契约更新）；改 `test_device_switch_snapshot_it.py`（缓存已建断 `mood==100`）与 `test_user_snapshot_order_it.py`（dev-a 带初值、dev-b 空缓存不带）；两文件 5 passed |

## 测试结论

- 定向（T32~T35 相关 5 文件）：**34 passed**（`pytest tests/test_moecat_home_state.py tests/test_moecat_home_conn_lifecycle_it.py tests/test_moecat_home_device_state_it.py tests/test_device_switch_snapshot_it.py tests/test_user_snapshot_order_it.py -q`）。
- 全量（`pytest tests/ -q --ignore=tests/test_clock_package_import.py`）：989 passed / 6 skipped / 32 failed / 26 errors；失败集合与主干基线 `3f79b4f4` 独立 worktree 同命令结果**逐条一致（diff 为空，零新增失败）**。存量失败源于三端 IT 环境（QEMU / 服务端口）与既有打包器用例，与本需求零交集。

## 阶段 C 缺口四分类

- F-1 `partial` / **P1**：AC-48 契约变更后 2 条既有快照 IT 精确断言仍要求「快照不带 mood」，与冻结契约冲突（缓存已建即恒带 mood）；已补 T35 修复并全量回归清零新增失败。
- 其余：无 `missing` / `contradicts` / `unrequested` 缺口。

## 覆盖面统计

- 本需求 AC：1 条（AC-48），有带 AC 号测试方法可 `grep` 定位。
- 集成点：1 组（IP-7 / IT-7），矩阵缺口 0，测试类已回填仓库真实路径。
- 设计条款：1 处（`xiaozhi-esp32-server-api.md` §1.6）；变更后实现与契约一致（快照恒带 mood，缓存不存在时仍不臆造）。
- 目标工程基线：`xiaozhi-esp32-server/AGENTS.md` 无「跨工程基线」小节 → 按 I-5 跳过（0 条 `MUST`），不阻塞。
- 断言同构：IT-7 走真实设备 WS 连接生命周期（不直调 `set_device_online`）、系统动态端口、独立临时库；AC-48 单测断言到值层（`mood == 100`）非空缓存/空缓存分别覆盖。

## 交付物

- 代码：`core/api/moecat_home_forward.py`（`_ensure_cache` 单点）。
- 测试：`tests/test_moecat_home_state.py`、`tests/test_moecat_home_conn_lifecycle_it.py`、`tests/test_device_switch_snapshot_it.py`、`tests/test_user_snapshot_order_it.py`。
- 规格：`spec.md` AC-48、`xiaozhi-esp32-server-api.md` §1.6/§5、`design.md` 增量段、`integration-test.md` IT-7 回填、`checklists.md` 留痕索引、`loop-state.json`、需求台账与 `changes.md`。
- 零 DDL、零 vp-config、零第三方新依赖；移动端 / 固件零改动。
