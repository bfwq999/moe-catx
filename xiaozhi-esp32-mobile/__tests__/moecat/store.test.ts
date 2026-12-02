/**
 * 统一状态中心单测（AC-20 / AC-27 / AC-28 / AC-31）。
 * store 模块级单例——用例间以 __resetStoreForTest 隔离。
 */
import {
  registerSlice,
  store,
  __resetStoreForTest,
  __flushStoreForTest,
} from '../../src/moecat/store/store';

beforeEach(() => {
  __resetStoreForTest();
});

// AC-27：注册分区后可经同一组入口读/写/订阅；同 tick 多次写只通知一次
describe('AC-27 状态中心存取语义', () => {
  test('AC-27 注册后读得初始值；写入后订阅方收到合并值', async () => {
    registerSlice({ id: 's1', initial: { a: 1 }, owner: 'test' });
    expect(store.read('s1')).toEqual({ a: 1 });
    const seen: unknown[] = [];
    store.subscribe('s1', () => seen.push(store.read('s1')));
    expect(seen).toEqual([{ a: 1 }]); // 订阅立即回调一次当前值（API-2）
    store.write('s1', { a: 2 });
    await __flushStoreForTest();
    expect(seen[seen.length - 1]).toEqual({ a: 2 });
  });

  test('AC-27 同 tick 内多次写按序合并、只通知一次', async () => {
    registerSlice({ id: 's2', initial: { n: 0 }, owner: 'test' });
    let notifyCount = 0;
    store.subscribe('s2', () => {
      notifyCount += 1;
    });
    const baseline = notifyCount; // 订阅的立即回调
    store.write('s2', { n: 1 });
    store.write('s2', { n: 2 });
    store.write('s2', { n: 3 });
    expect(store.read('s2')).toEqual({ n: 3 });
    await __flushStoreForTest();
    expect(notifyCount - baseline).toBe(1); // 同 tick 三次写只补通知一次
  });

  test('AC-27 写未带字段保留原值、显式 undefined 视为不带（AC-20 逐字段增量）', () => {
    registerSlice({ id: 's3', initial: { a: 1, b: 2 }, owner: 'test' });
    store.write('s3', { a: 10 });
    expect(store.read('s3')).toEqual({ a: 10, b: 2 });
    store.write('s3', { b: undefined as unknown as number });
    expect(store.read('s3')).toEqual({ a: 10, b: 2 });
  });
});

// AC-28：分区隔离 + 未注册读写拒绝 + 重复注册报错 + 零分区可初始化
describe('AC-28 分区隔离与注册边界', () => {
  test('AC-28 写甲分区不改变乙分区任何键', () => {
    registerSlice({ id: 'x1', initial: { k: 'x' }, owner: 'test' });
    registerSlice({ id: 'x2', initial: { k: 'y' }, owner: 'test' });
    store.write('x1', { k: 'changed' });
    expect(store.read('x2')).toEqual({ k: 'y' });
  });

  test('AC-28 未注册分区读抛领域错误、写被拒绝并留记录', () => {
    const warnSpy = jest.spyOn(console, 'warn').mockImplementation(() => {});
    expect(() => store.read('ghost')).toThrow();
    expect(() => store.write('ghost', { a: 1 })).not.toThrow();
    expect(warnSpy).toHaveBeenCalledWith(expect.stringContaining('写未注册分区被拒绝'));
    warnSpy.mockRestore();
  });

  test('AC-28 重复注册分区报错（fail fast）', () => {
    registerSlice({ id: 'dup', initial: {}, owner: 'test' });
    expect(() => registerSlice({ id: 'dup', initial: {}, owner: 'test' })).toThrow();
  });

  test('AC-28 零分区状态下注册与读写正常（机制层零内置分区）', () => {
    registerSlice({ id: 'fresh', initial: { ok: true }, owner: 'test' });
    expect(store.read('fresh')).toEqual({ ok: true });
  });
});
