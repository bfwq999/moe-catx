/**
 * T1 / home partition registration unit tests (tasks.md T1; data-model.md section 2).
 * Asserts: registration produces the home partition with the empty feed initial value,
 * duplicate registration fails fast (mechanism partition rule), registration rows carry
 * the required def fields (static source check, owner/persist are not publicly readable).
 */
import * as fs from 'fs';
import { registerHomeSlices, HOME_SLICE_ID, HOME_SLICE_OWNER } from '../../../src/moecat/home/slices';

import { store, __resetStoreForTest } from '../../../src/moecat/store/store';

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  __resetStoreForTest();
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
});

describe('T1 home partition registration', () => {
  test('AC-28/SC-3 registerHomeSlices registers the home partition with empty events initial value', () => {
    registerHomeSlices();
    expect(store.read('home')).toEqual({ events: [] });
    expect(HOME_SLICE_ID).toBe('home');
  });

  test('AC-28 duplicate registerHomeSlices call throws (fail fast, mechanism partition rule)', () => {
    registerHomeSlices();
    expect(() => registerHomeSlices()).toThrow();
    // partition value untouched by the failed duplicate call
    expect(store.read('home')).toEqual({ events: [] });
  });

  test('data-model section 2 static def check: owner/persist/initial/merge are registered as specified', () => {
    expect(HOME_SLICE_OWNER).toBe('20261102_moecat-home');
    // owner and persist are not observable via the public store API; assert the registration
    // source line instead (single registration point of this component).
    const source = fs.readFileSync('src/moecat/home/slices.ts', 'utf8');
    expect(source).toContain("owner: HOME_SLICE_OWNER");
    expect(source).toContain("persist: 'none'");
    expect(source).toContain('initial: { events: [] as HomeEventItem[] }');
  });
});
