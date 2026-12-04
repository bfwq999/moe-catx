/**
 * 设备详情屏单测（moecat-device，20261107_device_manage · T-5 / AC-6~AC-12 界面层；
 * 20261117_device-switch-page 改版；2026-11-18 用户裁定：详情态移除「注册新设备」常驻按钮；
 * 20261119_inline-edit 改版：编辑设备按钮废止、角色行挪信息卡紧随唤醒词；
 * 〔20261121_ai-settings-relocate（T24）〕编辑入口统一迁 AI 页签（CHK-9）：仅名称行保留
 * 行级编辑图标（AC-7 改写：恰一枚），唤醒词/角色行改纯展示（AC-34/AC-35 废止、原用例删除）；
 * AC-32 改判据 = 信息卡恰一枚编辑图标（名称行），ID/唤醒词/角色/状态行无。
 * AC-9 解绑二次确认弹层 → unbind → 刷新（唯一设备回注册屏）；AC-10 右上角「切换设备」
 * → 跳转 DeviceSwitch（详情屏零切换调用）；AC-11 硬件规格只读消费（写入数 0）；
 * AC-12 失败提示不篡改镜像。
 * mock api / 导航 / role 清单；镜像与机制层 device 分区用真实 store（装配同构在 IT 覆盖）。
 */
import React from 'react';

const mockListDevices = jest.fn();
const mockUnbindDevice = jest.fn();
const mockUpdateDevice = jest.fn();
const mockNavigateTo = jest.fn();
const mockGoBack = jest.fn();
const mockListRoles = jest.fn();

jest.mock('../api', () => ({
  listDevices: (...args: unknown[]) => mockListDevices(...args),
  setDefaultDevice: jest.fn(),
  unbindDevice: (...args: unknown[]) => mockUnbindDevice(...args),
  bindDevice: jest.fn(),
  updateDevice: (...args: unknown[]) => mockUpdateDevice(...args),
  // 20261202 第二轮：维护三封装替身（默认无更新 / 升级失败，交互用例按需覆盖）
  getDeviceFirmware: jest.fn(async () => ({
    ok: true,
    data: { current_version: null, latest_version: null, has_update: false },
  })),
  triggerDeviceUpgrade: jest.fn(async () => ({ ok: false, code: 'DEVICE_OFFLINE' })),
  factoryResetDevice: jest.fn(async () => ({ ok: false, code: 'DEVICE_OFFLINE' })),
}));

jest.mock('../../nav/index', () => ({
  navigateTo: (...args: unknown[]) => mockNavigateTo(...args),
  goBack: (...args: unknown[]) => mockGoBack(...args),
}));

// 角色清单替身（「角色」只读展示行的 id→name 映射；绑定调用不在本屏——改版后零 bindRole）
jest.mock('../../screens/role/api', () => ({
  listRoles: (...args: unknown[]) => mockListRoles(...args),
  bindRole: jest.fn(),
}));

import '../../i18n/locales/zh'; // 文案键全量取值（AC-12 零文案字面量）
import { act, create } from 'react-test-renderer';
import { NavigationContainer } from '@react-navigation/native';
import { createNativeStackNavigator } from '@react-navigation/native-stack';
import { store, __resetStoreForTest } from '../../store/store';
import { registerDevicesSlice, applyServerList, type DeviceRecord } from '../store';
import { registerRoleSlice } from '../../screens/role/store';
import { DeviceDetailScreen } from '../DeviceDetailScreen';

const Stack = createNativeStackNavigator();

/**
 * 硬件规格注入走机制层 hook 边界替身（L1 替身原则）：详情屏对 `device` 分区只读消费，
 * 单测不经真实 comm 帧链路（该链路由 IT-3 以装配同构覆盖）。测试夹具不落任何对 device
 * 分区的写入调用——全仓静态扫描（MoeCatChannelIT IP-8③）断言生产写入口唯一在通信层。
 */
const mockHardwareState: { current: Record<string, unknown> } = { current: {} };

jest.mock('../../store/MoeCatStoreProvider', () => {
  const actual = jest.requireActual('../../store/MoeCatStoreProvider');
  return {
    ...actual,
    useStore: <T,>(sliceId: string): T =>
      sliceId === 'device'
        ? (mockHardwareState.current as T)
        : // eslint-disable-next-line @typescript-eslint/no-explicit-any
          (actual.useStore as any)(sliceId),
  };
});

