import asyncio
import io
import json
import os
import re
import threading
import time
import wave
from typing import Dict, List, Optional

import aiohttp
import requests
from urllib.parse import urlparse, parse_qs

from config.logger import setup_logging
from core.utils.cache.manager import cache_manager
from core.utils.cache.config import CacheType

TAG = __name__
logger = setup_logging()

# --------------------------------------------------------------------------- #
# 全局声纹提供者注册表：client_id -> provider 实例
# 连接建立时由 connection.py 注册，HTTP 运行时管理端点（VoiceprintHandler）
# 据此按客户端定位对应的声纹库，实现多客户端隔离下的声纹增删查。
# --------------------------------------------------------------------------- #
_VOICEPRINT_REGISTRY: Dict[str, "BaseVoiceprintProvider"] = {}
_REGISTRY_LOCK = threading.Lock()


def register_voiceprint_provider(client_id: str, provider: "BaseVoiceprintProvider") -> None:
    """注册某客户端的声纹提供者（连接建立时调用，供 HTTP 管理端点定位）"""
    if not client_id:
        return
    with _REGISTRY_LOCK:
        _VOICEPRINT_REGISTRY[client_id] = provider


def unregister_voiceprint_provider(client_id: str) -> None:
    """注销某客户端的声纹提供者（连接关闭时调用，避免内存泄漏）"""
    if not client_id:
        return
    with _REGISTRY_LOCK:
        _VOICEPRINT_REGISTRY.pop(client_id, None)


def get_voiceprint_provider(client_id: str) -> Optional["BaseVoiceprintProvider"]:
    """按客户端标识获取已注册的声纹提供者（HTTP 管理端点使用）"""
    if not client_id:
        return None
    with _REGISTRY_LOCK:
        return _VOICEPRINT_REGISTRY.get(client_id)


class BaseVoiceprintProvider:
    """声纹识别服务提供者基类

    子类需实现 :meth:`identify_speaker`，并通过 ``enabled`` 标记是否可用。
    公共配置（speakers / speaker_map / similarity_threshold）在此统一解析。

    ``client_id`` 用于多客户端隔离（通常为设备唯一标识 device_id），
    子类（如本地模式）据此将声纹库按客户端分开存储。
    """

    # 是否直接消费 16k/16bit/mono 裸 PCM；子类可覆盖为 True 以跳过 WAV 封装与解码
    accepts_pcm = False

    def __init__(self, config: dict, client_id: Optional[str] = None):
        self.speakers = config.get("speakers", [])
        self.speaker_map = self._parse_speakers()
        # 声纹识别相似度阈值，默认0.4
        self.similarity_threshold = float(config.get("similarity_threshold", 0.4))
        self.client_id = client_id
        self.enabled = False

    def _parse_speakers(self) -> Dict[str, Dict[str, str]]:
        """解析说话人配置（speaker_id,名称,描述）"""
        speaker_map = {}
        for speaker_str in self.speakers:
            try:
                parts = speaker_str.split(",", 2)
                if len(parts) >= 3:
                    speaker_id, name, description = parts[0].strip(), parts[1].strip(), parts[2].strip()
                    speaker_map[speaker_id] = {
                        "name": name,
                        "description": description,
                    }
            except Exception as e:
                logger.bind(tag=TAG).warning(f"解析说话人配置失败: {speaker_str}, 错误: {e}")
        return speaker_map

    async def identify_speaker(self, audio_data: bytes, session_id: str) -> Optional[str]:
        """识别说话人，返回说话人名称；无法识别/禁用时返回 None 或 '未知说话人'"""
        raise NotImplementedError

    # ------------------------------------------------------------------ #
    # 运行时管理（子类按需实现；HTTP 模式默认不支持）
    # ------------------------------------------------------------------ #
    def enroll_speaker(self, speaker_id: str, audio_data: bytes) -> bool:
        """运行时注册/更新说话人声纹（本地模式支持）"""
        raise NotImplementedError("当前声纹模式不支持运行时注册")

    def enroll_speaker_by_name(self, name: str, audio_data: bytes) -> bool:
        """按姓名自动登记说话人声纹（默认不支持，由子类覆盖）"""
        logger.bind(tag=TAG).warning("当前声纹模式不支持按姓名自动登记")
        return False

    def delete_speaker(self, speaker_id: str) -> bool:
        """运行时删除说话人声纹（本地模式支持）"""
        raise NotImplementedError("当前声纹模式不支持运行时删除")

    def list_speakers(self) -> List[Dict[str, object]]:
        """列出当前已配置的说话人及注册状态（enrolled 基于内存，未加载模型时可能全 False）"""
        return [
            {
                "speaker_id": sid,
                "name": info["name"],
                "enrolled": sid in getattr(self, "_enroll_embeddings", {}),
            }
            for sid, info in self.speaker_map.items()
        ]


