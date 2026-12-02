// 数字人主题预览器：加载 ../themes/<主题>/theme.json → 校验 → 加载 PNG → Rig + Renderer。
// 页面只做通用 UI：主题下拉、按 theme 里的名字生成表情 / 指令 / 驱动器按钮和参数滑杆。
import './style.css';
import { validate, type Theme } from './engine/schema';
import { Rig } from './engine/rig';
import { Renderer } from './engine/render';

const $ = <T extends HTMLElement>(sel: string) => document.querySelector(sel) as T;
const el = (tag: string, attrs: Record<string, string> = {}, text = '') => {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v);
  if (text) e.textContent = text;
  return e;
};

interface ThemeInfo { id: string; name: string; version: number | null; engine: string | null }

const app = $('#app');
app.innerHTML = `
  <header><h1>数字人预览</h1><span id="themeName"></span>
    <label class="file">主题
      <select id="themeSel"></select>
    </label>
  </header>
  <main>
    <section class="stage">
      <div class="screen" id="screen"><canvas id="cv" width="720" height="720"></canvas></div>
      <div class="row">
        <label><input type="checkbox" id="round" checked> 圆屏遮罩</label>
        <span id="pulses"></span>
        <label><input type="checkbox" id="auto"> 按 timing 自动回中性</label>
      </div>
      <div class="row" id="actions"><button id="neutral">回到中性</button></div>
      <div id="status" class="status"></div>
      <div id="msgs" class="msgs"></div>
    </section>
    <section class="panel">
      <h2>表情 <small>theme.json · expressions</small></h2><div id="exprs" class="presets"></div>
      <h2>指令 <small>commands（设备事件）</small></h2><div id="cmds" class="shapes"></div>
      <h2>参数 <small>parameters · 灰色＝没有绑定任何部件</small></h2><div id="params" class="params"></div>
    </section>
  </main>`;

const cv = $<HTMLCanvasElement>('#cv'), ctx = cv.getContext('2d')!;
let rig: Rig | null = null, ren: Renderer | null = null, last: Map<string, number> | null = null;
let activeBtn: HTMLElement | null = null;
const sliders: { input: HTMLInputElement; out: HTMLElement; name: string }[] = [];
let dragging = '';
const holds = new Map<string, boolean>();

function showMsgs(errors: string[], warnings: string[] = []) {
  const box = $('#msgs');
  box.innerHTML = '';
  for (const e of errors) box.append(el('div', { class: 'err' }, '✗ ' + e));
  for (const w of warnings) box.append(el('div', { class: 'warn' }, '! ' + w));
}

/** 主题列表：由 vite 中间件提供（见 vite.config.ts 的 /__themes）。 */
async function loadThemes(): Promise<ThemeInfo[]> {
  try {
    const r = await fetch('__themes');
    const j = await r.json();
    return (j.themes ?? []) as ThemeInfo[];
  } catch (e) {
    showMsgs([`主题列表加载失败：${e}`]);
    return [];
  }
}

async function boot(id: string) {
  rig = null; ren = null;
  let raw: unknown;
  try {
    raw = await (await fetch(`${id}/theme.json`)).json();
  } catch (e) {
    showMsgs([`主题 ${id} 加载失败：${e}`]);
    (window as any).preview3 = { ready: true, errors: [`主题 ${id} 加载失败`] };
    return;
  }
  // 素材路径相对 theme.json 所在位置
  const base = new URL(`${id}/`, location.href).href;

  const { theme, errors, warnings } = validate(raw);
  showMsgs(errors, warnings);
  if (!theme) {
    $('#themeName').textContent = 'theme.json 不合法，引擎拒绝加载';
    (window as any).preview3 = { errors, ready: true };
    return;
  }
  const r = new Renderer(theme, base);
  await r.load();
  if (r.missing.length) showMsgs(r.missing.map((f) => `素材加载失败：${f}`), warnings);
  rig = new Rig(theme); ren = r;
  document.title = `${theme.meta.name} · 数字人预览`;
  $('#themeName').textContent =
    `${theme.meta.name} · ${theme.parameters.length} 个参数 · ${theme.parts.length} 个部件 · ` +
    `${theme.bindings.length} 条绑定 · ${Object.keys(theme.expressions).length} 个表情`;
  buildPanel(theme);
  syncToggles();
  (window as any).preview3 = { theme, rig, renderer: ren, canvas: cv, step, ready: true, errors: [] };
}

