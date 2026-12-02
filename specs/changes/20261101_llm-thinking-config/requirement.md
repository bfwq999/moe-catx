# 需求规格：LLM 思考模式参数控制（配置显式覆盖 + 平台域兜底）
## 0. 需求元信息
- 变更来源：运行日志暴露——服务端 openai 兼容 LLM provider 对阿里云域名自动注入 `enable_thinking: False`，而用户配置的百炼 MaaS 推理型模型强制要求 `enable_thinking=True`，请求被平台以 `invalid_parameter_error` 拒绝，对话链路不可用
- 类型：新建（服务端 LLM provider 此前无五件套覆盖，本次新建组件 `llm-provider`）
- 关联需求：-
- 影响的聚合根 specs 清单：`specs/specs/llm-provider/`（新建）
- 状态：进行中（完工后由 converge 更新 changes.md 状态为已交付）
- 分支/变更：需求分支 `feat/20261101_llm-thinking-config`（仅记录）
## 1. 原始需求
- 用户报错日志（2026-11-01，xiaozhi-esp32-server 运行时）：
  - `INFO-为域名 llm-nexg1rikgs9vuf61.cn-beijing.maas.aliyuncs.com 禁用思考模式，参数: {'enable_thinking': False}`
  - `ERROR-LLM stream processing error: data: {"error":{"code":"invalid_parameter_error","message":"The value of the enable_thinking parameter is restricted to True.","type":"invalid_request_error"}}`
- 用户诉求（会话确认）：采纳方案 A——在 LLM 配置中支持显式思考模式开关，显式配置优先生效并跳过平台域自动注入；未配置时维持现有平台域兜底行为，存量用户不受影响。
## 2. 业务影响面
| SPEC ID | 受影响对象 | 类型 | 风险 | 说明 |
| --- | --- | --- | --- | --- |
| - | 服务端 LLM 对话链路（主对话流 / 函数调用流） | 行为补全 | 低：显式配置路径仅对配置了该键的用户生效，未配置路径零变更 | 推理型模型用户可解除请求被拒；其余平台域兜底行为不变 |
| - | 既有四平台域兜底（aliyuncs/bigmodel/moonshot/volces） | 兼容约束 | 低 | 兜底规则与参数形态不变，仅让位于显式配置 |
## 3. 未知项与假设
- U-1 原文未定义：思考参数以哪个平台语义下发；假设：显式配置统一以 `enable_thinking` 布尔参数语义下发（DashScope 兼容语义，覆盖本次报错的百炼 MaaS 场景）；影响 AC-1；验证方式：单测断言请求参数形态
- U-2 原文未定义：配置值书写形态；假设：接受布尔与布尔字符串（宽松解析），非法值告警并回退兜底不中断对话；影响 AC-5；验证方式：单测边界用例