class HttpVoiceprintProvider(BaseVoiceprintProvider):
    """声纹识别服务提供者（远程 HTTP 模式）

    对接外部声纹识别服务（如基于 3D-Speaker 的 voiceprint-api），
    通过 ``/voiceprint/identify`` 与 ``/voiceprint/health`` 接口完成识别。
    由于每个连接都创建独立实例并从自身 config 读取 speakers，
    在 private_config 下发不同 voiceprint 时天然实现客户端隔离。
    """

    def __init__(self, config: dict, client_id: Optional[str] = None):
        super().__init__(config, client_id)
        self.original_url = config.get("url", "")
        self.speaker_ids = []

        if not self.original_url:
            logger.bind(tag=TAG).warning("声纹识别URL未配置，声纹识别将被禁用")
            self.enabled = False
            return

        # 解析URL和key
        parsed_url = urlparse(self.original_url)
        base_url = f"{parsed_url.scheme}://{parsed_url.netloc}"

        # 从查询参数中提取key
        query_params = parse_qs(parsed_url.query)
        self.api_key = query_params.get("key", [""])[0]

        if not self.api_key:
            logger.bind(tag=TAG).error("URL中未找到key参数，声纹识别将被禁用")
            self.enabled = False
            return

        # 构造identify接口地址
        self.api_url = f"{base_url}/voiceprint/identify"

        # 提取speaker_ids
        for speaker_str in self.speakers:
            try:
                parts = speaker_str.split(",", 2)
                if len(parts) >= 1:
                    speaker_id = parts[0].strip()
                    self.speaker_ids.append(speaker_id)
            except Exception:
                continue

        # 检查是否有有效的说话人配置
        if not self.speaker_ids:
            logger.bind(tag=TAG).warning("未配置有效的说话人，声纹识别将被禁用")
            self.enabled = False
            return

        # 进行健康检查，验证服务器是否可用
        if self._check_server_health():
            self.enabled = True
            logger.bind(tag=TAG).info(
                f"声纹识别已启用(HTTP): API={self.api_url}, 说话人={len(self.speaker_ids)}个, "
                f"相似度阈值={self.similarity_threshold}, 客户端={self.client_id}"
            )
        else:
            self.enabled = False
            logger.bind(tag=TAG).warning(f"声纹识别服务器不可用，声纹识别已禁用: {self.api_url}")

    def _check_server_health(self) -> bool:
        """检查声纹识别服务器健康状态"""
        if not self.api_url or not self.api_key:
            return False

        cache_key = f"{self.api_url}:{self.api_key}"

        # 检查缓存
        cached_result = cache_manager.get(CacheType.VOICEPRINT_HEALTH, cache_key)
        if cached_result is not None:
            logger.bind(tag=TAG).debug(f"使用缓存的健康状态: {cached_result}")
            return cached_result

        # 缓存过期或不存在
        logger.bind(tag=TAG).info("执行声纹服务器健康检查")

        try:
            # 健康检查URL
            parsed_url = urlparse(self.api_url)
            health_url = f"{parsed_url.scheme}://{parsed_url.netloc}/voiceprint/health?key={self.api_key}"

            # 发送健康检查请求
            response = requests.get(health_url, timeout=3)

            if response.status_code == 200:
                result = response.json()
                if result.get("status") == "healthy":
                    logger.bind(tag=TAG).info("声纹识别服务器健康检查通过")
                    is_healthy = True
                else:
                    logger.bind(tag=TAG).warning(f"声纹识别服务器状态异常: {result}")
                    is_healthy = False
            else:
                logger.bind(tag=TAG).warning(f"声纹识别服务器健康检查失败: HTTP {response.status_code}")
                is_healthy = False

        except requests.exceptions.ConnectTimeout:
            logger.bind(tag=TAG).warning("声纹识别服务器连接超时")
            is_healthy = False
        except requests.exceptions.ConnectionError:
            logger.bind(tag=TAG).warning("声纹识别服务器连接被拒绝")
            is_healthy = False
        except Exception as e:
            logger.bind(tag=TAG).warning(f"声纹识别服务器健康检查异常: {e}")
            is_healthy = False

        # 使用全局缓存管理器缓存结果
        cache_manager.set(CacheType.VOICEPRINT_HEALTH, cache_key, is_healthy)
        logger.bind(tag=TAG).info(f"健康检查结果已缓存: {is_healthy}")

        return is_healthy

    async def identify_speaker(self, audio_data: bytes, session_id: str) -> Optional[str]:
        """识别说话人（远程 HTTP）"""
        if not self.enabled or not self.api_url or not self.api_key:
            logger.bind(tag=TAG).debug("声纹识别功能已禁用或未配置，跳过识别")
            return None

        try:
            api_start_time = time.monotonic()

            # 准备请求头
            headers = {
                "Authorization": f"Bearer {self.api_key}",
                "Accept": "application/json",
            }

            # 准备multipart/form-data数据
            data = aiohttp.FormData()
            data.add_field("speaker_ids", ",".join(self.speaker_ids))
            data.add_field("file", audio_data, filename="audio.wav", content_type="audio/wav")

            timeout = aiohttp.ClientTimeout(total=10)

            # 网络请求
            async with aiohttp.ClientSession(timeout=timeout) as session:
                async with session.post(self.api_url, headers=headers, data=data) as response:

                    if response.status == 200:
                        result = await response.json()
                        speaker_id = result.get("speaker_id")
                        score = result.get("score", 0)
                        total_elapsed_time = time.monotonic() - api_start_time

                        logger.bind(tag=TAG).info(f"声纹识别耗时: {total_elapsed_time:.3f}s")

                        # 相似度阈值检查
                        if score < self.similarity_threshold:
                            logger.bind(tag=TAG).warning(
                                f"声纹识别相似度{score:.3f}低于阈值{self.similarity_threshold}"
                            )
                            return "未知说话人"

                        if speaker_id and speaker_id in self.speaker_map:
                            result_name = self.speaker_map[speaker_id]["name"]
                            logger.bind(tag=TAG).info(f"声纹识别成功: {result_name} (相似度: {score:.3f})")
                            return result_name
                        else:
                            logger.bind(tag=TAG).warning(f"未识别的说话人ID: {speaker_id}")
                            return "未知说话人"
                    else:
                        logger.bind(tag=TAG).error(f"声纹识别API错误: HTTP {response.status}")
                        return None

        except asyncio.TimeoutError:
            elapsed = time.monotonic() - api_start_time
            logger.bind(tag=TAG).error(f"声纹识别超时: {elapsed:.3f}s")
            return None
        except Exception as e:
            elapsed = time.monotonic() - api_start_time
            logger.bind(tag=TAG).error(f"声纹识别失败: {e}")
            return None


