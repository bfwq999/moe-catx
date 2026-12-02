"""数字人主题资源打包器：主题的「图片部件 + 主题描述」→ 单文件资源包（REQ-21 / T20-3, T20-4）。

与旧的 pack_theme.py 的关键区别：**不再有中间产物**。旧链路要先由美术 dataclass 抽出
9 个二进制精灵、再把这些精灵二次打包成容器；本脚本直接读主题源（theme.json + PNG），
把 PNG 解成设备可直接合成的 RGBA8888，与主题描述原文一起写进**一个**文件。

产物布局（小端，见 specs/digital-human design §18.3 / data-model §2 XZRG v3）：

    [HDR 64B][theme.json 原文][entries N*32B][name pool]
    [blob: 每素材独立 zlib 流（紧凑 3B/px = RGB565 小端 2B + A8 1B）]

用法：
  python3 pack_rig.py [--theme paopao] [--out <path>]           # 打包（内含自校验）
  python3 pack_rig.py --verify <file.bin>                       # 仅反向校验已有包

退出码：0 成功；非 0 失败（缺素材 / 有未引用素材 / 结构非法 / 校验不通过 ……）。
"""

import argparse
import json
import os
import struct
import sys
import zlib

import pngio

HERE = os.path.dirname(os.path.abspath(__file__))
THEMES = os.path.join(HERE, 'themes')
# 标准表情跨仓唯一真源文件（服务端与工具链共读同一份，本脚本不留私有副本）
STANDARD_EMOTIONS = os.path.join(HERE, 'data', 'standard_emotions.json')

MAGIC = b'XZRG'
VERSION = 3
HEADER_SIZE = 64
ENTRY_SIZE = 32
ALIGN = 4
FLAG_HAS_CRC = 1 << 0
FORMAT_RGBA8888 = 0
FORMAT_RGB565A8 = 1   # XZRG v3：RGB565(小端 2B) + A8(1B) 紧凑 3B/px，zlib 压缩


def quantize_rgba_to_565a8(rgba, w, h):
    """RGBA8888 → RGB565(小端 2B) + A8(1B) 紧凑 3B/px（与 rig_pack.c inflate_to_rgba8888 逆运算一致）。"""
    out = bytearray()
    n = w * h
    for i in range(n):
        r = rgba[4 * i]; g = rgba[4 * i + 1]; b = rgba[4 * i + 2]; a = rgba[4 * i + 3]
        r5 = r >> 3; g6 = g >> 2; b5 = b >> 3
        c565 = (b5 << 11) | (g6 << 5) | r5
        out += bytes((c565 & 0xFF, (c565 >> 8) & 0xFF, a))
    return bytes(out)

THEME_VERSION = 3
THEME_ENGINE = 'rig/v3'
_REQUIRED_TOP = ('meta', 'parameters', 'parts', 'bindings', 'expressions')


# ─────────────────────────── 主题描述结构校验 ───────────────────────────
def frame_image(f):
    return f if isinstance(f, str) else f['image']


def referenced_images(t):
    """主题引用的全部图片路径（保序去重）。口径须与引擎侧一致。"""
    out = []
    for p in t.get('parts', []):
        if p.get('image'):
            out.append(p['image'])
        for f in (p.get('frames') or {}).values():
            out.append(frame_image(f))
    seen = set()
    res = []
    for x in out:
        if x not in seen:
            seen.add(x)
            res.append(x)
    return res


def part_type(p):
    return p.get('type') or ('mask' if p.get('shapes') else 'frames' if p.get('frames')
                             else 'image' if p.get('image') else 'group')


def _binding_parts(b):
    return b.get('parts') or ([b['part']] if b.get('part') else [])


def _standard_emotion_keys():
    """读标准表情真源文件的 emotions 键集合。返回 (键集合, None) 或 (None, 错误串)。"""
    if not os.path.isfile(STANDARD_EMOTIONS):
        return None, '标准表情真源文件缺失：%s' % STANDARD_EMOTIONS
    try:
        data = json.load(open(STANDARD_EMOTIONS, encoding='utf-8'))
        emotions = data['emotions']
        if not isinstance(emotions, dict) or not emotions:
            raise ValueError('emotions 必须是非空对象')
        return set(emotions), None
    except Exception as e:
        return None, '标准表情真源文件损坏：%s（%s）' % (STANDARD_EMOTIONS, e)


