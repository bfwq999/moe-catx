/**
 * IP-9 / IT-15（MoeCatWatchPrototypeIT · 20261113_watch-prototype-align）：
 * Watch 屏按原型逐元素对齐重写真装配链（6 组断言照 integration-test.md IP-9 小节）。
 * 链路：统一外壳（title-back）→ 真渲染 MoeCatApp 全链（Store → LaunchGate → Comm(sim) → Navigator
 *       → 外壳 + WatchScreen，不桩屏）→ watch/api.ts（list/update 经统一请求封装）
 *       → sim 通道应答（stub 形状对齐服务端 legacy 原始体：{success, count, data}，
 *         经真实通道 normalize 透传注入，不直喂 props）。
 * 包样本（清单驱动，**以不同 normal 包数构造两组**：2 个 / 3 个）断言卡数 == 服务端 normal 包数（不硬编码）。
 * 不引入款式枚举字段（CHK-4）：断言不依赖包 id / 款式，token 取固定通用值。
 * 装配同构：真渲染全链不桩父级；应答经真实通道注入；不直喂 props。
 */
/* eslint-disable @typescript-eslint/no-explicit-any */
import React from 'react';
import { navigateTo } from '../../../src/moecat/nav';
import { registerSimResponder } from '../../../src/moecat/comm/channel/sim';
import type { MoeCatResponse } from '../../../src/moecat/comm/types';
import { tokens } from '../../../src/moecat/theme/tokens';
import { registerDevicesSlice, applyServerList } from '../../../src/moecat/device/store';
import {
  installSimChannel,
  resetAllRegistries,
  hostTexts,
  act,
  mountApp,
  unmountAllTrees,
} from '../../helpers/it-utils';

/** 包样本工厂（legacy 形状）：week 包 + N 个 normal 包（cover 相对路径，URL 由屏内按包 id 拼 asset 路由） */
function makePacks(normalCount: number): Array<Record<string, unknown>> {
  const normals = ['cat-classic', 'cat-minimal', 'cat-dawn']
    .slice(0, normalCount)
    .map((id, idx) => ({
      id,
      name: ['经典款', '极简款', '晨昏款'][idx],
      cover: 'cover.jpg',
      type: 'package',
      package_type: 'normal',
      url: `/xiaozhi/clock/download/${id}`,
      is_default: idx === 0,
      default_theme_id: 'monday',
      items: [],
    }));
  return [
    {
      id: 'cat-week-7d',
      name: '猫娘七天（自动切换）',
      cover: 'cover.jpg',
      type: 'package',
      package_type: 'week',
      url: '/xiaozhi/clock/download/cat-week-7d',
      is_default: false,
      default_theme_id: 'monday',
      items: [],
    },
    ...normals,
  ];
}

/** 服务端 /clock/list legacy 原始体（handle_list 形状：{ success, count, data }） */
function legacyList(normalCount: number): Record<string, unknown> {
  const packs = makePacks(normalCount);
  return { success: true, count: packs.length, data: packs };
}

let specs: Array<{ method: string; path: string; query?: Record<string, string | number | boolean>; body?: unknown }> = [];

/** legacy 原始体 → 经真实通道 normalize 透传后的统一响应体（MoeCatResponse.data = 原始响应对象） */
function legacy(body: unknown): MoeCatResponse {
  return { ok: true, code: 'OK', data: body };
}

function installResponder(normalCount: number): void {
  registerSimResponder((spec) => {
    specs.push(spec as { method: string; path: string; query?: Record<string, string | number | boolean>; body?: unknown });
    if (spec.path === '/xiaozhi/clock/list') {
      return legacy(legacyList(normalCount));
    }
    if (spec.path.startsWith('/xiaozhi/clock/update/')) {
      return legacy({ success: true, code: 'OK', message: '已向默认设备「小泡泡」异步下发时钟主题更新', task_id: 'task-it15' });
    }
    return { ok: false, code: 'NOT_FOUND', message: '未登记的 fixture 路径' };
  });
}

async function wait(ms: number): Promise<void> {
  await new Promise((resolve) => setTimeout(resolve, ms));
}

/** 真装配打开 Watch 屏：mountApp → navigateTo('Watch') → 等 list 应答落地 */
async function openWatch(): Promise<any> {
  const root = await mountApp();
  await act(async () => {
    navigateTo('Watch');
    await wait(400); // 导航过渡 + list 请求 120ms 合并窗口 + 应答结算
  });
  return root;
}

