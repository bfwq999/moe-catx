"""零第三方依赖的 PNG 解码（→ RGBA8888），供打包脚本使用（REQ-21.3 / T20-2）。

环境里没有 Pillow，也避免为此引入新依赖，故自带一个只覆盖「本工具实际会遇到的形态」的最小解码器：

- 位深 8；颜色类型 2（RGB）与 6（RGBA）；非隔行（Adam7 不支持）。
- 其它形态（调色板 / 灰度 / 16bit / 隔行）一律抛错并由调用方转成明确的打包失败原因，
  不做猜测转换（REQ-21.4：不可解码的输入必须明确报错，不允许静默产出坏素材）。

公开 API：
    decode_rgba(path) -> PngImage(w, h, rgba_bytes)
    read_header(path) -> dict(size, bit_depth, color_type, interlace)
"""

import os
import struct
import zlib

_PNG_SIG = b'\x89PNG\r\n\x1a\n'

# 颜色类型 → 每像素字节数（位深固定 8）
_BPP = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}


class PngError(Exception):
    """PNG 无法解码。异常信息即为打包失败原因。"""


class PngImage:
    __slots__ = ('w', 'h', 'data')

    def __init__(self, w, h, data):
        self.w = w
        self.h = h
        self.data = data  # bytes，长度 w*h*4，行优先 RGBA

    @property
    def byte_size(self):
        return self.w * self.h * 4


def _chunks(raw):
    """按 PNG chunk 结构逐个产出 (type, data)；同时校验 CRC 与结尾。"""
    if raw[:8] != _PNG_SIG:
        raise PngError('不是 PNG 文件（签名不匹配）')
    pos = 8
    n = len(raw)
    seen_iend = False
    while pos + 8 <= n:
        (length,) = struct.unpack('>I', raw[pos:pos + 4])
        ctype = raw[pos + 4:pos + 8]
        body = raw[pos + 8:pos + 8 + length]
        if len(body) != length:
            raise PngError('PNG 数据被截断（chunk %r 长度不足）' % ctype)
        crc_stored, = struct.unpack('>I', raw[pos + 8 + length:pos + 12 + length])
        crc_calc = zlib.crc32(ctype + body) & 0xFFFFFFFF
        if crc_stored != crc_calc:
            raise PngError('PNG chunk %r 校验失败' % ctype)
        yield ctype, body
        pos += 12 + length
        if ctype == b'IEND':
            seen_iend = True
            break
    if not seen_iend:
        raise PngError('PNG 缺少 IEND（文件不完整）')


def read_header(path):
    """只读 IHDR，用于「格式是否被支持」的预检。"""
    raw = open(path, 'rb').read(33)
    if raw[:8] != _PNG_SIG:
        raise PngError('不是 PNG 文件（签名不匹配）')
    if len(raw) < 33:
        raise PngError('PNG 头部不完整')
    w, h, bit_depth, color_type, _comp, _filt, interlace = struct.unpack('>IIBBBBB', raw[16:29])
    return {'w': w, 'h': h, 'bit_depth': bit_depth, 'color_type': color_type, 'interlace': interlace}


def _unfilter(raw, w, h, bpp):
    """逐行反过滤（filter type 0..4），返回去除 filter 字节后的像素数据。

    注意：bytearray 的切片是副本而不是视图，必须按行首偏移直接索引写回 out，
    否则 filter 0 的行会被静默丢弃（曾导致整张图解码成全 0）。
    """
    stride = w * bpp
    out = bytearray(stride * h)
    pos = 0
    for y in range(h):
        ft = raw[pos]
        pos += 1
        line = raw[pos:pos + stride]
        if len(line) != stride:
            raise PngError('解码后数据不足（第 %d 行）' % y)
        pos += stride
        r0 = y * stride                              # 本行在 out 中的起始下标
        p0 = (y - 1) * stride if y else -1           # 上一行起始下标，-1 = 无
        if ft == 0:                                  # None
            out[r0:r0 + stride] = line
        elif ft == 1:                                # Sub
            for i in range(stride):
                left = out[r0 + i - bpp] if i >= bpp else 0
                out[r0 + i] = (line[i] + left) & 0xFF
        elif ft == 2:                                # Up
            for i in range(stride):
                up = out[p0 + i] if p0 >= 0 else 0
                out[r0 + i] = (line[i] + up) & 0xFF
        elif ft == 3:                                # Average
            for i in range(stride):
                left = out[r0 + i - bpp] if i >= bpp else 0
                up = out[p0 + i] if p0 >= 0 else 0
                out[r0 + i] = (line[i] + ((left + up) >> 1)) & 0xFF
        elif ft == 4:                                # Paeth
            for i in range(stride):
                a = out[r0 + i - bpp] if i >= bpp else 0
                b = out[p0 + i] if p0 >= 0 else 0
                c = out[p0 + i - bpp] if (p0 >= 0 and i >= bpp) else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                out[r0 + i] = (line[i] + pr) & 0xFF
        else:
            raise PngError('未知的 PNG 行过滤器 %d' % ft)
    if pos != len(raw):
        # 允许多余字节（部分编码器会有 padding），但不允许多出完整一行
        if len(raw) - pos >= stride + 1:
            raise PngError('解码后仍有剩余数据')
    return bytes(out)


def decode_rgba(path):
    """把 PNG 解码为 RGBA8888（位深 8、颜色类型 2/6、非隔行）。"""
    if not os.path.isfile(path):
        raise PngError('文件不存在')
    raw = open(path, 'rb').read()

    ihdr = None
    idat = []
    for ctype, body in _chunks(raw):
        if ctype == b'IHDR':
            if isinstance(ihdr, dict):
                raise PngError('出现多个 IHDR')
            ihdr = body
        elif ctype == b'IDAT':
            idat.append(body)
        elif ctype == b'IEND':
            break
    if not ihdr or not idat:
        raise PngError('缺少 IHDR 或 IDAT')

    w, h, bit_depth, color_type, _comp, _filt, interlace = struct.unpack('>IIBBBBB', ihdr[:13])
    if bit_depth != 8:
        raise PngError('位深 %d 不被支持（仅支持 8）' % bit_depth)
    if interlace != 0:
        raise PngError('隔行 PNG 不被支持（interlace=%d）' % interlace)
    if color_type not in (2, 6):
        raise PngError('颜色类型 %d 不被支持（仅支持 2=RGB / 6=RGBA）' % color_type)
    if w == 0 or h == 0:
        raise PngError('图像尺寸非法 %dx%d' % (w, h))

    try:
        raw_pix = zlib.decompress(b''.join(idat))
    except zlib.error as e:
        raise PngError('IDAT 解压失败：%s' % e)

    bpp = _BPP[color_type]
    expected = h * (w * bpp + 1)
    if len(raw_pix) < expected:
        raise PngError('解压后数据长度不足（期望 %d，实际 %d）' % (expected, len(raw_pix)))
    raw_pix = raw_pix[:expected]

    pix = _unfilter(raw_pix, w, h, bpp)

    if color_type == 6:
        return PngImage(w, h, pix)  # 已是 RGBA

    # RGB → RGBA（alpha 置 255）
    out = bytearray(w * h * 4)
    s = 0
    d = 0
    for _ in range(w * h):
        out[d] = pix[s]
        out[d + 1] = pix[s + 1]
        out[d + 2] = pix[s + 2]
        out[d + 3] = 255
        s += 3
        d += 4
    return PngImage(w, h, bytes(out))
