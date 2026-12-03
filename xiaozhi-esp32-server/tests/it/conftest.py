# -*- coding: utf-8 -*-
"""IT-12 独立起停 fixture：测试进程自行拉起 / 停止真实服务端全栈与 QEMU 固件。

与根级 `tests/conftest.py` 的 sim 装配回归套件隔离：
- 子目录同名 autouse fixture 覆盖根级桩，IT-12 不接受任何假 conn / 假应答 / 假 JWT；
- 服务端与固件都是**独立真实进程**，测试进程只发真实 HTTP / WS 请求；
- 环境任一环节缺失（端口被占 / 镜像缺失 / 进程早退 / 设备不上线）即 FAIL，绝不 SKIPPED。

端口隔离：宿主 8000/8003 与 8103 均为使用者既有实例，一律不劫持。自启服务端用
18200（设备 WS）/ 18203（HTTP），QEMU 板 IT 专用构建产物把 CONFIG_OTA_URL 指向
18203；slirp 默认把访客侧 10.0.2.2:<port> 转发到宿主同端口，故无需 guestfwd。
XIAOZHI_DATABASE_URL 让自启服务端使用独立 DB，不污染既有账号/绑定数据。
"""
from __future__ import annotations

import json
import os
import re
import socket
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path

import pytest

SERVER_ROOT = Path(__file__).resolve().parents[2]
EMBEDDED_ROOT = SERVER_ROOT.parent / "xiaozhi-esp32-embedded2"
QEMU_BIN = Path("/home/leiyf/esp/qemu/build/qemu-system-xtensa")
FIRMWARE_BUILD = EMBEDDED_ROOT / "build-it"
FIRMWARE_IMAGE = FIRMWARE_BUILD / "qemu_flash.bin"
FIRMWARE_SDKCONFIG_H = FIRMWARE_BUILD / "config" / "sdkconfig.h"
CONFIG_FILE = SERVER_ROOT / "data" / ".config.yaml"
EVIDENCE = SERVER_ROOT / "data" / "it_evidence"

HTTP_BASE = "http://127.0.0.1:18203"
APP_WS_URL = "ws://127.0.0.1:18203/xiaozhi/app/ws"
SERVER_WS_PORT = 18200
SERVER_HTTP_PORT = 18203
QEMU_REPL_PORT = 5597
JWT_SECRET = "sleep-it-jwt-secret-20261108"
TEST_PHONE = "13800001988"
TEST_CODE = "123456"


# ---- 覆盖根级 conftest 的 4 个 autouse 桩（子目录同名 fixture 优先） ----
@pytest.fixture(autouse=True)
def clean_tables():
    yield


@pytest.fixture(autouse=True)
def patch_sessions():
    yield


@pytest.fixture(autouse=True)
def patch_token():
    yield


@pytest.fixture(autouse=True)
def patch_device_service():
    yield


def _port_open(port: int) -> bool:
    sock = socket.socket()
    sock.settimeout(0.3)
    try:
        return sock.connect_ex(("127.0.0.1", port)) == 0
    finally:
        sock.close()