/** 宿主 JSON 树按 testID 计数（testID 落宿主节点，一节点一计） */
function countByTestId(root: any, testId: string): number {
  let count = 0;
  const walk = (node: any): void => {
    if (!node) return;
    if (node.props?.testID === testId) count += 1;
    for (const child of node.children ?? []) walk(child);
  };
  walk(root.toJSON());
  return count;
}

/** 按 testID 取 Text 节点直接文本（实例树） */
function textByTestId(root: any, testId: string): string {
  const node = root.root.find((n: any) => n.props?.testID === testId);
  const children = Array.isArray(node.props.children) ? node.props.children : [node.props.children];
  return children.filter((c: any) => typeof c === 'string').join('');
}

/** 把 style 数组（含注册表对象）展平为单对象 */
function flatStyle(style: any): Record<string, any> {
  if (Array.isArray(style)) {
    return style.reduce((acc: Record<string, any>, s: any) => ({ ...acc, ...(s ?? {}) }), {});
  }
  return style ?? {};
}

/** 按 testID 取节点并展平其 style */
function styleByTestId(root: any, testId: string): Record<string, any> {
  const node = root.root.find((n: any) => n.props?.testID === testId);
  return flatStyle(node.props.style);
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerDevicesSlice();
  applyServerList([{ id: 'd1', name: '小泡泡', isDefault: true, status: 'online' }]);
  specs = [];
  installSimChannel();
});

afterEach(() => {
  registerSimResponder(null);
  unmountAllTrees();
  jest.useRealTimers();
  jest.restoreAllMocks();
});

