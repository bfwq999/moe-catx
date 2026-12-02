// theme.json v3：通用部件树格式。引擎只认这里定义的对象（部件、参数、绑定、表情、动作、驱动器、指令），
// 不认识任何器官或角色。眼睛、尾巴、翅膀都只是「部件 + 绑定」。

export const THEME_VERSION = 3;
export const THEME_ENGINE = 'rig/v3';

export type Rect = [number, number, number, number];
export type CurvePoint = [number, number | string | null];

export interface ParamDef {
  name: string; min: number; max: number; neutral: number;
  /** 分组：表情的 group_offset_ms 按它延迟。 */
  group?: string;
  /** 离散参数（如嘴形编号）：不补间，到时间直接切换。 */
  discrete?: boolean;
}
/** 派生参数：由别的参数算出（op 作用在 of 上；{param, invert} 表示 1 − 该参数）。 */
export interface DerivedDef { name: string; op: 'mul' | 'min' | 'max' | 'add'; of: (string | { param: string; invert?: boolean })[] }

export interface FrameDef { image: string; place: Rect }
export const frameImage = (f: string | FrameDef) => (typeof f === 'string' ? f : f.image);

/** 遮罩形状：按列（x0 + i·step）给出上沿、下沿。 */
export interface MaskShape { top: number[]; bot: number[] }
export interface PartDef {
  id: string;
  parent?: string;
  /** image：一张图；frames：一组帧（按名字选）；mask：遮罩；group：只作为父节点。默认按有无 image/frames 推断。 */
  type?: 'image' | 'frames' | 'mask' | 'group';
  image?: string;
  /** 帧：图片路径，或 {image, place}（每帧位置不同时）。 */
  frames?: Record<string, string | FrameDef>;
  /** 帧默认值（没有 frame 绑定时）。 */
  frame?: string | null;
  /** 换帧时交叉淡化的时长。 */
  fade_ms?: number;
  place?: Rect;
  pivot?: [number, number];
  z?: number;
  alpha?: number;
  /** 只在这个遮罩部件的形状里显示。 */
  clip?: string;
  /** 逐列跟着遮罩的某条边移动（相对 base 形状）。 */
  follow?: { mask: string; edge: 'top' | 'bot' };
  /** 不允许任何绑定移动它。 */
  locked?: boolean;
  // 遮罩专用
  columns?: { x0: number; step: number; n: number };
  shapes?: Record<string, MaskShape>;
  base?: string;
  feather?: number;
}

export type Prop = 'tx' | 'ty' | 'rot' | 'sx' | 'sy' | 'alpha' | 'frame' | 'shape';
export interface BindingDef {
  param: string;
  part?: string;
  parts?: string[];
  prop: Prop;
  /** 分段曲线 [[参数值, 属性值]…]；属性值为字符串时按最近的参数值选（frame）。 */
  curve?: CurvePoint[];
  /** 等价于曲线 y = scale · x。 */
  scale?: number;
  /** frame：参数（取整）作为下标查表；null＝不显示。 */
  map?: (string | null)[];
  /** shape：往这个形状插值，权重＝曲线值。按绑定顺序依次插值。 */
  key?: string;
}

export interface ExpressionLevel { params: Record<string, number> }
export interface ExpressionDef {
  levels: Record<string, ExpressionLevel>;
  timing?: { in_ms?: number; hold_ms?: number; out_ms?: number; group_offset_ms?: Record<string, number> };
  /** 表情期间改写驱动器的字段（如眨眼间隔），false＝停用。 */
  behaviors?: Record<string, Record<string, unknown> | false>;
  /** 表情期间播放的动作。 */
  motions?: string[];
}
export interface MotionDef { loop?: boolean; keys: Record<string, [number, number][]> }

export interface BehaviorDef {
  id: string;
  type: 'pulse' | 'sequence' | 'audio';
  param: string;
  enabled?: boolean;
  [k: string]: unknown;
}

