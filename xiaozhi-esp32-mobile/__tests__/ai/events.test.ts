/**
 * ai 事件模块单测（owner 20261102_moecat-ai，tasks.md T4；data-model.md TBL-4 / server-api.md API-1）。
 * 覆盖：聚合取值请求形状（AC-18）、响应校验回填（AC-2/5/8/21 状态侧）、缺字段/非法载荷忽略计数
 * （AC-9/AC-27）、失败态 → reachable false（AC-3/AC-23）、单项应答只更对应项（AC-19）、方言回显（AC-11）。
 * sim 回环应答器承接上行（机制本体真实，仅最外层网络缝用 sim）。
 */
import {
  applySettingResponse,
  fetchAiSettings,
  getAiIgnoredCount,
  markAiUnreachable,
  __resetAiEventsForTest,
  type AiSettingField,
} from '../../src/moecat/ai/events';
import { registerAiSlice, AI_SLICE_ID, type AiSettingsState } from '../../src/moecat/ai/state';
import { store, __resetStoreForTest } from '../../src/moecat/store/store';
import { __resetCommForTest, installChannel } from '../../src/moecat/comm/comm';
import { createSimChannel, registerSimResponder } from '../../src/moecat/comm/channel/sim';
import type { CommChannel, MoeCatResponse } from '../../src/moecat/comm/types';

type Spec = { method: string; path: string; body?: unknown };

function readAi(): AiSettingsState {
  return store.read<AiSettingsState>(AI_SLICE_ID);
}

/** 安装 sim 通道并按 handler 回包（记录全部上行请求形状；不真连网络） */
function installChannelWith(handler: (spec: Spec) => MoeCatResponse): { specs: Spec[] } {
  const specs: Spec[] = [];
  const channel: CommChannel = createSimChannel({});
  installChannel(channel);
  registerSimResponder((spec) => {
    specs.push({ method: spec.method, path: spec.path, body: spec.body });
    return handler(spec);
  });
  return { specs };
}

const AGGREGATE_OK: MoeCatResponse = {
  ok: true,
  data: { volume: 60, brightness: 100, rgb: { r: 255, g: 120, b: 255 } },
};

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  __resetStoreForTest();
  __resetCommForTest();
  __resetAiEventsForTest();
  registerAiSlice();
});

afterEach(() => {
  jest.useRealTimers();
  (console.warn as jest.Mock).mockRestore();
  registerSimResponder(null);
});

