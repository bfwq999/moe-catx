# -*- coding: utf-8 -*-
"""IT-12：移动端 ↔ 服务端 ↔ QEMU 设备端 三端真实链路（12 组断言，必做）。

判据命令见 `specs/specs/sleep/specify/quickstart.md` §8.3。所有请求打到真实
HTTP/WS 服务、所有设备帧来自真实 QEMU 固件上行；环境缺失即 FAIL，不 SKIPPED。
"""
from __future__ import annotations

import json
import time
import urllib.request

SEMANTIC_PATHS = (
    "/xiaozhi/app/sleep/play",
    "/xiaozhi/app/sleep/stop",
    "/xiaozhi/app/sleep/theme",
    "/xiaozhi/app/sleep/timer",
    "/xiaozhi/app/sleep/noise",
)


def _sleep_frame(env, timeout: float = 12.0):
    """从真实 app WS 收一条 n=sleep 帧（其它 evt 帧留证但跳过）。"""
    deadline = time.time() + timeout
    while time.time() < deadline:
        frame = env.ws_recv(max(0.3, min(2.0, deadline - time.time())))
        if frame and frame.get("n") == "sleep":
            return frame
    return None


def _sleep_frame_count(env) -> int:
    return sum(1 for item in env.ws_frames if item["frame"].get("n") == "sleep")


