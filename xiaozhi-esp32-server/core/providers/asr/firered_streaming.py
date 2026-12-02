"""FireRedASR-Large 判停驱动识别 provider（20261202 用户裁定架构）。

背景（20261130 选型结论）：本地开源生态中不存在"大模型精度 + 原生流式"的中文
ASR——本地流式只有 zipformer/paraformer/Moonshine 等小模型（弱音高噪声下精度
不足）；本地大模型（FireRedASR / Qwen3-ASR / Fun-ASR-Nano）均为非流式。伪流式
（xphh/fireredasr-streaming 同思路）在本工程的落地形态为**判停驱动识别**：

- feed_frame 逐帧累积本话轮 PCM，说话期**不自动识别**（20261130 的周期/停顿
  自动触发已删——RTF≈1.34 追不上实时，并行追赶只制造等待链与竞态，20261201
  真机复盘三连 bug 均出于该复杂度）；
- 静音 ≥ silence_to_evaluate_ms（EOU 段参数，默认 400ms）时，判停评估点经
  ensure_text() 在判停线程内**同步**完成整段识别 → 文本 → EOU 判说完与否；
  没说完继续听，下一个停顿点重复；判停通过后还有 commit_delay_ms 二次确认窗
  （窗内有声帧撤销）与 silence_commit_cap_ms 强制提交兜底；
- finalize_utterance()：提交点查漏兜底（常规路径零补识别）。

约束：全离线（模型三件套在位校验、缺失即报错含下载指引）、运行期零联网、
识别在判停线程/提交线程内执行（RTF≈1.34@4线程，识别耗时≈音频时长×1.34），
解码经 _decode_lock 严格串行。
"""
import asyncio
import os
import threading
from typing import List, Optional, Tuple

import numpy as np

from config.logger import setup_logging
from core.providers.asr.base import ASRProviderBase
from core.providers.asr.dto.dto import InterfaceType
from core.providers.asr.sherpa_onnx_local import CaptureOutput

import sherpa_onnx

TAG = __name__
logger = setup_logging()

DEFAULT_MODEL_DIR = os.path.join(
    "models", "sherpa-onnx-fire-red-asr-large-zh_en-2025-02-16"
)
REQUIRED_FILES = ("encoder.int8.onnx", "decoder.int8.onnx", "tokens.txt")

# 16kHz 16bit 单声道：每毫秒 32 字节
BYTES_PER_MS = 32


