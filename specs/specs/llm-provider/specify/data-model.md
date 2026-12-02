# 数据模型：llm-provider 组件（现状）

> 本组件无数据库表、无报文结构变更；数据面仅涉及 provider 配置键。库表口径归 db-schema 组件。

## 1. 配置键（LLM provider 配置段，来源 `data/.config.yaml` 或 API 下发私有配置）

### 键 `enable_thinking`（思考模式开关）

| 属性 | 值 |
| --- | --- |
| 类型 | `bool`，或布尔字符串（`true/1/yes/on`、`false/0/no/off`，大小写不敏感、去首尾空白） |
| 含义·口径 | 思考模式显式开关：`true`＝请求携带 `enable_thinking: true`（开启思考）；`false`＝携带 `enable_thinking: false`（关闭思考）；未配置＝按平台域兜底决定 |
| 必填 | 否（选填；默认未配置） |
| 默认值 | 无（未配置态） |
| 来源 | 用户在 LLM provider 配置段手写（如 `data/.config.yaml` 的 `LLM.<type>.enable_thinking`）或 manager-api 下发的私有配置；`config["LLM"][<type>]` 整体透传至 provider，无键过滤 |
| 回写/落点 | 仅运行期读取，不回写不落库 |
| 非法值口径 | 其它任意取值 → 记告警日志、按未配置处理（安全回退，不中断对话链路） |
| 适用面 | `enable_thinking` 参数语义的平台（DashScope 兼容，如阿里云百炼 MaaS）；`thinking.type` 形态平台（bigmodel/moonshot/volces）由域兜底治理，不建议用本键覆盖 |

- 变更记录：
  - 20261101_llm-thinking-config 新增本键（纯配置面，无迁移）

## 2. 迁移与回滚

N/A：无表结构变更、无存量数据迁移；配置键为增量可选键，删除该键即回退到域兜底行为（天然回滚）。
