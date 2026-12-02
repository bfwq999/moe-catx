/**
 * 会话本地持久化单测（2026-11-07 用户裁定：token 落本地、重启恢复登录态）。
 * 覆盖 assembleSessionPersistence 两条腿：写穿（session 写入即落 AsyncStorage）与
 * 水合（存档恢复登录态写回分区）；损坏/未登录存档按未登录处理。
 * AsyncStorage 为 __mocks__ 内存 KV（支持真实往返），用例间清空隔离。
 */
import AsyncStorage from '@react-native-async-storage/async-storage';
import { act } from '../helpers/it-utils';
import { assembleSessionPersistence, registerAuth } from '../../src/moecat/auth/index';
import { store } from '../../src/moecat/store/store';
import { resetAllRegistries } from '../helpers/it-utils';

const KEY = 'moecat.session';

interface SessionShape {
  signedIn: boolean;
  token: string | null;
  registered?: boolean;
}

function readSession(): SessionShape {
  return store.read('session') as SessionShape;
}

async function flushAsync(): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, 0));
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  AsyncStorage.clear();
  resetAllRegistries();
  registerAuth(); // 复位后重注册 session 分区 + 登录守卫（生产同一路径）
});

afterEach(() => {
  AsyncStorage.clear();
  (console.warn as jest.Mock).mockRestore();
});

describe('会话本地持久化（写穿 + 水合）', () => {
  test('写穿：session 分区写入即落 AsyncStorage（含登录态全字段）', async () => {
    assembleSessionPersistence();
    await flushAsync(); // 跳过订阅首拍
    store.write('session', {
      signedIn: true,
      token: 'jwt-persist',
      phoneMasked: '138****0000',
      signedInAt: 1234567890,
      registered: true,
    });
    await flushAsync();
    const raw = await AsyncStorage.getItem(KEY);
    expect(raw).not.toBeNull();
    const saved = JSON.parse(String(raw));
    expect(saved.signedIn).toBe(true);
    expect(saved.token).toBe('jwt-persist');
    expect(saved.registered).toBe(true);
  });

  test('水合：存档为已登录会话 → 恢复写回分区（重启后免重新登录）', async () => {
    await AsyncStorage.setItem(
      KEY,
      JSON.stringify({ signedIn: true, token: 'jwt-hydrate', phoneMasked: '138****0000', signedInAt: 42, registered: true }),
    );
    assembleSessionPersistence();
    await flushAsync();
    const session = readSession();
    expect(session.signedIn).toBe(true);
    expect(session.token).toBe('jwt-hydrate');
    expect(session.registered).toBe(true);
  });

  test('水合：未登录存档不恢复（保持登录界面）', async () => {
    await AsyncStorage.setItem(KEY, JSON.stringify({ signedIn: false, token: null }));
    assembleSessionPersistence();
    await flushAsync();
    expect(readSession().signedIn).toBe(false);
  });

  test('水合：损坏存档按未登录处理、不抛错不白屏', async () => {
    await AsyncStorage.setItem(KEY, 'not-json{{{');
    assembleSessionPersistence();
    await flushAsync();
    expect(readSession().signedIn).toBe(false);
  });

  test('水合：形状非法（token 缺失/空）不恢复——INV-2 token 只来自服务端', async () => {
    await AsyncStorage.setItem(KEY, JSON.stringify({ signedIn: true, token: '' }));
    assembleSessionPersistence();
    await flushAsync();
    expect(readSession().signedIn).toBe(false);
  });
});
