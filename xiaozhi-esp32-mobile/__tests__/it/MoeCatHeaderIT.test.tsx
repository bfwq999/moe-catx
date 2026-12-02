/**
 * IP-13 / IT-13（MoeCatHeaderIT）：注册声明 → 统一外壳 → 屏内容 → 返回
 *（owner 20261110_moecat-header，integration-test.md IP-13 七组断言）。
 * 真实依赖：真实 @react-navigation 装配（NavigationContainer + 4 Stack）、真实 registry.ts、
 * 真实 ScreenShell、真实 i18n/locales、react-test-renderer。
 * 装配同构：真渲染 MoeCatApp 全链（Store → Gate（零守卫）→ Comm → NavigationContainer →
 * Stack → ScreenShell → 屏组件），不桩掉 NavigationContainer、不把 ScreenShell 换成替身、
 * 不由测试直接把 titleKey 喂给头部 Text。
 */
import { MOECAT_SCREENS } from '../../src/moecat/nav/registry';
import type { MoeCatScreenDef } from '../../src/moecat/nav/registry';
import { navigateTo } from '../../src/moecat/nav';
import { setLanguage, getLanguage } from '../../src/moecat/i18n/index';
import { mountApp, hostTexts, resetAllRegistries, act, unmountAllTrees } from '../helpers/it-utils';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { registerDevicesSlice, applyServerList } from '../../src/moecat/device/store';
import { scanShellScreenSelfDrawn } from '../helpers/nav-shell-scan';

/** 套外壳屏（22 屏 = Offline + 21 个 tab !== null 子页；20261117_sleep-converge-real 删 SleepTheme 行前为 23）与不套外壳屏（5 屏）按注册声明分组 */
const SHELL_SCREENS = MOECAT_SCREENS.filter((s) => s.header !== 'none');
const NONE_SCREENS = MOECAT_SCREENS.filter((s) => s.header === 'none');

/** 注入测试注册行（AC-53 负例/正例；afterEach 清理） */
const INJECTED: MoeCatScreenDef[] = [];
function injectRow(def: MoeCatScreenDef): void {
  INJECTED.push(def);
  (MOECAT_SCREENS as unknown as MoeCatScreenDef[]).push(def);
}

let warnSpy: jest.SpyInstance;

beforeEach(() => {
  warnSpy = jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  INJECTED.length = 0;
  registerDevicesSlice();
  applyServerList([{ id: 'd1', name: '测试设备', isDefault: true, status: 'online' }]);
  registerSimResponder((spec) => {
    if (String(spec.path).startsWith('/xiaozhi/xiaozhi/')) {
      return { ok: true, data: String(spec.path).includes('/list') ? [] : {} };
    }
    return { ok: true };
  });
});

afterEach(() => {
  unmountAllTrees();
  // 移除注入行（注册表还原）
  for (const def of INJECTED) {
    const idx = (MOECAT_SCREENS as unknown as MoeCatScreenDef[]).indexOf(def);
    if (idx >= 0) (MOECAT_SCREENS as unknown as MoeCatScreenDef[]).splice(idx, 1);
  }
  INJECTED.length = 0;
  warnSpy.mockRestore();
  (console.error as jest.Mock).mockRestore();
});

// 计数走 toJSON 宿主真树：root.root 实例树会对组件边界的宿主节点双计（findAll 口径伪影），
// 「恰好一个头部」必须按真实渲染树数
function countByTestId(node: any, testId: string): number {
  let n = node.props?.testID === testId ? 1 : 0;
  for (const c of node.children ?? []) n += countByTestId(c, testId);
  return n;
}
function shellHeaderCount(root: any): number {
  return countByTestId(root.toJSON() as any, 'nav-shell-header');
}
function shellWrapperCount(root: any): number {
  return countByTestId(root.toJSON() as any, 'nav-shell');
}
function shellBackNode(root: any): any {
  // findAll 而非 find：title-only 屏无返回按钮，find 找不到会抛错
  return root.root.findAll((n: any) => n.props?.testID === 'nav-shell-back')[0];
}
async function flush(): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 120));
  });
}

/**
 * 逐屏独立挂载后断言外壳节点计数（AC-50「恰好一个头部」要求干净渲染树）：
 * bottom-tabs/native-stack 会保留已访问屏与切换历史，单一挂载内连续导航会让历史屏
 * 同时存在于渲染树中，计数断言必须每屏独立 mountApp 才可判。
 */
async function mountOn(screenId: string): Promise<any> {
  const root = await mountApp();
  await act(async () => {
    navigateTo(screenId as any);
    // 有界重试（20261114_device-timezone 收敛既有挂载竞态，基线亦可复现）：navRef 就绪前
    // navigateTo 被吞（"导航容器未就绪，忽略导航"），mountApp 的 40ms 定长等待在机器负载下
    // 偶发不足 → 树停在 Main、外壳计数 0。同目标重发幂等；外壳出现即停；none 屏走满 500ms 上限。
    for (let i = 0; i < 10; i += 1) {
      await new Promise((resolve) => setTimeout(resolve, 50));
      if (shellWrapperCount(root) > 0) break;
      navigateTo(screenId as any);
    }
  });
  return root;
}

