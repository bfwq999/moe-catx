#!/usr/bin/env python3
"""
Offline GIF -> EAF encoder (no network, no Espressif online service).

Reverse-engineered from the firmware decoder in
  managed_components/espressif2022__esp_emote_gfx/src/lib/eaf/gfx_eaf_dec.{c,h}

It produces a `.eaf` file identical in layout to what the official online
converter (`esp32-gif.espressif.com`) emits, so the firmware decodes it the
same way. Validate output with `scripts/check_clock_eaf.py --eaf <out.eaf>`.

Encoding:
  * block type = RAW (5) by default -- directly mimics a decoded pixel buffer,
    so the firmware path `eaf_decode_raw` is trivially correct.
  * optionally RLE (0) for smaller files (`--encoding rle`).
  * bit_depth 8 (256-color palette) or 24 (RGB565, no palette).

Transparency: GIF transparent pixels (and fully transparent frames) are mapped
to a palette entry with RGBA = 0x00000000, which `eaf_palette_get_color` treats
as transparent, so the firmware renders no black blocks.

Usage:
  python gif_to_eaf_offline.py input.gif [-o out.eaf]
      [--bit-depth 8|24] [--resize WxH|off] [--split-height N]
      [--encoding raw|rle]
"""
import argparse
import os
import struct
import sys
from pathlib import Path

try:
    from PIL import Image, ImageSequence
except ImportError:
    sys.stderr.write("ERROR: Pillow is required (pip install pillow)\n")
    sys.exit(2)


# --- EAF container constants (from gfx_eaf_dec.h) -------------------------
EAF_FORMAT_MAGIC = 0x89
EAF_MAGIC_HEAD = 0x5A5A
EAF_MAGIC_LEN = 2
EAF_TABLE_OFFSET = 16
ENC_RAW = 5
ENC_RLE = 0
ENC_HUFFMAN = 1
VERSION = b"010000"


def rgb888_to_rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b & 0xF8) >> 3


MAX_COLORS = 256  # bit_depth 8 -> 1 << 8 palette entries (decoder reads num_colors = 1<<bit_depth)


def quantize_frame_rgba(img_rgba, width, height, dither=True):
    """Quantize one RGBA frame to <=256 colors, preserving transparency.

    Returns (indices, palette_bytes) where:
      - indices: list of ints in [0, 255], transparent pixels -> 0
      - palette_bytes: exactly 256*4 RGBA bytes (decoder expects 1<<bit_depth)
        stored as R=[2], G=[1], B=[0], A=[3] (see eaf_palette_get_color).
    Index 0 is reserved for transparent (RGBA = 0x00000000).

    dither=True uses Floyd-Steinberg error diffusion to minimize visible banding
    (the main lever against the "色素丢失" complaint); False = nearest-palette.
    """
    from PIL import Image as _Image

    im = _Image.frombytes("RGBA", (width, height), img_rgba)
    alpha = im.split()[3]
    im_rgb = im.convert("RGB")
    method = _Image.FLOYDSTEINBERG if dither else _Image.NONE
    # Quantize RGB (with optional dither) into at most 255 opaque colors.
    im_p = im_rgb.quantize(colors=255, method=_Image.MEDIANCUT, dither=method)
    pal = im_p.getpalette()  # RGB triples, length 768
    n_colors = len(pal) // 3

    # Build a 256-entry RGBA palette; entry 0 = transparent.
    palette = bytearray([0, 0, 0, 0])  # index 0 transparent
    for i in range(n_colors):
        r, g, b = pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2]
        palette += bytes([b, g, r, 255])  # opaque
    while len(palette) < MAX_COLORS * 4:
        palette += bytes([0, 0, 0, 0])  # pad unused

    indices = list(im_p.getdata())
    # Remap fully-transparent pixels (alpha == 0) to index 0.
    a_data = list(alpha.getdata())
    for i in range(len(indices)):
        if a_data[i] == 0:
            indices[i] = 0
    return indices, bytes(palette[:MAX_COLORS * 4])


def encode_block_raw_8(indices):
    """RAW block for 8bpp: 1 byte per pixel index."""
    return bytes([ENC_RAW]) + bytes(indices)


