"""从主题源合成每个表情的静态预览图（20261106_dh-expr-pack-ui · AC-94，零第三方依赖）。

预览图**不进设备 bin**（打包白名单外），随主题部署到服务端主题仓库
`previews/<theme_id>/<expr_id>.png`，由 index.json `expressions[].icon` 登记相对路径，
仅供移动端明细页缩略（server §1.7 asset 路由读取）。

合成口径（与 tools/make_theme_cover.py 同一辨识度立场）：
- 解析主题 bindings（param→part→prop 的 map/curve 模型），按表情参数（M 级，缺省
  首个级别）解析部件的**帧替换（frame）/透明度（alpha）/平移（tx/ty）/缩放（sx/sy）**；
- `shape`（遮罩形状）与 `rot`（旋转）回退为默认/不施加，`derived` 派生参数不参与计算——
  预览图用途是移动端辨识度缩略，**不追求与设备渲染逐像素一致**（设备端 rig 渲染才是权威）；
- 无法解析的绑定一律回退首帧摆位（同封面工具兜底）。

用法：
    python3 tools/make_expr_previews.py --theme paopao
    python3 tools/make_expr_previews.py --theme paopao --out-dir <dir>

任何表情生成失败 → 非零退出码（调用方部署链据此整体失败，不留半登记态）。
"""

import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..'))
sys.path.insert(0, ROOT)
sys.path.insert(0, HERE)

import pngio  # noqa: E402
from gen_robot_theme_src import write_png  # noqa: E402

PREVIEW_SIZE = 240  # 输出预览图边长（正方形，逻辑画布等比缩放居中）


def _read_json(path):
    with open(path, 'r', encoding='utf-8') as f:
        return json.load(f)


def eval_curve(curve, x):
    """分段线性求值（bindings curve 模型，同设备端 rig 曲线口径的直线段近似）。"""
    if not curve:
        return None
    if x <= curve[0][0]:
        return curve[0][1]
    for (x0, y0), (x1, y1) in zip(curve, curve[1:]):
        if x <= x1:
            if x1 == x0:
                return y1
            t = (x - x0) / (x1 - x0)
            return y0 + (y1 - y0) * t
    return curve[-1][1]


def eval_map(mapping, x):
    """frame map 求值：参数整数下标 → 帧键（越界回退 None）。"""
    if not isinstance(mapping, list):
        return None
    idx = int(x) if isinstance(x, (int, float)) else 0
    if 0 <= idx < len(mapping):
        return mapping[idx]
    return None


def first_frame(part):
    """部件的默认（首帧）图片与摆位：image 或 frames 首项；mask 部件返回 None。"""
    if part.get('type') == 'mask':
        return None
    place = part.get('place')
    if isinstance(part.get('image'), str) and isinstance(place, list):
        return part['image'], place
    frames = part.get('frames')
    if isinstance(frames, dict) and frames:
        for v in frames.values():
            img = v.get('image') if isinstance(v, dict) else v
            plc = v.get('place') if isinstance(v, dict) else place
            if isinstance(img, str) and isinstance(plc, list):
                return img, plc
    return None


def resolve_part(part, params, bindings):
    """按参数解析单个部件的 (image_rel, place, alpha)；mask 或无图返回 None。

    bindings: 同一部件的多条绑定（frame/alpha/tx/ty/sx/sy；shape/rot 回退不施加）。
    """
    if part.get('type') == 'mask':
        return None
    got = first_frame(part)
    if not got:
        return None
    image_rel, place = got
    px, py, pw, ph = [float(v) for v in place[:4]]
    alpha = 1.0

    for b in bindings:
        prop = b.get('prop')
        value = params.get(b.get('param'))
        if value is None:
            continue
        try:
            value = float(value)
        except (TypeError, ValueError):
            continue
        if prop == 'frame':
            key = eval_map(b.get('map'), value)
            frames = part.get('frames')
            if isinstance(frames, dict) and key is not None and key in frames:
                fr = frames[key]
                img = fr.get('image') if isinstance(fr, dict) else fr
                plc = fr.get('place') if isinstance(fr, dict) else part.get('place')
                if isinstance(img, str) and isinstance(plc, list):
                    image_rel, place4 = img, [float(v) for v in plc[:4]]
                    px, py, pw, ph = place4
            elif key is None and isinstance(part.get('image'), str):
                # 帧键 null → 回退部件默认 image/place（中性形态）
                image_rel = part['image']
                if isinstance(part.get('place'), list):
                    px, py, pw, ph = [float(v) for v in part['place'][:4]]
        elif prop == 'alpha':
            a = eval_curve(b.get('curve'), value)
            if a is not None:
                alpha *= max(0.0, min(1.0, float(a)))
        elif prop in ('tx', 'ty'):
            off = value * float(b.get('scale', 1) or 1)
            if prop == 'tx':
                px += off
            else:
                py += off
        elif prop in ('sx', 'sy'):
            s = eval_curve(b.get('curve'), value)
            if s is None:
                s = float(b.get('scale', 1) or 1)
            s = max(0.01, float(s))
            if prop == 'sx':
                pw, px = pw * s, px + (pw - pw * s) / 2.0
            else:
                ph, py = ph * s, py + (ph - ph * s) / 2.0
        # shape / rot：回退不施加（见模块 docstring 口径）
    return image_rel, (px, py, pw, ph), alpha


