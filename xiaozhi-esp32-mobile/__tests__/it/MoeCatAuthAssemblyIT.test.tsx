/**
 * 20261103_moecat-auth 修复轮新增装配回归（MoeCatAuthAssemblyIT）。
 * 防回归目标（本缺陷的盲区修复）：生产装配必须装 net 通道——登录守卫界面在 CommProvider 外渲染，
 * 登录请求发生在 Provider 挂载前；此前生产根从未装配 net 通道 → 登录永远打到缺省 sim（零网络）→ 无法登录。
 * 装配同构：真渲染生产根 App（不桩 App、不桩统一请求封装），global fetch 桩只替身网络；
 * beforeEach 重放 App.tsx 模块装配期同一动作（installChannel net + registerAuth）。
 * 断言面：① 登录请求经 net 通道以绝对 URL 打到 /xiaozhi/user/login 且参数正确；
 * ② 会话写入 + 守卫重求值进主界面；③ Provider 挂载后通道不被缺省 sim 覆盖（isChannelInstalled 保留判定）——
 * 登录后请求仍走 net 且自动带 Authorization 头。
 */
import * as fs from 'fs';
import App from '../../App';
import { registerAuth } from '../../src/moecat/auth/index';
import { createChannel } from '../../src/moecat/comm/channel';
import { getComm, installChannel } from '../../src/moecat/comm/comm';
import { getServerBaseUrl } from '../../src/moecat/comm/serverConfig';
import { store } from '../../src/moecat/store/store';
import { resetAllRegistries, hostTexts, act, create, unmountAllTrees } from '../helpers/it-utils';

interface FetchCall {
  url: string;
  method?: string;
  body?: unknown;
  Authorization?: string;
}

let fetchCalls: FetchCall[] = [];
let currentRoot: any = null;

/** 重放生产装配（App.tsx 模块装配期同一动作）：net 通道 + 真实端点取值单点 */
function installNetChannelAsProduction(): void {
  installChannel(createChannel('net', { http: { baseUrl: getServerBaseUrl() } }));
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerAuth(); // 复位后按生产同一路径重新装配（session 分区 + 登录守卫）
  installNetChannelAsProduction(); // 生产装配注入点重放（源级锁定见 AUTH-ASM②）
  fetchCalls = [];
  jest.spyOn(globalThis, 'fetch').mockImplementation(((url: unknown, init: unknown) => {
    const headers = ((init as { headers?: Record<string, string> })?.headers ?? {}) as Record<string, string>;
    fetchCalls.push({
      url: String(url),
      method: (init as { method?: string })?.method,
      body: JSON.parse(String((init as { body?: string })?.body ?? '{}')),
      Authorization: headers.Authorization,
    });
    return Promise.resolve({ json: async () => ({ ok: true, data: { token: 'jwt-assembly', registered: true } }) });
  }) as unknown as typeof fetch);
});

afterEach(() => {
  if (currentRoot) {
    try {
      act(() => {
        currentRoot.unmount();
      });
    } catch {
      // 已卸载——忽略
    }
    currentRoot = null;
  }
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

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

/** 按 accessibilityLabel 找可点节点（勾选框无文本子树） */
function findPressableByLabel(root: any, label: string): any {
  return root.root
    .findAll((n: any) => typeof n.props?.onPress === 'function')
    .find((n: any) => String(n.props?.accessibilityLabel ?? '').includes(label));
}

describe('AUTH-ASM MoeCatAuthAssemblyIT（生产装配回归）', () => {
  test('AUTH-ASM① 登录请求经生产 net 通道直达服务端端点、会话写入、进主界面、Provider 挂载后不被 sim 覆盖', async () => {
    let root: any;
    await act(async () => {
      root = create(<App />);
      await new Promise((r) => setTimeout(r, 40)); // bottom-tabs 过渡定时器（同 mountApp 口径）
    });
    currentRoot = root;
    expect(hostTexts(root).join()).toContain('欢迎回来'); // 未登录守卫拦截 → 登录屏

    // 真实 UI 链路填单提交：onPress → signIn → 统一请求封装 → 生产 net 通道 → fetch 桩
    const phoneInput = root.root.findByProps({ placeholder: '请输入手机号' });
    const codeInput = root.root.findByProps({ placeholder: '6 位验证码' });
    await act(async () => {
      phoneInput.props.onChangeText('13800138000');
      codeInput.props.onChangeText('123456');
    });
    await act(async () => {
      findPressableByLabel(root, '我已阅读并同意').props.onPress();
    });
    await act(async () => {
      findPressableByText(root, '登录').props.onPress();
      await new Promise((r) => setTimeout(r, 140)); // 合并窗口发出 + 应答
    });

    // ① 登录请求经 net 通道以绝对 URL 打到服务端端点（sim 通道不产生 fetch 调用）
    expect(fetchCalls.length).toBeGreaterThanOrEqual(1);
    const loginCall = fetchCalls[0];
    expect(loginCall.url).toContain('/xiaozhi/user/login');
    expect(loginCall.url).toMatch(/^https?:\/\//); // 绝对地址 = net 通道（相对路径空 baseUrl 是缺陷形态）
    expect(loginCall.method).toBe('POST');
    expect(loginCall.body).toEqual({ phone: '13800138000', code: '123456' });
    expect(loginCall.Authorization).toBeUndefined(); // 登录请求不带凭据

    // ② 会话写入 + 守卫重求值进主界面
    expect(store.read<any>('session').token).toBe('jwt-assembly');
    expect(hostTexts(root).join()).toContain('轻触我，和我互动吧');
    // 2026-11-08 用户裁定：主界面挂载会主动拉取设备台账（120ms 合并窗口后发出）——
    // 先等其带 token 经 net 通道发出并结算，再取 ③ 的计数基线
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 300));
    });

    // ③ Provider 挂载后通道不被缺省 sim 覆盖（channel prop 透传）——登录后请求仍走 net 且带头
    const before = fetchCalls.length;
    await act(async () => {
      await getComm().request({ method: 'GET', path: '/xiaozhi/user/profile' });
    });
    expect(fetchCalls.length).toBe(before + 1); // 走 net 通道（若被 sim 覆盖则不会新增 fetch 调用）
    expect(fetchCalls[fetchCalls.length - 1].url).toContain('/xiaozhi/user/profile');
    expect(fetchCalls[fetchCalls.length - 1].Authorization).toBe('Bearer jwt-assembly');
  });

  test('AUTH-ASM② 装配注入点源级锁定：App.tsx 模块装配期装 net 通道、Provider 挂载保留不覆盖（缺任一处即本缺陷复发）', () => {
    const appSource = fs.readFileSync('App.tsx', 'utf8');
    expect(appSource).toContain("createChannel('net'"); // 生产装配 net 通道（INV-8 注入点）
    expect(appSource).toContain('installChannel('); // 模块装配期安装（先于 Provider 挂载可用）
    expect(appSource).toContain('getServerBaseUrl()'); // 端点经装配取值单点注入
    const providerSource = fs.readFileSync('src/moecat/comm/MoeCatCommProvider.tsx', 'utf8');
    expect(providerSource).toContain('isChannelInstalled()'); // 已装配通道不被 sim 覆盖
    // AC-36 机制不变式：nav 层仍零通道字面量（通道注入只发生在 App 装配层与 comm 机制层）
    const navSource = fs.readFileSync('src/moecat/nav/MoeCatApp.tsx', 'utf8');
    expect(navSource).not.toContain('createChannel');
  });
});
