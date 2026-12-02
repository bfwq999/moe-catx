"""
每天表盘的动态设置 (坐标都是原图 1254x1254 上的像素).

kind:
  text  标题文字发亮, 慢呼吸
  star  星星/爱心/烟花等小图标发光, 各自错开闪
  moon  月亮/太阳, 柔和地亮
mask:
  ('thr', n)    亮度大于 n 的像素算元素本身 (黑底上的元素用 50 左右)
  ('green',)    偏绿色的亮像素 (周四猫咪项圈上的星星)
  ('disk', cx, cy, r)  圆形 (周四的太阳)
"""
import json, os
import numpy as np
from PIL import Image, ImageFilter

T, S, M, E = 'text', 'star', 'moon', 'eye'
B = ('thr', 110)   # 只取元素本身较亮的部分, 不含原图画在外圈的光晕

GLOWS = {
    1: [  # 周一: 重启中发亮, 星星月亮发光
        ((465, 45, 835, 245), T, B),
        ((300, 155, 360, 215), S, B), ((398, 196, 452, 250), S, B), ((1095, 455, 1160, 520), S, B),
        ((135, 755, 192, 826), S, B), ((1035, 690, 1152, 825), S, B),
        ((50, 445, 292, 690), M, B),
    ],
    2: [  # 周二: 咖啡续命发亮 (热气另外画)
        ((335, 45, 935, 200), T, B),
    ],
    3: [  # 周三: 月亮星星发光, 进度条前半段发光, 进度50% 和小爪子发亮
        ((105, 650, 290, 812), M, B),
        ((585, 30, 668, 110), S, B), ((1065, 858, 1135, 932), S, B), ((265, 995, 370, 1112), S, ('thr', 175)),
        ((428, 156, 472, 200), S, B), ((782, 156, 826, 200), S, B),
        ((318, 228, 590, 290), T, B),
        ((490, 135, 765, 205), T, B),
        ((583, 205, 672, 292), S, B),
    ],
    4: [  # 周四: 快看到光发亮, 项圈星星发亮 (太阳静止; 小草和地面植物另外画)
        ((395, 40, 910, 298), T, B),
        ((620, 1004, 668, 1054), S, ('green',)),
    ],
    5: [  # 周五: 快乐上线发亮, 星星 爱心 烟花 皇冠发光 (周末加载中两边的星星不发光)
        ((288, 50, 965, 318), T, B),
        ((212, 190, 284, 278), S, B), ((990, 190, 1058, 270), S, B),
        ((190, 600, 278, 700), S, B), ((162, 705, 242, 785), S, B), ((998, 852, 1062, 924), S, B),
        ((1040, 906, 1105, 988), S, B),
        ((105, 460, 208, 556), S, B), ((1080, 522, 1162, 606), S, B), ((148, 822, 250, 926), S, B),
        ((962, 606, 1182, 870), S, B),
    ],
    6: [  # 周六: 爱心发亮, 闪电(插头)发亮, 自由充电发亮
        ((315, 78, 898, 270), T, B),
        ((898, 125, 968, 215), S, B),
        ((85, 462, 165, 528), S, B), ((72, 580, 137, 640), S, B), ((1046, 607, 1134, 688), S, B),
        ((1130, 698, 1182, 750), S, B), ((606, 56, 648, 102), S, B),
    ],
    7: [  # 周日: 周末慢一点发亮, 月亮星星微弱发光, 眼睛微弱发光
        ((470, 790, 615, 935), E, ('blue',)), ((705, 770, 848, 905), E, ('blue',)),
        ((350, 92, 952, 284), T, B),
        ((78, 412, 298, 660), M, ('thr', 120)),
        ((232, 225, 297, 297), S, B), ((232, 475, 284, 527), S, B), ((1047, 510, 1119, 583), S, B),
        ((998, 580, 1042, 625), S, B), ((232, 803, 277, 855), S, B),
    ],
}

# 呼吸参数: (周期秒, 最暗时的发光强度, 最亮时的强度)
PULSE = {T: (3.0, 0.0, 0.95), S: (2.0, 0.15, 1.0), M: (4.0, 0.35, 1.0), E: (3.4, 0.25, 0.8)}

# 每天的发光强度倍数 (1 = 原样; 周三、周六、周日要微弱一些)
GLOW_SCALE = {3: 0.35, 6: 0.45, 7: 0.4}

