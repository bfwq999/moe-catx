"""本地流式 ASR provider（20261129_single-asr-turn-end T76）。

与 `sherpa_onnx_local`（离线整段识别）并行存在、互不改动：以 sherpa-onnx
`OnlineRecognizer.from_transducer` 加载中文流式 zipformer transducer 模型，
逐帧 `accept_waveform` + `decode_stream`，同一话轮复用 `OnlineStream` state
（增量解码、不做全量重识别——AC-184）。产出文本接入统一判停链路
「ASR 输出文本 → EOU → 直送大模型」（AC-182），不进协议下发（AC-94）。

约束（design §3.18）：
  - 模型四件套缺失 ⇒ 初始化抛 FileNotFoundError 含下载指引，零联网不隐式下载；
  - 运行期零联网、不引新 pip 依赖（复用既有 sherpa_onnx）；
  - 流式文本仅供判停/直送，S2S（语音到语音直连）provider 不走本 provider（DEC-2）。

弱音 AGC（D-CHA-27，2026-11-29 真机复盘）：设备麦克风增益偏低的整句上行
rms≈40~300（约 -55~-40dBFS），Silero VAD 对弱音鲁棒（弱音仍 prob≈1.0 触发），
但流式 zipformer transducer 对增益敏感——弱音整句吐空文本，EOU 判停全程
`eou_no_text_fallback` 空提交丢弃。故喂帧前做慢速 AGC：目标电平对齐常规录音
（清晰语音 rms≈1600~2900）、只放大不衰减、底噪门限以下不推增益、快攻慢放
（近似整句归一化）。离线实测（真实模型 + 真实语音）：-20dB/-30dB 衰减语音
经 AGC 后识别文本与原音量一致；原音量音频近零改动。
"""
import os
import threading
from typing import List, Optional, Tuple

import numpy as np

from config.logger import setup_logging
from core.providers.asr.base import ASRProviderBase
from core.providers.asr.dto.dto import InterfaceType

import sherpa_onnx

TAG = __name__
logger = setup_logging()

DEFAULT_MODEL_DIR = os.path.join(
    "models", "sherpa-onnx-streaming-zipformer-zh-xlarge-int8-2025-06-30"
)
REQUIRED_FILES = ("encoder.int8.onnx", "decoder.onnx", "joiner.int8.onnx", "tokens.txt")

# ── 慢速 AGC 参数（int16 电平域，实测定参，见模块 docstring）──────────────
_AGC_TARGET_RMS = 2000.0      # 目标电平（清晰中文语音 wav 实测 rms≈1600~2900）
_AGC_MAX_GAIN = 200.0         # 增益上限（防底噪被过度放大）
_AGC_ATTACK = 0.5             # 声级上升：快速跟踪（首帧即到位）
_AGC_RELEASE = 0.05           # 声级下降：慢速释放（近似整句归一化，防噪声泵浦）
_AGC_NOISE_GATE_RMS = 50.0    # 底噪门限：电平估计低于此不推增益（防纯静音放大）


