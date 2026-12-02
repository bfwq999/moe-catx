#!/usr/bin/env python3
"""ws_min.py — 零依赖最小 WebSocket 服务端（asyncio 实现，RFC 6455 子集）。

定位：mock_xiaozhi_server.py 的**备用传输层**。当开发机没有第三方 `websockets`
库时（pip/apt 常受环境限制），仍可跑通 WS 联调与集成测试。

仅实现本 mock 需要的子集：
  · HTTP Upgrade 握手（Sec-WebSocket-Accept 计算）；
  · 文本 / 二进制数据帧（客户端→服务端必带 mask，需解 mask）；
  · ping→pong 自动应答；close 帧结束连接；
  · **不支持分片（continuation）**——mock 消息均为小帧，固件上行帧也在此规模内。

对外接口与 `websockets` 库保持一致（handler 协程 + conn.recv()/conn.send()），
使 mock_xiaozhi_server.py 的业务 handler 无需区分传输层。
"""

import asyncio
import base64
import hashlib

# RFC 6455 握手 GUID。
_WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"

_OP_CONT = 0x0
_OP_TEXT = 0x1
_OP_BINARY = 0x2
_OP_CLOSE = 0x8
_OP_PING = 0x9
_OP_PONG = 0xA


def _frame_bytes(opcode: int, data: bytes) -> bytes:
    """构造一个未掩码的服务端→客户端帧。"""
    n = len(data)
    if n < 126:
        head = bytes([0x80 | opcode, n])
    elif n < 65536:
        head = bytes([0x80 | opcode, 126]) + n.to_bytes(2, "big")
    else:
        head = bytes([0x80 | opcode, 127]) + n.to_bytes(8, "big")
    return head + data


class MiniWebSocket:
    """单条 WebSocket 连接的 asyncio 封装（接口对齐 websockets 库）。"""

    def __init__(self, reader, writer, path: str, remote):
        self._reader = reader
        self._writer = writer
        self.path = path
        self.remote_address = remote

    async def _read_frame(self):
        """读一帧，返回 (opcode, payload)；连接断开抛 IncompleteReadError。"""
        header = await self._reader.readexactly(2)
        b1, b2 = header[0], header[1]
        opcode = b1 & 0x0F
        masked = (b2 & 0x80) != 0
        length = b2 & 0x7F
        if length == 126:
            length = int.from_bytes(await self._reader.readexactly(2), "big")
        elif length == 127:
            length = int.from_bytes(await self._reader.readexactly(8), "big")
        mask = await self._reader.readexactly(4) if masked else b""
        data = await self._reader.readexactly(length) if length else b""
        if masked:
            data = bytes(b ^ mask[i % 4] for i, b in enumerate(data))
        return opcode, data

    async def recv(self):
        """收一条应用消息：文本返回 str，二进制返回 bytes；连接关闭返回 None。"""
        while True:
            opcode, data = await self._read_frame()
            if opcode == _OP_CLOSE:
                await self.close()
                return None
            if opcode == _OP_PING:
                self._writer.write(_frame_bytes(_OP_PONG, data))
                await self._writer.drain()
                continue
            if opcode == _OP_PONG:
                continue
            if opcode == _OP_CONT:
                # 本实现不支持分片：固件上行均为单帧小包，忽略续帧。
                continue
            if opcode == _OP_TEXT:
                return data.decode("utf-8", "replace")
            if opcode == _OP_BINARY:
                return data

    async def send(self, data):
        """发一条应用消息（str → 文本帧，bytes → 二进制帧）。"""
        if isinstance(data, str):
            self._writer.write(_frame_bytes(_OP_TEXT, data.encode("utf-8")))
        else:
            self._writer.write(_frame_bytes(_OP_BINARY, data))
        await self._writer.drain()

    def __aiter__(self):
        """支持 `async for message in websocket`（与 websockets 库一致）。"""
        return self

    async def __anext__(self):
        msg = await self.recv()
        if msg is None:
            raise StopAsyncIteration
        return msg

    async def close(self):
        try:
            self._writer.write(_frame_bytes(_OP_CLOSE, b""))
            await self._writer.drain()
        except Exception:
            pass
        try:
            self._writer.close()
        except Exception:
            pass


class _MiniServeContext:
    """与 `websockets.serve(...)` 的用法对齐：支持 `async with server:`。"""

    def __init__(self, server):
        self._server = server
        self._asyncio_server = None

    async def __aenter__(self):
        self._asyncio_server = await asyncio.start_server(
            self._server._on_client, self._server._host, self._server._port
        )
        return self._asyncio_server

    async def __aexit__(self, *exc):
        if self._asyncio_server is not None:
            self._asyncio_server.close()
            await self._asyncio_server.wait_closed()


class MiniWebSocketServer:
    """最小 WebSocket 服务端：把每条连接交给 handler 协程处理。"""

    def __init__(self, handler, host: str = "0.0.0.0", port: int = 8000, path: str = "/"):
        self._handler = handler
        self._host = host
        self._port = port
        self._path = path

    def serve(self):
        """返回可用 `async with` 的服务对象（与 websockets.serve 用法一致）。"""
        return _MiniServeContext(self)

    async def _on_client(self, reader, writer):
        remote = writer.get_extra_info("peername")
        try:
            request_line = await reader.readline()
            if not request_line:
                writer.close()
                return
            parts = request_line.decode("latin-1").split()
            path = parts[1] if len(parts) > 1 else "/"
            headers = {}
            while True:
                line = await reader.readline()
                if line in (b"\r\n", b"\n", b""):
                    break
                key, _, value = line.decode("latin-1").partition(":")
                headers[key.strip().lower()] = value.strip()
            key = headers.get("sec-websocket-key", "")
            accept = base64.b64encode(
                hashlib.sha1((key + _WS_GUID).encode("ascii")).digest()
            ).decode("ascii")
            writer.write(
                (
                    "HTTP/1.1 101 Switching Protocols\r\n"
                    "Upgrade: websocket\r\n"
                    "Connection: Upgrade\r\n"
                    f"Sec-WebSocket-Accept: {accept}\r\n\r\n"
                ).encode("ascii")
            )
            await writer.drain()
            conn = MiniWebSocket(reader, writer, path, remote)
            await self._handler(conn)
        except (asyncio.IncompleteReadError, ConnectionResetError, BrokenPipeError):
            pass
        except Exception as exc:  # 单连接异常不影响服务常驻
            print(f"[mini-ws] 连接处理异常：{exc}")
        finally:
            try:
                writer.close()
            except Exception:
                pass

    async def _serve_forever(self):
        """常驻服务内部实现（保留供参考；主用法是 serve() + async with）。"""
        server = await asyncio.start_server(self._on_client, self._host, self._port)
        async with server:
            await server.serve_forever()
