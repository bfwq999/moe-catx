/**
 * remind domain assembly entry (owner 20261102_moecat-remind, tasks.md T16; hop #2).
 * Idempotent: registers the single remind partition. Zero push-event registration (pull-only
 * this phase, AC-31 deferred) and zero asset registration (DEC-6 inline SVG). Copy keys take
 * effect through the static i18n registration chain (schema.ts union + locales full tables).
 * Production assembly = module load, triggered by RemindScreen's first-line './index' import.
 */
import { registerRemindSlice } from './state';

export { REMIND_SLICE_ID, REMIND_OWNER, REMIND_INITIAL, REMIND_SLICE_DECLARATION } from './state';
export { REMIND_API_PATHS } from './api';
export { REMIND_TEXT_KEYS } from './i18n-entries';

/** Assemble the remind domain (idempotent; safe to re-call after test registry resets). */
export function assembleRemind(): void {
  registerRemindSlice();
}

// Production assembly: module load runs exactly once (duplicate registration tolerated).
assembleRemind();