describe('20261102_moecat-ai events module', () => {
  test('AC-18 fetchAiSettings issues exactly one GET /xiaozhi/ai/settings (aggregate fetch on screen entry)', async () => {
    const { specs } = installChannelWith(() => AGGREGATE_OK);
    await fetchAiSettings();
    const gets = specs.filter((s) => s.path === '/xiaozhi/ai/settings');
    expect(gets).toHaveLength(1);
    expect(gets[0]).toMatchObject({ method: 'GET' });
  });

  test('AC-2/AC-8/AC-21 aggregate response data backfills volume/brightness/rgb and flips reachable true (language mirror adopted, 20261121)', async () => {
    installChannelWith(() => AGGREGATE_OK);
    await fetchAiSettings();
    const state = readAi();
    expect(state.volume).toBe(60);
    expect(state.brightness).toBe(100);
    expect(state.rgb).toEqual({ r: 255, g: 120, b: 255 });
    expect(state.reachable).toBe(true);
    expect(state.language).toBeUndefined(); // 聚合载荷无 language 字段（未上报 = 未知态，AC-140）
    expect(getAiIgnoredCount()).toBe(0);
  });

  test('AC-9 aggregate with missing field / half rgb is discarded whole (four values unchanged, ignored count +1, reachable stays true)', async () => {
    installChannelWith(() => ({ ok: true, data: { volume: 60, brightness: 100 } })); // 缺 rgb
    await fetchAiSettings();
    expect(readAi()).toEqual({
      volume: undefined,
      brightness: undefined,
      rgb: undefined,
      language: undefined,
      reachable: true, // 服务端交互成功即可达（TBL-3.F-5），但载荷非法不回填四值
    });
    expect(getAiIgnoredCount()).toBe(1);

    installChannelWith(() => ({ ok: true, data: { volume: 60, brightness: 100, rgb: { r: 10 } } })); // rgb 缺通道
    await fetchAiSettings();
    expect(readAi().rgb).toBeUndefined();
    expect(getAiIgnoredCount()).toBe(2);
  });

  test('AC-27 non-JSON-semantic data is ignored (count +1 each) and a later valid response still applies', async () => {
    installChannelWith(() => ({ ok: true, data: 'not-an-object' as unknown as MoeCatResponse['data'] }));
    await fetchAiSettings();
    expect(readAi().volume).toBeUndefined();
    expect(getAiIgnoredCount()).toBe(1);

    installChannelWith(() => ({ ok: true, data: undefined }));
    await fetchAiSettings();
    expect(readAi().volume).toBeUndefined();
    expect(getAiIgnoredCount()).toBe(2);

    // 后续正常响应仍生效（AC-9/AC-27 收尾口径）
    installChannelWith(() => AGGREGATE_OK);
    await fetchAiSettings();
    expect(readAi().volume).toBe(60);
    expect(getAiIgnoredCount()).toBe(2);
  });

  test('AC-3/AC-23 failure response flips reachable false and keeps previous backfilled values (no retry, no invented value)', async () => {
    installChannelWith(() => AGGREGATE_OK);
    await fetchAiSettings();
    expect(readAi().reachable).toBe(true);

    installChannelWith(() => ({ ok: false, code: 'SERVER_ERROR', message: '设备离线或不可达' }));
    await fetchAiSettings();
    expect(readAi().reachable).toBe(false);
    expect(readAi().volume).toBe(60); // 屏值保持上一次回填值
    expect(readAi().brightness).toBe(100);
  });

  test('AC-19 applySettingResponse(volume) writes only volume; brightness/rgb/language keep their values', () => {
    writeFixtureState();
    applySettingResponse('volume', { volume: 66 });
    const state = readAi();
    expect(state.volume).toBe(66);
    expect(state.brightness).toBe(100);
    expect(state.rgb).toEqual({ r: 255, g: 120, b: 255 });
    expect(state.language).toBe('en');
    expect(state.reachable).toBe(true);
    expect(getAiIgnoredCount()).toBe(0);
  });

  test('AC-19 applySettingResponse(brightness) carries the device confirmed value only for brightness', () => {
    writeFixtureState();
    applySettingResponse('brightness', { brightness: 77 });
    const state = readAi();
    expect(state.brightness).toBe(77);
    expect(state.volume).toBe(60);
  });

  test('AC-8/TBL-4.F-4 applySettingResponse(rgb) requires all three channels; half rgb is not written (ignored count +1)', () => {
    writeFixtureState();
    applySettingResponse('rgb', { rgb: { r: 10, g: 20, b: 30 } });
    expect(readAi().rgb).toEqual({ r: 10, g: 20, b: 30 });

    applySettingResponse('rgb', { rgb: { r: 1 } });
    expect(readAi().rgb).toEqual({ r: 10, g: 20, b: 30 });
    expect(getAiIgnoredCount()).toBe(1);

    applySettingResponse('rgb', { rgb: { r: 1, g: 2, b: 'x' } });
    expect(readAi().rgb).toEqual({ r: 10, g: 20, b: 30 });
    expect(getAiIgnoredCount()).toBe(2);
  });

  test('AC-11 language confirmed payload writes the value; empty payload is ignored (count +1, 20261121)', () => {
    writeFixtureState();
    applySettingResponse('language', { language: 'en' });
    expect(readAi().language).toBe('en');

    applySettingResponse('language', { language: '' }); // 空串形状非法（AC-12 同口径不采纳）
    expect(readAi().language).toBe('en');
    expect(getAiIgnoredCount()).toBe(1);
  });

  test('AC-20 two consecutive settings of the same item converge to the last confirmed value', () => {
    applySettingResponse('volume', { volume: 66 });
    applySettingResponse('volume', { volume: 88 });
    expect(readAi().volume).toBe(88);
  });

  test('AC-19/AC-24 every setting-field response validates against the known field set (unknown field ignored)', () => {
    writeFixtureState();
    const before = readAi();
    expect(() => applySettingResponse('bogus' as AiSettingField, { volume: 1 })).not.toThrow();
    expect(readAi()).toEqual(before);
    expect(getAiIgnoredCount()).toBe(1);
  });

  test('AC-3 markAiUnreachable flips reachable false without touching the four values', () => {
    writeFixtureState();
    markAiUnreachable();
    expect(readAi().reachable).toBe(false);
    expect(readAi().volume).toBe(60);
  });

  test('AC-6 out-of-range numbers in responses are treated as invalid payloads (not written, count +1)', () => {
    applySettingResponse('volume', { volume: 101 });
    expect(readAi().volume).toBeUndefined();
    applySettingResponse('volume', { volume: -1 });
    expect(readAi().volume).toBeUndefined();
    applySettingResponse('rgb', { rgb: { r: 300, g: 0, b: 0 } });
    expect(readAi().rgb).toBeUndefined();
    expect(getAiIgnoredCount()).toBe(3);
  });
});

/** 预置一份「聚合回填 + 方言回显」后的四值状态，供单项应答断言用（经唯一写入口，非直喂分区） */
function writeFixtureState(): void {
  applySettingResponse('volume', { volume: 60 });
  applySettingResponse('brightness', { brightness: 100 });
  applySettingResponse('rgb', { rgb: { r: 255, g: 120, b: 255 } });
  applySettingResponse('language', { language: 'en' });
  expect(readAi().reachable).toBe(true);
}
