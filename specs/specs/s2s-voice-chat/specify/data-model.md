# s2s-voice-chat 数据模型

本组件不涉及任何数据库表（S2S provider 为无状态实时音频通道，会话轮次仅存于模型侧会话内，不落库）。无 `DM-n` 条目。

运行时配置项见 `config.yaml` 的 `S2S` 段（provider 构造参数：api_key / workspace_id / region / model / voice / instructions / auto_start），非数据模型范畴。
