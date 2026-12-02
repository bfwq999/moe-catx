"""V20 工具链验收脚本：单文件资源包的完整性、契约与正反面夹具（AC-46 / 47 / 48）。

本脚本对一个真实主题（paopao）与 fixtures/index.json 里的全部正反面夹具跑自动化判定，
退出码即结论：

    python3 specs/digital-human/artifacts/verify_rig_pack.py [--theme paopao]

判定项：
  1. 真实主题打包成功且反向校验通过；
  2. 包内 JSON 段与主题源的 theme.json **逐字节相同**（REQ-21.1「原文」契约）；
  3. entry 数量 == 主题引用图片数；每条 entry 的 size == w*h*4、格式 == RGBA8888、
     像素区落在 blob 内且不重叠；且至少存在半透明像素（alpha 通道真实保留）；
  4. 坏包夹具全部被 --verify / verify_bytes 拒绝；
  5. 坏主题源夹具全部让打包失败。
"""

import argparse
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
SCRIPTS = os.path.join(ROOT, 'xiaozhi-esp32-scripts', 'make_human_assets')
sys.path.insert(0, SCRIPTS)
import pack_rig  # noqa: E402

FIXTURES = os.path.join(HERE, 'fixtures')

checks = []


def check(name, ok, detail=''):
    checks.append((name, ok, detail))
    print('%s %s%s' % ('PASS' if ok else 'FAIL', name, ('：' + detail) if detail else ''))
    return ok


def struct_of(raw):
    v, flags, crc, json_off, json_size, entry_off, entry_count, pool_off, pool_size, \
        blob_off, blob_size = struct.unpack('<11I', raw[4:48])
    return dict(version=v, flags=flags, crc=crc, json_off=json_off, json_size=json_size,
                entry_off=entry_off, entry_count=entry_count, pool_off=pool_off,
                pool_size=pool_size, blob_off=blob_off, blob_size=blob_size)


def inspect_bin(raw):
    """返回 (hdr, entries)，entries 为 [(name, w, h, size, data_off, fmt)]。"""
    h = struct_of(raw)
    names = []
    ents = []
    eb = raw[h['entry_off']:h['entry_off'] + 32 * h['entry_count']]
    pb = raw[h['pool_off']:h['pool_off'] + h['pool_size']]
    for i in range(h['entry_count']):
        nb_off, nb_len, data_off, size, w, hh, fmt = struct.unpack(
            '<IIIIHHB', eb[i * 32:i * 32 + 21])
        name = pb[nb_off:nb_off + nb_len].decode('utf-8')
        names.append(name)
        ents.append((name, w, hh, size, data_off, fmt))
    return h, ents, names


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--theme', default='paopao')
    ap.add_argument('--themes-dir', default=os.path.join(SCRIPTS, 'themes'))
    args = ap.parse_args()

    theme_dir = os.path.join(args.themes_dir, args.theme)
    out_bin = '/tmp/rig_verify_%s.bin' % args.theme

    # 1) 打包 + 反向校验
    if not os.path.isdir(theme_dir):
        check('主题源目录存在', False, theme_dir)
        return 1
    try:
        data = pack_rig.build(theme_dir)
    except RuntimeError as e:
        check('主题打包', False, str(e))
        return 1
    open(out_bin, 'wb').write(data)
    errs = pack_rig.verify_bytes(data)
    check('主题打包 + 反向校验通过', not errs, '; '.join(errs))

    # 2) JSON 段与源逐字节相同
    src_json = open(os.path.join(theme_dir, 'theme.json'), 'rb').read()
    h = struct_of(data)
    in_pack = data[h['json_off']:h['json_off'] + h['json_size']]
    check('包内 JSON 段 == 源 theme.json 逐字节相同', in_pack == src_json,
          '%d B' % len(in_pack))

    # 3) 结构契约
    import json as _json
    theme = _json.loads(src_json.decode('utf-8'))
    refs = pack_rig.referenced_images(theme)
    _h, ents, names = inspect_bin(data)
    check('entry 数量 == 主题引用图片数', len(ents) == len(refs),
          '%d vs %d' % (len(ents), len(refs)))
    check('entry 名字集合 == 引用集合', sorted(names) == sorted(refs))

    bad_size = [n for (n, w, hh, size, _o, _f) in ents if size != w * hh * 4]
    check('每条 entry 的 size == w*h*4', not bad_size, str(bad_size[:3]))
    bad_fmt = [n for (n, _w, _hh, _s, _o, f) in ents if f != pack_rig.FORMAT_RGBA8888]
    check('每条 entry 像素格式为 RGBA8888', not bad_fmt, str(bad_fmt[:3]))
    overrun = [n for (n, _w, _hh, size, o, _f) in ents if o + size > h['blob_size']]
    check('像素区不越界', not overrun, str(overrun[:3]))

    spans = sorted((o, o + s, n) for (n, _w, _hh, s, o, _f) in ents)
    overlap = [spans[i][2] for i in range(1, len(spans)) if spans[i][0] < spans[i - 1][1]]
    check('像素区互不重叠', not overlap, str(overlap[:3]))

    # alpha 通道真实存在：既要有完全不透明像素、也要有半透明像素。
    # （曾因只查"有 <255 的 alpha"而在数据全 0 时假绿，故两侧都要查。）
    blob_start = h['blob_off']
    opaque = semi = 0
    for (n, _w, _hh, size, o, _f) in ents:
        p = blob_start + o
        alphas = data[p + 3:p + size:4]
        if any(b == 255 for b in alphas):
            opaque += 1
        if any(0 < b < 255 for b in alphas):
            semi += 1
    check('存在不透明素材（alpha=255）', opaque > 0, '%d 张' % opaque)
    check('存在半透明素材（alpha 通道被真实保留）', semi > 0, '%d 张' % semi)

    # 4) 夹具
    if not os.path.isfile(os.path.join(FIXTURES, 'index.json')):
        check('夹具索引存在', False, os.path.join(FIXTURES, 'index.json'))
        return 1
    idx = _json.load(open(os.path.join(FIXTURES, 'index.json'), encoding='utf-8'))
    for g in idx['good_bins']:
        raw = open(os.path.join(FIXTURES, g['file']), 'rb').read()
        e = pack_rig.verify_bytes(raw)
        check('合法包 %s 校验通过' % g['file'], not e, '; '.join(e))
    for b in idx['bad_bins']:
        raw = open(os.path.join(FIXTURES, b['file']), 'rb').read()
        e = pack_rig.verify_bytes(raw)
        check('坏包 %s 被拒绝（%s）' % (b['file'], b['reason']), bool(e))
    for s in idx['bad_src']:
        try:
            pack_rig.build(os.path.join(FIXTURES, s['dir']))
            ok = False
            why = ''
        except RuntimeError as ex:
            ok = True
            why = str(ex).split('\n')[0]
        check('坏主题源 %s 打包失败（%s）' % (s['dir'], s['reason']), ok, why)

    total = len(checks)
    failed = [c for c in checks if not c[1]]
    print('\n合计 %d 项，通过 %d，失败 %d' % (total, total - len(failed), len(failed)))
    return 0 if not failed else 1


if __name__ == '__main__':
    sys.exit(main())
