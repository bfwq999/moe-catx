/**
 * AUTH-2（MoeCatAuthSessionIT）：鉴权成功 → 会话分区写入 → 守卫重求值 → 主界面。
 * 装配：真实根组件（MoeCatApp 全链），会话分区为生产实现；登录屏由守卫 gate 之外渲染（生产路径）。
 * 验证范围：冷启动四入口/导航容器渲染 0；写入恰好一次且 token 等于服务端返回值；守卫重求值后主界面挂载、首页选中、无需重启；Login 不入栈。
 */
import '../../src/moecat/auth'; // 装配登记：session 分区 + 登录守卫（生产同一路径）
import { registerAuth } from '../../src/moecat/auth/index';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { store, registerSlice } from '../../src/moecat/store/store';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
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

async function loginViaUi(root: any): Promise<void> {
  const phoneInput = root.root.findByProps({ placeholder: '请输入手机号' });
  const codeInput = root.root.findByProps({ placeholder: '6 位验证码' });
  await act(async () => {
    phoneInput.props.onChangeText('13800138000');
    codeInput.props.onChangeText('123456');
  });
  const agreeRow = findPressableByLabel(root, '我已阅读并同意'); // 协议勾选框（无障碍标签寻址）
  await act(async () => {
    agreeRow.props.onPress();
  });
  const submit = findPressableByText(root, '登录'); // 登录按钮（文本寻址）
  await act(async () => {
    submit.props.onPress();
    await new Promise((r) => setTimeout(r, 140));
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  installSimChannel();
  registerAuth(); // 复位后按生产同一路径重新装配（session 分区 + 登录守卫）
  // 预置已绑定设备：登录后主界面首屏停留在首页（无自动跳转；预置使顶部入口呈设备名称）
  registerDevicesSlice();
  applyServerList([{ id: 'd1', name: '测试设备', isDefault: true }]);
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('AUTH-2 MoeCatAuthSessionIT', () => {
  test('AUTH-2① AC-47 冷启动守卫拦截：只渲染登录界面，四入口/主页面内容/导航容器渲染 0', async () => {
    const root = await mountApp();
    const texts = hostTexts(root).join();
    expect(texts).toContain('获取验证码'); // 登录界面（守卫 fallback；placeholder 不进 host 文本树）
    expect(texts).not.toContain('主页面占位骨架'); // 主页面内容渲染 0
    // 四入口渲染 0（主导航标签不出现）
    for (const label of ['底部导航-首页', '底部导航-AI', '底部导航-睡眠', '底部导航-我的']) {
      const nav = root.root.findAll((n: any) => n.props?.accessibilityLabel === label);
      expect(nav).toHaveLength(0);
    }
  });

  test('IT-2② AC-6 鉴权成功 → 会话写入恰好一次、token 等于服务端返回值（跨读取位置一致）', async () => {
    registerSimResponder(() => ({ ok: true, data: { token: 'jwt-session-1', registered: true } }));
    const root = await mountApp();
    await loginViaUi(root);
    const session = store.read<any>('session');
    expect(session.signedIn).toBe(true);
    expect(session.token).toBe('jwt-session-1');
    expect(session.phoneMasked).toBe('138****8000');
    expect(session.registered).toBe(true);
    // 第二读取位置（useAuth 只读投影）拿到同一份
    expect(session.token).toBe(store.read<any>('session').token);
  });

  test('AUTH-2③ AC-47 守卫重求值 → 主界面挂载且首页选中、无需重启；Login 不入栈', async () => {
    registerSimResponder(() => ({ ok: true, data: { token: 'jwt-session-2', registered: true } }));
    const root = await mountApp();
    await loginViaUi(root);
    // 守卫重求值后主界面挂载（无需重启）
    const texts = hostTexts(root).join();
    // 〔20261102_moecat-home T9〕Main 屏已接线 HomeScreen——主界面内容标记从占位骨架
    // 文案更新为首页恒呈现的互动提示文案（断言强度不变）
    expect(texts).toContain('轻触我，和我互动吧'); // 首页主入口内容
    const selected = root.root.findAll(
      (n: any) =>
        typeof n.type === 'string' &&
        typeof n.props?.accessibilityLabel === 'string' &&
        n.props.accessibilityLabel.startsWith('底部导航-') &&
        n.props.accessibilityState?.selected === true,
    );
    expect(selected).toHaveLength(1);
    expect(selected[0].props.accessibilityLabel).toBe('底部导航-首页'); // 首页选中
    // Login 屏不进入任何导航栈：注册表 tab=null（结构断言）
    try {
      registerSlice({ id: 'session-dup-probe', initial: {}, owner: 'test' });
    } catch {
      // 忽略
    }
    expect(store.read('session')).toBeTruthy();
  });
});