class RealThreeEndEnv:
    """三端真实环境句柄：HTTP/WS 客户端 + 进程 + 证据落盘。"""

    def __init__(self) -> None:
        self.started_at = time.time()
        self.server_proc: subprocess.Popen | None = None
        self.qemu_proc: subprocess.Popen | None = None
        self.server_log_handle = None
        self.jwt: str = ""
        self.device_id: str = ""
        self.ws = None
        self.http_calls: list[dict] = []
        self.ws_frames: list[dict] = []
        self.qemu_log_path = EVIDENCE / "qemu_uart0.log"
        self.server_log_path = EVIDENCE / "server_stdout.log"
        self.db_path = EVIDENCE / "it_sleep.db"

    # 真实 HTTP：保留状态码、响应原始字节与请求时刻，作为三端同窗证据
    def http(self, method: str, path: str, body=None, token: str | None = None):
        data = json.dumps(body).encode("utf-8") if body is not None else None
        req = urllib.request.Request(HTTP_BASE + path, data=data, method=method)
        req.add_header("Content-Type", "application/json")
        if token:
            req.add_header("Authorization", "Bearer " + token)
        ts = time.time()
        try:
            with urllib.request.urlopen(req, timeout=15) as resp:
                status, raw = resp.status, resp.read()
        except urllib.error.HTTPError as exc:
            status, raw = exc.code, exc.read()
        self.http_calls.append({
            "ts": ts, "method": method, "path": path, "body": body,
            "status": status, "response_bytes": raw.decode("utf-8", errors="replace"),
        })
        return status, raw

    def http_json(self, method: str, path: str, body=None, token: str | None = None):
        status, raw = self.http(method, path, body, token)
        try:
            return status, json.loads(raw)
        except (ValueError, UnicodeDecodeError):
            return status, {}

    def ws_recv(self, timeout: float = 8.0):
        """收一条真实 app WS 帧（跳过非 evt 帧），并留证。"""
        # websockets 14.2 sync 客户端 recv 超时抛的是内建 TimeoutError
        deadline = time.time() + timeout
        while time.time() < deadline:
            try:
                raw = self.ws.recv(timeout=max(0.2, deadline - time.time()))
            except TimeoutError:
                break
            frame = json.loads(raw)
            self.ws_frames.append({"ts": time.time(), "frame": frame})
            if frame.get("t") == "evt":
                return frame
        return None

    def qemu_log(self) -> str:
        try:
            return self.qemu_log_path.read_text(encoding="utf-8", errors="ignore")
        except OSError:
            return ""

    def server_log(self) -> str:
        try:
            return self.server_log_path.read_text(encoding="utf-8", errors="ignore")
        except OSError:
            return ""

    def write_evidence(self) -> None:
        EVIDENCE.mkdir(parents=True, exist_ok=True)
        (EVIDENCE / "http_calls.jsonl").write_text(
            "".join(json.dumps(c, ensure_ascii=False) + "\n" for c in self.http_calls),
            encoding="utf-8",
        )
        (EVIDENCE / "app_ws_frames.jsonl").write_text(
            "".join(json.dumps(c, ensure_ascii=False) + "\n" for c in self.ws_frames),
            encoding="utf-8",
        )
        (EVIDENCE / "process_timestamps.json").write_text(json.dumps({
            "fixture_started_at": self.started_at,
            "server_pid": self.server_proc.pid if self.server_proc else None,
            "qemu_pid": self.qemu_proc.pid if self.qemu_proc else None,
            "device_id": self.device_id,
            "jwt_issued": bool(self.jwt),
            "server_ports": [SERVER_WS_PORT, SERVER_HTTP_PORT],
            "finished_at": time.time(),
        }, ensure_ascii=False, indent=2), encoding="utf-8")


def _prepare_config() -> str:
    """运行期改配置（teardown 逐字恢复，密钥等其它字段零改动）。

    websocket / vision_explain 的 LAN IP 换成 QEMU 可见的 10.0.2.2，端口同步换成
    自启实例端口（slirp 默认同端口转发）；监听端口也挪到隔离端口，不劫持既有实例。
    """
    original = CONFIG_FILE.read_text(encoding="utf-8")
    lines = []
    for line in original.splitlines(keepends=True):
        if "websocket:" in line and "192.168.1.3" in line:
            line = (line.replace("192.168.1.3", "10.0.2.2")
                        .replace(":8000/", f":{SERVER_WS_PORT}/"))
        elif "vision_explain:" in line and "192.168.1.3" in line:
            line = (line.replace("192.168.1.3", "10.0.2.2")
                        .replace(":8003/", f":{SERVER_HTTP_PORT}/"))
        elif line.strip().startswith("port: 8000"):
            line = line.replace("port: 8000", f"port: {SERVER_WS_PORT}")
        elif line.strip().startswith("http_port: 8003"):
            line = line.replace("http_port: 8003", f"http_port: {SERVER_HTTP_PORT}")
        lines.append(line)
    patched = "".join(lines)
    if not patched.endswith("\n"):
        patched += "\n"
    # 服务端计时断言要等 60s，需放宽 app WS 默认 60s 活性窗口（运行期注入、teardown 逐字恢复）
    patched += ("\napp_ws:\n  auth_timeout: 5\n  activity_timeout: 300\n")
    CONFIG_FILE.write_text(patched, encoding="utf-8")
    return original


