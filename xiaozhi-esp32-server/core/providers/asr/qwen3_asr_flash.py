import base64
import os
from typing import Optional, Tuple, List

import dashscope
from openai import OpenAI

from config.logger import setup_logging
from core.providers.asr.base import ASRProviderBase
from core.providers.asr.dto.dto import InterfaceType

tag = __name__
logger = setup_logging()

# Qwen-Audio-ASR 系列仅支持 DashScope 原生通道（未接入 OpenAI 兼容层，会返回 404）
QWEN_AUDIO_ASR_PREFIX = "qwen-audio-"


def build_audio_data_uri(file_path: str) -> str:
    """把本地 WAV 文件读成字节并编码为带 MIME 的 Data URI。

    两条通道都要求音频为公网 URL 或 Base64 Data URI，不接受本地绝对路径；
    显式携带 audio/wav MIME 后服务端可直接判定格式，与配置的模型名无关。
    """
    with open(file_path, "rb") as f:
        audio_b64 = base64.b64encode(f.read()).decode("ascii")
    return f"data:audio/wav;base64,{audio_b64}"


def is_qwen_audio_asr(model_name: str) -> bool:
    """判断是否为 Qwen-Audio-ASR 系列模型（仅支持 DashScope 通道）。"""
    return (model_name or "").startswith(QWEN_AUDIO_ASR_PREFIX)


class ASRProvider(ASRProviderBase):
    def __init__(self, config: dict, delete_audio_file: bool):
        super().__init__()
        # 音频文件上传类型，流式文本识别输出
        self.interface_type = InterfaceType.NON_STREAM
        """Qwen 系列 ASR 初始化：Qwen-Audio-ASR 走 DashScope，Qwen3-ASR 走 OpenAI 兼容"""

        # 配置参数
        self.api_key = config.get("api_key")
        if not self.api_key:
            raise ValueError("Qwen3-ASR-Flash 需要配置 api_key")

        self.model_name = config.get("model_name", "qwen3-asr-flash")
        self.base_url = config.get(
            "base_url", "https://dashscope.aliyuncs.com/compatible-mode/v1"
        )
        self.output_dir = config.get("output_dir", "./audio_output")
        self.delete_audio_file = delete_audio_file

        # ASR选项配置
        self.enable_lid = config.get("enable_lid", True)  # 自动语种检测
        self.enable_itn = config.get("enable_itn", True)  # 逆文本归一化
        self.language = config.get("language", None)  # 指定语种，默认自动检测
        self.context = config.get("context", "")  # 上下文信息，用于提高识别准确率

        # 确保输出目录存在
        os.makedirs(self.output_dir, exist_ok=True)

        # 两条通道各自持有密钥/客户端
        dashscope.api_key = self.api_key
        self.client = OpenAI(api_key=self.api_key, base_url=self.base_url)

    def prefers_temp_file(self) -> bool:
        return True

    def requires_file(self) -> bool:
        return True

    async def speech_to_text(
        self, opus_data: List[bytes], session_id: str, audio_format="opus", artifacts=None
    ) -> Tuple[Optional[str], Optional[str]]:
        """将语音数据转换为文本"""
        temp_file_path = None
        file_path = None
        try:
            if artifacts is None:
                return "", None
            temp_file_path = artifacts.temp_path
            file_path = artifacts.file_path
            if not temp_file_path:
                return "", file_path

            # 音频统一用带 MIME 的 Data URI 上传，不依赖路径或扩展名推断
            audio_data_uri = build_audio_data_uri(temp_file_path)

            if is_qwen_audio_asr(self.model_name):
                full_text = self._recognize_via_dashscope(audio_data_uri)
            else:
                full_text = self._recognize_via_openai(audio_data_uri)

            return full_text, file_path

        except Exception as e:
            logger.bind(tag=tag).error(f"语音识别失败: {type(e).__name__}: {e}")
            return "", file_path

    def _recognize_via_dashscope(self, audio_data_uri: str) -> str:
        """Qwen-Audio-ASR 系列：DashScope 原生通道识别。

        parameters.format 必填，缺省即报 UNSUPPORTED_FORMAT(format is empty)；
        响应 output.text 为累积完整文本，逐块替换取值。
        """
        messages = [
            {
                "role": "user",
                "content": [
                    {
                        "type": "input_audio",
                        "input_audio": {"data": audio_data_uri},
                    }
                ],
            }
        ]
        if self.context:
            # 官方规则：带音频的 user 消息须在最后，上下文文本每轮 ≤ 400 字符
            messages.insert(
                0,
                {
                    "role": "user",
                    "content": [{"type": "input_text", "text": self.context[:400]}],
                },
            )

        response = dashscope.MultiModalConversation.call(
            model=self.model_name,
            messages=messages,
            format="wav",
            sample_rate="16000",
            stream=True,
        )

        full_text = ""
        for chunk in response:
            try:
                # output.text 为累积完整文本：仅用非空值替换，防止空块清空结果
                text = (chunk["output"]["text"] or "").strip()
                if text:
                    full_text = text
            except (KeyError, TypeError):
                # 解析不出文本：可能是 API 错误响应（如 403 额度耗尽），打出详情供排查
                logger.bind(tag=tag).error(
                    f"ASR 流式响应无法解析出文本：{str(chunk)[:300]}"
                )
                break
        return full_text

    def _recognize_via_openai(self, audio_data_uri: str) -> str:
        """Qwen3-ASR 系列：OpenAI 兼容通道识别，delta 增量文本逐块累积。"""
        messages = [
            {
                "role": "user",
                "content": [
                    {
                        "type": "input_audio",
                        "input_audio": {"data": audio_data_uri},
                    }
                ],
            }
        ]
        if self.context:
            messages.insert(0, {"role": "system", "content": self.context})

        # asr_options 非 OpenAI 标准参数，经 extra_body 透传
        asr_options = {
            "enable_lid": self.enable_lid,
            "enable_itn": self.enable_itn,
        }
        if self.language:
            asr_options["language"] = self.language

        response = self.client.chat.completions.create(
            model=self.model_name,
            messages=messages,
            stream=True,
            extra_body={"asr_options": asr_options},
        )

        full_text = ""
        for chunk in response:
            if chunk.choices and chunk.choices[0].delta.content:
                full_text += chunk.choices[0].delta.content
        return full_text.strip()
