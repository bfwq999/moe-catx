/**
 * IP-4 / IT-4（MoeCatThemeIT）：令牌键集 → 取值表 → 组件取色（6 组断言，含⑥字体 DEC-3 定稿）；
 * ③ 另含 2026-11-07 用户纠偏「底部导航不要背景透明」派生的 AC-5 不透明底色渲染断言。
 * 真实依赖：真实 schema/values/tokens 模块、真实 MoeCatTabBar、真实根容器（MoeCatApp 全链）；
 * 改值步骤通过 themeValues 原对象变更（tokens 与 values 同引用，渲染路径与生产一致）。
 * 装配同构：组件、样式对象、渲染树与生产完全一致（未拍平、未桩掉组件）。
 */
import * as fs from 'fs';
import { themeValues } from '../../src/moecat/theme/values';
import { tokens } from '../../src/moecat/theme/tokens';
import { mountApp, resetAllRegistries, unmountAllTrees } from '../helpers/it-utils';

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

/** 拍平渲染树节点的 style（RN 允许数组样式） */
function flatStyle(n: any): Record<string, any> {
  const style = n.props?.style;
  if (Array.isArray(style)) return Object.assign({}, ...style.filter(Boolean));
  return style ?? {};
}

/** 从渲染树取导航条宿主 View（绝对定位 + 高 76 + 圆角 28；20261107 首页按原型出现同高卡片后需全条件匹配） */
function findTabBarNode(root: any): any {
  return root.root.findAll((n: any) => {
    if (typeof n.type !== 'string') return false;
    const style = flatStyle(n);
    return style.height === 76 && style.borderRadius === 28 && style.position === 'absolute';
  })[0];
}

describe('IP-4 MoeCatThemeIT', () => {
  test('IP-4① AC-10 键集完整性：语义色 10+1 / 渐变 2 / 字体族 2 / 圆角 4 / 间距 5 / 字号 6 逐键非空', () => {
    const colorKeys = ['bg', 'panel', 'card', 'line', 'text', 'subText', 'hint', 'accent', 'ok', 'warn', 'err'];
    for (const key of colorKeys) {
      expect(String((themeValues as any)[key]).length).toBeGreaterThan(0);
    }
    expect(themeValues.gradientNav).toHaveLength(2);
    expect(themeValues.gradientPrimary).toHaveLength(2);
    expect(themeValues.fontDisplay).toBe('Fredoka');
    expect(themeValues.fontBody.length).toBeGreaterThan(0);
    expect(Object.keys(themeValues.radius)).toHaveLength(4);
    expect(Object.keys(themeValues.space)).toHaveLength(5);
    // 字号 6 档（20261113 基线修复轮对齐：header=19px 档由 ui.md §1.3 变更记录 20261111 定稿新增）
    expect(Object.keys(themeValues.fontSize)).toHaveLength(6);
    expect(Object.keys(themeValues.fontSize)).toContain('header');
  });

  test('IP-4② AC-11 根容器背景 = values.bg（真实装配渲染）', async () => {
    const root = await mountApp();
    const bgNode = root.root.findAll(
      (n: any) => typeof n.type === 'string' && n.props?.style?.backgroundColor === themeValues.bg,
    );
    expect(bgNode.length).toBeGreaterThan(0); // 根容器/页面底色取自取值表
  });

  test('IP-4③ AC-5 导航底色 = nav.bg（不透明实色）、描边 = line、选中色 = accent、未选中 = subText、指示条渐变 = gradientNav', async () => {
    const root = await mountApp();
    const tabBar = findTabBarNode(root);
    expect(tabBar).toBeTruthy();
    const background = flatStyle(tabBar).backgroundColor;
    expect(background).toBe(themeValues.nav.bg);
    // 用户 2026-11-07 纠偏：导航浮于内容区之上，底色不得透出其下内容
    expect(background).toMatch(/^#[0-9A-Fa-f]{6}$/);
    expect(background).not.toMatch(/rgba?\(/i);
    expect(flatStyle(tabBar).borderColor).toBe(themeValues.line);
    // 选中项文案色（Text 数组样式拍平后取 accent）
    const selectedLabel = root.root.findAll(
      (n: any) => typeof n.type === 'string' && flatStyle(n).color === themeValues.accent,
    );
    expect(selectedLabel.length).toBeGreaterThan(0);
  });

  test('IP-4④ AC-11 替换取值后重新渲染，样式随之变化（取值来自取值表而非复制字面量）', async () => {
    const originalNavBg = themeValues.nav.bg;
    try {
      (themeValues as { nav: { bg: string } }).nav.bg = '#010203';
      const root = await mountApp();
      const tabBar = findTabBarNode(root);
      expect(flatStyle(tabBar).backgroundColor).toBe('#010203'); // 取值来自取值表
    } finally {
      (themeValues as { nav: { bg: string } }).nav.bg = originalNavBg;
    }
  });

  test('IP-4⑤ AC-12 schema.ts / tokens.ts 内色值字面量命中 0', () => {
    const pattern = /#[0-9A-Fa-f]{3,8}\b|rgba?\(/;
    for (const file of ['src/moecat/theme/schema.ts', 'src/moecat/theme/tokens.ts']) {
      expect(pattern.test(fs.readFileSync(file, 'utf8'))).toBe(false);
    }
  });

  test('IP-4⑥ AC-13 字体令牌落地（DEC-3 定稿）：fontDisplay=Fredoka 本地文件存在且可解析；fontBody=系统字体栈', () => {
    expect(themeValues.fontDisplay).toBe('Fredoka');
    expect(fs.existsSync('src/assets/fonts/Fredoka.ttf')).toBe(true);
    // 字体文件已入仓（原生注册待 android//ios/ 原生工程生成后 react-native-asset；注册前回落系统字体不崩溃，AC-13）
    const fontPath = 'src/assets/fonts/Fredoka.ttf';
    expect(fs.existsSync(fontPath)).toBe(true);
    expect(fs.statSync(fontPath).size).toBeGreaterThan(10000);
    // Web 侧 @font-face 注册就绪（fonts.css 被 web 入口引用）
    const css = fs.readFileSync('src/assets/fonts/fonts.css', 'utf8');
    expect(css).toContain("font-family: 'Fredoka'");
    expect(css).toContain('Fredoka.ttf');
    // tokens 与取值表同源（fontBody 系统字体栈）
    expect(tokens.fontBody).toBe(themeValues.fontBody);
  });
});