# 周二咖啡热气: 杯口中心 x, 杯口 y, 热气高度
STEAM = {}   # 旧的雾团热气不用了
# 周二热气: 用原图里画的真实热气做纹理, 缓缓上升、左右飘散 (区域同 ERASE)
STEAM_TEX = {2: (285, 726, 425, 877)}
# 所有发光再乘这个倍数 (第三轮: 亮度减半)
GLOW_GLOBAL = 0.5
# 周二: 图上原来画死的热气抹掉 (黑底), 只留动态热气
ERASE = {2: [(285, 726, 425, 877)]}

# 周四小草: 范围, 摆动支点 (茎的底部), 最大角度
SWAY = {}   # 周四小草不动 (以前的摆动设置: {4: dict(box=(78, 578, 172, 654), pivot=(137, 654), max_deg=14, frames=9)})

# 眨眼: close = 平时是原图, 每 4 秒闭眼一下; open = 平时闭眼, 每 4 秒睁眼一下
BLINK_PERIOD = 4.0
# 哪几天眨眼: close = 平时原图, 每 4 秒闭一下; 不在这里的天不眨眼
BLINK = {1: 'close', 2: 'close', 3: 'close', 4: 'close'}

# 周四地面植物随风摇: 区域, 地面 y (越往上摆得越多), 最大摆幅 (原图像素)
WAVE = {}   # 周四地面植物不动


def _lum(a):
    return a[..., 0] * 0.299 + a[..., 1] * 0.587 + a[..., 2] * 0.114


def element_mask(src, box, mask):
    x0, y0, x1, y1 = box
    sub = src[y0:y1, x0:x1].astype(np.float32)
    if mask[0] == 'thr':
        l = _lum(sub)
        m = np.clip((l - mask[1]) / 40.0, 0, 1)
    elif mask[0] == 'blue':     # 猫眼里蓝紫色的部分
        r, g, b = sub[..., 0], sub[..., 1], sub[..., 2]
        m = np.clip((b - r - 8) / 30.0, 0, 1)
    elif mask[0] == 'green':
        r, g, b = sub[..., 0], sub[..., 1], sub[..., 2]
        m = np.clip((g - np.maximum(r, b) - 15) / 25.0, 0, 1) * (g > 170)
    else:
        _, cx, cy, rr = mask
        yy, xx = np.mgrid[y0:y1, x0:x1]
        d = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2)
        m = np.clip((rr - d) / 6.0 + 0.5, 0, 1)
    return m


