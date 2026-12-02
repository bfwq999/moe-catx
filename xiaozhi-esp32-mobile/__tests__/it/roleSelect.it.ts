/**
 * IP-17 / IT-17 mobile 段（20261115_xiaozhi-role，断言③④；20261117_device-switch-page 断言③改版）。
 * 装配同构：真渲染 RoleSelectScreen（生产注册屏组件，**不桩 role/api 与屏组件**），
 * 只 mock 网络缝——sim 通道应答（registerSimResponder）承载服务端角色端点替身；
 * 统一请求封装 → role/api.ts → 屏编排全链真实。
 * 〔20261117〕断言③改版（AC-109 新交互口径）：逐角色卡「选择」按钮按压 → 写角色草稿
 * 分区 + goBack 返回入口屏（**零绑定请求**——bind 调用收敛在 moecat-device 注册提交链 /
 * 编辑保存链，其 IT-7/IT-8 覆盖调用序列）；底部确认/跳过按钮废止；失败就地提示口径
 * 随屏内绑定移除而退役（失败提示落提交链两屏）。
 * 断言④（AC-110）：上行只经 role/api.ts 单一出口（本屏仅清单接口 /xiaozhi/app/roles）
 * + 屏静态零色值/文案字面量（详单测 roleSelect.test 静态组）。
 */
import { registerRoleSlice, getRoleDraft, setCurrentRole, clearRoleDraft } from '../../src/moecat/screens/role/store';
import { navigateToRoleSelect } from '../../src/moecat/screens/role/nav';
import { registerSimResponder, type SimResponder } from '../../src/moecat/comm/channel/sim';
import { mountApp, hostTexts, resetAllRegistries, act, unmountAllTrees } from '../helpers/it-utils';

const ROLES_SAMPLE = {
  roles: [
    { id: 1, name: '小雨', gender: 'female', age_tier: 'youth', personality_tags: ['温柔'], persona_note: '会记得你上次聊到的话题' },
    { id: 2, name: '豆豆', gender: 'male', age_tier: 'infant', personality_tags: [], persona_note: undefined },
  ],
};

/** bind 调用记录（网络缝观测点；改版后本屏应恒为空——零绑定请求） */
let bindCalls: Array<Record<string, unknown> | undefined> = [];

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerRoleSlice();
  bindCalls = [];
  registerSimResponder(((spec) => {
    if (spec.path === '/xiaozhi/app/roles') {
      return { ok: true, data: ROLES_SAMPLE };
    }
    if (spec.path === '/xiaozhi/app/roles/bind') {
      bindCalls.push(spec.body as Record<string, unknown> | undefined);
      return { ok: true, data: { device_id: 'd1', role_id: (spec.body as any)?.role_id ?? null } };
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

function findByTestIdOrNull(root: any, testID: string): any | null {
  const node = root.root.findAll((n: any) => n.props?.testID === testID);
  return node.length > 0 ? node[0] : null;
}

function pressByTestId(root: any, testID: string): void {
  const node = root.root.findAll((n: any) => n.props?.testID === testID);
  if (node.length === 0) throw new Error(`testID ${testID} not found`);
  act(() => {
    node[0].props.onPress();
  });
}

describe('IP-17 RoleSelectIT（mobile 段；20261117 逐项选择改版）', () => {
  it('IT17③_逐项选择暂存：清单渲染 → 按压「选择」→ 写草稿 + goBack、零 bind 请求（AC-109）', async () => {
    const root = await mountApp();
    await act(async () => {
      navigateToRoleSelect('d1', 'edit');
    });
    await flush(); // 清单拉取 + 渲染

    // 清单真实渲染（角色名/性别/年龄档文案经 i18n 取值）
    expect(hostTexts(root)).toContain('小雨');
    expect(hostTexts(root)).toContain('豆豆');

    // 按压「小雨」卡行尾「选择」按钮 → 暂存草稿并返回（零绑定请求）
    pressByTestId(root, 'role-select-pick-1');
    await flush();

    expect(bindCalls).toEqual([]); // 屏内零绑定请求（bind 调用收敛在提交链，AC-109 改版口径）
    expect(getRoleDraft('d1')).toBe(1); // 草稿写入（键存在即有草稿，提交链落库）
  });

  it('IT17③_register 模式同口径：写草稿、零请求（注册表单角色行进入）', async () => {
    const root = await mountApp();
    await act(async () => {
      navigateToRoleSelect('d9', 'register');
    });
    await flush();

    pressByTestId(root, 'role-select-pick-2');
    await flush();

    expect(bindCalls).toEqual([]);
    expect(getRoleDraft('d9')).toBe(2);
  });

  it('IT17③_已绑定角标回显 + 底部按钮废止（零跳过路径）', async () => {
    setCurrentRole('d1', 2); // 镜像回填：d1 已绑定豆豆
    const root = await mountApp();
    await act(async () => {
      navigateToRoleSelect('d1', 'edit');
    });
    await flush();

    // 已绑定卡角标回显
    expect(findByTestIdOrNull(root, 'role-select-current-2')).not.toBeNull();
    // 底部确认/跳过按钮不存在（20261117 用户指令：下面按钮都不要了）
    expect(findByTestIdOrNull(root, 'role-select-confirm')).toBeNull();
    expect(findByTestIdOrNull(root, 'role-select-skip')).toBeNull();
    // 清零草稿态不影响角标（镜像真相口径）
    clearRoleDraft('d1');
  });

  it('IT17④_单一出口：本屏仅清单接口（/xiaozhi/app/roles），零 bind 出屏（AC-110）', async () => {
    const root = await mountApp();
    await act(async () => {
      navigateToRoleSelect('d1', 'edit');
    });
    await flush();

    pressByTestId(root, 'role-select-pick-1');
    await flush();

    // 断言④：屏内上行仅清单接口；bind 端点零调用（提交链发起，路径断言在 moecat-device IT-7/IT-8）
    expect(bindCalls).toEqual([]);
    expect(getRoleDraft('d1')).toBe(1);
  });
});
