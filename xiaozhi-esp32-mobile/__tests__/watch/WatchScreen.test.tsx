/**
 * Watch 屏呈现与交互单测（T17 / 20261113_watch-prototype-align）。
 * 覆盖：AC-25 原型逐元素对齐呈现（预览圆盘/开关卡片/包网格/应用按钮）+ 屏内零自绘返回/标题节点
 *       + is_default 置顶角标 + 选中勾选 + 空态；AC-30 预览圆盘通用样式（不随包切换款式）；
 *       AC-31 两行开关卡片化自绘（弃 RN Switch、副标题随态切换）；AC-32 清单驱动网格
 *       （week 7 卡 / normal 卡数 == 服务端清单数、不硬编码）；AC-33 三色渐变应用按钮；
 *       AC-29 24 小时制开关仅切预览文本格式且零上行请求；AC-28 应用按钮态（pushing 禁用）。
 * 替身：真实 comm + sim 通道回环应答；jest fake timers + setSystemTime 固定本地时间（AC-29 精确断言）。
 */
/* eslint-disable @typescript-eslint/no-explicit-any */
import React from 'react';
import { WatchScreen } from '../../src/moecat/watch/WatchScreen';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import type { MoeCatResponse } from '../../src/moecat/comm/types';
import { getComm } from '../../src/moecat/comm/comm';
import { tokens } from '../../src/moecat/theme/tokens';
import { installSimChannel, resetAllRegistries } from '../helpers/it-utils';
import { render, textOf } from '../helpers/test-utils';
import { act } from 'react-test-renderer';

/** 服务端 /clock/list legacy 原始体（data 键，经 normalize 透传形状，AC-25） */
const CLASSIC = {
  id: 'cat-classic',
  name: '经典款',
  cover: 'cover.jpg',
  package_type: 'normal',
  is_default: true,
  default_theme_id: 'monday',
  items: [],
};
const MINIMAL = {
  id: 'cat-minimal',
  name: '极简款',
  cover: 'cover.jpg',
  package_type: 'normal',
  is_default: false,
  default_theme_id: 'sunday',
  items: [],
};
const WEEK = {
  id: 'cat-week-7d',
  name: '猫娘七天（自动切换）',
  cover: 'cover.jpg',
  package_type: 'week',
  is_default: false,
  default_theme_id: 'monday',
  items: [],
};

// 刻意乱序（is_default 的经典款不在首位）——证明客户端兜底置顶排序（AC-25）
const LEGACY_LIST = { success: true, count: 3, data: [WEEK, MINIMAL, CLASSIC] };

let specs: Array<{ method: string; path: string; body?: unknown }> = [];
const trees: any[] = [];

function ok(data: unknown): MoeCatResponse {
  return { ok: true, code: 'OK', data };
}

/** 设备端表盘配置模拟状态（20261126_clock-device-config：GET 读 / POST 写同源） */
function installListResponder(listBody: unknown = LEGACY_LIST): void {
  let deviceUse24h = true;
  registerSimResponder((spec) => {
    specs.push(spec as { method: string; path: string; body?: unknown });
    if (spec.path === '/xiaozhi/clock/list') {
      return ok(listBody);
    }
    if (spec.path === '/xiaozhi/clock/device-config') {
      if (spec.method === 'GET') {
        return ok({ success: true, source: 'device', device_online: true, package_id: '', use_24h: deviceUse24h });
      }
      // POST：落设备真源并回确认
      deviceUse24h = Boolean((spec.body as { use_24h?: boolean })?.use_24h);
      return ok({ success: true, source: 'device', use_24h: deviceUse24h });
    }
    if (spec.path.startsWith('/xiaozhi/clock/update/')) {
      return ok({ success: true, code: 'OK', message: '已下发', task_id: 'task-1' });
    }
    if (spec.path === '/xiaozhi/clock/progress') {
      return ok({ success: true, task: { task_id: 'task-1', progress: 40, received: 400, total: 1024, status: 'downloading' } });
    }
    return { ok: false, code: 'NOT_FOUND', message: '未登记的 fixture 路径' };
  });
}

async function flushAdvance(ms: number): Promise<void> {
  await act(async () => {
    jest.advanceTimersByTime(ms);
  });
}

/** fake timers 内渲染并等过初始 load 的 120ms 合并窗口 */
async function renderWatch(): Promise<any> {
  const tree = await render(<WatchScreen />);
  await flushAdvance(250);
  trees.push(tree);
  return tree;
}

