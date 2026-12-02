/**
 * IT-2 RemindTextTokenIT (owner 20261102_moecat-remind, tasks.md T17; integration-test.md IP-2).
 * Static + render chain: REMIND_TEXT_KEYS -> i18n schema union -> locales/{zh,en} tables ->
 * useText() into controls; theme/schema -> values -> tokens -> StyleSheet. Real i18n
 * registration and real setLanguage() (no t() replacement); real tokens table (no trim).
 * Assertions (6): ledger keys registered, both locales complete, rendered copy equals the
 * zh table, real setLanguage('en') switches without key fallback, static scans hit 0, and
 * the nine DM-5 geometry values match tokens.remind.layout.
 */
import * as fs from 'fs';
import * as path from 'path';
import { REMIND_TEXT_KEYS } from '../../../src/moecat/remind/i18n-entries';
import { localeValue } from '../../../src/moecat/i18n/locales/register';
import { registerLanguageSlice, setLanguage, getLanguage } from '../../../src/moecat/i18n';
import { assembleRemind } from '../../../src/moecat/remind/index';
import { tokens } from '../../../src/moecat/theme/tokens';
import { resetAllRegistries, hostTexts, act, mountApp, unmountAllTrees } from '../../helpers/it-utils';

/* eslint-disable @typescript-eslint/no-explicit-any */

/** Ledger R-1~R-31 keys (mobile-ui.md copy ledger; the weekday chips are the documented supplement). */
const LEDGER_KEYS = [
  'remind.back.a11y',
  'remind.title',
  'remind.tab.a11y',
  'remind.tab.alarm',
  'remind.tab.pomo',
  'remind.tab.custom',
  'remind.alarm.sub',
  'remind.alarm.switch.a11y',
  'remind.alarm.add',
  'remind.alarm.hint',
  'remind.pomo.phase.focus',
  'remind.pomo.phase.rest',
  'remind.pomo.round',
  'remind.pomo.focus',
  'remind.pomo.rest',
  'remind.pomo.minutes',
  'remind.pomo.reset',
  'remind.pomo.start',
  'remind.pomo.pause',
  'remind.pomo.hint',
  'remind.reminder.sub',
  'remind.reminder.subDays',
  'remind.reminder.switch.a11y',
  'remind.reminder.add',
  'remind.reminder.hint',
  'remind.repeat.single',
  'remind.repeat.weekday',
  'remind.repeat.weekend',
  'remind.repeat.daily',
  'remind.repeat.custom',
  'remind.sound.meow',
  'remind.sound.bird',
  'remind.form.time',
  'remind.form.repeat',
  'remind.form.sound',
  'remind.form.label',
  'remind.form.title',
  'remind.form.content',
  'remind.form.interval',
  'remind.form.start',
  'remind.form.end',
  'remind.form.days',
  'remind.form.enabled',
  'remind.form.save',
  'remind.form.cancel',
  'remind.form.delete',
  'remind.form.confirm',
  'remind.form.invalid',
  'remind.empty.alarm',
  'remind.empty.reminder',
  'remind.error.generic',
  'remind.error.unauthorized',
  'remind.retry',
  'remind.offline',
  'remind.alarm.limit',
];

const LIST_PAYLOAD = {
  alarms: [],
  reminders: [],
  pomodoro: { focusMinutes: 25, restMinutes: 5, rounds: 4 },
  deviceOnline: true,
};

const REMIND_DIR = path.resolve(process.cwd(), 'src/moecat/remind');

function listSourceFiles(): string[] {
  const out: string[] = [];
  const walk = (dir: string): void => {
    for (const name of fs.readdirSync(dir)) {
      const full = path.join(dir, name);
      if (fs.statSync(full).isDirectory()) {
        walk(full);
      } else if (/\.tsx?$/.test(name)) {
        out.push(full);
      }
    }
  };
  walk(REMIND_DIR);
  return out.sort();
}

function stripComments(text: string): string {
  return text
    .replace(/\/\*[\s\S]*?\*\//g, '')
    .replace(/(^|[^:])\/\/[^\n]*/g, '$1');
}

/** Keys whose zh values must be visible in the default alarm-tab view. */
const DEFAULT_VIEW_KEYS = [
  'remind.title',
  'remind.tab.alarm',
  'remind.tab.pomo',
  'remind.tab.custom',
  'remind.alarm.add',
  'remind.alarm.hint',
  'remind.empty.alarm',
] as const;

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerLanguageSlice();
  setLanguage('zh');
  assembleRemind();
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore?.();
  (console.error as jest.Mock).mockRestore?.();
});

