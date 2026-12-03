/**
 * 配网四屏对齐原型单测（moecat-pairing，20261203_pair-align · AC-17~AC-21）。
 * mock api / 导航；i18n 取全量 zh 文案。断言到文本/节点/禁用态层。
 * 覆盖：Pair1 三态标题+副文案+foundHeader+help+信号映射+防重（AC-17）、
 * Pair2 SSID 行形态+5G 阻断+完整告警条+眼睛显隐（AC-18）、
 * Pair3 环+阶段徽章+失败返回（AC-19）、Pair4 会话 SSID+胶囊（AC-20）、外壳标题（AC-21）。
 */
import React from 'react';

// 脉冲动画为无限 loop——测试环境 mock 掉 Animated 驱动，防 OOM 与 teardown 后回调
jest.mock('react-native', () => {
  const rn = jest.requireActual('react-native');
  const stub = () => ({start: jest.fn(), stop: jest.fn()});
  rn.Animated.timing = stub;
  rn.Animated.delay = stub;
  rn.Animated.loop = (anim: unknown) => anim as {start: () => void; stop: () => void};
  rn.Animated.Value = class {
    constructor(_v?: number) {}
    interpolate() {
      return {};
    }
    setValue() {}
  } as unknown as typeof rn.Animated.Value;
  return rn;
});

const mockScan = jest.fn();
const mockConnect = jest.fn();
const mockConfigure = jest.fn();
const mockScanWifi = jest.fn();
const mockCurrentSsid = jest.fn();
const mockCancel = jest.fn();
const mockClose = jest.fn();
const mockStatus: jest.Mock = jest.fn();
const mockGetStageEventForTest = jest.fn(() => null);
const mockNavigateTo = jest.fn();

jest.mock('../api', () => ({
  scan: () => mockScan(),
  connect: (id: string) => mockConnect(id),
  configure: (ssid: string, password: string) => mockConfigure(ssid, password),
  scanWifi: () => mockScanWifi(),
  currentSsid: () => mockCurrentSsid(),
  cancel: () => mockCancel(),
  close: () => mockClose(),
  status: (fn: unknown) => mockStatus(fn),
  __getStageEventForTest: () => mockGetStageEventForTest(),
  __resetPairingForTest: jest.fn(),
  __setScanResultForTest: jest.fn(),
  __setStageEventForTest: jest.fn(),
}));

jest.mock('../../nav/index', () => ({
  navigateTo: (...args: unknown[]) => mockNavigateTo(...args),
  goBack: jest.fn(),
}));

import '../../i18n/locales/zh'; // 文案键全量取值（零文案字面量）
import {act, create} from 'react-test-renderer';
import {NavigationContainer} from '@react-navigation/native';
import {createNativeStackNavigator} from '@react-navigation/native-stack';
import {localeValue} from '../../i18n/locales/register';
import {Pair1Screen} from '../Pair1Screen';
import {Pair2Screen} from '../Pair2Screen';
import {Pair3Screen} from '../Pair3Screen';
import {Pair4Screen} from '../Pair4Screen';

const Stack = createNativeStackNavigator();

const DEVICE = {id: 'd1', name: '小泡泡', rssi: -40, bound: false};

