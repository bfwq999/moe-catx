/**
 * T4 / push event registration unit tests (tasks.md T4; data-model.md section 6; AC-22).
 * Asserts: the component registry contains exactly state/imu/touch, each owned by
 * 20261102_moecat-home, with no fourth event name registered anywhere in the component;
 * behavioral gate check via isEventRegistered and the mechanism drop counter.
 */
import * as fs from 'fs';
import { isEventRegistered } from '../../../src/moecat/comm/registry';
import { getComm, __resetCommForTest } from '../../../src/moecat/comm/comm';
import { installSimChannel, resetAllRegistries, unmountAllTrees } from '../../helpers/it-utils';
import { assembleDevicesMirror } from '../../helpers/test-utils';
import { assembleHome } from '../../../src/moecat/home/assemble';

/** Extract registerEvent(...) literals from a source file (name + owner). */
function scanRegisterEvents(file: string): Array<{ name: string; owner: string }> {
  const source = fs.readFileSync(file, 'utf8');
  const entries: Array<{ name: string; owner: string }> = [];
  const re = /registerEvent\(\s*\{([\s\S]*?)\}\s*\)/g;
  let match: RegExpExecArray | null;
  while ((match = re.exec(source)) !== null) {
    const body = match[1];
    const name = /name:\s*['"]([^'"]+)['"]/.exec(body)?.[1];
    const owner = /owner:\s*['"]([^'"]+)['"]/.exec(body)?.[1] ?? (body.includes('owner:') ? 'HOME_SLICE_OWNER' : '');
    if (name) entries.push({ name, owner });
  }
  return entries;
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  resetAllRegistries();
  assembleHome(); // test-assembly path re-registers the three events after the reset
});

afterEach(() => {
  unmountAllTrees();
  __resetCommForTest();
  (console.warn as jest.Mock).mockRestore();
});

describe('T4 push event registration', () => {
  test('AC-22 the three events are registered and reachable through the mechanism gate', () => {
    expect(isEventRegistered('state')).toBe(true);
    expect(isEventRegistered('imu')).toBe(true);
    expect(isEventRegistered('touch')).toBe(true);
    expect(isEventRegistered('ghost')).toBe(false); // no fourth event name is registered
  });

  test('AC-22 comm/registry.ts registration rows: exactly state/imu/touch, owner = 20261102_moecat-home', () => {
    const rows = scanRegisterEvents('src/moecat/comm/registry.ts');
    expect(rows.map((r) => r.name).sort()).toEqual(['imu', 'state', 'touch']);
    expect(rows.every((r) => r.owner === '20261102_moecat-home')).toBe(true);
  });

  test('AC-22 no fourth event name in the whole component registry surface (home + comm registry)', () => {
    const names = new Set<string>();
    for (const file of ['src/moecat/comm/registry.ts', 'src/moecat/home/assemble.ts']) {
      for (const row of scanRegisterEvents(file)) {
        names.add(row.name);
      }
    }
    expect([...names].sort()).toEqual(['imu', 'state', 'touch']);
  });

  test('AC-22/AC-24 mechanism gate drops an unregistered frame while the three registered pass', async () => {
    const push = installSimChannel();
    // 20261111 归属过滤（AC-55）：已登记 state 帧还须通过归属判定（deviceId=镜像 currentId）
    // 才不计忽略——装配镜像并让帧带 deviceId，使「登记事件仍流通」判据可观察
    assembleDevicesMirror('d1');
    push.inject(JSON.stringify({ t: 'evt', n: 'ghost', s: 1, d: {} }));
    expect(getComm().getCounters().ignoredFrames).toBe(1); // unregistered -> whole frame dropped
    push.inject(JSON.stringify({ t: 'evt', n: 'state', s: 2, d: { deviceId: 'd1', battery: 50 } }));
    expect(getComm().getCounters().ignoredFrames).toBe(1); // registered events still flow
  });
});
