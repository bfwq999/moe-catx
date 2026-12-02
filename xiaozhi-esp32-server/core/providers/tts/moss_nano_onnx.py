"""MOSS-TTS-Nano 官方 ONNX CPU 版 TTS provider（上游 2026-04-17 release）。

与 `moss_nano.py`（PyTorch 版）的差异：推理走 onnxruntime CPU，官方称效率近 2 倍、
推理图不依赖 PyTorch 权重；其余沿用同一基类链路（48kHz 立体声 wav → 16k opus 下发）。

权重（Apache-2.0，运行期零联网）：
  models/moss_tts_nano_onnx/MOSS-TTS-Nano-100M-ONNX/
  models/moss_tts_nano_onnx/MOSS-Audio-Tokenizer-Nano-ONNX/
  来源 ModelScope OpenMOSS/<同名仓库>（与 HuggingFace OpenMOSS-Team 一致）。
  目录已被 .git/info/exclude 本地排除，不入库。

runtime：`_moss_onnx/` 内为官方 OpenMOSS/MOSS-TTS-Nano 仓库的
  onnx_tts_runtime.py / ort_cpu_runtime.py / text_normalization_pipeline.py /
  tts_robust_normalizer_single_script.py / moss_tts_nano/defaults.py
  原样 vendored（便于跟随上游升级），仅通过 sys.path 注入，不改官方代码。
"""

import asyncio
import os
import sys
import threading

from config.logger import setup_logging
from core.providers.tts.base import TTSProviderBase

TAG = __name__
logger = setup_logging()

_LIB_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "_moss_onnx")


class TTSProvider(TTSProviderBase):
    """官方 ONNX CPU runtime 的本地合成适配器。

    音色二选一：
      - `reference_audio` 非空：零样本克隆该参考音频（推荐，可指定清脆/童声音色）；
      - 留空：使用官方内置音色 `voice`。
    """

    # 同一 model_dir 共享一个 runtime（模型约 763MB，避免重复加载）
    _instances = {}
    _instances_lock = threading.Lock()
    # runtime 内部含可变状态（manifest / rng / KV cache），合成须串行
    _generate_lock = threading.Lock()

    def __init__(self, config, delete_audio_file):
        super().__init__(config, delete_audio_file)
        self.audio_file_type = "wav"
        self.model_dir = config.get("model_dir", "models/moss_tts_nano_onnx")
        # 留空则用内置音色；仓库自带参考音频 models/moss_tts_nano/ref_zh.wav 可直接复用
        self.reference_audio = config.get("reference_audio", "")
        self.voice = config.get("voice", "Junhao")
        self.thread_count = int(config.get("thread_count", 4))
        self.max_new_frames = int(config.get("max_new_frames", 375))
        # 本环境未装 WeTextProcessing；工程 textUtils 已做中文数字归一化，
        # 官方 robust normalizer 仍启用（纯 Python，仅做符号清洗，不展开数字）。
        self.enable_wetext = False
        self.enable_normalize_tts_text = True
        self.sample_mode = config.get("sample_mode", "fixed")
        # 后台预热：冷加载多个 ONNX session 有开销，构造时即起线程避免首句等待
        threading.Thread(target=self._get_runtime, daemon=True).start()

    def _abs(self, p):
        if os.path.isabs(p):
            return p
        return os.path.join(os.getcwd(), p)

    def _get_runtime(self):
        model_dir = self._abs(self.model_dir)
        # thread_count 影响 ONNX session 构造，须纳入缓存键，否则改配置不生效
        key = (model_dir, self.thread_count)
        with self._instances_lock:
            if key not in self._instances:
                if _LIB_DIR not in sys.path:
                    sys.path.insert(0, _LIB_DIR)
                from onnx_tts_runtime import OnnxTtsRuntime

                runtime = OnnxTtsRuntime(
                    model_dir=model_dir,
                    thread_count=self.thread_count,
                    max_new_frames=self.max_new_frames,
                    output_dir=os.path.join(os.getcwd(), "tmp"),
                )
                self._instances[key] = runtime
                logger.bind(tag=TAG).info(
                    f"MOSS-TTS-Nano ONNX CPU 引擎加载完成: {model_dir}, "
                    f"threads={self.thread_count}, "
                    f"内置音色={[v['voice'] for v in runtime.list_builtin_voices()]}"
                )
            return self._instances[key]

    def _synthesize(self, text):
        """同步合成，返回 wav 字节（48kHz 立体声）。"""
        runtime = self._get_runtime()
        tmp_file = self.generate_filename(".wav")
        os.makedirs(os.path.dirname(tmp_file), exist_ok=True)
        try:
            with self._generate_lock:
                prompt_audio_path = (
                    self._abs(self.reference_audio) if self.reference_audio else None
                )
                runtime.synthesize(
                    text=text,
                    voice=None if prompt_audio_path else self.voice,
                    prompt_audio_path=prompt_audio_path,
                    output_audio_path=tmp_file,
                    sample_mode=self.sample_mode,
                    max_new_frames=self.max_new_frames,
                    enable_wetext=self.enable_wetext,
                    enable_normalize_tts_text=self.enable_normalize_tts_text,
                )
            with open(tmp_file, "rb") as f:
                return f.read()
        finally:
            if os.path.exists(tmp_file):
                os.remove(tmp_file)

    async def text_to_speak(self, text, output_file):
        # 推理是 CPU 阻塞操作，放到线程池避免卡住事件循环
        audio_bytes = await asyncio.to_thread(self._synthesize, text)
        if output_file:
            os.makedirs(os.path.dirname(output_file), exist_ok=True)
            with open(output_file, "wb") as f:
                f.write(audio_bytes)
        return audio_bytes
