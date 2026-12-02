/**
 * 设备接口封装单测（moecat-device，20261107_device_manage · T-1 / AC-4/5/6/9/10/12 api 侧契约）。
 * mock 机制层 comm（唯一网络出口）：断言 method/path/body 请求契约、服务端统一响应体
 * → DeviceApiResult 翻译（ok/message/data 载荷形状到值类型层）、载荷缺失与异常兜底、永不 reject。
 */
const mockRequest = jest.fn();

jest.mock('../../comm/comm', () => ({
  comm: {
    request: (...args: unknown[]) => mockRequest(...args),
  },
}));

import { bindDevice, getWakeWords, listDevices, setDefaultDevice, unbindDevice } from '../api';

beforeEach(() => {
  mockRequest.mockReset();
});

describe('bindDevice（AC-4/AC-5 请求契约与翻译）', () => {
  it('AC-4 请求契约：POST /xiaozhi/device/bind + body {device_id,device_name}', async () => {
    mockRequest.mockResolvedValue({
      ok: true,
      data: { device: { device_id: 'd9', device_name: 'X', is_default: true } },
    });
    const result = await bindDevice('d9', 'X');
    expect(mockRequest).toHaveBeenCalledWith({
      method: 'POST',
      path: '/xiaozhi/device/bind',
      body: { device_id: 'd9', device_name: 'X' },
    });
    expect(result).toEqual({
      ok: true,
      data: { id: 'd9', name: 'X', isDefault: true, status: 'offline' },
    });
    // 值类型层：isDefault 必须是布尔（非字符串/被转义值）
    expect(typeof result.data?.isDefault).toBe('boolean');
  });

  it('AC-5 失败翻译：{ok:false,code,message} 原样透传服务端 message 与 code', async () => {
    mockRequest.mockResolvedValue({
      ok: false,
      code: 'BAD_REQUEST',
      message: '该设备ID已被绑定，不能重复绑定',
    });
    const result = await bindDevice('d1', 'A');
    // 20261108_device-rebind：失败体透传机器码（注册屏据此判定是否弹重绑确认框）
    expect(result).toEqual({
      ok: false,
      code: 'BAD_REQUEST',
      message: '该设备ID已被绑定，不能重复绑定',
    });
    expect(result.data).toBeUndefined();
  });

  it('AC-15/AC-16 重绑契约：code 缺省不写入；force:true 仅在显式传入时携带', async () => {
    // 同账号占用等失败体无 code → 返回体不含 code 键（保持既有失败体形状）
    mockRequest.mockResolvedValueOnce({
      ok: false,
      message: '该设备已绑定在当前账号下',
    });
    const plain = await bindDevice('d1', 'A');
    expect(plain).toEqual({ ok: false, message: '该设备已绑定在当前账号下' });
    expect(mockRequest).toHaveBeenLastCalledWith({
      method: 'POST',
      path: '/xiaozhi/device/bind',
      body: { device_id: 'd1', device_name: 'A' },
    });

    // 确认重绑：第三参 true → 请求体携带 force:true；跨账号占用码原样透传
    mockRequest.mockResolvedValueOnce({
      ok: false,
      code: 'DEVICE_BOUND_BY_OTHER',
      message: '该设备已被其它账号绑定',
    });
    const occupied = await bindDevice('d1', 'A', true);
    expect(mockRequest).toHaveBeenLastCalledWith({
      method: 'POST',
      path: '/xiaozhi/device/bind',
      body: { device_id: 'd1', device_name: 'A', force: true },
    });
    expect(occupied.code).toBe('DEVICE_BOUND_BY_OTHER');
  });

  it('AC-12 载荷缺失兜底：成功体缺 device → 网络类失败（不白屏语义）', async () => {
    mockRequest.mockResolvedValue({ ok: true });
    const result = await bindDevice('d1', 'A');
    expect(result).toEqual({ ok: false, message: '网络异常，请重试' });
  });

  it('AC-12 永不 reject：机制层契约外异常兜底为网络类失败', async () => {
    mockRequest.mockRejectedValueOnce(new Error('boom'));
    await expect(bindDevice('d1', 'A')).resolves.toEqual({
      ok: false,
      message: '网络异常，请重试',
    });
  });
});

