/**
 * IP-4 / IT-3（DeviceHardwareIT）：硬件规格只读消费（integration-test.md IT-3）。
 * 装配同构：真渲染 MoeCatApp 全链，机制层 `device` 实时状态分区的硬件字段经
 * **真实下行帧链路**注入（sim push 注入帧文本 → frame.ts 单点解码 → 登记校验 →
 * comm 写分区 → 订阅重渲染），不由测试直喂 store.write 造中间态。
 * 只读断言：交互全程 spy store.write，本组件对 `device` 分区写入次数为 0（AC-11）。
 */
import { navigateTo } from '../../src/moecat/nav/index';
import { store } from '../../src/moecat/store/store';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
import { registerEvent } from '../../src/moecat/comm/registry';
import { registerSimResponder, type SimResponder, type SimPushHandle } from '../../src/moecat/comm/channel/sim';
import { installSimChannel, mountApp, hostTexts, resetAllRegistries, act, unmountAllTrees } from '../helpers/it-utils';

let push: SimPushHandle;

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerDevicesSlice();
  // state 事件由 moecat-home 登记（reset 后按生产装配口径重装；本 IT 只消费该事件的硬件字段扩展）
  registerEvent({
    name: 'state',
    params: { online: 'boolean?', battery: 'number?', charging: 'boolean?', mood: 'number?', bound: 'boolean?', model: 'string?', board: 'string?', version: 'string?', mac: 'string?' },
    owner: '20261107_device_manage-IT3',
  });
  push = installSimChannel();
  registerSimResponder(((spec) => {
    if (spec.path === '/xiaozhi/device/list') {
      return {
        ok: true,
        data: { devices: [{ device_id: 'd1', device_name: '客厅小泡泡', is_default: true }] },
      };
    }
    return { ok: true, data: {} };
  }) as SimResponder);
  applyServerList([{ id: 'd1', name: '客厅小泡泡', isDefault: true }]);
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

async function openDetail(): Promise<any> {
  const root = await mountApp();
  await act(async () => {
    navigateTo('DeviceDetail');
  });
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 300));
  });
  return root;
}

function injectHardware(): Promise<void> {
  // 经真实下行帧链路注入（CHK-5 口径：随设备连接上报、WS 推送写入）；
  // 分区通知走微任务批量 flush——act 内冲刷微任务后再断言
  return act(async () => {
    push.inject(
      JSON.stringify({
        t: 'evt',
        n: 'state',
        s: 1,
        d: { deviceId: 'd1', model: 'MoeCat X1', board: 'esp32s3', version: '1.2.0', mac: 'AA:BB:CC:DD:EE:FF' }, // 20261111 归属过滤：台账 currentId=d1，帧须带同值 deviceId
      }),
    );
    await Promise.resolve();
    await Promise.resolve();
  });
}

describe('IP-4 DeviceHardwareIT', () => {
  it('AC11_hardware_fields_rendered：分区注入四字段 → 硬件规格卡四行呈现对应值', async () => {
    const root = await openDetail();
    await injectHardware();
    const texts = hostTexts(root);
    expect(texts).toContain('MoeCat X1');
    expect(texts).toContain('esp32s3');
    expect(texts).toContain('1.2.0');
    expect(texts).toContain('AA:BB:CC:DD:EE:FF');
    expect(texts).not.toContain('设备未连接，暂无硬件信息');
  });

  it('AC11_hardware_unknown_when_disconnected：分区无硬件字段 → 整卡未知态不白屏', async () => {
    const root = await openDetail();
    const texts = hostTexts(root);
    expect(texts).toContain('设备未连接，暂无硬件信息');
    expect(texts).not.toContain('MoeCat X1');
  });

  it('AC11 只读断言：交互全程本组件对 `device` 分区写入次数为 0（写入唯一入口 = 通信层帧处理）', async () => {
    const root = await openDetail();
    const writeSpy = jest.spyOn(store, 'write');
    await injectHardware(); // 帧写入这一跳发生在 spy 窗口内
    // 与详情屏交互：开/关解绑确认弹层、右上角切换入口与名称行级编辑入口（20261121 起编辑入口
    // 仅名称行一枚图标——唤醒词/角色行改纯展示、编辑归 AI 页签；本组件自有交互全程零分区写入）
    for (const testID of [
      'device-detail-unbind',
      'device-detail-unbind-cancel',
      'device-detail-switch',
      'device-detail-edit-name',
    ]) {
      const node = root.root.find(
        (n: any) => n.props?.testID === testID && typeof n.props?.onPress === 'function',
      );
      act(() => {
        node.props.onPress();
      });
    }
    const deviceWrites = writeSpy.mock.calls.filter((args) => args[0] === 'device');
    expect(deviceWrites).toHaveLength(1); // 恰一次 = 帧注入由通信层写入；交互全程零写入
    writeSpy.mockRestore();
  });
});
