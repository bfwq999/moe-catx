/**
 * T8 / IT-13 mobile 段（WatchClockThemeIT）：Watch 屏选包 → 统一请求封装 → 固定服务端响应。
 * 装配同构：真实 WatchScreen + 真实 comm/request + sim 通道（仅服务端网络经 responder 固定），
 * 文案与色值均取真值（i18n / tokens）；断言 AC-23 / AC-22 / IT-13① / IT-13④。
 */
/* eslint-disable @typescript-eslint/no-explicit-any */
import React from 'react';
import { WatchScreen } from '../../src/moecat/watch/WatchScreen';
import { MOECAT_SCREENS } from '../../src/moecat/nav/registry';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import {
  installSimChannel,
  resetAllRegistries,
  hostTexts,
  act,
  create,
} from '../helpers/it-utils';

const WEEK_PACK = {
  id: 'week-7d',
  name: '按周表盘包',
  package_type: 'week',
  items: [0, 1, 2, 3, 4, 5, 6].map((weekday) => ({ weekday, theme_id: `t${weekday}`, name: `星期${weekday}` })),
};

const NORMAL_PACK = {
  id: 'normal-1',
  name: '固定表盘包',
  package_type: 'normal',
  default_theme_id: 'fixed',
  items: [{ weekday: 0, theme_id: 'fixed', name: '固定主题' }],
};

function ok(data: unknown): any {
  return { ok: true, code: 'OK', data };
}

let specs: Array<{ method: string; path: string; body?: unknown }> = [];
const trees: any[] = [];

async function renderWatch(): Promise<any> {
  let tree: any;
  // 首个 act 结束后才 flush useEffect（load 发出请求）；第二个 act 内等过 120ms 合并窗口并 flush 状态更新
  await act(async () => {
    tree = create(<WatchScreen />);
  });
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 180));
  });
  trees.push(tree);
  return tree;
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  specs = [];
  resetAllRegistries();
  installSimChannel();
  registerSimResponder((spec) => {
    specs.push(spec);
    if (spec.path === '/xiaozhi/clock/today') {
      return ok({ success: true, code: 'OK', clock_id: 'monday', url: 'http://fixture/monday.clkp' });
    }
    if (spec.path === '/xiaozhi/clock/list') {
      return ok({ success: true, code: 'OK', items: [WEEK_PACK, NORMAL_PACK] });
    }
    if (spec.path.startsWith('/xiaozhi/clock/update/')) {
      return ok({ success: true, code: 'OK' });
    }
    return { ok: false, code: 'NOT_FOUND', message: '未登记的 fixture 路径' };
  });
});

afterEach(() => {
  registerSimResponder(null);
  for (const tree of trees.splice(0)) {
    try {
      act(() => tree.unmount());
    } catch {
      // 已卸载——忽略
    }
  }
  jest.restoreAllMocks();
});

/** 宿主 JSON 树按 testID 计数（一节点一计，防实例树透传重复计入） */
function hostTreeCount(tree: any, testId: string): number {
  let count = 0;
  const walk = (node: any): void => {
    if (!node) return;
    if (node.props?.testID === testId) count += 1;
    for (const child of node.children ?? []) walk(child);
  };
  walk(tree.toJSON());
  return count;
}

describe('WatchClockThemeIT（IT-13 mobile 段 / T8）', () => {
  it('IT-13① week 选中呈现 7 张星期网格卡（统一样式、不区分今天，AC-32 口径），包清单经 i18n 键渲染', async () => {
    const tree = await renderWatch();
    const texts = hostTexts(tree).join('|');
    // 初始选中置顶项 = week 包 → 星期网格 7 卡（统一样式、不区分今天；items 名称不再逐卡呈现）
    expect(hostTreeCount(tree, 'watch-week-grid')).toBe(1);
    for (let weekday = 1; weekday <= 7; weekday += 1) {
      expect(hostTreeCount(tree, `watch-week-card-${weekday}`)).toBe(1);
    }
    for (const day of ['星期一', '星期二', '星期三', '星期四', '星期五', '星期六', '星期日']) {
      expect(texts).toContain(day);
    }
    expect(texts).not.toContain('watch.type.week');
    expect(texts).not.toContain('watch.type.normal');
    expect(specs.filter((s) => s.path === '/xiaozhi/clock/list')).toHaveLength(1);
  });

  it('IT-13① 点「应用」经统一请求封装发出 GET /clock/update/{id}，请求体无演示命令字面量', async () => {
    const tree = await renderWatch();
    const applyBtn = tree.root
      .findAll((n: any) => typeof n.props?.onPress === 'function')
      .find((n: any) => n.props?.testID === 'watch-apply-btn');
    expect(applyBtn).toBeDefined();
    await act(async () => {
      applyBtn.props.onPress();
    });
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 180));
    });
    const update = specs.find((s) => s.path === `/xiaozhi/clock/update/${WEEK_PACK.id}`);
    expect(update).toBeDefined();
    expect(update?.method).toBe('GET');
    expect(JSON.stringify(update?.body ?? {})).not.toMatch(/"(cmd|net|sim)"/);
  });

  it('IT-13① 两个端点同时失败时显示 i18n 错误文案（零中文硬编码）', async () => {
    registerSimResponder(() => ({ ok: false, code: 'SERVER_ERROR', message: 'fixture 失败' }));
    const tree = await renderWatch();
    expect(hostTexts(tree)).toContain('加载失败，请稍后重试');
  });

  it('IT-13④ 旧屏 ClockScreen 不在 Moe-Cat 导航可达入口内', () => {
    const ids = MOECAT_SCREENS.map((s) => s.id);
    expect(ids).not.toContain('ClockScreen');
    expect(ids).toContain('Watch');
  });
});
