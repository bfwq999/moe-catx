"""
解析表情包 bin 文件并生成可预览的帧数据。

支持两类容器：
  1. spiffs_assets_gen 生成的 assets.bin（build.py 产物，也是本需求主目标）
     结构： header(12B) = total_files(4) + checksum(4) + data_len(4)
            + mmap_table(每项为 name(对齐到 name_length) + size(4) + offset(4) + w(2) + h(2))
            + merged_data(每个文件前附加 0x5A5A 前缀)
  2. esp_mmap_assets 生成的容器（如 data/emoji/test2.bin，内部直接嵌 GIF/JPEG/EAF/gfx）
     通过特征码扫描提取内部文件作为兜底。

内部文件解码：
  - EAF / AAF（0x89 'EAF'）：表情动画，多帧，支持 RLE / RAW / Huffman(+RLE) / 24bit(RGB565)。
  - gfx 图像（magic 0x19）：RGB565 / RGB565A8 静态图（图标等）。
  - 裸 JPEG / GIF / PNG：直接以 data URI 返回（GIF 在 Web 端可动画）。

所有解码仅依赖标准库（zlib / struct / binascii），无需 Pillow。
"""

import os
import struct
import zlib
import binascii
import base64
import json
import re
from typing import List, Tuple, Optional

# ---------------------------------------------------------------------------
# 容器解析
# ---------------------------------------------------------------------------

_CLEAN_NAME_RE = re.compile(rb'^[A-Za-z0-9_\-\.]+$')


def _is_clean_name(b: bytes) -> bool:
    return bool(_CLEAN_NAME_RE.match(b))


def _parse_spiffs(data: bytes, try_name_lengths=(32, 16, 24, 64, 48, 12)) -> Optional[List[Tuple[str, bytes]]]:
    """解析 spiffs_assets_gen 生成的 assets.bin，返回 (name, blob) 列表。失败返回 None。"""
    if len(data) < 12:
        return None
    total_files = struct.unpack_from('<I', data, 0)[0]
    if total_files == 0 or total_files > 200000:
        return None
    for nl in try_name_lengths:
        table_bytes = total_files * (nl + 12)
        first_off = 12 + table_bytes
        if first_off + 2 > len(data):
            continue
        # 第一个文件数据前应有 0x5A5A 前缀
        if data[first_off:first_off + 2] != b'\x5a\x5a':
            continue
        first_name = data[12:12 + nl].split(b'\x00')[0]
        if not first_name or not _is_clean_name(first_name):
            continue
        files: List[Tuple[str, bytes]] = []
        ok = True
        for i in range(total_files):
            base = 12 + i * (nl + 12)
            nm = data[base:base + nl].split(b'\x00')[0]
            if not nm:
                ok = False
                break
            fsize = struct.unpack_from('<I', data, base + nl)[0]
            foff = struct.unpack_from('<I', data, base + nl + 4)[0]
            abs_off = 12 + table_bytes + foff + 2  # 跳过 0x5A5A 前缀
            if abs_off + fsize > len(data):
                ok = False
                break
            files.append((nm.decode('utf-8', 'replace'), data[abs_off:abs_off + fsize]))
        if ok and files:
            return files
    return None


def _nearest_name(data: bytes, start: int) -> Optional[str]:
    """在 start 之前的 64 字节内寻找最近的文件名字符串（用于 MMAP 等无表容器命名）。"""
    lo = max(0, start - 64)
    seg = data[lo:start]
    for m in re.finditer(rb'[A-Za-z0-9_\-]+\.[A-Za-z0-9]{2,4}', seg):
        return m.group().decode('utf-8', 'replace')
    return None