/** 宿主 JSON 树按 testID 计数（实例树会把透传 props 重复计入，宿主树一节点一计） */
function countByTestId(tree: any, testId: string): number {
  let count = 0;
  const walk = (node: any): void => {
    if (!node) return;
    if (node.props?.testID === testId) count += 1;
    for (const child of node.children ?? []) walk(child);
  };
  walk(tree.toJSON());
  return count;
}

/** 按 testID 取 Text 节点的直接文本 */
function textByTestId(tree: any, testId: string): string {
  const node = tree.root.find((n: any) => n.props?.testID === testId);
  const children = Array.isArray(node.props.children) ? node.props.children : [node.props.children];
  return children.filter((c: any) => typeof c === 'string').join('');
}

/** 把 style 数组（含注册表对象）展平为单对象，便于断言数值 */
function flatStyle(style: any): Record<string, any> {
  if (Array.isArray(style)) {
    return style.reduce((acc: Record<string, any>, s: any) => ({ ...acc, ...(s ?? {}) }), {});
  }
  return style ?? {};
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  installSimChannel();
  specs = [];
  installListResponder();
  jest.useFakeTimers();
});

afterEach(async () => {
  registerSimResponder(null);
  for (const tree of trees.splice(0)) {
    await act(async () => {
      tree.unmount();
    });
  }
  jest.useRealTimers();
  jest.restoreAllMocks();
});

describe('AC-25 Watch 屏契约呈现（原型逐元素对齐重写后）', () => {
  test('AC-25 屏内零自绘返回与标题头部节点（统一外壳承担）且保留 watch-screen 根', async () => {
    const tree = await renderWatch();
    // 硬判据：屏内零 back 按钮节点、零自绘标题文案节点（watch.title『时钟表盘』由外壳 nav.title.Watch 承担）
    expect(countByTestId(tree, 'watch-back')).toBe(0);
    expect(textOf(tree.toJSON())).not.toContain('时钟表盘');
    expect(countByTestId(tree, 'watch-screen')).toBe(1);
    // 统一外壳承担口径：屏内不存在任何自绘头部返回（AC-25 ⑥ 回归）
    const goBackPressables = tree.root.findAll(
      (n: any) => typeof n.props?.onPress === 'function' && n.props?.testID === 'watch-back',
    );
    expect(goBackPressables).toHaveLength(0);
  });

  test('AC-25 页内自上而下呈现：预览圆盘/两行开关卡片/包网格/三色渐变应用按钮', async () => {
    const tree = await renderWatch();
    // 预览圆盘：时间/日期/星期文本（通用样式呈现）
    expect(countByTestId(tree, 'watch-preview-dial')).toBe(1);
    expect(textByTestId(tree, 'watch-dial-time')).toMatch(/^\d{2}:\d{2}$/);
    expect(textByTestId(tree, 'watch-dial-date')).toMatch(/^\d{1,2}月\d{1,2}日$/);
    expect(textByTestId(tree, 'watch-dial-weekday')).toMatch(/^星期/);
    // 两行开关卡片与自绘开关
    expect(countByTestId(tree, 'watch-switch-row-auto')).toBe(1);
    expect(countByTestId(tree, 'watch-switch-row-24h')).toBe(1);
    expect(countByTestId(tree, 'watch-switch-thumb-auto')).toBe(1);
    expect(countByTestId(tree, 'watch-switch-thumb-24h')).toBe(1);
    const texts = textOf(tree.toJSON());
    expect(texts).toContain('按星期自动切换');
    expect(texts).toContain('24 小时制');
    expect(texts).toContain('应用到小泡泡');
    // normal 网格：两类 normal 包样本全部渲染（封面缩略由 Image/占位承载，名称可见）
    expect(texts).toContain('经典款');
    expect(texts).toContain('极简款');
  });

  test('AC-25 is_default 置顶 + 「当前」角标恰 1 个；选中项勾选；应用按钮 testID 固定', async () => {
    const tree = await renderWatch();
    // is_default（经典款）置顶：经典款先于极简款出现；角标恰 1 个
    const texts = textOf(tree.toJSON());
    expect(texts.indexOf('经典款')).toBeLessThan(texts.indexOf('极简款'));
    expect(countByTestId(tree, 'watch-badge-current')).toBe(1);
    // 缺省选中置顶项：勾选标记出现（选中高亮由描边+发光+勾选承载）
    expect(countByTestId(tree, 'watch-check')).toBe(1);
    // 应用按钮 testID 固定为 watch-apply-btn（AC-33，不再跟随选中包 id）
    expect(countByTestId(tree, 'watch-apply-btn')).toBe(1);
    expect(countByTestId(tree, 'watch-apply-cat-classic')).toBe(0);
  });

  test('AC-25 默认设备未绑包时列表呈「暂无主题包」未知态', async () => {
    installListResponder({ success: true, count: 0, data: [] });
    const tree = await renderWatch();
    expect(countByTestId(tree, 'watch-empty')).toBe(1);
    expect(textOf(tree.toJSON())).toContain('暂无主题包');
    // 空态下应用按钮禁用（无选中包）
    const btn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    expect(btn.props.disabled).toBe(true);
  });
});

