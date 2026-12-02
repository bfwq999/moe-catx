#!/usr/bin/env python3
"""Host-side integrity check for clock EAF resources (AC-29 ①).

Mirrors what the firmware does at run time so a "bad resource" can be told apart
from a run-time memory/lifetime defect:

  * EAF container   : 0x89 'E' 'A' 'F' magic, frame table checksum
                      (``gfx_eaf_dec.c:735``), each frame's 0x5A5A magic.
  * Frame header    : ``_S`` + bit_depth/width/height/blocks/block_height +
                      block_len[] + palette (``gfx_eaf_dec.c:185``).
  * Block decoding  : exactly the firmware's parameters --
                      ``out_size = width * block_height`` (x2 for 24bpp) and
                      RLE as ``while in_pos + 1 < input_size: out += count``
                      (``eaf_decode_block`` / ``eaf_decode_rle``). An RLE stream
                      that expands to MORE than out_size is what triggers
                      ``E eaf: Decompressed buffer overflow, N > M``.

Also verifies that the EAF packed into the built mmap container ``clock.bin`` is
byte-identical to its source file, i.e. the packaging step did not corrupt it.

Usage:
    python3 scripts/check_clock_eaf.py
    python3 scripts/check_clock_eaf.py --eaf <file.eaf> [--container <clock.bin>]
    python3 scripts/check_clock_eaf.py --all        # also check every emoji EAF

Exit code: 0 = all checks passed, 1 = at least one failure.
"""
import argparse
import hashlib
import os
import struct
import sys

EAF_FORMAT_MAGIC = 0x89
EAF_MAGIC_HEAD = 0x5A5A
EAF_MAGIC_LEN = 2
EAF_TABLE_OFFSET = 16

ENCODING_NAMES = {0: "rle", 1: "huffman+rle", 2: "jpeg", 3: "huffman",
                  4: "heatshrink", 5: "raw"}


class CheckError(Exception):
    pass


def rle_len(data):
    """Expand length of an RLE stream, exactly like eaf_decode_rle()."""
    out = 0
    pos = 0
    n = len(data)
    while pos + 1 < n:
        out += data[pos]
        pos += 2
    return out


def check_eaf(buf, label):
    """Validate one EAF blob. Returns (frames, blocks) checked."""
    if len(buf) < EAF_TABLE_OFFSET + 8:
        raise CheckError("%s: too small to be an EAF (%d bytes)" % (label, len(buf)))
    if buf[0] != EAF_FORMAT_MAGIC:
        raise CheckError("%s: bad file magic 0x%02X (expected 0x89)" % (label, buf[0]))
    fmt = buf[1:4].decode("ascii", "replace")
    if fmt not in ("EAF", "AAF"):
        raise CheckError("%s: bad format string %r" % (label, fmt))

    total_frames, = struct.unpack_from("<I", buf, 4)
    stored_chk, = struct.unpack_from("<I", buf, 8)
    stored_len, = struct.unpack_from("<I", buf, 12)
    if EAF_TABLE_OFFSET + stored_len != len(buf):
        raise CheckError("%s: length mismatch (header says %d, actual %d)"
                         % (label, EAF_TABLE_OFFSET + stored_len, len(buf)))
    calc_chk = sum(buf[EAF_TABLE_OFFSET:EAF_TABLE_OFFSET + stored_len]) & 0xFFFFFFFF
    if stored_chk != calc_chk:
        raise CheckError("%s: table checksum mismatch (stored 0x%08X, calc 0x%08X)"
                         % (label, stored_chk, calc_chk))

    data_base = EAF_TABLE_OFFSET + total_frames * 8
    blocks_checked = 0
    for idx in range(total_frames):
        fsize, foff = struct.unpack_from("<II", buf, EAF_TABLE_OFFSET + idx * 8)
        start = data_base + foff
        if start + fsize > len(buf):
            raise CheckError("%s: frame %d exceeds file length" % (label, idx))
        frame = buf[start:start + fsize]
        if struct.unpack_from("<H", frame, 0)[0] != EAF_MAGIC_HEAD:
            raise CheckError("%s: frame %d bad magic header" % (label, idx))
        blocks_checked += check_frame(frame[EAF_MAGIC_LEN:], "%s frame %d" % (label, idx))
    return total_frames, blocks_checked