def check_cards(t):
    """表情卡（theme.json 顶层 cards[]）结构校验。返回错误列表（空 = 合法）。

    卡与形象多对一：多卡可指向同一形象 expr。逐卡校验：
      ① symbol 非空且主题内唯一；② name 非空；③ desc 非空；
      ④ expr 须在 expressions 的键集合内；⑤ standard 可缺省，标注时须在
    标准表情真源（data/standard_emotions.json）的 emotions 键集合内。
    无 cards 键或为空 → 放行。
    """
    errs = []
    cards = t.get('cards')
    if not cards:
        return errs
    if not isinstance(cards, list):
        return ['cards 必须是数组']
    exprs = t.get('expressions') or {}
    symbols = {}
    std_keys = None
    std_err = None
    if any(isinstance(c, dict) and c.get('standard') is not None for c in cards):
        std_keys, std_err = _standard_emotion_keys()
    for i, c in enumerate(cards):
        tag = '卡 #%d' % i
        if not isinstance(c, dict):
            errs.append('%s：不是 JSON 对象' % tag)
            continue
        sym = c.get('symbol')
        if not isinstance(sym, str) or not sym:
            errs.append('%s：symbol 缺失或为空' % tag)
        elif sym in symbols:
            errs.append('%s：symbol %s 重复（卡 #%d 已使用）' % (tag, sym, symbols[sym]))
        else:
            symbols[sym] = i
        if not isinstance(c.get('name'), str) or not c.get('name'):
            errs.append('%s：name 缺失或为空' % tag)
        if not isinstance(c.get('desc'), str) or not c.get('desc'):
            errs.append('%s：desc 缺失或为空' % tag)
        expr = c.get('expr')
        if expr not in exprs:
            errs.append('%s：expr 指向的形象 %s 不存在' % (tag, expr))
        std = c.get('standard')
        if std is not None:
            if std_err:
                errs.append('%s：%s' % (tag, std_err))
            elif std not in std_keys:
                errs.append('%s：standard %s 不在标准表情清单内' % (tag, std))
    return errs