def _ensure_firmware() -> None:
    """测试进程自启动环境的一环：重编 IT 专用固件（quickstart §8.2 ③）。

    板级 `sdkconfig_qemu` 的 OTA 端口只在本次运行期间临时改成隔离端口，重编完
    **逐字恢复**，日常 QEMU 配置最终态零改动；构建产物落在独立 `build-it/` 目录。
    """
    sdkconfig = EMBEDDED_ROOT / "sdkconfig_qemu"
    if not QEMU_BIN.exists():
        pytest.fail(f"QEMU 二进制缺失：{QEMU_BIN}")
    if not sdkconfig.exists():
        pytest.fail(f"QEMU 板级配置缺失：{sdkconfig}")
    original = sdkconfig.read_text(encoding="utf-8")
    url_orig = "http://10.0.2.2:8003/xiaozhi/ota/"
    url_it = f"http://10.0.2.2:{SERVER_HTTP_PORT}/xiaozhi/ota/"
    if url_orig not in original and url_it not in original:
        pytest.fail("板级 sdkconfig_qemu 未找到预期的 OTA_URL，无法准备 IT 固件")

    child_env = os.environ.copy()
    child_env["XIAOZHI_BOARD"] = "qemu"
    child_env["BUILD"] = str(FIRMWARE_BUILD)
    build_cmd = ("bash -c 'source /home/leiyf/.espressif/tools/"
                 "activate_idf_v6.0.2.sh >/dev/null 2>&1; "
                 "idf.py -B build-it build'")
    EVIDENCE.mkdir(parents=True, exist_ok=True)
    try:
        sdkconfig.write_text(original.replace(url_orig, url_it), encoding="utf-8")
        proc = subprocess.run(
            build_cmd, cwd=str(EMBEDDED_ROOT), env=child_env, shell=True,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=900,
        )
        (EVIDENCE / "firmware_build.log").write_bytes(proc.stdout)
    finally:
        sdkconfig.write_text(original, encoding="utf-8")
    if proc.returncode != 0:
        pytest.fail(f"IT 固件重编失败：{proc.stdout.decode('utf-8', errors='ignore')[-1500:]}")
    if not FIRMWARE_IMAGE.exists():
        pytest.fail(f"QEMU 固件镜像未生成：{FIRMWARE_IMAGE}")
    macro = FIRMWARE_SDKCONFIG_H.read_text(encoding="utf-8", errors="ignore")
    if url_it not in macro:
        pytest.fail("重编后固件构建配置未指向隔离端口，镜像可能是旧固件")


def _start_server(env: RealThreeEndEnv) -> None:
    EVIDENCE.mkdir(parents=True, exist_ok=True)
    handle = open(env.server_log_path, "ab", buffering=0)
    env.server_log_handle = handle
    child_env = os.environ.copy()
    child_env["XIAOZHI_JWT_SECRET"] = JWT_SECRET  # 凭据经环境变量注入，不落源码
    # 独立 DB：既有 xiaozhi.db 里 QEMU 固定 MAC 已被其它用户绑定，测试不得污染它
    if env.db_path.exists():
        env.db_path.unlink()
    child_env["XIAOZHI_DATABASE_URL"] = f"sqlite:///{env.db_path}"
    env.server_proc = subprocess.Popen(
        [sys.executable, "app.py"], cwd=str(SERVER_ROOT), env=child_env,
        stdout=handle, stderr=subprocess.STDOUT, start_new_session=True,
    )
    deadline = time.time() + 45
    while time.time() < deadline:
        if env.server_proc.poll() is not None:
            pytest.fail(f"真实服务端进程提前退出（code={env.server_proc.returncode}），日志：{env.server_log()[-2000:]}")
        try:
            status, _ = env.http("GET", "/xiaozhi/sleep/list")
            if status == 401:  # 服务已起且统一鉴权中间件真实生效（无白名单）
                return
        except (urllib.error.URLError, OSError):
            pass
        time.sleep(0.5)
    pytest.fail("真实服务端 45s 内未就绪（隔离端口无响应或鉴权中间件未生效）")


def _start_qemu(env: RealThreeEndEnv) -> None:
    env.qemu_log_path.write_text("", encoding="utf-8")
    cmd = [
        str(QEMU_BIN), "-M", "esp32s3", "-m", "8M",
        "-drive", f"file={FIRMWARE_IMAGE},if=mtd,format=raw",
        "-nic", "user",  # 10.0.2.2:<port> 默认转发到宿主同端口
        "-global", "driver=ssi_psram,property=is_octal,value=true",
        "-global", "driver=ssi_psram,property=size_mbytes,value=8",
        "-global", "driver=w25q80,property=size,value=0x1000000",
        "-audio", "none", "-display", "none",
        "-serial", f"file:{env.qemu_log_path}",
        "-serial", f"tcp::{QEMU_REPL_PORT},server,wait=off",
    ]
    with open(EVIDENCE / "qemu_stderr.log", "ab", buffering=0) as err:
        env.qemu_proc = subprocess.Popen(
            cmd, cwd=str(EMBEDDED_ROOT), stdout=err, stderr=subprocess.STDOUT,
            start_new_session=True,
        )
    deadline = time.time() + 90
    while time.time() < deadline:
        if env.qemu_proc.poll() is not None:
            pytest.fail(f"QEMU 进程提前退出（code={env.qemu_proc.returncode}），日志：{env.qemu_log()[-2000:]}")
        match = re.search(r"&mac=([0-9a-fA-F]{12})", env.qemu_log())
        if match:
            env.device_id = match.group(1)
            return
        time.sleep(0.5)
    pytest.fail("QEMU 90s 内未发起真实 OTA 请求（串口日志无 &mac=），固件未进入网络就绪态")


