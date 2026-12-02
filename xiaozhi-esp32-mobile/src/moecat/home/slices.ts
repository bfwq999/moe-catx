/**
 * home partition registration (owner 20261102_moecat-home, tasks.md T1 / mobile-api.md section 1.2).
 * Carries the device-event feed (event bar) only. Write access is exclusive to home/events.ts
 * (DEC-3); pages and other components are read-only. persist:'none' (CHK-4: session-scoped feed,
 * cold start resets to the empty state, design.md conclusion 9).
 * Duplicate registration fails fast via the mechanism-level registerSlice error (AC-28 style).
 */
import { registerSlice } from '../store/store';

/** Owner requirement id used for every registration row of this component. */
export const HOME_SLICE_OWNER = '20261102_moecat-home';

/** Partition id of the home event feed. */
export const HOME_SLICE_ID = 'home';

/** One event-bar item mapped from an imu/touch push frame (data-model.md section 2.1). */
export interface HomeEventItem {
  /** Unique item id (push frame sequence number), used as render key. */
  id: string;
  /** Item kind: device picked/shaken (imu) or user tapping the terminal device (touch). */
  kind: 'imu' | 'touch';
  /** Copy key from the home.event.* domain; pages render via t(textKey, params). */
  textKey: string;
  /** Interpolation params; absent means {} (CHK-3 minimal payload). */
  params?: Record<string, string>;
  /** Local frame-arrival timestamp (Date.now()); UI formats it as HH:MM (CHK-4). */
  at: number;
}

/** home partition state shape. */
export interface HomeSliceState {
  events: HomeEventItem[];
}

/** Register the home partition. Calling twice throws (mechanism fail-fast on duplicate id). */
export function registerHomeSlices(): void {
  registerSlice({
    id: HOME_SLICE_ID,
    initial: { events: [] as HomeEventItem[] },
    // merge: default shallow field merge (mechanism defaultMerge) per data-model.md section 2
    persist: 'none',
    owner: HOME_SLICE_OWNER,
  });
}