def check_theme(t):
    """主题描述合法性校验。返回错误列表（空 = 合法）。"""
    errs = []
    if not isinstance(t, dict):
        return ['主题描述不是 JSON 对象']
    m = t.get('meta') or {}
    if m.get('version') != THEME_VERSION:
        errs.append('meta.version = %r，要求 %d' % (m.get('version'), THEME_VERSION))
    if m.get('engine') != THEME_ENGINE:
        errs.append('meta.engine = %r，要求 %r' % (m.get('engine'), THEME_ENGINE))
    ls = m.get('logic_size')
    if not (isinstance(ls, list) and len(ls) == 2 and all(isinstance(v, int) and v > 0 for v in ls)):
        errs.append('meta.logic_size 必须是 [宽, 高] 正整数')
    for k in _REQUIRED_TOP:
        if k not in t:
            errs.append('缺少顶层字段 %s' % k)
    if errs:
        return errs

    params = {}
    for p in t['parameters']:
        name = p.get('name')
        if name in params:
            errs.append('参数重名：%s' % name)
        if not (p.get('min', 0) <= p.get('neutral', 0) <= p.get('max', 0)):
            errs.append('参数 %s 的 neutral 不在 [min, max] 内' % name)
        params[name] = p

    all_params = set(params)
    for d in t.get('derived') or []:
        for o in d.get('of') or []:
            n = o if isinstance(o, str) else o.get('param')
            if n not in all_params:
                errs.append('派生参数 %s 引用了不存在的参数 %s' % (d.get('name'), n))
        if d.get('name') in all_params:
            errs.append('派生参数重名：%s' % d.get('name'))
        all_params.add(d.get('name'))

    parts = {}
    for p in t['parts']:
        if p.get('id') in parts:
            errs.append('部件重名：%s' % p.get('id'))
        parts[p.get('id')] = p
    for p in t['parts']:
        pid = p.get('id')
        if p.get('parent') and p['parent'] not in parts:
            errs.append('部件 %s 的 parent %s 不存在' % (pid, p.get('parent')))
        ty = part_type(p)
        if ty == 'image' and not p.get('place'):
            errs.append('部件 %s 缺少 place' % pid)
        if ty == 'frames':
            for k, f in (p.get('frames') or {}).items():
                if isinstance(f, str):
                    if not p.get('place'):
                        errs.append('部件 %s 的帧 %s 缺少 place' % (pid, k))
                elif not f.get('place'):
                    errs.append('部件 %s 的帧 %s 缺少 place' % (pid, k))
        if ty == 'mask':
            cols = p.get('columns') or {}
            shapes = p.get('shapes') or {}
            if not all(k in cols for k in ('x0', 'step', 'n')):
                errs.append('遮罩 %s 需要 columns{x0,step,n}' % pid)
            elif not shapes or p.get('base') not in shapes:
                errs.append('遮罩 %s 需要 shapes 与存在的 base' % pid)
            else:
                n = cols['n']
                for k, s in shapes.items():
                    if len(s.get('top', [])) != n or len(s.get('bot', [])) != n:
                        errs.append('遮罩 %s 的形状 %s 列数不是 %s' % (pid, k, n))
        if p.get('clip') and part_type(parts.get(p['clip']) or {}) != 'mask':
            errs.append('部件 %s 的 clip %s 不是遮罩部件' % (pid, p.get('clip')))
        if p.get('follow') and part_type(parts.get(p['follow'].get('mask')) or {}) != 'mask':
            errs.append('部件 %s 跟随的遮罩不存在' % pid)
        # 父链不得成环
        seen = set()
        q = p
        while q and q.get('parent'):
            if q.get('id') in seen:
                errs.append('部件 %s 的父链成环' % pid)
                break
            seen.add(q.get('id'))
            q = parts.get(q['parent'])

    def locked_root(pid):
        q = parts.get(pid)
        while q:
            if q.get('locked'):
                return q.get('id')
            q = parts.get(q.get('parent')) if q.get('parent') else None
        return None

    for i, b in enumerate(t['bindings']):
        tag = '绑定 #%d（%s → %s）' % (i, b.get('param'), b.get('prop'))
        if b.get('param') not in all_params:
            errs.append('%s：参数不存在' % tag)
        ps = _binding_parts(b)
        if not ps:
            errs.append('%s：没有指定部件' % tag)
        for pid in ps:
            p = parts.get(pid)
            if p is None:
                errs.append('%s：部件 %s 不存在' % (tag, pid))
                continue
            lk = locked_root(pid)
            if lk and b.get('prop') not in ('alpha', 'frame'):
                errs.append('%s：部件 %s 属于锁定部件 %s，不允许移动' % (tag, pid, lk))
            if b.get('prop') == 'shape':
                key = b.get('key')
                if part_type(p) != 'mask' or key not in (p.get('shapes') or {}):
                    errs.append('%s：形状 %s 不在遮罩 %s 里' % (tag, key, pid))
            if b.get('prop') == 'frame':
                if part_type(p) != 'frames':
                    errs.append('%s：部件 %s 没有 frames' % (tag, pid))
                else:
                    frames = p.get('frames') or {}
                    for v in list(b.get('map') or []) + [c[1] for c in (b.get('curve') or [])]:
                        if isinstance(v, str) and v not in frames:
                            errs.append('%s：帧 %s 不在部件 %s 里' % (tag, v, pid))
        if b.get('prop') != 'frame' and not b.get('curve') and b.get('scale') is None:
            errs.append('%s：需要 curve 或 scale' % tag)

    for name, e in (t['expressions'] or {}).items():
        for lv, l in (e.get('levels') or {}).items():
            for pn, v in (l.get('params') or {}).items():
                p = params.get(pn)
                if p is None:
                    errs.append('表情 %s/%s：参数 %s 不存在' % (name, lv, pn))
                elif not (p['min'] <= v <= p['max']):
                    errs.append('表情 %s/%s：%s=%s 超出 [%s, %s]'
                                % (name, lv, pn, v, p['min'], p['max']))
        for mo in e.get('motions') or []:
            if mo not in (t.get('motions') or {}):
                errs.append('表情 %s：动作 %s 不存在' % (name, mo))
    for name, mo in (t.get('motions') or {}).items():
        for pn in (mo.get('keys') or {}):
            if pn not in params:
                errs.append('动作 %s：参数 %s 不存在' % (name, pn))
    for b in t.get('behaviors') or []:
        if b.get('param') not in params:
            errs.append('驱动器 %s：参数 %s 不存在' % (b.get('id'), b.get('param')))
    for c, d in (t.get('commands') or {}).items():
        if d.get('expression') and d['expression'] not in t['expressions']:
            errs.append('指令 %s：表情 %s 不存在' % (c, d.get('expression')))
        if d.get('behavior') and not any(x.get('id') == d['behavior'] for x in (t.get('behaviors') or [])):
            errs.append('指令 %s：驱动器 %s 不存在' % (c, d.get('behavior')))
        if d.get('motion') and d['motion'] not in (t.get('motions') or {}):
            errs.append('指令 %s：动作 %s 不存在' % (c, d.get('motion')))
    # 表情卡（cards，T38-1 / AC-105）：结构非法即整包非法
    errs.extend(check_cards(t))
    return errs


