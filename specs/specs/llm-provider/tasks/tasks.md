# 任务清单：llm-provider（按需求 ID 分节，T-n 组件内唯一、跨需求递增）

## 20261101_llm-thinking-config

- [x] T-1 [← 20261101_llm-thinking-config] 实现思考模式配置显式覆盖（已完成 2026-11-01）
  - 证据：`core/providers/llm/openai/openai.py` 构造期解析（`_parse_enable_thinking`，三态）+ 出口装配显式分支短路（`_apply_thinking_disabled`）；`THINKING_DISABLED_DOMAINS` 四域参数形态零变更；未配置路径仅域兜底逻辑原样保留（AC-2/AC-3 用例锁定）
  - 验证：tests/test_llm_thinking_config.py 24/24 PASS（esp 环境 pytest 实跑）
  - 输入：SPEC 设计份（design.md §1/§2、data-model.md §1、xiaozhi-esp32-server-api.md §C-1）
  - 输出：`core/providers/llm/openai/openai.py`——构造期解析 `enable_thinking`（布尔直通 / 布尔字符串宽松解析 / 非法值告警置 None）+ 请求出口 `_apply_thinking_disabled` 显式分支短路（优先于域匹配）
  - 不变量：未配置路径行为逐字节不变（AC-2/AC-3）；两条请求链路共用同一装配点（AC-4）；解析失败不抛异常（AC-5）
  - 验收点：AC-1~AC-5
  - 文件范围：允许 `core/providers/llm/openai/openai.py`；禁止改 `core/connection.py`、`THINKING_DISABLED_DOMAINS` 四域参数形态
  - 验证命令：`pytest tests/test_llm_thinking_config.py -v`（quickstart 场景 1）

- [x] T-2 [← 20261101_llm-thinking-config] AC 派生单元测试并真实执行（已完成 2026-11-01）
  - 证据：`tests/test_llm_thinking_config.py` 24 用例名全带 AC 号（grep 'AC-' 可定位）；`pytest tests/test_llm_thinking_config.py -v` → 24 passed（1.44s）；`pytest tests/ -q` → 243 passed / 2 failed——2 个失败为 `tests/test_db_migration.py` 既有失败（把本改动 git stash 后复跑同样 2 failed，证实与本改动无关，归因：本地库 schema 快照断言，归 db-schema 组件遗留）
  - 验证：机器判定全绿（本改动面）；既有失败如实登记不判 PASS
  - 输入：spec.md AC-1~AC-5
  - 输出：`tests/test_llm_thinking_config.py`——桩客户端捕获请求参数，用例名带 AC 号（grep 'AC-' 可定位）；覆盖显式 true/false、字符串宽松写法、非法值回退、四域兜底、未命中零注入、双链路
  - 不变量：不发真实网络请求、不落库
  - 验收点：AC-1~AC-5 全 PASS；quickstart 场景 2 全量回归无新增失败
  - 文件范围：允许新增 `tests/test_llm_thinking_config.py`；禁止改既有测试文件
  - 验证命令：`pytest tests/test_llm_thinking_config.py -v` 与 `pytest tests/ -q`
