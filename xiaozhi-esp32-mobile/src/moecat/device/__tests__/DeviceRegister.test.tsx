/**
 * 设备注册屏单测（moecat-device，20261107_device_manage · T-4 / AC-2~AC-5 界面层；
 * 20261117_device-switch-page：AC-20 返回来源屏；20261121_ai-settings-relocate 改写）。
 * 〔20261121〕注册表单精简（F-CHA-05）：删唤醒词选择行与角色选择行（入口迁 AI 页签），
 * AC-19/AC-21/AC-29 废止（原用例删除）；AC-2 改判据 = 恰两输入框 + 一按钮、零选择行；
 * AC-4 调用序列简化为 bind → set-default → 刷新镜像 → 返回来源屏（首次注册跳详情）；
 * AC-3/AC-5/AC-15/AC-16 既有口径零变更（AC-16 重发不再携 wakeWord）。
 * mock api / 导航 / 镜像同步；sim 回环链路在 IT-12 覆盖。
 */
import React from 'react';
import { TextInput } from 'react-native';

const mockBindDevice = jest.fn();
const mockSetDefaultDevice = jest.fn();
const mockSyncDevices = jest.fn();
const mockNavigateTo = jest.fn();
const mockGoBack = jest.fn();
jest.mock('../api', () => ({
  bindDevice: (...args: unknown[]) => mockBindDevice(...args),
  setDefaultDevice: (...args: unknown[]) => mockSetDefaultDevice(...args),
  listDevices: jest.fn(),
  unbindDevice: jest.fn(),
  updateDevice: jest.fn(),
}));

jest.mock('../store', () => {
  // 真实 store 全量桥接（镜像/derive 逻辑同生产），仅替身「服务端同步」网络缝
  const actual = jest.requireActual('../store');
  return {
    ...actual,
    syncDevicesFromServer: (...args: unknown[]) => mockSyncDevices(...args),
  };
});

jest.mock('../../nav/index', () => ({
  navigateTo: (...args: unknown[]) => mockNavigateTo(...args),
  goBack: (...args: unknown[]) => mockGoBack(...args),
}));


import '../../i18n/locales/zh'; // 文案键全量取值（AC-12 零文案字面量）
import { act, create } from 'react-test-renderer';
import { NavigationContainer } from '@react-navigation/native';
import { createNativeStackNavigator } from '@react-navigation/native-stack';
import { __resetStoreForTest } from '../../store/store';
import { registerDevicesSlice, applyServerList } from '../store';
import { DeviceRegisterScreen } from '../DeviceRegisterScreen';

const Stack = createNativeStackNavigator();

function renderRegister(): any {
  let tree: any;
  act(() => {
    tree = create(
      <NavigationContainer>
        {/* useFocusEffect（角色草稿聚焦回读）需要导航对象——同 RemindScreen.test.tsx 先例 */}
        <Stack.Navigator>
          <Stack.Screen name="DeviceRegister" component={DeviceRegisterScreen} />
        </Stack.Navigator>
      </NavigationContainer>,
    );
  });
  return tree;
}

function setInput(tree: any, testID: string, value: string): void {
  const node = tree.root.find((n: any) => n.props?.testID === testID);
  act(() => {
    node.props.onChangeText(value);
  });
}

async function pressSubmit(tree: any): Promise<void> {
  const submit = tree.root.find((n: any) => n.props?.testID === 'device-register-submit');
  await act(async () => {
    await submit.props.onPress();
  });
}

function errorText(tree: any): string | undefined {
  const node = tree.root.findAll((n: any) => n.props?.testID === 'device-register-error')[0];
  if (!node) return undefined;
  return ([] as unknown[])
    .concat(node.props.children ?? [])
    .filter((v): v is string => typeof v === 'string')
    .join('');
}

beforeEach(() => {
  mockBindDevice.mockReset();
  mockSetDefaultDevice.mockReset();
  mockSyncDevices.mockReset();
  mockNavigateTo.mockReset();
  mockGoBack.mockReset();
  __resetStoreForTest();
  registerDevicesSlice();
  mockSyncDevices.mockResolvedValue(true);
});