# ─────────────────────────── 打包 ───────────────────────────
def pad4(n):
    return (n + ALIGN - 1) // ALIGN * ALIGN


def json_size_of(raw):
    """取包内 JSON 段长度（打印用）。"""
    if len(raw) < HEADER_SIZE or raw[:4] != MAGIC:
        return 0
    return struct.unpack('<I', raw[20:24])[0]


def _collect_pngs(theme_dir):
    """主题源目录里实际的 PNG 集合（相对路径，POSIX 风格）。"""
    found = []
    for root, _dirs, files in os.walk(theme_dir):
        for f in files:
            if f.lower().endswith('.png'):
                rel = os.path.relpath(os.path.join(root, f), theme_dir).replace(os.sep, '/')
                found.append(rel)
    return sorted(found)


def build(theme_dir):
    """读取主题源并生成包字节。（含自校验，错误抛出 PackError）"""
    manifest_path = os.path.join(theme_dir, 'theme.json')
    if not os.path.isfile(manifest_path):
        raise RuntimeError('主题源缺少 theme.json：%s' % manifest_path)
    try:
        theme = json.load(open(manifest_path, encoding='utf-8'))
    except Exception as e:
        raise RuntimeError('theme.json 解析失败：%s' % e)

    errs = check_theme(theme)
    if errs:
        raise RuntimeError('主题描述非法：\n  - %s' % '\n  - '.join(errs))

    refs = referenced_images(theme)
    on_disk = set(_collect_pngs(theme_dir))
    missing = [r for r in refs if r not in on_disk]
    if missing:
        raise RuntimeError('引用的素材缺失 %d 个，例如 %s' % (len(missing), missing[:3]))
    unused = sorted(on_disk - set(refs))
    if unused:
        raise RuntimeError('存在未被主题引用的素材 %d 个，例如 %s（请移出主题目录）'
                           % (len(unused), unused[:3]))

    # 解码全部素材
    images = []
    for r in refs:
        try:
            im = pngio.decode_rgba(os.path.join(theme_dir, r))
        except pngio.PngError as e:
            raise RuntimeError('素材解码失败 %s：%s' % (r, e))
        images.append((r, im))

    # JSON 段保持「主题描述原文」：直接取源文件字节，不做 json.dumps 重排
    # （重排会让设备端与预览读到的字节与源文件不同，违背"原文"契约）。
    json_bytes = open(manifest_path, 'rb').read()
    json_off = HEADER_SIZE
    entry_off = pad4(json_off + len(json_bytes))

    name_blobs = []
    pool = bytearray()
    for r, _im in images:
        nb = r.encode('utf-8')
        name_blobs.append((nb, len(pool)))
        pool += nb

    pool_off = pad4(entry_off + ENTRY_SIZE * len(images))
    blob_off = pad4(pool_off + len(pool))

    blob = bytearray()
    entries = []
    for (nb, nb_off), (r, im) in zip(name_blobs, images):
        compact = quantize_rgba_to_565a8(im.data, im.w, im.h)
        comp = zlib.compress(compact, 9)   # 每素材独立 zlib 流（level 9）
        data_off = len(blob)
        blob += comp
        # 维持 4B 对齐（与 v2 像素段一致；填充不计入 dsize，设备端按 dsize 读取不受填充影响）
        while len(blob) % ALIGN:
            blob.append(0)
        entries.append((nb, nb_off, data_off, im.w, im.h, len(comp)))

    # 组合（各段之间的 4B 对齐填充不计入 CRC）
    entry_bytes = b''.join(
        struct.pack('<IIIIHHB11x', nb_off, len(nb), data_off, size, w, h, FORMAT_RGB565A8)
        for nb, nb_off, data_off, w, h, size in entries)
    pool_bytes = bytes(pool)
    blob_bytes = bytes(blob)

    body_json = bytes(json_bytes)
    out = bytearray(b'\x00' * HEADER_SIZE)
    out += body_json
    out += b'\x00' * (entry_off - (json_off + len(body_json)))
    out += entry_bytes
    out += b'\x00' * (pool_off - (entry_off + len(entry_bytes)))
    out += pool_bytes
    out += b'\x00' * (blob_off - (pool_off + len(pool_bytes)))
    out += blob_bytes

    crc = zlib.crc32(body_json + entry_bytes + pool_bytes + blob_bytes) & 0xFFFFFFFF
    header = MAGIC + struct.pack('<15I', VERSION, FLAG_HAS_CRC, crc,
                                 json_off, len(body_json),
                                 entry_off, len(entries),
                                 pool_off, len(pool),
                                 blob_off, len(blob),
                                 0, 0, 0, 0)
    assert len(header) == HEADER_SIZE, len(header)
    out[:HEADER_SIZE] = header
    return bytes(out)


