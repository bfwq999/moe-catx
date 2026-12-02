/**
 * EditorScreen unit tests (owner 20261102_moecat-remind, tasks.md T23 / UI-CHA-02; mirror
 * tree of src/moecat/remind/EditorScreen.tsx). The round-1 EditorModal overlay became the
 * navigation-registered RemindEditor sub-screen: the editor target now arrives ONLY through
 * navigation params (route.params = navigateTo('RemindEditor', {kind, id?})), so every case
 * here renders inside a real NavigationContainer + native-stack with route params - never
 * via hand-fed props (TC-CHA-03). The full Me->Remind->RemindEditor hop is covered by IT-1.
 * Coverage: AC-10 alarm validation gate (invalid form never posts), AC-11 edit/delete
 * confirm and cancel, AC-24 reminder validation, AC-25 reminder edit/delete, AC-28
 * cancel leaves no residue (the partition never stores editing), AC-30 failure keeps
 * the page with the response message.
 */
import React from 'react';
import { act, create } from 'react-test-renderer';
import { NavigationContainer } from '@react-navigation/native';
import { createNativeStackNavigator } from '@react-navigation/native-stack';
import { store, __resetStoreForTest } from '../../src/moecat/store/store';
import { installChannel, __resetCommForTest } from '../../src/moecat/comm/comm';
import { registerSimResponder, createSimChannel } from '../../src/moecat/comm/channel/sim';
import type { CommChannel } from '../../src/moecat/comm/types';
import { registerRemindSlice, applyBootstrap } from '../../src/moecat/remind/state';
import { REMIND_SLICE_ID } from '../../src/moecat/remind/state';
import type { AlarmItem, RemindSliceState, ReminderItem } from '../../src/moecat/remind/types';
import { EditorScreen } from '../../src/moecat/remind/EditorScreen';
import type { RemindEditorParams } from '../../src/moecat/remind/EditorScreen';

/* eslint-disable @typescript-eslint/no-explicit-any */

let captured: Array<{ method: string; path: string; body?: unknown }> = [];
let respond: (spec: { method: string; path: string; body?: unknown }) => unknown = () => ({ ok: true, data: {} });

const Stack = createNativeStackNavigator();

function readState(): RemindSliceState {
  return store.read<RemindSliceState>(REMIND_SLICE_ID) as RemindSliceState;
}

function pressableByTestID(root: any, id: string): any {
  const matches = root.findAll((n: any) => n.props?.testID === id);
  return matches.find((n: any) => typeof n.props?.onPress === 'function') ?? matches[0];
}

function nodeByTestID(root: any, id: string): any {
  return root.findAll((n: any) => n.props?.testID === id)[0];
}

/** Capsule chips: the accessibility state lives on the inner Pressable, not the Chip wrapper. */
function chipByTestID(root: any, id: string): any {
  const matches = root.findAll((n: any) => n.props?.testID === id && n.props?.accessibilityState !== undefined);
  return matches.find((n: any) => typeof n.props?.onPress === 'function') ?? matches[0];
}

function inputByTestID(root: any, id: string): any {
  return root.findAll((n: any) => n.props?.testID === id && typeof n.props?.onChangeText === 'function')[0];
}

/** 时间字段默认折叠：点击输入框后才展开滚轮（滑块）。 */
function openTimeField(tree: any, testID: string): void {
  act(() => {
    pressableByTestID(tree.root, `${testID}-input`).props.onPress();
  });
}

const ALARM: AlarmItem = { id: 1, hour: 7, minute: 30, repeat: 31, sound: 'meow', label: 'work', enabled: true };
const REMINDER: ReminderItem = {
  id: 11,
  title: '喝水提醒',
  content: '该喝水啦',
  intervalMinutes: 30,
  startTime: '08:00',
  endTime: '20:00',
  days: 0,
  enabled: true,
};

function flushRequests(): Promise<void> {
  return act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 200));
  });
}

/**
 * Render the editor the way production does: a real native-stack screen whose route params
 * carry the editor target (navigateTo('RemindEditor', params) -> route.params). initialParams
 * is the react-navigation mechanism for params-backed screens, not a props hand-feed.
 */
async function renderEditorWithParams(params: RemindEditorParams): Promise<any> {
  let tree: any;
  await act(async () => {
    tree = create(
      <NavigationContainer>
        <Stack.Navigator>
          <Stack.Screen name="RemindEditor" component={EditorScreen} initialParams={params} />
        </Stack.Navigator>
      </NavigationContainer>,
    );
  });
  return tree;
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  __resetStoreForTest();
  __resetCommForTest();
  captured = [];
  respond = () => ({ ok: true, data: {} });
  registerSimResponder((spec) => {
    captured.push({ method: spec.method, path: spec.path, body: spec.body });
    return respond(spec) as never;
  });
  installChannel(createSimChannel({}) as CommChannel);
  registerRemindSlice();
  applyBootstrap({ alarms: [ALARM], reminders: [REMINDER], pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 }, deviceOnline: true });
});