def _scan_blobs(data: bytes, max_files: int = 300) -> List[Tuple[str, bytes]]:
    """特征码扫描兜底：从容器中提取 EAF / JPEG / PNG / GIF 文件。

    注意：gfx 图像（magic 0x19）不在此扫描，因为 0x19 在二进制数据中极易误命中；
    gfx 图标由 spiffs 路径（具备正确文件表）精确提取并解码。
    EAF 候选会交给 build_preview 实际解码校验，无法解码的会被丢弃。
    """
    files: List[Tuple[str, bytes]] = []
    seen = set()

    # EAF / AAF：文件长度可由头部算出 (16 + stored_len)
    for m in re.finditer(rb'\x89(?:EAF|AAF)', data):
        if len(files) >= max_files:
            break
        start = m.start()
        if start + 16 > len(data):
            continue
        stored_len = struct.unpack_from('<I', data, start + 12)[0]
        size = 16 + stored_len
        if size <= 16 or start + size > len(data) or start in seen:
            continue
        seen.add(start)
        name = _nearest_name(data, start) or f"eaf_{len(files)}"
        files.append((name, data[start:start + size]))

    # JPEG：\xff\xd8\xff ... \xff\xd9
    for m in re.finditer(rb'\xff\xd8\xff', data):
        if len(files) >= max_files:
            break
        start = m.start()
        if start in seen:
            continue
        # 真正的 JPEG 在 SOI(FF D8 FF) 之后紧接另一个 marker(FF XX)
        if start + 3 >= len(data) or data[start + 3] != 0xFF:
            continue
        end = data.find(b'\xff\xd9', start + 4)
        if end < 0:
            continue
        size = end + 2 - start
        if size < 32:
            continue
        seen.add(start)
        name = _nearest_name(data, start) or f"jpeg_{len(files)}"
        files.append((name, data[start:start + size]))

    # PNG：\x89PNG ... IEND
    for m in re.finditer(rb'\x89PNG', data):
        if len(files) >= max_files:
            break
        start = m.start()
        if start in seen:
            continue
        end = data.find(b'IEND', start + 4)
        if end < 0:
            continue
        size = end + 8 - start
        if size < 16:
            continue
        seen.add(start)
        name = _nearest_name(data, start) or f"png_{len(files)}"
        files.append((name, data[start:start + size]))

    # GIF：GIF87a / GIF89a
    for m in re.finditer(rb'GIF8[79]a', data):
        if len(files) >= max_files:
            break
        start = m.start()
        if start in seen:
            continue
        # GIF 以 ASCII "GIF" 结尾（通常 preceded by trailer 0x3B），粗略截断到下一个 GIF 头或文件尾
        nxt = data.find(b'GIF8', start + 6)
        end = nxt if nxt > 0 else len(data)
        size = end - start
        if size < 16:
            continue
        seen.add(start)
        name = _nearest_name(data, start) or f"gif_{len(files)}"
        files.append((name, data[start:start + size]))

    return files


# ---------------------------------------------------------------------------
# EAF 解码
# ---------------------------------------------------------------------------

def _rle_decode(comp: bytes, expected_len: int) -> bytearray:
    out = bytearray(expected_len)
    in_pos = 0
    out_pos = 0
    n = len(comp)
    while in_pos + 1 < n and out_pos < expected_len:
        rc = comp[in_pos]
        rv = comp[in_pos + 1]
        in_pos += 2
        if out_pos + rc > expected_len:
            rc = expected_len - out_pos
        out[out_pos:out_pos + rc] = bytes([rv]) * rc
        out_pos += rc
    return out


def _huffman_decode(payload: bytes) -> bytearray:
    """解码 Huffman 流，返回全部符号字节（bit 按 MSB 顺序消费）。"""
    if len(payload) < 2:
        return bytearray()
    dict_size = (payload[1] << 8) | payload[0]
    if dict_size + 2 > len(payload):
        return bytearray()
    dict_block = payload[2:2 + dict_size]
    encoded = payload[2 + dict_size:]
    padding_bits = dict_block[0]

    # 重建 Huffman 树
    root = {}
    pos = 1
    while pos < dict_size:
        symbol = dict_block[pos]
        code_len = dict_block[pos + 1]
        pos += 2
        nbytes = (code_len + 7) // 8
        code = 0
        for _ in range(nbytes):
            code = (code << 8) | dict_block[pos]
            pos += 1
        node = root
        for bit in range(code_len - 1, -1, -1):
            b = (code >> bit) & 1
            node = node.setdefault(b, {})
        node[2] = symbol  # 叶子标记

    out = bytearray()
    total_bits = len(encoded) * 8 - padding_bits
    node = root
    bits = 0
    for byte in encoded:
        for bitpos in range(7, -1, -1):
            bits += 1
            if bits > total_bits:
                break
            b = (byte >> bitpos) & 1
            node = node.get(b)
            if node is None:
                break
            if 2 in node:
                out.append(node[2])
                node = root
        if bits > total_bits:
            break
    return out


def _decode_block(encoding: int, comp: bytes, expected_len: int) -> bytearray:
    if encoding == 0:       # RLE
        return _rle_decode(comp, expected_len)
    elif encoding == 5:     # RAW
        return bytearray(comp[:expected_len])
    elif encoding == 1:     # HUFFMAN + RLE
        huff = _huffman_decode(comp)
        return _rle_decode(huff, expected_len)
    elif encoding == 3:     # HUFFMAN direct
        huff = _huffman_decode(comp)
        if len(huff) >= expected_len:
            return huff[:expected_len]
        return huff + bytes(expected_len - len(huff))
    else:
        # JPEG / heatshrink 等未支持编码，返回透明占位
        return bytearray(expected_len)


