/**
 * T2 / home.* text key registry unit tests (tasks.md T2; data-model.md section 8; AC-5/AC-21).
 * Asserts: the key list is exactly the data-model section 8 table (30 keys), and both registered
 * languages (zh + en, CHK-4) resolve every key through the unified accessor (fallback-to-keyname
 * would mean a missing translation, so t(key) !== key proves coverage).
 */
import { HOME_TEXT_KEYS } from '../../../src/moecat/home/i18n-entries';
import { t, setLanguage, getLanguage, DEFAULT_LANGUAGE } from '../../../src/moecat/i18n/index';
import '../../../src/moecat/i18n/locales/zh';
import '../../../src/moecat/i18n/locales/en';

/** The data-model.md section 8 key table (test oracle, kept in sync with the spec; 2026-11-07 按原型重做扩表). */
const EXPECTED_KEYS: string[] = [
  'home.status.online',
  'home.status.offline',
  'home.status.charging',
  'home.status.unbound',
  'home.status.disconnected',
  'home.status.battery.unknown',
  'home.brand.title',
  'home.brand.x',
  'home.greeting.name',
  'home.greeting.sub',
  'home.bound.title',
  'home.bound.add',
  'home.bound.add.title',
  'home.bound.add.hint',
  'home.mood.label.happy',
  'home.mood.label.good',
  'home.mood.label.calm',
  'home.mood.label.low',
  'home.mood.label.miss',
  'home.mood.tip.happy',
  'home.mood.tip.good',
  'home.mood.tip.calm',
  'home.mood.tip.low',
  'home.mood.tip.miss',
  'home.mood.unknown',
  'home.mood.title',
  'home.hint.interact',
  'home.entry.expr',
  'home.entry.expr.sub',
  'home.entry.watch',
  'home.entry.watch.sub',
  'home.event.touch',
  'home.event.imu.picked',
  'home.event.imu.shaken',
  'home.event.imu.default',
  'home.event.empty',
  'home.offline.title',
  'home.offline.repair',
  'home.offline.reconnect',
  'home.offline.reconnecting',
  'home.offline.check.title',
  'home.offline.check.item1',
  'home.offline.check.item2',
  'home.offline.check.item3',
  'home.battery.low',
  'home.battery.low.desc',
];

describe('T2 home text key registry', () => {
  test('AC-5/AC-21 HOME_TEXT_KEYS equals the data-model section 8 table exactly (no more, no less)', () => {
    expect([...HOME_TEXT_KEYS].sort()).toEqual([...EXPECTED_KEYS].sort());
    expect(HOME_TEXT_KEYS).toHaveLength(46);
  });

  test('AC-5/AC-21 zh table resolves every home.* key via t() (fallback-to-keyname count 0)', () => {
    setLanguage(DEFAULT_LANGUAGE); // zh
    for (const key of HOME_TEXT_KEYS) {
      expect(t(key)).not.toBe(key); // key-name fallback would mean the key is missing
    }
  });

  test('AC-5/AC-21 en table resolves every home.* key and zh/en differ in value (same key, translated)', () => {
    setLanguage('en');
    expect(getLanguage()).toBe('en');
    for (const key of HOME_TEXT_KEYS) {
      expect(t(key)).not.toBe(key);
    }
    setLanguage(DEFAULT_LANGUAGE);
    expect(t('home.hint.interact')).not.toBe(t2en('home.hint.interact'));
  });
});

/** Fetch the en value for comparison without disturbing the current-language assertions above. */
function t2en(key: string): string {
  setLanguage('en');
  const value = t(key as Parameters<typeof t>[0]);
  setLanguage(DEFAULT_LANGUAGE);
  return value;
}