def _auth_bind_and_wait(env: RealThreeEndEnv) -> None:
    status, body = env.http_json("POST", "/xiaozhi/user/login",
                                 {"phone": TEST_PHONE, "code": TEST_CODE})
    assert status == 200 and body.get("ok") is True, f"真实登录失败：{status} {body}"
    env.jwt = body["data"]["token"]
    assert env.jwt and env.jwt.count(".") == 2, "登录未返回真实 JWT"

    first_device_id = env.device_id
    # 20261112_sleep-switch-effective 形状对齐：bind/set-default 自 20261107_device_manage
    # 起返回统一响应体 {"ok":true,"data":...}（旧 {success} 体仅 handle_update_role 保留），
    # fixture 断言随之对齐真实服务端（20261110 轮登记的 IT-12 基线漂移在此修复）。
    status, body = env.http_json("POST", "/xiaozhi/device/bind",
                                 {"device_id": env.device_id, "device_name": "qemu-it"},
                                 token=env.jwt)
    assert status == 200 and body.get("ok") is True, f"真实绑定失败：{status} {body}"
    status, body = env.http_json("POST", "/xiaozhi/device/default",
                                 {"device_id": env.device_id}, token=env.jwt)
    assert status == 200 and body.get("ok") is True, f"设默认设备失败：{status} {body}"

    # 首次 OTA 发生在绑定之前，服务端按 AC-12 不下发 user_token；绑定后重启真实固件，
    # 让第二次 OTA 携带真实用户登录态，设备侧清单 / 下载才可能通过统一鉴权。
    _stop(env.qemu_proc)
    _start_qemu(env)
    assert env.device_id == first_device_id, "QEMU 重启后设备身份漂移（efuse MAC 不稳定）"

    # 用真实业务判定设备上线（_resolve_default_device 直接读 ws_server._connections）
    deadline = time.time() + 90
    while time.time() < deadline:
        status, body = env.http_json("POST", "/xiaozhi/app/sleep/stop", {}, token=env.jwt)
        if status == 200 and body.get("ok") is True:
            break
        assert body.get("code") == "DEVICE_OFFLINE", f"设备上线探针出现非预期错误：{body}"
        time.sleep(1.0)
    else:
        pytest.fail("QEMU 真实固件 90s 内未进入服务端在线连接表（DEVICE_OFFLINE 持续）")


def _connect_app_ws(env: RealThreeEndEnv) -> None:
    from websockets.sync.client import connect
    env.ws = connect(APP_WS_URL,
                     additional_headers={"Authorization": "Bearer " + env.jwt},
                     open_timeout=10)
    env.ws.send(json.dumps({"t": "auth", "d": {"token": env.jwt}}))
    time.sleep(0.5)  # 等服务端 register_app_connection 完成


def _stop(proc: subprocess.Popen | None) -> None:
    if proc is None or proc.poll() is not None:
        return
    try:
        os.killpg(os.getpgid(proc.pid), 15)
        proc.wait(timeout=8)
    except (ProcessLookupError, subprocess.TimeoutExpired):
        try:
            os.killpg(os.getpgid(proc.pid), 9)
        except ProcessLookupError:
            pass


@pytest.fixture(scope="module")
def real_env():
    """模块级：一次起停，12 组断言共享同一套真实三端进程与证据。"""
    for port in (SERVER_WS_PORT, SERVER_HTTP_PORT, QEMU_REPL_PORT):
        if _port_open(port):
            pytest.fail(f"端口 {port} 已被占用——IT-12 不劫持既有实例，请先释放")

    _ensure_firmware()
    env = RealThreeEndEnv()
    original_config = _prepare_config()
    try:
        _start_server(env)
        _start_qemu(env)
        _auth_bind_and_wait(env)
        _connect_app_ws(env)
        yield env
    finally:
        if env.jwt and env.device_id:
            env.http("DELETE", f"/xiaozhi/device/unbind/{env.device_id}", token=env.jwt)
        env.write_evidence()
        if env.ws is not None:
            try:
                env.ws.close()
            except Exception:
                pass
        _stop(env.qemu_proc)
        _stop(env.server_proc)
        if env.server_log_handle is not None:
            env.server_log_handle.close()
        CONFIG_FILE.write_text(original_config, encoding="utf-8")