def encode_block_raw_24(rgb565_le):
    """RAW block for 24bpp: 2 bytes per pixel RGB565 little-endian."""
    return bytes([ENC_RAW]) + rgb565_le


def rle_encode_8(indices):
    """RLE matching eaf_decode_rle: pairs (repeat_count, repeat_value).

    eaf_decode_rle: while in_pos+1 < input_size: count=buf[pos]; val=buf[pos+1];
    writes `count` copies of `val`. So each value repeated is at least 1.
    """
    out = bytearray([ENC_RLE])
    if not indices:
        return bytes(out)
    prev = indices[0]
    cnt = 1
    for v in indices[1:]:
        if v == prev and cnt < 0xFF:
            cnt += 1
        else:
            out += bytes([cnt, prev])
            prev = v
            cnt = 1
    out += bytes([cnt, prev])
    return bytes(out)


def huffman_rle_encode(indices):
    """Encode a block of 8bpp indices via Huffman-of-RLE (EAF_ENCODING_HUFFMAN=1).

    Mirrors the firmware decoder eaf_decode_huffman_rle:
      block payload = [ENC_HUFFMAN][u16 dict_size LE][dict bytes][bitstream]
      dict[0]            = padding bits of the final bitstream byte
      dict tail          = per used symbol: {symbol(1), code_len(1), code((code_len+7)/8) big-endian}
      bitstream          = Huffman codes packed MSB-first; trailing byte padded with 0 bits.
    The Huffman coder compresses the byte-stream produced by rle_encode_8
    (the RLE type byte is stripped; decoder re-prepends ENC_RLE).
    """
    import heapq

    rle = bytearray(rle_encode_8(indices)[1:])  # drop leading ENC_RLE byte
    if not rle:
        rle = bytearray([0, 0])

    freq = [0] * 256
    for b in rle:
        freq[b] += 1

    heap = []
    order = 0
    for sym in range(256):
        if freq[sym] > 0:
            heapq.heappush(heap, (freq[sym], order, (sym, None, None)))
            order += 1

    # Single distinct symbol edge case: emit one 1-bit code (all zeros).
    if len(heap) == 1:
        sym = heap[0][2][0]
        dict_body = bytearray([sym, 1, 0])  # code_len=1, code=0
        dict_size = len(dict_body) + 1  # +1 for padding byte
        payload = bytearray(struct.pack("<H", dict_size))
        payload += bytes([0])  # padding bits = 0
        payload += dict_body
        nbytes = (len(rle) + 7) // 8
        return bytes([ENC_HUFFMAN]) + bytes(payload) + bytes(bytearray(nbytes))

    while len(heap) > 1:
        f1, _, n1 = heapq.heappop(heap)
        f2, _, n2 = heapq.heappop(heap)
        heapq.heappush(heap, (f1 + f2, order, (None, n1, n2)))
        order += 1
    root = heap[0][2]

    codes = {}

    def walk(node, code, length):
        sym, left, right = node
        if left is None and right is None:
            codes[sym] = (code, length)
            return
        if left is not None:
            walk(left, (code << 1), length + 1)
        if right is not None:
            walk(right, (code << 1) | 1, length + 1)

    walk(root, 0, 0)

    # Dict body (per symbol): symbol, code_len, code bytes (big-endian).
    dict_body = bytearray()
    for sym, (code, length) in sorted(codes.items()):
        nbytes = (length + 7) // 8
        code_bytes = code.to_bytes(nbytes, "big") if nbytes else b"\x00"
        dict_body += bytes([sym, length]) + code_bytes

    # Pack bitstream MSB-first.
    bitstream = bytearray()
    cur = 0
    nbits = 0
    for b in rle:
        code, length = codes[b]
        for i in range(length - 1, -1, -1):
            bit = (code >> i) & 1
            cur = (cur << 1) | bit
            nbits += 1
            if nbits == 8:
                bitstream.append(cur)
                cur = 0
                nbits = 0
    padding = 0
    if nbits > 0:
        padding = 8 - nbits
        cur = cur << padding  # pad with 0
        bitstream.append(cur)
    else:
        padding = 0

    dict_size = len(dict_body) + 1  # +1 padding byte
    payload = bytearray(struct.pack("<H", dict_size))
    payload += bytes([padding & 0xFF])
    payload += dict_body

    return bytes([ENC_HUFFMAN]) + bytes(payload) + bytes(bitstream)


