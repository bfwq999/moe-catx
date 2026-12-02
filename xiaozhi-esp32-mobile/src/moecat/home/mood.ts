/**
 * MOOD tier pure function (owner 20261102_moecat-home, tasks.md T7 / mobile-api.md section 2.1, DEC-1).
 * The single tier implementation in the whole component (INV-2): label / tip / face / color all
 * consume MoodTier from here. Boundaries 90/70/40/20 are lower-bound closed intervals; the five
 * tiers are mutually exclusive and jointly exhaustive over [0,100] (AC-9).
 * Side-effect free, no global state; the caller clamps out-of-range values at the presentation
 * layer (single point in HomeScreen) and must not call this for unknown values.
 */

export type MoodLevel = 'happy' | 'good' | 'calm' | 'low' | 'miss';

export interface MoodTier {
  level: MoodLevel;
  labelKey: string;
  tipKey: string;
  faceId: string;
  /** Tier gradient token usage key (home group of theme/values.ts), consumed at render time. */
  gradientKey: string;
}

/** Tier table (data-model.md section 4; gradientKey is a token usage key, values stay in the home group of the theme table). */
const TIERS: ReadonlyArray<{ min: number; level: MoodLevel; labelKey: string; tipKey: string; faceId: string; gradientKey: string }> = [
  { min: 90, level: 'happy', labelKey: 'home.mood.label.happy', tipKey: 'home.mood.tip.happy', faceId: 'home.mood.face.happy', gradientKey: 'moodHappy' },
  { min: 70, level: 'good', labelKey: 'home.mood.label.good', tipKey: 'home.mood.tip.good', faceId: 'home.mood.face.good', gradientKey: 'moodGood' },
  { min: 40, level: 'calm', labelKey: 'home.mood.label.calm', tipKey: 'home.mood.tip.calm', faceId: 'home.mood.face.calm', gradientKey: 'moodCalm' },
  { min: 20, level: 'low', labelKey: 'home.mood.label.low', tipKey: 'home.mood.tip.low', faceId: 'home.mood.face.low', gradientKey: 'moodLow' },
  { min: 0, level: 'miss', labelKey: 'home.mood.label.miss', tipKey: 'home.mood.tip.miss', faceId: 'home.mood.face.miss', gradientKey: 'moodMiss' },
];

/** Mood value -> tier. Input must already be clamped to [0,100] by the presentation layer. */
export function moodTier(mood: number): MoodTier {
  const tier = TIERS.find((entry) => mood >= entry.min) ?? TIERS[TIERS.length - 1];
  return { level: tier.level, labelKey: tier.labelKey, tipKey: tier.tipKey, faceId: tier.faceId, gradientKey: tier.gradientKey };
}
