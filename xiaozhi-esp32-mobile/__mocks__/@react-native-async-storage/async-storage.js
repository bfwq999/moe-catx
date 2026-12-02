/**
 * AsyncStorage 的 Jest 手动 mock，保证单元测试无需原生模块即可运行。
 * 位于 __mocks__ 下且紧邻 node_modules，Jest 会自动启用。
 *
 * 采用内存 KV 实现，支持 multiSet / multiGet / multiRemove 真实往返，
 * 因此登录态持久化（authStorage）等依赖存储读写的逻辑可直接测试。
 * 在用例的 beforeEach 中调用 `AsyncStorage.__reset()` 即可清空隔离。
 */
const store = new Map();
const wrap = (fn) => jest.fn(fn);

export default {
  setItem: wrap(async (k, v) => {
    store.set(k, v);
  }),
  getItem: wrap(async (k) => (store.has(k) ? store.get(k) : null)),
  removeItem: wrap(async (k) => {
    store.delete(k);
  }),
  clear: wrap(async () => {
    store.clear();
  }),
  getAllKeys: wrap(async () => [...store.keys()]),
  multiSet: wrap(async (pairs) => {
    pairs.forEach(([k, v]) => store.set(k, v));
  }),
  multiGet: wrap(async (keys) =>
    keys.map((k) => [k, store.has(k) ? store.get(k) : null]),
  ),
  multiRemove: wrap(async (keys) => {
    keys.forEach((k) => store.delete(k));
  }),
  __reset: () => store.clear(),
};
