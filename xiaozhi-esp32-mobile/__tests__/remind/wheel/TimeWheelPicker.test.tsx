/**
 * TimeWheelPicker unit tests (owner 20261102_moecat-remind round-5 T1-1; mirror tree of
 * src/moecat/remind/wheel/TimeWheelPicker.tsx). Coverage: DEC-10 structural bounds (the
 * wheel can only ever emit 0-23 / 0-59 - the out-of-range input the round-1 numeric
 * TextInput allowed is structurally impossible, AC-10/AC-24 hold by construction),
 * tap-to-select onChange wiring (each column forwards its own value and preserves the
 * sibling), item selection state, and the HH:MM seed/format helpers.
 * The PanResponder drag path needs real gestures - covered by UAT on device; the tap
 * path here is the deterministic seam (component doc note).
 */
import React from 'react';
import { act, create } from 'react-test-renderer';
import { TimeWheelPicker, formatHHMM, parseHHMM } from '../../../src/moecat/remind/wheel/TimeWheelPicker';

/* eslint-disable @typescript-eslint/no-explicit-any */

function pressableByTestID(root: any, id: string): any {
  const matches = root.findAll((n: any) => n.props?.testID === id);
  return matches.find((n: any) => typeof n.props?.onPress === 'function') ?? matches[0];
}

function nodesByTestID(root: any, id: string): any[] {
  return root.findAll((n: any) => n.props?.testID === id);
}

describe('20261102_moecat-remind TimeWheelPicker (T1-1 / DEC-10)', () => {
  test('AC-10 structural bounds: hour column offers exactly 0-23, minute column exactly 0-59', () => {
    let tree: any;
    act(() => {
      tree = create(
        <TimeWheelPicker hour={8} minute={0} onHourChange={() => {}} onMinuteChange={() => {}} testID="wheel" a11yLabel="time" />,
      );
    });
    // out-of-range values are structurally impossible: no such item nodes exist
    expect(nodesByTestID(tree.root, 'wheel-hour-24')).toHaveLength(0);
    expect(nodesByTestID(tree.root, 'wheel-hour--1')).toHaveLength(0);
    expect(nodesByTestID(tree.root, 'wheel-minute-60')).toHaveLength(0);
    // both bounds exist
    expect(pressableByTestID(tree.root, 'wheel-hour-0')).toBeTruthy();
    expect(pressableByTestID(tree.root, 'wheel-hour-23')).toBeTruthy();
    expect(pressableByTestID(tree.root, 'wheel-minute-0')).toBeTruthy();
    expect(pressableByTestID(tree.root, 'wheel-minute-59')).toBeTruthy();
  });

  test('AC-10 tap select: per-column callbacks fire with the tapped value only (the parent merges dimension-wise, no stale sibling)', () => {
    const onHourChange = jest.fn();
    const onMinuteChange = jest.fn();
    let tree: any;
    act(() => {
      tree = create(
        <TimeWheelPicker hour={8} minute={0} onHourChange={onHourChange} onMinuteChange={onMinuteChange} testID="wheel" a11yLabel="time" />,
      );
    });
    // back-to-back taps without a re-render between them: each column reports its own value
    act(() => {
      pressableByTestID(tree.root, 'wheel-hour-7').props.onPress();
      pressableByTestID(tree.root, 'wheel-minute-15').props.onPress();
    });
    expect(onHourChange).toHaveBeenLastCalledWith(7);
    expect(onMinuteChange).toHaveBeenLastCalledWith(15);
  });

  test('AC-10/AC-24 selected item state + controlled value follow the props (round-trip)', () => {
    let tree: any;
    act(() => {
      tree = create(
        <TimeWheelPicker hour={8} minute={0} onHourChange={() => {}} onMinuteChange={() => {}} testID="wheel" a11yLabel="time" />,
      );
    });
    expect(pressableByTestID(tree.root, 'wheel-hour-8').props.accessibilityState).toMatchObject({ selected: true });
    expect(pressableByTestID(tree.root, 'wheel-hour-9').props.accessibilityState).toMatchObject({ selected: false });
    // controlled update from the parent re-renders the selection (no internal drift)
    act(() => {
      tree.update(
        <TimeWheelPicker hour={23} minute={59} onHourChange={() => {}} onMinuteChange={() => {}} testID="wheel" a11yLabel="time" />,
      );
    });
    expect(pressableByTestID(tree.root, 'wheel-hour-23').props.accessibilityState).toMatchObject({ selected: true });
    expect(pressableByTestID(tree.root, 'wheel-minute-59').props.accessibilityState).toMatchObject({ selected: true });
    expect(pressableByTestID(tree.root, 'wheel-hour-8').props.accessibilityState).toMatchObject({ selected: false });
  });

  test('DEC-10 HH:MM helpers: parse/format round-trip on the fixed-width form', () => {
    expect(parseHHMM('08:00')).toEqual({ hour: 8, minute: 0 });
    expect(parseHHMM('20:05')).toEqual({ hour: 20, minute: 5 });
    expect(formatHHMM(7, 15)).toBe('07:15');
    expect(formatHHMM(23, 59)).toBe('23:59');
    expect(formatHHMM(parseHHMM('09:30').hour, parseHHMM('09:30').minute)).toBe('09:30');
  });
});
