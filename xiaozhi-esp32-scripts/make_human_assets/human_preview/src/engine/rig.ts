// 运行时：参数补间、表情、动作、驱动器、指令、派生参数。与角色无关，全部数值来自 theme。
import type { Theme, ParamDef, ExpressionDef, BehaviorDef, CommandDef } from './schema';

const smooth = (x: number) => { const t = Math.min(1, Math.max(0, x)); return t * t * (3 - 2 * t); };
const clamp = (v: number, a: number, b: number) => Math.min(b, Math.max(a, v));

class Tween {
  from: number; to: number; t0 = -Infinity; dur = 0; discrete: boolean;
  constructor(v: number, discrete = false) { this.from = this.to = v; this.discrete = discrete; }
  at(now: number) {
    if (now < this.t0) return this.from;
    if (this.discrete || this.dur <= 0) return this.to;
    return this.from + (this.to - this.from) * smooth((now - this.t0) / this.dur);
  }
  set(now: number, to: number, dur: number, delay = 0) { this.from = this.at(now); this.to = to; this.t0 = now + delay; this.dur = dur; }
  jump(v: number) { this.from = this.to = v; this.t0 = -Infinity; }
}

function mulberry32(seed: number) {
  return () => { seed |= 0; seed = (seed + 0x6d2b79f5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
}

/** 动作关键帧：[[时间 ms, 值]…] 线性插值。 */
function keyAt(keys: [number, number][], t: number) {
  if (t <= keys[0][0]) return keys[0][1];
  for (let i = 1; i < keys.length; i++) if (t <= keys[i][0]) {
    const [t0, v0] = keys[i - 1], [t1, v1] = keys[i];
    return v0 + ((v1 - v0) * (t - t0)) / Math.max(1e-6, t1 - t0);
  }
  return keys[keys.length - 1][1];
}

interface BehaviorState { def: BehaviorDef; active: boolean; next: number; t0: number; value: number | null; seq: number; env: number; peak: number; band: number; lastSwitch: number; end: number }

export class Rig {
  now = 0;
  readonly defs = new Map<string, ParamDef>();
  private tw = new Map<string, Tween>();
  private motions: { name: string; t0: number }[] = [];
  private behaviors: BehaviorState[] = [];
  private rand = mulberry32(20261018);
  active: { name: string; level: string; t0: number; out: boolean } | null = null;
  autoReturn = false;
  /** 手动拖动的参数（覆盖表情）。 */
  manual = new Map<string, number>();

  constructor(readonly theme: Theme) {
    for (const p of theme.parameters) { this.defs.set(p.name, p); this.tw.set(p.name, new Tween(p.neutral, !!p.discrete)); }
    for (const b of theme.behaviors ?? []) {
      this.behaviors.push({ def: b, active: b.type === 'pulse' && b.enabled !== false, next: 0, t0: -Infinity, value: null, seq: 0, env: 0, peak: 0, band: -1, lastSwitch: -Infinity, end: Infinity });
    }
    for (const b of this.behaviors) if (b.def.type === 'pulse') this.schedule(b);
  }

  private expr(): ExpressionDef | null { return this.active && !this.active.out ? this.theme.expressions[this.active.name] : null; }

  /** 驱动器当前配置：theme 里的定义 + 当前表情的改写。 */
  private cfg(b: BehaviorState): Record<string, any> | null {
    const o = this.expr()?.behaviors?.[b.def.id];
    if (o === false) return null;
    return { ...b.def, ...(o ?? {}) };
  }

  play(name: string, level: string) {
    const e = this.theme.expressions[name], lv = e?.levels[level];
    if (!lv) return;
    const T = e.timing ?? {}, dur = T.in_ms ?? 0, offs = T.group_offset_ms ?? {};
    this.manual.clear();
    for (const [pn, d] of this.defs) {
      const target = lv.params[pn] ?? d.neutral;
      const delay = d.group && offs[d.group] !== undefined ? offs[d.group] : offs.default ?? 0;
      this.tw.get(pn)!.set(this.now, clamp(target, d.min, d.max), dur, delay);
    }
    this.motions = (e.motions ?? []).map((m) => ({ name: m, t0: this.now }));
    this.active = { name, level, t0: this.now, out: false };
    for (const b of this.behaviors) if (b.def.type === 'pulse') this.schedule(b);
  }

  reset(ms?: number) {
    const dur = ms ?? (this.active ? this.theme.expressions[this.active.name]?.timing?.out_ms ?? 0 : 0);
    this.manual.clear();
    for (const [pn, d] of this.defs) this.tw.get(pn)!.set(this.now, d.neutral, dur);
    this.motions = [];
    if (this.active) this.active.out = true;
  }

  playMotion(name: string) { if (this.theme.motions?.[name]) this.motions.push({ name, t0: this.now }); }

  command(name: string) {
    const c: CommandDef | undefined = this.theme.commands?.[name];
    if (!c) return false;
    if (c.expression) this.play(c.expression, c.level ?? Object.keys(this.theme.expressions[c.expression].levels).pop()!);
    if (c.motion) this.playMotion(c.motion);
    if (c.behavior) { const b = this.behaviors.find((x) => x.def.id === c.behavior); if (b) (c.action === 'stop' ? this.stopBehavior(b) : this.startBehavior(b)); }
    return true;
  }

  startBehavior(b: BehaviorState | string) {
    const s = typeof b === 'string' ? this.behaviors.find((x) => x.def.id === b) : b;
    if (!s) return;
    const c = this.cfg(s) ?? s.def;
    s.active = true; s.seq = 0; s.next = this.now; s.env = 0; s.peak = 0; s.band = -1;
    s.end = c.duration_ms ? this.now + (c.duration_ms as number) : Infinity;
  }
  stopBehavior(b: BehaviorState | string) {
    const s = typeof b === 'string' ? this.behaviors.find((x) => x.def.id === b) : b;
    if (s) { s.active = false; s.value = null; }
  }
  /** 开关常驻驱动器（如自动眨眼）。 */
  setEnabled(id: string, on: boolean) { const b = this.behaviors.find((x) => x.def.id === id); if (b) { b.active = on; if (on) this.schedule(b); else b.next = Infinity; } }
  behaviorIds() { return this.behaviors.map((b) => b.def); }
  isActive(id: string) { return !!this.behaviors.find((x) => x.def.id === id)?.active; }
  trigger(id: string) { const b = this.behaviors.find((x) => x.def.id === id); if (b) { b.t0 = this.now; this.schedule(b); } }

  private schedule(b: BehaviorState) {
    const c = this.cfg(b);
    if (!c || !c.interval_ms) { b.next = Infinity; return; }
    const [lo, hi] = c.interval_ms as [number, number];
    b.next = this.now + lo + (hi - lo) * this.rand();
  }

  /** 音频能量（RMS 原始值）喂给 audio 驱动器。 */
  feedAudio(rms: number, dt: number) {
    for (const b of this.behaviors) {
      if (b.def.type !== 'audio' || !b.active) continue;
      const c = this.cfg(b) ?? b.def as Record<string, any>;
      const E = c.envelope ?? {}, k = rms > b.env ? E.attack_ms : E.release_ms;
      b.env += (rms - b.env) * (k ? 1 - Math.exp(-dt / k) : 1);
      b.peak = Math.max(b.env, b.peak * Math.exp(-dt / 4000), 1e-4);
      // 连续开合映射（声明显式 rms_min/rms_max）：绝对 RMS → 参数 [min,max]（与设备端对齐）。
      if (c.rms_max > c.rms_min) {
        const open = clamp((b.env - c.rms_min) / (c.rms_max - c.rms_min), 0, 1);
        const d = this.defs.get(b.def.param);
        const lo = d?.min ?? 0, hi = d?.max ?? 1;
        b.value = lo + open * (hi - lo);
        continue;
      }
      // 兼容回退：离散 bands（按峰值归一化选档）。
      const e = b.env / b.peak, bands: any[] = c.bands ?? [];
      let cand = -1;
      bands.forEach((x, i) => { if ((x.energy_lt !== undefined && e < x.energy_lt) || (x.energy_ge !== undefined && e >= x.energy_ge)) cand = i; });
      const cur = bands[b.band];
      if (cur?.hysteresis && e >= cur.hysteresis[0] && e < cur.hysteresis[1] && cand <= b.band) cand = b.band;
      if (cand < 0 || cand === b.band || this.now - b.lastSwitch < (c.min_switch_ms ?? 0)) continue;
      b.band = cand; b.lastSwitch = this.now; b.value = bands[cand].value;
    }
  }

  setManual(name: string, v: number) { this.manual.set(name, v); }

  /** 推进时间并算出全部参数（含派生参数）。 */
  update(dt: number): Map<string, number> {
    this.now += dt;
    const now = this.now;
    if (this.active && !this.active.out && this.autoReturn) {
      const T = this.theme.expressions[this.active.name].timing ?? {};
      if (T.hold_ms !== undefined && now >= this.active.t0 + (T.in_ms ?? 0) + T.hold_ms) this.reset();
    }
    const v = new Map<string, number>();
    for (const [pn, tw] of this.tw) v.set(pn, tw.at(now));
    // 动作：叠加在参数上
    this.motions = this.motions.filter((m) => {
      const mo = this.theme.motions![m.name];
      const len = Math.max(...Object.values(mo.keys).map((k) => k[k.length - 1][0]));
      let t = now - m.t0;
      if (!mo.loop && t > len) return false;
      if (mo.loop && len > 0) t %= len;
      for (const [pn, keys] of Object.entries(mo.keys)) v.set(pn, (v.get(pn) ?? 0) + keyAt(keys, t));
      return true;
    });
    // 驱动器
    for (const b of this.behaviors) {
      const c = this.cfg(b);
      if (b.def.type === 'pulse') {
        if (c && b.active && now >= b.next) { b.t0 = now; this.schedule(b); }
        const dur = (c?.dur_ms as number) ?? (b.def.dur_ms as number) ?? 0;
        const ph = (now - b.t0) / Math.max(1, dur), rise = (c?.rise as number) ?? 0.5;
        const p = ph < 0 || ph > 1 ? 0 : smooth(ph < rise ? ph / rise : 1 - (ph - rise) / (1 - rise));
        v.set(b.def.param, Math.max(v.get(b.def.param) ?? 0, p));
        continue;
      }
      if (!b.active) continue;
      if (now >= b.end) { this.stopBehavior(b); continue; }
      if (b.def.type === 'sequence' && c && now >= b.next) {
        const seq = c.sequence as number[], hold = (c.hold_ms ?? { min: 0, max: 0 }) as { min: number; max: number };
        const val = seq[b.seq % seq.length]; b.seq++;
        b.value = val;
        const idle = (c.idle_values as number[] | undefined)?.includes(val);
        b.next = now + (idle && c.idle_hold_ms !== undefined ? (c.idle_hold_ms as number) : hold.min + (hold.max - hold.min) * this.rand());
      }
      if (b.value !== null) v.set(b.def.param, b.value);
    }
    for (const [pn, val] of this.manual) v.set(pn, val);
    // 限幅
    for (const [pn, d] of this.defs) v.set(pn, clamp(v.get(pn)!, d.min, d.max));
    // 派生参数
    for (const d of this.theme.derived ?? []) {
      const xs = d.of.map((o) => (typeof o === 'string' ? v.get(o)! : o.invert ? 1 - v.get(o.param)! : v.get(o.param)!));
      v.set(d.name, d.op === 'mul' ? xs.reduce((a, b) => a * b, 1) : d.op === 'add' ? xs.reduce((a, b) => a + b, 0) : d.op === 'min' ? Math.min(...xs) : Math.max(...xs));
    }
    return v;
  }
}
