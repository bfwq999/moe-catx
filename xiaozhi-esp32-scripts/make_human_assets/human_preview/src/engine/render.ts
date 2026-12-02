// 合成器：部件树 + 绑定 → 画面。只有通用原语：平移 / 旋转 / 缩放（tx ty rot sx sy）、透明度、选帧（含交叉淡化）、
// 遮罩形状插值（shape）、按遮罩边逐列跟随（follow）、裁剪（clip）。
import { type Theme, type PartDef, type BindingDef, type CurvePoint, type Rect, partType, bindingParts, referencedImages, frameImage } from './schema';

type M = [number, number, number, number, number, number]; // a b c d e f
const mul = (p: M, q: M): M => [p[0] * q[0] + p[2] * q[1], p[1] * q[0] + p[3] * q[1], p[0] * q[2] + p[2] * q[3], p[1] * q[2] + p[3] * q[3], p[0] * q[4] + p[2] * q[5] + p[4], p[1] * q[4] + p[3] * q[5] + p[5]];

/** 分段线性曲线；字符串值按最近的参数值选。 */
export function evalCurve(c: CurvePoint[], x: number): number | string | null {
  if (typeof c[0][1] !== 'number') return c.reduce((b, p) => (Math.abs(p[0] - x) < Math.abs(b[0] - x) ? p : b))[1];
  if (x <= c[0][0]) return c[0][1] as number;
  for (let i = 1; i < c.length; i++) if (x <= c[i][0]) {
    const [x0, y0] = c[i - 1] as [number, number], [x1, y1] = c[i] as [number, number];
    return y0 + ((y1 - y0) * (x - x0)) / Math.max(1e-9, x1 - x0);
  }
  return c[c.length - 1][1] as number;
}

interface PartState { tx: number; ty: number; rot: number; sx: number; sy: number; alpha: number; frame?: string | null; shapes: [string, number][] }
interface FrameFade { cur: string | null; prev: string | null; t0: number }

function loadImage(url: string): Promise<HTMLImageElement> {
  return new Promise((res, rej) => { const im = new Image(); im.onload = () => res(im); im.onerror = () => rej(new Error(url)); im.src = url; });
}

export class Renderer {
  images = new Map<string, HTMLImageElement>();
  missing: string[] = [];
  private parts = new Map<string, PartDef>();
  private order: PartDef[];
  private byPart = new Map<string, BindingDef[]>();
  private fades = new Map<string, FrameFade>();
  private layers = new Map<string, HTMLCanvasElement>();
  private maskCanvas = document.createElement('canvas');
  /** 每个参数驱动了哪些部件（UI 显示用）。 */
  readonly drives = new Map<string, Set<string>>();

  constructor(readonly theme: Theme, readonly base: string) {
    theme.parts.forEach((p) => this.parts.set(p.id, p));
    this.order = theme.parts.map((p, i) => [p, i] as const).sort((a, b) => (a[0].z ?? 0) - (b[0].z ?? 0) || a[1] - b[1]).map(([p]) => p);
    for (const b of theme.bindings) for (const id of bindingParts(b)) {
      if (!this.byPart.has(id)) this.byPart.set(id, []);
      this.byPart.get(id)!.push(b);
      if (!this.drives.has(b.param)) this.drives.set(b.param, new Set());
      this.drives.get(b.param)!.add(id);
    }
    // 派生参数驱动的部件也记到它的来源参数上
    for (const d of theme.derived ?? []) for (const o of d.of) {
      const src = typeof o === 'string' ? o : o.param;
      for (const id of this.drives.get(d.name) ?? []) { if (!this.drives.has(src)) this.drives.set(src, new Set()); this.drives.get(src)!.add(id); }
    }
  }

  async load() {
    await Promise.all(referencedImages(this.theme).map(async (f) => {
      try { this.images.set(f, await loadImage(new URL(f, this.base).href)); } catch { this.missing.push(f); }
    }));
  }

