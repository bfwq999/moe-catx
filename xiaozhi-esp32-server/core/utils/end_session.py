# -*- coding: utf-8 -*-
"""结束会话（切回 idle）报文构造工具。

设备切回 idle 的指令由 ``bye`` 函数工具触发（见 specs/wake REQ-16~REQ-19）：
LLM 识别到用户告别语义后调用 ``bye`` 工具，服务端向设备下发 listen stop 报文，
设备据此停止继续聆听并切回 idle（不关闭持久连接）。
"""


def build_end_session_message() -> dict:
    """构造服务端→设备的结束会话（切回 idle）报文。

    复用 ``listen`` 消息类型，由服务端下发 ``{"type":"listen","state":"stop"}``，
    设备侧据此停止继续聆听并切回 idle（不关闭持久连接）。
    """
    return {"type": "listen", "state": "stop"}
