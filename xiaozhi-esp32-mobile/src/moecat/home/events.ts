/**
 * Event-bar carrier module (owner 20261102_moecat-home, tasks.md T5 / mobile-api.md section 2.2, DEC-3).
 * Registration/assembly-side module (NOT a page): it is allowed to know PushFrame here; pages stay
 * frame-agnostic (INV-4 / S-3 exempts this file). Sole writer of the home partition (AC-15 boundary:
 * device partition is written by the mechanism comm layer, home partition by this module only).
 * Only registered 'imu' | 'touch' frames reach the listener (unregistered frames are dropped
 * upstream by the mechanism gate, AC-24/AC-30); 'state' frames never enter this module.
 */
import { store } from '../store/store';
import type { MoeCatComm, PushFrame } from '../comm/types';
import type { HomeEventItem, HomeSliceState } from './slices';

/** Feed capacity: newest first, oldest trimmed (CHK-4 finalized: 5). */
export const HOME_EVENT_CAPACITY = 5;

/** Map a frame to its copy key per data-model.md section 5; returns null for non-event frames. */
function eventTextKey(frame: PushFrame): string | null {
  if (frame.n === 'touch') {
    return 'home.event.touch';
  }
  if (frame.n === 'imu') {
    const action = frame.d?.action;
    if (action === 'picked') return 'home.event.imu.picked';
    if (action === 'shaken') return 'home.event.imu.shaken';
    return 'home.event.imu.default';
  }
  return null;
}

/**
 * Start collecting imu/touch frames into the home partition feed.
 * Returns the unsubscribe function (assembly re-hangs the collector by unsubscribing first).
 */
export function startHomeEventCollector(comm: MoeCatComm): () => void {
  return comm.subscribe((frame: PushFrame) => {
    // state frames are consumed via the device partition by the mechanism layer, not here
    if (frame.n !== 'touch' && frame.n !== 'imu') {
      return;
    }
    const textKey = eventTextKey(frame);
    if (!textKey) {
      return;
    }
    const item: HomeEventItem = {
      id: `${frame.s}`,
      kind: frame.n === 'touch' ? 'touch' : 'imu',
      textKey,
      at: Date.now(),
    };
    let previous: HomeEventItem[] = [];
    try {
      const current = store.read<HomeSliceState>('home');
      if (current && Array.isArray(current.events)) {
        previous = current.events;
      }
    } catch {
      // partition not registered (assembly guarantees it; tolerate defensively, write below is a no-op)
      previous = [];
    }
    // Sole home-partition write entry (AC-15 / S-4 static gate counts exactly this one call),
    // newest first, capacity trim from the tail (AC-19/AC-20)
    store.write('home', { events: [item, ...previous].slice(0, HOME_EVENT_CAPACITY) });
  });
}
