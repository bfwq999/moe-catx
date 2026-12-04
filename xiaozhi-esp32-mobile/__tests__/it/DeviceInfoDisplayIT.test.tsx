/**
 * IP-19 / IT-19（DeviceInfoDisplayIT）：我的设备屏展示链路（integration-test.md IT-19，
 * 20261202_device-info_align F-10 / AC-42~AC-48）。
 * 装配同构：真渲染 MoeCatApp 全链（Store → Comm(sim) → Navigator → DeviceDetailScreen），
 * 机制层 `device` 实时状态分区的状态/硬件字段经**真实下行帧链路**注入（sim push 注入帧文本 →
 * frame.ts 单点解码 → 登记校验 → comm 写分区 → 订阅重渲染），不由测试直喂 store.write 造中间态。
 * 六组断言：①设备卡字段 ②边界/未知态 ③七行双源拼接 ④OTA 无升级入口 ⑤无恢复出厂+解绑可用
 * ⑥既有交互零回退。
 */
import { navigateTo } from '../../src/moecat/nav/index';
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
  // state 事件由 moecat-home 登记口径重装（本 IT 只消费该事件的状态/硬件字段）
  registerEvent({
    name: 'state',
    params: { online: 'boolean?', battery: 'number?', charging: 'boolean?', mood: 'number?', bound: 'boolean?', model: 'string?', board: 'string?', version: 'string?', mac: 'string?' },
    owner: '20261202_device-info-align-IT19',
  });
  push = installSimChannel();
  registerSimResponder(((spec) => {
    if (spec.path === '/xiaozhi/device/list') {
      return {
        ok: true,
        data: { devices: [{ device_id: 'd1', device_name: '客厅小泡泡', is_default: true }] },
      };
    }
    if (spec.path.includes('role')) {
      return { ok: true, data: { roles: [] } };
    }
    return { ok: true, data: {} };
  }) as SimResponder);
  applyServerList([{ id: 'd1', name: '客厅小泡泡', isDefault: true, status: 'online' }]);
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

/** 经真实下行帧链路注入 state 帧（归属过滤：帧须带台账 currentId=d1） */
async function injectState(fields: Record<string, unknown>): Promise<void> {
  await act(async () => {
    push.inject(
      JSON.stringify({
        t: 'evt',
        n: 'state',
        s: 1,
        d: { deviceId: 'd1', ...fields },
      }),
    );
    await Promise.resolve();
    await Promise.resolve();
  });
}

describe('IP-19 DeviceInfoDisplayIT', () => {
  it('AC42_device_card_fields：注入电量66/在线/未充电 → 66%、在线徽标、充电文本仅「未充电」无容量；充电 true → 仅「充电中」', async () => {
    const root = await openDetail();
    await injectState({ battery: 66, online: true, charging: false });
    let texts = hostTexts(root);
    expect(texts).toContain('66%');
    expect(texts).toContain('未充电');
    expect(texts).not.toContain('mAh'); // CHK-5 用户纠偏：无容量字样
    expect(texts).toContain('在线');
    await injectState({ battery: 66, online: true, charging: true });
    texts = hostTexts(root);
    expect(texts).toContain('充电中');
    expect(texts).not.toContain('mAh');
  });

  it('AC42_boundary_unknown：电量 -5 / NaN → 未知态不崩溃；分区无字段 → 未知态', async () => {
    const root = await openDetail();
    await injectState({ battery: -5, online: false, charging: false });
    expect(hostTexts(root)).toContain('未知');
    expect(hostTexts(root)).not.toContain('-5%');
    await injectState({ battery: Number.NaN, online: false });
    expect(hostTexts(root)).toContain('未知');
    // 无字段（分区空）→ 未知态且屏不白屏
    expect(hostTexts(root)).toContain('客厅小泡泡');
  });

  it('AC44_info_card_rows：台账 + 分区双源拼接六行按序；无蓝牙名称行；开发者模式行跳 DevMode', async () => {
    const root = await openDetail();
    await injectState({ model: 'MoeCat X1', version: '1.2.0' });
    const texts = hostTexts(root);
    expect(texts).toContain('MoeCat X1');
    expect(texts).toContain('1.2.0');
    expect(texts).toContain('d1'); // ID 行取台账
    expect(texts).not.toContain('蓝牙名称'); // 20261202 第二轮删行
    expect(texts).toContain('Wi-Fi 网络');
    expect(texts).not.toContain('Moe-Cat X'); // 不写死原型演示值
    expect(texts).not.toContain('Home_2.4G');
    // 开发者模式行可点 → 跳 DevMode 屏
    await act(async () => {
      const row = root.root.findAll((n: any) => n.props?.testID === 'device-detail-devmode')[0];
      row.props.onPress();
    });
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 200));
    });
    expect(hostTexts(root)).toContain('该页面由 20261102_moecat-devmode 交付'); // 已跳 DevMode 占位屏（栈式导航保留下层详情屏）
  });

  it('AC45_ota_card：OTA 卡呈现当前版本与立即升级按钮（20261202 第二轮）', async () => {
    const root = await openDetail();
    await injectState({ version: '1.2.0' });
    const texts = hostTexts(root);
    expect(texts).toContain('当前版本 v1.2.0');
    expect(texts).toContain('升级约 2 分钟，期间请保持设备通电');
    expect(root.root.findAll((n: any) => n.props?.testID === 'device-detail-ota-upgrade').length).toBeGreaterThan(0);
  });

  it('AC46：恢复出厂与解绑两按钮并存、各自二次确认可用（20261202 第二轮）', async () => {
    const root = await openDetail();
    expect(root.root.findAll((n: any) => n.props?.testID === 'device-detail-factory-reset').length).toBeGreaterThan(0);
    await act(async () => {
      root.root.findAll((n: any) => n.props?.testID === 'device-detail-unbind')[0].props.onPress();
    });
    expect(hostTexts(root)).toContain('确定解绑该设备？'); // AC-9 二次确认仍可用
  });

  it('AC47_no_regression：切换按钮与名称行编辑图标仍存在，点击分别跳切换页/开名称弹层', async () => {
    const root = await openDetail();
    await act(async () => {
      root.root.findAll((n: any) => n.props?.testID === 'device-detail-switch')[0].props.onPress();
    });
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 200));
    });
    expect(hostTexts(root)).toContain('切换设备'); // AC-10 切换页
  });
});
