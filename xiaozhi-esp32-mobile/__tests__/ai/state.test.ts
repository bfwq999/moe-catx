/**
 * aiSettings 分区登记模块单测（owner 20261102_moecat-ai，tasks.md T4；data-model.md TBL-3）。
 * 覆盖：分区注册（id 'aiSettings' / initial 五字段 / persist 'none' / owner）、唯一写入口 writeAiSettings
 * （浅合并）、未注册写拒绝（CHK-10③）。
 */
import * as fs from 'fs';
import {
  AI_OWNER,
  AI_SETTINGS_INITIAL,
  AI_SLICE_ID,
  registerAiSlice,
  writeAiSettings,
  type AiSettingsState,
} from '../../src/moecat/ai/state';
import { store, __resetStoreForTest } from '../../src/moecat/store/store';

function readAi(): AiSettingsState {
  return store.read<AiSettingsState>(AI_SLICE_ID);
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  __resetStoreForTest();
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
});

describe('20261102_moecat-ai state module', () => {
  test('AC-18/TBL-3 partition registers as aiSettings with unknown initial values and reachable=false, persist none, owner 20261102_moecat-ai', () => {
    registerAiSlice();
    // 初值 = TBL-3 全五字段「未知态」（undefined 即未知，不以 0 / 出厂默认冒充，AC-21/AC-23）
    expect(readAi()).toEqual({
      volume: undefined,
      brightness: undefined,
      rgb: undefined,
      dialect: undefined,
      reachable: false,
    });
    expect(AI_SETTINGS_INITIAL).toEqual(readAi());
    expect(AI_SLICE_ID).toBe('aiSettings');
    expect(AI_OWNER).toBe('20261102_moecat-ai');
    // persist 'none'（运行期内存分区，冷启动为未知）/ owner 登记在注册行（源码单点核对）
    const source = fs.readFileSync('src/moecat/ai/state.ts', 'utf8');
    expect(source).toContain("owner: AI_OWNER");
    expect(source).toContain("persist: 'none'");
  });

  test('T5 registerAiSlice is idempotent (duplicate registration tolerated)', () => {
    expect(() => {
      registerAiSlice();
      registerAiSlice();
    }).not.toThrow();
    expect(readAi()).toEqual(AI_SETTINGS_INITIAL);
  });

  test('TBL-3 writeAiSettings is the unique write entry and merges shallowly (untouched fields keep identity)', () => {
    registerAiSlice();
    writeAiSettings({ volume: 30 });
    expect(readAi().volume).toBe(30);
    expect(readAi().brightness).toBeUndefined(); // 未带字段保持原值（浅合并）
    expect(readAi().reachable).toBe(false);
    const rgb = { r: 1, g: 2, b: 3 };
    writeAiSettings({ rgb });
    expect(readAi().rgb).toEqual({ r: 1, g: 2, b: 3 });
    expect(readAi().rgb).toBe(rgb); // 浅合并：未触及字段引用不变
    writeAiSettings({ brightness: 80, reachable: true });
    expect(readAi().brightness).toBe(80);
    expect(readAi().reachable).toBe(true);
    expect(readAi().volume).toBe(30); // 其余项保持
  });

  test('CHK-10③ write to unregistered partition is rejected (no throw, partition still missing)', () => {
    // 复位后未注册：唯一写入口拒绝写入并留记录，读分区仍抛机制领域错误
    expect(() => writeAiSettings({ volume: 30 })).not.toThrow();
    expect(() => store.read(AI_SLICE_ID)).toThrow();
  });
});
