"""Kokoro v1.1-zh + misaki[zh] 中文前端（方案 C，整句合成）。

与 `sherpa_onnx.py` 的区别：sherpa-onnx 导出的中文前端只做
「jieba 分词 → 逐字查注音表 → 按单字调念」，不做三声变调 /「一、不」变调 / 轻声，
听感带腔。这里改用上游 `misaki.zh.ZHG2P(version="1.1")` 生成带变调与多音字消歧
的注音音素，再交给 kokoro-onnx 的 v1.1-zh ONNX 推理，保留 Kokoro 音色。

权重（Apache-2.0，运行期零联网，目录已本地排除不入库）：
  models/kokoro_v11_misaki/onnx/model.onnx    onnx-community 导出的 fp32（int8 版含
                                              ConvInteger，当前 ORT CPU 不支持）
  models/kokoro_v11_misaki/voices.npz         103 个音色，由 voices/*.bin 合并为
                                              (510, 1, 256) 的 npz
  models/kokoro_v11_misaki/vocab_config.json  hexgrad 官方 171 条注音音素词表
依赖以 `pip install --no-deps` 安装，避免 kokoro-onnx 把 numpy 升到 2.x 破坏 torch。

英文片段由 espeak-ng（phonemizer + espeakng_loader，均离线）转成 IPA 音素，作为
misaki 的 en_callable 接入，因此中英混读可用，无需 spacy、无需运行期下载模型。
极少数词表外 IPA（如 ɚ）替换为等价音素；可用 enable_english_g2p: false 关闭。

标点停顿：kokoro-onnx 的 trim=True 会裁掉句尾静音，而 pause_after 只在分批边界
补回停顿（短句只有一个 batch → 补回 0），所以这里按标点分段合成、段间插入静音。
sentence_pause_ms / clause_pause_ms / tail_pause_ms 可调，pause_on_punctuation 可关。
"""

import asyncio
import io
import os
import re
import threading

import numpy as np
import soundfile as sf

from config.logger import setup_logging
from core.providers.tts.base import TTSProviderBase

TAG = __name__
logger = setup_logging()