# ═══════════ music-playback E2E（music_env / IT-3~IT-5）测试基建 ═══════════
# 在 sleep IT 三端真实环境（自起服务端 18200/18203、build-it 固件 + QEMU REPL、
# 真实绑定 + JWT、独立 DB）之上补齐 music-playback 专用差异件：
#   · stub LLM：进程内 OpenAI 兼容服务（SSE 流式 + tool_calls，协议同生产 openai
#     provider），运行期经 data/.config.yaml 覆盖把 selected_module.LLM 指到 stub；
#     确定性返回 play_music 工具调用与固定对白，不触真实外部 LLM；
#   · 临时曲库：ffmpeg 现场生成 10 秒小 mp3（经配置覆盖 plugins.play_music.music_dir，
#     不写用户 data/ 与 music/；10s 为实跑校准——2s 曲目泵送窗承载不了打断/替换场景）；
#   · REPL 助手：QEMU UART1（tcp 5597）常驻连接，`say 文本` / `wake` 等效输入源；
#   · 唤醒词匹配集合随 core/wake_words.py 词表派生（设备经 OTA 装载默认词后上报
#     词文本"你好小智"即命中），使设备唤醒上报走
#     既有唤醒招呼路径（唤醒招呼指令上下文进大模型，F-13/DEC-4 形态零变更）。
# 配置与 DB 均为运行期覆盖/独立库，teardown 逐字恢复/随 evidence 目录留存，零生产改动。

import yaml  # noqa: E402  （.config.yaml 运行期程序化覆盖用）

MUSIC_EVIDENCE = EVIDENCE / "music"
MUSIC_WAKE_WORD = "你好小智"  # 匹配集合真源＝core/wake_words.py 词表派生（wakenet.json 默认词）；设备经 OTA 装载默认词后上报该词文本（20261203_wakeword-match-source，原固件 kDefaultWakeWord "hi" 口径废止）
MUSIC_LIB_SONGS = ("小星星IT", "小苹果IT")   # 与 E2E 用例 SONG_A/SONG_B 一致
MUSIC_SECONDS = 10.0                        # 泵送窗实跑校准（见模块 docstring）
STUB_GREETING = "嘿，欢迎回来！很高兴又见到你，今天想听点什么呀？"
STUB_PLAIN_REPLY = "好的呀，我都记下啦。"


class _StubLLMServer:
    """OpenAI 兼容 stub LLM：进程内 ThreadingHTTPServer，SSE 流式应答。

    决策锚为对话中最后一条 user 消息（last_user），确定性规则：
      · 该 user 消息之后紧跟 tool 结果消息 → 文本收尾（防工具链回归重复调用；
        注意 few-shot 示例中的临时 tool 消息在真实 user 之前，不计入）；
      · 含「唤醒招呼指令」→ 固定招呼对白（F-13/DEC-4 唤醒招呼路径真实触达大模型）；
      · 「播放X」 → tool_calls play_music({"song_name": "X"})（受理/曲库校验/定序/
        泵/信令全真实，仅 LLM 生成环节 stub）；
      · 「播放音乐」/「随机」 → play_music({"song_name": "random"})；
      · 其余 → 固定闲聊回复。
    requests() 供用例断言「文本真实进入大模型」（{ts, last_user} 记录）。
    """

    def __init__(self) -> None:
        import threading
        from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

        self.req_log: list[dict] = []
        outer = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, *args):  # 静默访问日志
                pass

            def do_POST(self):
                try:
                    length = int(self.headers.get("Content-Length", 0) or 0)
                    body = json.loads(self.rfile.read(length) or b"{}")
                except (ValueError, json.JSONDecodeError):
                    body = {}
                messages = body.get("messages") or []
                last_user = ""
                has_tool_result = False
                for m in messages:
                    role = m.get("role")
                    if role == "user":
                        last_user = m.get("content") or ""
                        has_tool_result = False   # tool 结果仅认「紧跟本条 user 之后」
                    elif role == "tool":
                        has_tool_result = True    # few-shot 临时 tool 在 user 前不会置位
                outer.req_log.append({"ts": time.time(), "last_user": last_user})
                decision = outer._decide(last_user, has_tool_result)
                try:
                    self.send_response(200)
                    self.send_header("Content-Type", "text/event-stream; charset=utf-8")
                    self.end_headers()
                    for chunk in outer._sse_chunks(decision):
                        self.wfile.write(
                            ("data: " + json.dumps(chunk, ensure_ascii=False) + "\n\n")
                            .encode("utf-8"))
                    self.wfile.write(b"data: [DONE]\n\n")
                    self.wfile.flush()
                except (BrokenPipeError, ConnectionResetError, OSError):
                    pass

        self.httpd = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.port = self.httpd.server_address[1]
        self.base_url = f"http://127.0.0.1:{self.port}/v1"
        self._thread = threading.Thread(target=self.httpd.serve_forever, daemon=True)
        self._thread.start()

    @staticmethod
    def _decide(last_user: str, has_tool_result: bool) -> dict:
        if has_tool_result:
            return {"kind": "content", "text": STUB_PLAIN_REPLY}
        if "唤醒招呼指令" in last_user:
            return {"kind": "content", "text": STUB_GREETING}
        stripped = last_user.strip()
        if stripped == "播放音乐" or "随机" in stripped:
            return {"kind": "tool", "arguments": {"song_name": "random"}}
        m = re.search(r"播放\s*(\S.*)", stripped)
        if m:
            return {"kind": "tool", "arguments": {"song_name": m.group(1).strip()}}
        return {"kind": "content", "text": STUB_PLAIN_REPLY}

    @staticmethod
    def _sse_chunks(decision: dict) -> list[dict]:
        def chunk(delta: dict, finish=None) -> dict:
            return {
                "id": "chatcmpl-stub-music",
                "object": "chat.completion.chunk",
                "created": int(time.time()),
                "model": "stub-music",
                "choices": [{"index": 0, "delta": delta, "finish_reason": finish}],
            }

        if decision["kind"] == "content":
            text = decision["text"]
            parts = [text[i:i + 8] for i in range(0, len(text), 8)] or [""]
            out = [chunk({"role": "assistant", "content": parts[0]})]
            out += [chunk({"content": p}) for p in parts[1:]]
            out.append(chunk({}, finish="stop"))
            return out
        # tool_calls：首块携 id/name，次块携完整 arguments（openai delta 协议形态）
        args = json.dumps(decision["arguments"], ensure_ascii=False)
        return [
            chunk({"role": "assistant", "tool_calls": [{
                "index": 0, "type": "function", "id": "call_stub_music_1",
                "function": {"name": "play_music", "arguments": ""},
            }]}),
            chunk({"tool_calls": [{
                "index": 0, "function": {"arguments": args},
            }]}),
            chunk({}, finish="tool_calls"),
        ]

    def requests(self) -> list[dict]:
        return list(self.req_log)

    def shutdown(self) -> None:
        try:
            self.httpd.shutdown()
            self.httpd.server_close()
        except Exception:
            pass