def make_glow(src, box, kind, mask):
    """返回 (x0, y0, e, h, color): e = 元素本身 (会被提亮), h = 外圈柔光, color = 柔光颜色 (0..1).
    叠加方式 (加法, 设备和预览一致):  像素 += 强度 * ( e * (像素 * 0.3 + 0.1) + h * color )"""
    H, W = src.shape[:2]
    m = element_mask(src, box, mask)
    bw, bh = box[2] - box[0], box[3] - box[1]
    sigma = float(np.clip(0.16 * max(bw, bh), 6, 26)) * (1.6 if kind == M else 0.5 if kind == E else 1.0)
    pad = int(sigma * 3)
    x0, y0 = max(0, box[0] - pad), max(0, box[1] - pad)
    x1, y1 = min(W, box[2] + pad), min(H, box[3] + pad)
    e = np.zeros((y1 - y0, x1 - x0), np.float32)
    e[box[1] - y0:box[3] - y0, box[0] - x0:box[2] - x0] = m
    sub = src[y0:y1, x0:x1].astype(np.float32) / 255
    w = e[..., None]
    col = (sub * w).sum((0, 1)) / max(w.sum(), 1e-3)
    col = np.clip(col / max(col.max(), 1e-3), 0, 1) * 0.75 + 0.25
    h = np.asarray(Image.fromarray((e * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(sigma)), np.float32) / 255
    h = np.zeros_like(h)   # 只亮元素内部, 不要外圈光晕
    e = np.asarray(Image.fromarray((e * 255).astype(np.uint8)).filter(ImageFilter.MinFilter(3)), np.float32) / 255
    return x0, y0, e, h, col


def make_sway(src, spec):
    """把小草抠出来, 生成几帧左右摆动的图; 返回 (帧列表[(x0,y0,rgba)], 抠掉小草用的 mask)."""
    x0, y0, x1, y1 = spec['box']
    m = element_mask(src, spec['box'], ('thr', 40))
    sub = src[y0:y1, x0:x1].astype(np.float32) / 255
    px, py = spec['pivot']
    pad = 30
    frames = []
    big = Image.new('RGBA', (x1 - x0 + 2 * pad, y1 - y0 + 2 * pad))
    rgba = np.dstack([sub, m]).astype(np.float32)
    big.paste(Image.fromarray((rgba * 255).astype(np.uint8), 'RGBA'), (pad, pad))
    n = spec['frames']
    for k in range(n):
        ang = -spec['max_deg'] + 2 * spec['max_deg'] * k / (n - 1)
        r = big.rotate(ang, resample=Image.BICUBIC, center=(px - x0 + pad, py - y0 + pad))
        frames.append((x0 - pad, y0 - pad, np.asarray(r, np.float32) / 255))
    hole = np.zeros(src.shape[:2], np.float32)
    hole[y0:y1, x0:x1] = m
    return frames, hole


def eye_patch(art, day):
    info = json.load(open(os.path.join(art, 'anim', 'eyes.json')))[str(day)]
    x0, y0, x1, y1 = info['box']
    alt = np.asarray(Image.open(os.path.join(art, 'anim', f'eyes_alt{day}.png')).convert('RGB'), np.float32) / 255
    a = np.asarray(Image.open(os.path.join(art, 'anim', f'eyes_alpha{day}.png')), np.float32) / 255
    return x0, y0, np.dstack([alt[y0:y1, x0:x1], a[y0:y1, x0:x1]]), info['mode']


def to_device(x0, y0, rgba, k, size):
    """把原图坐标的 RGBA 补丁缩放到屏幕分辨率. 返回 (x, y, rgb uint8 HxWx3, alpha uint8 HxW).
    用浮点、预乘 alpha 缩放, 边缘不会出现亮线或黑边."""
    a = rgba[..., 3]
    maps = [rgba[..., c] * a for c in range(3)] + [a]
    X, Y, out = maps_to_device(x0, y0, maps, k, size)
    al = out[3]
    rgb = np.stack([np.where(al > 1e-4, out[c] / np.maximum(al, 1e-4), 0) for c in range(3)], -1)
    return X, Y, (np.clip(rgb, 0, 1) * 255 + 0.5).astype(np.uint8), (np.clip(al, 0, 1) * 255 + 0.5).astype(np.uint8)


def maps_to_device(x0, y0, maps, k, size):
    """把原图坐标的几张单通道图 (0..1) 缩放到屏幕分辨率, 返回 (x, y, [maps])."""
    h, w = maps[0].shape
    X0, Y0 = max(0, int(np.floor(x0 * k))), max(0, int(np.floor(y0 * k)))
    X1, Y1 = min(size, int(np.ceil((x0 + w) * k))), min(size, int(np.ceil((y0 + h) * k)))
    out = []
    for m in maps:
        canvas = Image.new('F', (int(round(size / k)), int(round(size / k))), 0)
        canvas.paste(Image.fromarray(m.astype(np.float32), 'F'), (x0, y0))
        c = canvas.crop((int(X0 / k), int(Y0 / k), int(np.ceil(X1 / k)), int(np.ceil(Y1 / k))))
        out.append(np.clip(np.asarray(c.resize((X1 - X0, Y1 - Y0), Image.BOX), np.float32), 0, 1))
    return X0, Y0, out


def make_wave(src, spec):
    """地面植物: 返回 (x0, y0, mask) — mask 是植物像素 (绿叶、白花), 边缘柔化."""
    from PIL import ImageFilter as F
    x0, y0, x1, y1 = spec['box']
    sub = src[y0:y1, x0:x1].astype(np.float32)
    r, g, b = sub[..., 0], sub[..., 1], sub[..., 2]
    l = _lum(sub)
    m = (((g > r + 8) & (g > b + 8) & (l > 35)) | (l > 175)).astype(np.uint8) * 255
    im = Image.fromarray(m).filter(F.MaxFilter(9)).filter(F.GaussianBlur(4))
    a = np.asarray(im, np.float32) / 255
    # 区域边缘再淡出, 不会出现切边
    yy, xx = np.mgrid[0:y1 - y0, 0:x1 - x0]
    edge = np.minimum.reduce([xx, yy, (x1 - x0 - 1) - xx, (y1 - y0 - 1) - yy]).astype(np.float32)
    a *= np.clip(edge / 14.0, 0, 1)
    return x0, y0, a