def _decode_eaf_frame(fdata: bytes) -> Optional[Tuple[int, int, bytearray]]:
    if len(fdata) < 18 or fdata[0:2] != b'_S':
        return None
    bit_depth = fdata[9]
    w = struct.unpack_from('<H', fdata, 10)[0]
    h = struct.unpack_from('<H', fdata, 12)[0]
    blocks = struct.unpack_from('<H', fdata, 14)[0]
    block_height = struct.unpack_from('<H', fdata, 16)[0]
    if not (w and h and blocks and block_height):
        return None

    if bit_depth == 24:
        num_colors = 0
        palette = None
    elif bit_depth in (4, 8):
        num_colors = 1 << bit_depth
    else:
        return None

    try:
        block_len = [struct.unpack_from('<I', fdata, 18 + i * 4)[0] for i in range(blocks)]
    except struct.error:
        return None

    data_offset = 18 + blocks * 4 + num_colors * 4
    if num_colors:
        palette = fdata[18 + blocks * 4:18 + blocks * 4 + num_colors * 4]

    offsets = [data_offset]
    for i in range(1, blocks):
        offsets.append(offsets[-1] + block_len[i - 1])

    out = bytearray(w * h * 4)
    for b in range(blocks):
        bd_off = offsets[b]
        if bd_off >= len(fdata):
            continue
        encoding = fdata[bd_off]
        comp = fdata[bd_off + 1:bd_off + block_len[b]]
        valid_h = min((b + 1) * block_height, h) - b * block_height
        if valid_h <= 0:
            continue

        if bit_depth == 24:
            decoded = _decode_block(encoding, comp, w * block_height * 2)
            for j in range(valid_h * w):
                v = decoded[j * 2] | (decoded[j * 2 + 1] << 8)
                r = ((v >> 11) & 0x1f) << 3
                g = ((v >> 5) & 0x3f) << 2
                bl = (v & 0x1f) << 3
                r |= r >> 5
                g |= g >> 6
                bl |= bl >> 5
                row = b * block_height + j // w
                col = j % w
                o = (row * w + col) * 4
                out[o] = r
                out[o + 1] = g
                out[o + 2] = bl
                out[o + 3] = 255
        else:
            decoded = _decode_block(encoding, comp, w * block_height)
            for j in range(valid_h * w):
                idx = decoded[j]
                if idx * 4 + 3 < len(palette):
                    pb = palette[idx * 4]
                    pg = palette[idx * 4 + 1]
                    pr = palette[idx * 4 + 2]
                    pa = palette[idx * 4 + 3]
                else:
                    pb = pg = pr = pa = 0
                row = b * block_height + j // w
                col = j % w
                o = (row * w + col) * 4
                # 调色板存储顺序为 [B, G, R, A]
                out[o] = pr
                out[o + 1] = pg
                out[o + 2] = pb
                out[o + 3] = pa
    return w, h, out


def decode_eaf(data: bytes) -> List[Tuple[int, int, bytearray]]:
    """解码完整 EAF 文件，返回帧列表 [(w, h, rgba), ...]。"""
    if len(data) < 16 or data[0] != 0x89 or data[1:4] not in (b'EAF', b'AAF'):
        raise ValueError('not an EAF/AAF file')
    total_frames = struct.unpack_from('<i', data, 4)[0]
    if total_frames <= 0 or total_frames > 100000:
        raise ValueError('invalid frame count')
    base = 16
    table = []
    for i in range(total_frames):
        fs = struct.unpack_from('<I', data, base + i * 8)[0]
        fo = struct.unpack_from('<I', data, base + i * 8 + 4)[0]
        table.append((fs, fo))

    frames = []
    for fs, fo in table:
        fstart = base + total_frames * 8 + fo
        if fstart + 2 > len(data):
            continue
        fdata = data[fstart + 2:fstart + fs]
        fr = _decode_eaf_frame(fdata)
        if fr:
            frames.append(fr)
    return frames


# ---------------------------------------------------------------------------
# gfx 图像解码（RGB565 / RGB565A8）
# ---------------------------------------------------------------------------