def check_frame(fd, label):
    if fd[0:2] == b"_C":
        # Flag frame: the firmware's eaf_get_frame_info() returns EAF_FORMAT_FLAG
        # for it and gfx_anim_prepare_frame() simply skips rendering. Legal, and
        # it carries no pixel blocks to check.
        return 0
    if fd[0:2] != b"_S":
        raise CheckError("%s: not a _S frame (%r)" % (label, fd[0:2]))
    bit_depth = fd[9]
    if bit_depth not in (4, 8, 24):
        raise CheckError("%s: invalid bit depth %d" % (label, bit_depth))
    width, height, blocks, block_height = struct.unpack_from("<HHHH", fd, 10)
    block_lens = [struct.unpack_from("<I", fd, 18 + i * 4)[0] for i in range(blocks)]
    num_colors = 0 if bit_depth == 24 else (1 << bit_depth)
    data_offset = 18 + blocks * 4 + num_colors * 4

    expect = width * block_height
    if bit_depth == 24:
        expect *= 2

    off = data_offset
    for i, blen in enumerate(block_lens):
        end = off + blen
        if end > len(fd):
            raise CheckError("%s: block %d truncated (ends at %d > %d)"
                             % (label, i, end, len(fd)))
        block = fd[off:end]
        encoding = block[0]
        payload = block[1:]
        if encoding == 0:  # RLE: the only encoding with a length overflow check
            got = rle_len(payload)
            if got > expect:
                raise CheckError(
                    "%s: block %d RLE overflow %d > %d (width=%d block_height=%d) "
                    "-- this is exactly 'Decompressed buffer overflow'"
                    % (label, i, got, expect, width, block_height))
        elif encoding not in ENCODING_NAMES:
            raise CheckError("%s: block %d unknown encoding %d" % (label, i, encoding))
        off = end
    return blocks


def parse_container(data, label):
    """Return {name: bytes} for an esp_mmap_assets container."""
    name_len = 32
    if len(data) < 12:
        raise CheckError("%s: container too small" % label)
    total_files, _chk, data_len = struct.unpack_from("<III", data, 0)
    if 12 + data_len != len(data):
        raise CheckError("%s: container length mismatch (header says %d, actual %d)"
                         % (label, 12 + data_len, len(data)))
    table = data[12:12 + total_files * (name_len + 12)]
    merged = data[12 + total_files * (name_len + 12):]
    out = {}
    off = 0
    for _ in range(total_files):
        name = table[off:off + name_len].split(b"\x00", 1)[0].decode("utf-8", "replace")
        size, offset, _w, _h = struct.unpack_from("<IIHH", table, off + name_len)
        off += name_len + 12
        if merged[offset:offset + 2] != b"\x5A\x5A":
            raise CheckError("%s: entry %r missing 0x5A5A payload prefix" % (label, name))
        content = merged[offset + 2:offset + 2 + size]
        if len(content) != size:
            raise CheckError("%s: entry %r truncated payload" % (label, name))
        out[name] = content
    return out


def md5(data):
    return hashlib.md5(data).hexdigest()


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.dirname(here)
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--eaf", help="single .eaf file to check")
    ap.add_argument("--container", help="clock.bin container to compare against --eaf")
    ap.add_argument("--all", action="store_true",
                    help="also check every emoji EAF under components/esp_emote_assets")
    args = ap.parse_args()

    targets = []
    if args.eaf:
        targets.append(("eaf", args.eaf, args.container))
    else:
        clock_dir = os.path.join(root, "components", "esp_emote_assets", "clock")
        if os.path.isdir(clock_dir):
            for sub in sorted(os.listdir(clock_dir)):
                res_dir = os.path.join(clock_dir, sub)
                if not os.path.isdir(res_dir):
                    continue
                eaf = os.path.join(res_dir, "default.eaf")
                if os.path.isfile(eaf):
                    container = os.path.join(root, "build", "clock_container_stage", "clock.bin")
                    targets.append(("clock", eaf,
                                    container if os.path.isfile(container) else None))
        if args.all:
            for sub in ("emoji_large", "emoji_small"):
                d = os.path.join(root, "components", "esp_emote_assets", sub)
                if not os.path.isdir(d):
                    continue
                for f in sorted(os.listdir(d)):
                    if f.endswith(".eaf"):
                        targets.append(("emote", os.path.join(d, f), None))

    if not targets:
        print("ERROR: no EAF targets found", file=sys.stderr)
        return 1

    failures = 0
    for kind, path, container in targets:
        with open(path, "rb") as f:
            buf = f.read()
        label = os.path.relpath(path, root)
        try:
            frames, blocks = check_eaf(buf, label)
            print("OK   %-58s frames=%-4d blocks=%-5d (%s)" % (label, frames, blocks, kind))
        except CheckError as e:
            failures += 1
            print("FAIL %s\n     %s" % (label, e))
            continue

        if container:
            with open(container, "rb") as f:
                files = parse_container(f.read(), container)
            if "default.eaf" not in files:
                failures += 1
                print("FAIL %s: container %s has no default.eaf"
                      % (label, os.path.relpath(container, root)))
                continue
            packed = files["default.eaf"]
            if packed != buf:
                failures += 1
                print("FAIL %s: container copy differs from source (md5 %s vs %s)"
                      % (label, md5(packed), md5(buf)))
            else:
                print("     container copy byte-identical (md5 %s)" % md5(buf))

    if failures:
        print("\n%d check(s) FAILED" % failures)
        return 1
    print("\nall EAF checks passed (no RLE block overflow, container copy intact)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
