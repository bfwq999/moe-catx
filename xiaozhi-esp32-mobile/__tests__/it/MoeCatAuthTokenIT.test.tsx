/**
 * AUTH-3（MoeCatAuthTokenIT）：会话 token → 每个 request 注入凭据 → 退出清除。
 * seam 边界：网络桩可 stub；**取 token 与注入逻辑必须真实执行（不 mock 注入点）**——统一请求封装真实跑。
 * 装配同构：真渲染生产装配链（根组件 + 守卫 + Provider + 导航容器），net 通道 + fetch 桩只替身网络；
 * 登录成功后主界面首次挂载会由 Provider 按缺省 sim 重装通道，故在 effects flush 后把同一 net 通道装回
 * （等价于生产按 INV-8 装配注入 net），消除跨套件时序竞态；取 token 与注入头始终走生产实现。
 */
import { registerAuth, signOut } from '../../src/moecat/auth/index';
import { getComm, installChannel } from '../../src/moecat/comm/comm';
import { createChannel } from '../../src/moecat/comm/channel';
import type { CommChannel } from '../../src/moecat/comm/types';
import { store, registerSlice } from '../../src/moecat/store/store';
import { resetAllRegistries, hostTexts, act, mountApp, unmountAllTrees } from '../helpers/it-utils';

interface FetchCall {
  url: string;
  Authorization?: string;
}

/** net 通道 + fetch 桩：只替身网络，取 token 与注入头仍走生产实现 */
function makeNetChannel(responses: Array<unknown>): { channel: CommChannel; calls: FetchCall[] } {
  const calls: FetchCall[] = [];
  let seq = 0;
  jest.spyOn(globalThis, 'fetch').mockImplementation((_url: any, init: any) => {
    const headers = (init?.headers ?? {}) as Record<string, string>;
    calls.push({ url: String(_url), Authorization: headers.Authorization });
    const body = responses[Math.min(seq, responses.length - 1)];
    seq += 1;
    return Promise.resolve({ json: async () => body } as unknown as Response);
  });
  const channel = createChannel('net', { http: { baseUrl: 'https://srv.test' } });
  installChannel(channel);
  return { channel, calls };
}

/** 登录后等守卫重求值与 Provider effect 落地，再把 net 桩通道装回（T-10 竞态稳定化） */
async function reinstallNetChannel(channel: CommChannel): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 0));
  });
  installChannel(channel);
}

/** 按子树文本找可点节点（真实用户视角寻址） */
function findPressableByText(root: any, text: string): any {
  return root.root
    .findAll((n: any) => typeof n.props?.onPress === 'function')
    .find((n: any) =>
      n
        .findAll((m: any) => typeof m.props?.children === 'string')
        .some((m: any) => String(m.props.children).includes(text)),
    );
}

/** 按 accessibilityLabel 找可点节点（勾选框无文本子树，经无障碍标签寻址——20261103_moecat-auth 修复轮 UI 对齐原型后） */
function findPressableByLabel(root: any, label: string): any {
  return root.root
    .findAll((n: any) => typeof n.props?.onPress === 'function')
    .find((n: any) => String(n.props?.accessibilityLabel ?? '').includes(label));
}

