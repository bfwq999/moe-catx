# -*- coding: utf-8 -*-
"""时钟主题下发产物的容器契约校验（AC-28a / AC-28b，CLKP 新契约）。

覆盖：
- AC-28a: `data/clock/index.json` 登记的**每个**主题，其 manifest 的 `bg.path`
          指向的文件都必须是合法 CLKP 容器（设备端与服务端导入统一契约，REQ-23 起）。
- AC-28b: `core.utils.clock_container.validate_container_bytes` 对各类坏样本
          分别返回 `ok=False` 与**精确对应**的 reason，对合法容器返回 `(True, "ok")`。

说明：`esp` 环境未装 pytest，故本文件除 pytest 风格的 `test_*` 函数外附
`__main__` 自跑入口（逐个执行 `test_*`，以退出码表达成败），两种运行方式等价。
"""
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from core.utils.clock_container import (  # noqa: E402
    iter_registered_themes,
    validate_container_bytes,
    validate_manifest_bg,
)

SERVER_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CLOCK_DIR = os.path.join(SERVER_DIR, "data", "clock")


# ---------------------------------------------------------------------------
# 工具：以真实合法 CLKP 为基底派生坏样本
# ---------------------------------------------------------------------------
def load_valid():
    """读取服务端已登记的合法主题容器（CLKP）作为基准样本。"""
    p = os.path.join(CLOCK_DIR, "default", "clock.bin")
    with open(p, "rb") as f:
        return f.read()


def flip(blob, idx):
    """翻转某字节，破坏对应 CRC（不动头部则破坏 body_crc）。"""
    b = bytearray(blob)
    b[idx] ^= 0xFF
    return bytes(b)


def rewrite_body_crc(blob):
    """按当前 payload 重算并写回 body_crc；因 body_crc 字段位于头部区(20:24)，
    需连带重算 header_crc，否则会先命中 header_crc_mismatch。"""
    b = bytearray(blob)
    nc = zlib.crc32(bytes(b[32:])) & 0xFFFFFFFF
    b[20:24] = nc.to_bytes(4, "little")
    hc = zlib.crc32(bytes(b[:24])) & 0xFFFFFFFF
    b[24:28] = hc.to_bytes(4, "little")
    return bytes(b)


def rewrite_header_crc(blob):
    """按当前头部（前 24 字节）重算并写回 header_crc。"""
    b = bytearray(blob)
    hc = zlib.crc32(bytes(b[:24])) & 0xFFFFFFFF
    b[24:28] = hc.to_bytes(4, "little")
    return bytes(b)


def drop_bg(blob):
    """把 bg 条目名改掉并重算 body_crc，得到「无 bg」的合法结构样本。"""
    b = bytearray(blob)
    cnt, _ = struct.unpack_from("<HH", b, 8)
    for i in range(cnt):
        off = 32 + i * 32
        if b[off:off + 2] == b"bg":
            b[off:off + 2] = b"xy"  # bg -> xy，仅改名字
            break
    return rewrite_body_crc(bytes(b))


def set_entry_count(blob, cnt):
    """改写条目数并重算 header_crc，避免先命中 header_crc_mismatch。"""
    b = bytearray(blob)
    struct.pack_into("<H", b, 8, cnt)
    return rewrite_header_crc(bytes(b))


def overflow_entry(blob):
    """把首个条目的 offset/size 改到越界，并平滑重算 body_crc。"""
    b = bytearray(blob)
    struct.pack_into("<I", b, 32 + 16, 0)          # offset = 0（< HEADER_SIZE）
    struct.pack_into("<I", b, 32 + 20, 0xFFFFFFFF)  # size 极大
    return rewrite_body_crc(bytes(b))


# ---------------------------------------------------------------------------
# AC-28a：真实登记主题
# ---------------------------------------------------------------------------
def test_registered_theme_bg_containers_are_valid():
    themes = iter_registered_themes(CLOCK_DIR)
    assert themes, "data/clock/index.json 未登记任何时钟主题，无法校验"

    failures = []
    for clock_id, theme_dir, manifest in themes:
        ok, reason = validate_manifest_bg(theme_dir, manifest)
        if not ok:
            bg_path = ((manifest or {}).get("bg") or {}).get("path")
            failures.append(f"{clock_id}: bg.path={bg_path!r} -> {reason}")

    assert not failures, "以下登记主题的背景容器非法：\n  " + "\n  ".join(failures)


# ---------------------------------------------------------------------------
# AC-28b：坏样本 reason 精确匹配
# ---------------------------------------------------------------------------
def test_accepts_valid_container():
    ok, reason = validate_container_bytes(load_valid())
    assert (ok, reason) == (True, "ok")


def test_rejects_too_short():
    ok, reason = validate_container_bytes(b"\x00" * 31)
    assert (ok, reason) == (False, "too_short")


def test_rejects_legacy_format():
    # REQ-18/19 的 esp_mmap_assets / gfx 头等非 CLKP 容器 -> 过期格式
    legacy = struct.pack("<BBHHI", 0x19, 0xE0, 360, 360, 720) + b"\x89EAF" + b"\x00" * 64
    ok, reason = validate_container_bytes(legacy)
    assert (ok, reason) == (False, "legacy_esp_mmap_assets")
    # 任意非 CLKP 头（长度足够）同样判过期
    ok2, reason2 = validate_container_bytes(b"XXXX" + b"\x00" * 200)
    assert (ok2, reason2) == (False, "legacy_esp_mmap_assets")


def test_rejects_body_crc_mismatch():
    blob = flip(load_valid(), 200)  # 改 payload 区一字节
    ok, reason = validate_container_bytes(blob)
    assert (ok, reason) == (False, "body_crc_mismatch")


def test_rejects_header_crc_mismatch():
    blob = flip(load_valid(), 10)  # 改头部 design 字节（避开 0:4 的 magic）
    ok, reason = validate_container_bytes(blob)
    assert (ok, reason) == (False, "header_crc_mismatch")


def test_rejects_empty_entries():
    blob = set_entry_count(load_valid(), 0)
    ok, reason = validate_container_bytes(blob)
    assert (ok, reason) == (False, "empty_entries")


def test_rejects_entry_overflow():
    blob = overflow_entry(load_valid())
    ok, reason = validate_container_bytes(blob)
    assert (ok, reason) == (False, "entry_overflow")


def test_rejects_missing_bg():
    blob = drop_bg(load_valid())
    ok, reason = validate_container_bytes(blob)
    assert (ok, reason) == (False, "missing_bg")


# ---------------------------------------------------------------------------
# __main__ 自跑入口（无 pytest 环境下也可判定）
# ---------------------------------------------------------------------------
def _run_all():
    tests = [
        (name, obj)
        for name, obj in sorted(globals().items())
        if name.startswith("test_") and callable(obj)
    ]
    failed = []
    for name, fn in tests:
        try:
            fn()
            print("PASS  %s" % name)
        except AssertionError as e:
            failed.append((name, str(e)))
            print("FAIL  %s\n      %s" % (name, e))
        except Exception as e:  # noqa: BLE001
            failed.append((name, "%s: %s" % (type(e).__name__, e)))
            print("ERROR %s\n      %s: %s" % (name, type(e).__name__, e))
    print("-" * 60)
    print("%d passed, %d failed" % (len(tests) - len(failed), len(failed)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(_run_all())