# ─────────────────────────── 反向校验 ───────────────────────────
def verify_bytes(raw, require_images_match=True):
    """模拟设备端加载前校验。返回错误列表（空 = 通过）。"""
    errs = []
    if len(raw) < HEADER_SIZE:
        return ['文件长度不足一个包头']
    if raw[:4] != MAGIC:
        return ['magic 不匹配（应为 %r）' % MAGIC]
    version, flags, crc, json_off, json_size, entry_off, entry_count, pool_off, pool_size, \
        blob_off, blob_size, _r0, _r1, _r2, _r3 = struct.unpack('<15I', raw[4:HEADER_SIZE])
    if version != VERSION:
        errs.append('version=%d 不支持（要求 %d）' % (version, VERSION))

    def span(off, size, what):
        if off < HEADER_SIZE or off + size > len(raw):
            errs.append('%s 越界 [%d,%d) 文件长度 %d' % (what, off, off + size, len(raw)))
            return b''
        return raw[off:off + size]

    body_for_crc = bytes(raw[max(0, min(json_off, len(raw))):]) if False else b''
    jb = span(json_off, json_size, 'JSON 段')
    eb = span(entry_off, ENTRY_SIZE * entry_count, '文件表') if entry_count else b''
    pb = span(pool_off, pool_size, '文件名池')
    bb = span(blob_off, blob_size, '像素区')
    if errs:
        return errs

    if flags & FLAG_HAS_CRC:
        calc = zlib.crc32(bytes(jb) + bytes(eb) + bytes(pb) + bytes(bb)) & 0xFFFFFFFF
        if calc != crc:
            errs.append('CRC 不匹配（包内 %08X，实算 %08X）' % (crc, calc))

    try:
        theme = json.loads(jb.decode('utf-8'))
    except Exception as e:
        errs.append('JSON 段解析失败：%s' % e)
        return errs

    errs.extend(check_theme(theme))

    # 逐条目校验
    names = []
    spans = []
    for i in range(entry_count):
        off = i * ENTRY_SIZE
        nb_off, nb_len, data_off, size, w, h, fmt = struct.unpack('<IIIIHHB',
                                                                  eb[off:off + 21])
        if nb_off + nb_len > len(pb):
            errs.append('第 %d 个条目的文件名越界' % i)
            continue
        name = pb[nb_off:nb_off + nb_len].decode('utf-8', 'replace')
        names.append(name)
        if fmt != FORMAT_RGB565A8:
            errs.append('条目 %s 的像素格式 %d 不支持（要求 %d）' % (name, fmt, FORMAT_RGB565A8))
        if size > w * h * 4:
            errs.append('条目 %s 的 size=%d 超过展开上限 %dx%d*4=%d' % (name, size, w, h, w * h * 4))
        if data_off % ALIGN:
            errs.append('条目 %s 的 data_off 未 4B 对齐' % name)
        if data_off + size > len(bb):
            errs.append('条目 %s 的像素区越界 [%d,%d) blob=%d'
                        % (name, data_off, data_off + size, len(bb)))
        # 压缩损坏类：解压失败 或 解压尺寸 ≠ w*h*3（紧凑 3B/px）→ 明确失败（TP-B12）
        if data_off + size <= len(bb):
            comp = bytes(bb[data_off:data_off + size])
            try:
                dec = zlib.decompress(comp)
            except Exception:
                errs.append('条目 %s 的像素区 zlib 解压失败（压缩数据损坏）' % name)
            else:
                if len(dec) != w * h * 3:
                    errs.append('条目 %s 解压尺寸 %d 与 %dx%d*3 不符' % (name, len(dec), w, h))
        spans.append((data_off, data_off + size, name))
    spans.sort()
    for i in range(1, len(spans)):
        if spans[i][0] < spans[i - 1][1]:
            errs.append('条目 %s 与 %s 的像素区重叠' % (spans[i][2], spans[i - 1][2]))
    if len(set(names)) != len(names):
        errs.append('存在重名的素材条目')

    if require_images_match:
        refs = referenced_images(theme)
        if sorted(refs) != sorted(names):
            miss = sorted(set(refs) - set(names))
            extra = sorted(set(names) - set(refs))
            errs.append('素材集合与主题引用不一致（缺 %s，多 %s）'
                        % (miss[:3] or '无', extra[:3] or '无'))
    return errs


