// render_offscreen.mjs — 用 human_preview 真实渲染逻辑（src/engine/rig.ts + render.ts）在 Node 端离线
// 渲染每个表情的稳定帧，导出 BMP，供与 C 引擎侧（export_expr_frames.cc）做像素级 diff。
//
// 仅对浏览器专属全局做最小 polyfill（document / Image / CanvasRenderingContext2D 由 @napi-rs/canvas 提供），
// 合成逻辑完全复用预览器的 render.ts，因此导出的帧 ==「预览器里看到的样子」。
//
// 用法：node --experimental-strip-types tests/render_offscreen.mjs [输出目录]   （默认 /tmp/dh_ts_frames）

import { createCanvas, Image as CImage } from '@napi-rs/canvas';
import { writeFileSync, mkdirSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import path from 'node:path';

// ── 浏览器全局 polyfill ──
class FImage extends CImage {
  set src(v) {
    const p = typeof v === 'string' && v.startsWith('file://') ? new URL(v).pathname : v;
    super.src = p;
  }
  get naturalWidth() { return this.width; }
  get naturalHeight() { return this.height; }
}
globalThis.Image = FImage;
globalThis.document = { createElement: () => createCanvas(8, 8) };

const here = path.dirname(fileURLToPath(import.meta.url));
const THEMES = path.resolve(here, '..', '..', 'themes');
const themeDir = path.join(THEMES, 'paopao');
const base = 'file://' + themeDir + '/';

const { Rig } = await import('/tmp/eng/rig.mjs');
const { Renderer } = await import('/tmp/eng/render.mjs');
const fs = await import('node:fs');
const theme = JSON.parse(fs.readFileSync(path.join(themeDir, 'theme.json'), 'utf8'));

const rig = new Rig(theme);
rig.setEnabled('blink', false); // 像素对比：禁用眨眼脉冲，隔离纯表情/嘴部结构差异
const W = theme.meta.logic_size[0];
const H = theme.meta.logic_size[1];
const renderer = new Renderer(theme, base);
await renderer.load();
if (renderer.missing.length) console.log('⚠ 缺图：', renderer.missing);

const outDir = process.argv[2] || '/tmp/dh_ts_frames';
mkdirSync(outDir, { recursive: true });

function exportBMP(canvas, file) {
  const ctx = canvas.getContext('2d');
  const { width, height } = canvas;
  const data = ctx.getImageData(0, 0, width, height).data;
  const rowBytes = width * 3;
  const pad = (4 - (rowBytes & 3)) & 3;
  const stride = rowBytes + pad;
  const buf = Buffer.alloc(54 + stride * height);
  buf.write('BM', 0);
  buf.writeUInt32LE(54 + stride * height, 2);
  buf.writeUInt32LE(54, 10);
  buf.writeUInt32LE(40, 14);
  buf.writeUInt32LE(width, 18);
  buf.writeUInt32LE(height, 22);
  buf.writeUInt16LE(1, 26);
  buf.writeUInt16LE(24, 28);
  let pos = 54;
  for (let y = height - 1; y >= 0; y--) {           // BMP 自下而上
    for (let x = 0; x < width; x++) {
      const i = (y * width + x) * 4;
      buf[pos++] = data[i + 2]; buf[pos++] = data[i + 1]; buf[pos++] = data[i];
    }
    for (let k = 0; k < pad; k++) buf[pos++] = 0;
  }
  writeFileSync(file, buf);
}

const canvas = createCanvas(W, H);
const ctx = canvas.getContext('2d');

// 中性帧
rig.reset();
for (let i = 0; i < 8; i++) { const v = rig.update(16); renderer.render(ctx, v, rig.now); }
exportBMP(canvas, path.join(outDir, 'NEUTRAL.bmp'));

let n = 0;
for (const name of Object.keys(theme.expressions)) {
  const levels = Object.keys(theme.expressions[name].levels);
  const lvl = levels[levels.length - 1];            // 最强档，对应 C 侧 rig_rule_play(r,name,nullptr)
  rig.reset();
  for (let i = 0; i < 6; i++) rig.update(16);
  rig.play(name, lvl);
  const T = theme.expressions[name].timing ?? {};
  const inMs = T.in_ms ?? 0, holdMs = T.hold_ms ?? 0;
  const settle = inMs + holdMs / 2 + 50;
  const steps = Math.ceil(settle / 16);
  for (let s = 0; s <= steps; s++) { const v = rig.update(16); renderer.render(ctx, v, rig.now); }
  exportBMP(canvas, path.join(outDir, name + '.bmp'));
  console.log('  导出 %-14s lvl=%s 步=%d', name, lvl, steps);
  n++;
}
console.log('预览侧（TS 引擎 rig.ts+render.ts）导出完成：%d 表情 + 中性 = %d 帧 → %s', n, n + 1, outDir);