def frame_to_eaf_8(img_rgba, width, height, split_height, encoding, dither=True):
    """Encode one RGBA frame (width*height*4 flat) as an 8bpp EAF frame.

    encoding: 'raw' | 'rle' | 'huffman'
    dither:   use Floyd-Steinberg dithering to reduce color banding
    """
    indices, palette = quantize_frame_rgba(img_rgba, width, height, dither=dither)
    num_colors = len(palette) // 4

    blocks = (height + split_height - 1) // split_height
    block_lens = []
    block_blobs = bytearray()

    for b in range(blocks):
        y0 = b * split_height
        y1 = min(y0 + split_height, height)
        bh = y1 - y0
        row_indices = indices[y0 * width:(y1 * width)]
        if encoding == "huffman":
            blob = huffman_rle_encode(row_indices)
        elif encoding == "rle":
            blob = rle_encode_8(row_indices)
        else:
            blob = encode_block_raw_8(row_indices)
        block_lens.append(len(blob))
        block_blobs += blob

    # Frame header. Layout must match eaf_probe_frame_info():
    #   [0:2]="_S"  [2]=reserved  [3:9]=version  [9]=bit_depth
    #   [10:18]=width,height,blocks,block_height
    header = bytearray()
    header += b"_S"
    header += b"\x00"  # reserved byte (decoder reads version from file_data[3])
    header += VERSION
    header += bytes([8])  # bit_depth
    header += struct.pack("<HHHH", width, height, blocks, split_height)
    for bl in block_lens:
        header += struct.pack("<I", bl)
    header += palette  # num_colors * 4

    frame_body = bytes(header) + bytes(block_blobs)
    # Prepend 0x5A5A magic
    return EAF_MAGIC_HEAD.to_bytes(2, "little") + frame_body


def frame_to_eaf_24(img_rgba, width, height, split_height, encoding):
    """Encode one RGBA frame as 24bpp (RGB565, no palette).

    encoding: 'raw' | 'rle' | 'huffman'
    """
    blocks = (height + split_height - 1) // split_height
    block_lens = []
    block_blobs = bytearray()

    for b in range(blocks):
        y0 = b * split_height
        y1 = min(y0 + split_height, height)
        bh = y1 - y0
        rgb565 = bytearray()
        for y in range(y0, y1):
            for x in range(width):
                i = (y * width + x) * 4
                r, g, b_, a = img_rgba[i], img_rgba[i + 1], img_rgba[i + 2], img_rgba[i + 3]
                if a == 0:
                    val = 0  # transparent -> 0 (firmware treats as black, acceptable for 24bpp)
                else:
                    val = rgb888_to_rgb565(r, g, b_)
                rgb565 += struct.pack("<H", val)
        if encoding == "huffman":
            blob = huffman_rle_encode(rgb565)
        elif encoding == "rle":
            blob = rle_encode_8(rgb565)
        else:
            blob = encode_block_raw_24(bytes(rgb565))
        block_lens.append(len(blob))
        block_blobs += blob

    header = bytearray()
    header += b"_S"
    header += b"\x00"  # reserved byte
    header += VERSION
    header += bytes([24])
    header += struct.pack("<HHHH", width, height, blocks, split_height)
    for bl in block_lens:
        header += struct.pack("<I", bl)
    # no palette for 24bpp

    frame_body = bytes(header) + bytes(block_blobs)
    return EAF_MAGIC_HEAD.to_bytes(2, "little") + frame_body


def gif_frames(gif_path, resize):
    """Yield (rgba_bytes, width, height) per frame."""
    im = Image.open(gif_path)
    if resize:
        tw, th = resize
    else:
        tw, th = im.size
    for frame in ImageSequence.Iterator(im):
        fr = frame.convert("RGBA")
        if resize:
            fr = fr.resize((tw, th), Image.LANCZOS)
        yield fr.tobytes(), tw, th