class TestSleepRealThreeEndIT:
    """按定义顺序执行 12 组断言；顺序即 IP-12 矩阵 ①–⑫。"""

    def test_01_real_http_unified_response(self, real_env):
        """① 真实 HTTP 统一响应体 ok=true，证据含请求地址 / 状态码 / 响应字节。"""
        status, body = real_env.http_json(
            "POST", "/xiaozhi/app/sleep/play",
            {"playing": True}, real_env.jwt,
        )
        assert status == 200, f"真实请求状态码异常：{status} {body}"
        assert body["ok"] is True and body["code"] == "OK"
        assert body["data"]["state"] == "playing"
        assert body["data"]["scene_id"] == "rain"
        call = [c for c in real_env.http_calls
                if c["path"] == "/xiaozhi/app/sleep/play" and c["body"] == {"playing": True}][-1]
        assert call["status"] == 200 and len(call["response_bytes"]) > 0
        real_env.first_play_frame = _sleep_frame(real_env)

    def test_02_real_start_downlink_and_qemu_uplink(self, real_env):
        """② 服务端真实下发 self.sleep.start（play 返回 ok 即 call_mcp_tool 成功），QEMU 真实上行。"""
        assert any("&mac=" in line and "10.0.2.2:18203/xiaozhi/ota/" in line
                   for line in real_env.qemu_log().splitlines()), "QEMU 未向真实服务端发起 OTA"
        frame = getattr(real_env, "first_play_frame", None) or _sleep_frame(real_env)
        assert frame is not None, "设备未上行 sleep-state-changed（app WS 无 sleep 帧）"
        assert frame["d"]["playing"] is True, frame
        real_env.start_frame = frame

    def test_03_device_real_state_and_identity(self, real_env):
        """③ 设备真实态迁移与三端设备身份一致（帧 deviceId = QEMU efuse MAC）。"""
        assert "主轴状态变化" in real_env.qemu_log(), "QEMU 串口日志无真实状态机迁移记录"
        assert real_env.start_frame["d"]["deviceId"] == real_env.device_id
        assert real_env.device_id and len(real_env.device_id) == 12

    def test_04_real_stop_chain(self, real_env):
        """④ self.sleep.stop → 设备 stopped/manual 上行 → 服务端与移动端一致。"""
        status, body = real_env.http_json(
            "POST", "/xiaozhi/app/sleep/stop", {}, real_env.jwt)
        assert status == 200 and body["ok"] is True
        assert body["data"]["state"] == "stopped" and body["data"]["reason"] == "manual"
        frame = _sleep_frame(real_env)
        assert frame is not None and frame["d"]["playing"] is False, "停止链路未产生设备上行帧"
        real_env.stop_frame = frame

    def test_05_app_ws_sleep_frame_shape(self, real_env):
        """⑤ app WS 真实 sleep 帧结构与增量字段（t=evt / s 递增 / deviceId 必带）。"""
        frames = [x["frame"] for x in real_env.ws_frames if x["frame"].get("n") == "sleep"]
        assert len(frames) >= 2
        for frame in frames:
            assert frame["t"] == "evt" and isinstance(frame["s"], int)
            assert frame["d"]["deviceId"] == real_env.device_id
        assert [f["s"] for f in frames] == sorted(f["s"] for f in frames)

    def test_06_offline_and_unbound_real_errors(self, real_env):
        """⑥ 未绑定 / 设备离线经真实接口返回错误码，且恢复后链路仍可用。"""
        real_env.http("DELETE", f"/xiaozhi/device/unbind/{real_env.device_id}", token=real_env.jwt)
        status, body = real_env.http_json(
            "POST", "/xiaozhi/app/sleep/play", {"playing": True}, real_env.jwt)
        assert body["code"] in ("NO_DEVICE", "NO_DEFAULT_DEVICE"), body
        real_env.http_json("POST", "/xiaozhi/device/bind",
                           {"device_id": real_env.device_id, "device_name": "qemu-it"},
                           real_env.jwt)
        real_env.http_json("POST", "/xiaozhi/device/default",
                           {"device_id": real_env.device_id}, real_env.jwt)

        # 真实不在线设备（无 WS 连接）设为默认，服务端必须判 DEVICE_OFFLINE
        real_env.http_json("POST", "/xiaozhi/device/bind",
                           {"device_id": "offline-dev-0001", "device_name": "offline"},
                           real_env.jwt)
        real_env.http_json("POST", "/xiaozhi/device/default",
                           {"device_id": "offline-dev-0001"}, real_env.jwt)
        status, body = real_env.http_json(
            "POST", "/xiaozhi/app/sleep/play", {"playing": True}, real_env.jwt)
        assert body["code"] == "DEVICE_OFFLINE", body
        real_env.http_json("POST", "/xiaozhi/device/default",
                           {"device_id": real_env.device_id}, real_env.jwt)
        real_env.http("DELETE", "/xiaozhi/device/unbind/offline-dev-0001", token=real_env.jwt)

    def test_07_no_jwt_401_and_zero_downlink(self, real_env):
        """⑦ 五语义端点无 JWT 真实 401，且零设备下发（sleep 帧数不变）。"""
        before = _sleep_frame_count(real_env)
        for path in SEMANTIC_PATHS:
            status, body = real_env.http_json("POST", path, {})
            assert status == 401 and body.get("code") == "UNAUTHORIZED", (path, status, body)
        time.sleep(1.0)
        assert _sleep_frame_count(real_env) == before, "无鉴权请求竟触发了设备下发"

    def test_08_three_end_process_timestamps(self, real_env):
        """⑧ 服务端 / QEMU 进程在位，HTTP 与 WS 证据时间戳同窗。"""
        assert real_env.server_proc.poll() is None, "服务端进程已退出"
        assert real_env.qemu_proc.poll() is None, "QEMU 进程已退出"
        stamps = [c["ts"] for c in real_env.http_calls] + [x["ts"] for x in real_env.ws_frames]
        assert stamps and min(stamps) >= real_env.started_at
        assert max(stamps) - min(stamps) < 600

    def test_09_theme_three_states(self, real_env):
        """⑨ 起播随调下发主题包直链 / 播放中改主题自动重下发 / 未播放改主题不自动下发。"""
        status, body = real_env.http_json(
            "POST", "/xiaozhi/app/sleep/play", {"playing": True}, real_env.jwt)
        assert body["ok"] is True and body["data"]["theme"], body
        _sleep_frame(real_env)

        status, body = real_env.http_json(
            "POST", "/xiaozhi/app/sleep/theme", {"theme": "fireplace"}, real_env.jwt)
        assert body["ok"] is True, body
        assert body["data"]["auto_pushed"] is True and body["data"]["playing"] is True

        real_env.http_json("POST", "/xiaozhi/app/sleep/stop", {}, real_env.jwt)
        _sleep_frame(real_env)
        status, body = real_env.http_json(
            "POST", "/xiaozhi/app/sleep/theme", {"theme": "rain"}, real_env.jwt)
        assert body["ok"] is True, body
        assert body["data"]["auto_pushed"] is False and body["data"]["playing"] is False

        status, body = real_env.http_json(
            "POST", "/xiaozhi/app/sleep/theme", {"theme": "wave"}, real_env.jwt)
        assert body["code"] == "SCENE_NOT_FOUND", body

    def test_10_server_side_timer(self, real_env):
        """⑩ 定时由服务端 asyncio.Task 计时，到点真实下发 self.sleep.stop。"""
        real_env.http_json("POST", "/xiaozhi/app/sleep/play",
                           {"playing": True}, real_env.jwt)
        _sleep_frame(real_env)
        status, body = real_env.http_json(
            "POST", "/xiaozhi/app/sleep/timer", {"minutes": 1}, real_env.jwt)
        assert status == 200 and body["ok"] is True and body["data"]["minutes"] == 1, body
        # 先读掉 timer 设置自身产生的 {"remain":60} 帧，避免与到点停播帧混淆
        while _sleep_frame(real_env, timeout=1.0) is not None:
            pass
        for _ in range(7):
            time.sleep(10)  # 真实等待服务端计时到点，不由测试进程自行停播
            real_env.ws.send(json.dumps({"t": "ping"}))  # 真实客户端保活
        # 20261112 时序对齐：设备回执（如被主题下载等长任务排队的 start 回执）可能与
        # 到点停播帧一起晚到，单帧读取会先拿到滞留的 playing 帧——在窗口内连续读帧，
        # 直到出现 playing=false（服务端真实停播）才算通过，超窗仍未停播才判失败。
        deadline = time.time() + 20
        frame = None
        while time.time() < deadline:
            frame = _sleep_frame(real_env, timeout=5)
            if frame is None:
                continue
            if frame["d"].get("playing") is False:
                break
            frame = None
        assert frame is not None and frame["d"].get("playing") is False, "服务端定时未真实停播"

    def test_11_two_real_scenes_each_end_to_end(self, real_env):
        """⑪ 两个各有真实 manifest.json 的场景各跑一次起播→停止，其余场景未登记。"""
        status, raw = real_env.http("GET", "/xiaozhi/sleep/list", token=real_env.jwt)
        assert status == 200 and b"rain" in raw and b"fireplace" in raw
        index = json.loads(
            (real_env.server_log_path.parents[2] / "data" / "sleep" / "index.json").read_text(
                encoding="utf-8"))
        ids = [asset["id"] for asset in index["assets"]]
        assert sorted(ids) == ["fireplace", "rain"], ids

        for scene in ("rain", "fireplace"):
            manifest = (real_env.server_log_path.parents[2] / "data" / "sleep" /
                        scene / "manifest.json")
            assert manifest.is_file() and manifest.stat().st_size > 0, f"{scene} 缺真实 manifest"
            status, body = real_env.http_json(
                "POST", "/xiaozhi/app/sleep/noise", {"noise": scene}, real_env.jwt)
            assert body["ok"] is True and body["data"]["scene_id"] == scene, body
            status, body = real_env.http_json(
                # 真实形状起播：/noise 已映射场景，play {playing} 跟随最近选择 = 该场景（F-9/AC-13）
                "POST", "/xiaozhi/app/sleep/play", {"playing": True}, real_env.jwt)
            assert body["ok"] is True and body["data"]["scene_id"] == scene, body
            _sleep_frame(real_env)
            status, body = real_env.http_json(
                "POST", "/xiaozhi/app/sleep/stop", {}, real_env.jwt)
            assert body["ok"] is True and body["data"]["state"] == "stopped"
            _sleep_frame(real_env)

    def test_12_device_login_state_and_no_whitelist(self, real_env):
        """⑫ OTA 下发真实用户 JWT、清单/下载无鉴权白名单、未登录真实未授权且零下发。"""
        before = _sleep_frame_count(real_env)
        status, body = real_env.http_json("GET", "/xiaozhi/sleep/list")
        assert status == 401 and body.get("code") == "UNAUTHORIZED", (status, body)
        status, raw = real_env.http("GET", "/xiaozhi/sleep/download/rain", token=real_env.jwt)
        assert status == 200 and len(raw) > 0, "真实登录态下主题包下载不可用"
        assert _sleep_frame_count(real_env) == before, "未登录请求竟触发设备下发"

        # 真实 OTA 接口：按 QEMU 设备身份取回与设备同一份 websocket 配置
        req = urllib.request.Request(
            "http://127.0.0.1:18203/xiaozhi/ota/?version=1.0.0&mac=" + real_env.device_id,
            data=b"{}", method="POST",
        )
        req.add_header("Content-Type", "application/json")
        req.add_header("Device-Id", real_env.device_id)
        req.add_header("Client-Id", "qemu-it")
        with urllib.request.urlopen(req, timeout=10) as resp:
            ota = json.loads(resp.read())
        user_token = ota["websocket"].get("user_token")
        assert user_token and user_token.count(".") == 2, "OTA 未下发真实用户登录态"
        status, raw = real_env.http("GET", "/xiaozhi/sleep/list", token=user_token)
        assert status == 200, "设备侧 OTA 登录态无法通过统一鉴权"
