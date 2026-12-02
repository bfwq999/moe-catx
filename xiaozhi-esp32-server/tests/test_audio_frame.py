"""tests/test_audio_frame.py — 下行语音帧头构造（specs/transport AC-20①）。

覆盖：v3 帧字节布局（type=0 / route_id / payload_size 大端）、route_id=0 默认路由、
route_id 越界与 payload 超长的防御、与设备端 audio_route.cc 的契约一致性说明。

布局（两侧成对演进，REQ-16）：
    type(1)=0(OPUS) | route_id(1) | payload_size(2, 大端) | payload(N)
"""

import pytest

from core.handle.sendAudioHandle import build_audio_frame


def test_frame_layout_default_route():
    """route 0（默认路由）：type=0 | route=0 | size(大端) | payload。"""
    payload = bytes([0x11, 0x22, 0x33])
    frame = build_audio_frame(payload)
    assert frame == bytes([0x00, 0x00, 0x00, 0x03]) + payload


def test_frame_layout_with_route():
    """非默认路由：route_id 落在第 2 字节，payload_size 为大端序。"""
    payload = bytes(i % 256 for i in range(300))  # 300 字节，验证大端序 0x012C
    frame = build_audio_frame(payload, route_id=7)
    assert frame[0] == 0x00
    assert frame[1] == 7
    assert frame[2:4] == (300).to_bytes(2, "big")
    assert frame[4:] == payload
    assert len(frame) == 4 + 300


def test_frame_empty_payload():
    """空净荷：size 为 0，仅含 4 字节帧头。"""
    assert build_audio_frame(b"") == bytes([0x00, 0x00, 0x00, 0x00])


def test_frame_route_bounds():
    """route_id 越界须显式报错（0~255）。"""
    with pytest.raises(ValueError):
        build_audio_frame(b"x", route_id=-1)
    with pytest.raises(ValueError):
        build_audio_frame(b"x", route_id=256)
    # 边界值可用
    assert build_audio_frame(b"x", route_id=255)[1] == 255


def test_frame_type_guard():
    """非 bytes 输入须显式报错。"""
    with pytest.raises(TypeError):
        build_audio_frame("not-bytes")  # type: ignore[arg-type]


def test_frame_payload_too_large():
    """payload 超过 16 位长度字段上限须显式报错。"""
    with pytest.raises(ValueError):
        build_audio_frame(b"\x00" * 65536)


def test_frame_accepts_bytearray():
    """bytearray 输入等价于 bytes（不修改原对象）。"""
    buf = bytearray([0xAA, 0xBB])
    frame = build_audio_frame(buf)
    assert frame == bytes([0x00, 0x00, 0x00, 0x02, 0xAA, 0xBB])
    assert buf == bytearray([0xAA, 0xBB])