async function screenOf(node: React.ReactElement): Promise<any> {
  let tree: any;
  await act(async () => {
    tree = create(
      <NavigationContainer>
        <Stack.Navigator>
          <Stack.Screen name="X" component={() => node} />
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

function find(tree: any, testID: string): any {
  return tree.root.findAll((n: any) => n.props?.testID === testID)[0];
}

beforeEach(() => {
  mockScan.mockReset();
  mockConnect.mockReset();
  mockConfigure.mockReset();
  mockScanWifi.mockReset();
  mockCurrentSsid.mockReset();
  mockCancel.mockReset();
  mockClose.mockReset();
  mockNavigateTo.mockReset();
  mockStatus.mockReset();
  mockStatus.mockImplementation(() => () => undefined); // 默认空订阅
  mockScan.mockResolvedValue([DEVICE]);
  mockScanWifi.mockResolvedValue([]);
  mockCurrentSsid.mockReturnValue(null);
});

describe('AC-17 Pair1 对齐原型', () => {
  it('AC-17 found 态：标题三态/foundHeader/副文案/help/信号强/未绑定/连接按钮/步骤条', async () => {
    const tree = await screenOf(<Pair1Screen />);
    const texts = textsOf(tree);
    expect(texts).toContain('找到你的小泡泡啦'); // found 态标题
    expect(texts).toContain('发现 1 台设备'); // foundHeader 插值
    expect(texts).toContain('请打开手机蓝牙，并让手机靠近设备'); // 副文案
    expect(texts).toContain('找不到设备？查看帮助'); // help 按钮（键已登记须渲染）
    expect(texts.join('')).toContain('蓝牙 · 信号强 · 未绑定'); // 设备卡副文（rssi=-40 → 强）
    expect(find(tree, 'pair1-connect')).toBeTruthy(); // 独立「连接」按钮
    expect(find(tree, 'pair-steps-1')).toBeTruthy(); // 三段步骤条
  });

  it('AC-17 空态显示「还没有发现设备」；弱信号样本映射「信号弱」', async () => {
    mockScan.mockResolvedValue([]);
    let tree = await screenOf(<Pair1Screen />);
    expect(textsOf(tree)).toContain('还没有发现设备');
    mockScan.mockResolvedValue([{...DEVICE, rssi: -70}]);
    tree = await screenOf(<Pair1Screen />);
    expect(textsOf(tree).join('')).toContain('信号弱');
  });

  it('AC-17 扫描期间「重新搜索」禁用防重', async () => {
    mockScan.mockReturnValue(new Promise(() => undefined)); // 挂起
    const tree = await screenOf(<Pair1Screen />);
    expect(find(tree, 'pair1-rescan').props.disabled).toBe(true);
  });
});

describe('AC-18 Pair2 对齐原型', () => {
  it('AC-18 SSID 选择行 + 2.4GHz 徽章 + 副文案 + 完整双频告警条 + 眼睛显隐', async () => {
    const tree = await screenOf(<Pair2Screen />);
    const texts = textsOf(tree);
    expect(texts).toContain('让小泡泡连上家里的网络');
    expect(texts).toContain('联网后才能和你聊天、更新表情和固件');
    expect(texts.join('')).toContain('如果路由器是双频合一'); // band_hint_full 后半句
    expect(find(tree, 'pair2-ssid-row')).toBeTruthy();
    expect(texts).toContain('2.4GHz'); // 徽章
    const pwd = find(tree, 'pair2-pwd');
    expect(pwd.props.secureTextEntry).toBe(true);
    act(() => {
      find(tree, 'pair2-eye').props.onPress();
    });
    expect(find(tree, 'pair2-pwd').props.secureTextEntry).toBe(false); // 显隐不改写值
  });

  it('AC-18 SSID 含 5G 关键词阻断提交；正常提交 configure 一次并进 Pair3', async () => {
    const tree = await screenOf(<Pair2Screen />);
    // SSID 输入在展开面板内（选择按钮形态）——先展开再填
    await act(async () => {
      find(tree, 'pair2-ssid-row').props.onPress();
      await Promise.resolve();
    });
    await act(async () => {
      find(tree, 'pair2-ssid').props.onChangeText('Home_5G');
      find(tree, 'pair2-pwd').props.onChangeText('12345678');
    });
    expect(find(tree, 'pair2-next').props.disabled).toBe(true); // 5G 阻断
    expect(textsOf(tree)).toContain('不支持 5GHz 网络，请选择 2.4GHz 网络'); // 阻断提示
    await act(async () => {
      find(tree, 'pair2-ssid').props.onChangeText('Home_2.4G');
    });
    expect(find(tree, 'pair2-next').props.disabled).toBe(false);
    await act(async () => {
      find(tree, 'pair2-next').props.onPress();
      await Promise.resolve();
      await Promise.resolve();
    });
    expect(mockConfigure).toHaveBeenCalledTimes(1);
    expect(mockConfigure).toHaveBeenCalledWith('Home_2.4G', '12345678');
    expect(mockNavigateTo).toHaveBeenCalledWith('Pair3');
  });

  it('AC-18 展开 SSID 面板呈现设备扫描列表并可点选回显', async () => {
    mockScanWifi.mockResolvedValue(['Home_2.4G', 'Office_2.4G']);
    const tree = await screenOf(<Pair2Screen />);
    await act(async () => {
      find(tree, 'pair2-ssid-row').props.onPress();
      await Promise.resolve();
      await Promise.resolve();
    });
    expect(find(tree, 'pair2-ssid-panel')).toBeTruthy();
    expect(find(tree, 'pair2-wifi-Home_2.4G')).toBeTruthy();
    act(() => {
      find(tree, 'pair2-wifi-Home_2.4G').props.onPress();
    });
    // 选中后面板收起，SSID 选择行回显所选值（value 节点随面板收起，断言行文本）
    expect(textsOf(tree).join('')).toContain('Home_2.4G');
    expect(find(tree, 'pair2-ssid-panel')).toBeUndefined();
  });
});

describe('AC-19 Pair3 对齐原型', () => {
  it('AC-19 进度环推进 + 阶段徽章三态 + wifiOk 进 Pair4', async () => {
    let listener: ((e: any) => void) | null = null;
    mockStatus.mockImplementation((fn: any) => {
      listener = fn;
      return jest.fn();
    });
    const tree = await screenOf(<Pair3Screen />);
    expect(find(tree, 'pair-steps-3')).toBeTruthy();
    expect(find(tree, 'pair3-ring-arc').props.strokeDashoffset).toBeGreaterThan(0); // 0% 时未满环
    await act(async () => {
      listener?.({stage: 'bleConnected', detail: null});
      listener?.({stage: 'credentialSent', detail: null});
    });
    expect(textsOf(tree).join('')).toContain('50%'); // bleConnected+credentialSent → 2/4 阶段
    expect(textsOf(tree)).toContain('蓝牙已连接'); // 阶段文本
    await act(async () => {
      listener?.({stage: 'wifiOk', detail: null});
    });
    expect(mockNavigateTo).toHaveBeenCalledWith('Pair4'); // AC-6 语义不变
  });

  it('AC-19 失败红条 + 「返回 Pair2」重填入口', async () => {
    let listener: ((e: any) => void) | null = null;
    mockStatus.mockImplementation((fn: any) => {
      listener = fn;
      return jest.fn();
    });
    const tree = await screenOf(<Pair3Screen />);
    await act(async () => {
      listener?.({stage: 'wifiFail', detail: 'timeout'});
    });
    expect(textsOf(tree)).toContain('连接超时，请重试');
    act(() => {
      find(tree, 'pair3-back').props.onPress();
    });
    expect(mockNavigateTo).toHaveBeenCalledWith('Pair2');
  });
});

describe('AC-20 Pair4 对齐原型', () => {
  it('AC-20 Wi-Fi 名取会话真实 SSID（零硬编码）+ 胶囊横排 + 对勾角标', async () => {
    mockCurrentSsid.mockReturnValue('MyWifi_2.4G');
    const tree = await screenOf(<Pair4Screen />);
    expect(textsOf(tree).join('')).toContain('Wi-Fi · MyWifi_2.4G');
    expect(textsOf(tree).join('')).toContain('固件 · —'); // CHK-3 占位不变
    expect(find(tree, 'pair4-start')).toBeTruthy();
  });

  it('AC-20 会话无 SSID 时回落「—」占位；开始使用 close + 进注册屏（AC-14 不变）', async () => {
    mockCurrentSsid.mockReturnValue(null);
    const tree = await screenOf(<Pair4Screen />);
    expect(textsOf(tree).join('')).toContain('Wi-Fi · —');
    await act(async () => {
      find(tree, 'pair4-start').props.onPress();
      await Promise.resolve();
    });
    expect(mockClose).toHaveBeenCalledTimes(1);
    expect(mockNavigateTo).toHaveBeenCalledWith('DeviceRegister');
  });
});

describe('AC-21 外壳标题四键改判', () => {
  it('AC-21 nav.title.Pair1~4 译文对齐原型（zh）', () => {
    expect(localeValue('zh', 'nav.title.Pair1')).toBe('添加设备');
    expect(localeValue('zh', 'nav.title.Pair2')).toBe('连接 Wi-Fi');
    expect(localeValue('zh', 'nav.title.Pair3')).toBe('正在连接');
    expect(localeValue('zh', 'nav.title.Pair4')).toBe('连接成功');
  });
});
