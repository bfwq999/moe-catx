# design.md — llm-provider 公共·主纲（设计现状）

## SPEC 增量日志

- 2026-11-01 [需求→设计] F-1/AC-1~AC-5 新增（20261101_llm-thinking-config：LLM 思考模式参数控制）；对端同步：本份 §1/§2、data-model.md §1、integration-test.md 矩阵、xiaozhi-esp32-server-api.md §2

## 1. 技术方案总览与设计思想

- **取向：配置显式覆盖 + 平台域兜底，双轨合一于请求出口单点装配**。思考参数装配收敛在既有 `_apply_thinking_disabled` 一处（两条请求链路均已调用），显式配置分支先于域匹配短路返回，天然保证 AC-4 双链路一致。
- **优先级**：显式配置 > 平台域兜底 > 无注入。
- **显式配置解析**（配置键 `enable_thinking`，位于 LLM provider 配置段）：
  - 布尔值直通；字符串宽松解析（`true/1/yes/on` → 开，`false/0/no/off` → 关，大小写不敏感、去首尾空白）；
  - 空/未配置 → 未配置态；其它取值 → 记告警日志并按未配置处理（AC-5 安全回退，不抛异常）。
- **显式配置下发语义**：统一以 `enable_thinking` 布尔参数经 SDK `extra_body` 透传（DashScope 兼容语义，覆盖本次报错的阿里云百炼 MaaS 场景）；`thinking.type` 形态的平台（bigmodel/moonshot/volces）由域兜底治理、不建议用该键覆盖（设计留档，避免参数形态误配）。
- **平台域兜底不变**：`THINKING_DISABLED_DOMAINS` 四域（aliyuncs.com / bigmodel.cn / moonshot.cn / volces.com）参数形态与匹配方式零变更，仅让位于显式配置——存量用户行为零变更（AC-2）。
- **否决的备选**：① 直接移除 aliyuncs.com 域规则——会使其它阿里云 Qwen3 类思考模型的兜底回归，弃；② 收到 `invalid_parameter_error` 后自动去参重试——隐藏真实错误、多一次请求往返、治标不治本，弃。
- **数据流**：`data/.config.yaml`（或 API 下发配置）→ `config["LLM"][<type>]` 整体透传（无键过滤，`core/connection.py` 装配链已核实）→ provider `__init__` 解析存态 → 每次请求出口装配。

## 2. 技术上下文

- 语言/运行时：Python 3.10（本机环境 conda env `esp`）
- 依赖：openai SDK（`client.chat.completions.create`，`extra_body` 透传）、httpx（超时）——均为既有依赖，零新增
- 测试框架：pytest（`tests/test_llm_thinking_config.py`，桩客户端捕获请求参数断言）
- 配置来源：`data/.config.yaml` LLM 段或 API 下发的私有配置（键透传已核实）

## 3. Project Structure（列全部子工程）

| 子工程 ID | 目录 | 本组件涉及 |
| --- | --- | --- |
| xiaozhi-esp32-server | `/home/leiyf/esp/xiaozhi-esp32-event-xiaozhi/xiaozhi-esp32-server` | `core/providers/llm/openai/openai.py`（实现）；`tests/test_llm_thinking_config.py`（单测） |

## 4. 宪法符合性门禁

通过。I-8.2 基础设施复用：无新基础设施引入，纯既有 provider 参数装配；I-8.1：本组件五件套随本需求新建，先文档后实现；I-4.3.1：方案 A 落地（含文件范围与回退方式）已经用户会话显式拍板。

## 5. 复杂度 / 自研举证表

N/A
