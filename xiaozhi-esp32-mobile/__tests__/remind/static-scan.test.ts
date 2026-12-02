/**
 * remind domain static scans (owner 20261102_moecat-remind; quickstart.md S-1~S-4 machine
 * checks, backlinked to AC-4 / AC-20 / INV-2 / INV-5). Mirrors the sleep/ai static-scan
 * pattern: comments are stripped first so the scan judges code, not documentation.
 * S-1 zero user-visible copy literals; S-2 zero color literals (token single source);
 * S-3 zero device-direct primitives / prototype cmd frames; S-4 zero request path
 * literals outside the api module.
 */
import * as fs from 'fs';
import * as os from 'os';
import * as path from 'path';

const REMIND_DIR = path.resolve(process.cwd(), 'src/moecat/remind');

function listRemindSourceFiles(): string[] {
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
  walk(REMIND_DIR);
  return out.sort();
}

/** Strip block comments and line comments (sleep/ai scan convention). */
function stripComments(text: string): string {
  return text
    .replace(/\/\*[\s\S]*?\*\//g, '')
    .replace(/(^|[^:])\/\/[^\n]*/g, '$1');
}

const FILES = listRemindSourceFiles();

/** S-3: device-direct / prototype cmd frame literals; 'pomodoro' only counts as a
 * standalone quoted token (frame name) - the sanctioned API-6 HTTP path constant inside
 * the api module is not a device-direct frame (S-4 governs the path location instead). */
const FORBIDDEN_FRAMES = /set_alarm|set_reminder|transport|WebSocket|['"`]pomodoro['"`]/;

/** S-4: request path literals are confined to the api module (module contract appendix C). */
const PATH_LITERAL = /\/xiaozhi\//;

describe('20261102_moecat-remind static scan (S-1~S-4 / AC-4 / AC-20)', () => {
  test('S-1/AC-4 zero Chinese copy literals anywhere in the remind domain (values live only in locales)', () => {
    expect(FILES.length).toBeGreaterThan(0);
    for (const file of FILES) {
      const text = stripComments(fs.readFileSync(file, 'utf8'));
      // any CJK character in code (string literal, identifier or key) is a hit
      const hits = text.match(/[\u4e00-\u9fff]/g) ?? [];
      expect({ file, hits: hits.join('') }).toEqual({ file, hits: '' });
    }
  });

  test('S-2/AC-4 zero color literals in the whole remind domain (token single source)', () => {
    for (const file of FILES) {
      const text = stripComments(fs.readFileSync(file, 'utf8'));
      const hex = text.match(/#[0-9a-fA-F]{3,8}\b/g) ?? [];
      const rgba = text.match(/rgba?\s*\(/g) ?? [];
      expect({ file, hits: [...hex, ...rgba] }).toEqual({ file, hits: [] });
    }
  });

  test('S-3/INV-2/AC-20 zero device-direct primitives and zero prototype cmd frame literals', () => {
    for (const file of FILES) {
      const text = stripComments(fs.readFileSync(file, 'utf8'));
      const hits = text.match(new RegExp(FORBIDDEN_FRAMES.source, 'g')) ?? [];
      expect({ file, hits }).toEqual({ file, hits: [] });
    }
  });

  test('S-4/INV-5/AC-20 zero request path literals outside the api module', () => {
    for (const file of FILES) {
      const text = stripComments(fs.readFileSync(file, 'utf8'));
      if (file.endsWith('remind/api.ts')) {
        continue; // sanctioned unique path-constant location
      }
      const hits = text.match(new RegExp(PATH_LITERAL.source, 'g')) ?? [];
      expect({ file, hits }).toEqual({ file, hits: [] });
    }
  });

  test('scanner mutation self-check: planted literals are caught (scanner never vacuously green)', () => {
    const target = path.join(os.tmpdir(), '__remind_scan_probe__.ts');
    fs.writeFileSync(target, "export const probe = { c: '#0a0d18', s: '中文', f: \"set_alarm\", w: WebSocket, t: '/xiaozhi/' };\n");
    try {
      const text = stripComments(fs.readFileSync(target, 'utf8'));
      expect((text.match(/#[0-9a-fA-F]{3,8}\b/g) ?? []).length).toBeGreaterThan(0);
      expect((text.match(/[\u4e00-\u9fff]/g) ?? []).length).toBeGreaterThan(0);
      expect(text.match(new RegExp(FORBIDDEN_FRAMES.source, 'g'))?.length).toBeGreaterThan(0);
      expect(text.match(new RegExp(PATH_LITERAL.source, 'g'))?.length).toBeGreaterThan(0);
    } finally {
      fs.unlinkSync(target);
    }
  });
});