describe('IP-2 RemindTextTokenIT', () => {
  test('IP-2① every ledger key (R-1~R-31) is registered in REMIND_TEXT_KEYS', () => {
    const registered = new Set<string>(REMIND_TEXT_KEYS);
    const missing = LEDGER_KEYS.filter((key) => !registered.has(key));
    expect(missing).toEqual([]);
  });

  test('IP-2② both locale tables cover every registered key (missing-key count 0)', () => {
    for (const key of REMIND_TEXT_KEYS) {
      expect({ key, zh: localeValue('zh', key), en: localeValue('en', key) }).toEqual({
        key,
        zh: expect.any(String),
        en: expect.any(String),
      });
    }
  });

  test('IP-2③ the rendered tree shows exactly the zh table values for the default view', async () => {
    // eslint-disable-next-line @typescript-eslint/no-var-requires
    const { registerSimResponder } = require('../../../src/moecat/comm/channel/sim') as typeof import('../../../src/moecat/comm/channel/sim');
    registerSimResponder(() => ({ ok: true, code: 'OK', message: '', data: LIST_PAYLOAD }));
    const root = await mountApp();
    const meTab = root.root.findAll(
      (n: any) => n.props?.accessibilityLabel === '底部导航-我的' && typeof n.props?.onPress === 'function',
    )[0];
    await act(async () => {
      meTab.props.onPress();
      await new Promise((resolve) => setTimeout(resolve, 60));
    });
    const remindRow = root.root.findAll((n: any) => n.props?.testID === 'me-row-remind' && typeof n.props?.onPress === 'function')[0];
    await act(async () => {
      remindRow.props.onPress();
      await new Promise((resolve) => setTimeout(resolve, 300));
    });
    const texts = hostTexts(root);
    for (const key of DEFAULT_VIEW_KEYS) {
      expect({ key, value: localeValue('zh', key), rendered: texts.includes(localeValue('zh', key) ?? '') }).toEqual({
        key,
        value: expect.any(String),
        rendered: true,
      });
    }
    registerSimResponder(null);
  });

  test('IP-2④ real setLanguage(en) switches the copy wholesale with zero key-name fallback', async () => {
    // eslint-disable-next-line @typescript-eslint/no-var-requires
    const { registerSimResponder } = require('../../../src/moecat/comm/channel/sim') as typeof import('../../../src/moecat/comm/channel/sim');
    registerSimResponder(() => ({ ok: true, code: 'OK', message: '', data: LIST_PAYLOAD }));
    const root = await mountApp();
    const meTab = root.root.findAll(
      (n: any) => n.props?.accessibilityLabel === '底部导航-我的' && typeof n.props?.onPress === 'function',
    )[0];
    await act(async () => {
      meTab.props.onPress();
      await new Promise((resolve) => setTimeout(resolve, 60));
    });
    const remindRow = root.root.findAll((n: any) => n.props?.testID === 'me-row-remind' && typeof n.props?.onPress === 'function')[0];
    await act(async () => {
      remindRow.props.onPress();
      await new Promise((resolve) => setTimeout(resolve, 300));
    });
    expect(getLanguage()).toBe('zh');
    await act(async () => {
      setLanguage('en'); // real setLanguage writes the language partition (AC-38 re-render)
      await new Promise((resolve) => setTimeout(resolve, 80));
    });
    expect(getLanguage()).toBe('en');
    const texts = hostTexts(root);
    expect(texts).toContain(localeValue('en', 'remind.title')); // 'Reminders'
    expect(texts).toContain(localeValue('en', 'remind.tab.alarm')); // 'Alarms'
    expect(texts).toContain(localeValue('en', 'remind.alarm.add')); // 'Add alarm'
    expect(texts).not.toContain(localeValue('zh', 'remind.title')); // zh copy gone
    const keyFallback = texts.filter((t) => t.includes('remind.'));
    expect(keyFallback).toEqual([]); // no raw key names leaked to the UI
    registerSimResponder(null);
  });

  test('IP-2⑤ static scan of the page directory: zero Chinese copy literals and zero color literals', () => {
    const files = listSourceFiles();
    expect(files.length).toBeGreaterThan(0);
    for (const file of files) {
      const text = stripComments(fs.readFileSync(file, 'utf8'));
      const chinese = text.match(/[\u4e00-\u9fff]/g) ?? [];
      const hex = text.match(/#[0-9a-fA-F]{3,8}\b/g) ?? [];
      const rgba = text.match(/rgba?\s*\(/g) ?? [];
      expect({ file: path.relative(process.cwd(), file), hits: [...chinese, ...hex, ...rgba] }).toEqual({
        file: path.relative(process.cwd(), file),
        hits: [],
      });
    }
  });

  test('IP-2⑥ geometry tokens match the nine DM-5 values (tab 46 / top 176 / inset 16 / radius 20 / rows 80·76 / switch 52x32 / ring 210)', () => {
    const L = tokens.remind.layout;
    expect(L).toEqual({
      tabHeight: 46,
      contentTop: 176,
      inset: 16,
      cardRadius: 20,
      alarmRow: 80,
      reminderRow: 76,
      switchWidth: 52,
      switchHeight: 32,
      ring: 210,
    });
    // token domain group completeness (DM-5 key groups)
    for (const key of [
      'cardGradient', 'cardBorder', 'tabBar', 'tabBorder', 'tabActiveGradient',
      'switchOnGradient', 'switchOffBg', 'switchKnob',
      'pomoTrack', 'pomoProgress', 'pomoPhase',
      'primaryGradient', 'primaryShadow', 'addBorder', 'addText',
      'iconWater', 'iconSedentary', 'iconWaterBg', 'iconSedentaryBg', 'layout',
    ]) {
      expect((tokens.remind as Record<string, unknown>)[key]).toBeDefined();
    }
  });
});
