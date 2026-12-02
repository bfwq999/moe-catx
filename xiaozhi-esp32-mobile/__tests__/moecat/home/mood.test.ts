/**
 * T6 / MOOD tier unit tests (tasks.md T6, written before implementation; spec.md AC-9/AC-11;
 * data-model.md section 4 tier table; mobile-api.md section 2.1 signature).
 * INV-2: moodTier is the ONLY tier implementation in the component; pages and tests consume it.
 */
import { moodTier } from '../../../src/moecat/home/mood';

/** Independent test oracle: expected tier level per the confirmed boundaries 90/70/40/20. */
function expectedLevel(mood: number): string {
  if (mood >= 90) return 'happy';
  if (mood >= 70) return 'good';
  if (mood >= 40) return 'calm';
  if (mood >= 20) return 'low';
  return 'miss';
}

describe('T6 MOOD tier', () => {
  // AC-9: the ten boundary points map to miss x2 / low x2 / calm x2 / good x2 / happy x2
  test.each([
    [0, 'miss'],
    [19, 'miss'],
    [20, 'low'],
    [39, 'low'],
    [40, 'calm'],
    [69, 'calm'],
    [70, 'good'],
    [89, 'good'],
    [90, 'happy'],
    [100, 'happy'],
  ])('AC-9 boundary point mood=%i -> tier %s', (mood, level) => {
    expect(moodTier(mood).level).toBe(level);
  });

  test('AC-9 five tiers are mutually exclusive and jointly exhaustive over [0,100] (full scan)', () => {
    const levels = ['happy', 'good', 'calm', 'low', 'miss'];
    const seen = new Set<string>();
    for (let mood = 0; mood <= 100; mood += 1) {
      const tier = moodTier(mood);
      expect(levels).toContain(tier.level); // no sixth tier, no undefined
      expect(tier.level).toBe(expectedLevel(mood)); // matches the confirmed boundary rule
      seen.add(tier.level);
    }
    expect(seen.size).toBe(5); // all five tiers reachable
  });

  // AC-11: the tier -> usage-key mapping matches the data-model section 4 table row by row
  // (2026-11-07 按原型重做：colorKey 语义色 → gradientKey home 组档位渐变)
  test('AC-11 tier four usage keys match the data-model section 4 mapping table', () => {
    const cases: Array<[number, string, string, string, string, string]> = [
      // mood, level, labelKey, tipKey, faceId, gradientKey
      [95, 'happy', 'home.mood.label.happy', 'home.mood.tip.happy', 'home.mood.face.happy', 'moodHappy'],
      [75, 'good', 'home.mood.label.good', 'home.mood.tip.good', 'home.mood.face.good', 'moodGood'],
      [50, 'calm', 'home.mood.label.calm', 'home.mood.tip.calm', 'home.mood.face.calm', 'moodCalm'],
      [30, 'low', 'home.mood.label.low', 'home.mood.tip.low', 'home.mood.face.low', 'moodLow'],
      [5, 'miss', 'home.mood.label.miss', 'home.mood.tip.miss', 'home.mood.face.miss', 'moodMiss'],
    ];
    for (const [mood, level, labelKey, tipKey, faceId, gradientKey] of cases) {
      const tier = moodTier(mood);
      expect(tier.level).toBe(level);
      expect(tier.labelKey).toBe(labelKey);
      expect(tier.tipKey).toBe(tipKey);
      expect(tier.faceId).toBe(faceId);
      expect(tier.gradientKey).toBe(gradientKey);
    }
  });

  test('AC-9/INV-2 purity: same input yields an equal output object, no global state drift', () => {
    expect(moodTier(85)).toEqual(moodTier(85));
    const first = moodTier(85);
    moodTier(10);
    expect(moodTier(85)).toEqual(first);
  });
});
