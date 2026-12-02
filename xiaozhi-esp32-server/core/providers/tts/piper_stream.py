"""Piper 本地流式 TTS provider（20261113_tts-stream T-18，DEC-2=C 主选定稿）。

引擎：piper-tts（MIT，自带 espeak-ng-data，本地加载零联网）；声模型
zh_CN-huayan-{medium,x_low}（rhasspy/piper-voices，MIT，用户离线分发于 models/piper/）。
POC 实测（T-16）：medium RTF=0.042（24×实时）、首块 48~216ms；x_low RTF=0.023。

契约（design §3.4 三层能力模型）：合成接口形态=单向流（SINGLE_STREAM 声明），
文本消费形态=增量直送（每个 LLM 增量即时合成，不聚合、不等标点——AC-80），
音频下发形态=帧级（既有下行链路零改动——设备侧零改动 AC-87）。
表情在合成侧剥离（AC-76 联动：交 TTS 文本零表情）。
"""

import asyncio
import queue
import threading
import time

from config.logger import setup_logging
from core.providers.tts.base import TTSProviderBase
from core.providers.tts.dto.dto import (
    ContentType,
    InterfaceType,
    SentenceType,
)
from core.utils import textUtils
from core.utils.sentence_split import SentenceSplitter
from core.utils.util import pcm_to_data_stream

try:
    import audioop
except ImportError:  # pragma: no cover — 3.13+ 移除时的兼容面（当前锁定 3.10）
    audioop = None

TAG = __name__
logger = setup_logging()

TARGET_SAMPLE_RATE = 16000  # 设备下行 opus 帧率（与既有链路一致）