def build_eaf(frames, bit_depth, split_height, encoding):
    """frames: list of (rgba, w, h). Returns full .eaf bytes."""
    frame_blobs = []
    for (rgba, w, h) in frames:
        if bit_depth == 24:
            fb = frame_to_eaf_24(rgba, w, h, split_height, encoding)
        else:
            fb = frame_to_eaf_8(rgba, w, h, split_height, encoding)
        frame_blobs.append(fb)

    total_frames = len(frame_blobs)
    table_len = total_frames * 8
    # Compute data offsets
    data_base = EAF_TABLE_OFFSET + table_len
    frame_table = bytearray()
    offsets = []
    cur = 0
    for fb in frame_blobs:
        offsets.append(cur)
        frame_table += struct.pack("<II", len(fb), cur)
        cur += len(fb)
    data_region = b"".join(frame_blobs)

    table_plus_data = bytes(frame_table) + data_region
    checksum = sum(table_plus_data) & 0xFFFFFFFF

    out = bytearray()
    out += bytes([EAF_FORMAT_MAGIC])
    out += b"EAF"
    out += struct.pack("<I", total_frames)
    out += struct.pack("<I", checksum)
    out += struct.pack("<I", len(table_plus_data))
    out += table_plus_data
    return bytes(out)


def convert_file(src, dst, bit_depth=8, encoding="raw", resize=None, split_height=32):
    """Convert a single GIF file to EAF on disk (importable entry point).

    Args:
        src: input GIF path
        dst: output .eaf path
        bit_depth: 8 or 24
        encoding: 'raw' | 'rle' | 'huffman' (huffman = default, matches official service)
        resize: (w, h) tuple or None to keep original size
        split_height: vertical split height in pixels
    Returns: True on success, False otherwise.
    """
    if not os.path.isfile(src):
        sys.stderr.write("ERROR: file not found: %s\n" % src)
        return False
    try:
        frames = list(gif_frames(src, resize))
    except Exception as e:
        sys.stderr.write("ERROR: failed to decode %s: %s\n" % (src, e))
        return False
    if not frames:
        sys.stderr.write("ERROR: no frames decoded from %s\n" % src)
        return False
    out = build_eaf(frames, bit_depth, split_height, encoding)
    try:
        with open(dst, "wb") as f:
            f.write(out)
    except Exception as e:
        sys.stderr.write("ERROR: failed to write %s: %s\n" % (dst, e))
        return False
    print("OK   %s -> %s (%d frames, %d bytes, bit_depth=%d, %s)"
          % (src, dst, len(frames), len(out), bit_depth, encoding))
    return True


def main():
    ap = argparse.ArgumentParser(
        description="Offline GIF -> EAF encoder (no network).",
        formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("input", help="Input GIF file")
    ap.add_argument("-o", "--output", help="Output .eaf path (default: <input>.eaf)")
    ap.add_argument("--bit-depth", type=int, choices=[8, 24], default=8)
    ap.add_argument("--resize", default="466x466",
                    help="WxH target (default 466x466). 'off' = keep original.")
    ap.add_argument("--split-height", type=int, default=32)
    ap.add_argument("--encoding", choices=["raw", "rle", "huffman"], default="huffman")
    args = ap.parse_args()

    if not os.path.isfile(args.input):
        sys.stderr.write("ERROR: file not found: %s\n" % args.input)
        return 1

    resize = None
    v = args.resize.strip().lower()
    if v not in ("off", "none", ""):
        try:
            w, h = v.split("x")
            resize = (int(w), int(h))
        except ValueError:
            sys.stderr.write("ERROR: bad --resize %r, expected WxH or off\n" % args.resize)
            return 1

    use_rle = (args.encoding == "rle")
    frames = list(gif_frames(args.input, resize))
    if not frames:
        sys.stderr.write("ERROR: no frames decoded from %s\n" % args.input)
        return 1

    out = build_eaf(frames, args.bit_depth, args.split_height, use_rle)

    out_path = args.output or str(Path(args.input).with_suffix(".eaf"))
    with open(out_path, "wb") as f:
        f.write(out)

    print("OK   %s -> %s (%d frames, %d bytes, bit_depth=%d, %s)"
          % (args.input, out_path, len(frames), len(out), args.bit_depth, args.encoding))
    return 0


if __name__ == "__main__":
    sys.exit(main())
