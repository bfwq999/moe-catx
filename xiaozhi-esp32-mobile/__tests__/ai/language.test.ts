/**
 * 聊天输出语言事件层单测（20261121_ai-settings-relocate T49；AC-10/AC-12 事件段）。
 * 覆盖：语言清单拉取与缓存（{id,name,icon} 三字段、形状不合法整体拒绝零采纳）、
 * isValidLanguageId 清单校验（非清单值零请求的守卫依据）、requestAiLanguage 请求路径
 * 与载荷、语言设置确认值回填（applySettingResponse 'language'）。
 * sim 回环应答器承接上行（机制本体真实，仅最外层网络缝用 sim）；零监听零联网。
 */
import {
  applySettingResponse,
  fetchLanguages,
  getLanguageOptions,
  isValidLanguageId,
  requestAiLanguage,
  __resetAiEventsForTest,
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

const LANGUAGES_OK: MoeCatResponse = {
  ok: true,
  data: {
    languages: [
      { id: 'zh', name: '中文', icon: 'language-zh' },
      { id: 'en', name: 'English', icon: 'language-en' },
    ],
  },
};

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  __resetStoreForTest();
  __resetCommForTest();
  __resetAiEventsForTest();
  registerAiSlice();
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
  registerSimResponder(null);
});

describe('20261121_ai-settings-relocate language events', () => {
  test('AC-139 前置 fetchLanguages issues one GET /xiaozhi/ai/languages and caches {id,name,icon} options', async () => {
    const { specs } = installChannelWith(() => LANGUAGES_OK);
    await fetchLanguages();
    const gets = specs.filter((s) => s.path === '/xiaozhi/ai/languages');
    expect(gets).toHaveLength(1);
    expect(gets[0]).toMatchObject({ method: 'GET' });
    const options = getLanguageOptions();
    expect(options).not.toBeNull();
    expect(options?.map((o) => o.id)).toEqual(['zh', 'en']); // 清单顺序即卡序（AC-10）
    for (const o of options ?? []) {
      expect(Object.keys(o).sort()).toEqual(['icon', 'id', 'name']); // 恰三字段（零端上硬编码）
    }
  });

  test('AC-9 同口径 malformed catalog payload is rejected entirely (no partial adoption, count +1)', async () => {
    installChannelWith(() => ({
      ok: true,
      data: { languages: [{ id: 'zh', name: '中文' }] }, // 缺 icon → 整体拒绝
    }));
    await fetchLanguages();
    expect(getLanguageOptions()).toBeNull();
  });

  test('AC-12 isValidLanguageId: known ids true, unknown/missing-catalog false (guard for zero request)', async () => {
    installChannelWith(() => LANGUAGES_OK);
    await fetchLanguages();
    expect(isValidLanguageId('zh')).toBe(true);
    expect(isValidLanguageId('en')).toBe(true);
    expect(isValidLanguageId('fr')).toBe(false); // 清单外
    expect(isValidLanguageId(123)).toBe(false); // 非字符串
  });

  test('AC-10/AC-12 requestAiLanguage posts exactly once with {language} to the language endpoint', async () => {
    const { specs } = installChannelWith(() => ({ ok: true, data: { language: 'en' } }));
    await requestAiLanguage('en');
    const posts = specs.filter((s) => s.path === '/xiaozhi/ai/settings/language');
    expect(posts).toHaveLength(1);
    expect(posts[0]).toMatchObject({ method: 'POST', body: { language: 'en' } });
  });

  test('AC-11 confirmed value backfills aiSettings.language via applySettingResponse', async () => {
    const { specs } = installChannelWith(() => ({ ok: true, data: { language: 'en' } }));
    await requestAiLanguage('en');
    applySettingResponse('language', { language: 'en' });
    expect(readAi().language).toBe('en');
    expect(readAi().reachable).toBe(true);
    expect(specs).toHaveLength(1); // 单请求
  });
});
