/**
 * 主题令牌机制单测（AC-10 / AC-11 / AC-12）。
 * 静态扫描口径与 quickstart.md §3 S-1 同源：schema.ts / tokens.ts 零色值字面量。
 */
import * as fs from 'fs';
import * as path from 'path';
import { themeValues } from '../../src/moecat/theme/values';
import { tokens } from '../../src/moecat/theme/tokens';

// AC-10：键集完整（语义色 10+1、渐变 2、字体族 2、圆角 4 档、间距 5 档、字号 6 档）且逐键非空
// （20261113 基线修复轮对齐：fontSize.header=19px 档为 ui.md §1.3 变更记录 20261111
// 「二级页返回按钮视觉对齐原型」定稿新增的标题档，键集自 5 档扩至 6 档）
describe('AC-10 令牌键集完整且取值非空', () => {
  test('AC-10 语义色 10+1 键逐键非空', () => {
    const colorKeys = ['bg', 'panel', 'card', 'line', 'text', 'subText', 'hint', 'accent', 'ok', 'warn', 'err'];
    for (const key of colorKeys) {
      const value = (themeValues as unknown as Record<string, unknown>)[key];
      expect(typeof value).toBe('string');
      expect(String(value).length).toBeGreaterThan(0);
    }
  });

  test('AC-10 渐变 2 键 + 字体族 2 键非空', () => {
    expect(themeValues.gradientNav).toHaveLength(2);
    expect(themeValues.gradientPrimary).toHaveLength(2);
    expect(themeValues.fontDisplay.length).toBeGreaterThan(0);
    expect(themeValues.fontBody.length).toBeGreaterThan(0);
  });

  test('AC-10 圆角 4 档 / 间距 5 档 / 字号 6 档逐键非空', () => {
    expect(Object.keys(themeValues.radius).sort()).toEqual(['lg', 'md', 'pill', 'sm']);
    expect(Object.keys(themeValues.space).sort()).toEqual(['lg', 'md', 'sm', 'xl', 'xs']);
    expect(Object.keys(themeValues.fontSize).sort()).toEqual([
      'body', 'caption', 'header', 'hero', 'label', 'title',
    ]);
  });

  test('AC-10 登录屏取值组（20261103_moecat-auth 修复轮）逐键非空、渐变 3 stops', () => {
    const login = themeValues.login;
    for (const [key, value] of Object.entries(login)) {
      if (Array.isArray(value)) {
        expect(key).toBe('submitGradient'); // 组内唯一渐变键
        expect(value).toHaveLength(3);
      } else {
        expect(typeof value).toBe('string');
        expect((value as string).length).toBeGreaterThan(0);
      }
    }
    // 键集完整（新增键须同步 schema.ts 类型与本断言）
    expect(Object.keys(login).sort()).toEqual(
      [
        'bgInner', 'bgOuter', 'logoBorder', 'logoShadow', 'title', 'subtitle',
        'fieldLabel', 'fieldBg', 'fieldBorder', 'dialCode', 'dialDivider', 'inputPlaceholder',
        'sendBg', 'sendBorder', 'sendText', 'sendCooldownBorder', 'sendCooldownText',
        'agreeText', 'checkbox', 'submitGradient', 'submitShadow', 'submitIdleBg',
        'hint', 'divider', 'otherText', 'thirdBg', 'thirdBorder',
        'iconWechat', 'iconApple', 'iconOnekey',
      ].sort(),
    );
  });
});

// AC-11：tokens 与 values 同源——替换取值即整屏变（机制级等价断言；渲染级归 IT-4）
describe('AC-11 单一取值来源', () => {
  test('AC-11 tokens 再导出与取值表同一引用（改 values 即变）', () => {
    expect(tokens).toBe(themeValues);
    const original = themeValues.accent;
    try {
      (themeValues as { accent: string }).accent = '#123456';
      expect(tokens.accent).toBe('#123456');
    } finally {
      (themeValues as { accent: string }).accent = original;
    }
  });

  test('AC-11 旧小智主色不再是生效取值（DEC-4 就地改值）', () => {
    expect(themeValues.accent).not.toBe('#b44fff');
  });
});

// AC-5：主导航底色为不透明实色（2026-11-07 用户纠偏「底部导航不要背景透明」）
describe('AC-5 底部导航不透明底色', () => {
  test('AC-5 nav.bg 为不透明实色且经 tokens 取自唯一取值表', () => {
    const bg = themeValues.nav.bg;
    expect(typeof bg).toBe('string');
    // 实色判据：六位十六进制、不含 alpha 通道（导航浮于内容区之上，其下内容不透出）
    expect(bg).toMatch(/^#[0-9A-Fa-f]{6}$/);
    expect(bg).not.toMatch(/rgba?\(/i);
    expect(tokens.nav.bg).toBe(bg);
  });
});

// AC-12：机制文件零色值字面量（唯一豁免 values.ts）
describe('AC-12 机制文件零色值字面量', () => {
  test('AC-12 schema.ts / tokens.ts 内色值字面量命中 0', () => {
    const dir = path.join(__dirname, '../../src/moecat/theme');
    const pattern = /#[0-9A-Fa-f]{3,8}\b|rgba?\(/;
    for (const file of ['schema.ts', 'tokens.ts']) {
      const source = fs.readFileSync(path.join(dir, file), 'utf8');
      expect(pattern.test(source)).toBe(false);
    }
  });
});
