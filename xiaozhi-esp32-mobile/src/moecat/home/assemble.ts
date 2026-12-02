/**
 * Home assembly (owner 20261102_moecat-home, tasks.md T5 / mobile-api.md section 3 orchestration 1).
 * Order-fixed, idempotent: register the home partition (if missing) -> register the three push
 * events (state/imu/touch, if missing) -> re-hang the event collector (unsubscribe old first,
 * because test resets wipe comm subscriptions). Runs once at module load as the production
 * assembly (imported by src/moecat/index.ts, before any screen mounts).
 * NOTE: src/moecat/nav/registry.ts imports HomeScreen from this directory, so the module load
 * order that reaches nav/registry first (production path via src/moecat/index.ts) is required.
 */
import { getComm } from '../comm/comm';
import { isEventRegistered, registerEvent } from '../comm/registry';
// Asset registration rows load with the assembly so asset(id) resolves at runtime
// (registry.entries.ts is the registration place; without this import its rows never load).
import '../assets/registry.entries';
import { registerHomeSlices, HOME_SLICE_OWNER } from './slices';
import { startHomeEventCollector } from './events';

// Loose development-time payload descriptions (data-model.md section 6; CHK-3 minimal payloads)
const HOME_EVENT_PARAMS: Record<string, unknown> = {
  state: { online: 'boolean?', battery: 'number 0-100?', charging: 'boolean?', mood: 'number 0-100?', bound: 'boolean?' },
  imu: { action: "'picked' | 'shaken' | (absent)" },
  touch: {},
};

let stopCollector: (() => void) | null = null;

/** Assemble the home partition, event registrations and the event-bar collector (idempotent). */
export function assembleHome(): void {
  // 1) partition: register when missing. registerSlice throws on duplicate (fail fast); the
  // catch here is the idempotency layer of THIS assembly entry (a direct duplicate call to
  // registerHomeSlices still throws to its caller). Probing via store.read would emit a
  // dev warning on every cold start, so registration is attempted optimistically instead.
  try {
    registerHomeSlices();
  } catch {
    // already registered (production reload or test re-assembly) — tolerated
  }
  // 2) event registrations: re-register after test resets; production lines live in comm/registry.ts
  for (const name of ['state', 'imu', 'touch']) {
    if (!isEventRegistered(name)) {
      registerEvent({ name, params: HOME_EVENT_PARAMS[name], owner: HOME_SLICE_OWNER });
    }
  }
  // 3) collector: unsubscribe the old one first, then subscribe on the current comm port
  if (stopCollector) {
    stopCollector();
    stopCollector = null;
  }
  stopCollector = startHomeEventCollector(getComm());
}

// Production assembly: exactly one call at module load.
assembleHome();
