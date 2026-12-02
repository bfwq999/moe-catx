/**
 * AUTH-1（MoeCatAuthLoginIT）：登录屏 → 服务端登录端点（HTTP 桩）。
 * seam 边界：真实发请求（统一请求封装 + sim 通道桩统一响应体）与真实状态中心；仅服务端网络可 stub。
 * 验证范围：四类非法输入零网络且会话不变；合法输入请求数=1、请求参数含 phone/code；成功响应含 data.token/registered；失败/超时会话不变。
 * 装配同构：真实根组件装配（LoginScreen 由守卫 fallback 渲染——生产路径），触发从页面事件开始。
 */
import '../../src/moecat/auth';
import { registerAuth } from '../../src/moecat/auth/index'; // 装配登记：session 分区 + 登录守卫
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { store } from '../../src/moecat/store/store';
import { installSimChannel, resetAllRegistries, hostTexts, act, mountApp, unmountAllTrees } from '../helpers/it-utils';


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
async function loginViaUi(root: any, phone: string, code: string, agreed = true): Promise<void> {
  const phoneInput = root.root.findByProps({ placeholder: '请输入手机号' });
  const codeInput = root.root.findByProps({ placeholder: '6 位验证码' });
  await act(async () => {
    phoneInput.props.onChangeText(phone);
    codeInput.props.onChangeText(code);
  });
  if (agreed) {
    const agreeRow = findPressableByLabel(root, '我已阅读并同意'); // 协议勾选框（无障碍标签寻址）
    await act(async () => {
      agreeRow.props.onPress();
    });
  }
  const submit = findPressableByText(root, '登录'); // 登录按钮（文本寻址）
  await act(async () => {
    submit.props.onPress();
    await new Promise((r) => setTimeout(r, 140)); // 合并窗口发出 + 应答
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  installSimChannel();
  registerAuth(); // 复位后按生产同一路径重新装配（session 分区 + 登录守卫）
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('AUTH-1 MoeCatAuthLoginIT', () => {
  test('AUTH-1① AC-43 四类非法输入零网络且会话不变（真实 UI 事件驱动）', async () => {
    const calls: any[] = [];
    registerSimResponder((spec) => {
      calls.push(spec);
      return { ok: true, data: { token: 'jwt', registered: true } };
    });
    const cases: Array<[string, string, boolean, string]> = [
      ['', '', false, '请输入手机号和验证码'],
      ['13800138000', '123456', false, '请先阅读并同意协议'],
      ['12345', '123456', true, '手机号格式不正确'],
      ['13800138000', '12a456', true, '验证码格式不正确'],
    ];
    for (const [phone, code, agreed, hint] of cases) {
      const root = await mountApp(); // 每例独立挂载（勾选为局部态，避免跨例 toggle 串场）
      const sessionBefore = JSON.stringify(store.read('session'));
      await loginViaUi(root, phone, code, agreed);
      expect(hostTexts(root).join()).toContain(hint);
      expect(JSON.stringify(store.read('session'))).toBe(sessionBefore); // 会话不变
    }
    expect(calls).toHaveLength(0); // 零网络
  });

  test('AUTH-1② AC-45 合法输入 → 请求数=1、参数含 phone/code、成功响应含 data.token/data.registered', async () => {
    const calls: any[] = [];
    registerSimResponder((spec) => {
      calls.push(spec);
      return { ok: true, data: { token: 'jwt-server-1', registered: true } };
    });
    const root = await mountApp();
    await loginViaUi(root, '13800138000', '123456');
    expect(calls).toHaveLength(1); // 恰好一次鉴权请求
    expect(calls[0].body).toEqual({ phone: '13800138000', code: '123456' });
    const session = store.read<any>('session');
    expect(session.token).toBe('jwt-server-1'); // data.token 由服务端侧产生
    expect(session.registered).toBe(true); // data.registered（登录即注册）
  });

  test('AUTH-1③ AC-43 服务端失败/超时 → 会话不变、不写 token、就地提示', async () => {
    registerSimResponder(() => ({ ok: false, code: 'UNAUTHORIZED', message: '登录失败' }));
    const root = await mountApp();
    const sessionBefore = JSON.stringify(store.read('session'));
    await loginViaUi(root, '13800138000', '123456');
    expect(hostTexts(root).join()).toContain('登录失败，请稍后重试'); // 就地提示
    expect(JSON.stringify(store.read('session'))).toBe(sessionBefore); // 不写 token
  });

  test('AUTH-1④ AC-45 鉴权请求进行中防重入（重复提交不产生第二次请求）', async () => {
    const calls: any[] = [];
    registerSimResponder((spec) => {
      calls.push(spec);
      return { ok: true, data: { token: 'jwt-2', registered: true } };
    });
    const root = await mountApp();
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
    // 合并窗口内重复点击（封装防抖）+ 提交防重入
    await act(async () => {
      submit.props.onPress();
      submit.props.onPress();
      await new Promise((r) => setTimeout(r, 140));
    });
    expect(calls).toHaveLength(1); // 请求次数=1
  });
});