describe('IP-13 MoeCatHeaderIT', () => {
  // 断言①：外壳屏逐一真渲染，框架头部节点各恰 1（每屏独立挂载，见 mountOn 注记）
  test('IT-13① AC-50 every shell screen renders exactly one framework header（穷举随注册表增长）', async () => {
    expect(SHELL_SCREENS).toHaveLength(23); // +Timezone（20261114_device-timezone）+ RoleSelect（20261115_xiaozhi-role）+ DeviceSwitch（20261117_device-switch-page，title-back 套外壳）；DeviceEdit 行随 20261119_inline-edit 编辑页废止删除回退；−SleepTheme（20261117_sleep-converge-real 删行回退）
    for (const def of SHELL_SCREENS) {
      const root = await mountOn(def.id);
      expect({ id: def.id, headers: shellHeaderCount(root) }).toEqual({ id: def.id, headers: 1 });
      expect({ id: def.id, shells: shellWrapperCount(root) }).toEqual({ id: def.id, shells: 1 });
      unmountAllTrees();
    }
  }, 60000);

  // 断言②：6 屏（登录页 + 四个页签根屏 + RemindEditor UI-CHA-02 编辑子屏）框架头部与外壳包装层计数均为 0
  test('IT-13② AC-50 the none screens render zero framework header and zero shell wrapper', async () => {
    // RemindEditor（20261102_moecat-remind UI-CHA-02）标题按 params kind 动态，注册 header:'none'
    expect(NONE_SCREENS.map((s) => s.id).sort()).toEqual(['AI', 'Login', 'Main', 'Me', 'RemindEditor', 'Sleep']);
    for (const id of ['Main', 'AI', 'Sleep', 'Me'] as const) {
      const root = await mountOn(id);
      expect({ id, headers: shellHeaderCount(root), shells: shellWrapperCount(root) }).toEqual({
        id,
        headers: 0,
        shells: 0,
      });
      unmountAllTrees();
    }
    // 登录页：tab=null 不入任何栈（LaunchGate 容器外渲染，真实界面归 auth 支线 IT）；
    // 注册声明层断言不套外壳
    const login = NONE_SCREENS.find((s) => s.id === 'Login');
    expect(login?.header).toBe('none');
    expect(login?.tab).toBeNull();
  }, 60000);

  // 断言③：title-back 屏返回按钮存在；title-only 屏（注入负例行）不呈现返回按钮
  test('IT-13③ AC-52 title-back screens render the back button; title-only screens do not', async () => {
    const rootA = await mountOn('Lang');
    expect(shellBackNode(rootA)).toBeTruthy();
    unmountAllTrees();

    injectRow({
      id: 'ZTestTitleOnly' as any,
      titleKey: 'nav.title.Lang',
      header: 'title-only',
      kind: 'sub',
      tab: 'me',
      owner: '20261110_moecat-header',
      component: null,
    });
    const rootB = await mountOn('ZTestTitleOnly' as any);
    expect(shellHeaderCount(rootB)).toBe(1);
    expect(shellBackNode(rootB)).toBeFalsy();
  }, 30000);

  // 断言④：两种语言取值下标题文本分别等于各自译文
  test('IT-13④ AC-51 header title follows the locale table under both languages', async () => {
    const root = await mountApp();
    await act(async () => {
      navigateTo('Lang');
      await flush();
    });
    expect(hostTexts(root)).toContain('语言设置'); // nav.title.Lang (zh)
    await act(async () => {
      setLanguage('en');
      await flush();
    });
    expect(hostTexts(root)).toContain('Language'); // nav.title.Lang (en)
    await act(async () => {
      setLanguage(getLanguage() === 'zh' ? 'zh' : 'zh');
      await flush();
    });
  }, 30000);

  // 断言⑤：文案键缺失时显示键名兜底且渲染不为空、回落记录可观察
  test('IT-13⑤ AC-51 missing title key falls back to the key name with an observable record', async () => {
    injectRow({
      id: 'ZTestMissingKey' as any,
      titleKey: 'nav.title.__absent__' as any,
      header: 'title-back',
      kind: 'sub',
      tab: 'me',
      owner: '20261110_moecat-header',
      component: null,
    });
    const root = await mountOn('ZTestMissingKey' as any);
    expect(shellHeaderCount(root)).toBe(1);
    expect(hostTexts(root)).toContain('nav.title.__absent__'); // 键名兜底，不白屏
    expect(
      warnSpy.mock.calls.some((args) => String(args[0]).includes('nav.title.__absent__')),
    ).toBe(true); // 回落记录可观察（AC-39）
  }, 30000);

  // 断言⑥：静态扫描套外壳屏目录内自绘返回控件/标题栏命中 0（不套外壳屏按归属需求保留）
  test('IT-13⑥ AC-50 static scan finds zero self-drawn back controls in shell-screen domains', async () => {
    const hits = scanShellScreenSelfDrawn();
    expect(hits).toEqual([]);
  });

  // 断言⑦：新增注册行按 header 声明决定是否套外壳（title-back 套 / none 不套）
  test('IT-13⑦ AC-53 a newly registered row gets the shell exactly per its header declaration', async () => {
    injectRow({
      id: 'ZTestBack' as any,
      titleKey: 'nav.title.Lang',
      header: 'title-back',
      kind: 'sub',
      tab: 'me',
      owner: '20261110_moecat-header',
      component: null,
    });
    const rootA = await mountOn('ZTestBack' as any);
    expect(shellHeaderCount(rootA)).toBe(1); // 占位屏同样走统一外壳（MC-1）
    expect(shellBackNode(rootA)).toBeTruthy();
    unmountAllTrees();

    injectRow({
      id: 'ZTestNone' as any,
      header: 'none',
      kind: 'sub',
      tab: 'me',
      owner: '20261110_moecat-header',
      component: null,
    });
    const rootB = await mountOn('ZTestNone' as any);
    expect({ headers: shellHeaderCount(rootB), shells: shellWrapperCount(rootB) }).toEqual({
      headers: 0,
      shells: 0,
    });
  }, 30000);
});
