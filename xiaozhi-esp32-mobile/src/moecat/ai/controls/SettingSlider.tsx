/**
 * 设置卡滑块控件（owner 20261102_moecat-ai；视觉真源 = 原型 AI.dc.html 三组滑块卡）。
 * UI-CHA-08（2026-11-07 用户验收拍板「按推荐全量对齐」）：卡片几何 / 字号 / 渐变 thumb / 刻度行逐项对齐原型；
 * 手势改取触点相对轨道的局部坐标（旧实现误用 gestureState.x0 屏幕绝对坐标，一碰即跳上界），
 * thumb 按原型 calc(v% - v*0.22px) 等价式定位，首尾完整留在轨道内。
 * 卡式横排：图标圆 46 + 标题/副标题 96 + 滑块（渐变填充 + 发光 thumb + 刻度行）+ 右侧数值 38。
 * 音量 / 亮度 / 氛围灯三卡复用；零网络调用零分区写；色值全令牌、文案由屏层传入。
 * 交互：PanResponder 自绘拖动（确认后回调 onChange，取整到 step、不越界）+ 无障碍 adjustable 步进动作
 * （increment/decrement/set，set 携带原始目标值由控件夹紧）。
 * value === undefined 未知态：隐藏填充与 thumb（AC-21/AC-23），数值槽呈 unknownText；
 * disabled 只读态：整卡降透明度 + accessibilityState + pointerEvents 三重呈现，零状态文案（AC-3/AC-23）。
 */
import React, { useEffect, useMemo, useRef, useState } from 'react';
import { PanResponder, StyleSheet, Text, View } from 'react-native';
import type { GestureResponderEvent, LayoutChangeEvent } from 'react-native';
import Svg, { Circle, Defs, LinearGradient, RadialGradient, Rect, Stop } from 'react-native-svg';
import { tokens } from '../../theme/tokens';

/** 原型几何 / 字号（本模块内别名，取值仍以 theme/values.ts 为唯一出处） */
const L = tokens.ai.layout;
const F = tokens.ai.font;

/** 无障碍动作事件（set 为本控件登记的自定义动作，携带原始目标值） */
export interface AiSliderActionEvent {
  nativeEvent: {
    actionName: string;
    value?: number;
  };
}

export interface SettingSliderProps {
  /** 卡头图标（屏层传入的 SVG 复刻件） */
  icon: React.ReactElement;
  /** 标题（屏层经 t() 传入） */
  title: string;
  /** 副标题（屏层经 t() 传入） */
  subtitle: string;
  /** 当前值；undefined = 未知态 */
  value: number | undefined;
  minimum: number;
  maximum: number;
  step: number;
  disabled?: boolean;
  /** 未知态占位文案（屏层经 t() 传入） */
  unknownText?: string;
  testID?: string;
  /** 拖动 / 步进确认回调（值已取整到 step 并夹紧在 [minimum, maximum] 内） */
  onChange: (v: number) => void;
}

export interface SliderSpec {
  minimum: number;
  maximum: number;
  step: number;
}

/** 百分比刻度行档位（原型 0/25/50/75/100；数值+百分号，图形装饰非文案） */
const SCALE_STEPS = ['0', '25', '50', '75', '100'];

/** 取整到 step 并夹紧（控件不越界回调） */
function clampStep(v: number, spec: SliderSpec): number {
  const stepped = spec.minimum + Math.round((v - spec.minimum) / spec.step) * spec.step;
  return Math.min(spec.maximum, Math.max(spec.minimum, stepped));
}

/**
 * 触点局部 x → 取值（AC-1/AC-6 派生单测的被测纯函数）。
 * 分母是轨道自身宽度；传入屏幕绝对坐标会整段偏到上界，故手势侧必须先换算成局部坐标。
 */
export function valueFromLocalX(localX: number, trackWidth: number, spec: SliderSpec): number {
  const width = Number.isFinite(trackWidth) && trackWidth > 0 ? trackWidth : 1;
  return clampStep(spec.minimum + (localX / width) * (spec.maximum - spec.minimum), spec);
}