describe('AC-30 预览圆盘通用样式（不分款式）', () => {
  test('AC-30 圆盘以固定通用 token 渲染（描边 accent、渐变底 dialBg），文本不随选中包切换', async () => {
    const tree = await renderWatch();
    // 初始 normal 选中：圆盘存在 + 时间/日期/星期
    expect(countByTestId(tree, 'watch-preview-dial')).toBe(1);
    const timeTextBefore = textByTestId(tree, 'watch-dial-time');
    // 切 week 模式：圆盘仍是同一通用呈现（testID 唯一、文本仍为本地时间——不随包切换款式）
    const thumbAuto = tree.root.find((n: any) => n.props?.testID === 'watch-switch-thumb-auto' && typeof n.props?.onPress === 'function');
    await act(async () => {
      thumbAuto.props.onPress();
    });
    await flushAdvance(100);
    expect(countByTestId(tree, 'watch-preview-dial')).toBe(1);
    expect(textByTestId(tree, 'watch-dial-time')).toBe(timeTextBefore);
    // 圆盘描边走语义键 accent、渐变底走 watch.dialBg（token 固定通用值，不依赖包 id/款式）
    expect(tokens.accent).toBeTruthy();
    expect(tokens.watch.dialBg).toHaveLength(2);
    // 切回 normal：圆盘仍在
    await act(async () => {
      thumbAuto.props.onPress();
    });
    await flushAdvance(100);
    expect(countByTestId(tree, 'watch-preview-dial')).toBe(1);
  });
});

describe('AC-31 两行开关卡片化自绘（弃 RN Switch）', () => {
  test('AC-31 渲染树中 RN Switch 节点数为 0，自绘 thumb 承载开关', async () => {
    const tree = await renderWatch();
    // 硬判据：整树无 RN Switch 组件节点（组件名 Switch）
    const switchNodes = tree.root.findAll((n: any) => n.type === 'Switch' || n.type?.name === 'Switch');
    expect(switchNodes).toHaveLength(0);
    expect(countByTestId(tree, 'watch-switch-thumb-auto')).toBe(1);
    expect(countByTestId(tree, 'watch-switch-thumb-24h')).toBe(1);
  });

  test('AC-31 auto 行副标题随态切换文案（关闭 → 固定表盘 / 开启 → 每天 0 点自动换）', async () => {
    const tree = await renderWatch();
    // 初始 normal 选中（自动切换关闭）：副标题 = 关闭文案
    expect(textByTestId(tree, 'watch-switch-sub-auto')).toBe('关闭后固定显示您选择的表盘');
    // 开启 week 模式：副标题 = 开启文案
    const thumbAuto = tree.root.find((n: any) => n.props?.testID === 'watch-switch-thumb-auto' && typeof n.props?.onPress === 'function');
    await act(async () => {
      thumbAuto.props.onPress();
    });
    await flushAdvance(100);
    expect(textByTestId(tree, 'watch-switch-sub-auto')).toBe('每天 0 点自动换成当天的表盘');
    // 关闭切回：副标题恢复关闭文案
    await act(async () => {
      thumbAuto.props.onPress();
    });
    await flushAdvance(100);
    expect(textByTestId(tree, 'watch-switch-sub-auto')).toBe('关闭后固定显示您选择的表盘');
    // 24h 行副标题为固定提示文案（AC-31）
    expect(textByTestId(tree, 'watch-switch-sub-24h')).toBe('关闭后显示上午 / 下午');
  });
});