export interface CommandDef { expression?: string; level?: string; behavior?: string; action?: 'start' | 'stop'; motion?: string }

export interface Theme {
  meta: { theme_id: string; name: string; version: number; engine: string; logic_size: [number, number] };
  parameters: ParamDef[];
  derived?: DerivedDef[];
  parts: PartDef[];
  bindings: BindingDef[];
  expressions: Record<string, ExpressionDef>;
  motions?: Record<string, MotionDef>;
  behaviors?: BehaviorDef[];
  commands?: Record<string, CommandDef>;
}

export const partType = (p: PartDef) => p.type ?? (p.shapes ? 'mask' : p.frames ? 'frames' : p.image ? 'image' : 'group');
export const bindingParts = (b: BindingDef) => b.parts ?? (b.part ? [b.part] : []);

/** 校验。不通过（errors 非空）引擎拒绝加载。 */
export function validate(raw: any): { theme: Theme | null; errors: string[]; warnings: string[] } {
  const errors: string[] = [], warnings: string[] = [];
  const err = (m: string) => errors.push(m);
  if (!raw || typeof raw !== 'object') return { theme: null, errors: ['theme.json 不是 JSON 对象'], warnings };
  const m = raw.meta ?? {};
  if (m.version !== THEME_VERSION) err(`meta.version = ${m.version}，引擎只接受 ${THEME_VERSION}`);
  if (m.engine !== THEME_ENGINE) err(`meta.engine = "${m.engine}"，引擎只接受 "${THEME_ENGINE}"`);
  for (const k of ['parameters', 'parts', 'bindings', 'expressions']) if (!raw[k]) err(`缺少 ${k}`);
  if (errors.length) return { theme: null, errors, warnings };
  const t = raw as Theme;

  const params = new Map<string, ParamDef>();
  for (const p of t.parameters) {
    if (params.has(p.name)) err(`参数重名：${p.name}`);
    if (!(p.min <= p.neutral && p.neutral <= p.max)) err(`参数 ${p.name} 的 neutral 不在 [min, max] 内`);
    params.set(p.name, p);
  }
  const allParams = new Set(params.keys());
  for (const d of t.derived ?? []) {
    for (const o of d.of) { const n = typeof o === 'string' ? o : o.param; if (!allParams.has(n)) err(`派生参数 ${d.name} 引用了不存在的参数 ${n}`); }
    if (allParams.has(d.name)) err(`派生参数重名：${d.name}`);
    allParams.add(d.name);
  }
  const parts = new Map<string, PartDef>();
  for (const p of t.parts) { if (parts.has(p.id)) err(`部件重名：${p.id}`); parts.set(p.id, p); }
  for (const p of t.parts) {
    if (p.parent && !parts.has(p.parent)) err(`部件 ${p.id} 的 parent ${p.parent} 不存在`);
    if (p.clip && partType(parts.get(p.clip) ?? ({} as PartDef)) !== 'mask') err(`部件 ${p.id} 的 clip ${p.clip} 不是遮罩部件`);
    if (p.follow && partType(parts.get(p.follow.mask) ?? ({} as PartDef)) !== 'mask') err(`部件 ${p.id} 跟随的 ${p.follow.mask} 不是遮罩部件`);
    const ty = partType(p);
    if (ty === 'image' && !p.place) err(`部件 ${p.id} 缺少 place`);
    if (ty === 'frames') for (const [k, f] of Object.entries(p.frames ?? {})) if (typeof f === 'string' ? !p.place : !f.place) err(`部件 ${p.id} 的帧 ${k} 缺少 place`);
    if (ty === 'mask') {
      if (!p.columns || !p.shapes || !p.base || !p.shapes[p.base]) err(`遮罩 ${p.id} 需要 columns、shapes 和 base`);
      else for (const [k, s] of Object.entries(p.shapes)) if (s.top.length !== p.columns.n || s.bot.length !== p.columns.n) err(`遮罩 ${p.id} 的形状 ${k} 列数不是 ${p.columns.n}`);
    }
    // 父链不能成环
    const seen = new Set<string>(); let q: PartDef | undefined = p;
    while (q?.parent) { if (seen.has(q.id)) { err(`部件 ${p.id} 的父链成环`); break; } seen.add(q.id); q = parts.get(q.parent); }
  }
  const locked = (id: string) => { let q = parts.get(id); while (q) { if (q.locked) return q.id; q = q.parent ? parts.get(q.parent) : undefined; } return null; };
  t.bindings.forEach((b, i) => {
    const tag = `绑定 #${i}（${b.param} → ${b.prop}）`;
    if (!allParams.has(b.param)) err(`${tag}：参数不存在`);
    const ps = bindingParts(b);
    if (!ps.length) err(`${tag}：没有指定部件`);
    for (const id of ps) {
      const p = parts.get(id);
      if (!p) { err(`${tag}：部件 ${id} 不存在`); continue; }
      const lk = locked(id);
      if (lk && b.prop !== 'alpha' && b.prop !== 'frame') err(`${tag}：部件 ${id} 属于锁定部件 ${lk}，不允许移动`);
      if (b.prop === 'shape' && (partType(p) !== 'mask' || !b.key || !p.shapes?.[b.key])) err(`${tag}：形状 ${b.key} 不在遮罩 ${id} 里`);
      if (b.prop === 'frame' && partType(p) !== 'frames') err(`${tag}：部件 ${id} 没有 frames`);
      if (b.prop === 'frame') for (const v of [...(b.map ?? []), ...(b.curve ?? []).map((c) => c[1])]) if (typeof v === 'string' && !p.frames?.[v]) err(`${tag}：帧 ${v} 不在部件 ${id} 里`);
    }
    if (b.prop !== 'frame' && !b.curve && b.scale === undefined) err(`${tag}：需要 curve 或 scale`);
  });
  for (const [name, e] of Object.entries(t.expressions)) for (const [lv, l] of Object.entries(e.levels ?? {})) for (const [pn, v] of Object.entries(l.params ?? {})) {
    const p = params.get(pn);
    if (!p) err(`表情 ${name}/${lv}：参数 ${pn} 不存在`);
    else if (v < p.min || v > p.max) err(`表情 ${name}/${lv}：${pn}=${v} 超出 [${p.min}, ${p.max}]`);
  }
  for (const [name, mo] of Object.entries(t.motions ?? {})) for (const pn of Object.keys(mo.keys)) if (!params.has(pn)) err(`动作 ${name}：参数 ${pn} 不存在`);
  for (const [name, e] of Object.entries(t.expressions)) for (const mo of e.motions ?? []) if (!t.motions?.[mo]) err(`表情 ${name}：动作 ${mo} 不存在`);
  for (const b of t.behaviors ?? []) if (!params.has(b.param)) err(`驱动器 ${b.id}：参数 ${b.param} 不存在`);
  for (const [c, d] of Object.entries(t.commands ?? {})) {
    if (d.expression && !t.expressions[d.expression]) err(`指令 ${c}：表情 ${d.expression} 不存在`);
    if (d.behavior && !(t.behaviors ?? []).some((b) => b.id === d.behavior)) err(`指令 ${c}：驱动器 ${d.behavior} 不存在`);
    if (d.motion && !t.motions?.[d.motion]) err(`指令 ${c}：动作 ${d.motion} 不存在`);
  }
  return { theme: errors.length ? null : t, errors, warnings };
}

/** theme 引用的全部图片。 */
export function referencedImages(t: Theme): string[] {
  const s = new Set<string>();
  for (const p of t.parts) { if (p.image) s.add(p.image); for (const f of Object.values(p.frames ?? {})) s.add(frameImage(f)); }
  return [...s];
}