/** 优先取相对轨道的 locationX；平台缺该字段时用 pageX 减去轨道页面 x 兜底 */
export function localXFromGesture(e: GestureResponderEvent, trackPageX: number): number {
  const native = e?.nativeEvent as unknown as { locationX?: number; pageX?: number } | undefined;
  if (typeof native?.locationX === 'number' && Number.isFinite(native.locationX)) {
    return native.locationX;
  }
  if (typeof native?.pageX === 'number' && Number.isFinite(native.pageX)) {
    return native.pageX - trackPageX;
  }
  return 0;
}

/** 手势事件 → 取值（模块级纯链路，PanResponder 只创建一次也不产生闭包过期） */
export function gestureValue(e: GestureResponderEvent, spec: SliderSpec, width: number, pageX: number): number {
  return valueFromLocalX(localXFromGesture(e, pageX), width, spec);
}

export function SettingSlider({
  icon,
  title,
  subtitle,
  value,
  minimum,
  maximum,
  step,
  disabled = false,
  unknownText,
  testID,
  onChange,
}: SettingSliderProps): React.ReactElement {
  const [dragValue, setDragValue] = useState<number | null>(null);
  const trackWidthRef = useRef(0);
  const trackPageXRef = useRef(0);
  const trackRef = useRef<View | null>(null);
  // 最新 props/回调镜像（PanResponder 与无障碍动作处理器读 refs，避免闭包过期）
  const latest = useRef({ value, minimum, maximum, step, disabled, onChange });
  latest.current = { value, minimum, maximum, step, disabled, onChange };

  /** 轨道布局：宽度作换算分母；原生 measure 提供页面 x 供 pageX 兜底路径使用 */
  const onTrackLayout = (e: LayoutChangeEvent): void => {
    trackWidthRef.current = e.nativeEvent.layout.width;
    try {
      trackRef.current?.measure((_x, _y, _w, _h, pageX) => {
        if (typeof pageX === 'number' && Number.isFinite(pageX)) {
          trackPageXRef.current = pageX;
        }
      });
    } catch {
      // 测试渲染器无原生 measure；locationX 换算路径已覆盖
    }
  };

  const panResponder = useMemo(
    () =>
      PanResponder.create({
        onStartShouldSetPanResponder: () => !latest.current.disabled,
        onMoveShouldSetPanResponder: () => !latest.current.disabled,
        onPanResponderGrant: (e) => {
          setDragValue(gestureValue(e, latest.current, trackWidthRef.current, trackPageXRef.current));
        },
        onPanResponderMove: (e) => {
          setDragValue(gestureValue(e, latest.current, trackWidthRef.current, trackPageXRef.current));
        },
        onPanResponderRelease: (e) => {
          const v = gestureValue(e, latest.current, trackWidthRef.current, trackPageXRef.current);
          // 保留本地确认值（不再置 null）：外部受控 value 经网络异步回填前，thumb 维持在点按/拖动位置，
          // 消除「先到点击位 → 跳回旧值 → 回填新值」的三段式闪烁；控制权交还见下方 useEffect。
          setDragValue(v);
          if (!latest.current.disabled) {
            latest.current.onChange(v);
          }
        },
        onPanResponderTerminate: () => {
          setDragValue(null);
        },
      }),
    [],
  );

  /**
   * 异步回填同步：松手后本地确认值已置位（onPanResponderRelease 不再置 null），
   * 待外部受控 value 经网络回显追上（成功）或进入只读态（失败/离线，value 不变）时，
   * 交还控制权给 value，消除回显间隙的「跳回旧值」闪烁。
   */
  useEffect(() => {
    if (dragValue === null) {
      return;
    }
    const caughtUp = typeof value === 'number' && Math.abs(value - dragValue) < (step || 1);
    if (disabled || caughtUp) {
      setDragValue(null);
    }
  }, [dragValue, value, disabled, step]);

  /** 无障碍动作确认（increment/decrement 步进；set 携带原始目标值→夹紧；只读态不回调） */
  const handleAction = (event: AiSliderActionEvent): void => {
    const cur = latest.current;
    if (cur.disabled) {
      return;
    }
    const actionName = event.nativeEvent.actionName;
    if (actionName === 'increment') {
      cur.onChange(clampStep((cur.value ?? cur.minimum) + cur.step, cur));
    } else if (actionName === 'decrement') {
      cur.onChange(clampStep((cur.value ?? cur.minimum) - cur.step, cur));
    } else if (actionName === 'set' && typeof event.nativeEvent.value === 'number' && Number.isFinite(event.nativeEvent.value)) {
      cur.onChange(clampStep(event.nativeEvent.value, cur));
    }
  };

  const known = value !== undefined; // 未知态不造值（AC-21/AC-23）
  const thumbAt = dragValue ?? value; // 拖动中 thumb 跟手；确认后回落外部值直至应答回填
  const span = maximum - minimum || 1;
  const ratio = thumbAt === undefined ? 0 : Math.min(1, Math.max(0, (thumbAt - minimum) / span));
  const fillId = testID ? `${testId(testID)}-fill` : 'ai-slider-fill';

  return (
    <View
      testID={testID}
      style={[styles.card, disabled && styles.cardDisabled]}
      accessibilityRole="adjustable"
      accessibilityState={{ disabled }}
      accessibilityActions={[{ name: 'increment' }, { name: 'decrement' }, { name: 'set' }]}
      onAccessibilityAction={handleAction}
      pointerEvents={disabled ? 'none' : 'auto'}
    >
      {/* 卡底纵向渐变（原型 rgba(46,32,104,.78)→rgba(22,14,58,.82)，圆角 22） */}
      {/* web 端 svg 是替换元素，仅 absoluteFill 的对立 inset 不会拉伸它（回落固有 300×150），
          必须显式 width/height="100%"（同 AiHero 渐隐层口径）才双端铺满 */}
      <Svg style={StyleSheet.absoluteFill} width="100%" height="100%">
        <Defs>
          <LinearGradient id={fillId + '-card'} x1="0" y1="0" x2="0" y2="1">
            <Stop offset="0" stopColor={tokens.ai.cardGradient[0]} />
            <Stop offset="1" stopColor={tokens.ai.cardGradient[1]} />
          </LinearGradient>
        </Defs>
        <Rect x="0" y="0" width="100%" height="100%" rx={L.cardRadius} fill={`url(#${fillId}-card)`} />
      </Svg>
      <View style={styles.row}>
        <View style={styles.iconCircle}>{icon}</View>
        <View style={styles.titleBlock}>
          <Text style={styles.title}>{title}</Text>
          <Text style={styles.subtitle}>{subtitle}</Text>
        </View>
        <View style={styles.sliderColumn}>
          <View ref={trackRef} style={styles.trackArea} onLayout={onTrackLayout} {...panResponder.panHandlers}>
            {/* 显式 width/height：web 端 svg 不随 absoluteFill 拉伸（同上），否则轨道溢出轨道区右侧 */}
            <Svg style={StyleSheet.absoluteFill} width="100%" height="100%">
              <Defs>
                <LinearGradient id={fillId} x1="0" y1="0" x2="1" y2="0">
                  <Stop offset="0" stopColor={tokens.ai.sliderGradient[0]} />
                  <Stop offset="0.6" stopColor={tokens.ai.sliderGradient[1]} />
                  <Stop offset="1" stopColor={tokens.ai.sliderGradient[2]} />
                </LinearGradient>
              </Defs>
              <Rect x="0" y={(L.trackArea - L.trackHeight) / 2} width="100%" height={L.trackHeight} rx={L.trackHeight / 2} fill={tokens.ai.track} />
              {known ? (
                <Rect
                  x="0"
                  y={(L.trackArea - L.trackHeight) / 2}
                  width={`${ratio * 100}%`}
                  height={L.trackHeight}
                  rx={L.trackHeight / 2}
                  fill={`url(#${fillId})`}
                />
              ) : null}
            </Svg>
            {known ? (
              // 原型 thumb：left = v% - 22×v/100 px（0/100% 时完整留在轨道内，不被卡片裁半）
              // 百分比定位须按当前值动态计算，此处内联样式是必要形态
              // eslint-disable-next-line react-native/no-inline-styles
              <View style={[styles.thumb, { left: `${ratio * 100}%`, marginLeft: ratio === 0 ? 0 : -L.thumbSize * ratio }]}>
                <Svg width={L.thumbSize} height={L.thumbSize}>
                  <Defs>
                    <RadialGradient id={fillId + '-thumb'} cx="40%" cy="35%" r="70%">
                      <Stop offset="0" stopColor={tokens.ai.thumbGradient[0]} />
                      <Stop offset="1" stopColor={tokens.ai.thumbGradient[1]} />
                    </RadialGradient>
                  </Defs>
                  <Circle cx={L.thumbSize / 2} cy={L.thumbSize / 2} r={L.thumbSize / 2} fill={`url(#${fillId}-thumb)`} />
                </Svg>
              </View>
            ) : null}
          </View>
          <View style={styles.scaleRow}>
            {SCALE_STEPS.map((stepLabel) => (
              <Text key={stepLabel} style={styles.scaleText}>
                {`${stepLabel}%`}
              </Text>
            ))}
          </View>
        </View>
        <Text style={styles.valueText} testID={testID ? `${testID}-value` : undefined}>
          {value === undefined ? unknownText : `${value}%`}
        </Text>
      </View>
    </View>
  );
}