describe('AC-2 渲染结构（20261121 改写：表单精简）', () => {
  it('恰两个 TextInput（名称/ID）+ 一个注册按钮；无唤醒词选择行、无角色选择行（AC-2 新判据）', () => {
    const tree = renderRegister();
    const inputs = tree.root.findAllByType(TextInput);
    expect(inputs).toHaveLength(2); // 名称 / ID
    expect(tree.root.find((n: any) => n.props?.testID === 'device-register-name')).toBeTruthy();
    expect(tree.root.find((n: any) => n.props?.testID === 'device-register-id')).toBeTruthy();
    expect(
      tree.root.findAll((n: any) => n.props?.testID === 'device-register-wake-word'),
    ).toHaveLength(0); // 唤醒词选择行删除（入口迁 AI 页签）
    expect(
      tree.root.findAll((n: any) => n.props?.testID === 'device-register-role'),
    ).toHaveLength(0); // 角色选择行删除
    const submit = tree.root.find((n: any) => n.props?.testID === 'device-register-submit');
    expect(submit).toBeTruthy();
    expect(typeof submit.props.onPress).toBe('function');
  });
});

describe('AC-3 非空校验', () => {
  it('名称为空 → 不调接口、就地提示 device.register.empty 文案', async () => {
    const tree = renderRegister();
    setInput(tree, 'device-register-id', 'd1');
    await pressSubmit(tree);
    expect(mockBindDevice).not.toHaveBeenCalled();
    expect(mockSetDefaultDevice).not.toHaveBeenCalled();
    expect(errorText(tree)).toBe('请填写设备名称和 ID');
  });

  it('ID 为全空白 → 同样拦截（trim 后判定）', async () => {
    const tree = renderRegister();
    setInput(tree, 'device-register-name', '设备A');
    setInput(tree, 'device-register-id', '   ');
    await pressSubmit(tree);
    expect(mockBindDevice).not.toHaveBeenCalled();
    expect(errorText(tree)).toBe('请填写设备名称和 ID');
  });
});

describe('AC-4 注册成功序列（20261121：序列简化为 bind → set-default → 刷新镜像 → 返回来源屏）', () => {
  it('bind 成功 → 追加一次 set-default(newId) → 刷新镜像 → 首次注册（台账空）跳 DeviceDetail', async () => {
    const tree = renderRegister();
    setInput(tree, 'device-register-name', '新设备');
    setInput(tree, 'device-register-id', 'd9');
    mockBindDevice.mockResolvedValue({
      ok: true,
      data: { id: 'd9', name: '新设备', isDefault: true, status: 'offline' },
    });
    mockSetDefaultDevice.mockResolvedValue({ ok: true });
    await pressSubmit(tree);
    expect(mockBindDevice).toHaveBeenCalledWith('d9', '新设备'); // 不再携 wake_word（20261121）
    expect(mockSetDefaultDevice).toHaveBeenCalledTimes(1); // 恰一次追加（DEC-8）
    expect(mockSetDefaultDevice).toHaveBeenCalledWith('d9');
    // 调用序列：bind 先于 set-default
    expect(mockSetDefaultDevice.mock.invocationCallOrder[0]).toBeGreaterThan(
      mockBindDevice.mock.invocationCallOrder[0],
    );
    expect(mockSyncDevices).toHaveBeenCalledTimes(1);
    expect(mockNavigateTo).toHaveBeenCalledWith('DeviceDetail'); // 首次注册 → 详情（AC-20）
    expect(mockGoBack).not.toHaveBeenCalled();
    expect(errorText(tree)).toBeUndefined();
  });

  it('台账非空进入（非首次注册）→ 成功后 goBack 返回来源屏（AC-20）', async () => {
    // 预置镜像非空（模拟从设备切换页进入时台账已有设备）
    applyServerList([{ id: 'd0', name: '旧设备', isDefault: true, status: 'offline' }]);
    const tree = renderRegister();
    setInput(tree, 'device-register-name', '新设备');
    setInput(tree, 'device-register-id', 'd9');
    mockBindDevice.mockResolvedValue({
      ok: true,
      data: { id: 'd9', name: '新设备', isDefault: true, status: 'offline' },
    });
    mockSetDefaultDevice.mockResolvedValue({ ok: true });
    await pressSubmit(tree);
    expect(mockGoBack).toHaveBeenCalledTimes(1); // 返回来源屏
    expect(mockNavigateTo).not.toHaveBeenCalled();
  });
});

