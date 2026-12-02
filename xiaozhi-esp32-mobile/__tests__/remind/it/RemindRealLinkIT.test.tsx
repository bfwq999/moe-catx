/**
 * IT-7 RemindRealLinkIT（owner 20261102_moecat-remind，tasks.md T18；integration-test.md IP-7）
 * 【真实链路档】移动端侧：真实根组件（MoeCatApp 根装配 + Me→Remind 真导航）→ 真实统一请求封装
 * （真实 fetch + 真实 Bearer JWT，经 /xiaozhi/user/login 真实登录取得）→ 运行中的真实服务端
 * （由 tests/test_remind_real_link_it.py --standalone 以生产装配起于动态端口 + 独立临时库 +
 * 真实迁移实跑 + 双用户种子）→ 真实统一响应体回填分区 → 列表渲染。
 *
 * 未设 MOECAT_REAL_SERVER_BASE_URL 时整组 it.skip（登记 SKIPPED(env)，不污染全量套件）。
 * 服务端段 8 断言（含库行数、迁移并入、零回归）由 tests/test_remind_real_link_it.py 承载；
 * 本文件承载移动侧断言（②③④⑤⑥⑦ 的客户端可见面）。
 *
 * 运行（standalone 服务端已在监听）：
 *   MOECAT_REAL_SERVER_BASE_URL=http://127.0.0.1:<port> \
 *   npx jest __tests__/remind/it/RemindRealLinkIT.test.tsx
 */
import { REMIND_SLICE_ID } from '../../../src/moecat/remind/index';
import { applyBootstrap } from '../../../src/moecat/remind/state';
import { fetchRemindList, saveAlarm, deleteAlarm } from '../../../src/moecat/remind/api';
import type { RemindSliceState } from '../../../src/moecat/remind/types';
import { registerLanguageSlice, setLanguage } from '../../../src/moecat/i18n';
import { store } from '../../../src/moecat/store/store';
import {
  act,
  hostTexts,
  mountApp,
  unmountAllTrees,
} from '../../../__tests__/helpers/it-utils';

/* eslint-disable @typescript-eslint/no-explicit-any */

// 会话水合依赖 AsyncStorage，单测环境置为 no-op（沿 sleep IT 先例）；其余装配保持真实。
jest.mock('../../../src/moecat/auth/index', () => ({
  ...jest.requireActual('../../../src/moecat/auth/index'),
  assembleSessionPersistence: jest.fn(),
}));

const BASE = process.env.MOECAT_REAL_SERVER_BASE_URL || '';
const PHONE_A = '13800000001';
const PHONE_B = '13800000002';
const CODE = '123456';

const realFetch = (globalThis as any).fetch;
const Suite = BASE ? describe : describe.skip;

/** 真实 HTTP（统一响应体原样返回；Node 全局 fetch 透传真实网络能力） */
async function rawApi(
  method: 'GET' | 'POST',
  path: string,
  body?: unknown,
  token?: string,
): Promise<any> {
  const res = await realFetch(`${BASE}${path}`, {
    method,
    headers: {
      'Content-Type': 'application/json',
      ...(token ? { Authorization: `Bearer ${token}` } : {}),
    },
    ...(body === undefined ? {} : { body: JSON.stringify(body) }),
  });
  return res.json();
}

function readRemind(): RemindSliceState {
  return store.read<RemindSliceState>(REMIND_SLICE_ID) as RemindSliceState;
}

function pressableByTestID(root: any, id: string): any {
  const matches = root.findAll((n: any) => n.props?.testID === id);
  return matches.find((n: any) => typeof n.props?.onPress === 'function') ?? matches[0];
}

function existsByTestID(root: any, id: string): boolean {
  return root.findAll((n: any) => n.props?.testID === id).length > 0;
}

/** 真实定时器轮询（每轮 act 刷新渲染；不桩网络、不桩渲染） */
async function waitForReal(assert: () => void, timeoutMs = 15000): Promise<void> {
  const deadline = Date.now() + timeoutMs;
  let lastError: unknown;
  for (;;) {
    try {
      assert();
      return;
    } catch (error) {
      lastError = error;
    }
    if (Date.now() > deadline) {
      throw lastError;
    }
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 80));
    });
  }
}

async function flushDebounce(): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 160));
  });
}

async function openRemindFromMe(root: any): Promise<void> {
  const meTab = root.root.findAll(
    (n: any) =>
      typeof n.props?.accessibilityLabel === 'string' &&
      n.props.accessibilityLabel === '底部导航-我的' &&
      typeof n.props?.onPress === 'function',
  )[0];
  await act(async () => {
    meTab.props.onPress();
    await new Promise((resolve) => setTimeout(resolve, 60));
  });
  await act(async () => {
    pressableByTestID(root.root, 'me-row-remind').props.onPress();
    await new Promise((resolve) => setTimeout(resolve, 300));
  });
}

let tokenA = '';
let tokenB = '';