function buildPanel(t: Theme) {
  const ex = $('#exprs'); ex.innerHTML = '';
  for (const [name, e] of Object.entries(t.expressions)) {
    const row = el('div', { class: 'preset' });
    row.append(el('span', { class: 'pname' }, name));
    for (const lv of Object.keys(e.levels)) {
      const b = el('button', {}, lv);
      b.onclick = () => { rig!.play(name, lv); mark(b); };
      row.append(b);
    }
    ex.append(row);
  }
  const cm = $('#cmds'); cm.innerHTML = '';
  for (const c of Object.keys(t.commands ?? {})) {
    const b = el('button', {}, c);
    b.onclick = () => { rig!.command(c); mark(b); };
    cm.append(b);
  }
  const pu = $('#pulses'); pu.innerHTML = '';
  const ac = $('#actions'); ac.querySelectorAll('.bh').forEach((x) => x.remove());
  for (const b of t.behaviors ?? []) {
    if (b.type === 'pulse') {
      const lab = el('label'), cb = el('input', { type: 'checkbox' }) as HTMLInputElement;
      cb.checked = b.enabled !== false;
      cb.onchange = () => rig!.setEnabled(b.id, cb.checked);
      lab.append(cb, ` 自动 ${b.id}`);
      const hl = el('label'), hc = el('input', { type: 'checkbox' }) as HTMLInputElement;
      hc.onchange = () => { holds.set(b.param, hc.checked); if (!hc.checked) rig!.manual.delete(b.param); };
      hl.append(hc, ` 保持 ${b.param}=1`);
      pu.append(lab, hl);
      const once = el('button', { class: 'bh' }, `${b.id} 一次`);
      once.onclick = () => rig!.trigger(b.id);
      ac.append(once);
    } else if (b.type === 'sequence') {
      const s = el('button', { class: 'bh' }, `开始 ${b.id}`), p = el('button', { class: 'bh' }, `停止 ${b.id}`);
      s.onclick = () => rig!.startBehavior(b.id); p.onclick = () => rig!.stopBehavior(b.id);
      ac.append(s, p);
    } else if (b.type === 'audio') {
      const lab = el('label', { class: 'file bh' }, `音频 → ${b.id}`), inp = el('input', { type: 'file', accept: 'audio/*' }) as HTMLInputElement;
      inp.onchange = () => playAudio(inp.files?.[0], b.id);
      lab.append(inp); ac.append(lab);
    }
  }
  const pa = $('#params'); pa.innerHTML = ''; sliders.length = 0;
  for (const p of t.parameters) {
    const row = el('label', { class: 'param' });
    if (!ren!.drives.has(p.name)) { row.classList.add('off'); row.title = '没有绑定驱动这个参数'; }
    const input = el('input', {
      type: 'range', min: String(p.min), max: String(p.max),
      step: p.discrete ? '1' : String((p.max - p.min) / 200 || 0.01), value: String(p.neutral),
    }) as HTMLInputElement;
    const out = el('output', {}, '');
    input.oninput = () => rig!.setManual(p.name, Number(input.value));
    input.onpointerdown = () => { dragging = p.name; };
    input.onpointerup = () => { dragging = ''; };
    row.append(el('span', { class: 'pn' }, p.name), input, out);
    pa.append(row);
    sliders.push({ input, out, name: p.name });
  }
}

function mark(b: HTMLElement) { activeBtn?.classList.remove('on'); activeBtn = b; b.classList.add('on'); }

function syncToggles() {
  if (!rig) return;
  rig.autoReturn = $<HTMLInputElement>('#auto').checked;
  $('#screen').classList.toggle('round', $<HTMLInputElement>('#round').checked);
}
for (const id of ['#auto', '#round']) $(id).addEventListener('change', syncToggles);
$('#neutral').onclick = () => { rig?.reset(); activeBtn?.classList.remove('on'); };

let audioEl: HTMLAudioElement | null = null, analyser: AnalyserNode | null = null, buf: Float32Array | null = null;
async function playAudio(f: File | undefined, id: string) {
  if (!f || !rig) return;
  audioEl?.pause();
  audioEl = new Audio(URL.createObjectURL(f));
  const ac = new AudioContext(), src = ac.createMediaElementSource(audioEl);
  analyser = ac.createAnalyser(); analyser.fftSize = 1024; buf = new Float32Array(analyser.fftSize);
  src.connect(analyser); analyser.connect(ac.destination);
  audioEl.onended = () => rig?.stopBehavior(id);
  await audioEl.play();
  rig.startBehavior(id);
}

function step(ms: number) {
  if (!rig || !ren) return null;
  if (analyser && buf && audioEl && !audioEl.paused) {
    analyser.getFloatTimeDomainData(buf as Float32Array<ArrayBuffer>);
    let s = 0; for (const v of buf) s += v * v;
    rig.feedAudio(Math.sqrt(s / buf.length), ms);
  }
  for (const [pn, on] of holds) if (on) rig.setManual(pn, 1);
  last = rig.update(ms);
  ren.render(ctx, last, rig.now);
  return last;
}

let prev = performance.now(), uiTick = 0;
function loop(t: number) {
  const dt = Math.min(100, t - prev); prev = t;
  if (!(window as any).preview3?.paused) step(dt);
  if (last && rig && ++uiTick % 4 === 0) {
    for (const s of sliders) {
      const v = last.get(s.name) ?? 0;
      if (dragging !== s.name) s.input.value = String(v);
      s.out.textContent = v.toFixed(2);
    }
    const a = rig.active;
    const on = (rig.theme.behaviors ?? []).filter((b) => b.type !== 'pulse' && rig!.isActive(b.id)).map((b) => b.id);
    $('#status').textContent =
      `${a ? `${a.name} / ${a.level}${a.out ? '（回中性）' : ''}` : '中性'}${on.length ? ' · 运行中：' + on.join('、') : ''}`;
  }
  requestAnimationFrame(loop);
}
requestAnimationFrame(loop);

// 主题下拉：支持 URL ?theme=<id> 直接定位，缺省取第一个。
(async () => {
  const sel = $<HTMLSelectElement>('#themeSel');
  const themes = await loadThemes();
  for (const t of themes) {
    const o = el('option', { value: t.id },
      t.version === null ? `${t.id}（主题描述不可读）` : `${t.name} · ${t.id}`);
    sel.append(o);
  }
  if (!themes.length) {
    showMsgs(['themes/ 下没有可用主题（需要至少一个含 theme.json 的主题目录）']);
    return;
  }
  const want = new URLSearchParams(location.search).get('theme');
  sel.value = (want && themes.some((t) => t.id === want)) ? want : themes[0].id;
  sel.onchange = () => boot(sel.value);
  (window as any).preview3 = { themes, select: sel, boot, ready: false };
  await boot(sel.value);
})();
