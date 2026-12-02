# integration-test.md — llm-provider 跨单元集成测试设计

## 分工与边界

- **单元测试**：从 `spec.md` 每条 AC 派生，测试名带 AC 号（如 grep AC-1 可定位）；本份不登记、不维护用例清单
- **本份测什么**：跨单元耦合——两个以上单元各自单测全绿、接起来才可能错的地方
- **不测什么**：真实模型 API 的在线往返与内容质量（归 ⑥ 人工验收 / quickstart 联调）；单单元内的参数分支（归单元测试）
- **谁跑**：③ IMPLEMENT 不跑集成测试；④ CONVERGE 闸门前跑一次本份登记的 IT（本组件当前为空集，跑 quickstart 场景 1/2 的单元测试）
- **子工程分节**：xiaozhi-esp32-server

## 集成点矩阵（硬门禁：缺口必须为 0）

| # | 单元 A ↔ 单元 B | 靠什么耦合 | 现状 | IT |
| --- | --- | --- | --- | --- |
| （无） | — | — | — | — |

> 缺口数：0。判定依据：本需求改动面收敛在 provider 单文件内的参数装配（`__init__` 解析存态 + `_apply_thinking_disabled` 出口装配），设计份 Project Structure 无第二个单元被触及；配置透传链（yaml → connection → provider）为既有链路、本需求零改动，不属于本需求新增耦合点。因此无跨单元集成点、无 IT。

## 本期不做与执行策略

| 不做的场景 | 原因 | 什么条件下做 |
| --- | --- | --- |
| xiaozhi-esp32-server / 真实模型 API 在线联调（各平台 enable_thinking/thinking.type 真实兼容性） | 依赖真实 API Key 与各平台配额，非机器可稳定判定 | 用户报出新的平台参数形态冲突时，按 ⑥ 人工验收补用例（quickstart 联调段已给操作口径） |

- 执行策略：本组件无星号 IT 后缀的集成测试类；converge 闸门以 quickstart 场景 1（新增 AC 单测）+ 场景 2（全量回归）实跑结果为机器验证证据。