class LocalVoiceprintProvider(BaseVoiceprintProvider):
    """本地声纹识别服务提供者（基于 3D-Speaker / CAM++，无需外部服务）

    本地推理可直接消费裸 PCM，声明 ``accepts_pcm=True`` 让 ASR 层跳过
    WAV 封装与 torchaudio 解码的重复开销。

    依赖 ``speakerlab``（3D-Speaker 推理库）与 ``modelscope`` 下载模型权重。
    说话人声纹从 ``enroll_dir`` 下的 ``<speaker_id>.wav`` / ``<speaker_id>.pcm``
    文件在启动时提取并缓存，识别时对输入音频提取 embedding 做 1:N 余弦相似度比对。

    **多客户端隔离**：当传入 ``client_id`` 且开启 ``per_client_isolation``（默认开启）时，
    每个客户端的注册音频目录与声纹缓存会自动按 ``client_id`` 分开，互不干扰。

    安装依赖::

        pip install git+https://github.com/modelscope/3D-Speaker.git
    """

    accepts_pcm = True

    # CAM++ 模型配置（取自 3D-Speaker speakerlab/bin/infer_sv.py）
    SUPPORTS = {
        "iic/speech_campplus_sv_zh-cn_16k-common": {
            "model_pt": "campplus_cn_common.bin",
            "revision": "v1.0.0",
            "obj": "speakerlab.models.campplus.DTDNN.CAMPPlus",
            "args": {"feat_dim": 80, "embedding_size": 192},
        },
        "iic/speech_campplus_sv_zh_en_16k-common_advanced": {
            "model_pt": "campplus_cn_en_common.pt",
            "revision": "v1.0.0",
            "obj": "speakerlab.models.campplus.DTDNN.CAMPPlus",
            "args": {"feat_dim": 80, "embedding_size": 192},
        },
        "iic/speech_campplus_sv_en_voxceleb_16k": {
            "model_pt": "campplus_voxceleb.bin",
            "revision": "v1.0.2",
            "obj": "speakerlab.models.campplus.DTDNN.CAMPPlus",
            "args": {"feat_dim": 80, "embedding_size": 512},
        },
    }
    DEFAULT_MODEL_ID = "iic/speech_campplus_sv_zh-cn_16k-common"

    def __init__(self, config: dict, client_id: Optional[str] = None):
        super().__init__(config, client_id)
        local_cfg = config.get("local", {}) or {}
        self.model_id = local_cfg.get("model_id") or config.get("model_id") or self.DEFAULT_MODEL_ID
        self.local_model_dir = local_cfg.get("local_model_dir", "./models/voiceprint")
        self.enroll_dir = local_cfg.get("enroll_dir", "./data/voiceprint/enroll")
        self.enroll_cache = local_cfg.get(
            "enroll_cache", "./data/voiceprint/enroll_embeddings.json"
        )
        # 多客户端声纹库隔离（默认开启）
        self.per_client_isolation = bool(local_cfg.get("per_client_isolation", True))

        # 按客户端隔离声纹库：每个客户端独立的注册音频目录与缓存文件
        if self.per_client_isolation and self.client_id:
            safe_id = self._safe_client_id(self.client_id)
            self.enroll_dir = os.path.join(self.enroll_dir, safe_id)
            cache_base, cache_ext = os.path.splitext(self.enroll_cache)
            self.enroll_cache = f"{cache_base}_{safe_id}{cache_ext}"
            logger.bind(tag=TAG).info(
                f"本地声纹库已按客户端隔离: client={safe_id} -> {self.enroll_dir}"
            )

        # 自动登记声纹开关（默认开启）
        auto_cfg = config.get("auto_enroll", {}) or {}
        self.auto_enroll_enabled = bool(auto_cfg.get("enabled", True))

        # 动态说话人 roster：持久化自动登记的未预配置说话人，重启可重载
        cache_base, cache_ext = os.path.splitext(self.enroll_cache)
        safe_id = self._safe_client_id(self.client_id) if self.client_id else "default"
        self._dynamic_roster_path = f"{cache_base}_speakers_{safe_id}{cache_ext}"
        self._load_dynamic_speakers()

        # 说话人说话频率 + 设备保留上限（仅保留 Top-N 最常说者，超出裁剪最低频）
        self.max_speakers = int(auto_cfg.get("max_speakers", 5))
        self._freq_path = f"{cache_base}_freq_{safe_id}{cache_ext}"
        self._speaker_freq: Dict[str, int] = {}
        self._load_freq()

        # 最近一次识别音频/embedding：供自动登记复用，替代连接对象上的临时暂存
        # （不把未知说话人 WAV 挂在 conn 上；且自动登记直接复用识别阶段已算出的 embedding，避免重复提取）
        self._last_audio = None
        self._last_embedding = None
        # 最近一次识别命中的已知说话人 speaker_id（未知时置 None）：
        # 自动登记的改名判定依据——命中后用户自称新名字 ⇒ 更名既有记录而非插入新条目
        self._last_speaker_id: Optional[str] = None

        self._model = None
        self._fbank = None
        self._device = None
        self._enroll_embeddings: Dict[str, List[float]] = {}
        self._lock = threading.Lock()
        self._loaded = False

        if self.model_id not in self.SUPPORTS:
            logger.bind(tag=TAG).error(f"不支持的本地声纹模型: {self.model_id}")
            self.enabled = False
            return

        if not self.speaker_map:
            logger.bind(tag=TAG).warning("本地声纹模式未配置 speakers，声纹识别将被禁用")
            self.enabled = False
            return

        # 尝试导入 speakerlab（3D-Speaker 推理库），失败则禁用本地模式
        try:
            from speakerlab.process.processor import FBank
            from speakerlab.utils.builder import dynamic_import

            self._FBank = FBank
            self._dynamic_import = dynamic_import
        except Exception as e:
            logger.bind(tag=TAG).error(
                f"导入 speakerlab 失败，本地声纹识别不可用: {e}。"
                f"请安装 3D-Speaker: pip install git+https://github.com/modelscope/3D-Speaker.git"
            )
            self.enabled = False
            return

        self.enabled = True
        logger.bind(tag=TAG).info(
            f"本地声纹识别已启用(后台预热): 模型={self.model_id}, 说话人={len(self.speaker_map)}个, "
            f"阈值={self.similarity_threshold}, 客户端={self.client_id}"
        )
        # 连接建立阶段即预热模型权重与注册声纹，避免首次识别时加载阻塞 ASR 结果下发
        self._warmup_thread = threading.Thread(
            target=self._warmup,
            name=f"voiceprint-warmup-{self.client_id or 'default'}",
            daemon=True,
        )
        self._warmup_thread.start()

    @staticmethod
    def _safe_client_id(client_id: str) -> str:
        """将客户端标识转换为安全文件名（替换非法字符）"""
        return re.sub(r"[^A-Za-z0-9_.-]", "_", str(client_id))

    # ------------------------------------------------------------------ #
    # 模型与声纹加载（后台预热 + 识别时兜底，线程安全）
    # ------------------------------------------------------------------ #
    def _warmup(self):
        """后台预热模型；失败只告警，识别路径仍按既有错误处理"""
        try:
            self._ensure_loaded()
            logger.bind(tag=TAG).info("声纹模型预热完成")
        except Exception as e:
            logger.bind(tag=TAG).warning(f"声纹模型预热失败: {e}")

    def _ensure_loaded(self):
        if self._loaded:
            return
        with self._lock:
            if self._loaded:
                return
            self._load_model()
            self._load_enrollments()
            self._loaded = True

    def _load_model(self):
        import torch

        conf = self.SUPPORTS[self.model_id]
        device = torch.device("cuda" if torch.cuda.is_available() else "cpu")
        self._device = device

        save_dir = os.path.join(self.local_model_dir, self.model_id.split("/")[1])
        os.makedirs(save_dir, exist_ok=True)
        local_pt = os.path.join(save_dir, conf["model_pt"])

        # 本地优先：local_model_dir 中已存在权重则直接使用，跳过联网下载
        if os.path.exists(local_pt) and os.path.getsize(local_pt) > 0:
            model_pt = local_pt
            logger.bind(tag=TAG).info(f"本地声纹模型已加载(本地优先): {model_pt} ({device})")
        else:
            # 本地缺失：不联网下载，直接清晰报错，提示用户自行放置模型权重
            raise FileNotFoundError(
                f"声纹模型权重缺失，未启用联网下载：{local_pt}\n"
                f"请将模型文件放置到该路径。获取方式：\n"
                f"  modelscope 下载：from modelscope.hub.snapshot_download import snapshot_download; "
                f"snapshot_download('{self.model_id}', revision='{conf['revision']}', local_dir='{save_dir}')\n"
                f"或手动下载 campplus_cn_common.bin 放入目录：{save_dir}"
            )

        model = self._dynamic_import(conf["obj"])(**conf["args"])
        state = torch.load(model_pt, map_location="cpu", weights_only=False)
        model.load_state_dict(state)
        model.to(device)
        model.eval()
        self._model = model
        self._fbank = self._FBank(80, sample_rate=16000, mean_nor=True)

    def _read_audio_file(self, path: str) -> Optional[bytes]:
        """读取音频文件为 WAV bytes（.pcm 自动封装为 16k/16bit/mono WAV）"""
        if path.lower().endswith(".pcm"):
            with open(path, "rb") as f:
                pcm = f.read()
            buf = io.BytesIO()
            with wave.open(buf, "wb") as wav_file:
                wav_file.setnchannels(1)
                wav_file.setsampwidth(2)
                wav_file.setframerate(16000)
                wav_file.writeframes(pcm)
            return buf.getvalue()
        with open(path, "rb") as f:
            return f.read()

    def _normalize_to_wav(self, audio_bytes: bytes) -> bytes:
        """将 16k/16bit/mono PCM 封装为 WAV；已是 WAV（RIFF 头）则原样返回"""
        if audio_bytes[:4] == b"RIFF":
            return audio_bytes
        buf = io.BytesIO()
        with wave.open(buf, "wb") as wav_file:
            wav_file.setnchannels(1)
            wav_file.setsampwidth(2)
            wav_file.setframerate(16000)
            wav_file.writeframes(audio_bytes)
        return buf.getvalue()

    def _extract_embedding(self, audio_bytes: bytes) -> Optional[List[float]]:
        """从音频 bytes（16k/16bit/mono 裸 PCM 或 WAV）提取说话人 embedding"""
        import torch

        try:
            if audio_bytes[:4] == b"RIFF":
                # WAV 输入（注册文件等）：由 torchaudio 负责解码与重采样
                import torchaudio

                wav, fs = torchaudio.load(io.BytesIO(audio_bytes))
                if fs != 16000:
                    wav, fs = torchaudio.sox_effects.apply_effects_tensor(
                        wav, fs, [["rate", "16000"]]
                    )
                if wav.shape[0] > 1:
                    wav = wav[0, :].unsqueeze(0)
            else:
                # 裸 PCM（ASR 实时帧）：直接构造张量，省去 WAV 封装与 torchaudio 解码
                import numpy as np

                pcm = audio_bytes
                if len(pcm) % 2 != 0:
                    pcm = pcm[:-1]
                samples = np.frombuffer(pcm, dtype="<i2").astype(np.float32) / 32768.0
                wav = torch.from_numpy(samples).unsqueeze(0)

            feat = self._fbank(wav).unsqueeze(0).to(self._device)
            with torch.no_grad():
                emb = self._model(feat).detach().squeeze(0).cpu().numpy()
            return emb.tolist()
        except Exception as e:
            logger.bind(tag=TAG).error(f"本地声纹特征提取失败: {e}")
            return None

    def _load_enrollments(self):
        """加载已注册说话人声纹：优先缓存，再从 enroll_dir 补充"""
        # 1) 从缓存加载（仅保留当前配置的说话人）
        if os.path.exists(self.enroll_cache):
            try:
                with open(self.enroll_cache, "r", encoding="utf-8") as f:
                    cached = json.load(f)
                for sid, emb in cached.items():
                    if sid in self.speaker_map:
                        self._enroll_embeddings[sid] = emb
                if self._enroll_embeddings:
                    logger.bind(tag=TAG).info(
                        f"从缓存加载 {len(self._enroll_embeddings)} 个说话人声纹"
                    )
            except Exception as e:
                logger.bind(tag=TAG).warning(f"读取声纹缓存失败: {e}")

        # 2) 从 enroll_dir 补充/更新
        if os.path.isdir(self.enroll_dir):
            for fname in os.listdir(self.enroll_dir):
                if not fname.lower().endswith((".wav", ".pcm")):
                    continue
                speaker_id = os.path.splitext(fname)[0]
                if speaker_id not in self.speaker_map:
                    logger.bind(tag=TAG).warning(
                        f"注册音频 {fname} 的 speaker_id 不在 speakers 配置中，跳过"
                    )
                    continue
                audio = self._read_audio_file(os.path.join(self.enroll_dir, fname))
                if not audio:
                    continue
                emb = self._extract_embedding(audio)
                if emb is not None:
                    self._enroll_embeddings[speaker_id] = emb
                    logger.bind(tag=TAG).info(f"已注册说话人声纹: {speaker_id}")
        else:
            logger.bind(tag=TAG).warning(f"注册音频目录不存在: {self.enroll_dir}")

        if not self._enroll_embeddings:
            logger.bind(tag=TAG).warning(
                "本地声纹模式未找到任何已注册说话人，识别将始终返回未知说话人"
            )
            return

        # 3) 写回缓存
        try:
            cache_dir = os.path.dirname(self.enroll_cache)
            if cache_dir:
                os.makedirs(cache_dir, exist_ok=True)
            with open(self.enroll_cache, "w", encoding="utf-8") as f:
                json.dump(self._enroll_embeddings, f, ensure_ascii=False)
        except Exception as e:
            logger.bind(tag=TAG).warning(f"写入声纹缓存失败: {e}")

    # ------------------------------------------------------------------ #
    # 识别
    # ------------------------------------------------------------------ #
    def _identify_blocking(self, audio_data: bytes, session_id: str) -> Optional[str]:
        self._last_audio = audio_data
        try:
            self._ensure_loaded()
            if not self._enroll_embeddings:
                return "未知说话人"

            emb = self._extract_embedding(audio_data)
            if emb is None:
                return None
            # 缓存本次识别的 embedding，供自动登记直接复用，避免同一句音频重复提取
            self._last_embedding = emb

            import torch

            sim = torch.nn.CosineSimilarity(dim=-1, eps=1e-6)
            best_id, best_score = None, -1.0
            for sid, ref in self._enroll_embeddings.items():
                score = sim(
                    torch.tensor(emb).unsqueeze(0), torch.tensor(ref).unsqueeze(0)
                ).item()
                if score > best_score:
                    best_score, best_id = score, sid

            logger.bind(tag=TAG).info(f"本地声纹识别最高相似度: {best_score:.3f} ({best_id})")

            if best_score < self.similarity_threshold:
                self._last_speaker_id = None
                return "未知说话人"
            if best_id in self.speaker_map:
                # 记录本轮命中的 speaker_id，供自动登记改名判定使用
                self._last_speaker_id = best_id
                self._bump_freq(best_id)
                return self.speaker_map[best_id]["name"]
            self._last_speaker_id = None
            return "未知说话人"
        except Exception as e:
            logger.bind(tag=TAG).error(f"本地声纹识别失败: {e}")
            return None

    async def identify_speaker(self, audio_data: bytes, session_id: str) -> Optional[str]:
        """识别说话人（本地推理，放到线程池避免阻塞事件循环）"""
        if not self.enabled:
            return None
        loop = asyncio.get_event_loop()
        return await loop.run_in_executor(None, self._identify_blocking, audio_data, session_id)

    # ------------------------------------------------------------------ #
    # 运行时注册（可选，供将来扩展 HTTP 注册端点使用）
    # ------------------------------------------------------------------ #
    def enroll_speaker(self, speaker_id: str, audio_data: Optional[bytes] = None) -> bool:
        """运行时注册/更新一个说话人的声纹（写入内存与缓存）"""
        if speaker_id not in self.speaker_map:
            logger.bind(tag=TAG).warning(f"speaker_id {speaker_id} 不在 speakers 配置中，拒绝注册")
            return False
        # 自动登记路径（audio_data 为 None）：优先复用识别阶段已算出的 embedding，
        # 避免对同一句实时音频重复解码+重采样+模型推理；仅在缺失时回退到最近音频重新提取。
        if audio_data is None:
            emb = getattr(self, "_last_embedding", None)
            if emb is None:
                last_audio = getattr(self, "_last_audio", None)
                if not last_audio:
                    logger.bind(tag=TAG).warning("无可用音频/特征，无法注册说话人声纹")
                    return False
                self._ensure_loaded()
                emb = self._extract_embedding(last_audio)
        else:
            self._ensure_loaded()
            emb = self._extract_embedding(audio_data)
        if emb is None:
            return False
        self._enroll_embeddings[speaker_id] = emb
        try:
            cache_dir = os.path.dirname(self.enroll_cache)
            if cache_dir:
                os.makedirs(cache_dir, exist_ok=True)
            with open(self.enroll_cache, "w", encoding="utf-8") as f:
                json.dump(self._enroll_embeddings, f, ensure_ascii=False)
        except Exception as e:
            logger.bind(tag=TAG).warning(f"写入声纹缓存失败: {e}")
        self._bump_freq(speaker_id)
        logger.bind(tag=TAG).info(f"已注册/更新说话人声纹: {speaker_id}")
        return True

    # ------------------------------------------------------------------ #
    # 自动登记声纹支持
    # ------------------------------------------------------------------ #
    def enroll_speaker_by_name(self, name: str, audio_data: Optional[bytes] = None) -> bool:
        """按姓名自动登记说话人声纹（大模型判定亮明身份后调用）

        - 姓名命中已配置说话人 -> 归入其 speaker_id
        - 本轮识别命中已知说话人且用户自称新名字 -> 更名既有记录（不插入新条目）
        - 本轮为未知说话人 -> 动态新建 speaker_id 并持久化 roster（重启可重载）
        - 音频缺省时复用 provider 最近一次识别音频（来自 identify_speaker）
        """
        if not self.enabled:
            logger.bind(tag=TAG).warning("本地声纹未启用，自动登记跳过")
            return False
        speaker_id = self._resolve_or_register_speaker(name, self._last_speaker_id)
        return self.enroll_speaker(speaker_id, audio_data)

    def _resolve_or_register_speaker(
        self, name: str, current_speaker_id: Optional[str] = None
    ) -> str:
        """将姓名解析为 speaker_id；命中既有说话人则用其 id，否则按本轮识别结果改名或动态注册

        - 姓名命中既有说话人（配置或动态名册）-> 归入其 id
        - 未命中且本轮识别命中已知说话人 -> 更名既有记录（speaker_id/向量/频率保留，不插入）
        - 未命中且本轮为未知 -> 动态注册 auto_<slug> 并持久化
        """
        name = (name or "").strip()
        # 1) 命中既有说话人姓名（含配置与动态名册）
        for sid, info in self.speaker_map.items():
            if info.get("name") == name:
                return sid
        # 2) 本轮识别命中已知说话人：用户自称新名字 => 更名既有记录，不插入新条目
        if current_speaker_id and current_speaker_id in self.speaker_map:
            old_name = self.speaker_map[current_speaker_id].get("name")
            self.speaker_map[current_speaker_id]["name"] = name
            if current_speaker_id.startswith("auto_"):
                self._persist_dynamic_speakers()
            logger.bind(tag=TAG).info(
                f"说话人更名（更新既有记录，不插入）: {current_speaker_id} {old_name} -> {name}"
            )
            return current_speaker_id
        # 3) 本轮为未知说话人：动态注册
        slug = re.sub(r"[^\w\u4e00-\u9fa5]", "", name)
        speaker_id = f"auto_{slug}" if slug else f"auto_{abs(hash(name))}"
        self.speaker_map[speaker_id] = {"name": name, "description": "auto-enrolled"}
        self._persist_dynamic_speakers()
        logger.bind(tag=TAG).info(f"动态注册新说话人: {speaker_id} (name={name})")
        return speaker_id

    def _persist_dynamic_speakers(self):
        """将动态（auto_）说话人持久化到 roster 文件，重启可重载"""
        try:
            dynamic = {
                sid: info
                for sid, info in self.speaker_map.items()
                if sid.startswith("auto_")
            }
            if not dynamic:
                return
            roster_dir = os.path.dirname(self._dynamic_roster_path)
            if roster_dir:
                os.makedirs(roster_dir, exist_ok=True)
            with open(self._dynamic_roster_path, "w", encoding="utf-8") as f:
                json.dump(dynamic, f, ensure_ascii=False)
        except Exception as e:
            logger.bind(tag=TAG).warning(f"持久化动态说话人 roster 失败: {e}")

    def _load_dynamic_speakers(self):
        """启动时载入动态说话人 roster，合并进 speaker_map"""
        path = getattr(self, "_dynamic_roster_path", None)
        if not path or not os.path.exists(path):
            return
        try:
            with open(path, "r", encoding="utf-8") as f:
                dynamic = json.load(f)
            if not isinstance(dynamic, dict):
                return
            for sid, info in dynamic.items():
                if isinstance(info, dict) and info.get("name"):
                    self.speaker_map.setdefault(
                        sid,
                        {"name": info["name"], "description": info.get("description", "auto-enrolled")},
                    )
            if dynamic:
                logger.bind(tag=TAG).info(
                    f"已加载 {len(dynamic)} 个动态注册说话人: client={self.client_id}"
                )
        except Exception as e:
            logger.bind(tag=TAG).warning(f"读取动态说话人 roster 失败: {e}")

    # ------------------------------------------------------------------ #
    # 说话人频率与 Top-N 裁剪
    # ------------------------------------------------------------------ #
    def _load_freq(self):
        """载入说话人说话频率（重启可恢复，用于 Top-N 保留决策）"""
        path = getattr(self, "_freq_path", None)
        if not path or not os.path.exists(path):
            return
        try:
            with open(path, "r", encoding="utf-8") as f:
                data = json.load(f)
            if isinstance(data, dict):
                self._speaker_freq = {k: int(v) for k, v in data.items()}
        except Exception as e:
            logger.bind(tag=TAG).warning(f"读取说话人频率失败: {e}")

    def _persist_freq(self):
        path = getattr(self, "_freq_path", None)
        if not path:
            return
        try:
            freq_dir = os.path.dirname(path)
            if freq_dir:
                os.makedirs(freq_dir, exist_ok=True)
            with open(path, "w", encoding="utf-8") as f:
                json.dump(self._speaker_freq, f, ensure_ascii=False)
        except Exception as e:
            logger.bind(tag=TAG).warning(f"持久化说话人频率失败: {e}")

    def _bump_freq(self, speaker_id: str, delta: int = 1):
        """累加说话人说话频率并触发 Top-N 裁剪"""
        if not speaker_id:
            return
        self._speaker_freq[speaker_id] = self._speaker_freq.get(speaker_id, 0) + delta
        self._persist_freq()
        self._maybe_prune_speakers()

    def _maybe_prune_speakers(self):
        """超出设备保留上限时，按频率升序裁剪最低频的自动登记说话人（保护预配置说话人）"""
        if self.max_speakers <= 0:
            return
        while len(self._enroll_embeddings) > self.max_speakers:
            auto_enrolled = [sid for sid in self._enroll_embeddings if sid.startswith("auto_")]
            if not auto_enrolled:
                break  # 仅剩预配置说话人，不再自动裁剪
            victim = min(auto_enrolled, key=lambda s: self._speaker_freq.get(s, 0))
            logger.bind(tag=TAG).info(
                f"说话人数量({len(self._enroll_embeddings)})超过设备上限{self.max_speakers}，"
                f"裁剪最低频自动说话人: {victim} (freq={self._speaker_freq.get(victim, 0)})"
            )
            self._delete_speaker_internal(victim)

    def _delete_speaker_internal(self, speaker_id: str) -> None:
        """实际删除说话人声纹数据（不依赖模型加载，供运行时删除与 Top-N 裁剪共用）"""
        self._enroll_embeddings.pop(speaker_id, None)
        self._speaker_freq.pop(speaker_id, None)
        for ext in (".wav", ".pcm"):
            enroll_file = os.path.join(self.enroll_dir, f"{speaker_id}{ext}")
            if os.path.exists(enroll_file):
                try:
                    os.remove(enroll_file)
                except Exception as e:
                    logger.bind(tag=TAG).warning(f"删除注册音频失败: {e}")
        if speaker_id.startswith("auto_") and speaker_id in self.speaker_map:
            self.speaker_map.pop(speaker_id, None)
            self._persist_dynamic_speakers()
        self._persist_freq()
        try:
            cache_dir = os.path.dirname(self.enroll_cache)
            if cache_dir:
                os.makedirs(cache_dir, exist_ok=True)
            with open(self.enroll_cache, "w", encoding="utf-8") as f:
                json.dump(self._enroll_embeddings, f, ensure_ascii=False)
        except Exception as e:
            logger.bind(tag=TAG).warning(f"写入声纹缓存失败: {e}")

    def delete_speaker(self, speaker_id: str) -> bool:
        """运行时删除一个说话人的声纹（内存 + 缓存 + 注册音频）"""
        if speaker_id not in self.speaker_map and speaker_id not in self._enroll_embeddings:
            logger.bind(tag=TAG).warning(f"speaker_id {speaker_id} 不在 speakers 配置中，拒绝删除")
            return False
        # 确保已加载（含模型与已注册声纹）
        try:
            self._ensure_loaded()
        except Exception as e:
            logger.bind(tag=TAG).error(f"加载声纹模型失败，无法删除: {e}")
            return False
        if speaker_id not in self._enroll_embeddings:
            logger.bind(tag=TAG).warning(f"说话人 {speaker_id} 未注册，无需删除")
            return False
        self._delete_speaker_internal(speaker_id)
        logger.bind(tag=TAG).info(f"已删除说话人声纹: {speaker_id}")
        return True

    def list_speakers(self) -> List[Dict[str, object]]:
        """列出当前说话人及注册状态（基于已加载的声纹库）"""
        enrolled = set(self._enroll_embeddings.keys())
        return [
            {
                "speaker_id": sid,
                "name": info["name"],
                "enrolled": sid in enrolled,
                "freq": self._speaker_freq.get(sid, 0),
            }
            for sid, info in self.speaker_map.items()
        ]


def VoiceprintProvider(config: dict, client_id: Optional[str] = None):
    """声纹识别提供者工厂

    根据 ``config['mode']`` 选择实现：
      - ``http``  （默认）：远程 HTTP 服务（:class:`HttpVoiceprintProvider`）
      - ``local``        ：本地 3D-Speaker 推理（:class:`LocalVoiceprintProvider`）

    ``client_id`` 用于多客户端隔离（通常为设备 device_id）：
      - local 模式会据此把声纹库按客户端分开存储；
      - http 模式每个连接独立实例，配合 private_config 下发不同 speakers 即可隔离。

    保留原类名 ``VoiceprintProvider`` 以兼容既有调用（如 connection.py）。
    """
    mode = (config.get("mode") or "http").lower()
    if mode == "local":
        return LocalVoiceprintProvider(config, client_id=client_id)
    return HttpVoiceprintProvider(config, client_id=client_id)
