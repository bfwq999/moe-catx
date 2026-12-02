/**
 * 进度条手势 / 几何缺陷驱动单测（UI-CHA-08，移动端 AGENTS.md「缺陷驱动补测」）。
 * 旧实现缺陷：把 gestureState.x0（屏幕绝对坐标）当轨道局部坐标——触点在轨道中点时
 * pageX≈188、轨道宽 160，旧公式 clamp(188/160×100) 恒到上界，一碰就跳 100%；
 * 且 thumb 用 left=v% + 固定 marginLeft=-11，0%/100% 时半个圆被卡片 overflow 裁掉。
 * 新实现：取事件 locationX（或 pageX 减轨道页面 x）÷ 轨道宽；thumb 按原型
 * calc(v% - v*0.22px) 等价式 left=v% + marginLeft=-thumbSize×ratio，首尾完整留在轨道内。
 * 本文件全部断言执行真实控件代码与真实导出函数，不桩掉换算链路。
 */
import React from 'react';
import { act, create } from 'react-test-renderer';
import { View } from 'react-native';
import {
  SettingSlider,
  gestureValue,
  localXFromGesture,
  valueFromLocalX,
  type SettingSliderProps,
} from '../../src/moecat/ai/controls/SettingSlider';
import { tokens } from '../../src/moecat/theme/tokens';

const SPEC = { minimum: 0, maximum: 100, step: 1 };
const TRACK_WIDTH = 160;
/** 轨道在屏幕中的左边缘（图标圆 46 + 标题块 96 + 卡内边距 / gap 累加后的近似值） */
const TRACK_PAGE_X = 188 - TRACK_WIDTH / 2;
const L = tokens.ai.layout;

/** 构造同时携带局部坐标与屏幕坐标的触点事件（复刻「中点点击」现场） */
function touchEvent(locationX: number, pageX: number, withLocationX = true): any {
  const touch = { identifier: 0, target: 0, pageX, pageY: 100, locationX, locationY: 13, timestamp: 1, force: 0 };
  return {
    nativeEvent: {
      identifier: 0,
      target: 0,
      pageX,
      pageY: 100,
      ...(withLocationX ? { locationX } : {}),
      locationY: 13,
      touches: [touch],
      changedTouches: [touch],
    },
  };
}

function renderSlider(overrides: Partial<SettingSliderProps> = {}): { root: any; onChange: jest.Mock } {
  const onChange = jest.fn();
  let root: any;
  act(() => {
    root = create(
      <SettingSlider
        icon={<View />}
        title="音量"
        subtitle="调节设备播放音量"
        value={50}
        minimum={0}
        maximum={100}
        step={1}
        unknownText="未知"
        testID="slider"
        onChange={onChange}
        {...overrides}
      />,
    );
  });
  return { root, onChange };
}

/** 收集所有携带 left 的动态 style（本控件中只有 thumb 的动态定位块） */
function dynamicStyles(root: any): any[] {
  return root.root
    .findAll((n: any) => {
      if (typeof n.type !== 'string') {
        return false; // 只取宿主实例，避开测试渲染器的复合/宿主双计
      }
      const style = n.props?.style;
      const list = Array.isArray(style) ? style : [style];
      return list.some((item: any) => item && typeof item === 'object' && typeof item.left === 'string');
    })
    .map((n: any) => {
      const style = n.props?.style;
      const list = Array.isArray(style) ? style : [style];
      return Object.assign({}, ...list.filter(Boolean));
    });
}

/** 卡节点合并后的 style（只读视觉取 opacity） */
function cardNodes(root: any): any[] {
  return root.root.findAll((n: any) => n.props?.testID === 'slider');
}

function cardStyle(root: any): any {
  const styles = cardNodes(root).flatMap((n: any) => {
    const style = n.props?.style;
    return Array.isArray(style) ? style : [style];
  });
  return Object.assign({}, ...styles.filter(Boolean));
}

/** 合并 testID 复合实例与宿主实例转发的 props（同 IT 的 byTestId 口径） */
function cardProps(root: any): any {
  return Object.assign({}, ...cardNodes(root).map((n: any) => n.props));
}

