import time
import os
import numpy as np
import opuslib_next
import onnxruntime
from config.logger import setup_logging
from core.providers.vad.base import VADProviderBase
from core.utils import echo_window

TAG = __name__
logger = setup_logging()


class VADProvider(VADProviderBase):
    def __init__(self, config):
        logger.bind(tag=TAG).info("SileroVAD", config)

        model_path = os.path.join(
            config["model_dir"], "src", "silero_vad", "data", "silero_vad.onnx"
        )
        opts = onnxruntime.SessionOptions()
        opts.inter_op_num_threads = 1
        opts.intra_op_num_threads = 1
        self.session = onnxruntime.InferenceSession(
            model_path, providers=["CPUExecutionProvider"], sess_options=opts
        )

        threshold = config.get("threshold", "0.5")
        threshold_low = config.get("threshold_low", "0.2")
        min_silence_duration_ms = config.get("min_silence_duration_ms", "1000")

        self.vad_threshold = float(threshold) if threshold else 0.5
        self.vad_threshold_low = float(threshold_low) if threshold_low else 0.2

        self.silence_threshold_ms = (
            int(min_silence_duration_ms) if min_silence_duration_ms else 1000
        )

        self.frame_window_threshold = 3
        # VAD 诊断埋点状态（排查"音频到但永不判完一句话"）
        self._last_vad_hb = 0.0
        self._rms_ema = 0.0
        # 心跳窗口内处理的上行帧计数（排查"客户端上行欠载/丢帧"：正常应 ≈33 帧/2s，60ms 帧）
        self._hb_frame_count = 0

    def _init_connection_state(self, conn):
        """为连接初始化独立的 VAD 状态"""
        if not hasattr(conn, "_vad_opus_decoder"):
            conn._vad_opus_decoder = opuslib_next.Decoder(16000, 1)
        if not hasattr(conn, "_vad_state"):
            conn._vad_state = np.zeros((2, 1, 128), dtype=np.float32)
        if not hasattr(conn, "_vad_context"):
            conn._vad_context = np.zeros((1, 64), dtype=np.float32)

    def release_conn_resources(self, conn):
        """释放连接的 VAD 资源（连接关闭时调用）"""
        for attr in ("_vad_opus_decoder", "_vad_state", "_vad_context"):
            if hasattr(conn, attr):
                try:
                    delattr(conn, attr)
                except Exception:
                    pass

    def is_vad(self, conn, opus_packet):
        # 手动模式：直接返回True，不进行实时VAD检测，所有音频都缓存
        if conn.client_listen_mode == "manual":
            return True

        try:
            self._init_connection_state(conn)
            # 帧到达计数（auto 模式每收到一个上行音频包 +1；manual 模式提前返回不计数）
            self._hb_frame_count += 1

            pcm_frame = conn._vad_opus_decoder.decode(opus_packet, 960)
            conn.client_audio_buffer.extend(pcm_frame)

            client_have_voice = False
            while len(conn.client_audio_buffer) >= 512 * 2:
                chunk = conn.client_audio_buffer[: 512 * 2]
                conn.client_audio_buffer = conn.client_audio_buffer[512 * 2 :]

                audio_int16 = np.frombuffer(chunk, dtype=np.int16)
                audio_float32 = audio_int16.astype(np.float32) / 32768.0
                audio_input = np.concatenate(
                    [conn._vad_context, audio_float32.reshape(1, -1)], axis=1
                ).astype(np.float32)

                ort_inputs = {
                    "input": audio_input,
                    "state": conn._vad_state,
                    "sr": np.array(16000, dtype=np.int64),
                }
                out, state = self.session.run(None, ort_inputs)

                conn._vad_state = state
                conn._vad_context = audio_input[:, -64:]
                speech_prob = out.item()

                # 双阈值判断
                if speech_prob >= self.vad_threshold:
                    is_voice = True
                elif speech_prob <= self.vad_threshold_low:
                    is_voice = False
                else:
                    is_voice = conn.last_is_voice

                # VAD 诊断埋点（排查"音频到但永不判完一句话"）：上升/下降沿各打一次
                prev_is_voice = conn.last_is_voice
                if is_voice and not prev_is_voice:
                    logger.bind(tag="VAD_START").info(
                        f"VAD 上升沿(开始说话): speech_prob={speech_prob:.3f}, "
                        f"threshold={self.vad_threshold}"
                    )
                elif not is_voice and prev_is_voice:
                    logger.bind(tag="VAD_STOP").info(
                        f"VAD 下降沿(说完): speech_prob={speech_prob:.3f}, "
                        f"threshold={self.vad_threshold}"
                    )
                    # 诊断锚点：VAD 判定"说完"时刻（端到端耗时汇总行的起点，
                    # 说完→判停提交之间的差值即判停等待延迟；直接赋值：每句下降沿刷新）
                    marks = getattr(conn, "_diag_marks", None)
                    if marks is None:
                        marks = {}
                        conn._diag_marks = marks
                    marks["vad_stop"] = time.monotonic()

                # 声音没低于最低值则延续前一个状态，判断为有声音
                conn.last_is_voice = is_voice

                # 更新滑动窗口
                conn.client_voice_window.append(is_voice)
                client_have_voice = (
                    conn.client_voice_window.count(True) >= self.frame_window_threshold
                )

                # 如果之前有声音，但本次没有声音，且与上次有声音的时间差已经超过了静默阈值，则认为已经说完一句话
                if conn.client_have_voice and not client_have_voice:
                    stop_duration = time.time() * 1000 - conn.vad_last_voice_time
                    if stop_duration >= self.silence_threshold_ms:
                        conn.client_voice_stop = True
                if client_have_voice:
                    # AC-164（20261124_self-echo-loop）：tts stop 后回声窗内不开新话轮——
                    # 帧级判定/滑动窗/心跳照常（is_vad 返回值不受影响 → asr_audio 照常
                    # 积累，AC-158 口径），仅判停状态不置位 → 不判停、不提交 stt；
                    # 窗满后持续语音正常命中（前段由既有预卷保留）。DEC-2 已裁定。
                    if not echo_window.suppress_new_turn(conn):
                        conn.client_have_voice = True
                        conn.vad_last_voice_time = time.time() * 1000

                # VAD_HB：每 2s 心跳一次，打印 VAD 内部状态（含 PCM RMS 与帧到达率），
                # 便于定位"帧到但 VAD 说没声音"与"客户端上行欠载/丢帧"
                now_hb = time.time()
                if now_hb - self._last_vad_hb >= 2.0:
                    self._last_vad_hb = now_hb
                    win_true = sum(1 for v in conn.client_voice_window if v)
                    frames_in_win = self._hb_frame_count
                    self._hb_frame_count = 0
                    # rms 直接取本轮已转换的 int16 采样（原实现对 bytearray 调 astype 必然
                    # 抛异常落 0，属坏埋点，修复之）
                    audio_f32 = audio_int16.astype(np.float32)
                    rms = (
                        float(np.sqrt(np.mean(np.square(audio_f32))))
                        if audio_f32.size
                        else 0.0
                    )
                    self._rms_ema = 0.9 * self._rms_ema + 0.1 * rms
                    logger.bind(tag="VAD_HB").info(
                        f"VAD_HB voice={is_voice} last_is_voice={prev_is_voice} "
                        f"win_true={win_true}/{len(conn.client_voice_window)} "
                        f"client_have_voice={client_have_voice} client_voice_stop={conn.client_voice_stop} "
                        f"rms={self._rms_ema:.1f} frames_in_win={frames_in_win} thr={self.vad_threshold}"
                    )

            return client_have_voice
        except opuslib_next.OpusError as e:
            logger.bind(tag=TAG).info(f"解码错误: {e}")
        except Exception as e:
            logger.bind(tag=TAG).error(f"Error processing audio packet: {e}")