class TTSProvider(TTSProviderBase):
    def __init__(self, config, delete_audio_file):
        super().__init__(config, delete_audio_file)
        self.interface_type = InterfaceType.SINGLE_STREAM  # AC-79 能力声明
        self.model_dir = config.get(
            "model_dir", "models/piper/zh_CN-huayan-medium"
        )
        self.speed = float(config.get("speed", "1.0") or 1.0)
        self._voice = None
        self._voice_lock = threading.Lock()
        self._voice_ready = threading.Event()
        self._first_audio_queued = False  # 轮内首帧前先排 FIRST（字幕种子）
        self._first_increment_queued_ms = None  # AC-88：首个文本增量入队时刻
        self.first_frame_latency_ms = None  # 首帧延迟（首个增量入队→首个音频帧下发）
        self._ratecv_state = None  # 跨 chunk 连续重采样状态
        self._round_sample_rate = TARGET_SAMPLE_RATE
        # 文本流分叉（T-19）：表情侧吃共享切句整句（与合成侧增量双消费，design §3.4）
        self._splitter = SentenceSplitter(
            strip_fn=textUtils.get_string_no_punctuation_or_emoji
        )
        # 后台预热：避免首句等待（与 moss_nano 同口径）；autoload=false 供测试确定性注入
        self._autoload = str(config.get("autoload", "true")).lower() in ("true", "1", "yes")
        if self._autoload:
            threading.Thread(target=self._load_voice, daemon=True).start()

    # ── 引擎装配（测试经 _set_voice_for_test 注入替身）──────────────────

    @staticmethod
    def _resolve_model_files(model_dir: str):
        """解析声模型文件：model_dir 可为目录（取其中 .onnx）或 onnx 文件路径。

        rhasspy/piper-voices 命名为 `<voice>.onnx` + `<voice>.onnx.json`；
        piper-tts 1.8 的 config 约定为 `<model>.json` → 显式传 config_path。
        """
        import glob
        import os

        if os.path.isdir(model_dir):
            onnx_files = sorted(glob.glob(os.path.join(model_dir, "*.onnx")))
            if not onnx_files:
                raise FileNotFoundError(f"Piper 声模型缺失: {model_dir}")
            onnx_path = onnx_files[0]
        else:
            onnx_path = model_dir
        config_path = onnx_path + ".json"
        return onnx_path, (config_path if os.path.isfile(config_path) else None)

    def _load_voice(self):
        if self._voice_ready.wait(timeout=0.05):
            return  # 已被注入（测试缝）或并发加载完成，让位避免覆盖
        try:
            from piper import PiperVoice

            onnx_path, config_path = self._resolve_model_files(self.model_dir)
            voice = PiperVoice.load(onnx_path, config_path=config_path)
            self._set_voice_for_test(voice)
            logger.bind(tag=TAG).info(f"Piper 流式引擎加载成功: {onnx_path}")
        except Exception as e:
            logger.bind(tag=TAG).error(f"Piper 引擎加载失败: {type(e).__name__}: {e}")

    def _set_voice_for_test(self, voice):
        with self._voice_lock:
            self._voice = voice
        self._voice_ready.set()

    def _get_voice(self):
        if not self._voice_ready.wait(timeout=self.tts_timeout):
            return None
        with self._voice_lock:
            return self._voice

    # ── 增量直送消费线程（重写基类按句聚合口径）────────────────────────

    def tts_text_priority_thread(self):
        while not self.conn.stop_event.is_set():
            try:
                message = self.tts_text_queue.get(timeout=1)
                if self.conn.client_abort:
                    logger.bind(tag=TAG).info("收到打断信息，终止流式TTS文本处理")
                    continue
                if message.sentence_id != self.conn.sentence_id:
                    continue  # 旧轮残留跳过（与基类同口径）

                if message.sentence_type == SentenceType.FIRST:
                    self._first_audio_queued = False
                    self._ratecv_state = None
                    self._splitter.reset()
                    self._mark_first_increment_queued()
                    self.tts_audio_first_sentence = True
                    continue

                if message.content_type == ContentType.FILE:
                    self._process_audio_file_stream(
                        message.content_file, callback=self.handle_opus
                    )
                    continue

                if message.content_type == ContentType.TEXT and message.content_detail:
                    try:
                        self._feed_emote_sidecar(message)  # 表情/字幕旁路（双消费）
                    except Exception as e:  # 旁路失败不拖垮合成侧
                        logger.bind(tag=TAG).warning(f"表情旁路调度失败: {e}")
                    self._synthesize_increment(message)

                if message.sentence_type == SentenceType.LAST:
                    try:
                        self._flush_emote_sidecar(message)
                    except Exception as e:
                        logger.bind(tag=TAG).warning(f"表情旁路冲刷失败: {e}")
                    self.tts_audio_queue.put(
                        (SentenceType.LAST, [], message.content_detail,
                         message.sentence_id)
                    )
            except queue.Empty:
                continue
            except Exception as e:
                logger.bind(tag=TAG).error(
                    f"流式TTS文本处理失败: {type(e).__name__}: {e}"
                )
                continue

    def _schedule_emote(self, raw_text: str):
        if raw_text:
            asyncio.run_coroutine_threadsafe(
                textUtils.send_emote_for_sentence(self.conn, raw_text),
                self.conn.loop,
            )

    def _feed_emote_sidecar(self, message):
        """表情/字幕旁路（文本流分叉 T-19）：增量喂共享切句器，整句产出即扫描下发。

        与合成侧双消费——合成吃增量原文、表情吃共享切句整句（F-14 锚点口径）；
        工具 say DTO（emote_scan=False）不扫（AC-77 同口径）。
        """
        if not getattr(message, "emote_scan", True):
            return
        self._splitter.append(message.content_detail)
        while True:
            seg = self._splitter.next_segment()
            if seg is None:
                break
            self._schedule_emote(self._splitter.last_raw)

    def _flush_emote_sidecar(self, message):
        """轮末残段冲刷：整轮末尾无句尾标点的残段也扫（与基类同口径）。"""
        if not getattr(message, "emote_scan", True):
            return
        while True:
            seg = self._splitter.next_segment()
            if seg is None:
                break
            self._schedule_emote(self._splitter.last_raw)
        tail = self._splitter.flush()
        if tail:
            self._schedule_emote(self._splitter.last_raw)

    def _synthesize_increment(self, message):
        """增量直送合成：单条增量即刻合成并逐帧回填（不聚合、不等标点——AC-80）。"""
        voice = self._get_voice()
        if voice is None:
            logger.bind(tag=TAG).warning("Piper 引擎未就绪，丢弃本增量")
            return
        # 表情剥离（AC-76）：合成输入零表情
        synth_text = textUtils.check_emoji(message.content_detail)
        if not synth_text.strip():
            return
        t0 = time.perf_counter()
        sample_rate = getattr(getattr(voice, "config", None), "sample_rate",
                              TARGET_SAMPLE_RATE)
        pcm_chunks = []
        for chunk in voice.synthesize(synth_text, syn_config=self._syn_config()):
            if self.conn.client_abort:
                logger.bind(tag=TAG).info("合成中收到打断，中止后续帧下发")
                break  # AC-84：打断后不再产出帧
            pcm_chunks.append(chunk.audio_int16_bytes)
        dt_ms = (time.perf_counter() - t0) * 1000
        if not pcm_chunks:
            return
        pcm = b"".join(pcm_chunks)
        if not self._first_audio_queued:
            # 轮首帧前置 FIRST（字幕种子文本=首个增量的原始文本）
            self.tts_audio_queue.put(
                (SentenceType.FIRST, None, message.content_detail, message.sentence_id)
            )
            self._first_audio_queued = True
        self._emit_pcm_frames(pcm, sample_rate, message.sentence_id)
        if (
            self.first_frame_latency_ms is None
            and self._first_increment_queued_ms is not None
        ):
            self.first_frame_latency_ms = max(
                0.0, time.perf_counter() * 1000 - self._first_increment_queued_ms
            )
            logger.bind(tag=TAG).info(
                f"首帧延迟（首个文本增量入队→首个音频帧下发）: "
                f"{self.first_frame_latency_ms:.0f}ms"
            )
        logger.bind(tag=TAG).debug(
            f"流式增量合成: {dt_ms:.0f}ms | {len(pcm) // 2} samples | {synth_text[:12]!r}"
        )

    def _mark_first_increment_queued(self):
        self._first_increment_queued_ms = time.perf_counter() * 1000

    def _syn_config(self):
        try:
            from piper import SynthesisConfig

            return SynthesisConfig(speed=self.speed)
        except Exception:  # pragma: no cover — 合成配置缺省
            return None

    def _emit_pcm_frames(self, pcm: bytes, source_rate: int, sentence_id: str):
        """PCM → 16k 重采样（跨 chunk 连续状态）→ 帧级下发（既有下行链路零改动）。"""
        if source_rate != TARGET_SAMPLE_RATE and audioop is not None:
            pcm, self._ratecv_state = audioop.ratecv(
                pcm, 2, 1, source_rate, TARGET_SAMPLE_RATE, self._ratecv_state
            )
        is_pcm_mode = getattr(self.conn, "audio_format", "opus") == "pcm"
        pcm_to_data_stream(
            pcm,
            is_opus=not is_pcm_mode,
            callback=self.handle_opus,
            sample_rate=TARGET_SAMPLE_RATE,
            opus_encoder=getattr(self.conn, "opus_encoder", None),
        )

    def handle_opus(self, opus_data: bytes):
        """帧回调：与基类同队列契约（帧级下发形态不动）。"""
        self.tts_audio_queue.put(
            (SentenceType.MIDDLE, opus_data, None,
             getattr(self, "current_sentence_id", None))
        )

    async def text_to_speak(self, text, output_file):
        """抽象缝占位：流式形态不经整句落盘路径（保留契约兼容）。"""
        voice = self._get_voice()
        if voice is None:
            return b""
        pcm = b"".join(
            c.audio_int16_bytes for c in voice.synthesize(text, syn_config=self._syn_config())
        )
        import wave as _wave

        if output_file:
            with _wave.open(output_file, "wb") as wf:
                wf.setnchannels(1)
                wf.setsampwidth(2)
                rate = getattr(getattr(voice, "config", None), "sample_rate",
                               TARGET_SAMPLE_RATE)
                wf.setframerate(rate)
                wf.writeframes(pcm)
            return b""
        return pcm

    async def start_session(self, session_id):
        logger.bind(tag=TAG).debug(f"Piper 流式会话开始: {session_id}")

    async def finish_session(self, session_id):
        logger.bind(tag=TAG).debug(f"Piper 流式会话结束: {session_id}")

    async def close(self):
        pass
