# quickstart.md — llm-provider 公共可运行验证（命令唯一落点）

## 验证场景 1：思考模式参数控制单测（AC-1~AC-5）

- 前置：conda 环境 `esp` 已装 server 依赖（openai / pytest）
- 运行命令（在 `xiaozhi-esp32-server` 目录内执行）：

```bash
conda activate esp
pytest tests/test_llm_thinking_config.py -v
```

- 预期：全部用例 PASS（AC-1~AC-5 对应用例名各带 AC 号，`grep 'AC-' tests/test_llm_thinking_config.py` 可定位）
- 数据/网络：桩客户端捕获请求参数，不发真实网络请求、不落库

## 验证场景 2：回归——既有 provider 相关单测不回归

```bash
conda activate esp
pytest tests/ -q
```

- 预期：全量 PASS 或与基线一致的既有结果（本组件改动不触及其它模块；若既有失败与本改动无关，如实记录归因）

## 端到端联调（可选，人工）

在 `data/.config.yaml` 对应 LLM 配置段加 `enable_thinking: true` 后重启服务，用推理型模型（如百炼 MaaS 强制思考的模型）走一轮语音对话，日志不应再出现 `invalid_parameter_error / enable_thinking ... restricted to True`。此项为 ⑥ 用户验收场景，不作为机器门禁。
