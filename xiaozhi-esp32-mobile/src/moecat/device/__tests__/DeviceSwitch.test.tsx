/**
 * 设备切换页单测（moecat-device，20261117_device-switch-page · F-7 / AC-22~AC-25 界面层）。
 * AC-22 平铺全部设备（含默认项）+ 开关单选态（默认项开且禁用）；AC-23 拨动非默认项 →
 * 恰一次 set-default → 成功刷新镜像（开关状态重排）；AC-24 注册入口跳转；AC-25 失败回弹
 * + 就地提示、镜像不变。mock api / 导航；镜像走真实 store（装配同构在 IT-6 覆盖）。
 */
import React from 'react';

const mockSetDefaultDevice = jest.fn();
const mockListDevices = jest.fn();
const mockNavigateTo = jest.fn();

jest.mock('../api', () => ({
  setDefaultDevice: (...args: unknown[]) => mockSetDefaultDevice(...args),
  listDevices: (...args: unknown[]) => mockListDevices(...args),
  bindDevice: jest.fn(),
  unbindDevice: jest.fn(),
  updateDevice: jest.fn(),
}));

jest.mock('../../nav/index', () => ({
  navigateTo: (...args: unknown[]) => mockNavigateTo(...args),
  goBack: jest.fn(),
}));

import '../../i18n/locales/zh'; // 文案键全量取值（AC-12 零文案字面量）
import { act, create } from 'react-test-renderer';
import { NavigationContainer } from '@react-navigation/native';
import { createNativeStackNavigator } from '@react-navigation/native-stack';
import { __resetStoreForTest } from '../../store/store';
import { registerDevicesSlice, applyServerList, type DeviceRecord } from '../store';
import { DeviceSwitchScreen } from '../DeviceSwitchScreen';

const Stack = createNativeStackNavigator();

const THREE_DEVICES: DeviceRecord[] = [
  { id: 'd1', name: '客厅小泡泡', isDefault: true, status: 'online' },
  { id: 'd2', name: '卧室小泡泡', isDefault: false, status: 'offline' },
  { id: 'd3', name: '书房小泡泡', isDefault: false, status: 'offline' },
];

/** 聚焦刷新替身：经 listDevices 替身供「服务端真相」→ 真实 syncDevicesFromServer 落镜像
 *  （同步链路与生产同构，不经 store 打桩）；镜像源可变——set-default 成功样本用它重排 */
let currentList: DeviceRecord[] = [];
function stubList(list: DeviceRecord[]): void {
  currentList = list;
  mockListDevices.mockImplementation(() => Promise.resolve({ ok: true, data: currentList }));
}

async function renderSwitch(): Promise<any> {
  let tree: any;
  await act(async () => {
    tree = create(
      <NavigationContainer>
        {/* useFocusEffect（聚焦刷新）需要导航对象——同 RemindScreen.test.tsx 先例 */}
        <Stack.Navigator>
          <Stack.Screen name="DeviceSwitch" component={DeviceSwitchScreen} />
        </Stack.Navigator>
      </NavigationContainer>,
    );
    await Promise.resolve();
    await Promise.resolve();
    await Promise.resolve();
  });
  return tree;
}

function textsOf(tree: any): string[] {
  const texts: string[] = [];
  const walk = (node: any): void => {
    if (!node) return;
    if (typeof node === 'string') {
      texts.push(node);
      return;
    }
    if (Array.isArray(node)) {
      node.forEach(walk);
      return;
    }
    if (node.props?.children !== undefined) walk(node.props.children);
    (node.children ?? []).forEach(walk);
  };
  walk(tree.toJSON());
  return texts;
}

function toggleNode(tree: any, id: string): any {
  return tree.root.find((n: any) => n.props?.testID === `device-switch-toggle-${id}`);
}

async function flip(tree: any, id: string): Promise<void> {
  await act(async () => {
    toggleNode(tree, id).props.onValueChange(!toggleNode(tree, id).props.value);
    await Promise.resolve();
    await Promise.resolve();
    await Promise.resolve();
  });
}

beforeEach(() => {
  mockSetDefaultDevice.mockReset();
  mockListDevices.mockReset();
  mockNavigateTo.mockReset();
  __resetStoreForTest();
  registerDevicesSlice();
  stubList(THREE_DEVICES);
});

describe('AC-22 全量平铺 + 开关单选态', () => {
  it('三台设备（含默认项）全部渲染；默认项开关为开且禁用、非默认项为关可拨动', async () => {
    const tree = await renderSwitch();
    // 每台设备一行（item 节点齐备，含默认项——与旧弹层排除口径相反）
    for (const id of ['d1', 'd2', 'd3']) {
      expect(
        tree.root.findAll((n: any) => n.props?.testID === `device-switch-item-${id}`).length,
      ).toBeGreaterThan(0);
    }
    // 行内容（名称 / ID / 在线状态）
    const texts = textsOf(tree);
    expect(texts).toContain('客厅小泡泡');
    expect(texts).toContain('卧室小泡泡');
    expect(texts).toContain('书房小泡泡');
    expect(texts).toContain('在线');
    expect(texts).toContain('离线');
    // 开关单选态：默认项开且禁用；非默认项关且可拨动
    const d1 = toggleNode(tree, 'd1');
    expect(d1.props.value).toBe(true);
    expect(d1.props.disabled).toBe(true);
    const d2 = toggleNode(tree, 'd2');
    expect(d2.props.value).toBe(false);
    expect(d2.props.disabled).toBe(false);
    const d3 = toggleNode(tree, 'd3');
    expect(d3.props.value).toBe(false);
    expect(d3.props.disabled).toBe(false);
  });
});