def verify_file(path):
    if not os.path.isfile(path):
        print('VERIFY FAIL 文件不存在：%s' % path)
        return 1
    errs = verify_bytes(open(path, 'rb').read())
    if errs:
        print('VERIFY FAIL %s' % path)
        for e in errs:
            print('  -', e)
        return 1
    print('VERIFY PASS %s (%d bytes)' % (path, os.path.getsize(path)))
    return 0


def main():
    ap = argparse.ArgumentParser(description='数字人主题 → 单文件 RGBA 资源包')
    ap.add_argument('--theme', default='paopao')
    ap.add_argument('--out', default=None)
    ap.add_argument('--verify', default=None, help='仅反向校验已有包')
    args = ap.parse_args()

    if args.verify:
        return verify_file(args.verify)

    theme_dir = os.path.join(THEMES, args.theme)
    if not os.path.isdir(theme_dir):
        print('PACK FAIL 找不到主题源目录 %s' % theme_dir)
        return 1
    out = args.out or os.path.join(theme_dir, 'emote.bin')
    try:
        data = build(theme_dir)
    except RuntimeError as e:
        print('PACK FAIL %s' % e)
        return 1

    os.makedirs(os.path.dirname(os.path.abspath(out)) or '.', exist_ok=True)
    with open(out, 'wb') as f:
        f.write(data)

    refs = referenced_images(json.load(open(os.path.join(theme_dir, 'theme.json'), encoding='utf-8')))
    print('PACK OK  %s' % out)
    print('  单文件包 %.2f MB（%d 张 RGBA 素材 + 主题描述 %d B）'
          % (len(data) / 1048576.0, len(refs), json_size_of(data)))
    return verify_file(out)


if __name__ == '__main__':
    sys.exit(main())