/** 从登录屏真实事件发起登录（onPress → signIn → 统一请求封装） */
async function loginViaUi(root: any): Promise<void> {
  const phoneInput = root.root.findByProps({ placeholder: '请输入手机号' });
  const codeInput = root.root.findByProps({ placeholder: '6 位验证码' });
  await act(async () => {
    phoneInput.props.onChangeText('13800138000');
    codeInput.props.onChangeText('123456');
  });
  const agreeRow = findPressableByLabel(root, '我已阅读并同意');
  await act(async () => {
    agreeRow.props.onPress();
  });
  const submit = findPressableByText(root, '登录');
  await act(async () => {
    submit.props.onPress();
    await new Promise((r) => setTimeout(r, 140));
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  try {
    registerSlice({ id: 'device', initial: {}, owner: 'moecat-comm-装配' });
  } catch {
    // 已注册——容忍
  }
  registerAuth(); // 复位后按生产同一路径重新装配（session 分区 + 登录守卫）
});

afterEach(() => {
  unmountAllTrees();
  jest.restoreAllMocks();
});

describe('AUTH-3 MoeCatAuthTokenIT', () => {
  test('AUTH-3① AC-46 未登录 → request 不带 Authorization 头（token=null 不注入）', async () => {
    const { calls } = makeNetChannel([{ ok: true, data: { token: 'jwt-pre', registered: true } }]);
    await act(async () => {
      await getComm().request({ method: 'POST', path: '/xiaozhi/user/login', body: { phone: '13800138000', code: '123456' } });
    });
    expect(calls).toHaveLength(1);
    expect(calls[0].Authorization).toBeUndefined(); // 未登录不带头
    expect(store.read<any>('session').token).toBeNull(); // 直接请求不写会话，未登录态不变
  });

  test('AUTH-3② AC-46 登录后多个不同路径请求逐条带头且值=会话 token（注入点真实执行）', async () => {
    const { channel, calls } = makeNetChannel([
      { ok: true, data: { token: 'jwt-chain', registered: true } },
      { ok: true },
      { ok: true },
      { ok: true },
    ]);
    const root = await mountApp();
    await loginViaUi(root); // 真实 UI 链路：signIn → 统一请求封装 → 会话写入
    await reinstallNetChannel(channel);
    const sessionToken = store.read<any>('session').token;
    expect(sessionToken).toBe('jwt-chain');
    // 登录后多个不同路径请求（真实统一请求封装 + 真实注入点，不 mock 注入）。
    // 注意：登录成功后守卫放行、HomeScreen 挂载，会**自动**拉取设备清单（listDevices，带 token），
    // 该请求亦走真实注入点，故 calls 在显式 3 条之外还含这条自动请求——断言聚焦「逐条带 token + 显式路径均真实发起」。
    await act(async () => {
      await getComm().request({ method: 'GET', path: '/xiaozhi/device/list' });
      await getComm().request({ method: 'GET', path: '/xiaozhi/user/profile' });
      await getComm().request({ method: 'POST', path: '/xiaozhi/device/bind', body: { a: 1 } });
    });
    const after = calls.slice(1); // 第一条是 login
    for (const call of after) {
      expect(call.Authorization).toBe(`Bearer ${sessionToken}`); // 每条带头且值=会话 token（含首页自动拉取的 listDevices）
    }
    // 显式发起的 3 个不同路径请求均真实存在（注入点真实执行）
    const urls = after.map((c) => c.url);
    expect(urls).toContain('https://srv.test/xiaozhi/device/list');
    expect(urls).toContain('https://srv.test/xiaozhi/user/profile');
    expect(urls).toContain('https://srv.test/xiaozhi/device/bind');
  });

  test('AUTH-3③ AC-46 signOut 后 request 不带头、守卫拦截回登录界面', async () => {
    const { channel, calls } = makeNetChannel([
      { ok: true, data: { token: 'jwt-out', registered: true } },
      { ok: true },
    ]);
    const root = await mountApp();
    await loginViaUi(root);
    await reinstallNetChannel(channel);
    // 〔20261102_moecat-home T9〕Main 屏已接线 HomeScreen——主界面内容标记从占位骨架
    // 文案更新为首页恒呈现的互动提示文案（断言强度不变）
    expect(hostTexts(root).join()).toContain('轻触我，和我互动吧'); // 已进主界面
    // 2026-11-08 用户裁定：主界面挂载会主动拉取设备台账（120ms 合并窗口后发出）——先等其
    // 带 token 正常发出并结算，避免它落在登出之后（无凭据）干扰「登出后请求无头」的计数断言
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 300));
    });
    await act(async () => {
      signOut(); // 退出登录（动作契约；入口屏归 moecat-me）
    });
    expect(store.read<any>('session').token).toBeNull();
    expect(hostTexts(root).join()).toContain('获取验证码'); // 守卫拦截回登录界面
    // 其后的 request 不再携带凭据：先确认确实新发出一条请求，再断言该条无头（防弱断言）
    const beforeCount = calls.length;
    await act(async () => {
      await getComm().request({ method: 'GET', path: '/xiaozhi/user/profile' });
    });
    expect(calls).toHaveLength(beforeCount + 1);
    expect(calls[calls.length - 1].Authorization).toBeUndefined();
  });
});