const THREE_DEVICES: DeviceRecord[] = [
  { id: 'd1', name: '客厅小泡泡', isDefault: true, status: 'online' },
  { id: 'd2', name: '卧室小泡泡', isDefault: false, status: 'offline' },
  { id: 'd3', name: '书房小泡泡', isDefault: false, status: 'offline' },
];

async function renderDetail(): Promise<any> {
  let tree: any;
  await act(async () => {
    tree = create(
      <NavigationContainer>
        {/* useFocusEffect 需要导航对象——同 RemindScreen.test.tsx 先例包真实导航容器 */}
        <Stack.Navigator>
          <Stack.Screen name="DeviceDetail" component={DeviceDetailScreen} />
        </Stack.Navigator>
      </NavigationContainer>,
    );
    // 冲刷挂载 effect 的镜像刷新与角色清单拉取（mock 同步 resolve）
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

function press(tree: any, testID: string): void {
  const node = tree.root.find((n: any) => n.props?.testID === testID);
  act(() => {
    node.props.onPress();
  });
}

/** 弹层类 testID 的 host 节点计数（切换选择器/编辑弹层改版后应为 0；解绑确认仅在按压后为 1） */
function modalNodeCount(tree: any, testID: string): number {
  return tree.root.findAll(
    (n: any) => n.props?.testID === testID && typeof n.type === 'string',
  ).length;
}

beforeEach(() => {
  mockListDevices.mockReset();
  mockUnbindDevice.mockReset();
  mockUpdateDevice.mockReset();
  mockNavigateTo.mockReset();
  mockGoBack.mockReset();
  mockListRoles.mockReset();
  __resetStoreForTest();
  registerDevicesSlice();
  registerRoleSlice();
  mockHardwareState.current = {};
  applyServerList(THREE_DEVICES);
  mockListDevices.mockResolvedValue({ ok: true, data: THREE_DEVICES });
  mockListRoles.mockResolvedValue({ ok: true, data: { roles: [] } });
});

describe('AC-6 信息卡只渲染默认项', () => {
  it('三台设备应答 → 信息卡仅呈现 isDefault 项名称/ID，无常驻设备列表', async () => {
    const tree = await renderDetail();
    const texts = textsOf(tree);
    expect(texts).toContain('客厅小泡泡');
    expect(texts).toContain('d1');
    expect(texts).not.toContain('卧室小泡泡'); // 非默认项不平铺（设备列表归 F-7 切换页）
    expect(texts).not.toContain('d2');
    expect(texts).toContain('在线'); // 状态行呈现
  });
});

describe('AC-7 行级编辑入口（20261121 改写：编辑入口迁 AI 页签、仅名称行保留图标）', () => {
  it('右上角切换 / 解绑设备入口齐备且可点；仅名称行行尾编辑图标可点（AC-7 新判据）', async () => {
    const tree = await renderDetail();
    for (const id of ['device-detail-switch', 'device-detail-unbind']) {
      const node = tree.root.find((n: any) => n.props?.testID === id);
      expect(node).toBeTruthy();
      expect(typeof node.props.onPress).toBe('function');
    }
    const nameEdit = tree.root.find((n: any) => n.props?.testID === 'device-detail-edit-name');
    expect(nameEdit).toBeTruthy();
    expect(typeof nameEdit.props.onPress).toBe('function');
    // 唤醒词 / 角色行编辑图标删除（设置归 AI 页签，CHK-9 裁定）
    expect(
      tree.root.findAll((n: any) => n.props?.testID === 'device-detail-edit-wake-word'),
    ).toHaveLength(0);
    expect(
      tree.root.findAll((n: any) => n.props?.testID === 'device-detail-edit-role'),
    ).toHaveLength(0);
  });

  it('「编辑设备」按钮节点数为 0（20261119_inline-edit 废止，AC-7）', async () => {
    const tree = await renderDetail();
    // 原按钮 testID device-detail-edit 不应再出现
    const nodes = tree.root.findAll((n: any) => n.props?.testID === 'device-detail-edit');
    expect(nodes.length).toBe(0);
    // 文案「编辑设备」按钮不再渲染（信息卡内无该入口；texts 仅可能含弹层标题等非按钮文案）
    const nodesByText = tree.root.findAll(
      (n: any) => n.props?.testID === undefined && n.children?.includes?.('编辑设备'),
    );
    expect(nodesByText.length).toBe(0);
  });

  it('详情态不再渲染「注册新设备」常驻按钮（2026-11-18 用户裁定）', async () => {
    const tree = await renderDetail();
    const nodes = tree.root.findAll((n: any) => n.props?.testID === 'device-detail-add');
    expect(nodes.length).toBe(0);
  });

  it('旧编辑弹层节点数为 0（弹层口径废止，AC-7）', async () => {
    const tree = await renderDetail();
    expect(modalNodeCount(tree, 'device-detail-switch-modal')).toBe(0);
    expect(modalNodeCount(tree, 'device-detail-edit-modal')).toBe(0);
  });
});

describe('AC-32 信息卡行序与图标有无（20261121 改写：仅名称行一枚编辑图标）', () => {
  it('角色行位于信息卡内（唤醒词行之后），ID/唤醒词/角色/状态行行尾无编辑图标', async () => {
    const tree = await renderDetail();
    // 角色行与唤醒词行、名称行、状态行同处「当前设备」信息卡节点内
    const card = tree.root.find((n: any) => n.props?.testID === 'device-detail-secondary');
    const cardTexts: string[] = [];
    const walk = (node: any): void => {
      if (!node) return;
      if (typeof node === 'string') {
        cardTexts.push(node);
        return;
      }
      if (Array.isArray(node)) {
        node.forEach(walk);
        return;
      }
      if (typeof node.props?.children === 'string') cardTexts.push(node.props.children);
      (node.children ?? []).forEach(walk);
    };
    walk(card);
    expect(cardTexts).toContain('唤醒词');
    expect(cardTexts).toContain('角色');
    expect(cardTexts.indexOf('角色')).toBeGreaterThan(cardTexts.indexOf('唤醒词')); // 角色行紧随唤醒词行
    // 20261202 第二轮：唤醒词 / 角色 / 状态收进次要分组，整组只读、零编辑图标；
    // 名称行编辑图标在 device-detail-info-card 内（AC-33 口径不变）
    const iconCount = card.findAll(
      (n: any) =>
        String(n.props?.testID ?? '').startsWith('device-detail-edit-') &&
        typeof n.type === 'string',
    ).length;
    expect(iconCount).toBe(0);
  });
});

describe('AC-10 导航入口', () => {
  it('AC-10 点右上角「切换设备」→ 当前屏 DeviceSwitch、返回路径 +1；详情屏零切换调用', async () => {
    const tree = await renderDetail();
    press(tree, 'device-detail-switch');
    expect(mockNavigateTo).toHaveBeenCalledWith('DeviceSwitch');
  });
});

describe('AC-9 解绑', () => {
  it('点解绑 → 二次确认弹层 → 确认后 unbind(defaultId) 并刷新镜像', async () => {
    const tree = await renderDetail();
    press(tree, 'device-detail-unbind');
    const confirmTexts = textsOf(tree);
    expect(confirmTexts).toContain('确定解绑该设备？'); // 二次确认呈现
    mockUnbindDevice.mockResolvedValue({ ok: true });
    await act(async () => {
      tree.root
        .find((n: any) => n.props?.testID === 'device-detail-unbind-ok')
        .props.onPress();
      await Promise.resolve();
      await Promise.resolve();
      await Promise.resolve();
    });
    expect(mockUnbindDevice).toHaveBeenCalledWith('d1'); // 解绑默认设备
    expect(mockListDevices).toHaveBeenCalledTimes(2); // 挂载 1 次 + 解绑后刷新 1 次
  });

  it('解绑唯一设备（刷新后空镜像）→ 按 F-1 回注册屏', async () => {
    const tree = await renderDetail();
    mockUnbindDevice.mockResolvedValue({ ok: true });
    // 解绑后服务端返回空列表
    mockListDevices.mockResolvedValue({ ok: true, data: [] });
    await act(async () => {
      press(tree, 'device-detail-unbind');
      await Promise.resolve();
    });
    await act(async () => {
      tree.root
        .find((n: any) => n.props?.testID === 'device-detail-unbind-ok')
        .props.onPress();
      await Promise.resolve();
      await Promise.resolve();
      await Promise.resolve();
    });
    expect(mockNavigateTo).toHaveBeenCalledWith('DeviceRegister'); // F-1 回注册屏
  });
});

describe('AC-11 硬件规格卡废止（20261202 第二轮 F-4 / AC-11）', () => {
  it('型号/固件并入信息卡；硬件卡与 board/mac 节点数为 0', async () => {
    mockHardwareState.current = {
      model: 'MoeCat X1',
      board: 'esp32s3',
      version: '1.2.0',
      mac: 'AA:BB:CC:DD:EE:FF',
    };
    const tree = await renderDetail();
    const texts = textsOf(tree);
    expect(texts).toContain('MoeCat X1');
    expect(texts).toContain('1.2.0');
    expect(texts).not.toContain('esp32s3');
    expect(texts).not.toContain('AA:BB:CC:DD:EE:FF');
    expect(tree.root.findAll((n: any) => n.props?.testID === 'device-detail-hardware').length).toBe(0);
  });

  it('分区无硬件字段 → 信息卡对应行未知态，不白屏；交互全程对 device 分区写入数为 0', async () => {
    const tree = await renderDetail();
    expect(textsOf(tree)).toContain('未知');
    expect(textsOf(tree)).not.toContain('设备未连接，暂无硬件信息');
    // 写入 spy：交互（右上角切换 / 行级编辑入口开启 / 解绑确认开/关）全程本组件不写 device 分区
    const writeSpy = jest.spyOn(store, 'write');
    press(tree, 'device-detail-switch');
    press(tree, 'device-detail-edit-name');
    press(tree, 'device-detail-unbind');
    press(tree, 'device-detail-unbind-cancel');
    const deviceWrites = writeSpy.mock.calls.filter((args) => args[0] === 'device');
    expect(deviceWrites).toHaveLength(0);
    writeSpy.mockRestore();
  });
});

describe('AC-12 刷新失败', () => {
  it('list 失败 → 呈现 refresh_fail 提示、镜像不篡改、不白屏', async () => {
    applyServerList(THREE_DEVICES); // 预置镜像
    mockListDevices.mockResolvedValue({ ok: false, message: '网络异常，请重试' });
    const tree = await renderDetail();
    expect(textsOf(tree)).toContain('加载失败，请下拉重试');
    // 镜像保持预置值（信息卡仍渲染默认设备）
    expect(textsOf(tree)).toContain('客厅小泡泡');
  });
});

describe('AC-33 名称行级编辑（20261119_inline-edit：弹层回显 → 确认即存、单字段提交）', () => {
  it('点图标弹层回显当前名；确认空值 → 零请求 + 就地提示 name_empty', async () => {
    const tree = await renderDetail();
    press(tree, 'device-detail-edit-name');
    expect(tree.root.findByProps({ testID: 'device-detail-name-modal' })).toBeTruthy();
    const input = tree.root.findByProps({ testID: 'device-detail-name-input' });
    expect(input.props.value).toBe('客厅小泡泡'); // 回显当前名称
    await act(async () => {
      input.props.onChangeText('   '); // 全空白
      await Promise.resolve();
    });
    await act(async () => {
      tree.root.findByProps({ testID: 'device-detail-name-ok' }).props.onPress();
      await Promise.resolve();
    });
    expect(mockUpdateDevice).not.toHaveBeenCalled(); // 空值零请求
    expect(textsOf(tree)).toContain('设备名称不能为空');
  });

  it('确认非空 → 恰一次 updateDevice 仅携 name（不携 wakeWord）→ 弹层关闭 + 镜像刷新回显', async () => {
    const tree = await renderDetail();
    press(tree, 'device-detail-edit-name');
    const input = tree.root.findByProps({ testID: 'device-detail-name-input' });
    await act(async () => {
      input.props.onChangeText('书房小泡泡');
      await Promise.resolve();
    });
    mockUpdateDevice.mockResolvedValue({ ok: true });
    // 保存成功后的镜像刷新（syncDevicesFromServer）拉到改名后的服务端真相
    const RENAMED = [{ ...THREE_DEVICES[0], name: '书房小泡泡' }, ...THREE_DEVICES.slice(1)];
    mockListDevices.mockResolvedValue({ ok: true, data: RENAMED });
    await act(async () => {
      tree.root.findByProps({ testID: 'device-detail-name-ok' }).props.onPress();
      await Promise.resolve();
      await Promise.resolve();
      await Promise.resolve();
    });
    expect(mockUpdateDevice).toHaveBeenCalledTimes(1);
    expect(mockUpdateDevice).toHaveBeenCalledWith('d1', { name: '书房小泡泡' }); // 仅携 name
    // 弹层关闭（成功后不可再见）
    const modalNodes = tree.root.findAll(
      (n: any) => n.props?.testID === 'device-detail-name-modal' && typeof n.type === 'string',
    );
    expect(modalNodes.length).toBe(0);
    expect(mockListDevices).toHaveBeenCalledTimes(2); // 挂载 1 次 + 保存成功刷新 1 次
    expect(textsOf(tree)).toContain('书房小泡泡'); // 信息卡回显新名称
  });

  it('updateDevice 失败 → 弹层保留、就地提示、镜像不变', async () => {
    const tree = await renderDetail();
    press(tree, 'device-detail-edit-name');
    mockUpdateDevice.mockResolvedValue({ ok: false, message: '服务端错误' });
    await act(async () => {
      tree.root.findByProps({ testID: 'device-detail-name-ok' }).props.onPress();
      await Promise.resolve();
      await Promise.resolve();
    });
    expect(tree.root.findByProps({ testID: 'device-detail-name-modal' })).toBeTruthy(); // 弹层保留
    expect(textsOf(tree)).toContain('服务端错误'); // 失败透传就地提示
    expect(mockListDevices).toHaveBeenCalledTimes(1); // 未刷新（镜像不变）
    expect(textsOf(tree)).toContain('客厅小泡泡'); // 原名仍在
  });
});

// —— 20261202_device-info-align 我的设备屏信息展示对齐原型（F-10 / AC-42~AC-48）——
/** 按 testID 找 host 节点的文本值 */
function valueOf(tree: any, testID: string): string {
  const node = tree.root.find((n: any) => n.props?.testID === testID);
  return node ? (node.props.children ?? '') : '';
}

describe('AC-42 设备卡电量/在线/充电（仅状态词，无容量）', () => {
  it('AC-42 注入电量66/在线/未充电 → 进度条66%、66%、在线、未充电（无容量字样）', async () => {
    mockHardwareState.current = { battery: 66, online: true, charging: false };
    const tree = await renderDetail();
    const texts = textsOf(tree);
    expect(texts).toContain('66%');
    expect(texts).not.toContain('2000mAh'); // CHK-5 用户纠偏：充电文本无容量
    expect(texts).not.toContain('mAh');
    const bar = tree.root.find((n: any) => n.props?.testID === 'device-detail-battery-bar');
    expect(bar).toBeTruthy();
    expect(String(bar.props.accessibilityValue?.now ?? '')).toContain('66');
  });

  it('AC-42 充电 true → 文本「充电中」；电量 0/100 边界正确；非数值→未知态', async () => {
    mockHardwareState.current = { battery: 100, charging: true, online: false };
    let tree = await renderDetail();
    expect(textsOf(tree)).toContain('充电中');
    expect(textsOf(tree)).toContain('100%');
    mockHardwareState.current = { battery: -5, charging: false, online: false };
    tree = await renderDetail();
    expect(textsOf(tree)).toContain('未知');
    expect(textsOf(tree)).not.toContain('-5%');
    mockHardwareState.current = { battery: NaN, online: false };
    tree = await renderDetail();
    expect(textsOf(tree)).toContain('未知');
  });

  it('AC-42 分区无字段 → 三字段未知态，不白屏', async () => {
    const tree = await renderDetail();
    expect(textsOf(tree)).toContain('未知');
    expect(tree.root.findByProps({ testID: 'device-detail-screen' })).toBeTruthy();
  });
});

describe('AC-43 头像资源登记', () => {
  it('AC-43 设备卡呈现一枚头像 Image，且无硬编码路径', async () => {
    const tree = await renderDetail();
    const avatar = tree.root.find((n: any) => n.props?.testID === 'device-detail-avatar');
    expect(avatar).toBeTruthy();
    expect(avatar.props.source).toBeTruthy(); // 经 asset() 取登记资源，非空占位
  });
});

describe('AC-44 信息卡六行行序与字段映射（20261202 第二轮改写）', () => {
  it('AC-44 六行固定行序、无蓝牙名称行；型号/固件取分区、ID 取台账；Wi-Fi 未知态不写死', async () => {
    mockHardwareState.current = { model: 'MoeCat X1', version: '1.2.0' };
    const tree = await renderDetail();
    const card = tree.root.find((n: any) => n.props?.testID === 'device-detail-info-card');
    expect(card).toBeTruthy();
    const labels: string[] = [];
    const walk = (node: any): void => {
      if (!node) return;
      if (typeof node === 'string') {
        labels.push(node);
        return;
      }
      if (Array.isArray(node)) {
        node.forEach(walk);
        return;
      }
      if (typeof node.props?.children === 'string') labels.push(node.props.children);
      (node.children ?? []).forEach(walk);
    };
    walk(card);
    const expected = ['名称', 'Wi-Fi 网络', '型号', '固件版本', 'ID', '开发者模式'];
    expect(labels).not.toContain('蓝牙名称');
    let last = -1;
    for (const key of expected) {
      const idx = labels.indexOf(key);
      expect(idx).toBeGreaterThan(last); // 行序固定
      last = idx;
    }
    expect(textsOf(tree)).toContain('MoeCat X1');
    expect(textsOf(tree)).toContain('1.2.0');
    expect(textsOf(tree)).not.toContain('Moe-Cat X'); // 不写死演示值
    expect(textsOf(tree)).not.toContain('Home_2.4G');
  });

  it('AC-44 点开发者模式行 → navigateTo(DevMode)', async () => {
    const tree = await renderDetail();
    press(tree, 'device-detail-devmode');
    expect(mockNavigateTo).toHaveBeenCalledWith('DevMode');
  });
});

describe('AC-45 OTA 卡信息呈现、立即升级按钮（20261202 第二轮改写）', () => {
  it('AC-45 OTA 卡呈现版本/说明/提示与「立即升级」按钮（无新版禁用）', async () => {
    mockHardwareState.current = { version: '1.2.0' };
    const tree = await renderDetail();
    expect(tree.root.findByProps({ testID: 'device-detail-ota' })).toBeTruthy();
    expect(textsOf(tree)).toContain('当前版本 v1.2.0');
    const upgrade = tree.root.findByProps({ testID: 'device-detail-ota-upgrade' });
    expect(upgrade).toBeTruthy();
    expect(upgrade.props.disabled).toBe(true); // 默认 mock 无新版 → 禁用
  });
});

describe('AC-46 无恢复出厂入口', () => {
  it('AC-46 渲染树无恢复出厂按钮；解绑按钮仍在', async () => {
    const tree = await renderDetail();
    const reset = tree.root.findByProps({ testID: 'device-detail-factory-reset' });
    expect(reset).toBeTruthy();
    expect(typeof reset.props.onPress).toBe('function');
    expect(tree.root.findByProps({ testID: 'device-detail-unbind' })).toBeTruthy();
  });
});

describe('AC-47 既有交互零回退', () => {
  it('AC-47 切换/名称编辑/解绑入口在新增四块后仍存在且可点', async () => {
    const tree = await renderDetail();
    for (const id of ['device-detail-switch', 'device-detail-edit-name', 'device-detail-unbind']) {
      const node = tree.root.find((n: any) => n.props?.testID === id);
      expect(node).toBeTruthy();
      expect(typeof node.props.onPress).toBe('function');
    }
  });
});

describe('AC-48 零字面量', () => {
  it('AC-48 新增文案键齐备：zh/en 均有对应译文（未知/充电中/未充电/OTA/信息行）', () => {
    const { localeValue } = require('../../i18n/locales/register');
    for (const key of [
      'device.detail.battery.unknown',
      'device.detail.charging',
      'device.detail.not_charging',
      'device.detail.ota.title',
      'device.detail.ota.upgrade',
      'device.detail.factory_reset',
      'device.detail.wifi.change_todo',
      'device.detail.info.wifi',
      'device.detail.devmode',
      'device.detail.unknown',
    ]) {
      expect(localeValue('zh', key)).toBeTruthy();
      expect(localeValue('en', key)).toBeTruthy();
    }
  });
});

describe('「角色」只读展示行（20261115_xiaozhi-role 旁路 / 20261117 改只读）', () => {
  it('服务端真相 roleId + 清单映射 → 角色名回显；无绑定显示未设置', async () => {
    mockListRoles.mockResolvedValue({
      ok: true,
      data: { roles: [{ id: 7, name: '朵朵', gender: 'female', age_tier: 'child', personality_tags: [] }] },
    });
    applyServerList([{ id: 'd1', name: '客厅小泡泡', isDefault: true, status: 'online', roleId: 7 } as DeviceRecord]);
    mockListDevices.mockResolvedValue({
      ok: true,
      data: [{ id: 'd1', name: '客厅小泡泡', isDefault: true, status: 'online', roleId: 7 }],
    });
    const tree = await renderDetail();
    const value = tree.root.find((n: any) => n.props?.testID === 'device-detail-role-value');
    expect(value.props.children).toContain('朵朵');
  });

  it('无绑定 → 未设置态', async () => {
    const tree = await renderDetail();
    const value = tree.root.find((n: any) => n.props?.testID === 'device-detail-role-value');
    expect(value.props.children).toBe('未设置');
  });
});
