/**
 * 配网四屏组件渲染与交互单元测试（20261202_ble-provisioning）。
 * 从 spec.md AC-1/2/3/7/9/11/12/14 派生，测试名带 AC 号可 grep。
 */
/* eslint-disable @typescript-eslint/no-explicit-any */
import {textOf, findPressable, render, act} from '../helpers/test-utils';
import {Pair1Screen} from '../../src/moecat/pairing/Pair1Screen';
import {Pair2Screen} from '../../src/moecat/pairing/Pair2Screen';
import {Pair3Screen} from '../../src/moecat/pairing/Pair3Screen';
import {Pair4Screen} from '../../src/moecat/pairing/Pair4Screen';
import {
  __getNavigationForTest as getNav,
  __resetPairingForTest as resetPairing,
  __setScanResultForTest as setScan,
  __setStageEventForTest as setStage,
  setBleAvailableForTest,
} from '../../src/moecat/pairing/api';

beforeEach(() => {
  resetPairing();
  setBleAvailableForTest(true);
  (globalThis as any).__pairSentFrames = [];
});

describe('AC-1 四屏核心控件', () => {
  it('AC-1 Pair1 呈现脉冲/设备卡/重新搜索与步骤条', async () => {
    const tree = await render(<Pair1Screen />);
    const texts = textOf(tree.toJSON());
    expect(texts.join(' ')).toMatch(/找到你的小泡泡啦|还没有发现设备|正在搜索/); // 20261203_pair-align 三态标题
    expect(texts.join(' ')).toContain('重新搜索');
    expect(findPressable(tree.root, '重新搜索')).not.toBeNull();
  });
  it('AC-1 Pair2 呈现 SSID/密码/2.4GHz 提示/下一步且无记住网络', async () => {
    const tree = await render(<Pair2Screen />);
    const texts = textOf(tree.toJSON()).join(' ');
    expect(texts).toContain('Wi-Fi 名称');
    expect(tree.root.findAll((n: any) => n.props?.testID === 'pair2-pwd')[0].props.placeholder).toContain('Wi-Fi 密码'); // 新 UI 密码无 label（选择按钮形态）
    expect(texts).toContain('5GHz');
    expect(texts).not.toContain('记住');
  });
  it('AC-1 Pair3 呈现四阶段与取消', async () => {
    const tree = await render(<Pair3Screen />);
    const texts = textOf(tree.toJSON()).join(' ');
    for (const stage of ['蓝牙已连接', '发送网络信息', '设备连接 Wi-Fi', '绑定到你的账号']) {
      expect(texts).toContain(stage);
    }
    expect(texts).toContain('取消');
  });
  it('AC-1 Pair4 呈现三信息胶囊与开始使用', async () => {
    const tree = await render(<Pair4Screen />);
    const texts = textOf(tree.toJSON()).join(' ');
    expect(texts).toContain('Wi-Fi');
    expect(texts).toContain('固件');
    expect(texts).toContain('电量');
    expect(texts).toContain('开始使用');
  });
});

describe('AC-2 发现列表过滤与单次连接', () => {
  it('AC-2 只显示 Xiaozhi-Blufi 广播名设备，重复点连接只连一次', async () => {
    setScan([
      {id: 'd1', name: 'Xiaozhi-Blufi', rssi: -50, bound: false},
      {id: 'd2', name: 'Other-Device', rssi: -40, bound: false},
    ]);
    const tree = await render(<Pair1Screen />);
    const texts = textOf(tree.toJSON()).join(' ');
    expect(texts).toContain('Moe-Cat X');
    expect(texts).not.toContain('Other-Device');
    const connect = findPressable(tree.root, '连接'); // 新 UI 独立渐变「连接」按钮（整卡不可点）
    await act(async () => {
      connect?.props.onPress();
      connect?.props.onPress();
    });
    expect((globalThis as any).__pairConnectCalls).toBe(1);
  });
});

describe('AC-3 表单校验', () => {
  it('AC-3 名称/密码为空时下一步禁用', async () => {
    const tree = await render(<Pair2Screen />);
    const next = findPressable(tree.root, '下一步');
    expect(next?.props.disabled).toBe(true);
  });
});

describe('AC-7 成功页与开始使用', () => {
  it('AC-7 固件/电量取不到显示 —，开始使用断开 BLE', async () => {
    const tree = await render(<Pair4Screen />);
    expect(textOf(tree.toJSON()).join(' ')).toContain('—');
    const start = findPressable(tree.root, '开始使用');
    await act(async () => {
      start?.props.onPress();
    });
    expect((globalThis as any).__pairDisconnectCalls).toBe(1);
  });
});

describe('AC-9 空态', () => {
  it('AC-9 无设备时显示还没有发现设备', async () => {
    setScan([]);
    const tree = await render(<Pair1Screen />);
    expect(textOf(tree.toJSON()).join(' ')).toContain('还没有发现设备');
  });
});

describe('AC-11 三类失败文案', () => {
  it('AC-11 认证失败/找不到网络/超时呈现可区分文案', async () => {
    setStage({stage: 'wifiFail', detail: 'authFail'});
    const t1 = await render(<Pair3Screen />);
    expect(textOf(t1.toJSON()).join(' ')).toContain('密码错误');
    resetPairing();
    setStage({stage: 'wifiFail', detail: 'noAp'});
    const t2 = await render(<Pair3Screen />);
    expect(textOf(t2.toJSON()).join(' ')).toContain('找不到该 Wi-Fi');
    resetPairing();
    setStage({stage: 'wifiFail', detail: 'timeout'});
    const t3 = await render(<Pair3Screen />);
    expect(textOf(t3.toJSON()).join(' ')).toContain('超时');
  });
});

describe('AC-12 取消', () => {
  it('AC-12 取消确认后断开 BLE 并回来源页', async () => {
    const tree = await render(<Pair3Screen />);
    const cancel = findPressable(tree.root, '取消');
    await act(async () => {
      cancel?.props.onPress();
    });
    expect(textOf(tree.toJSON()).join(' ')).toContain('确定取消配网吗');
    const all = tree.root.findAll((n: any) => typeof n.props?.onPress === 'function');
    await act(async () => { all[all.length - 1]?.props.onPress(); });
    expect((globalThis as any).__pairDisconnectCalls).toBe(1);
    expect(getNav()).toBe('Home');
  });
});

describe('AC-14 导航到注册屏', () => {
  it('AC-14 开始使用后导航到 DeviceRegister 而非 Pair1', async () => {
    const tree = await render(<Pair4Screen />);
    const start = findPressable(tree.root, '开始使用');
    await act(async () => {
      start?.props.onPress();
    });
    expect(getNav()).toBe('DeviceRegister');
  });
});