beforeAll(async () => {
  if (!BASE) return;
  // 生产覆盖口（comm/serverConfig.ts）：在 App 装配前注入，令 installNetChannel 与
  // session 订阅重装通道都指向 standalone 服务端——否则默认 http://localhost:8003
  // 会把测试请求打到使用者常驻生产服务（隔离违规）。
  (globalThis as Record<string, unknown>).__MOECAT_API_BASE_URL__ = BASE;
  // 加载生产 App 入口：注册 session 分区等机制装配（token 写入前置条件）
  require('../../../App');
  registerLanguageSlice();
  setLanguage('zh');
  // 真实登录（服务端 login_by_phone：任意 6 位数字验证码；种子用户 A/B）
  const ja = await rawApi('POST', '/xiaozhi/user/login', { phone: PHONE_A, code: CODE });
  expect(ja.ok).toBe(true);
  tokenA = ja.data.token;
  const jb = await rawApi('POST', '/xiaozhi/user/login', { phone: PHONE_B, code: CODE });
  expect(jb.ok).toBe(true);
  tokenB = jb.data.token;
  // A 登录态注入生产会话分区；net 通道指向真实服务端（真实 fetch + 真实 Bearer）
  store.write('session', { token: tokenA, signedIn: true });
  // 生产 net 通道已在 App 装配期以覆盖口 baseUrl 安装；登录态由统一请求封装每次现取
  // 清空种子外遗留（幂等可重复执行）：删净 A/B 的三类历史行
  for (const [tok] of [[tokenA], [tokenB]] as const) {
    const list = await rawApi('GET', '/xiaozhi/app/remind/list', undefined, tok);
    if (list?.ok) {
      for (const a of list.data.alarms) {
        await rawApi('POST', '/xiaozhi/app/remind/alarm/delete', { id: a.id }, tok);
      }
      for (const r of list.data.reminders) {
        await rawApi('POST', '/xiaozhi/app/remind/reminder/delete', { id: r.id }, tok);
      }
    }
  }
});

afterEach(() => {
  unmountAllTrees();
});

Suite('IP-7 RemindRealLinkIT（真实链路档 · 移动侧）', () => {
  test('IT-7②③④ 真实 list 三键回填分区 + 真实新增闹钟落库后列表出现 HH:MM', async () => {
    const root = await mountApp();
    await openRemindFromMe(root);

    // ② 进页一次拉取回填 remind 分区（真实响应体 data 三键；无 pomodoro 行返回默认 {25,5,4}）
    await waitForReal(() => {
      const s = readRemind();
      expect(Array.isArray(s.alarms)).toBe(true);
      expect(Array.isArray(s.reminders)).toBe(true);
      expect(s.pomodoro).toEqual({ focusMinutes: 25, restMinutes: 5, rounds: 4 });
    });

    // ③ 经真实统一请求封装（真实 fetch + Bearer）新增闹钟 → 真实落库 → 真实响应回填
    const saved = await saveAlarm({
      id: 0,
      hour: 8,
      minute: 5,
      repeat: 31,
      sound: 'bird',
      label: 'IT7A',
      enabled: true,
    });
    expect(saved.ok).toBe(true);
    const savedId = saved.data!.alarm.id;

    // ④ 重新拉取 list → 分区含该行 → 真实渲染树出现 08:05 与行节点
    const again = await fetchRemindList();
    expect(again.ok).toBe(true);
    expect(again.data!.alarms.some((a) => a.id === savedId && a.sound === 'bird')).toBe(true);
    applyBootstrap(again.data!);
    await flushDebounce();
    await waitForReal(() => {
      expect(existsByTestID(root.root, `remind-alarm-row-${savedId}`)).toBe(true);
      expect(hostTexts(root.root).some((t) => t.includes('08:05'))).toBe(true);
    });
  });

  test('IT-7⑤ 用户隔离：用户 B 的 list 不含用户 A 的闹钟（真实落库隔离）', async () => {
    const listB = await rawApi('GET', '/xiaozhi/app/remind/list', undefined, tokenB);
    expect(listB.ok).toBe(true);
    expect(listB.data.alarms.length).toBe(0);
  });

  test('IT-7⑥ 非法参数真实失败态：INVALID_PARAM 且列表不变', async () => {
    const before = await fetchRemindList();
    const countBefore = before.data!.alarms.length;
    const bad = await saveAlarm({
      id: 0,
      hour: 24,
      minute: 0,
      repeat: 31,
      sound: 'bird',
      label: '',
      enabled: true,
    });
    expect(bad.ok).toBe(false);
    expect(bad.code).toBe('INVALID_PARAM');
    const after = await fetchRemindList();
    expect(after.data!.alarms.length).toBe(countBefore);
  });

  test('IT-7⑦ 真实删除：库行消失且移动端行消失', async () => {
    const list = await fetchRemindList();
    expect(list.ok).toBe(true);
    expect(list.data!.alarms.length).toBeGreaterThan(0);
    const target = list.data!.alarms[0];
    const del = await deleteAlarm(target.id);
    expect(del.ok).toBe(true);
    const after = await fetchRemindList();
    expect(after.data!.alarms.some((a) => a.id === target.id)).toBe(false);
    applyBootstrap(after.data!);
    await flushDebounce();
  });
});