afterEach(() => {
  registerSimResponder(null);
  __resetCommForTest();
  (console.warn as jest.Mock).mockRestore?.();
  (console.error as jest.Mock).mockRestore?.();
});

describe('20261102_moecat-remind EditorScreen (T23 / UI-CHA-02; round-5 T1-2 wheel picker)', () => {
  test('AC-10 alarm create via params {kind:alarm}: the wheel is structurally bounded (0-23/0-59), wheel values drive the save post', async () => {
    const tree = await renderEditorWithParams({ kind: 'alarm' });
    openTimeField(tree, 'remind-editor-time');
    // create-mode defaults (DM-6 aligned): wheel selection reflects 08:00
    expect(pressableByTestID(tree.root, 'remind-editor-time-hour-8').props.accessibilityState).toMatchObject({ selected: true });
    expect(pressableByTestID(tree.root, 'remind-editor-time-minute-0').props.accessibilityState).toMatchObject({ selected: true });
    // delete is hidden in create mode (AC-11 create clause)
    expect(tree.root.findAll((n: any) => n.props?.testID === 'remind-editor-delete')).toHaveLength(0);
    // dynamic title from params.kind (UI-C2 页名「闹钟编辑」)
    expect(nodeByTestID(tree.root, 'remind-editor-title').props.children).toBe('闹钟编辑');
    // out-of-range values are structurally impossible on the wheel (DEC-10): no such items
    expect(tree.root.findAll((n: any) => n.props?.testID === 'remind-editor-time-hour-24')).toHaveLength(0);
    expect(tree.root.findAll((n: any) => n.props?.testID === 'remind-editor-time-minute-60')).toHaveLength(0);
    // the validator save-gate stays (state.ts): guarded by state.test.ts boundary cases
    expect(pressableByTestID(tree.root, 'remind-editor-save').props.disabled).toBe(false);
    // wheel taps drive the form: 07:15
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-time-hour-7').props.onPress();
      pressableByTestID(tree.root, 'remind-editor-time-minute-15').props.onPress();
    });
    respond = () => ({ ok: true, code: 'OK', message: '', data: { alarm: { id: 9, hour: 7, minute: 15, repeat: 0, sound: 'meow', label: null, enabled: true } } });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-save').props.onPress();
    });
    await flushRequests();
    expect(captured).toHaveLength(1);
    expect(captured[0]).toMatchObject({ method: 'POST', path: '/xiaozhi/app/remind/alarm/save' });
    expect((captured[0] as any).body).toEqual({ hour: 7, minute: 15, repeat: 0, sound: 'meow', enabled: true });
  });

  test('AC-11 alarm edit via params {kind:alarm, id:1}: fields prefill from the params-targeted row, save posts the update', async () => {
    const tree = await renderEditorWithParams({ kind: 'alarm', id: 1 });
    openTimeField(tree, 'remind-editor-time');
    // 读导航 params 回填（TC-CHA-03 断言⑥单测侧：字段初值等于该行时间/重复/铃声）
    expect(pressableByTestID(tree.root, 'remind-editor-time-hour-7').props.accessibilityState).toMatchObject({ selected: true });
    expect(pressableByTestID(tree.root, 'remind-editor-time-minute-30').props.accessibilityState).toMatchObject({ selected: true });
    expect(chipByTestID(tree.root, 'remind-editor-repeat-weekday').props.accessibilityState).toMatchObject({ selected: true });
    expect(chipByTestID(tree.root, 'remind-editor-sound-meow').props.accessibilityState).toMatchObject({ selected: true });
    expect(pressableByTestID(tree.root, 'remind-editor-delete')).toBeTruthy(); // edit mode shows delete
    // edit -> new value posts (wheel tap 9, minute keeps 30)
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-time-hour-9').props.onPress();
    });
    respond = () => ({ ok: true, data: { alarm: { ...ALARM, hour: 9 } } });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-save').props.onPress();
    });
    await flushRequests();
    expect(captured[0]).toMatchObject({ method: 'POST', path: '/xiaozhi/app/remind/alarm/save' });
    expect((captured[0] as any).body).toMatchObject({ id: 1, hour: 9, minute: 30 });
  });

  test('AC-11 delete: second confirm modal guards the hard delete; cancel keeps the row', async () => {
    const tree = await renderEditorWithParams({ kind: 'alarm', id: 1 });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-delete').props.onPress();
    });
    expect(nodeByTestID(tree.root, 'remind-editor-confirm')).toBeTruthy(); // confirm dialog mounted
    // cancel: confirm closes, row kept, no request
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-confirm-cancel').props.onPress();
    });
    expect(tree.root.findAll((n: any) => n.props?.testID === 'remind-editor-confirm')).toHaveLength(0);
    expect(captured).toHaveLength(0);
    expect(readState().alarms).toHaveLength(1);
    // confirm: delete posts
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-delete').props.onPress();
    });
    respond = () => ({ ok: true, data: { id: 1 } });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-confirm-delete').props.onPress();
    });
    await flushRequests();
    expect(captured.at(-1)).toMatchObject({ method: 'POST', path: '/xiaozhi/app/remind/alarm/delete', body: { id: 1 } });
  });

  test('AC-24 reminder create via params {kind:reminder}: interval/window violations are rejected without requests; valid input posts', async () => {
    const tree = await renderEditorWithParams({ kind: 'reminder' });
    openTimeField(tree, 'remind-editor-start');
    openTimeField(tree, 'remind-editor-end');
    // dynamic title from params.kind (UI-C3 页名「自定义提醒编辑」)
    expect(nodeByTestID(tree.root, 'remind-editor-title').props.children).toBe('自定义提醒编辑');
    expect(inputByTestID(tree.root, 'remind-editor-interval').props.value).toBe('60'); // DM-6 default
    await act(async () => {
      inputByTestID(tree.root, 'remind-editor-interval').props.onChangeText('0');
    });
    expect(nodeByTestID(tree.root, 'remind-editor-invalid')).toBeTruthy();
    expect(pressableByTestID(tree.root, 'remind-editor-save').props.disabled).toBe(true);
    await act(async () => {
      inputByTestID(tree.root, 'remind-editor-interval').props.onChangeText('1441');
    });
    expect(nodeByTestID(tree.root, 'remind-editor-invalid')).toBeTruthy();
    // start >= end rejected (wheel taps: start 20:00, end 08:00)
    await act(async () => {
      inputByTestID(tree.root, 'remind-editor-interval').props.onChangeText('30');
      pressableByTestID(tree.root, 'remind-editor-start-hour-20').props.onPress();
      pressableByTestID(tree.root, 'remind-editor-end-hour-8').props.onPress();
      pressableByTestID(tree.root, 'remind-editor-end-minute-0').props.onPress();
    });
    expect(nodeByTestID(tree.root, 'remind-editor-invalid')).toBeTruthy();
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-save').props.onPress();
    });
    expect(captured).toHaveLength(0);
    // valid restore -> save posts reminder/save (start back to 08:00, end back to 20:00)
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-start-hour-8').props.onPress();
      pressableByTestID(tree.root, 'remind-editor-end-hour-20').props.onPress();
      inputByTestID(tree.root, 'remind-editor-title-input').props.onChangeText('拉伸提醒');
      inputByTestID(tree.root, 'remind-editor-content').props.onChangeText('站起来拉伸一下');
    });
    respond = () => ({ ok: true, data: { reminder: { ...REMINDER, title: '拉伸提醒' } } });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-save').props.onPress();
    });
    await flushRequests();
    expect(captured.at(-1)).toMatchObject({ method: 'POST', path: '/xiaozhi/app/remind/reminder/save' });
    expect((captured.at(-1) as any).body).toEqual({
      title: '拉伸提醒',
      content: '站起来拉伸一下',
      intervalMinutes: 30,
      startTime: '08:00',
      endTime: '20:00',
      days: 31,
      enabled: true,
    });
  });

  test('AC-25 reminder edit prefills from params and posts; delete confirm symmetric with alarms', async () => {
    const tree = await renderEditorWithParams({ kind: 'reminder', id: 11 });
    expect(inputByTestID(tree.root, 'remind-editor-title-input').props.value).toBe('喝水提醒');
    expect(inputByTestID(tree.root, 'remind-editor-interval').props.value).toBe('30');
    await act(async () => {
      inputByTestID(tree.root, 'remind-editor-interval').props.onChangeText('45');
    });
    respond = () => ({ ok: true, data: { reminder: { ...REMINDER, intervalMinutes: 45 } } });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-save').props.onPress();
    });
    await flushRequests();
    expect(captured[0]).toMatchObject({ method: 'POST', path: '/xiaozhi/app/remind/reminder/save' });
    expect((captured[0] as any).body).toMatchObject({ id: 11, intervalMinutes: 45 });
    // delete confirm -> reminder/delete
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-delete').props.onPress();
    });
    expect(nodeByTestID(tree.root, 'remind-editor-confirm')).toBeTruthy();
    respond = () => ({ ok: true, data: { id: 11 } });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-confirm-delete').props.onPress();
    });
    await flushRequests();
    expect(captured.at(-1)).toMatchObject({ method: 'POST', path: '/xiaozhi/app/remind/reminder/delete', body: { id: 11 } });
  });

  test('AC-28 cancel never posts and leaves zero residue: the partition never stores editing state (TC-CHA-03 断言⑦单测侧)', async () => {
    const tree = await renderEditorWithParams({ kind: 'alarm', id: 1 });
    openTimeField(tree, 'remind-editor-time');
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-time-hour-23').props.onPress(); // uncommitted edit
    });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-cancel').props.onPress();
    });
    expect(captured).toHaveLength(0); // cancel never posts
    expect('editing' in readState()).toBe(false); // no residual editing in the partition
    expect(readState().alarms[0].hour).toBe(7); // partition data untouched by the draft edit
  });

  test('AC-30 failed save keeps the editor page open and surfaces the response message', async () => {
    const tree = await renderEditorWithParams({ kind: 'alarm', id: 1 });
    respond = () => ({ ok: false, code: 'INVALID_PARAM', message: 'hour out of range' });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-save').props.onPress();
    });
    await flushRequests();
    expect(captured).toHaveLength(1); // the request went out (form was valid)
    expect(nodeByTestID(tree.root, 'remind-editor-tip').props.children).toBe('hour out of range'); // passthrough
    expect(nodeByTestID(tree.root, 'remind-editor')).toBeTruthy(); // 编辑页保留（失败不返回）
  });

  test('AC-10/AC-24 repeat and days capsules drive the masks (custom picker expands weekday chips)', async () => {
    const tree = await renderEditorWithParams({ kind: 'alarm', id: 1 });
    // alarm repeat 31 -> weekday capsule selected
    expect(chipByTestID(tree.root, 'remind-editor-repeat-weekday').props.accessibilityState).toMatchObject({ selected: true });
    await act(async () => {
      chipByTestID(tree.root, 'remind-editor-repeat-custom').props.onPress();
    });
    // custom expands the seven weekday chips seeded from the current mask bits
    expect(chipByTestID(tree.root, 'remind-editor-day-0').props.accessibilityState).toMatchObject({ selected: true });
    expect(chipByTestID(tree.root, 'remind-editor-day-2').props.accessibilityState).toMatchObject({ selected: true });
    await act(async () => {
      chipByTestID(tree.root, 'remind-editor-day-2').props.onPress(); // drop Wednesday
    });
    respond = () => ({ ok: true, data: { alarm: ALARM } });
    await act(async () => {
      pressableByTestID(tree.root, 'remind-editor-save').props.onPress();
    });
    await flushRequests();
    expect((captured.at(-1) as any).body.repeat).toBe(27); // 31 - bit2(4) = 27 (custom bits)
  });

  test('点击输入才出现滑块：闹钟时刻 / 起始 / 结束三处默认折叠，点击输入框才展开滚轮', async () => {
    const alarmTree = await renderEditorWithParams({ kind: 'alarm', id: 1 });
    expect(nodeByTestID(alarmTree.root, 'remind-editor-time-input')).toBeTruthy();
    expect(pressableByTestID(alarmTree.root, 'remind-editor-time-hour-7')).toBeFalsy();
    openTimeField(alarmTree, 'remind-editor-time');
    expect(pressableByTestID(alarmTree.root, 'remind-editor-time-hour-7')).toBeTruthy();

    const reminderTree = await renderEditorWithParams({ kind: 'reminder' });
    expect(pressableByTestID(reminderTree.root, 'remind-editor-start-hour-8')).toBeFalsy();
    expect(pressableByTestID(reminderTree.root, 'remind-editor-end-hour-20')).toBeFalsy();
    openTimeField(reminderTree, 'remind-editor-start');
    openTimeField(reminderTree, 'remind-editor-end');
    expect(pressableByTestID(reminderTree.root, 'remind-editor-start-hour-8')).toBeTruthy();
    expect(pressableByTestID(reminderTree.root, 'remind-editor-end-hour-20')).toBeTruthy();
    // 再次点击输入框收起滑块
    openTimeField(reminderTree, 'remind-editor-start');
    expect(pressableByTestID(reminderTree.root, 'remind-editor-start-hour-8')).toBeFalsy();
  });
});
