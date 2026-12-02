/**
 * 令牌再导出层：只 re-export，出现任何字面量即违规（AC-12）。
 * 页面一律从这里取令牌键（AC-10/INV-4）。
 */
import type { MoeCatTokenSchema } from './schema';
import { themeValues } from './values';

export type { MoeCatTokenSchema, MoeCatTokenKey, ColorValue, GradientValue } from './schema';
export const tokens: MoeCatTokenSchema = themeValues;