class _QemuRepl:
    """QEMU UART1 REPL（tcp 5597）常驻连接助手（sleep IT 无此件，music E2E 专用）。

    QEMU tcp chardev 单客户端语义：断开后 guest 侧 VFS 不自动复位（见 embedded2
    tools/repl_proxy.py 记录），故 fixture 全程只持有一条常驻连接。send 语义：
    清残留 → 发送（自动补换行）→ 采集 wait 秒窗口内的回包文本（REPL say 的
    「已发送文本」回执即在此窗口回收；wake 无回执，由设备串口日志判定受理）。
    """

    def __init__(self, port: int) -> None:
        import threading
        self._sock = socket.create_connection(("127.0.0.1", port), timeout=10)
        self._sock.settimeout(None)
        self._lock = threading.Lock()
        self._pending = bytearray()
        self._alive = True
        self._reader = threading.Thread(target=self._read_loop, daemon=True)
        self._reader.start()

    def _read_loop(self) -> None:
        while self._alive:
            try:
                data = self._sock.recv(4096)
            except OSError:
                break
            if not data:
                break
            with self._lock:
                self._pending.extend(data)

    def send(self, cmd: str, wait: float = 0.8) -> str:
        with self._lock:
            self._pending.clear()
        try:
            self._sock.sendall(cmd.encode("utf-8") + b"\n")
        except OSError as exc:
            return f"[repl send error] {exc}"
        deadline = time.time() + wait
        while time.time() < deadline:
            time.sleep(0.02)
        with self._lock:
            return self._pending.decode("utf-8", errors="ignore")

    def close(self) -> None:
        self._alive = False
        try:
            self._sock.close()
        except Exception:
            pass


class MusicRealEnv(RealThreeEndEnv):
    """music-playback E2E 环境句柄：sleep 三端句柄 + music_env 专用成员。

    在既有 HTTP/WS 客户端、jwt、进程与日志句柄之上补齐：
      · evidence_dir：服务端观测钩子 JSONL（server_observations.jsonl）所在目录；
      · qemu_log_len / server_log_len：窗口偏移锚（用例以 len 做日志切片）；
      · repl：REPL 助手（say/wake 等效输入源）；
      · stub_llm：stub LLM 句柄（requests 断言文本触达）；
      · last_window / wake_ts / first_wake_server0：用例间传递的窗口状态（由用例写）。
    """

    def __init__(self) -> None:
        super().__init__()
        self.evidence_dir = MUSIC_EVIDENCE
        self.server_log_path = MUSIC_EVIDENCE / "server_stdout.log"
        self.qemu_log_path = MUSIC_EVIDENCE / "qemu_uart0.log"
        self.db_path = MUSIC_EVIDENCE / "it_music.db"
        self.repl: _QemuRepl | None = None
        self.stub_llm: _StubLLMServer | None = None
        self.last_window: dict = {}

    def qemu_log_len(self) -> int:
        return len(self.qemu_log())

    def server_log_len(self) -> int:
        return len(self.server_log())