describe('AC-5 注册失败', () => {
  it('bind 失败（重复 ID）→ 就地提示服务端 message、不追加 set-default、不跳转', async () => {
    const tree = renderRegister();
    setInput(tree, 'device-register-name', 'A');
    setInput(tree, 'device-register-id', 'd1');
    mockBindDevice.mockResolvedValue({
      ok: false,
      message: '该设备ID已被绑定，不能重复绑定',
    });
    await pressSubmit(tree);
    expect(mockSetDefaultDevice).not.toHaveBeenCalled(); // 失败不追加（DEC-8）
    expect(mockSyncDevices).not.toHaveBeenCalled(); // 镜像不变
    expect(mockGoBack).not.toHaveBeenCalled();
    expect(mockNavigateTo).not.toHaveBeenCalled();
    expect(errorText(tree)).toBe('注册失败：该设备ID已被绑定，不能重复绑定');
  });
});

/**
 * 重绑弹层 host 节点（AC-15/AC-16）：Modal 内 View 在 react-test-renderer 下会同时产生
 * 复合组件实例与 host 实例（均带 testID），故只取 host 节点判定弹层是否存在；
 * 断言仍为「恰一个 / 零个」，强度不降。
 */
function rebindNodes(tree: any): any[] {
  return tree.root.findAll(
    (n: any) =>
      n.props?.testID === 'device-register-rebind-confirm' &&
      typeof n.type === 'string',
  );
}

function nodeText(tree: any, testID: string): string | undefined {
  // 按钮 testID 落在 Pressable、文案在其内部 Text，故收集该节点子树文本；
  // 只取 host 节点（复合组件实例与 host 实例会带同一份 children，需避免重复计入）。
  const node = tree.root.findAll((n: any) => n.props?.testID === testID)[0];
  if (!node) return undefined;
  const texts: string[] = [];
  const collectFromHost = (n: any): void => {
    if (typeof n.type !== 'string') return;
    for (const v of ([] as unknown[]).concat(n.props?.children ?? [])) {
      if (typeof v === 'string') texts.push(v);
    }
  };
  collectFromHost(node);
  for (const child of node.findAll(() => true)) {
    collectFromHost(child);
  }
  return texts.join('');
}

async function press(tree: any, testID: string): Promise<void> {
  const node = tree.root.find(
    (n: any) => n.props?.testID === testID && typeof n.props?.onPress === 'function',
  );
  await act(async () => {
    await node.props.onPress();
  });
}

function fillForm(tree: any, name: string, id: string): void {
  setInput(tree, 'device-register-name', name);
  setInput(tree, 'device-register-id', id);
}

