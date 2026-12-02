# -*- coding: utf-8 -*-
"""真实服务端通道端到端验证（server 份 §3.1 / IP-11）。

1) 上行真实端点：POST /xiaozhi/user/login 返回统一响应体 + JWT；
2) 下行真实 WS 推送：连接 /xiaozhi/app/ws、首帧认证、服务端回推 evt 快照帧；
3) 认证超时：连接后不认证、超过窗口即断开且认证前零业务帧。

用法（dev 服务端已在 8013 监听）：
  python scripts/verify_app_ws.py
"""
import asyncio
import json

import aiohttp

BASE = "http://127.0.0.1:8013"
PHONE = "13800000000"
CODE = "123456"


async def main() -> None:
    async with aiohttp.ClientSession() as s:
        # —— 1) 上行真实端点：登录取统一响应体 + JWT ——
        async with s.post(BASE + "/xiaozhi/user/login", json={"phone": PHONE, "code": CODE}) as r:
            body = await r.json()
        assert body.get("ok") is True, f"登录未返回 ok: {body}"
        token = (body.get("data") or {}).get("token")
        assert isinstance(token, str) and token, f"登录未返回 token: {body}"
        print("[ok] 登录统一响应体 + JWT:", token[:20], "...")

        # —— 2) 下行真实 WS 推送：认证后收到 evt 快照帧 ——
        async with s.ws_connect(BASE + "/xiaozhi/app/ws") as ws:
            await ws.send_json({"t": "auth", "d": {"token": token}})
            frames = []
            for _ in range(5):
                try:
                    msg = await asyncio.wait_for(ws.receive(), timeout=5)
                except asyncio.TimeoutError:
                    break
                if msg.type == aiohttp.WSMsgType.TEXT:
                    frames.append(json.loads(msg.data))
                elif msg.type in (aiohttp.WSMsgType.CLOSE, aiohttp.WSMsgType.CLOSED, aiohttp.WSMsgType.ERROR):
                    break
            print("[recv] 帧:", json.dumps(frames, ensure_ascii=False))
            assert frames, "认证后未收到任何下行帧"
            assert frames[0]["t"] == "evt", f"首帧非 evt: {frames[0]}"
            assert "deviceId" in (frames[0].get("d") or {}), f"快照帧缺 deviceId: {frames[0]}"
            assert frames[0]["d"]["deviceId"] == "dev-moecat-it", f"deviceId 不符: {frames[0]}"
            assert isinstance(frames[0].get("s"), int), f"缺递增序号 s: {frames[0]}"
            print("[ok] 下行 WS 推送 evt 快照帧:", frames[0])

        # —— 3) 认证超时：不认证即断开、且认证前零业务帧 ——
        async with s.ws_connect(BASE + "/xiaozhi/app/ws") as ws:
            pre = []
            # 单次等待关闭帧（认证窗口 2s，留 4s 余量）；
            # 注意：不可用短 timeout 轮询 receive——wait_for 超时会 cancel 掉
            # aiohttp 的 receive() 协程，反而丢失后续关闭帧
            closed = False
            try:
                msg = await asyncio.wait_for(ws.receive(), timeout=4)
                if msg.type == aiohttp.WSMsgType.TEXT:
                    pre.append(msg.data)
                elif msg.type in (aiohttp.WSMsgType.CLOSE, aiohttp.WSMsgType.CLOSED, aiohttp.WSMsgType.ERROR):
                    closed = True
            except asyncio.TimeoutError:
                pass
            assert not pre, f"认证前不应下发业务帧: {pre}"
            assert closed, "超过认证窗口仍未断开"
            print("[ok] 认证超时断开且认证前零业务帧")

    print("\n=== 真实服务端通道联调全部通过 ===")


if __name__ == "__main__":
    asyncio.run(main())
