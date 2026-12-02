/**
 * me 域静态扫描单测（owner 20261102_moecat-me，tasks.md T2；镜像 __tests__/ai/static-scan.test.ts 口径）。
 * 覆盖：
 *  AC-9 五屏零用户可见文案字面量（文案只在 locales，统一取用入口 t()/useText()）；
 *  AC-10 五屏零色值字面量（色值只在 theme/values，页面一律 tokens）；
 *  INV-1 零网络原语（退出登录走 moecat-auth signOut 本地契约；⟵DEC-6 破例：保存上行只准经
 *    me/timezone.ts 单点的统一请求封装 comm.request，其余文件零命中——20261114_device-timezone）；
 *  INV-1/F-8 五屏零语言分区直写（切换只经 setLanguage 唯一写入口）；
 *  INV-1 零分区直写（退出登录经 signOut()；⟵INV-3 单点例外：timezone 分区唯一写入口在
 *    me/timezone.ts，其余文件零命中——20261114_device-timezone）。
 */
import * as fs from 'fs';
import * as os from 'os';
import * as path from 'path';

const ME_DIR = path.resolve(process.cwd(), 'src/moecat/me');

function listMeSourceFiles(): string[] {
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
  walk(ME_DIR);
  return out.sort();
}

/** 去除块注释与行注释（避免注释里的口径说明误报；ai/sleep-scan 同款） */
function stripComments(text: string): string {
  return text
    .replace(/\/\*[\s\S]*?\*\//g, '')
    .replace(/(^|[^:])\/\/[^\n]*/g, '$1');
}

const ME_FILES = listMeSourceFiles();

/** INV-1 破例单点（DEC-6 裁定，20261114_device-timezone）：保存上行与 timezone 分区唯一写入口所在文件 */
const INV1_EXCEPTION_FILE = 'src/moecat/me/timezone.ts';

/** INV-1：网络原语 / 帧结构 / 通道类型字面量（me 域零上行请求；comm.request 仅 DEC-6 破例单点放行） */
const FORBIDDEN_NETWORK = /WebSocket|\bfetch\s*\(|comm\.request|XMLHttpRequest|PushFrame|createChannel/;

/** 破例单点内仍禁止的原始网络通道（上行只准经统一请求封装，fetch/WebSocket 等原始原语全域禁） */
const FORBIDDEN_NETWORK_STRICT = /WebSocket|\bfetch\s*\(|XMLHttpRequest|PushFrame|createChannel/;

/** INV-1/AC-5：语言分区直写（唯一写入口 = setLanguage → i18n/index 内部，me 域命中 = 0） */
const LANGUAGE_WRITE = /write\s*\(\s*['"]language/;

/** INV-1/AC-3：任意分区直写（退出登录经 moecat-auth signOut() 契约；store.write 仅破例单点放行；容忍泛型参数 store.write<T>(） */
const STORE_WRITE = /store\.write(?:\s*<[^>(]*>)?\s*\(/;

/** AC-10：色值字面量（tokens 单源） */
const COLOR_LITERAL = /#[0-9a-fA-F]{3,8}\b|rgba?\s*\(/;

/** AC-9：用户可见文案字面量（含 CJK 的字符串字面量；键名字面量为点分小写英文不命中） */
const COPY_LITERAL = /(['"`])[^'"`\n]*[\u4e00-\u9fff][^'"`\n]*\1/g;

describe('20261102_moecat-me static scan (AC-9/AC-10/INV-1)', () => {
  test('AC-9 zero user-visible copy literals in the whole me domain (copy lives only in locales)', () => {
    expect(ME_FILES.length).toBeGreaterThan(0);
    for (const file of ME_FILES) {
      const text = stripComments(fs.readFileSync(file, 'utf8'));
      const hits = text.match(COPY_LITERAL) ?? [];
      expect({ file, hits }).toEqual({ file, hits: [] });
    }
  });

  test('AC-10 zero color literals in the whole me domain (token single source)', () => {
    for (const file of ME_FILES) {
      const text = stripComments(fs.readFileSync(file, 'utf8'));
      const hits = text.match(new RegExp(COLOR_LITERAL.source, 'g')) ?? [];
      expect({ file, hits }).toEqual({ file, hits: [] });
    }
  });

  test('INV-1 zero network primitives anywhere in the me domain (comm.request sanctioned only in timezone.ts, DEC-6)', () => {
    let sanctionedHits = 0;
    for (const file of ME_FILES) {
      const text = stripComments(fs.readFileSync(file, 'utf8'));
      // 原始通道（fetch/WebSocket 等）全域禁，破例单点也不例外
      const strictHits = text.match(new RegExp(FORBIDDEN_NETWORK_STRICT.source, 'g')) ?? [];
      expect({ file, hits: strictHits }).toEqual({ file, hits: [] });
      // comm.request：仅破例单点可命中（≥1 防豁免空转），其余文件零命中
      const commHits = text.match(/comm\.request/g) ?? [];
      if (file === INV1_EXCEPTION_FILE) {
        sanctionedHits += commHits.length;
      } else {
        expect({ file, hits: commHits }).toEqual({ file, hits: [] });
      }
    }
    expect(sanctionedHits).toBeGreaterThan(0);
  });

  test('INV-1/F-8 zero language-partition writes in the me domain (setLanguage is the only entry)', () => {
    for (const file of ME_FILES) {
      const hits = stripComments(fs.readFileSync(file, 'utf8')).match(new RegExp(LANGUAGE_WRITE.source, 'g')) ?? [];
      expect({ file, hits }).toEqual({ file, hits: [] });
    }
  });

  test('INV-1 zero partition writes in the me domain (store.write sanctioned only in timezone.ts single point, INV-3)', () => {
    let sanctionedHits = 0;
    for (const file of ME_FILES) {
      const hits = stripComments(fs.readFileSync(file, 'utf8')).match(new RegExp(STORE_WRITE.source, 'g')) ?? [];
      if (file === INV1_EXCEPTION_FILE) {
        sanctionedHits += hits.length;
      } else {
        expect({ file, hits }).toEqual({ file, hits: [] });
      }
    }
    expect(sanctionedHits).toBeGreaterThan(0);
  });

  test('scanner mutation self-check: planted literals are caught (scanner never vacuously green)', () => {
    const target = path.join(os.tmpdir(), '__me_scan_probe__.ts'); // 置于 tmpdir，避免被 src/moecat 其它静态扫描误命中
    fs.writeFileSync(
      target,
      "export const probe = { c: '#0a0d18', s: '中文', n: \"comm.request(\", w: \"write('language'\", w2: \"store.write(\" };\n",
    );
    try {
      const text = stripComments(fs.readFileSync(target, 'utf8'));
      expect((text.match(new RegExp(COLOR_LITERAL.source, 'g')) ?? []).length).toBeGreaterThan(0);
      expect((text.match(COPY_LITERAL) ?? []).length).toBeGreaterThan(0);
      expect((text.match(new RegExp(FORBIDDEN_NETWORK.source, 'g')) ?? []).length).toBeGreaterThan(0);
      expect((text.match(new RegExp(LANGUAGE_WRITE.source, 'g')) ?? []).length).toBeGreaterThan(0);
      expect((text.match(new RegExp(STORE_WRITE.source, 'g')) ?? []).length).toBeGreaterThan(0);
    } finally {
      fs.unlinkSync(target);
    }
  });
});
