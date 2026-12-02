/**
 * T14 / IT-3 (MoeCatHomeInteractIT): interact-hint zero-interaction chain + tap-the-terminal
 * reporting chain (integration-test.md IP-3, four assertion groups; tasks.md T14).
 * Real dependencies: real MoeCatApp assembly (zero guards), real InteractHint/EventBar/MoodCard/
 * events.ts, sim channel injection, network spy asserting zero real calls.
 */
import { Text } from 'react-native';
import * as fs from 'fs';
import * as path from 'path';
import { assembleHome } from '../../src/moecat/home/assemble';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
import { getComm } from '../../src/moecat/comm/comm';
import { store } from '../../src/moecat/store/store';
import { installSimChannel, resetAllRegistries, hostTexts, act, mountApp, unmountAllTrees } from '../helpers/it-utils';
import type { SimPushHandle } from '../../src/moecat/comm/channel/sim';

let push: SimPushHandle;

async function inject(n: string, s: number, d?: Record<string, unknown>): Promise<void> {
  await act(async () => {
    push.inject(JSON.stringify({ t: 'evt', n, s, d }));
    await Promise.resolve();
  });
}

/** Source-scan helper over src/moecat/home (mirrors the quickstart S-series mechanics). */
function scanHomeSource(pattern: RegExp): string[] {
  const hits: string[] = [];
  const walk = (dir: string): void => {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) walk(full);
      else if (/\.(ts|tsx)$/.test(entry.name) && pattern.test(fs.readFileSync(full, 'utf8'))) hits.push(full);
    }
  };
  walk('src/moecat/home');
  return hits;
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  assembleHome();
  // 预置非空台账：404 卡槽二分判据 = 台账（2026-11-08 ui.md §3.6），心情卡在台账非空态呈现
  registerDevicesSlice();
  applyServerList([{ id: 'd1', name: '测试设备', isDefault: true }]);
  push = installSimChannel();
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('IP-3 MoeCatHomeInteractIT', () => {
  // 断言①：提示文案节点存在、祖先链无 Pressable/Touchable/Button、无 onPress 系属性；
  // src/moecat/home/ 内该文案字面量命中 0（AC-13）
  test('IP-3① AC-13 hint node is a pure Text with zero event props and no pressable ancestor', async () => {
    const root = await mountApp();
    const hint = root.root.find((n: any) => n.props?.testID === 'home-interact-hint');
    expect(hint).toBeTruthy();
    expect(hint.type).toBe(Text);
    expect(hostTexts(root)).toContain('轻触我，和我互动吧～');
    let node: any = hint;
    while (node) {
      for (const key of ['onPress', 'onPressIn', 'onPressOut', 'onLongPress']) {
        expect(node.props?.[key]).toBeUndefined();
      }
      const typeName = typeof node.type === 'string' ? node.type : String(node.type?.displayName ?? node.type?.name ?? '');
      expect(typeName).not.toMatch(/Pressable|Touchable|Button/);
      node = node.parent;
    }
    // static: the copy literal never appears in the home component sources (resolved via key)
    expect(scanHomeSource(/轻触我/)).toEqual([]);
  });

  // 断言②：对文案节点 press 尝试 → 网络桩 0、分区写入 0、内容不变、不崩溃（AC-14）
  test('IP-3② AC-14 press attempt: zero network, zero partition writes, content unchanged', async () => {
    const root = await mountApp();
    const before = hostTexts(root).join('|');
    const fetchSpy = jest.spyOn(globalThis, 'fetch');
    const writeSpy = jest.spyOn(store, 'write');
    const hint = root.root.find((n: any) => n.props?.testID === 'home-interact-hint');
    await act(async () => {
      hint.props.onPress?.(); // press attempt on a node that carries no handlers
      hint.props.onPressIn?.();
      hint.props.onLongPress?.();
    });
    expect(fetchSpy).not.toHaveBeenCalled();
    expect(writeSpy).not.toHaveBeenCalled();
    expect(hostTexts(root).join('|')).toBe(before);
    writeSpy.mockRestore();
    fetchSpy.mockRestore();
  });

  // 断言③：state(mood) 增量帧 → 心情卡更新；页面零本地 +1 与零 device 直写（静态断言）（AC-15）
  test('IP-3③ AC-15 mood frame back-fills the card; zero local increment and zero device writes', async () => {
    const root = await mountApp();
    await inject('state', 1, { deviceId: 'd1', mood: 30, bound: true }); // bound 驱动徽标；心情卡由台账非空呈现（2026-11-08 卡槽二分）
    const texts = hostTexts(root);
    expect(texts).toContain('30'); // mood card updated from the frame
    expect(texts).toContain('有点失落'); // tier label for 20..39
    // static: no device-partition write and no local mood increment anywhere in the component
    expect(scanHomeSource(/store\.write\(\s*['"]device/)).toEqual([]);
    expect(scanHomeSource(/mood\s*(\+\+|\+=\s*1|\+\s*1)/)).toEqual([]);
  });

  // 断言④：touch 帧 → 事件条新增触摸条目；交互上行请求 0（AC-16）
  test('IP-3④ AC-16 touch frame adds a feed item with zero incremental uplink requests', async () => {
    const root = await mountApp();
    // 2026-11-08 用户裁定：首页挂载会主动拉取设备台账（1 次上行，120ms 合并窗口后发出）——
    // 先等该请求发出并结算再取基线，断言 touch 交互**零新增**上行（AC-16 口径不变：交互本身不发请求）
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 200));
    });
    const sentBaseline = getComm().getCounters().sent;
    const fetchSpy = jest.spyOn(globalThis, 'fetch');
    await inject('touch', 2);
    expect(hostTexts(root)).toContain('被轻触了一下');
    expect(getComm().getCounters().sent).toBe(sentBaseline); // interaction adds zero uplink
    expect(fetchSpy).not.toHaveBeenCalled(); // zero real network (sim channel never fetches)
    fetchSpy.mockRestore();
  });
});