describe('AC-1/AC-6 进度条局部坐标换算（缺陷驱动）', () => {
  test('AC-1 触点局部 x 与轨道宽换算成 0–100；越界夹紧；旧实现的屏幕绝对坐标会误判上界', () => {
    expect(valueFromLocalX(TRACK_WIDTH / 2, TRACK_WIDTH, SPEC)).toBe(50);
    expect(valueFromLocalX(0, TRACK_WIDTH, SPEC)).toBe(0);
    expect(valueFromLocalX(TRACK_WIDTH, TRACK_WIDTH, SPEC)).toBe(100);
    expect(valueFromLocalX(-20, TRACK_WIDTH, SPEC)).toBe(0);
    expect(valueFromLocalX(TRACK_WIDTH + 40, TRACK_WIDTH, SPEC)).toBe(100);
    expect(valueFromLocalX(TRACK_WIDTH / 2, 0, SPEC)).toBe(100); // 宽度为 0 时不除零
    // 旧实现误把屏幕绝对 x 当局部 x：同一个触点会算成上界 100，而非中值 50
    expect(valueFromLocalX(188, TRACK_WIDTH, SPEC)).toBe(100);
  });

  test('AC-1 事件换算优先 locationX；缺该字段时以 pageX 减轨道页面 x 兜底', () => {
    expect(localXFromGesture(touchEvent(80, 188), TRACK_PAGE_X)).toBe(80);
    expect(localXFromGesture(touchEvent(80, 188, false), TRACK_PAGE_X)).toBe(80);
    expect(localXFromGesture({ nativeEvent: {} } as any, TRACK_PAGE_X)).toBe(0);
  });

  test('AC-1 手势取值链路（组件 PanResponder 实际调用的函数）用局部坐标，不会跳上界', () => {
    expect(gestureValue(touchEvent(80, 188), SPEC, TRACK_WIDTH, TRACK_PAGE_X)).toBe(50);
    expect(gestureValue(touchEvent(80, 188, false), SPEC, TRACK_WIDTH, TRACK_PAGE_X)).toBe(50);
    expect(gestureValue(touchEvent(0, TRACK_PAGE_X), SPEC, TRACK_WIDTH, TRACK_PAGE_X)).toBe(0);
    expect(gestureValue(touchEvent(TRACK_WIDTH, TRACK_PAGE_X + TRACK_WIDTH), SPEC, TRACK_WIDTH, TRACK_PAGE_X)).toBe(100);
  });
});

describe('AC-21/AC-23 进度条 thumb 几何与只读视觉', () => {
  test('AC-21 thumb 在 0% / 100% 时完整留在轨道内（原型 calc(v% - v*0.22px) 等价式）', () => {
    const zero = renderSlider({ value: 0 });
    const zeroThumb = dynamicStyles(zero.root);
    expect(zeroThumb).toHaveLength(1);
    expect(zeroThumb[0].left).toBe('0%');
    expect(zeroThumb[0].marginLeft).toBe(0); // 左端不出界

    const full = renderSlider({ value: 100 });
    const fullThumb = dynamicStyles(full.root);
    expect(fullThumb).toHaveLength(1);
    expect(fullThumb[0].left).toBe('100%');
    expect(fullThumb[0].marginLeft).toBe(-L.thumbSize); // 右端恰好回收一个 thumb 宽

    const middle = renderSlider({ value: 50 });
    expect(dynamicStyles(middle.root)[0].marginLeft).toBe(-L.thumbSize / 2);
  });

  test('AC-21 未知态不显示 thumb（不以 0 冒充设备值）', () => {
    const { root } = renderSlider({ value: undefined });
    expect(dynamicStyles(root)).toHaveLength(0);
  });

  test('AC-3/AC-23 只读态以整卡降透明度 + disabled 呈现，且交互不回调', () => {
    const { root, onChange } = renderSlider({ disabled: true });
    expect(cardStyle(root).opacity).toBe(L.readonlyOpacity);
    const card = cardProps(root);
    expect(card.accessibilityState?.disabled).toBe(true);
    expect(card.pointerEvents).toBe('none');
    act(() => {
      card.onAccessibilityAction({ nativeEvent: { actionName: 'set', value: 66 } });
    });
    expect(onChange).not.toHaveBeenCalled();

    const editable = renderSlider({ disabled: false });
    expect(cardStyle(editable.root).opacity).toBeUndefined();
  });
});