describe('listDevices（AC-6/AC-12）', () => {
  it('AC-6 请求契约 + devices 数组到 DeviceRecord[]（元素结构断言）', async () => {
    mockRequest.mockResolvedValue({
      ok: true,
      data: {
        devices: [
          { device_id: 'd1', device_name: 'A', is_default: true, status: 'online', created_at: '2026-11-07' },
          { device_id: 'd2', device_name: 'B', is_default: false, status: 'offline', created_at: '2026-11-07' },
        ],
      },
    });
    const result = await listDevices();
    expect(mockRequest).toHaveBeenCalledWith({ method: 'GET', path: '/xiaozhi/device/list' });
    expect(result.ok).toBe(true);
    expect(Array.isArray(result.data)).toBe(true);
    expect(result.data).toHaveLength(2);
    expect(result.data?.[0]).toEqual({ id: 'd1', name: 'A', isDefault: true, status: 'online' });
    expect(result.data?.[1]).toEqual({ id: 'd2', name: 'B', isDefault: false, status: 'offline' });
  });

  it('status 接回（补老界面 DeviceItem.status）：raw.status 直通，缺省/脏值归 offline', async () => {
    mockRequest.mockResolvedValue({
      ok: true,
      data: {
        devices: [
          { device_id: 'd1', device_name: 'A', is_default: true, status: 'online' },
          { device_id: 'd2', device_name: 'B', is_default: false }, // 缺省 → offline
          { device_id: 'd3', device_name: 'C', is_default: false, status: 'weird' }, // 脏值 → offline
        ],
      },
    });
    const result = await listDevices();
    expect(result.data?.[0].status).toBe('online');
    expect(result.data?.[1].status).toBe('offline');
    expect(result.data?.[2].status).toBe('offline');
  });

  it('AC-12 devices 形状非法（非数组/元素缺字段）→ 失败不产半成品数组', async () => {
    mockRequest.mockResolvedValue({ ok: true, data: { devices: 'not-array' } });
    await expect(listDevices()).resolves.toEqual({ ok: false, message: '网络异常，请重试' });

    mockRequest.mockResolvedValue({ ok: true, data: { devices: [{ device_id: 'd1' }] } });
    await expect(listDevices()).resolves.toEqual({ ok: false, message: '网络异常，请重试' });
  });

  it('AC-12 失败响应 → {ok:false,message}，message 缺省兜底', async () => {
    mockRequest.mockResolvedValue({ ok: false, message: '未登录或登录态已失效' });
    await expect(listDevices()).resolves.toEqual({ ok: false, message: '未登录或登录态已失效' });

    mockRequest.mockResolvedValue({ ok: false });
    await expect(listDevices()).resolves.toEqual({ ok: false, message: '网络异常，请重试' });
  });
});

describe('setDefaultDevice（AC-4 追加 / AC-10 切换 共用封装）', () => {
  it('请求契约：POST /xiaozhi/device/set-default + body {device_id}；成功 {ok:true}', async () => {
    mockRequest.mockResolvedValue({ ok: true, data: {} });
    await expect(setDefaultDevice('d2')).resolves.toEqual({ ok: true, data: {} });
    expect(mockRequest).toHaveBeenCalledWith({
      method: 'POST',
      path: '/xiaozhi/device/set-default',
      body: { device_id: 'd2' },
    });
  });

  it('AC-10 失败：message 透传（未找到绑定记录）', async () => {
    mockRequest.mockResolvedValue({ ok: false, message: '未找到该设备的绑定记录' });
    await expect(setDefaultDevice('nope')).resolves.toEqual({
      ok: false,
      message: '未找到该设备的绑定记录',
    });
  });
});

