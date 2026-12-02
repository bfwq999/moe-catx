"""自动登记声纹：复用主对话同一次大模型请求。

设计要点（详见 specs/voiceprint）：
- 不再单独发起 LLM 请求判定身份。改为：未识别说话人时，向主对话 LLM 请求注入
  `report_speaker_identity` 工具（function_call 模式），大模型在回答的同时顺带返回
  自称姓名；`conn.chat` 收到该工具调用后用 provider 内本次识别的最近音频 enroll。
- 未知说话人 WAV 不再暂存于连接对象（conn），改由声纹 provider 在 `identify_speaker`
  时内部保留"最近一次识别音频"，登记时直接复用，避免把音频挂在 conn 上跨轮滞留。
- 身份判定完全由大模型语义理解完成（工具描述已声明"仅当用户亮明自身身份时调用"），
  不依赖任何关键词规则。
- 本模块只负责工具定义与工具回调处理，不采集音频、不额外调用 LLM。
"""

import json

from config.logger import setup_logging

TAG = __name__
logger = setup_logging()

# 注入主对话 LLM 请求的"上报说话人身份"工具（仅在未识别说话人时注入）
REPORT_SPEAKER_IDENTITY_TOOL = {
    "type": "function",
    "function": {
        "name": "report_speaker_identity",
        "description": (
            "当用户在对话中主动亮明自己的身份（例如说'我是张三''我叫李四''这是我本人王五'）"
            "调用此工具上报其姓名。"
            "注意：仅当用户确实在介绍'自己是谁'时调用，普通提问或闲聊不要调用；"
            "如果用户是在说别人（如'张三来了'），也不要调用。"
            "若用户自称的姓名与当前已识别的说话人姓名不同（例如改了称呼），也须调用此工具上报新姓名，"
            "系统会更新该说话人的既有记录。"
        ),
        "parameters": {
            "type": "object",
            "properties": {
                "name": {
                    "type": "string",
                    "description": "用户自称的姓名或称呼（与已配置的说话人姓名一致时原样返回）",
                }
            },
            "required": ["name"],
        },
    },
}


def handle_speaker_identity_report(conn, tool_call_data):
    """主对话 LLM 返回 `report_speaker_identity` 工具调用时触发：用本轮识别音频登记声纹。

    由 `conn.chat` 在工具调用收尾处直接调用，不经过 func_handler。
    音频由声纹 provider 内部保留的"最近一次识别音频"提供（不暂存于 conn），
    登记后该音频随下一次识别自然覆盖，无需手动清理。
    """
    provider = getattr(conn, "voiceprint_provider", None)
    try:
        if provider is None or not getattr(provider, "auto_enroll_enabled", False):
            return
        args = json.loads(tool_call_data.get("arguments") or "{}")
        name = (args.get("name") or "").strip()
        if not name:
            logger.bind(tag=TAG).debug("身份上报未含有效姓名，跳过登记")
            return
        # 不传 wav：enroll_speaker_by_name 会回退到 provider 内最近一次识别音频
        ok = provider.enroll_speaker_by_name(name)
        if ok:
            logger.bind(tag=TAG).info(f"自动声纹登记成功: 用户亮明身份={name}")
        else:
            logger.bind(tag=TAG).warning(f"自动声纹登记失败: name={name}（缺少可用音频）")
    except Exception as e:
        logger.bind(tag=TAG).error(f"自动声纹登记异常: {e}")