class TTSProvider(TTSProviderBase):
    """整句合成：misaki 音素 → Kokoro v1.1-zh ONNX → 16bit wav。"""

    # 角色音色映射（20261115_xiaozhi-role F-20，AC-112）：性别由 zf_/zm_ 前缀
    # 保证；v1.1-zh 的编号音色无官方年龄标注，年龄档按「女/男各取不同编号 +
    # 语速微调」近似（幼快、老慢）。修改前请先试听核对听感区分度。
    VOICE_MAP = {
        "male": {
            "infant": {"voice": "zm_009", "speed": 1.20},
            "child": {"voice": "zm_010", "speed": 1.15},
            "teen": {"voice": "zm_011", "speed": 1.05},
            "youth": {"voice": "zm_012", "speed": 1.0},
            "middle": {"voice": "zm_013", "speed": 0.95},
            "senior": {"voice": "zm_014", "speed": 0.85},
        },
        "female": {
            "infant": {"voice": "zf_002", "speed": 1.20},
            "child": {"voice": "zf_003", "speed": 1.15},
            "teen": {"voice": "zf_004", "speed": 1.05},
            "youth": {"voice": "zf_001", "speed": 1.0},
            "middle": {"voice": "zf_017", "speed": 0.95},
            "senior": {"voice": "zf_018", "speed": 0.85},
        },
    }

    # 324MB 模型 + jieba 词典按目录共享，避免每连接重复加载
    _instances = {}
    _instances_lock = threading.Lock()
    # onnxruntime session 与 G2P 状态串行使用
    _generate_lock = threading.Lock()

    def __init__(self, config, delete_audio_file):
        super().__init__(config, delete_audio_file)
        self.audio_file_type = "wav"
        self.model_dir = config.get("model_dir", "models/kokoro_v11_misaki")
        self.model_file = config.get("model_file", "onnx/model.onnx")
        self.voices_file = config.get("voices_file", "voices.npz")
        self.vocab_config = config.get("vocab_config", "vocab_config.json")
        self.voice = config.get("voice", "zf_001")
        self.speed = float(config.get("speed", 1.0))
        self.enable_english_g2p = str(
            config.get("enable_english_g2p", "true")
        ).lower() in ("true", "1", "yes")
        # 标点停顿：kokoro-onnx 的 trim=True 会裁掉句尾静音，且 pause_after 只在
        # 分批边界生效（短句只有一个 batch → 补回 0），所以这里显式按标点分段补静音。
        self.pause_on_punctuation = str(
            config.get("pause_on_punctuation", "true")
        ).lower() in ("true", "1", "yes")
        self.sentence_pause_ms = int(config.get("sentence_pause_ms", 300))
        self.clause_pause_ms = int(config.get("clause_pause_ms", 160))
        self.tail_pause_ms = int(config.get("tail_pause_ms", 120))
        # 后台预热：冷加载 ONNX session + jieba 词典有开销
        threading.Thread(target=self._get_engine, daemon=True).start()

    # 中文标点全量切；英文标点仅在后跟空白/结尾时切（避免拆开 U.S. 这类缩写）
    _SPLIT_RE = re.compile(r"([，、；：。！？]+|[,.!?;:]+(?=\s|$))")
    _PUNCT_RE = re.compile(r"^[，、；：。！？,.!?;:]+$")
    _SENTENCE_MARKS = set("。！？.!?")

    @classmethod
    def _split_by_punctuation(cls, text):
        """切成 [(子句, 其后标点)]；无标点时返回单段。"""
        segments, buf = [], ""
        for part in cls._SPLIT_RE.split(text):
            if not part:
                continue
            if cls._PUNCT_RE.fullmatch(part):
                if buf.strip():
                    segments.append((buf.strip(), part))
                buf = ""
            else:
                buf += part
        if buf.strip():
            segments.append((buf.strip(), ""))
        return segments or [(text, "")]

    def _abs(self, p):
        return p if os.path.isabs(p) else os.path.join(os.getcwd(), p)

    def _build_en_g2p(self):
        """构造 misaki 的英文 en_callable：espeak-ng → IPA → 对齐 v1.1-zh 词表。"""
        import json

        import espeakng_loader
        from phonemizer import phonemize
        from phonemizer.backend.espeak.wrapper import EspeakWrapper

        # espeakng_loader 自带 lib + data，显式指定避免落到编译机的陈旧路径
        EspeakWrapper.set_library(espeakng_loader.get_library_path())
        EspeakWrapper.set_data_path(espeakng_loader.get_data_path())

        vocab_path = os.path.join(self._abs(self.model_dir), self.vocab_config)
        with open(vocab_path, encoding="utf-8") as f:
            vocab = json.load(f)["vocab"]
        # 词表外的少量 IPA 用等价音素替换，避免 tokenizer 静默丢字符
        replace = {"ɚ": "əɹ"}

        def en_callable(text):
            phonemes = phonemize(
                text, language="en-us", backend="espeak", strip=True
            ) or ""
            return "".join(
                c if (c in vocab or c.isspace()) else replace.get(c, "")
                for c in phonemes
            )

        return en_callable

    def _get_engine(self):
        key = (
            self._abs(self.model_dir),
            self._abs(self.vocab_config),
            self.enable_english_g2p,
        )
        with self._instances_lock:
            if key not in self._instances:
                from misaki import zh
                from kokoro_onnx import Kokoro

                en_callable = None
                if self.enable_english_g2p:
                    try:
                        en_callable = self._build_en_g2p()
                    except Exception as e:
                        logger.bind(tag=TAG).warning(
                            f"英文 G2P 初始化失败，退回纯中文: {type(e).__name__}: {e}"
                        )
                g2p = zh.ZHG2P(version="1.1", en_callable=en_callable)
                engine = Kokoro(
                    os.path.join(self._abs(self.model_dir), self.model_file),
                    os.path.join(self._abs(self.model_dir), self.voices_file),
                    vocab_config=os.path.join(self._abs(self.model_dir), self.vocab_config),
                )
                self._instances[key] = (g2p, engine)
                logger.bind(tag=TAG).info(
                    f"Kokoro v1.1-zh + misaki 引擎加载完成: {key[0]}, "
                    f"音色数={len(engine.voices.files)}, 默认音色={self.voice}, "
                    f"英文G2P={'开' if en_callable else '关'}"
                )
            return self._instances[key]

    def _synthesize(self, text):
        g2p, engine = self._get_engine()
        segments = (
            self._split_by_punctuation(text)
            if self.pause_on_punctuation
            else [(text, "")]
        )
        pieces, sample_rate = [], None
        last_idx = len(segments) - 1
        for idx, (segment_text, punct) in enumerate(segments):
            phonemes, _ = g2p(segment_text)
            if not phonemes:
                continue
            with self._generate_lock:
                samples, sr = engine.create(
                    phonemes,
                    voice=self.voice,
                    speed=self.speed,
                    is_phonemes=True,
                )
            sample_rate = sr
            pieces.append(np.asarray(samples, dtype=np.float32))
            # 末段只补 tail_pause，避免「标点停顿 + 尾停顿」叠加造成拖尾
            if punct and idx < last_idx:
                pause_ms = (
                    self.sentence_pause_ms
                    if set(punct) & self._SENTENCE_MARKS
                    else self.clause_pause_ms
                )
                if pause_ms > 0:
                    pieces.append(np.zeros(int(sr * pause_ms / 1000), dtype=np.float32))
        if not pieces:
            return b""
        # 每段末尾补一点静音：基类按句分多次调用，保证句与句之间也有间隔
        if self.pause_on_punctuation and self.tail_pause_ms > 0:
            pieces.append(
                np.zeros(
                    int(sample_rate * self.tail_pause_ms / 1000), dtype=np.float32
                )
            )
        audio = np.concatenate(pieces)
        buf = io.BytesIO()
        sf.write(buf, audio, sample_rate, format="WAV", subtype="PCM_16")
        return buf.getvalue()

    async def text_to_speak(self, text, output_file):
        wav_bytes = await asyncio.to_thread(self._synthesize, text)
        if output_file:
            parent = os.path.dirname(output_file)
            if parent:
                os.makedirs(parent, exist_ok=True)
            with open(output_file, "wb") as f:
                f.write(wav_bytes)
        return wav_bytes