def decode_gfx(data: bytes) -> Optional[Tuple[int, int, bytearray]]:
    if len(data) < 12 or data[0] != 0x19:
        return None
    cf = data[1]
    if cf not in (0x04, 0x0A):
        return None
    w = struct.unpack_from('<H', data, 4)[0]
    h = struct.unpack_from('<H', data, 6)[0]
    if not (w and h):
        return None
    pix = w * h * 2 if cf == 0x04 else w * h * 3
    if 12 + pix > len(data):
        return None
    body = data[12:12 + pix]
    out = bytearray(w * h * 4)

    if cf == 0x04:
        for i in range(w * h):
            v = body[i * 2] | (body[i * 2 + 1] << 8)
            r = ((v >> 11) & 0x1f) << 3
            g = ((v >> 5) & 0x3f) << 2
            b = (v & 0x1f) << 3
            r |= r >> 5
            g |= g >> 6
            b |= b >> 5
            o = i * 4
            out[o] = r
            out[o + 1] = g
            out[o + 2] = b
            out[o + 3] = 255
    else:
        # LVGL TRUE_COLOR_ALPHA (RGB565A8)：逐像素交错存储，
        # 每个像素 = 2 字节 RGB565 + 1 字节 alpha（非整块 RGB + 整块 alpha）。
        for i in range(w * h):
            v = body[i * 3] | (body[i * 3 + 1] << 8)
            a = body[i * 3 + 2]
            r = ((v >> 11) & 0x1f) << 3
            g = ((v >> 5) & 0x3f) << 2
            b = (v & 0x1f) << 3
            r |= r >> 5
            g |= g >> 6
            b |= b >> 5
            o = i * 4
            out[o] = r
            out[o + 1] = g
            out[o + 2] = b
            out[o + 3] = a
    return w, h, out


# ---------------------------------------------------------------------------
# PNG 编码 + 缩放
# ---------------------------------------------------------------------------

def _write_png(w: int, h: int, rgba: bytes) -> bytes:
    def chunk(typ: bytes, cdata: bytes) -> bytes:
        return (struct.pack('>I', len(cdata)) + typ + cdata +
                struct.pack('>I', binascii.crc32(typ + cdata) & 0xffffffff))

    sig = b'\x89PNG\r\n\x1a\n'
    ihdr = struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)
    raw = bytearray()
    stride = w * 4
    for y in range(h):
        raw.append(0)  # filter: none
        raw.extend(rgba[y * stride:(y + 1) * stride])
    idat = zlib.compress(bytes(raw), 9)
    return sig + chunk(b'IHDR', ihdr) + chunk(b'IDAT', idat) + chunk(b'IEND', b'')


def _downscale(w: int, h: int, rgba: bytearray, max_size: int):
    if max(w, h) <= max_size:
        return w, h, rgba
    scale = max_size / max(w, h)
    nw = max(1, int(round(w * scale)))
    nh = max(1, int(round(h * scale)))
    out = bytearray(nw * nh * 4)
    for y in range(nh):
        sy0 = int(y * h / nh)
        sy1 = max(sy0 + 1, int((y + 1) * h / nh))
        for x in range(nw):
            sx0 = int(x * w / nw)
            sx1 = max(sx0 + 1, int((x + 1) * w / nw))
            r = g = b = a = cnt = 0
            for sy in range(sy0, sy1):
                for sx in range(sx0, sx1):
                    p = (sy * w + sx) * 4
                    r += rgba[p]
                    g += rgba[p + 1]
                    b += rgba[p + 2]
                    a += rgba[p + 3]
                    cnt += 1
            o = (y * nw + x) * 4
            out[o] = r // cnt
            out[o + 1] = g // cnt
            out[o + 2] = b // cnt
            out[o + 3] = a // cnt
    return nw, nh, out


def _rgba_to_data_uri(w: int, h: int, rgba: bytearray, max_size: int) -> str:
    nw, nh, nrgba = _downscale(w, h, rgba, max_size)
    png = _write_png(nw, nh, bytes(nrgba))
    return 'data:image/png;base64,' + base64.b64encode(png).decode('ascii')


# ---------------------------------------------------------------------------
# 顶层预览构建
# ---------------------------------------------------------------------------

def _safe_file_name(name: str) -> str:
    """将容器内的文件名清洗为安全的磁盘文件名，避免路径穿越与非法字符。"""
    base = os.path.basename(name)
    if not base or base in ('.', '..'):
        return 'unnamed'
    return re.sub(r'[^A-Za-z0-9_.\-]', '_', base)