describe('unbindDevice（AC-9）', () => {
  it('请求契约：DELETE /xiaozhi/device/unbind/{id}', async () => {
    mockRequest.mockResolvedValue({ ok: true, data: {} });
    await expect(unbindDevice('d1')).resolves.toEqual({ ok: true, data: {} });
    expect(mockRequest).toHaveBeenCalledWith({
      method: 'DELETE',
      path: '/xiaozhi/device/unbind/d1',
    });
  });

  it('AC-9 失败：message 透传', async () => {
    mockRequest.mockResolvedValue({ ok: false, message: '未找到该设备的绑定记录' });
    await expect(unbindDevice('nope')).resolves.toEqual({
      ok: false,
      message: '未找到该设备的绑定记录',
    });
  });
});

describe('bindDevice wake_word（20261118_wakenet-switch AC-29 数据面）', () => {
  it('AC-29 携带唤醒词 → body 含 wake_word（trim 后值）', async () => {
    mockRequest.mockResolvedValue({
      ok: true,
      data: {
        device: {
          device_id: 'd-bot',
          device_name: 'X',
          is_default: true,
          wake_word: 'wn9_hilexin',
          wake_word_text: '嗨乐鑫',
        },
      },
    });
    await bindDevice('d-bot', 'X', undefined, '  wn9_hilexin  ');
    expect(mockRequest).toHaveBeenLastCalledWith({
      method: 'POST',
      path: '/xiaozhi/device/bind',
      body: { device_id: 'd-bot', device_name: 'X', wake_word: 'wn9_hilexin' },
    });
  });

  it('AC-29 零填（空串/空白/缺省）→ bind 请求体不含 wake_word 键（服务端落默认词）', async () => {
    mockRequest.mockResolvedValue({
      ok: true,
      data: { device: { device_id: 'd-bot2', device_name: 'Y', is_default: true } },
    });
    await bindDevice('d-bot2', 'Y', undefined, '   ');
    let body = mockRequest.mock.calls[mockRequest.mock.calls.length - 1][0].body;
    expect(body).not.toHaveProperty('wake_word');
    await bindDevice('d-bot2', 'Y');
    body = mockRequest.mock.calls[mockRequest.mock.calls.length - 1][0].body;
    expect(body).not.toHaveProperty('wake_word');
  });

  it('AC-31 回显：服务端 wake_word 非空 → DeviceRecord.wakeWord/wakeWordText 携带；null/缺省 → 键缺省', async () => {
    mockRequest.mockResolvedValue({
      ok: true,
      data: {
        device: {
          device_id: 'd-e1',
          device_name: 'Z',
          is_default: true,
          wake_word: 'wn9_hilexin',
          wake_word_text: '嗨乐鑫',
        },
      },
    });
    const withName = await bindDevice('d-e1', 'Z');
    expect(withName.data?.wakeWord).toBe('wn9_hilexin');
    expect(withName.data?.wakeWordText).toBe('嗨乐鑫');
    mockRequest.mockResolvedValue({
      ok: true,
      data: { device: { device_id: 'd-e2', device_name: 'W', is_default: true, wake_word: null } },
    });
    const withoutName = await bindDevice('d-e2', 'W');
    expect(withoutName.data).not.toHaveProperty('wakeWord');
  });

  it('AC-29 getWakeWords → 清单载荷映射（model/text/isDefault）', async () => {
    mockRequest.mockResolvedValue({
      ok: true,
      data: {
        wake_words: [
          { model: 'wn9l_nihaoxiaozhi_tts3', text: '你好小智', is_default: true },
          { model: 'wn9_hilexin', text: '嗨乐鑫', is_default: false },
        ],
      },
    });
    const result = await getWakeWords();
    expect(result.ok).toBe(true);
    expect(result.data).toEqual([
      { model: 'wn9l_nihaoxiaozhi_tts3', text: '你好小智', isDefault: true },
      { model: 'wn9_hilexin', text: '嗨乐鑫', isDefault: false },
    ]);
    // 载荷形状不合法 → 兜底网络类失败
    mockRequest.mockResolvedValue({ ok: true, data: { wake_words: 'bad' } });
    const bad = await getWakeWords();
    expect(bad.ok).toBe(false);
  });
});

