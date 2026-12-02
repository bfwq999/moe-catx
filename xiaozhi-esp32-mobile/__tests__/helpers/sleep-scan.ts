/**
 * S 系静态扫描共享实现（owner 20261102_moecat-sleep，quickstart.md §2 口径的机判代码化）。
 * 供 static-scan.test.ts（单测侧）与 MoeCatSleepScreenIT（IT-1 断言⑥）复用；纯只读扫描，无业务依赖。
 * 口径：
 *  S-1 色值字面量：src/moecat/sleep/ 全部文件（去注释后）命中 `#hex` / `rgba?(` = 0（INV-1，本组件无豁免文件）。
 *  S-2 文案字面量：去注释后字符串字面量内中文字符命中 = 0（INV-1，唯一文案出处 locales）。
 *  S-3 页面/组件文件（.tsx）：定时器 / 网络原语 / 通道与帧字面量 / 原型命令名 / 分区直写命中 = 0
 *      （INV-2/INV-3/AC-19）；登记模块 state.ts / index.ts 豁免 setInterval/setTimeout/store.write/PushFrame，
 *      但原型命令名字面量全组件任何文件命中 = 0。
 */
import * as fs from 'fs';
import * as path from 'path';

const SLEEP_DIR = path.resolve(process.cwd(), 'src/moecat/sleep');

/** 递归列出 sleep 域全部源文件（相对工程根路径） */
export function listSleepSourceFiles(): string[] {
  const out: string[] = [];
  const walk = (dir: string): void => {
    for (const name of fs.readdirSync(dir)) {
      const full = path.join(dir, name);
      if (fs.statSync(full).isDirectory()) {
        walk(full);
      } else if (/\.tsx?$/.test(name)) {
        out.push(path.relative(process.cwd(), full));
      }
    }
  };
  walk(SLEEP_DIR);
  return out.sort();
}

/** 去除块注释与行注释（避免注释里的口径说明误报） */
function stripComments(text: string): string {
  return text
    .replace(/\/\*[\s\S]*?\*\//g, '')
    .replace(/(^|[^:])\/\/[^\n]*/g, '$1');
}

/** S-1：色值字面量命中行（`#hex` 与 `rgba?(`；去注释后扫描） */
export function scanColorLiterals(file: string): string[] {
  const text = stripComments(fs.readFileSync(file, 'utf8'));
  const hex = text.match(/#[0-9a-fA-F]{3,8}\b/g) ?? [];
  const rgba = text.match(/rgba?\s*\(/g) ?? [];
  return [...hex, ...rgba];
}

/** S-2：字符串字面量内的中文字符命中行（唯一文案出处 locales/*.ts，sleep 域内 0） */
export function scanCopyLiterals(file: string): string[] {
  const text = stripComments(fs.readFileSync(file, 'utf8'));
  return text.match(/(['"`])[^'"`\n]*[\u4e00-\u9fff][^'"`\n]*\1/g) ?? [];
}

const S3_PAGE_FORBIDDEN =
  /setInterval|setTimeout|WebSocket|\bfetch\s*\(|createChannel|'net'|"net"|'sim'|"sim"|store\.write\s*\(|t:\s*'evt'|PushFrame/;

/** S-3（页面/组件文件 .tsx）：定时器 / 网络原语 / 通道帧字面量 / 分区直写命中行 */
export function scanPageForbidden(file: string): string[] {
  const text = stripComments(fs.readFileSync(file, 'utf8'));
  return text.match(new RegExp(S3_PAGE_FORBIDDEN.source, 'g')) ?? [];
}

const COMMAND_NAMES = /sleep_timer|play_noise|noise_pause|noise_resume|noise_stop|set_sleep_theme/;

/** S-3（全组件）：原型演示命令名字面量命中行（任何文件 0） */
export function scanCommandNameLiterals(file: string): string[] {
  const text = stripComments(fs.readFileSync(file, 'utf8'));
  return text.match(new RegExp(COMMAND_NAMES.source, 'g')) ?? [];
}