class ASRProvider(ASRProviderBase):
    def __init__(self, config: dict, delete_audio_file: bool):
        super().__init__()
        self.interface_type = InterfaceType.LOCAL
        self.model_dir = config.get("model_dir", DEFAULT_MODEL_DIR)
        self.output_dir = config.get("output_dir", "./audio_output")
        self.num_threads = int(config.get("num_threads", 4))
        self.delete_audio_file = delete_audio_file
        # 强制发送前的最小识别帧数（过短视为 VAD 误触，与既有离线路径口径一致）
        self.min_finalize_frames = int(config.get("min_finalize_frames", 15))

        self._resolve_model_files(self.model_dir)
        with CaptureOutput():
            self._model = sherpa_onnx.OfflineRecognizer.from_fire_red_asr(
                encoder=os.path.join(self.model_dir, "encoder.int8.onnx"),
                decoder=os.path.join(self.model_dir, "decoder.int8.onnx"),
                tokens=os.path.join(self.model_dir, "tokens.txt"),
                num_threads=self.num_threads,
                debug=False,
            )
        logger.bind(tag=TAG).info(
            f"FireRedASR-Large 判停驱动识别装配完成: {self.model_dir} "
            f"（说话期不自动识别，识别统一由 EOU 评估点/提交点驱动）"
        )

        # 话轮状态（_lock 保护；feed_frame 在事件循环线程、识别在判停线程/
        # finalize 线程并发访问）
        self._lock = threading.Lock()
        self._utterance_pcm: List[bytes] = []
        self._current_text = ""
        self._recognized_frames = 0  # 最近一次识别覆盖的帧数
        self._voice_bytes_total = 0  # 累积语音帧字节（覆盖判据用）
        self._recognized_voice_bytes = 0  # 最近一次识别覆盖的语音字节
        self._frames_since_voice = 0  # 连续非语音帧计数（闲时裁剪用）
        # 解码串行锁：ensure_text（判停线程）与 finalize（提交线程）共用同一
        # 模型，并发解码 ONNX 曾致线程挂死 → ASR 链路卡死（真机复盘）
        self._decode_lock = threading.Lock()

    @staticmethod
    def _resolve_model_files(model_dir: str):
        """FireRedASR 三件套在位校验，缺失即报错并给出下载指引（零联网不隐式下载）。"""
        missing = [
            name
            for name in REQUIRED_FILES
            if not os.path.isfile(os.path.join(model_dir, name))
        ]
        if missing:
            raise FileNotFoundError(
                f"FireRedASR 模型文件缺失: {missing}；请将 "
                f"csukuangfj/sherpa-onnx-fire-red-asr-large-zh_en-2025-02-16 "
                f"(ModelScope/HuggingFace) 中的 {' / '.join(REQUIRED_FILES)} "
                f"下载到目录 {model_dir} 后重启服务"
            )

    # ── 逐帧累积接口（判停驱动识别：说话期只累积，不触发识别）──────────

    def feed_frame(self, pcm_frame: bytes, audio_have_voice: bool = False):
        """全帧累积 PCM 与语音字节统计（20261202 判停驱动识别 + 全帧喂入口径）。

        说话期不自动识别，识别统一由 EOU 评估点 ensure_text() 与提交点
        finalize_utterance() 驱动。**全帧喂入（含静音帧）**：VAD 窗口判定上升沿
        （≥3/5 帧有声）之前的句首语音帧也必须累积，否则识别输入缺句首——真机
        复盘 20261202：「你说声音能不听」被旧门控挡成「声音怎么不听」。
        闲时（连续静音 >50 帧 ≈3s）裁剪到最近 10 帧：防长静音无限累积，10 帧
        同时作为下一话轮的句首预卷。
        """
        with self._lock:
            self._utterance_pcm.append(pcm_frame)
            if audio_have_voice:
                self._frames_since_voice = 0
                self._voice_bytes_total += len(pcm_frame)
            else:
                self._frames_since_voice += 1
                if self._frames_since_voice > 50 and len(self._utterance_pcm) > 10:
                    self._utterance_pcm = self._utterance_pcm[-10:]
                    self._recognized_frames = min(
                        self._recognized_frames, len(self._utterance_pcm)
                    )

    def _has_unrecognized_audio(self) -> bool:
        """覆盖判据：有未识别的语音内容，或本话轮从未识别过（快照必含未覆盖音频，
        含 VAD 门控挡光场景——20261201 真机复盘）。"""
        return (
            self._voice_bytes_total > self._recognized_voice_bytes
            or self._recognized_frames == 0
        )

    def ensure_text(self):
        """判停评估点驱动（turn_taking._evaluate 在判停线程内同步调用）：
        把整段识别推进到当前累积音频，返回时 current_text() 即最新文本。

        无未识别音频 ⇒ no-op（同一话轮的重复评估零识别开销）。
        识别失败保留旧文本并告警（判停链路不中断）。
        """
        with self._lock:
            if not self._has_unrecognized_audio():
                return
            snapshot = b"".join(self._utterance_pcm)
            covered_frames = len(self._utterance_pcm)
            covered_voice = self._voice_bytes_total
        try:
            with self._decode_lock:
                text = self._recognize_sync(snapshot)
        except Exception as e:  # noqa: BLE001 — 识别失败保留旧文本，判停继续
            logger.bind(tag=TAG).warning(
                f"判停驱动整段识别失败（保留旧文本）: {type(e).__name__}: {e}"
            )
            return
        with self._lock:
            self._current_text = text
            self._recognized_frames = covered_frames
            self._recognized_voice_bytes = covered_voice

    def _trim_silence(self, pcm_bytes: bytes) -> bytes:
        """识别前裁掉快照首尾静音（各保留 300ms 余量）。

        全帧喂入后快照含大量静音（闲帧预卷、句间停顿、判停静音期），而
        FireRed 识别耗时≈快照时长×1.34——静音在白白烧 RTF（20261202 延迟
        复盘：4.56s 快照仅 56% 有声）。60ms 块 rms 对比全局底噪（10 分位）
        ×3 的能量口径裁剪，numpy 向量化、微秒级；无法定位语音时原样返回。
        """
        samples = np.frombuffer(pcm_bytes, dtype=np.int16)
        chunk = 960  # 60ms @16k
        n_blocks = len(samples) // chunk
        if n_blocks < 3:
            return pcm_bytes
        blocks = samples[: n_blocks * chunk].reshape(n_blocks, chunk)
        rms = np.sqrt((blocks.astype(np.float32) ** 2).mean(axis=1))
        threshold = max(float(np.percentile(rms, 10)) * 3.0, 30.0)
        voiced = np.nonzero(rms > threshold)[0]
        if voiced.size == 0:
            return pcm_bytes  # 纯静音：原样（识别空文本路径）
        pad = 5  # 首尾各保留 300ms
        start = max(0, int(voiced[0]) - pad) * chunk
        end = min(n_blocks, int(voiced[-1]) + pad + 1) * chunk
        return samples[start:end].tobytes()

    def _recognize_sync(self, pcm_bytes: bytes) -> str:
        """同步整段识别（FireRedASR-Large）：16k16bit PCM → 文本。

        识别前先裁首尾静音（_trim_silence），快照只留有效语音±300ms。
        """
        pcm_bytes = self._trim_silence(pcm_bytes)
        samples = np.frombuffer(pcm_bytes, dtype=np.int16).astype(np.float32) / 32768.0
        s = self._model.create_stream()
        s.accept_waveform(16000, samples)
        self._model.decode_stream(s)
        return (s.result.text or "").strip()

    def current_text(self) -> str:
        """当前累计文本（供 EOU 判停/直送大模型；无识别结果时为空）。"""
        with self._lock:
            return self._current_text

    def reset_stream(self):
        """判停提交后开新话轮：清空累积缓冲与文本（base 在提交点调用）。"""
        with self._lock:
            self._utterance_pcm.clear()
            self._current_text = ""
            self._recognized_frames = 0
            self._voice_bytes_total = 0
            self._recognized_voice_bytes = 0
            self._frames_since_voice = 0

    async def finalize_utterance(self, conn, pcm_frames) -> str:
        """判停提交点（base 钩子）：返回最终直送文本（与判停文本同源）。

        判停驱动架构下常规路径**零补识别**：评估点 ensure_text() 已把识别推进
        到评估当刻音频，且提交窗内新语音会撤销判停（revoked_by_voice），提交
        时音频必已覆盖。此处仅作查漏兜底：评估后到提交之间若仍有未覆盖语音
        （如极端时序），补最后一次识别。同步工作在独立线程执行（不阻塞事件
        循环），解码经 _decode_lock 与 ensure_text 串行。
        """
        if len(pcm_frames) < self.min_finalize_frames:
            # 过短视为 VAD 误触：返回判停当刻文本，由既有文本长度门自然丢弃
            return self.current_text()

        def _finalize_sync() -> str:
            # 先判覆盖再出锁（current_text() 内部也拿 _lock，锁内调用会死锁）
            with self._lock:
                need_recognize = self._has_unrecognized_audio()
            if not need_recognize:
                return self.current_text()
            with self._decode_lock:
                text = self._recognize_sync(b"".join(pcm_frames))
            with self._lock:
                self._current_text = text
                self._recognized_frames = len(pcm_frames)
                self._recognized_voice_bytes = self._voice_bytes_total
            return text

        return await asyncio.to_thread(_finalize_sync)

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
        pcm_frames = self.decode_opus(list(opus_data))
        for frame in pcm_frames:
            self.feed_frame(frame, audio_have_voice=True)
        return await self.finalize_utterance(None, list(pcm_frames)), None