describe('AC-15 跨账号占用弹重绑确认框', () => {
  it('AC15_bind_occupied_by_other_shows_confirm：code=DEVICE_BOUND_BY_OTHER → 弹层四键齐备、零 set-default、镜像不变', async () => {
    const tree = renderRegister();
    fillForm(tree, '设备A', 'd1');
    mockBindDevice.mockResolvedValue({
      ok: false,
      code: 'DEVICE_BOUND_BY_OTHER',
      message: '该设备已被其它账号绑定',
    });
    await pressSubmit(tree);
    expect(rebindNodes(tree)).toHaveLength(1);
    expect(nodeText(tree, 'device-register-rebind-title')).toBe('该设备已被其它账号绑定');
    expect(nodeText(tree, 'device-register-rebind-message')).toBe(
      '是否重新绑定？绑定后原账号将自动解绑',
    );
    expect(nodeText(tree, 'device-register-rebind-ok')).toBe('重新绑定');
    expect(nodeText(tree, 'device-register-rebind-cancel')).toBe('取消');
    expect(mockSetDefaultDevice).not.toHaveBeenCalled();
    expect(mockSyncDevices).not.toHaveBeenCalled();
    expect(mockGoBack).not.toHaveBeenCalled();
    expect(mockNavigateTo).not.toHaveBeenCalled();
  });

  it('AC15_bind_other_codes_no_confirm：无 code / 其它 code → 不弹框、就地提示 message', async () => {
    const tree = renderRegister();
    fillForm(tree, '设备A', 'd1');
    mockBindDevice.mockResolvedValueOnce({
      ok: false,
      message: '该设备已绑定在当前账号下',
    });
    await pressSubmit(tree);
    expect(rebindNodes(tree)).toHaveLength(0);
    expect(errorText(tree)).toBe('注册失败：该设备已绑定在当前账号下');

    const tree2 = renderRegister();
    fillForm(tree2, '设备A', 'd1');
    mockBindDevice.mockResolvedValueOnce({
      ok: false,
      code: 'NETWORK',
      message: '网络异常，请重试',
    });
    await pressSubmit(tree2);
    expect(rebindNodes(tree2)).toHaveLength(0);
    expect(errorText(tree2)).toBe('注册失败：网络异常，请重试');
  });
});

describe('AC-16 重绑确认/取消编排（20261117 成功流终点随 F-2 改版）', () => {
  it('AC16_confirm_rebind_resends_with_force：确认 → 携 force:true 重发 → 成功后 set-default 与跳转（首次注册口径）', async () => {
    const tree = renderRegister();
    fillForm(tree, '设备A', 'd1');
    mockBindDevice
      .mockResolvedValueOnce({
        ok: false,
        code: 'DEVICE_BOUND_BY_OTHER',
        message: '该设备已被其它账号绑定',
      })
      .mockResolvedValueOnce({
        ok: true,
        data: { id: 'd1', name: '设备A', isDefault: true, status: 'offline' },
      });
    mockSetDefaultDevice.mockResolvedValue({ ok: true });
    await pressSubmit(tree);
    expect(rebindNodes(tree)).toHaveLength(1);
    await press(tree, 'device-register-rebind-ok');

    expect(mockBindDevice).toHaveBeenCalledTimes(2);
    expect(mockBindDevice).toHaveBeenNthCalledWith(1, 'd1', '设备A');
    expect(mockBindDevice).toHaveBeenNthCalledWith(2, 'd1', '设备A', true); // force:true（不再携 wakeWord，20261121）
    expect(mockSetDefaultDevice).toHaveBeenCalledTimes(1);
    expect(mockSetDefaultDevice).toHaveBeenCalledWith('d1');
    expect(mockSetDefaultDevice.mock.invocationCallOrder[0]).toBeGreaterThan(
      mockBindDevice.mock.invocationCallOrder[1],
    );
    expect(mockSyncDevices).toHaveBeenCalledTimes(1);
    expect(mockNavigateTo).toHaveBeenCalledWith('DeviceDetail'); // 首次注册口径
    expect(rebindNodes(tree)).toHaveLength(0); // 弹层关闭
  });

  it('AC16_cancel_stays_zero_request：取消 → 弹层关闭、停留注册屏、零重发/零 set-default、镜像不变', async () => {
    const tree = renderRegister();
    fillForm(tree, '设备A', 'd1');
    mockBindDevice.mockResolvedValue({
      ok: false,
      code: 'DEVICE_BOUND_BY_OTHER',
      message: '该设备已被其它账号绑定',
    });
    await pressSubmit(tree);
    expect(rebindNodes(tree)).toHaveLength(1);
    await press(tree, 'device-register-rebind-cancel');

    expect(mockBindDevice).toHaveBeenCalledTimes(1); // 零重发
    expect(mockSetDefaultDevice).not.toHaveBeenCalled();
    expect(mockSyncDevices).not.toHaveBeenCalled();
    expect(mockGoBack).not.toHaveBeenCalled();
    expect(mockNavigateTo).not.toHaveBeenCalled();
    expect(rebindNodes(tree)).toHaveLength(0); // 弹层关闭、停留注册屏
  });
});


