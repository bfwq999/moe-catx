#!/usr/bin/env python3
# 排查用辅助脚本（不进固件）：host 侧解析 /assets/clock/clock.bin 容器，
# 取出 default.eaf 并解码第 0 帧，验证资产像素数据是否完好（对照真机花屏问题）。
import struct, sys
from collections import Counter

path = sys.argv[1] if len(sys.argv) > 1 else "main/assets/clock/clock.bin"
data = open(path, "rb").read()
print(f"文件大小: {len(data)}")

# ---- mmap_assets 容器头：count(4) checksum(4) table_len(4) + N*(name[16] size(4) offset(4) w(2) h(2))
count, chk, tlen = struct.unpack_from("<III", data, 0)
print(f"条目数={count} checksum=0x{chk:x} table_len={tlen}")
NAME_LEN = 16
entries = []
for i in range(count):
    off = 12 + i * (NAME_LEN + 12)
    name = data[off:off + NAME_LEN].split(b"\0")[0].decode()
    size, aoff, w, h = struct.unpack_from("<IIHH", data, off + NAME_LEN)
    print(f"  [{i}] {name} size={size} offset={aoff} {w}x{h}")
    entries.append((name, size, aoff))

blob_off, blob_size = next((12 + count * (NAME_LEN + 12) + aoff + 2, s)  # +2 跳过 0x5A5A 前缀
                           for n, s, aoff in entries if n == "default.eaf")
eaf = data[blob_off:blob_off + blob_size]
print(f"default.eaf 载荷: offset={blob_off} size={blob_size} magic={eaf[:4].hex()}")

# ---- EAF 头：0x89 'EAF' num(4) checksum(4) table_len(4) + N*(frame_size(4) frame_offset(4))
assert eaf[0] == 0x89 and eaf[1:4] == b"EAF"
num, = struct.unpack_from("<I", eaf, 4)
stored_chk, stored_tlen = struct.unpack_from("<II", eaf, 8)
calc = sum(eaf[16:16 + stored_tlen]) & 0xFFFFFFFF
print(f"帧数={num} table_len={stored_tlen} checksum {'OK' if calc == stored_chk else 'FAIL'}")
TAB = 16
frames = []
for i in range(num):
    fsz, foff = struct.unpack_from("<II", eaf, TAB + i * 8)
    fmem = TAB + num * 8 + foff
    assert eaf[fmem:fmem + 2] == b"\x5a\x5a", f"帧{i} 魔数错"
    frames.append((fmem + 2, fsz))  # +2 跳过 0x5A5A
print(f"帧 0：载荷偏移={frames[0][0]} 大小={frames[0][1]}")

# ---- 帧头：'_S'(2) pad(1) ver[6] bit_depth(1) w(2) h(2) blocks(2) block_h(2) block_len[n](4) palette[n](4)
fo = frames[0][0]
fmt = eaf[fo:fo + 2]
assert fmt == b"_S", fmt
bit_depth = eaf[fo + 9]
w, h, blocks, block_h = struct.unpack_from("<HHHH", eaf, fo + 10)
print(f"帧头: {w}x{h} bit_depth={bit_depth} blocks={blocks} block_height={block_h}")
blens = struct.unpack_from(f"<{blocks}I", eaf, fo + 18)
ncolors = 1 << bit_depth
data_off = 18 + blocks * 4 + ncolors * 4
palette = eaf[fo + 18 + blocks * 4: fo + data_off]
print(f"调色板前 4 项: {[palette[i*4:(i+1)*4].hex() for i in range(4)]}")

# ---- 逐块解码（RLE=0 / Huffman=1,3 / JPEG=2 / Heatshrink=4 / RAW=5）
enc_used = Counter()
out = bytearray(w * h)
ok = True
boff = data_off
for b in range(blocks):
    blk = eaf[fo + boff: fo + boff + blens[b]]
    boff += blens[b]
    enc = blk[0]
    enc_used[enc] += 1
    payload = blk[1:]
    dst = bytearray(w * block_h)
    if enc == 0 or enc == 1 or enc == 3:  # RLE / Huffman+RLE / 直接 Huffman
        payload2 = payload
        if enc != 0:
            # Huffman：dict_size(2LE) + 字典[dict_size]（首字节为填充位数）+ 编码数据
            dict_size = payload[0] | (payload[1] << 8)
            dict_bytes = payload[2:2 + dict_size]
            enc_data = payload[2 + dict_size:]
            # 重建哈夫曼树（与 gfx_eaf_dec.c huffman_decode_data 同逻辑）
            root = {}
            node_key = 0
            tree = [{}, None]  # 用 dict：节点 -> {0:子, 1:子, 'sym':符号}
            tree[0] = {}
            pos = 1  # dict_bytes[0] 为 padding
            while pos < len(dict_bytes):
                sym = dict_bytes[pos]
                clen = dict_bytes[pos + 1]
                pos += 2
                cbytes = dict_bytes[pos:pos + (clen + 7) // 8]
                pos += (clen + 7) // 8
                code = int.from_bytes(cbytes, "big")
                node = tree[0]
                for bit in range(clen - 1, -1, -1):
                    b = (code >> bit) & 1
                    if b not in node:
                        node[b] = {}
                    node = node[b]
                node["sym"] = sym
            total_bits = len(enc_data) * 8 - (dict_bytes[0] if dict_bytes else 0)
            tmp = bytearray()
            node = tree[0]
            for bi in range(total_bits):
                bit = (enc_data[bi // 8] >> (7 - bi % 8)) & 1
                node = node.get(bit)
                if node is None:
                    print(f"  块{b}: 哈夫曼路径无效 bit={bi}")
                    ok = False
                    break
                if "sym" in node:
                    tmp.append(node["sym"])
                    node = tree[0]
            if not ok:
                break
            payload2 = bytes(tmp)
        ip = 0
        op = 0
        src = payload2 if enc == 0 or enc == 1 else payload2
        if enc == 3:
            dst = src[:len(dst)]  # 直接 Huffman：输出即像素索引
        else:
            while ip + 1 < len(src):
                n, v = src[ip], src[ip + 1]
                ip += 2
                if op + n > len(dst):
                    print(f"  块{b}: RLE 溢出 op={op} n={n}")
                    ok = False
                    break
                dst[op:op + n] = bytes([v]) * n
                op += n
        decoded = op
    else:
        print(f"  块{b}: 编码类型 {enc}（本脚本未实现，跳过像素校验）")
        ok = False
        break
    rows = min(block_h, h - b * block_h)
    for r in range(rows):
        y = b * block_h + r
        out[y * w:(y + 1) * w] = dst[r * w:(r + 1) * w]
print(f"块编码统计: {dict(enc_used)}")
if not ok:
    sys.exit(1)

# ---- 渲染 PNG（纯 zlib 手写编码，调色板 RGB，透明品红占位）
import zlib
rows = b""
for y in range(h):
    row = bytearray(b"\x00")  # filter none
    for x in range(w):
        o = out[y * w] * 4
        row += bytes((palette[o + 2], palette[o + 1], palette[o])) if palette[o + 3] else b"\xff\x00\xff"
    rows += bytes(row)

def chunk(tag, payload):
    c = struct.pack(">I", len(payload)) + tag + payload
    return c + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF)

png = (b"\x89PNG\r\n\x1a\n"
       + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
       + chunk(b"IDAT", zlib.compress(rows))
       + chunk(b"IEND", b""))
open("/tmp/clock_frame0.png", "wb").write(png)
print("已输出 /tmp/clock_frame0.png")
print("帧 0 解码完成")