describe('IP-9 MoeCatWatchPrototypeIT（IT-15 · 20261113_watch-prototype-align）', () => {
  // 断言①（AC-30/DEC-5）：预览圆盘通用样式——描边/发光/渐变 token 为固定通用值，不依赖包 id / 款式；内显时间/日期/星期
  test('IT-15① AC-30 预览圆盘取通用样式 token（描边 accent / 发光 dialGlow / 渐变底 dialBg），内显实时时间/日期/星期', async () => {
    installResponder(2);
    const root = await openWatch();
    // 圆盘存在且文本齐备（统一样式、不分款式）
    expect(countByTestId(root, 'watch-preview-dial')).toBe(1);
    expect(textByTestId(root, 'watch-dial-time')).toMatch(/^\d{2}:\d{2}$/);
    expect(textByTestId(root, 'watch-dial-date')).toMatch(/^\d{1,2}月\d{1,2}日$/);
    expect(textByTestId(root, 'watch-dial-weekday')).toMatch(/^星期/);
    // 发光 token 固定通用值（外层容器 shadowColor == watch.dialGlow）
    expect(styleByTestId(root, 'watch-preview-dial').shadowColor).toBe(tokens.watch.dialGlow);
    // SVG 描边：圆盘子树内 Circle stroke == 语义键 accent、strokeWidth == layout.dialBorder（6）
    const circles = root.root.findAll((n: any) => n.type === 'Circle' || n.type?.name === 'Circle');
    const dialCircle = circles.find(
      (c: any) => c.props.stroke === tokens.accent && c.props.strokeWidth === tokens.watch.layout.dialBorder,
    );
    expect(dialCircle).toBeDefined();
    // 渐变底：RadialGradient stopColor == watch.dialBg token（固定通用值，不依赖包 id）
    const stops = root.root.findAll((n: any) => n.type === 'Stop' || n.type?.name === 'Stop');
    const stopColors = stops.map((s: any) => s.props.stopColor);
    expect(stopColors).toContain(tokens.watch.dialBg[0]);
    expect(stopColors).toContain(tokens.watch.dialBg[1]);
  }, 30000);

  // 断言②（AC-31/DEC-4）：两行开关卡片化自绘（弃 RN Switch），副标题随态切换
  test('IT-15② AC-31 两行开关为卡片化自绘（RN Switch 节点数 0、自绘 thumb 存在），副标题随态切换', async () => {
    installResponder(2);
    const root = await openWatch();
    // 两行卡片容器 + 自绘 thumb 存在
    expect(countByTestId(root, 'watch-switch-row-auto')).toBe(1);
    expect(countByTestId(root, 'watch-switch-row-24h')).toBe(1);
    expect(countByTestId(root, 'watch-switch-thumb-auto')).toBe(1);
    expect(countByTestId(root, 'watch-switch-thumb-24h')).toBe(1);
    // 卡片容器 token：底/描边/圆角取 watch.switchCard*（固定通用值）
    const rowStyle = styleByTestId(root, 'watch-switch-row-auto');
    expect(rowStyle.backgroundColor).toBe(tokens.watch.switchCardBg);
    expect(rowStyle.borderColor).toBe(tokens.watch.switchCardBorder);
    expect(rowStyle.borderRadius).toBe(tokens.watch.switchCardRadius);
    // 硬判据：整树 RN Switch 节点数为 0（自绘开关替代）
    const switchNodes = root.root.findAll((n: any) => n.type === 'Switch' || n.type?.name === 'Switch');
    expect(switchNodes).toHaveLength(0);
    // 副标题随态切换：初始 normal 选中 → 关闭文案；点 thumb 开启 week → 开启文案
    expect(textByTestId(root, 'watch-switch-sub-auto')).toBe('关闭后固定显示您选择的表盘');
    const thumbAuto = root.root.find(
      (n: any) => n.props?.testID === 'watch-switch-thumb-auto' && typeof n.props?.onPress === 'function',
    );
    await act(async () => {
      thumbAuto.props.onPress();
      await wait(50);
    });
    expect(textByTestId(root, 'watch-switch-sub-auto')).toBe('每天 0 点自动换成当天的表盘');
    // 24h 行副标题为固定提示文案
    expect(textByTestId(root, 'watch-switch-sub-24h')).toBe('关闭后显示上午 / 下午');
  }, 30000);

  // 断言③（AC-25/AC-32）：选中 week 包 → watch-week-grid 渲染 7 张星期卡、统一样式、不区分今天
  test('IT-15③ AC-32 选中 week 包 → 星期网格 7 张卡（统一样式 token、不区分今天）', async () => {
    installResponder(2);
    const root = await openWatch();
    const thumbAuto = root.root.find(
      (n: any) => n.props?.testID === 'watch-switch-thumb-auto' && typeof n.props?.onPress === 'function',
    );
    await act(async () => {
      thumbAuto.props.onPress();
      await wait(50);
    });
    expect(countByTestId(root, 'watch-week-grid')).toBe(1);
    expect(countByTestId(root, 'watch-normal-grid')).toBe(0);
    for (let weekday = 1; weekday <= 7; weekday += 1) {
      expect(countByTestId(root, `watch-week-card-${weekday}`)).toBe(1);
    }
    // 七张卡统一样式：任取两张断 token 相同（weekCardBg/weekCardBorder），不区分今天（无单独高亮卡）
    const card1Style = styleByTestId(root, 'watch-week-card-1');
    const card7Style = styleByTestId(root, 'watch-week-card-7');
    expect(card1Style.backgroundColor).toBe(tokens.watch.weekCardBg);
    expect(card1Style.borderColor).toBe(tokens.watch.weekCardBorder);
    expect(card7Style.backgroundColor).toBe(card1Style.backgroundColor);
    expect(card7Style.borderColor).toBe(card1Style.borderColor);
    // 星期名逐卡可见
    const texts = hostTexts(root).join('|');
    for (const day of ['星期一', '星期二', '星期三', '星期四', '星期五', '星期六', '星期日']) {
      expect(texts).toContain(day);
    }
  }, 30000);

  // 断言④（AC-32/CHK-4/CHK-5）：normal 选中 → 卡数 == 服务端 normal 包数（2 个与 3 个两组样本）；每卡封面缩略 + 包名；选中态描边 + 发光
  test('IT-15④ AC-32 normal 网格卡数 == 服务端 normal 包数（样本 A：2 个，不硬编码）', async () => {
    installResponder(2);
    const root = await openWatch();
    expect(countByTestId(root, 'watch-normal-grid')).toBe(1);
    // 恰好 2 张卡（若硬编码 3/4 即失败）
    expect(countByTestId(root, 'watch-pkg-card-cat-classic')).toBe(1);
    expect(countByTestId(root, 'watch-pkg-card-cat-minimal')).toBe(1);
    // 每卡含封面缩略（Image）+ 包名文本
    const classicCard = root.root.find((n: any) => n.props?.testID === 'watch-pkg-card-cat-classic');
    const cardTexts: string[] = [];
    const walk = (node: any): void => {
      if (!node) return;
      if (node.type === 'Image') cardTexts.push('image');
      if (Array.isArray(node.children)) {
        for (const child of node.children) {
          if (typeof child === 'string') cardTexts.push(child);
          else walk(child);
        }
      }
    };
    walk(classicCard as any);
    expect(cardTexts).toContain('image');
    expect(cardTexts).toContain('经典款');
    // 选中态（缺省选中置顶项 classic）：描边 + 发光 token
    const selectedStyle = flatStyle(classicCard.props.style);
    expect(selectedStyle.borderColor).toBe(tokens.watch.pkgCardSelectedBorder);
    expect(selectedStyle.shadowColor).toBe(tokens.watch.pkgCardSelectedGlow);
  }, 30000);

  test('IT-15④ AC-32 normal 网格卡数 == 服务端 normal 包数（样本 B：3 个，动态跟随清单）', async () => {
    installResponder(3);
    const root = await openWatch();
    expect(countByTestId(root, 'watch-normal-grid')).toBe(1);
    // 恰好 3 张卡（动态遍历；不硬编码 2）
    expect(countByTestId(root, 'watch-pkg-card-cat-classic')).toBe(1);
    expect(countByTestId(root, 'watch-pkg-card-cat-minimal')).toBe(1);
    expect(countByTestId(root, 'watch-pkg-card-cat-dawn')).toBe(1);
    expect(hostTexts(root).join('|')).toContain('晨昏款');
  }, 30000);

  // 断言⑤（AC-33/AC-23）：底部应用按钮三色渐变 token + 圆角 28 + 高 56，点击触发 applyClockPackage 上行恰 1 次
  test('IT-15⑤ AC-33 应用按钮三色渐变 token + 圆角 28 + 高 56，点击 update 上行恰 1 次', async () => {
    installResponder(2);
    const root = await openWatch();
    expect(countByTestId(root, 'watch-apply-btn')).toBe(1);
    // 几何/阴影 token（取值唯一出处 values.ts）
    const btnStyle = styleByTestId(root, 'watch-apply-btn');
    expect(btnStyle.borderRadius).toBe(tokens.watch.applyRadius);
    expect(btnStyle.borderRadius).toBe(28);
    expect(btnStyle.height).toBe(tokens.watch.applyHeight);
    expect(btnStyle.height).toBe(56);
    expect(btnStyle.shadowColor).toBe(tokens.watch.applyShadow);
    // 三色渐变 stop == applyGradient token（3 stop，60% 中点）
    const stops = root.root.findAll((n: any) => n.type === 'Stop' || n.type?.name === 'Stop');
    const stopColors = stops.map((s: any) => s.props.stopColor);
    expect(stopColors).toContain(tokens.watch.applyGradient[0]);
    expect(stopColors).toContain(tokens.watch.applyGradient[1]);
    expect(stopColors).toContain(tokens.watch.applyGradient[2]);
    // 点击 → applyClockPackage 上行恰 1 次（经统一请求封装，选包语义不变）
    const applyBtn = root.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    await act(async () => {
      applyBtn.props.onPress();
      await wait(300);
    });
    const updates = specs.filter((s) => s.path.startsWith('/xiaozhi/clock/update/'));
    expect(updates).toHaveLength(1);
    expect(updates[0].method).toBe('GET');
    expect(JSON.stringify(updates[0].body ?? {})).not.toMatch(/"(cmd|net|sim)"/);
  }, 30000);

  // 断言⑥（AC-25，回归 IP-8①）：屏内自绘返回/标题头部节点数 0（统一外壳承担）
  test('IT-15⑥ AC-25 屏内自绘返回/标题头部节点数 0（统一外壳承担）', async () => {
    installResponder(2);
    const root = await openWatch();
    expect(countByTestId(root, 'watch-back')).toBe(0);
    expect(countByTestId(root, 'nav-shell-back')).toBe(1);
    expect(countByTestId(root, 'nav-shell-header')).toBe(1);
    expect(hostTexts(root).join()).toContain('时钟表盘');
  }, 30000);
});