/** SVG 渐变 id 只允许字母/数字/连字符（testID 驼峰原样安全，防御性替换） */
function testId(testID: string): string {
  return testID.replace(/[^a-zA-Z0-9-]/g, '-');
}

const styles = StyleSheet.create({
  card: {
    height: L.cardHeight,
    justifyContent: 'center',
    borderRadius: L.cardRadius,
    borderWidth: 1,
    borderColor: tokens.ai.cardBorder,
    overflow: 'hidden',
    paddingHorizontal: L.cardPadX,
  },
  cardDisabled: { opacity: L.readonlyOpacity },
  row: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: L.rowGap,
  },
  iconCircle: {
    width: L.iconCircle,
    height: L.iconCircle,
    borderRadius: L.iconCircle / 2,
    backgroundColor: tokens.ai.iconCircle,
    alignItems: 'center',
    justifyContent: 'center',
    flexShrink: 0,
  },
  titleBlock: {
    width: L.titleWidth,
    gap: 3,
    flexShrink: 0,
  },
  title: { color: tokens.text, fontSize: F.title, fontWeight: '700' },
  subtitle: { color: tokens.subText, fontSize: F.subtitle },
  sliderColumn: {
    flex: 1,
    minWidth: 0,
    gap: 2,
  },
  trackArea: {
    height: L.trackArea,
    justifyContent: 'center',
  },
  thumb: {
    position: 'absolute',
    top: (L.trackArea - L.thumbSize) / 2,
    width: L.thumbSize,
    height: L.thumbSize,
    borderRadius: L.thumbSize / 2,
    backgroundColor: tokens.ai.thumbGradient[1],
    shadowColor: tokens.ai.thumbGlow,
    shadowOpacity: 0.9,
    shadowRadius: L.thumbShadow,
    shadowOffset: { width: 0, height: 0 },
    elevation: 2,
  },
  scaleRow: {
    flexDirection: 'row',
    justifyContent: 'space-between',
  },
  scaleText: { color: tokens.hint, fontSize: F.scale },
  valueText: {
    width: L.valueWidth,
    textAlign: 'right',
    color: tokens.text,
    fontSize: F.value,
    fontFamily: tokens.fontDisplay,
    fontWeight: '600',
    flexShrink: 0,
  },
});