def _gen_mp3_file(path: Path, seconds: float = MUSIC_SECONDS) -> None:
    """ffmpeg 现场生成曲库小 mp3（真实 ffmpeg 子进程解码路径的输入源）。"""
    subprocess.run(
        [
            "ffmpeg", "-y", "-hide_banner", "-loglevel", "error",
            "-f", "lavfi", "-i", f"sine=frequency=440:duration={seconds}",
            "-ar", "44100", "-ac", "1", "-b:a", "64k", str(path),
        ],
        check=True, capture_output=True,
    )


def _prepare_music_config(stub_base_url: str, music_dir: Path) -> str:
    """运行期改配置（teardown 逐字恢复）：sleep IT 端口隔离 + music 专用覆盖。

    注意：data/.config.yaml 顶层已存在 selected_module / plugins 键（wakeup_words 键
    已随 20261203_wakeword-match-source 废止），不能沿用 sleep IT 的「文本追加」法
    ——YAML 重复顶层键后者整块胜出，会把既有 TTS/ASR 等配置静默丢掉。这里改为
    safe_load 后程序化设键再 safe_dump，其余键值语义逐项保持；teardown 恢复原文（含注释）。
    """
    original = CONFIG_FILE.read_text(encoding="utf-8")
    lines = []
    for line in original.splitlines(keepends=True):
        if "websocket:" in line and "192.168.1.3" in line:
            line = (line.replace("192.168.1.3", "10.0.2.2")
                        .replace(":8000/", f":{SERVER_WS_PORT}/"))
        elif "vision_explain:" in line and "192.168.1.3" in line:
            line = (line.replace("192.168.1.3", "10.0.2.2")
                        .replace(":8003/", f":{SERVER_HTTP_PORT}/"))
        elif line.strip().startswith("port: 8000"):
            line = line.replace("port: 8000", f"port: {SERVER_WS_PORT}")
        elif line.strip().startswith("http_port: 8003"):
            line = line.replace("http_port: 8003", f"http_port: {SERVER_HTTP_PORT}")
        lines.append(line)
    config = yaml.safe_load("".join(lines)) or {}

    # LLM → 进程内 stub（OpenAI 兼容；仅 LLM 生成环节 stub，其余全真实）
    llm_section = config.get("LLM") or {}
    llm_section["MusicStubLLM"] = {
        "type": "openai",
        "base_url": stub_base_url,
        "model_name": "stub-music",
        "api_key": "stub-music-key",
    }
    config["LLM"] = llm_section
    config.setdefault("selected_module", {})["LLM"] = "MusicStubLLM"

    # 曲库 → 临时目录（不写用户 data/ 与 music/）
    plugins_section = config.get("plugins") or {}
    play_music_cfg = plugins_section.get("play_music") or {}
    play_music_cfg["music_dir"] = str(music_dir)
    play_music_cfg["refresh_time"] = 1
    plugins_section["play_music"] = play_music_cfg
    config["plugins"] = plugins_section

    # 唤醒词匹配集合随 core/wake_words.py 词表派生（20261203_wakeword-match-source，
    # 静态 config wakeup_words 键废止）：REPL wake 上报默认词文本即命中，
    # 走既有唤醒招呼路径（唤醒招呼指令上下文进大模型，F-13/DEC-4）；say 文本不命中，链路不变。

    CONFIG_FILE.write_text(
        yaml.safe_dump(config, allow_unicode=True, sort_keys=False),
        encoding="utf-8")
    return original


def _start_music_server(env: MusicRealEnv) -> None:
    """自起真实服务端全栈，入口用观测钩子包装的 _server_entry_music_it.py。

    与 sleep IT 的 _start_server 同构（18200/18203、JWT 环境变量、独立 DB、
    401 就绪探针），仅两处差异：入口脚本带纯观测钩子（不改生产行为）、
    观测记录与 stdout 日志逐轮清空防跨轮串味。
    """
    MUSIC_EVIDENCE.mkdir(parents=True, exist_ok=True)
    (MUSIC_EVIDENCE / "server_observations.jsonl").write_text("", encoding="utf-8")
    env.server_log_path.write_text("", encoding="utf-8")
    handle = open(env.server_log_path, "ab", buffering=0)
    env.server_log_handle = handle
    child_env = os.environ.copy()
    child_env["XIAOZHI_JWT_SECRET"] = JWT_SECRET
    if env.db_path.exists():
        env.db_path.unlink()
    child_env["XIAOZHI_DATABASE_URL"] = f"sqlite:///{env.db_path}"
    entry = Path(__file__).resolve().parent / "_server_entry_music_it.py"
    env.server_proc = subprocess.Popen(
        [sys.executable, str(entry), str(MUSIC_EVIDENCE)], cwd=str(SERVER_ROOT),
        env=child_env, stdout=handle, stderr=subprocess.STDOUT,
        start_new_session=True,
    )
    deadline = time.time() + 45
    while time.time() < deadline:
        if env.server_proc.poll() is not None:
            pytest.fail(f"真实服务端进程提前退出（code={env.server_proc.returncode}），"
                        f"日志：{env.server_log()[-2000:]}")
        try:
            status, _ = env.http("GET", "/xiaozhi/sleep/list")
            if status == 401:
                return
        except (urllib.error.URLError, OSError):
            pass
        time.sleep(0.5)
    pytest.fail("真实服务端 45s 内未就绪（隔离端口无响应或鉴权中间件未生效）")