describe('AC-23 拨动非默认设备开关', () => {
  it('拨动 d2 → 恰一次 set-default(d2) → 成功后镜像重排（d2 开、d1 关）', async () => {
    const tree = await renderSwitch();
    // 服务端样本：set-default 成功后真相重排（下次 list 返回新默认），镜像随刷新重排
    mockSetDefaultDevice.mockImplementation((id: string) => {
      currentList = THREE_DEVICES.map((d) => ({ ...d, isDefault: d.id === id }));
      return Promise.resolve({ ok: true });
    });
    await flip(tree, 'd2');
    expect(mockSetDefaultDevice).toHaveBeenCalledTimes(1);
    expect(mockSetDefaultDevice).toHaveBeenCalledWith('d2');
    // 镜像重排：d2 成为默认 → 开关状态刷新
    expect(toggleNode(tree, 'd2').props.value).toBe(true);
    expect(toggleNode(tree, 'd1').props.value).toBe(false);
    // 成功后失败提示清空
    expect(tree.root.findAll((n: any) => n.props?.testID === 'device-switch-fail')).toHaveLength(0);
  });
});

describe('切换成功但 GET list 刷新失败/旧列表（bug 回归：currentId 必须切到目标，防首页残留旧设备离线）', () => {
  it('set-default(d2) 成功但 list 刷新失败 → 镜像 currentId 仍切到 d2（开关重排），不等旧列表', async () => {
    const tree = await renderSwitch();
    // set-default 成功；随后的 GET list 刷新失败（当前 currentList 保持旧默认 d1 的 THREE_DEVICES）
    mockSetDefaultDevice.mockResolvedValue({ ok: true });
    mockListDevices.mockResolvedValue({ ok: false, message: '网络异常，请重试' });
    await flip(tree, 'd2');
    // 兜底生效：即使刷新失败，开关状态按成功切换重排（d2 开、d1 关）
    expect(toggleNode(tree, 'd2').props.value).toBe(true);
    expect(toggleNode(tree, 'd1').props.value).toBe(false);
    expect(mockSetDefaultDevice).toHaveBeenCalledWith('d2');
  });
  it('set-default 成功但 GET list 返回旧列表（isDefault 仍 d1，合并窗口旧应答）→ 兜底仍切到 d2', async () => {
    const tree = await renderSwitch();
    mockSetDefaultDevice.mockResolvedValue({ ok: true });
    // list 成功但返回旧列表（d1 仍是默认）——模拟 120ms 合并窗口吃到的旧应答
    mockListDevices.mockResolvedValue({ ok: true, data: THREE_DEVICES });
    await flip(tree, 'd2');
    expect(toggleNode(tree, 'd2').props.value).toBe(true);
    expect(toggleNode(tree, 'd1').props.value).toBe(false);
  });
});

describe('AC-25 切换失败', () => {
  it('set-default 失败 → 开关回弹（镜像不变）、就地提示失败文案', async () => {
    const tree = await renderSwitch();
    mockSetDefaultDevice.mockResolvedValue({ ok: false, message: '服务繁忙' });
    await flip(tree, 'd2');
    // 镜像不变：d2 仍非默认（开关受控回弹）、d1 仍默认
    expect(toggleNode(tree, 'd2').props.value).toBe(false);
    expect(toggleNode(tree, 'd1').props.value).toBe(true);
    // 就地提示（含服务端 message）
    const failNode = tree.root.find((n: any) => n.props?.testID === 'device-switch-fail');
    expect(failNode).toBeTruthy();
    expect(JSON.stringify(failNode.props.children)).toContain('切换失败');
    expect(JSON.stringify(failNode.props.children)).toContain('服务繁忙');
  });
});

describe('AC-24 注册入口', () => {
  it('点「注册新设备」→ 当前屏 DeviceRegister', async () => {
    const tree = await renderSwitch();
    const node = tree.root.find((n: any) => n.props?.testID === 'device-switch-register');
    act(() => {
      node.props.onPress();
    });
    expect(mockNavigateTo).toHaveBeenCalledWith('DeviceRegister');
  });
});

describe('AC-12 口径：聚焦刷新失败', () => {
  it('sync 失败 → refresh_fail 提示、镜像不篡改、不白屏', async () => {
    applyServerList(THREE_DEVICES); // 预置镜像
    mockListDevices.mockResolvedValue({ ok: false, message: '网络异常，请重试' }); // 刷新失败
    const tree = await renderSwitch();
    expect(textsOf(tree)).toContain('加载失败，请下拉重试');
    expect(textsOf(tree)).toContain('客厅小泡泡'); // 镜像保持预置值
  });
});
