/**
 * ai 域静态扫描单测（owner 20261102_moecat-ai，tasks.md T4；镜像 __tests__/sleep/static-scan.test.ts 口径）。
 * 覆盖：
 *  AC-24 全域零网络原语 / 帧结构字面量 / 通道类型字面量（上行只经统一请求封装）；
 *  AC-25 全域零色值字面量、零用户可见文案字面量（文案只在 locales，色值只在 theme/values）；
 *  AC-26/AC-14 全域零语言分区写调用（方言可见性只读语言分区）；
 *  AC-24 页面/组件文件（.tsx）零定时器 / 零分区直写（登记模块 state.ts / events.ts / index.ts 豁免 store.write）。
 */
import * as fs from 'fs';
import * as os from 'os';
import * as path from 'path';

const AI_DIR = path.resolve(process.cwd(), 'src/moecat/ai');
/** 登记模块（store.write 唯一写入口所在；quickstart S-3 同款豁免口径） */
const REGISTRATION_MODULES = /\/(state|events|index)\.ts$/;

function listAiSourceFiles(): string[] {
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
  walk(AI_DIR);
  return out.sort();
}

/** 去除块注释与行注释（避免注释里的口径说明误报；sleep-scan 同款） */
function stripComments(text: string): string {
  return text
    .replace(/\/\*[\s\S]*?\*\//g, '')
    .replace(/(^|[^:])\/\/[^\n]*/g, '$1');
}

const AI_FILES = listAiSourceFiles();

/** AC-24：网络原语 / 帧结构 / 通道类型字面量（全域任何文件命中 = 0；统一请求封装调用不在其列） */
const FORBIDDEN_NETWORK = /WebSocket|\bfetch\s*\(|t:\s*'evt'|PushFrame|createChannel|'net'|"net"|'sim'|"sim"/;

/** AC-24：页面/组件文件追加禁令（定时器 / 分区直写；登记模块豁免 store.write） */
const PAGE_FORBIDDEN = /setInterval|setTimeout|store\.write\s*\(/;

/** AC-26/AC-14：语言分区写调用（全域命中 = 0） */
const LANGUAGE_WRITE = /write\s*\(\s*['"]language/;

/** AC-30（20261111_device-switch-online）：全域零定时器 / 零轮询（含登记模块——在线沿收集器只走事件沿驱动） */
const TIMER_OR_POLL = /setInterval|setTimeout|poll/;

describe('20261102_moecat-ai static scan (AC-24/AC-25/AC-26/AC-14)', () => {
  test('AC-24 zero network primitives, frame literals, channel-type literals anywhere in the ai domain', () => {
    expect(AI_FILES.length).toBeGreaterThan(0);
    for (const file of AI_FILES) {
      const hits = stripComments(fs.readFileSync(file, 'utf8')).match(new RegExp(FORBIDDEN_NETWORK.source, 'g')) ?? [];
      expect({ file, hits }).toEqual({ file, hits: [] });
    }
  });

  test('AC-25 zero color literals in the whole ai domain (token single source)', () => {
    for (const file of AI_FILES) {
      const text = stripComments(fs.readFileSync(file, 'utf8'));
      const hex = text.match(/#[0-9a-fA-F]{3,8}\b/g) ?? [];
      const rgba = text.match(/rgba?\s*\(/g) ?? [];
      expect({ file, hits: [...hex, ...rgba] }).toEqual({ file, hits: [] });
    }
  });

  test('AC-25 zero user-visible copy literals in the whole ai domain (copy lives only in locales)', () => {
    for (const file of AI_FILES) {
      const text = stripComments(fs.readFileSync(file, 'utf8'));
      const hits = text.match(/(['"`])[^'"`\n]*[\u4e00-\u9fff][^'"`\n]*\1/g) ?? [];
      expect({ file, hits }).toEqual({ file, hits: [] });
    }
  });

  test('AC-26/AC-14 zero language-partition write calls anywhere in the ai domain (dialect visibility reads only)', () => {
    for (const file of AI_FILES) {
      const hits = stripComments(fs.readFileSync(file, 'utf8')).match(new RegExp(LANGUAGE_WRITE.source, 'g')) ?? [];
      expect({ file, hits }).toEqual({ file, hits: [] });
    }
  });

  test('AC-24 page/component files: zero timers and zero partition writes (registration modules exempt for store.write)', () => {
    for (const file of AI_FILES) {
      if (REGISTRATION_MODULES.test(file)) {
        continue; // 登记模块豁免 store.write（唯一写入口所在，INV-3）
      }
      const patterns = [FORBIDDEN_NETWORK, PAGE_FORBIDDEN];
      const hits = patterns.flatMap((p) => stripComments(fs.readFileSync(file, 'utf8')).match(new RegExp(p.source, 'g')) ?? []);
      expect({ file, hits }).toEqual({ file, hits: [] });
    }
  });

  test('AC-30 zero timers and zero polling anywhere in the ai domain (registration modules included)', () => {
    expect(AI_FILES.length).toBeGreaterThan(0);
    for (const file of AI_FILES) {
      // 登记模块同样受检（PAGE_FORBIDDEN 只覆盖页面/组件文件；在线沿收集器居 events.ts，须全域扫）
      const hits = stripComments(fs.readFileSync(file, 'utf8')).match(new RegExp(TIMER_OR_POLL.source, 'g')) ?? [];
      expect({ file, hits }).toEqual({ file, hits: [] });
    }
  });

  test('scanner mutation self-check: planted literals are caught (scanner never vacuously green)', () => {
    const target = path.join(os.tmpdir(), '__scan_probe__.ts'); // 置于 tmpdir，避免被 src/moecat 其它静态扫描误命中
    fs.writeFileSync(target, "export const probe = { c: '#0a0d18', s: '中文', w: \"write('language'\" };\n");
    try {
      const text = stripComments(fs.readFileSync(target, 'utf8'));
      expect((text.match(/#[0-9a-fA-F]{3,8}\b/g) ?? []).length).toBeGreaterThan(0);
      expect((text.match(/(['"`])[^'"`\n]*[\u4e00-\u9fff][^'"`\n]*\1/g) ?? []).length).toBeGreaterThan(0);
      expect((text.match(new RegExp(LANGUAGE_WRITE.source, 'g')) ?? []).length).toBeGreaterThan(0);
    } finally {
      fs.unlinkSync(target);
    }
  });
});