def _music_auth_bind_and_wait(env: MusicRealEnv) -> None:
    """真实登录 + 绑定 + 设默认 + 重启等上线（music E2E 版）。

    流程与 sleep IT 的 _auth_bind_and_wait 同构；唯一差异：本分支 bind/default/
    unbind 四接口已统一为 {"ok": true, "data": ...} 响应体（core/user/device_handler.py
    口径），sleep 共享 helper 仍断言 legacy {"success"} 体，music 链路按本分支
    契约断言 ok 体。登录 / 设备在线探针（sleep/stop 的 ok/code 体）两分支一致。
    """
    status, body = env.http_json("POST", "/xiaozhi/user/login",
                                 {"phone": TEST_PHONE, "code": TEST_CODE})
    assert status == 200 and body.get("ok") is True, f"真实登录失败：{status} {body}"
    env.jwt = body["data"]["token"]
    assert env.jwt and env.jwt.count(".") == 2, "登录未返回真实 JWT"

    first_device_id = env.device_id
    status, body = env.http_json("POST", "/xiaozhi/device/bind",
                                 {"device_id": env.device_id, "device_name": "qemu-it"},
                                 token=env.jwt)
    assert status == 200 and body.get("ok") is True, f"真实绑定失败：{status} {body}"
    status, body = env.http_json("POST", "/xiaozhi/device/default",
                                 {"device_id": env.device_id}, token=env.jwt)
    assert status == 200 and body.get("ok") is True, f"设默认设备失败：{status} {body}"

    # 首次 OTA 发生在绑定之前，服务端按 AC-12 不下发 user_token；绑定后重启真实固件，
    # 让第二次 OTA 携带真实用户登录态，设备侧清单 / 下载才可能通过统一鉴权。
    _stop(env.qemu_proc)
    _start_qemu(env)
    assert env.device_id == first_device_id, "QEMU 重启后设备身份漂移（efuse MAC 不稳定）"

    # 用真实业务判定设备上线（_resolve_default_device 直接读 ws_server._connections）
    deadline = time.time() + 90
    while time.time() < deadline:
        status, body = env.http_json("POST", "/xiaozhi/app/sleep/stop", {}, token=env.jwt)
        if status == 200 and body.get("ok") is True:
            break
        assert body.get("code") == "DEVICE_OFFLINE", f"设备上线探针出现非预期错误：{body}"
        time.sleep(1.0)
    else:
        pytest.fail("QEMU 真实固件 90s 内未进入服务端在线连接表（DEVICE_OFFLINE 持续）")


@pytest.fixture(scope="module")
def music_env(tmp_path_factory):
    """模块级：music-playback E2E 三端真实环境一次起停。

    装配 = sleep IT 同构（_ensure_firmware 重编 IT 固件 → 独立 DB 服务端 → QEMU →
    真实登录/绑定/重启上线）+ music 差异件（stub LLM、临时曲库、REPL 助手）。
    环境任一环节缺失即 FAIL，绝不 SKIPPED；teardown 解绑设备、停进程、
    stub 关停、配置逐字恢复。
    """
    for port in (SERVER_WS_PORT, SERVER_HTTP_PORT, QEMU_REPL_PORT):
        if _port_open(port):
            pytest.fail(f"端口 {port} 已被占用——music E2E 不劫持既有实例，请先释放")

    _ensure_firmware()

    stub = _StubLLMServer()
    music_lib = tmp_path_factory.mktemp("music_lib_e2e")
    for name in MUSIC_LIB_SONGS:
        _gen_mp3_file(music_lib / f"{name}.mp3")

    env = MusicRealEnv()
    env.stub_llm = stub
    original_config = _prepare_music_config(stub.base_url, music_lib)
    try:
        _start_music_server(env)
        _start_qemu(env)
        _music_auth_bind_and_wait(env)
        env.repl = _QemuRepl(QEMU_REPL_PORT)
        yield env
    finally:
        if env.jwt and env.device_id:
            env.http("DELETE", f"/xiaozhi/device/unbind/{env.device_id}", token=env.jwt)
        env.write_evidence()
        if env.repl is not None:
            env.repl.close()
        _stop(env.qemu_proc)
        _stop(env.server_proc)
        if env.server_log_handle is not None:
            env.server_log_handle.close()
        stub.shutdown()
        CONFIG_FILE.write_text(original_config, encoding="utf-8")
