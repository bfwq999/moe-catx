// blink_mid_ts.mjs — TS 引擎眨眼中间帧导出（对照 C 侧复现帧）
// 用法：node --experimental-transform-types blink_mid_ts.mjs /tmp/ts_blink
import { createCanvas, Image as CImage } from '@napi-rs/canvas';
import { writeFileSync, mkdirSync } from 'node:fs';
import path from 'node:path';

class FImage extends CImage {
  set src(v) {
    const p = typeof v === 'string' && v.startsWith('file://') ? new URL(v).pathname : v;
    super.src = p;
  }
  get naturalWidth() { return this.width; }
}
globalThis.Image = FImage;
globalThis.document = { createElement: () => createCanvas(8, 8) };

const here = '/home/leiyf/esp/xiaozhi-esp32-event-xiaozhi/xiaozhi-esp32-scripts/make_human_assets/human_preview';
const themeDir = path.join(here, '..', 'themes', 'paopao');
const base = 'file://' + themeDir + '/';
const { Rig } = await import('/tmp/eng/rig.mjs');
const { Renderer } = await import('/tmp/eng/render.mjs');
const fs = await import('node:fs');
const theme = JSON.parse(fs.readFileSync(path.join(themeDir, 'theme.json'), 'utf8'));

const rig = new Rig(theme);
rig.setEnabled('blink', true);   // 眨眼开启（与运行时一致）
const renderer = new Renderer(theme, base);
await renderer.load();

const outDir = process.argv[2] || '/tmp/ts_blink';
mkdirSync(outDir, { recursive: true });
const canvas = createCanvas(360, 360);
const ctx = canvas.getContext('2d');

// 播 WRONGED 并在眨眼脉冲中段（Blink≈0.4~0.7）抓帧
rig.reset();
rig.play('WRONGED', 'H');
let exported = 0;
for (let i = 0; i < 2000 && exported < 2; ++i) {
  const v = rig.update(33);
  renderer.render(ctx, v, rig.now);
  const b = (typeof v.get === 'function' ? v.get('Blink') : v.Blink) ?? 0;
  if (b > 0.05) { // 放宽阈值并打印
    writeFileSync(path.join(outDir, `mid_${i}.png`), canvas.toBuffer('image/png'));
    console.log(`导出 blink=${b.toFixed(2)} @${i}`);
    ++exported;
    // 跳过相邻帧避免导出重复
    for (let k = 0; k < 40; ++k) { const vv = rig.update(33); renderer.render(ctx, vv, rig.now); }
  }
}
console.log('done');