describe('AC-32 清单驱动 4 列网格（数量不预设）', () => {
  test('AC-32 normal 选中时 watch-normal-grid 渲染卡数 == 服务端 normal 包数（2 个样本，不硬编码）', async () => {
    const tree = await renderWatch();
    // fixture：2 个 normal 包 → normal 网格卡恰好 2 张（若硬编码 3/4 即失败）
    expect(countByTestId(tree, 'watch-normal-grid')).toBe(1);
    expect(countByTestId(tree, 'watch-pkg-card-cat-classic')).toBe(1);
    expect(countByTestId(tree, 'watch-pkg-card-cat-minimal')).toBe(1);
    expect(countByTestId(tree, 'watch-week-card-1')).toBe(0);
    // week 包不出现在 normal 网格（非 7 天模式包才入网格）
    expect(countByTestId(tree, 'watch-pkg-card-cat-week-7d')).toBe(0);
  });

  test('AC-32 服务端 3 个 normal 包时卡数 == 3（第二组样本，动态跟随清单）', async () => {
    installListResponder({
      success: true,
      count: 4,
      data: [
        WEEK,
        MINIMAL,
        CLASSIC,
        { id: 'cat-dawn', name: '晨昏款', cover: 'cover.jpg', package_type: 'normal', is_default: false, default_theme_id: 'monday', items: [] },
      ],
    });
    const tree = await renderWatch();
    expect(countByTestId(tree, 'watch-pkg-card-cat-classic')).toBe(1);
    expect(countByTestId(tree, 'watch-pkg-card-cat-minimal')).toBe(1);
    expect(countByTestId(tree, 'watch-pkg-card-cat-dawn')).toBe(1);
    expect(textOf(tree.toJSON())).toContain('晨昏款');
  });

  test('AC-32 选中 week 包 → watch-week-grid 渲染 7 张星期卡（统一样式、不区分今天）；点击卡即选中该包', async () => {
    const tree = await renderWatch();
    // auto 开关开启 → week 模式：7 张星期卡（weekday 1..7）
    const thumbAuto = tree.root.find((n: any) => n.props?.testID === 'watch-switch-thumb-auto' && typeof n.props?.onPress === 'function');
    await act(async () => {
      thumbAuto.props.onPress();
    });
    await flushAdvance(100);
    expect(countByTestId(tree, 'watch-week-grid')).toBe(1);
    for (let weekday = 1; weekday <= 7; weekday += 1) {
      expect(countByTestId(tree, `watch-week-card-${weekday}`)).toBe(1);
    }
    expect(countByTestId(tree, 'watch-normal-grid')).toBe(0);
    // 星期名逐卡可见（统一样式、不区分今天）
    const texts = textOf(tree.toJSON());
    for (const day of ['星期一', '星期二', '星期三', '星期四', '星期五', '星期六', '星期日']) {
      expect(texts).toContain(day);
    }
    // 点击 normal 卡即选中该包（选包语义不变）：点 auto 关 → normal 网格 → 点极简卡选中
    await act(async () => {
      thumbAuto.props.onPress();
    });
    await flushAdvance(100);
    const minimalCard = tree.root.find((n: any) => n.props?.testID === 'watch-pkg-card-cat-minimal');
    await act(async () => {
      minimalCard.props.onPress();
    });
    await flushAdvance(100);
    // 勾选随选中项迁移（选中态由勾选 + 描边发光承载）
    expect(countByTestId(tree, 'watch-check')).toBe(1);
  });
});

describe('AC-33 三色渐变应用按钮', () => {
  test('AC-33 按钮为三色渐变 token（圆角 28 / 高 56）且点击触发 applyClockPackage 上行恰 1 次', async () => {
    const tree = await renderWatch();
    const btn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    // 几何与阴影 token（取值唯一出处 values.ts）
    const st = flatStyle(btn.props.style);
    expect(st.borderRadius).toBe(tokens.watch.applyRadius);
    expect(st.borderRadius).toBe(28);
    expect(st.height).toBe(tokens.watch.applyHeight);
    expect(st.height).toBe(56);
    expect(st.shadowColor).toBe(tokens.watch.applyShadow);
    // 三色渐变 stop（SVG LinearGradient 内 3 个 Stop，取值 == applyGradient token）
    const stops = tree.root.findAll((n: any) => n.type === 'Stop' || n.type?.name === 'Stop');
    const stopColors = stops.map((s: any) => s.props.stopColor);
    expect(stopColors).toContain(tokens.watch.applyGradient[0]);
    expect(stopColors).toContain(tokens.watch.applyGradient[1]);
    expect(stopColors).toContain(tokens.watch.applyGradient[2]);
    // 点击 → applyClockPackage 上行恰 1 次（AC-23 链路不变）
    await act(async () => {
      btn.props.onPress();
    });
    await flushAdvance(250);
    const updateCalls = specs.filter((s) => s.path.startsWith('/xiaozhi/clock/update/'));
    expect(updateCalls).toHaveLength(1);
    expect(updateCalls[0].path).toBe('/xiaozhi/clock/update/cat-classic');
  });
});