def _scale(img, dw, dh):
    """最近邻缩放（素材尺寸与目标摆位不一致时兜底，同封面工具）。"""
    if img.w == dw and img.h == dh:
        return img
    out = bytearray(dw * dh * 4)
    for y in range(dh):
        sy = min(img.h - 1, y * img.h // dh)
        for x in range(dw):
            sx = min(img.w - 1, x * img.w // dw)
            s = (sy * img.w + sx) * 4
            d = (y * dw + x) * 4
            out[d:d + 4] = img.data[s:s + 4]
    return pngio.PngImage(dw, dh, bytes(out))


def compose_expression(theme, expr_id, level=None):
    """合成一个表情的 RGBA 画布（逻辑画布等比缩放到 PREVIEW_SIZE）。"""
    lw, lh = theme['meta']['logic_size']
    canvas = bytearray(lw * lh * 4)

    expr = theme['expressions'][expr_id]
    levels = expr.get('levels') if isinstance(expr, dict) else None
    if not levels:
        raise RuntimeError('表情 %s 未声明 levels' % expr_id)
    lv = level if level in levels else ('M' if 'M' in levels else sorted(levels)[0])
    params = {p['name']: p.get('neutral', 0) for p in theme.get('parameters', [])
              if isinstance(p, dict) and p.get('name')}
    params.update(levels[lv].get('params') or {})

    by_part = {}
    for b in theme.get('bindings', []):
        if isinstance(b, dict) and b.get('part'):
            by_part.setdefault(b['part'], []).append(b)

    drawn = 0
    for part in theme.get('parts', []):
        pid = part.get('id')
        resolved = resolve_part(part, params, by_part.get(pid, []))
        if not resolved:
            continue
        image_rel, (px, py, pw, ph), alpha = resolved
        if alpha <= 0 or pw < 1 or ph < 1:
            continue
        base = theme.get('__dir__')
        if base:
            src = pngio.decode_rgba(os.path.join(base, image_rel))
        else:
            src = pngio.decode_rgba(image_rel)
        src = _scale(src, max(1, int(round(pw))), max(1, int(round(ph))))
        ix, iy, iw, ih = int(round(px)), int(round(py)), src.w, src.h
        for y in range(max(0, iy), min(lh, iy + ih)):
            for x in range(max(0, ix), min(lw, ix + iw)):
                s = ((y - iy) * iw + (x - ix)) * 4
                a = src.data[s + 3]
                if a == 0:
                    continue
                af = (a / 255.0) * alpha
                if af <= 0:
                    continue
                d = (y * lw + x) * 4
                if af >= 1.0:
                    canvas[d:d + 4] = src.data[s:s + 4]
                else:
                    inv = 1.0 - af
                    for c in range(3):
                        canvas[d + c] = int(src.data[s + c] * af + canvas[d + c] * inv)
                    canvas[d + 3] = max(canvas[d + 3], int(af * 255))
        drawn += 1

    # 逻辑画布 → 预览尺寸（居中等比，最近邻）
    scale = PREVIEW_SIZE / float(max(lw, lh))
    ow = max(1, int(round(lw * scale)))
    oh = max(1, int(round(lh * scale)))
    ox, oy = (PREVIEW_SIZE - ow) // 2, (PREVIEW_SIZE - oh) // 2
    out = bytearray(PREVIEW_SIZE * PREVIEW_SIZE * 4)
    for y in range(oh):
        sy = min(lh - 1, y * lh // oh)
        for x in range(ow):
            sx = min(lw - 1, x * lw // ow)
            s = (sy * lw + sx) * 4
            d = ((y + oy) * PREVIEW_SIZE + (x + ox)) * 4
            out[d:d + 4] = canvas[s:s + 4]
    return bytes(out), drawn


def generate_previews(theme_dir, out_dir, level=None):
    """为主题源生成全部表情预览图，返回登记用的 expressions 列表。

    任何表情合成失败即抛异常（部署链据此整体失败，不留半登记态）。
    """
    theme = _read_json(os.path.join(theme_dir, 'theme.json'))
    theme['__dir__'] = theme_dir  # 供 compose_expression 定位素材
    expr_ids = [k for k, v in theme.get('expressions', {}).items()
                if isinstance(v, dict) and v.get('levels')]
    if not expr_ids:
        raise RuntimeError('主题未声明任何带 levels 的表情')

    os.makedirs(out_dir, exist_ok=True)
    expressions = []
    for expr_id in expr_ids:
        data, drawn = compose_expression(theme, expr_id, level=level)
        out_path = os.path.join(out_dir, expr_id + '.png')

        def pixel_fn(x, y, _data=data):
            i = (y * PREVIEW_SIZE + x) * 4
            return tuple(_data[i:i + 4])

        write_png(out_path, PREVIEW_SIZE, PREVIEW_SIZE, pixel_fn)
        expressions.append({'id': expr_id, 'name': expr_id,
                            'icon': None})  # icon 相对路径由部署链按落点回填
        print('预览 OK  %s  （合成 %d 个部件）' % (out_path, drawn))
    return expressions


def main():
    ap = argparse.ArgumentParser(description='从主题源合成每表情静态预览图（AC-94）')
    ap.add_argument('--theme', required=True, help='主题源目录名（themes/<theme>）')
    ap.add_argument('--out-dir', default=None,
                    help='输出目录，默认 <make_human_assets>/previews/<theme>/（'
                         '主题源目录内禁止落盘：打包器拒绝未引用 PNG；'
                         '部署链应传服务端仓库 previews/<theme_id>/）')
    ap.add_argument('--level', default=None, help='表情级别（默认 M，缺省首个级别）')
    args = ap.parse_args()

    theme_dir = os.path.join(ROOT, 'themes', args.theme)
    if not os.path.isdir(theme_dir):
        print('失败：找不到主题源目录 %s' % theme_dir)
        return 1
    out_dir = args.out_dir or os.path.join(ROOT, 'previews', args.theme)
    try:
        expressions = generate_previews(theme_dir, out_dir, level=args.level)
    except Exception as e:
        print('失败：%s' % e)
        return 1
    print('预览生成 OK  %s  （%d 个表情）' % (out_dir, len(expressions)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