  private state(p: PartDef, v: Map<string, number>): PartState {
    const s: PartState = { tx: 0, ty: 0, rot: 0, sx: 1, sy: 1, alpha: p.alpha ?? 1, frame: p.frame, shapes: [] };
    for (const b of this.byPart.get(p.id) ?? []) {
      const x = v.get(b.param) ?? 0;
      if (b.prop === 'frame') {
        s.frame = b.map ? b.map[Math.round(x)] ?? null : (evalCurve(b.curve!, x) as string | null);
        continue;
      }
      const y = (b.curve ? evalCurve(b.curve, x) : (b.scale ?? 1) * x) as number;
      if (b.prop === 'shape') s.shapes.push([b.key!, y]);
      else if (b.prop === 'tx' || b.prop === 'ty' || b.prop === 'rot') s[b.prop] += y;
      else s[b.prop] *= y;
    }
    return s;
  }

  private local(p: PartDef, s: PartState): M {
    const pv = p.pivot ?? (p.place ? [p.place[0] + p.place[2] / 2, p.place[1] + p.place[3] / 2] : [0, 0]);
    const r = (s.rot * Math.PI) / 180, c = Math.cos(r), sn = Math.sin(r);
    // translate(pivot + t) · rotate · scale · translate(−pivot)
    const A: M = [c * s.sx, sn * s.sx, -sn * s.sy, c * s.sy, 0, 0];
    return mul([1, 0, 0, 1, pv[0] + s.tx, pv[1] + s.ty], mul(A, [1, 0, 0, 1, -pv[0], -pv[1]]));
  }

  /** 遮罩当前形状：从 base 出发，按绑定顺序往各个 key 形状插值。 */
  maskShape(p: PartDef, s: PartState) {
    const b = p.shapes![p.base!], n = p.columns!.n;
    const top = Float32Array.from(b.top), bot = Float32Array.from(b.bot);
    for (const [k, w0] of s.shapes) {
      const w = Math.min(1, Math.max(0, w0)), sh = p.shapes![k];
      if (w <= 0) continue;
      for (let i = 0; i < n; i++) { top[i] += (sh.top[i] - top[i]) * w; bot[i] += (sh.bot[i] - bot[i]) * w; }
    }
    return { top, bot };
  }