class ASRProvider(ASRProviderBase):
    def __init__(self, config: dict, delete_audio_file: bool):
        super().__init__()
        self.interface_type = InterfaceType.LOCAL
        self.model_dir = config.get("model_dir") or DEFAULT_MODEL_DIR
        self.output_dir = config.get("output_dir")
        self.num_threads = int(config.get("num_threads", 2))
        self.delete_audio_file = delete_audio_file
        self._resolve_model_files(self.model_dir)

        self._recognizer = sherpa_onnx.OnlineRecognizer.from_transducer(
            encoder=os.path.join(self.model_dir, "encoder.int8.onnx"),
            decoder=os.path.join(self.model_dir, "decoder.onnx"),
            joiner=os.path.join(self.model_dir, "joiner.int8.onnx"),
            tokens=os.path.join(self.model_dir, "tokens.txt"),
            num_threads=self.num_threads,
            sample_rate=16000,
            feature_dim=80,
            decoding_method="greedy_search",
            debug=False,
        )
        self._stream = None
        # 弱音 AGC（D-CHA-27）：开关默认开，config agc_enabled=false 可关（零回退开关）
        self._agc_enabled = str(config.get("agc_enabled", True)).lower() not in (
            "false", "0", "no",
        )
        self._agc_level_est = 0.0
        self._agc_gain = 1.0
        # 互斥锁：feed_frame 在事件循环线程逐帧解码，current_text() 在 EOU
        # 判停专用线程并发读取，reset_stream 在提交路径调用——sherpa-onnx
        # OnlineStream 非 C++ 线程安全，统一串行化（D-CHA-27 顺带加固）。
        # 用可重入锁：feed_frame 持锁内调用 current_text()。
        self._lock = threading.RLock()
        logger.bind(tag=TAG).info(f"本地流式 ASR 识别器加载成功: {self.model_dir}")

    @staticmethod
    def _resolve_model_files(model_dir: str):
        """四件套在位检查（零联网）：缺失即报错并给出下载指引。"""
        missing = [f for f in REQUIRED_FILES if not os.path.isfile(os.path.join(model_dir, f))]
        if missing:
            raise FileNotFoundError(
                f"本地流式 ASR 模型文件缺失: {missing}；请将 csukuangfj/"
                f"sherpa-onnx-streaming-zipformer-zh-xlarge-int8-2025-06-30 "
                f"的 {', '.join(REQUIRED_FILES)} 下载到 {model_dir} 后重启服务"
            )

    # ── 逐帧增量接口（判停文本源，AC-182/AC-184）────────────────────

    def reset_stream(self):
        """开新话轮：丢弃旧 state，下一帧另起 stream；AGC 增益同步复位
        （新话轮由快攻在首两帧重新收敛，避免跨话轮残留增益）。"""
        with self._lock:
            self._stream = None
            self._agc_level_est = 0.0
            self._agc_gain = 1.0

    def _apply_agc(self, samples: np.ndarray) -> np.ndarray:
        """慢速 AGC（int16 电平域）：只放大不衰减，返回 float32 采样（未除 32768）。

        电平估计快攻慢放：语音起音快速跟踪增益、句内衰减慢速释放，近似
        整句归一化；底噪门限以下不推增益；增益上限防爆音。
        """
        if not self._agc_enabled or samples.size == 0:
            return samples.astype(np.float32)
        s = samples.astype(np.float32)
        rms = float(np.sqrt(np.mean(np.square(s))))
        if rms > self._agc_level_est:
            self._agc_level_est = rms * _AGC_ATTACK + self._agc_level_est * (1.0 - _AGC_ATTACK)
        else:
            self._agc_level_est = rms * _AGC_RELEASE + self._agc_level_est * (1.0 - _AGC_RELEASE)
        if self._agc_level_est > _AGC_NOISE_GATE_RMS:
            new_gain = min(_AGC_TARGET_RMS / self._agc_level_est, _AGC_MAX_GAIN)
            # 只放大不衰减：目标增益低于当前增益时向下限 1.0 慢速回落
            self._agc_gain = max(
                1.0,
                new_gain if new_gain > self._agc_gain
                else self._agc_gain * 0.9 + new_gain * 0.1,
            )
        return np.clip(s * self._agc_gain, -32768.0, 32767.0)

    def feed_frame(self, pcm_frame: bytes) -> str:
        """喂入一帧 16k 16bit 单声道 PCM，返回当前累计文本。

        同一话轮复用同一 `OnlineStream`，state 跨帧保留（增量解码）；不重跑
        已喂音频。文本会被后续帧修正（如 `别` → `别睡呀`），判停取当刻版本。
        喂帧前经慢速 AGC 归一（弱音设备上行不再吐空，D-CHA-27）。
        """
        with self._lock:
            if self._stream is None:
                self._stream = self._recognizer.create_stream()
            samples = np.frombuffer(pcm_frame, dtype=np.int16)
            if samples.size:
                scaled = self._apply_agc(samples)
                self._stream.accept_waveform(16000, scaled / 32768.0)
            while self._recognizer.is_ready(self._stream):
                self._recognizer.decode_stream(self._stream)
            return self.current_text()

    def current_text(self) -> str:
        """当前累计文本（供 EOU 判停/直送大模型；无 stream 时为空）。"""
        with self._lock:
            if self._stream is None:
                return ""
            return (self._recognizer.get_result(self._stream) or "").strip()

    # ── ASRProviderBase 契约（离线 artifacts 路径不走本 provider，占位实现）──

    def requires_file(self) -> bool:
        return False

    async def speech_to_text(
        self,
        opus_data: List[bytes],
        session_id: str,
        audio_format="opus",
        artifacts=None,
    ) -> Tuple[Optional[str], Optional[str]]:
        """非逐帧调用入口：整段喂入（兼容基类装配），返回最终累计文本。"""
        self.reset_stream()
        text = ""
        for frame in opus_data:
            text = self.feed_frame(frame)
        return text or "", None