def extract_archive(data: bytes) -> Tuple[List[Tuple[str, bytes]], str]:
    """解析表情包 bin 容器，返回 (内部文件列表, 容器格式)。"""
    files = _parse_spiffs(data)
    container_format = 'spiffs'
    if files is None:
        files = _scan_blobs(data)
        container_format = 'mmap' if data[:4] == b'MMAP' else 'scan'
    return files, container_format


def build_preview_from_files(files: List[Tuple[str, bytes]], container_format: str = 'unknown',
                             max_size: int = 110, max_frames: int = 48) -> dict:
    """从已提取的内部文件列表构建预览结构（核心逻辑，bin 与目录共用）。"""
    errors: List[str] = []
    index_meta: dict = {}
    raw_json = None

    # 先解析 index.json 元信息
    for name, blob in files:
        if name.lower().endswith('.json'):
            try:
                raw_json = json.loads(blob.decode('utf-8', 'replace'))
            except Exception:
                pass

    if isinstance(raw_json, dict) and 'emoji_collection' in raw_json:
        for e in raw_json['emoji_collection']:
            fname = e.get('file')
            if not fname:
                continue
            meta = {}
            if isinstance(e.get('eaf'), dict):
                meta['fps'] = int(e['eaf'].get('fps', 10))
                meta['loop'] = bool(e['eaf'].get('loop', True))
            index_meta[fname] = meta

    emotes: List[dict] = []
    for name, blob in files:
        if name.lower().endswith('.json'):
            continue
        ext = name.rsplit('.', 1)[-1].lower() if '.' in name else ''
        kind = None
        frames = None
        src = None
        mime = None

        try:
            if blob[:4] in (b'\x89EAF', b'\x89AAF') or ext == 'eaf':
                fr = decode_eaf(blob)
                if fr:
                    kind = 'eaf'
                    frames = fr[:max_frames]
            elif blob[0:1] == b'\x19' and blob[1] in (0x04, 0x0A):
                img = decode_gfx(blob)
                if img:
                    kind = 'image'
                    frames = [img]
            elif blob[:3] == b'\xff\xd8\xff':
                kind = 'raw'
                mime = 'image/jpeg'
                src = 'data:image/jpeg;base64,' + base64.b64encode(blob).decode('ascii')
            elif blob[:4] == b'GIF8':
                kind = 'raw'
                mime = 'image/gif'
                src = 'data:image/gif;base64,' + base64.b64encode(blob).decode('ascii')
            elif blob[:8] == b'\x89PNG':
                kind = 'raw'
                mime = 'image/png'
                src = 'data:image/png;base64,' + base64.b64encode(blob).decode('ascii')
        except Exception as ex:  # 单个文件解码失败不应中断整体预览
            errors.append(f"{name}: {ex}")
            continue

        if frames:
            png_frames = [_rgba_to_data_uri(w, h, rgba, max_size) for (w, h, rgba) in frames]
            meta = index_meta.get(name, {})
            emotes.append({
                'name': name,
                'kind': kind,
                'fps': meta.get('fps', 10),
                'loop': meta.get('loop', True),
                'width': frames[0][0],
                'height': frames[0][1],
                'frames': png_frames,
            })
        elif src:
            emotes.append({
                'name': name,
                'kind': 'raw',
                'mime': mime,
                'src': src,
            })

    return {
        'success': True,
        'container_format': container_format,
        'count': len(emotes),
        'emotes': emotes,
        'errors': errors,
    }


def build_preview(data: bytes, max_size: int = 110, max_frames: int = 48) -> dict:
    """解析表情包 bin，返回可序列化给前端的预览结构。"""
    files, container_format = extract_archive(data)
    return build_preview_from_files(files, container_format, max_size, max_frames)


def build_preview_from_dir(dir_path: str, max_size: int = 110, max_frames: int = 48) -> dict:
    """从已解压到磁盘的目录（含内部文件）构建预览结构。

    用于表情 bin 首次读取解压到子目录后，后续直接读取该目录，
    避免每次重新解析/解压 bin 容器。
    """
    if not os.path.isdir(dir_path):
        return {
            'success': False,
            'message': f'目录不存在: {dir_path}',
            'container_format': 'dir',
            'count': 0,
            'emotes': [],
            'errors': [],
        }
    files: List[Tuple[str, bytes]] = []
    for fname in sorted(os.listdir(dir_path)):
        if fname.startswith('.'):
            continue
        fpath = os.path.join(dir_path, fname)
        if not os.path.isfile(fpath):
            continue
        with open(fpath, 'rb') as f:
            files.append((fname, f.read()))
    return build_preview_from_files(files, 'extracted', max_size, max_frames)
