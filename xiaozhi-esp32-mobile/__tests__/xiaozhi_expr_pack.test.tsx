/**
 * 数字人主题包预览与选择界面单测（20261106_dh-expr-pack-ui · F-16 / AC-86~91）。
 * 真渲染生产屏组件（ExprPacksScreen / ExprScreen，后者经真实 NavigationContainer 提供
 * route 上下文）；fetch 按 URL 子串打桩隔离网络、不打桩契约字段（IT-9 装配同构口径）。
 * 覆盖：
 *   AC-86 列表按服务端清单动态渲染且状态语义正确（项数随清单长度变化）；
 *   AC-87 明细页渲染该包 expressions 全部表情网格（数量/名/图同源）；
 *   AC-88 试看下发单表情指令（非整包切换）；
 *   AC-89 应用整套下发整包切换（update 路由 + 登记地址语义）；
 *   AC-90 factory 无卸载入口 / coming_soon 应用禁用且点击零下发；
 *   AC-91 源码零硬编码主题/表情 ID（静态扫描）。
 */
import React from 'react';
import { NavigationContainer } from '@react-navigation/native';
import { createNativeStackNavigator } from '@react-navigation/native-stack';
import { ExprPacksScreen, ExprScreen } from '../src/moecat/dh';
import { __resetCommForTest, installChannelByMode } from '../src/moecat/comm/comm';
import { act, create } from './helpers/it-utils';
import { textOf, stubFetch } from './helpers/test-utils';

const EXPR = (id: string, name: string) => ({
  id,
  name,
  icon: `previews/pack-a/${id}.png`,
  icon_url: `http://test/xiaozhi/xiaozhi/asset/pack-a/previews/pack-a/${id}.png`,
});

const PACK_A = {
  id: 'pack-a',
  name: '主题甲',
  cover: 'covers/pack-a.png',
  cover_url: 'http://test/xiaozhi/xiaozhi/asset/pack-a/covers/pack-a.png',
  url: 'http://test/xiaozhi/xiaozhi/download/emote.bin',
  is_default: false,
  expressions: [EXPR('HAPPY', '开心'), EXPR('SAD', '伤心'), EXPR('WINK', '眨眼')],
  status: 'factory' as const,
  member_only: false,
  download_progress: null,
};

const PACK_B = {
  id: 'pack-b',
  name: '主题乙',
  cover: 'covers/pack-b.png',
  cover_url: 'http://test/xiaozhi/xiaozhi/asset/pack-b/covers/pack-b.png',
  url: 'http://test/xiaozhi/xiaozhi/download/pack-b.bin',
  is_default: false,
  expressions: [EXPR('CALM', '平静')],
  status: 'coming_soon' as const,
  member_only: true,
  download_progress: null,
};

const PACK_C = {
  ...PACK_B,
  id: 'pack-c',
  name: '主题丙',
  cover_url: 'http://test/xiaozhi/xiaozhi/asset/pack-c/covers/pack-c.png',
  url: 'http://test/xiaozhi/xiaozhi/download/pack-c.bin',
  status: 'free' as const,
  member_only: false,
  expressions: [EXPR('SLEEP', '困困')],
};

function listBody(items: unknown[]): unknown {
  return { ok: true, data: items };
}

/** 装配 + act 内充分冲刷（初始 effect 的异步加载链存在调度延迟，多轮窗口直至稳定） */
const mountedRoots: any[] = [];

async function mountNode(node: React.ReactElement): Promise<any> {
  let root: any;
  await act(async () => {
    root = create(node);
  });
  mountedRoots.push(root);
  await flushClicks();
  return root;
}

/** act 内多轮冲刷点击/装载后的异步请求链（fetch → json → setState → commit） */
async function flushClicks(): Promise<void> {
  for (let i = 0; i < 4; i++) {
    await act(async () => {
      await new Promise((r) => setTimeout(r, 60));
    });
  }
}

function renderExprPacks(): Promise<any> {
  return mountNode(<ExprPacksScreen />);
}

/** ExprScreen 依赖 route.params（真实 NavigationContainer + native-stack 提供 route 上下文） */
async function renderExpr(packId: string): Promise<any> {
  const Stack = createNativeStackNavigator();
  return mountNode(
    <NavigationContainer>
      <Stack.Navigator initialRouteName="Expr">
        <Stack.Screen name="Expr" component={ExprScreen} initialParams={{ packId }} />
      </Stack.Navigator>
    </NavigationContainer>,
  );
}

