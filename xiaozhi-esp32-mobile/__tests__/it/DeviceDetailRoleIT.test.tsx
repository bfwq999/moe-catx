/**
 * 回归测试（20261117 绑定后显示「未设置」修复）：设备详情页「角色」入口行的真相源
 * 从 persist:'none' 的本地镜像改为服务端 device/list 的 role_id（DeviceRecord.roleId），
 * 并把进入屏刷新由挂载期一次性 useEffect 改为 useFocusEffect（子屏返回时重拉）。
 *
 * 装配同构：真渲染 MoeCatApp 全链 + 真实 navigateTo/goBack + sim 通道按服务端语义应答
 * /xiaozhi/device/list（带 role_id）与 /xiaozhi/app/roles（id→name），不桩中间层。
 *
 * 断言：① 冷启动进入详情即显示已绑定角色名（镜像为空也照样显示 —— 证明读服务端真相）；
 *      ② 从角色选择屏 goBack 返回时聚焦重拉 → 显示新绑定的角色名（证明 useFocusEffect 生效）。
 */
import { navigateTo, goBack } from '../../src/moecat/nav/index';
import { registerDevicesSlice } from '../../src/moecat/device/store';
import { registerRoleSlice } from '../../src/moecat/screens/role/store';
import { registerSimResponder, type SimResponder } from '../../src/moecat/comm/channel/sim';
import { mountApp, hostTexts, resetAllRegistries, act, unmountAllTrees } from '../helpers/it-utils';

const ROLES = {
  roles: [
    { id: 1, name: '小雨', gender: 'female', age_tier: 'youth', personality_tags: [], persona_note: '' },
    { id: 2, name: '豆豆', gender: 'male', age_tier: 'infant', personality_tags: [], persona_note: '' },
  ],
};

/** 可变服务端台账 role_id：模拟绑定前后 device/list 的返回值变化 */
let serverRoleId: number | null;
let listCalls: number;

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerDevicesSlice();
  registerRoleSlice();
  serverRoleId = null;
  listCalls = 0;
  registerSimResponder(((spec) => {
    if (spec.path === '/xiaozhi/device/list') {
      listCalls += 1;
      return {
        ok: true,
        data: {
          devices: [
            {
              device_id: 'd1',
              device_name: 'qemu',
              is_default: true,
              status: 'online',
              ...(serverRoleId !== null ? { role_id: serverRoleId } : {}),
            },
          ],
        },
      };
    }
    if (spec.path === '/xiaozhi/app/roles') {
      return { ok: true, data: ROLES };
    }
    if (spec.path === '/xiaozhi/app/roles/bind') {
      serverRoleId = (spec.body as any)?.role_id ?? null;
      return { ok: true, data: { device_id: 'd1', role_id: serverRoleId } };
    }
    return { ok: true, data: {} };
  }) as SimResponder);
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

async function flush(ms = 300): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, ms));
  });
}

/** 角色行取值（全链挂装配同构口径）：testID 节点在 MoeCatApp 全链下的实例 children 为
 *  循环引用实例对象，直读不可行——改用 hostTexts 全树文本聚合断言（role 行是详情屏唯一
 *  呈现「角色名/已设置/未设置」语义文本的位置，同 DeviceDetailRoleIT 原口径意图）。 */
function roleValue(root: any): string {
  const texts = hostTexts(root);
  if (texts.includes('未设置')) return '未设置';
  if (texts.includes('已设置')) return '已设置';
  const boundRoleNames = ['小雨', '豆豆'];
  for (const name of boundRoleNames) {
    if (texts.includes(name)) return name;
  }
  return '';
}

describe('DeviceDetailRoleIT（20261117 绑定后显示修复）', () => {
  it('冷启动已绑定：device/list 带 role_id → 详情显示角色名（不依赖本地镜像）', async () => {
    serverRoleId = 2; // 服务端已绑定豆豆
    const root = await mountApp();
    await act(async () => {
      navigateTo('DeviceDetail');
    });
    await flush();

    expect(roleValue(root)).toBe('豆豆');
    expect(hostTexts(root)).not.toContain('未设置');
  });

  it('未绑定：详情显示未设置态', async () => {
    const root = await mountApp();
    await act(async () => {
      navigateTo('DeviceDetail');
    });
    await flush();

    expect(roleValue(root)).toBe('未设置');
  });

  it('子屏返回详情：聚焦重拉 device/list → 详情显示服务端真相角色名', async () => {
    // 〔20261121_ai-settings-relocate 改写〕原「详情→RoleSelect 暂存→pick 即返回」段随详情屏
    // 角色编辑入口废止（编辑入口统一迁 AI 页签，CHK-9）删除——RoleSelect tab 归属同步迁 ai 栈；
    // 本用例保留有效关注点：子屏返回详情触发聚焦重拉、服务端真相角色名回显（非编辑页本身）
    const root = await mountApp();
    await act(async () => {
      navigateTo('DeviceDetail');
    });
    await flush();
    expect(roleValue(root)).toBe('未设置');

    serverRoleId = 2;
    const beforeReturn = listCalls;
    await act(async () => {
      navigateTo('DeviceSwitch');
    });
    await flush(100);
    await act(async () => {
      goBack(); // 子屏返回 → 详情重新聚焦
    });
    await flush(900);
    expect(listCalls).toBeGreaterThan(beforeReturn); // 返回触发了聚焦重拉
    expect(roleValue(root)).toBe('豆豆'); // 服务端真相经 device/list role_id 到达
  });
});
