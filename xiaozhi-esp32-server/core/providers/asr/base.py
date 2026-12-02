import os
import io
import wave
import uuid
import json
import time
import queue
import shutil
import asyncio
import tempfile
import traceback
import threading
import opuslib_next

from abc import ABC, abstractmethod
from config.logger import setup_logging
from core.providers.asr.dto.dto import InterfaceType
from core.utils.eou_tools import monotonic_ms
from core.handle.receiveAudioHandle import startToChat
from core.handle.reportHandle import enqueue_asr_report
from core.utils.util import remove_punctuation_and_length
from core.handle.receiveAudioHandle import handleAudioMessage
from typing import Optional, Tuple, List, NamedTuple, TYPE_CHECKING


if TYPE_CHECKING:
    from core.connection import ConnectionHandler

TAG = __name__
logger = setup_logging()


class ASRProviderBase(ABC):
    def __init__(self):
        pass

    # 打开音频通道
    async def open_audio_channels(self, conn: "ConnectionHandler"):
        conn.asr_priority_thread = threading.Thread(
            target=self.asr_text_priority_thread, args=(conn,), daemon=True
        )
        conn.asr_priority_thread.start()

    # 有序处理ASR音频
    def asr_text_priority_thread(self, conn: "ConnectionHandler"):
        while not conn.stop_event.is_set():
            try:
                message = conn.asr_audio_queue.get(timeout=1)
                future = asyncio.run_coroutine_threadsafe(
                    handleAudioMessage(conn, message),
                    conn.loop,
                )
                future.result()
            except queue.Empty:
                continue
            except Exception as e:
                logger.bind(tag=TAG).error(
                    f"处理ASR文本失败: {str(e)}, 类型: {type(e).__name__}, 堆栈: {traceback.format_exc()}"
                )
                continue

    # 接收音频
    async def receive_audio(self, conn: "ConnectionHandler", audio, audio_have_voice):
        if conn.client_listen_mode == "manual":
            # 手动模式：缓存音频用于ASR识别
            conn.asr_audio.append(audio)
        else:
            # 自动/实时模式：使用VAD检测
            conn.asr_audio.append(audio)

            # 如果没有语音，且之前也没有声音，缓存部分音频
            if not audio_have_voice and not conn.client_have_voice:
                conn.asr_audio = conn.asr_audio[-10:]
                return

            # 将上行音频帧喂入 ASR 文本源（判停驱动识别：provider 说话期只累积）。
            # 20261202 真机复盘（句首丢失）：**全帧喂入**（含静音帧）——VAD 窗口
            # 判定上升沿（≥3/5 帧有声）之前的句首语音帧若被门控挡掉，识别输入
            # 就缺句首（「你说话声音怎么这么不好听呢」→「声音怎么不听」）。
            # 长静音的闲时裁剪由 provider 内部处理（保留 10 帧句首预卷）。
            if hasattr(self, "feed_frame"):
                try:
                    self.feed_frame(self._frame_to_pcm(conn, audio), audio_have_voice)
                except Exception as e:  # noqa: BLE001 — 喂帧失败不阻断链路
                    logger.bind(tag=TAG).warning(f"流式 ASR 喂帧失败: {type(e).__name__}: {e}")

            # EOU 判停链路（20261113_asr-eot → 20261129_single-asr-turn-end）：
            # 判停文本源=本 provider（统一链路），判停通过直送同一份文本、跳过二次识别
            arbiter = getattr(conn, "turn_taking", None)
            if arbiter is not None and not arbiter.degraded:
                decision = arbiter.on_audio_frame(conn, audio_have_voice, monotonic_ms())
                if decision is not None and decision.should_end:
                    # 快照先于 reset（reset_audio_states 会清空 asr_audio）：
                    # 离线复识别取材 = 本话轮全量上行 PCM（含 ≤10 帧预滚）
                    asr_audio_snapshot = list(conn.asr_audio)
                    # 上行快照统一为 16k PCM（finalize 重识别契约吃 PCM）。
                    # 20261201 真机复盘：conn.asr_audio 存的是 opus 原始帧，此前
                    # finalize 直接 b"".join(opus 帧) 当 PCM 喂模型 ⇒ 白噪声 ⇒
                    # 补识别恒空、整句丢失；此处先解码为 PCM 再传。
                    if getattr(conn, "audio_format", "opus") != "pcm" and asr_audio_snapshot:
                        asr_audio_snapshot = self.decode_opus(asr_audio_snapshot)
                    # 临时诊断（20261201，验证 AEC 消声案后删除）：把判停提交的
                    # 整段上行音频落盘，人工听音定案。
                    if asr_audio_snapshot:
                        try:
                            _diag_path = self.save_audio_to_file(
                                asr_audio_snapshot, "eou_diag"
                            )
                            logger.bind(tag=TAG).info(
                                f"EOU 诊断音频已落盘（听音定案用）: {_diag_path}"
                            )
                        except Exception as e:  # noqa: BLE001 — 诊断不阻断链路
                            logger.bind(tag=TAG).warning(
                                f"EOU 诊断音频落盘失败: {type(e).__name__}: {e}"
                            )
                    # 取判停当刻文本（与 EOU 判停严格同源，AC-183）
                    submit_text = (
                        arbiter._prev_middle
                        if hasattr(self, "current_text") is False
                        else (self.current_text() or arbiter._prev_middle)
                    )
                    # 20261130 用户口径（全离线 + 流式体验）：判停文本 = 直送文本。
                    # 伪流式大模型 provider（firered_streaming）实现 finalize_utterance：
                    # 提交前保证文本为最新整段识别（有未识别新帧才补跑，常规路径
                    # 判停前停顿已触发识别，零额外识别）；其余 provider 无此钩子，
                    # 直送判停当刻文本（旧行为不变）。
                    if hasattr(self, "finalize_utterance"):
                        try:
                            _final_text = await self.finalize_utterance(
                                conn, asr_audio_snapshot
                            )
                            if _final_text:
                                submit_text = _final_text
                        except Exception as e:  # noqa: BLE001 — finalize 失败不阻断链路
                            logger.bind(tag=TAG).warning(
                                f"提交前文本收尾失败，回退判停文本: {type(e).__name__}: {e}"
                            )
                    conn.reset_audio_states()
                    arbiter.reset()
                    if hasattr(self, "reset_stream"):
                        self.reset_stream()  # 新话轮另起 stream（AC-184）
                    if submit_text and len(submit_text.strip()) > 0:
                        await self.handle_text_submit(conn, submit_text)
                if not arbiter.degraded:
                    return  # EOU 接管中：不由既有静音阈值路径提交
                # 本帧内降级（推理异常）⇒ 落入下方既有路径，行为不劣于现状（AC-92）

            # 自动模式下通过VAD检测到语音停止时触发识别（既有路径：EOU 未启用或已降级回退）
            if conn.asr.interface_type != InterfaceType.STREAM and conn.client_voice_stop:
                asr_audio_task = conn.asr_audio.copy()
                conn.reset_audio_states()
                if arbiter is not None:
                    arbiter.reset()  # 回退提交后同步复位判停状态

                # 过短的音频视为 VAD 误触，跳过识别
                if len(asr_audio_task) > 15:
                    await self.handle_voice_stop(conn, asr_audio_task)

    # 处理语音停止
    async def handle_voice_stop(self, conn: "ConnectionHandler", asr_audio_task: List[bytes]):
        """并行处理ASR和声纹识别"""
        try:
            total_start_time = time.monotonic()
            # 诊断锚点：每轮语音提交即重建锚点表——打断/多轮场景下旧锚点必须丢弃，
            # 否则 setdefault 会保留上一轮的 llm_submit 等旧值，汇总行出现负数/跨轮污染。
            # 仅保留本轮 VAD 下降沿（vad_stop），使汇总行起点仍覆盖"判停等待"延迟。
            prev_marks = getattr(conn, "_diag_marks", None)
            marks = {}
            conn._diag_marks = marks
            if prev_marks and prev_marks.get("vad_stop") is not None:
                marks["vad_stop"] = prev_marks["vad_stop"]
            marks["voice_stop"] = total_start_time

            # 准备音频数据
            if conn.audio_format == "pcm":
                pcm_data = asr_audio_task
            else:
                pcm_data = self.decode_opus(asr_audio_task)

            combined_pcm_data = b"".join(pcm_data)
            decode_done = time.monotonic()

            # 预先准备声纹输入：本地模式直传 PCM，避免 WAV 封装与 torchaudio 解码的重复开销
            voiceprint_audio = self.prepare_voiceprint_input(
                conn.voiceprint_provider, combined_pcm_data
            )

            # 定义ASR任务
            # ASR_TRIGGER：用户停止说话、即将调用 ASR（排查"帧到但永不触发 ASR"）
            logger.bind(tag="ASR_TRIGGER").info(
                f"检测到用户停止说话，准备调用 ASR（frames={len(asr_audio_task)}）"
            )
            asr_task = self.speech_to_text_wrapper(
                asr_audio_task, conn.session_id, conn.audio_format
            )

            if voiceprint_audio is not None:
                voiceprint_task = conn.voiceprint_provider.identify_speaker(
                    voiceprint_audio, conn.session_id
                )
                # 并发等待两个结果
                asr_result, voiceprint_result = await asyncio.gather(
                    asr_task, voiceprint_task, return_exceptions=True
                )
            else:
                asr_result = await asr_task
                voiceprint_result = None

            # 诊断锚点 + 分段耗时：ASR（及声纹）识别完成时刻（直接赋值：每轮覆盖，防残留）
            asr_done = time.monotonic()
            marks["asr_done"] = asr_done
            logger.bind(tag=TAG).debug(
                f"[耗时诊断] 判停提交→ASR完成: 解码={decode_done - total_start_time:.3f}s, "
                f"识别(含声纹并发)={asr_done - decode_done:.3f}s"
            )

            # 记录识别结果 - 检查是否为异常
            if isinstance(asr_result, Exception):
                logger.bind(tag=TAG).error(f"ASR识别失败: {asr_result}")
                raw_text = ""
            else:
                raw_text, _ = asr_result

            if isinstance(voiceprint_result, Exception):
                logger.bind(tag=TAG).error(f"声纹识别失败: {voiceprint_result}")
                speaker_name = ""
            else:
                speaker_name = voiceprint_result

            # ASR_RESULT：打印识别结果（含空结果，排查"ASR 没返回/返回空"）
            logger.bind(tag="ASR_RESULT").info(
                f"ASR 结果: text={raw_text!r}, speaker={speaker_name!r}"
            )

            # 判断 ASR 结果类型
            if isinstance(raw_text, dict):
                # FunASR 返回的 dict 格式
                if speaker_name:
                    raw_text["speaker"] = speaker_name

                # 记录识别结果
                if raw_text.get("language"):
                    logger.bind(tag=TAG).info(f"识别语言: {raw_text['language']}")
                if raw_text.get("emotion"):
                    logger.bind(tag=TAG).info(f"识别情绪: {raw_text['emotion']}")
                if raw_text.get("content"):
                    logger.bind(tag=TAG).info(f"识别文本: {raw_text['content']}")
                if speaker_name:
                    logger.bind(tag=TAG).info(f"识别说话人: {speaker_name}")

                # 转换为 JSON 字符串用于下游
                enhanced_text = json.dumps(raw_text, ensure_ascii=False)
                content_for_length_check = raw_text.get("content", "")
            else:
                # 其他 ASR 返回的纯文本
                if raw_text:
                    logger.bind(tag=TAG).info(f"识别文本: {raw_text}")
                if speaker_name:
                    logger.bind(tag=TAG).info(f"识别说话人: {speaker_name}")

                # 构建包含说话人信息的JSON字符串
                enhanced_text = self._build_enhanced_text(raw_text, speaker_name)
                content_for_length_check = raw_text

            # 性能监控
            total_time = time.monotonic() - total_start_time
            logger.bind(tag=TAG).debug(f"总处理耗时: {total_time:.3f}s")

            # 检查文本长度
            text_len, _ = remove_punctuation_and_length(content_for_length_check)
            self.stop_ws_connection()

            if text_len > 0:
                audio_snapshot = asr_audio_task.copy()
                enqueue_asr_report(conn, enhanced_text, audio_snapshot)
                # 自动登记声纹：标记"未知说话人"，供主对话 LLM 在同一次请求中
                # 顺带判定身份（由 conn.chat 注入 report_speaker_identity 工具时消费）。
                # 最近一次识别音频由声纹 provider 内部保留（identify_speaker 时记录），
                # 不再暂存于连接对象，避免把未知说话人 WAV 挂在 conn 上跨轮滞留。
                # 未知 -> 标记待上报；已知 -> 不置标记（chat 注入门控按 current_speaker 判定，
                # 支持识别命中后用户改名的更新上报）。
                if speaker_name and str(speaker_name).strip() and str(speaker_name).strip() != "未知说话人":
                    conn._speaker_unknown = False
                else:
                    conn._speaker_unknown = bool(voiceprint_audio)
                # 使用自定义模块进行上报
                await startToChat(conn, enhanced_text)
        except Exception as e:
            logger.bind(tag=TAG).error(f"处理语音停止失败: {e}")
            import traceback

            logger.bind(tag=TAG).debug(f"异常详情: {traceback.format_exc()}")

    def _frame_to_pcm(self, conn: "ConnectionHandler", audio: bytes) -> bytes:
        """单帧上行音频 → 16k PCM bytes（供流式 provider feed_frame）。"""
        if getattr(conn, "audio_format", "opus") == "pcm":
            return audio
        decoded = self.decode_opus([audio])
        return b"".join(decoded)

    async def handle_text_submit(
        self, conn: "ConnectionHandler", raw_text: str, audio_snapshot: Optional[List[bytes]] = None
    ):
        """判停直送（20261129 统一链路，AC-183/184）：文本来自 ASR 文本源当刻版本，
        不再二次识别；声纹并发、长度门、上报、说话人封装与既有 `handle_voice_stop`
        完全同构，送大模型的 content 与判停文本逐字一致（CHK-1/CHK-2）。
        """
        try:
            total_start = time.monotonic()
            marks = {}
            conn._diag_marks = marks
            marks["voice_stop"] = total_start

            # 声纹并发（与既有 handle_voice_stop 同构；本地 provider 直传 PCM）
            combined_pcm = b"".join(
                audio_snapshot or []
            ) or getattr(conn, "_last_pcm_for_voiceprint", b"")
            voiceprint_audio = self.prepare_voiceprint_input(
                conn.voiceprint_provider, combined_pcm
            )
            speaker_name = ""
            if voiceprint_audio is not None:
                try:
                    speaker_name = await conn.voiceprint_provider.identify_speaker(
                        voiceprint_audio, conn.session_id
                    ) or ""
                except Exception as e:  # noqa: BLE001 — 声纹失败不阻断直送
                    logger.bind(tag=TAG).error(f"声纹识别失败（判停直送）: {e}")

            logger.bind(tag="ASR_RESULT").info(
                f"判停直送文本: text={raw_text!r}, speaker={speaker_name!r}"
            )
            enhanced_text = self._build_enhanced_text(raw_text, speaker_name)
            text_len, _ = remove_punctuation_and_length(raw_text)
            self.stop_ws_connection()
            if text_len > 0:
                enqueue_asr_report(conn, enhanced_text, audio_snapshot or [])
                conn._speaker_unknown = bool(voiceprint_audio) and not (
                    speaker_name and str(speaker_name).strip() != "未知说话人"
                )
                await startToChat(conn, enhanced_text)
        except Exception as e:
            logger.bind(tag=TAG).error(f"判停直送失败: {type(e).__name__}: {e}")

    def _build_enhanced_text(self, text: str, speaker_name: Optional[str]) -> str:
        """构建包含说话人信息的文本（仅用于纯文本ASR）"""
        if speaker_name and speaker_name.strip():
            return json.dumps(
                {"speaker": speaker_name, "content": text}, ensure_ascii=False
            )
        else:
            return text

    def prepare_voiceprint_input(self, provider, pcm_data: bytes) -> Optional[bytes]:
        """按声纹 provider 的输入格式准备音频。

        本地模式声明 ``accepts_pcm=True`` 时直接复用 ASR 已解码的 PCM；
        远程 HTTP 模式仍封装为 WAV，保持 multipart 上传格式不变。
        """
        if provider is None or not pcm_data:
            return None
        if getattr(provider, "accepts_pcm", False):
            return pcm_data
        return self._pcm_to_wav(pcm_data)

    def _pcm_to_wav(self, pcm_data: bytes) -> bytes:
        """将PCM数据转换为WAV格式"""
        if len(pcm_data) == 0:
            logger.bind(tag=TAG).warning("PCM数据为空，无法转换WAV")
            return b""

        # 确保数据长度是偶数（16位音频）
        if len(pcm_data) % 2 != 0:
            pcm_data = pcm_data[:-1]

        # 创建WAV文件头
        wav_buffer = io.BytesIO()
        try:
            with wave.open(wav_buffer, "wb") as wav_file:
                wav_file.setnchannels(1)  # 单声道
                wav_file.setsampwidth(2)  # 16位
                wav_file.setframerate(16000)  # 16kHz采样率
                wav_file.writeframes(pcm_data)

            wav_buffer.seek(0)
            wav_data = wav_buffer.read()

            return wav_data
        except Exception as e:
            logger.bind(tag=TAG).error(f"WAV转换失败: {e}")
            return b""

    def stop_ws_connection(self):
        pass

    async def close(self):
        pass

    class AudioArtifacts(NamedTuple):
        pcm_frames: List[bytes]
        """PCM音频帧列表"""
        pcm_bytes: bytes
        """合并后的PCM音频字节数据"""
        file_path: Optional[str]
        """WAV文件路径"""
        temp_path: Optional[str]
        """临时WAV文件路径"""

    def get_current_artifacts(self) -> Optional["ASRProviderBase.AudioArtifacts"]:
        return self._current_artifacts

    def requires_file(self) -> bool:
        """是否需要文件输入"""
        return False

    def prefers_temp_file(self) -> bool:
        """是否优先使用临时文件"""
        return False

    def build_temp_file(self, pcm_bytes: bytes) -> Optional[str]:
        try:
            with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as temp_file:
                temp_path = temp_file.name
            with wave.open(temp_path, "wb") as wav_file:
                wav_file.setnchannels(1)
                wav_file.setsampwidth(2)
                wav_file.setframerate(16000)
                wav_file.writeframes(pcm_bytes)
            return temp_path
        except Exception as e:
            logger.bind(tag=TAG).error(f"临时音频文件生成失败: {e}")
            return None

    def save_audio_to_file(self, pcm_data: List[bytes], session_id: str) -> str:
        """PCM数据保存为WAV文件"""
        module_name = __name__.split(".")[-1]
        file_name = f"asr_{module_name}_{session_id}_{uuid.uuid4()}.wav"
        file_path = os.path.join(self.output_dir, file_name)

        with wave.open(file_path, "wb") as wf:
            wf.setnchannels(1)
            wf.setsampwidth(2)  # 2 bytes = 16-bit
            wf.setframerate(16000)
            wf.writeframes(b"".join(pcm_data))

        return file_path

    async def speech_to_text_wrapper(
        self, opus_data: List[bytes], session_id: str, audio_format="opus"
    ) -> Tuple[Optional[str], Optional[str]]:
        file_path = None
        temp_path = None
        try:
            if audio_format == "pcm":
                pcm_data = opus_data
            else:
                pcm_data = self.decode_opus(opus_data)
            combined_pcm_data = b"".join(pcm_data)

            free_space = shutil.disk_usage(self.output_dir).free
            if free_space < len(combined_pcm_data) * 2:
                raise OSError("磁盘空间不足")

            if self.requires_file() and self.prefers_temp_file():
                temp_path = self.build_temp_file(combined_pcm_data)

            if (hasattr(self, "delete_audio_file") and not self.delete_audio_file) or (
                self.requires_file() and not self.prefers_temp_file()
            ):
                file_path = self.save_audio_to_file(pcm_data, session_id)

            if len(combined_pcm_data) == 0:
                artifacts = None
            else:
                artifacts = ASRProviderBase.AudioArtifacts(
                    pcm_frames=pcm_data,
                    pcm_bytes=combined_pcm_data,
                    file_path=file_path,
                    temp_path=temp_path,
                )

            text, _ = await self.speech_to_text(
                opus_data, session_id, audio_format, artifacts
            )
            return text, file_path
        except OSError as e:
            logger.bind(tag=TAG).error(f"文件操作错误: {e}")
            return None, None
        except Exception as e:
            logger.bind(tag=TAG).error(f"语音识别失败: {e}")
            return None, None
        finally:
            try:
                if temp_path and os.path.exists(temp_path):
                    os.unlink(temp_path)
                if (
                    hasattr(self, "delete_audio_file")
                    and self.delete_audio_file
                    and file_path
                    and os.path.exists(file_path)
                ):
                    os.remove(file_path)
            except Exception as e:
                logger.bind(tag=TAG).error(f"文件清理失败: {e}")

    @abstractmethod
    async def speech_to_text(
        self,
        opus_data: List[bytes],
        session_id: str,
        audio_format="opus",
        artifacts: Optional[AudioArtifacts] = None,
    ) -> Tuple[Optional[str], Optional[str]]:
        """将语音数据转换为文本

        :param opus_data: 输入的Opus音频数据
        :param session_id: 会话ID
        :param audio_format: 音频格式，默认"opus"
        :param artifacts: 音频工件，包含PCM数据、文件路径等
        :return: 识别结果文本和文件路径（如果有）
        """
        pass

    @staticmethod
    def decode_opus(opus_data: List[bytes]) -> List[bytes]:
        """将Opus音频数据解码为PCM数据"""
        decoder = None
        try:
            decoder = opuslib_next.Decoder(16000, 1)
            pcm_data = []
            buffer_size = 960  # 每次处理960个采样点 (60ms at 16kHz)

            for i, opus_packet in enumerate(opus_data):
                try:
                    if not opus_packet or len(opus_packet) == 0:
                        continue

                    pcm_frame = decoder.decode(opus_packet, buffer_size)
                    if pcm_frame and len(pcm_frame) > 0:
                        pcm_data.append(pcm_frame)

                except opuslib_next.OpusError as e:
                    logger.bind(tag=TAG).warning(f"Opus解码错误，跳过数据包 {i}: {e}")
                except Exception as e:
                    logger.bind(tag=TAG).error(f"音频处理错误，数据包 {i}: {e}")

            return pcm_data

        except Exception as e:
            logger.bind(tag=TAG).error(f"音频解码过程发生错误: {e}")
            return []
        finally:
            if decoder is not None:
                try:
                    del decoder
                except Exception as e:
                    logger.bind(tag=TAG).debug(f"释放decoder资源时出错: {e}")
