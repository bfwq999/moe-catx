// 校验 themes/ 下全部主题：与引擎加载时用同一份校验代码（src/engine/schema.ts），
// 并检查引用的 PNG 是否都在主题目录下。
// 用法：node tests/validate.mjs [主题 id...]   （不带参数则校验全部）
import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const THEMES = path.resolve(here, '..', '..', 'themes');

if (!process.features.typescript && !process.execArgv.includes('--experimental-strip-types')) {
  const r = spawnSync(process.execPath, ['--experimental-strip-types', '--no-warnings',
    ...process.argv.slice(1)], { stdio: 'inherit' });
  process.exit(r.status ?? 1);
}
const { validate, referencedImages } = await import('../src/engine/schema.ts');

const wanted = process.argv.slice(2);
const ids = fs.readdirSync(THEMES, { withFileTypes: true })
  .filter((d) => d.isDirectory() && !d.name.startsWith('_') && !d.name.startsWith('.'))
  .map((d) => d.name).sort()
  .filter((id) => !wanted.length || wanted.includes(id));

if (!ids.length) {
  console.log('✗ 没有可校验的主题（themes/ 下无主题目录）');
  process.exit(1);
}

let bad = 0;
for (const id of ids) {
  const dir = path.join(THEMES, id);
  const file = path.join(dir, 'theme.json');
  if (!fs.existsSync(file)) { console.log(`✗ ${id}：缺少 theme.json`); bad++; continue; }
  let raw;
  try { raw = JSON.parse(fs.readFileSync(file, 'utf8')); }
  catch (e) { console.log(`✗ ${id}：theme.json 解析失败 ${e}`); bad++; continue; }

  const { theme, errors, warnings } = validate(raw);
  for (const w of warnings) console.log(`! ${id}: ${w}`);
  for (const e of errors) console.log(`✗ ${id}: ${e}`);
  if (!theme) { console.log(`✗ ${id}：主题不合法（${errors.length} 个错误）`); bad++; continue; }

  const files = referencedImages(theme);
  const missing = files.filter((f) => !fs.existsSync(path.join(dir, f)));
  for (const f of missing) console.log(`✗ ${id}: 缺素材 ${f}`);
  // 目录里存在但未被主题引用的素材同样视为不合法（与打包自校验同一口径）
  const walk = (d, rel = '') => fs.readdirSync(d, { withFileTypes: true }).flatMap((e) =>
    e.isDirectory() ? walk(path.join(d, e.name), rel + e.name + '/')
      : (e.name.toLowerCase().endsWith('.png') ? [rel + e.name] : []));
  const onDisk = walk(dir);
  const unused = onDisk.filter((f) => !files.includes(f));
  for (const f of unused) console.log(`✗ ${id}: 存在未被引用的素材 ${f}`);

  const ok = !errors.length && !missing.length && !unused.length;
  console.log(`${ok ? 'PASS' : 'FAIL'} ${id}（${theme.meta.name}）：${theme.parameters.length} 个参数，` +
    `${theme.parts.length} 个部件，${theme.bindings.length} 条绑定，` +
    `${Object.keys(theme.expressions).length} 个表情，引用 ${files.length} 张 PNG` +
    (missing.length ? `，缺 ${missing.length} 张` : '') +
    (unused.length ? `，多 ${unused.length} 张` : ''));
  if (!ok) bad++;
}

console.log(`\n合计 ${ids.length} 个主题，通过 ${ids.length - bad}，失败 ${bad}`);
process.exit(bad ? 1 : 0);
