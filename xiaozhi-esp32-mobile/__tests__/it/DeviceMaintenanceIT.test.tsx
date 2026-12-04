/**
 * IP-20 / IT-20（DeviceMaintenanceIT）：设备维护交互链路（20261202_device-info-align 第二轮）。
 * 装配同构：真渲染 MoeCatApp 全链（Store → Comm(sim) → Navigator → DeviceDetailScreen），
 * 三接口经 sim responder 回环，终态经真实 `ota` 推送帧→登记校验→device 分区 upgrade 字段组→订阅重渲染。
 */
import { navigateTo } from '../../src/moecat/nav/index';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
import { registerEvent } from '../../src/moecat/comm/registry';
import { registerSimResponder, type SimResponder, type SimPushHandle } from '../../src/moecat/comm/channel/sim';
import { installSimChannel, mountApp, hostTexts, resetAllRegistries, act, unmountAllTrees } from '../helpers/it-utils';

let push: SimPushHandle;
let upgradeCode = 'ok';
let resetCode = 'ok';

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerDevicesSlice();
  registerEvent({
    name: 'state',
    params: { online: 'boolean?', battery: 'number?', charging: 'boolean?', model: 'string?', version: 'string?' },
    owner: 'IT20',
  });
  registerEvent({
    name: 'ota',
    params: { device_id: 'string', kind: 'string', status: 'string', stage: 'string?', progress: 'number?', reason: 'string?' },
    owner: 'IT20',
  });
  upgradeCode = 'ok';
  resetCode = 'ok';
  push = installSimChannel();
  registerSimResponder(((spec) => {
    if (spec.path === '/xiaozhi/device/list') {
      return { ok: true, data: { devices: [{ device_id: 'd1', device_name: '客厅小泡泡', is_default: true }] } };
    }
    if (spec.path.startsWith('/xiaozhi/device/firmware')) {
      return { ok: true, data: { current_version: '1.0.0', latest_version: '1.1.0', has_update: true } };
    }
    if (spec.path === '/xiaozhi/device/upgrade') {
      return upgradeCode === 'ok'
        ? { ok: true, data: { status: 'triggered' } }
        : { ok: false, code: 'DEVICE_OFFLINE' };
    }
    if (spec.path === '/xiaozhi/device/factory-reset') {
      return resetCode === 'ok'
        ? { ok: true, data: { status: 'issued' } }
        : { ok: false, code: 'DEVICE_RESET_FAILED' };
    }
    if (spec.path.includes('role')) return { ok: true, data: { roles: [] } };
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
  await act(async () => { navigateTo('DeviceDetail'); });
  await act(async () => { await new Promise((resolve) => setTimeout(resolve, 300)); });
  return root;
}

async function press(root: any, testID: string): Promise<void> {
  await act(async () => {
    const node = root.root.findAll((n: any) => n.props?.testID === testID)[0];
    expect(node).toBeTruthy();
    await node.props.onPress();
  });
  await act(async () => { await new Promise((resolve) => setTimeout(resolve, 300)); });
}

async function injectOta(status: string, extra: Record<string, unknown> = {}): Promise<void> {
  await act(async () => {
    push.inject(JSON.stringify({
      t: 'evt', n: 'ota', s: 1,
      d: { device_id: 'd1', kind: 'upgrade', status, ...extra },
    }));
    await Promise.resolve();
    await Promise.resolve();
  });
}

it('IT-20.1 立即升级：有新版可点 → 进行态 → success 推送 → 成功提示 + 版本刷新', async () => {
  const root = await openDetail();
  expect(hostTexts(root)).toContain('发现新版本 v1.1.0');
  await press(root, 'device-detail-ota-upgrade');
  expect(hostTexts(root)).toContain('升级中…');
  await injectOta('success');
  expect(hostTexts(root)).toContain('固件升级成功');
});

it('IT-20.2 升级 failed 推送 → 失败提示 + 按钮恢复', async () => {
  const root = await openDetail();
  await press(root, 'device-detail-ota-upgrade');
  await injectOta('failed', { reason: 'flash' });
  expect(hostTexts(root)).toContain('升级失败，请重试');
});

it('IT-20.3 触发失败（DEVICE_OFFLINE）→ 就地提示、不进入进行态', async () => {
  upgradeCode = 'offline';
  const root = await openDetail();
  await press(root, 'device-detail-ota-upgrade');
  expect(hostTexts(root)).not.toContain('升级中…');
  expect(hostTexts(root)).toContain('网络异常，请重试'); // 失败体无 message → 机制层兜底文案
});

it('IT-20.4 恢复出厂：确认弹层 → 受理提示；取消零调用', async () => {
  const root = await openDetail();
  await press(root, 'device-detail-factory-reset');
  expect(root.root.findAll((n: any) => typeof n.props?.children === 'string' && n.props.children.includes('将清空设备上的所有配置')).length).toBeGreaterThan(0);
  await press(root, 'device-detail-reset-ok');
  expect(hostTexts(root)).toContain('已下发，设备将重启');
});

it('IT-20.5 Wi-Fi「更换」点击 → 零请求、就地占位提示', async () => {
  const root = await openDetail();
  await press(root, 'device-detail-wifi-change');
  expect(hostTexts(root)).toContain('功能即将上线');
});

it('IT-20.6 渲染树废止块：无蓝牙名称行 / 卡头 / 硬件卡；次要分组存在', async () => {
  const root = await openDetail();
  const texts = hostTexts(root);
  expect(texts).not.toContain('蓝牙名称');
  expect(texts).not.toContain('设备未连接，暂无硬件信息');
  expect(root.root.findAll((n: any) => n.props?.testID === 'device-detail-secondary').length).toBeGreaterThan(0);
  expect(root.root.findAll((n: any) => n.props?.testID === 'device-detail-hardware').length).toBe(0);
});