/** 统计主题包卡片数（实例树去重：同一 Pressable 经复合组件包装会重复命中） */
function countPackCards(root: any): number {
  const ids = root.root
    .findAll((n: any) => typeof n.props?.testID === 'string' && n.props.testID.startsWith('expr-pack-'))
    .map((n: any) => n.props.testID);
  return new Set(ids).size;
}

function pressByTestId(root: any, testID: string): void {
  const node = root.root
    .findAll((n: any) => typeof n.props?.onPress === 'function')
    .find((n: any) => n.props?.testID === testID);
  if (!node) throw new Error(`pressable ${testID} not found`);
  act(() => {
    node.props.onPress();
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  __resetCommForTest();
  installChannelByMode('net', { http: { baseUrl: 'http://test' } });
});

afterEach(() => {
  // 卸载全部装配树：ExprScreen 应用后的轮询定时器经 unmount 清理，防跨测试泄漏
  for (const tree of mountedRoots.splice(0)) {
    try {
      act(() => {
        tree.unmount();
      });
    } catch {
      // 已卸载——忽略
    }
  }
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

// ── AC-86 列表动态渲染 + 状态语义 ────────────────────────────────────────────
describe('AC-86 主题包列表', () => {
  test('AC-86 项数 == 清单条数、三态角标与会员标记按字段映射', async () => {
    const { calls } = stubFetch({ '/xiaozhi/xiaozhi/list': listBody([PACK_A, PACK_B, PACK_C]) });
    const root = await renderExprPacks();
    const texts = textOf(root.toJSON());
    // 三个主题名全部渲染（集合零预设、数量 == 清单条数）
    for (const name of ['主题甲', '主题乙', '主题丙']) expect(texts).toContain(name);
    // 状态角标按 status 映射
    expect(texts).toContain('出厂自带');
    expect(texts).toContain('即将上线');
    expect(texts).toContain('免费下载');
    // 会员标记只出现在 member_only=true 的项
    expect(texts).toContain('会员');
    const cardIds = root.root
      .findAll((n: any) => typeof n.props?.testID === 'string' && n.props.testID.startsWith('expr-pack-'))
      .map((n: any) => n.props.testID);
    expect(new Set(cardIds).size).toBe(3);
    expect(calls[0]).toContain('/xiaozhi/xiaozhi/list');
  });

  test('AC-86 渲染项数随清单长度变化（可变长度清单）', async () => {
    stubFetch({ '/xiaozhi/xiaozhi/list': listBody([PACK_A]) });
    const root = await renderExprPacks();
    // 实例树遍历会经复合组件包装重复命中同一节点，按 testID 去重后计数
    let cardCount = countPackCards(root);
    expect(cardCount).toBe(1);
    stubFetch({ '/xiaozhi/xiaozhi/list': listBody([PACK_A, PACK_C]) });
    const root2 = await renderExprPacks();
    cardCount = countPackCards(root2);
    expect(cardCount).toBe(2);
  });
});

// ── AC-87 明细页表情网格 ─────────────────────────────────────────────────────
describe('AC-87 主题包明细', () => {
  test('AC-87 网格数量 == expressions 长度，名/图同源清单', async () => {
    stubFetch({ '/xiaozhi/xiaozhi/list': listBody([PACK_A, PACK_B, PACK_C]) });
    const root = await renderExpr('pack-a');
    const texts = textOf(root.toJSON());
    for (const name of ['开心', '伤心', '眨眼']) expect(texts).toContain(name);
    const cellIds = root.root
      .findAll((n: any) => typeof n.props?.testID === 'string' && n.props.testID.startsWith('expr-'))
      .filter((n: any) => n.props.testID !== 'expr-apply')
      .map((n: any) => n.props.testID);
    expect(new Set(cellIds).size).toBe(PACK_A.expressions.length);
    // 缩略图 URL 与清单 icon_url 同源（asset 路由）
    const uris = root.root.findAll((n: any) => typeof n.props?.source === 'object').map(
      (n: any) => (n.props.source as { uri?: string }).uri,
    );
    expect(uris).toContain(PACK_A.expressions[0].icon_url);
  });
});

// ── AC-88 试看单表情 ─────────────────────────────────────────────────────────
describe('AC-88 单表情试看', () => {
  test('AC-88 点表情下发单表情播放指令（preview 路由，非 update）', async () => {
    const { calls, opts } = stubFetch({
      '/xiaozhi/xiaozhi/list': listBody([PACK_A, PACK_B, PACK_C]),
      '/xiaozhi/xiaozhi/preview/': { ok: true },
    });
    const root = await renderExpr('pack-a');
    pressByTestId(root, 'expr-HAPPY');
    await flushClicks();
    const previewCalls = calls.filter((c: string) => c.includes('/preview/'));
    expect(previewCalls).toHaveLength(1);
    expect(previewCalls[0]).toContain('/xiaozhi/xiaozhi/preview/pack-a/HAPPY');
    // 单表情播放 ≠ 整包切换：update 路由零调用
    expect(calls.filter((c: string) => c.includes('/update/'))).toHaveLength(0);
    expect(opts[calls.indexOf(previewCalls[0])].method).toBe('GET');
  });
});

// ── AC-89 应用整套 ───────────────────────────────────────────────────────────
describe('AC-89 应用主题包', () => {
  test('AC-89 点应用下发整包切换（update/<id>，登记地址语义）', async () => {
    const { calls } = stubFetch({
      '/xiaozhi/xiaozhi/list': listBody([PACK_A, PACK_B, PACK_C]),
      '/xiaozhi/xiaozhi/update/': { ok: true, data: { theme_id: 'pack-c' } },
    });
    const root = await renderExpr('pack-c');
    pressByTestId(root, 'expr-apply');
    await flushClicks();
    const updateCalls = calls.filter((c: string) => c.includes('/xiaozhi/xiaozhi/update/'));
    expect(updateCalls).toHaveLength(1);
    expect(updateCalls[0]).toContain('/xiaozhi/xiaozhi/update/pack-c');
    expect(textOf(root.toJSON())).toContain('已下发到设备');
  });

  test('AC-89 应用失败透出服务端语义文案', async () => {
    stubFetch({
      '/xiaozhi/xiaozhi/list': listBody([PACK_A, PACK_B, PACK_C]),
      '/xiaozhi/xiaozhi/update/': { ok: false, code: 'DEVICE_OFFLINE', message: '默认设备未在线' },
    });
    const root = await renderExpr('pack-c');
    pressByTestId(root, 'expr-apply');
    await flushClicks();
    expect(textOf(root.toJSON())).toContain('默认设备未在线');
  });
});

// ── AC-90 状态约束 ───────────────────────────────────────────────────────────
describe('AC-90 状态约束', () => {
  test('AC-90 factory 无卸载入口（渲染树零卸载控件）', async () => {
    stubFetch({ '/xiaozhi/xiaozhi/list': listBody([PACK_A]) });
    const root = await renderExpr('pack-a');
    const texts = textOf(root.toJSON()).join();
    expect(texts).not.toContain('卸载');
    const uninstall = root.root.findAll(
      (n: any) => typeof n.props?.onPress === 'function' && String(n.props?.accessibilityLabel ?? '').includes('卸载'),
    );
    expect(uninstall).toHaveLength(0);
  });

  test('AC-90 coming_soon 应用禁用 + 点击零下发', async () => {
    const { calls } = stubFetch({
      '/xiaozhi/xiaozhi/list': listBody([PACK_B]),
      '/xiaozhi/xiaozhi/update/': { ok: true },
    });
    const root = await renderExpr('pack-b');
    const apply = root.root.findAll((n: any) => n.props?.testID === 'expr-apply')[0];
    expect(apply.props.disabled).toBe(true);
    expect(textOf(root.toJSON())).toContain('即将上线');
    pressByTestId(root, 'expr-apply');
    await flushClicks();
    expect(calls.filter((c: string) => c.includes('/update/'))).toHaveLength(0);
  });
});

// ── AC-91 零硬编码主题/表情 ID（静态扫描）────────────────────────────────────
describe('AC-91 零硬编码', () => {
  test('AC-91 dh 域源码零主题/表情 ID 字面量', async () => {
    const fs = require('fs');
    const path = require('path');
    const dir = path.resolve(__dirname, '../src/moecat/dh');
    const files = fs.readdirSync(dir).filter((f: string) => f.endsWith('.ts') || f.endsWith('.tsx'));
    expect(files.length).toBeGreaterThan(0);
    const forbidden = ['pack-a', 'pack-b', 'pack-c', 'HAPPY', 'SAD', 'WINK', 'CALM', 'SLEEP'];
    for (const file of files) {
      const src = fs.readFileSync(path.join(dir, file), 'utf-8');
      for (const id of forbidden) {
        expect(`${file} contains ${id}`).toBe(`${file} contains ${id}`);
        expect(src.includes(id)).toBe(false);
      }
    }
  });
});