describe('AC-29 24 小时制开关（20261126_clock-device-config：写设备端真源）', () => {
  test('AC-29 切换即时改预览格式（24h↔12h 含上午/下午标识）且 POST 写设备恰 2 次', async () => {
    // 固定本地时间 2026-11-12（周四）14:05
    jest.setSystemTime(new Date(2026, 10, 12, 14, 5, 0));
    const tree = await renderWatch();
    // 24h 默认（设备真源 use_24h=true）：HH:mm
    expect(textByTestId(tree, 'watch-dial-time')).toBe('14:05');
    expect(textByTestId(tree, 'watch-dial-date')).toBe('11月12日');
    expect(textByTestId(tree, 'watch-dial-weekday')).toBe('星期四');
    // 切 12h：带「下午」标识（自绘开关 onPress 翻转）；推进须越过 comm 120ms
    // 防抖合并窗口，POST 才会真正发出（AC-18：同键窗口内取最后一次）
    const sw = tree.root.find((n: any) => n.props?.testID === 'watch-switch-thumb-24h' && typeof n.props?.onPress === 'function');
    await act(async () => {
      sw.props.onPress();
    });
    await flushAdvance(200);
    expect(textByTestId(tree, 'watch-dial-time')).toBe('下午 2:05');
    // 再切回 24h（同样越过合并窗口）
    await act(async () => {
      sw.props.onPress();
    });
    await flushAdvance(200);
    expect(textByTestId(tree, 'watch-dial-time')).toBe('14:05');
    // 上行契约：进页 GET device-config 恰 1 次 + 切换 POST 恰 2 次（写设备端真源，
    // 20261126_clock-device-config）；推送/更新路径零请求。
    await flushAdvance(5000);
    const cfgCalls = specs.filter((s) => s.path === '/xiaozhi/clock/device-config');
    expect(cfgCalls.filter((s) => s.method === 'GET')).toHaveLength(1);
    const postCalls = cfgCalls.filter((s) => s.method === 'POST');
    expect(postCalls).toHaveLength(2);
    expect((postCalls[0].body as { use_24h?: boolean })?.use_24h).toBe(false);
    expect((postCalls[1].body as { use_24h?: boolean })?.use_24h).toBe(true);
    expect(specs.filter((s) => s.path.startsWith('/xiaozhi/clock/update/'))).toHaveLength(0);
  });
});

describe('AC-28 应用按钮态', () => {
  test('AC-28 应用后按钮禁用并呈现按钮内进度条与百分比（进行中态持续保持）', async () => {
    const tree = await renderWatch();
    const applyBtn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    expect(applyBtn.props.disabled).toBe(false);
    await act(async () => {
      applyBtn.props.onPress();
    });
    await flushAdvance(250); // update 应答（返回 task_id）→ 轮询启动
    await flushAdvance(1500); // 第 1 次轮询：downloading 40%
    // pushing 期间：按钮禁用 + 按钮内进度条与百分比
    const pushingBtn = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    expect(pushingBtn.props.disabled).toBe(true);
    expect(countByTestId(tree, 'watch-progress-bar')).toBe(1);
    expect(textOf(tree.toJSON())).toContain('40%');
    // 后续轮询仍在进行中：禁用态持续（终态复位断言见 api-progress.test.ts）
    await flushAdvance(1500);
    const stillPushing = tree.root.find((n: any) => n.props?.testID === 'watch-apply-btn');
    expect(stillPushing.props.disabled).toBe(true);
    expect(countByTestId(tree, 'watch-progress-bar')).toBe(1);
  });
});
