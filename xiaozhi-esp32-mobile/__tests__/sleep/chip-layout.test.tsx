
/**
 * 睡眠页网格 chip 布局单测（owner 20261108_sleep-chip-layout，tasks.md T28）。
 * 覆盖 AC-20（每个 chip 固定宽度、零自适应伸缩取值）与 AC-21（同一横向行容器、不换行、全部选项可达）。
 * 20261202_sleep-ui-merge-scene：主题卡随 UI 合并删除，本测试只覆盖白噪音场景卡（噪音+主题单维度）。
 * 用例执行真实组件渲染树，不以读源码或关键词命中代替行为断言。
 */
import React from 'react';
import { SleepNoiseCard } from '../../src/moecat/sleep/SleepNoiseCard';
import { SLEEP_NOISE_IDS } from '../../src/moecat/sleep/state';
import { render } from '../helpers/test-utils';

/** 设计份 mobile-ui.md §6.1 定稿的固定宽度 */
const FIXED_CHIP_WIDTH = 84;

/** 把 style（对象 / 数组 / 样式 id）归一为可断言的普通对象 */
function flatStyle(style: unknown): Record<string, unknown> {
  if (Array.isArray(style)) {
    return Object.assign({}, ...style.map(flatStyle));
  }
  return typeof style === 'object' && style !== null ? (style as Record<string, unknown>) : {};
}

const NOISE_ROW = 'sleep-noise-row';

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
});

describe('20261108_sleep-chip-layout 固定宽度单行', () => {
  test('AC-20 every noise chip uses the same fixed width with no flex-growing basis', async () => {
    const noiseTree = await render(<SleepNoiseCard noise="rain" onPick={() => {}} />);

    const groups = [
      { tree: noiseTree, ids: SLEEP_NOISE_IDS, prefix: 'sleep-noise-opt-', height: 72 },
    ];
    for (const { tree, ids, prefix, height } of groups) {
      for (const id of ids) {
        const chip = tree.root.findByProps({ testID: `${prefix}${id}` });
        const style = flatStyle(chip.props.style);
        // 样式对象确实来自生产 chipBase（防止展开失效造成「零伸缩取值」假通过）
        expect(style.height).toBe(height);
        expect(style.width).toBe(FIXED_CHIP_WIDTH);
        expect(style.flexGrow).toBeUndefined();
        expect(style.flexBasis).toBeUndefined();
      }
    }
  });

  test('AC-21 all options sit in one non-wrapping horizontal row and remain reachable', async () => {
    const noiseTree = await render(<SleepNoiseCard noise="rain" onPick={() => {}} />);

    const groups = [
      { tree: noiseTree, rowId: NOISE_ROW, prefix: 'sleep-noise-opt-', ids: SLEEP_NOISE_IDS },
    ];
    for (const { tree, rowId, prefix, ids } of groups) {
      const row = tree.root.findByProps({ testID: rowId });
      expect(row.props.horizontal).toBe(true);
      const rowStyle = flatStyle(row.props.contentContainerStyle ?? row.props.style);
      expect(rowStyle.flexWrap).not.toBe('wrap');
      expect(rowStyle.flexDirection).toBe('row');
      // RN 实例树会把 testID 透传给多层内部节点，按标识去重后逐项核对（同一行、无裁项）
      const chips = row.findAll(
        (node: { props?: { testID?: string } }) =>
          typeof node.props?.testID === 'string' && node.props.testID.startsWith(prefix),
      );
      const foundIds = [...new Set(chips.map((node: any) => String(node.props.testID)))].sort();
      expect(foundIds).toEqual(ids.map((id) => `${prefix}${id}`).sort());
    }
  });
});