  render(ctx: CanvasRenderingContext2D, v: Map<string, number>, now: number) {
    const [LW] = this.theme.meta.logic_size, S = ctx.canvas.width / LW;
    const W = ctx.canvas.width, H = ctx.canvas.height;
    // 1. 每个部件的状态与世界变换、累计透明度
    const st = new Map<string, PartState>(), world = new Map<string, M>(), alpha = new Map<string, number>();
    const resolve = (p: PartDef): void => {
      if (world.has(p.id)) return;
      const s = this.state(p, v); st.set(p.id, s);
      let m = this.local(p, s), a = s.alpha;
      if (p.parent) { const q = this.parts.get(p.parent)!; resolve(q); m = mul(world.get(q.id)!, m); a *= alpha.get(q.id)!; }
      world.set(p.id, m); alpha.set(p.id, a);
    };
    this.theme.parts.forEach(resolve);
    const shapes = new Map<string, { top: Float32Array; bot: Float32Array }>();
    for (const p of this.theme.parts) if (partType(p) === 'mask') shapes.set(p.id, this.maskShape(p, st.get(p.id)!));

    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, W, H);
    for (const id of shapes.keys()) {
      let c = this.layers.get(id);
      if (!c) { c = document.createElement('canvas'); this.layers.set(id, c); }
      if (c.width !== W || c.height !== H) { c.width = W; c.height = H; }
      c.getContext('2d')!.clearRect(0, 0, W, H);
    }
    const target = (p: PartDef) => (p.clip ? this.layers.get(p.clip)!.getContext('2d')! : ctx);
    // 2. 先把被裁剪的部件画进各自遮罩的图层，再按 z 顺序画主画面（遮罩部件处合成它的图层）
    for (const pass of [0, 1] as const) for (const p of this.order) {
      const ty = partType(p);
      if (pass === 0 && !p.clip) continue;
      if (pass === 1 && p.clip) continue;
      if (ty === 'mask') { if (pass === 1) this.compositeMask(ctx, p, shapes.get(p.id)!, world.get(p.id)!, S); continue; }
      if (ty === 'group') continue;
      const a = alpha.get(p.id)!;
      if (a <= 0.002) { if (ty === 'frames') this.frameFade(p, st.get(p.id)!.frame ?? null, now); continue; }
      const g = target(p), m = world.get(p.id)!;
      g.setTransform(S * m[0], S * m[1], S * m[2], S * m[3], S * m[4], S * m[5]);
      if (ty === 'image') this.drawImage(g, p, p.image!, p.place!, a, shapes);
      else {
        // 换帧交叉淡化：旧帧不透明垫底、新帧淡入；换成「无」时旧帧淡出
        const f = this.frameFade(p, st.get(p.id)!.frame ?? null, now);
        const t = p.fade_ms ? Math.min(1, (now - f.t0) / p.fade_ms) : 1;
        const fr = (k: string) => { const d = p.frames![k]; return [frameImage(d), typeof d === 'string' ? p.place! : d.place] as const; };
        if (f.prev && t < 1) { const [im, r] = fr(f.prev); this.drawImage(g, p, im, r, a * (f.cur ? 1 : 1 - t), shapes); }
        if (f.cur) { const [im, r] = fr(f.cur); this.drawImage(g, p, im, r, a * t, shapes); }
      }
      g.globalAlpha = 1;
    }
    ctx.setTransform(1, 0, 0, 1, 0, 0);
  }

  private frameFade(p: PartDef, fr: string | null, now: number) {
    let f = this.fades.get(p.id);
    if (!f) { f = { cur: fr, prev: null, t0: -Infinity }; this.fades.set(p.id, f); }
    if (fr !== f.cur) { f.prev = f.cur; f.cur = fr; f.t0 = now; }
    return f;
  }

  private drawImage(g: CanvasRenderingContext2D, p: PartDef, path: string, r: Rect, a: number, shapes: Map<string, { top: Float32Array; bot: Float32Array }>) {
    const im = this.images.get(path);
    if (!im || a <= 0.002) return;
    g.globalAlpha = Math.min(1, a);
    if (!p.follow) { g.drawImage(im, r[0], r[1], r[2], r[3]); return; }
    // 逐列跟着遮罩边移动
    const mk = this.parts.get(p.follow.mask)!, cols = mk.columns!, cur = shapes.get(mk.id)!, base = mk.shapes![mk.base!];
    const edge = p.follow.edge, iw = im.naturalWidth, ih = im.naturalHeight, kx = iw / r[2];
    for (let j = 0; j < iw; j++) {
      const x = r[0] + (j + 0.5) / kx, i = Math.min(cols.n - 1, Math.max(0, Math.round((x - cols.x0) / cols.step)));
      const d = cur[edge][i] - base[edge][i];
      g.drawImage(im, j, 0, 1, ih, r[0] + j / kx, r[1] + d, 1 / kx + 0.02, r[3]);
    }
  }

  private compositeMask(ctx: CanvasRenderingContext2D, p: PartDef, sh: { top: Float32Array; bot: Float32Array }, m: M, S: number) {
    const layer = this.layers.get(p.id)!, mc = this.maskCanvas;
    if (mc.width !== layer.width || mc.height !== layer.height) { mc.width = layer.width; mc.height = layer.height; }
    const g = mc.getContext('2d')!;
    g.setTransform(1, 0, 0, 1, 0, 0); g.clearRect(0, 0, mc.width, mc.height);
    const { x0, step, n } = p.columns!;
    let open = false;
    for (let i = 0; i < n; i++) if (sh.bot[i] - sh.top[i] > 0.3) { open = true; break; }
    if (!open) return;
    g.setTransform(S * m[0], S * m[1], S * m[2], S * m[3], S * m[4], S * m[5]);
    g.filter = p.feather ? `blur(${(p.feather * S) / 2}px)` : 'none';
    g.fillStyle = '#fff';
    g.beginPath();
    for (let i = 0; i < n; i++) g.lineTo(x0 + i * step, sh.top[i]);
    for (let i = n - 1; i >= 0; i--) g.lineTo(x0 + i * step, Math.max(sh.bot[i], sh.top[i]));
    g.closePath(); g.fill(); g.filter = 'none';
    const lg = layer.getContext('2d')!;
    lg.setTransform(1, 0, 0, 1, 0, 0);
    lg.globalCompositeOperation = 'destination-in';
    lg.drawImage(mc, 0, 0);
    lg.globalCompositeOperation = 'source-over';
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.drawImage(layer, 0, 0);
  }
}
