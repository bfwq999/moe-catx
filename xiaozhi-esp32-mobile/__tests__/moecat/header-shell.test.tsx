/**
 * 统一外壳单元测试（owner 20261110_moecat-header，AC-50/51/53 静态与回落侧；
 * 装配侧由 IT-13/IT-14 承载）。
 */
import * as fs from 'fs';
import * as path from 'path';
import React from 'react';
import { act, create } from 'react-test-renderer';
import { ScreenShell } from '../../src/moecat/nav/ScreenShell';
import { MOECAT_SCREENS } from '../../src/moecat/nav/registry';
import { registerLanguageSlice, setLanguage, __resetI18nForTest } from '../../src/moecat/i18n/index';
import { __resetStoreForTest } from '../../src/moecat/store/store';
import { textOf } from '../helpers/test-utils';
import { scanShellScreenSelfDrawn } from '../helpers/nav-shell-scan';

const MOBILE_ROOT = path.resolve(__dirname, '../..');

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  __resetStoreForTest();
  __resetI18nForTest();
  registerLanguageSlice('20261110_moecat-header-test');
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
});

describe('AC-51 标题取用与回落链', () => {
  test('AC-51 shell title resolves via t() by titleKey and re-renders on language switch', async () => {
    const def = MOECAT_SCREENS.find((s) => s.id === 'Lang')!;
    let root: any;
    await act(async () => {
      root = create(<ScreenShell def={def}><React.Fragment /></ScreenShell>);
    });
    expect(textOf(root.toJSON())).toContain('语言设置'); // nav.title.Lang (zh)
    await act(async () => {
      setLanguage('en');
    });
    expect(textOf(root.toJSON())).toContain('Language'); // 切换语言即重取（AC-38/51）
  });

  test('AC-51 missing title key falls back to the key name with an observable record and no blank', async () => {
    const def = { ...MOECAT_SCREENS.find((s) => s.id === 'Lang')!, titleKey: 'nav.title.__absent__' as any };
    let root: any;
    await act(async () => {
      root = create(<ScreenShell def={def}><React.Fragment /></ScreenShell>);
    });
    const texts = textOf(root.toJSON());
    expect(texts).toContain('nav.title.__absent__'); // 键名兜底
    expect(texts.length).toBeGreaterThan(0); // 不白屏
    expect(
      (console.warn as jest.Mock).mock.calls.some((args) => String(args[0]).includes('nav.title.__absent__')),
    ).toBe(true); // 回落记录可观察（AC-39）
  });

  test('AC-51 registry screen rows and shell carry zero user-visible copy literals (titles only in locales)', () => {
    const registrySrc = fs.readFileSync(path.join(MOBILE_ROOT, 'src/moecat/nav/registry.ts'), 'utf-8');
    // 26 屏注册行零中文标题（title: 中文硬编码已迁 locales；MAIN_TABS 页签标签为既有口径、
    // 非本需求头部范围，见疑点登记）
    expect(registrySrc).not.toMatch(/title: '/);
    for (const line of registrySrc.split('\n')) {
      if (line.includes('titleKey:')) {
        expect({ line, han: /[\u4e00-\u9fff]/.test(line) }).toEqual({ line, han: false });
      }
    }
    const shellSrc = fs.readFileSync(path.join(MOBILE_ROOT, 'src/moecat/nav/ScreenShell.tsx'), 'utf-8');
    // 剥离注释行后扫描（S-10② 判定对象是字符串字面量，文件头注释不是文案）
    const codeLines = shellSrc
      .split('\n')
      .filter((l) => !/^\s*(\/\/|\/\*|\*|\{\/\*)/.test(l.trim()))
      .join('\n');
    expect(codeLines).not.toMatch(/[\u4e00-\u9fff]/); // 外壳零文案字面量（S-10②）
  });
});

describe('AC-50/AC-53 静态机判（S-10）', () => {
  test('AC-50 S-10① shell-screen domains carry zero self-drawn back controls or title bars', () => {
    // 与 IT-13⑥ 共用同一助手（注释行与 __tests__ 不算命中——判定对象是自绘控件代码）
    expect(scanShellScreenSelfDrawn()).toEqual([]);
  });

  test('AC-50/AC-53 S-10③④ registry declares exactly 22 titleKey rows and 6 none rows', () => {
    const registrySrc = fs.readFileSync(path.join(MOBILE_ROOT, 'src/moecat/nav/registry.ts'), 'utf-8');
    // 按注册行计数（titleKey: '）；接口字段声明（titleKey?:）不计
    expect((registrySrc.match(/titleKey: '/g) ?? []).length).toBe(22); // +tz.title（20261114_device-timezone）+ role.select.title（20261115_xiaozhi-role）；−SleepTheme（20261117_sleep-converge-real 删行回退）
    // RemindEditor（20261102_moecat-remind UI-CHA-02 编辑子屏）header:'none' 不套外壳，none 5→6
    expect((registrySrc.match(/header: 'none'/g) ?? []).length).toBe(6);
    expect((registrySrc.match(/header: 'title-back'/g) ?? []).length).toBe(22); // +Timezone（20261114_device-timezone）+ RoleSelect（20261115_xiaozhi-role）；−SleepTheme（20261117_sleep-converge-real）
    expect(MOECAT_SCREENS).toHaveLength(28);
  });

  test('AC-53 registration points stay within 2 (registry rows only; no scattered screen registration)', () => {
    const navDir = path.join(MOBILE_ROOT, 'src/moecat/nav');
    const offenders: string[] = [];
    for (const name of fs.readdirSync(navDir)) {
      if (!name.endsWith('.ts') && !name.endsWith('.tsx')) continue;
      const fileSrc = fs.readFileSync(path.join(navDir, name), 'utf-8');
      if (name !== 'registry.ts' && /header: '(title-back|title-only|none)'/.test(fileSrc)) {
        offenders.push(name);
      }
    }
    expect(offenders).toEqual([]); // 注册声明只落 registry.ts 一处（≤2 注册点口径）
  });
});
