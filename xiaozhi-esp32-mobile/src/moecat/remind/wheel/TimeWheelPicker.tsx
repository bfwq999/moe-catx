/**
 * Self-built dual-column numeric wheel picker (DEC-10, round-5 scope upgrade; owner
 * 20261102_moecat-remind). Hour 0-23 / minute 0-59 wheels, zero external dependencies -
 * `@react-native-community/datetimepicker` is a native module (needs a separate web variant
 * and cannot match the prototype INV-5 look), so the wheel is drawn with plain RN primitives.
 * Each column is a PanResponder drag with release-snap; every item is also directly tappable,
 * which doubles as the deterministic unit-test seam. Visuals read tokens only (S-2) and the
 * component holds zero user-visible copy literals (S-1) - a11y labels arrive via props from
 * the caller's t() lookups, digits render from data.
 */
import React, { useEffect, useMemo, useRef, useState } from 'react';
import { Animated, PanResponder, Pressable, StyleSheet, Text, View } from 'react-native';
import { tokens } from '../../theme/tokens';

const ITEM_HEIGHT = 40;
const WHEEL_ROWS = 5;

/** "HH:MM" -> {hour, minute} (editor seed helper; fixed-width HH:MM per API-3/API-4). */
export function parseHHMM(value: string): { hour: number; minute: number } {
  const [h, m] = value.split(':');
  return { hour: Number.parseInt(h, 10), minute: Number.parseInt(m, 10) };
}

const pad2 = (n: number): string => (n < 10 ? `0${n}` : String(n));

/** {hour, minute} -> "HH:MM" (fixed width so string comparison stays valid). */
export function formatHHMM(hour: number, minute: number): string {
  return `${pad2(hour)}:${pad2(minute)}`;
}

interface WheelColumnProps {
  values: number[];
  selected: number;
  onSelect: (value: number) => void;
  /** item testID = `${testPrefix}-${value}` */
  testPrefix: string;
  a11yLabel: string;
}

function WheelColumn({
  values,
  selected,
  onSelect,
  testPrefix,
  a11yLabel,
}: WheelColumnProps): React.ReactElement {
  const clamped = (index: number): number => Math.max(0, Math.min(values.length - 1, index));
  const offsetRef = useRef(selected * ITEM_HEIGHT);
  // translateY = PAD - offset keeps item `offset / ITEM_HEIGHT` inside the fixed band.
  const translateY = useRef(
    new Animated.Value((WHEEL_ROWS / 2 - 0.5) * ITEM_HEIGHT - offsetRef.current),
  ).current;
  // Latest-callback ref: the PanResponder is created once, so a direct closure would go
  // stale on the sibling column's value (hour drag would re-send a stale minute).
  const onSelectRef = useRef(onSelect);
  useEffect(() => {
    onSelectRef.current = onSelect;
  }, [onSelect]);
  const startOffsetRef = useRef(0);

  // Track the selected item whenever selection changes (mount, tap, drag release).
  useEffect(() => {
    offsetRef.current = selected * ITEM_HEIGHT;
    Animated.timing(translateY, {
      toValue: (WHEEL_ROWS / 2 - 0.5) * ITEM_HEIGHT - selected * ITEM_HEIGHT,
      duration: 120,
      useNativeDriver: false, // JS driver: runs identically on native, web and jest
    }).start();
  }, [selected, translateY]);

  const panResponder = useRef(
    PanResponder.create({
      onMoveShouldSetPanResponder: (_e, g) => Math.abs(g.dy) > 2,
      onPanResponderGrant: () => {
        startOffsetRef.current = offsetRef.current;
      },
      onPanResponderMove: (_e, g) => {
        const max = (values.length - 1) * ITEM_HEIGHT;
        const next = Math.max(0, Math.min(max, startOffsetRef.current - g.dy));
        offsetRef.current = next;
        translateY.setValue((WHEEL_ROWS / 2 - 0.5) * ITEM_HEIGHT - next);
      },
      onPanResponderRelease: () => {
        const index = clamped(Math.round(offsetRef.current / ITEM_HEIGHT));
        onSelectRef.current(values[index]);
      },
    }),
  ).current;

  return (
    <View style={styles.column} accessibilityLabel={a11yLabel}>
      <View style={styles.viewport} {...panResponder.panHandlers}>
        <Animated.View style={{ transform: [{ translateY }] }}>
          {values.map((value) => (
            <Pressable
              key={value}
              onPress={() => onSelect(value)}
              testID={`${testPrefix}-${value}`}
              accessibilityRole="button"
              accessibilityState={{ selected: value === selected }}
              style={styles.item}
            >
              <Text
                style={[
                  styles.itemText,
                  value === selected ? styles.itemTextSelected : null,
                ]}
              >
                {pad2(value)}
              </Text>
            </Pressable>
          ))}
        </Animated.View>
        <View style={styles.band} pointerEvents="none" />
      </View>
    </View>
  );
}

interface TimeWheelPickerProps {
  hour: number;
  minute: number;
  /** Per-column callbacks (NOT a merged pair): the parent merges dimension-wise with
   * functional state updates, so back-to-back taps can never replay a stale sibling
   * value (an onChange(hour, minute) pair would race the not-yet-re-rendered prop). */
  onHourChange: (hour: number) => void;
  onMinuteChange: (minute: number) => void;
  /** testID root: items render `${testID}-hour-${n}` / `${testID}-minute-${n}` */
  testID: string;
  a11yLabel: string;
}

export function TimeWheelPicker({
  hour,
  minute,
  onHourChange,
  onMinuteChange,
  testID,
  a11yLabel,
}: TimeWheelPickerProps): React.ReactElement {
  const hours = useMemo(() => Array.from({ length: 24 }, (_, i) => i), []);
  const minutes = useMemo(() => Array.from({ length: 60 }, (_, i) => i), []);
  return (
    <View style={styles.row} testID={testID}>
      <WheelColumn
        values={hours}
        selected={hour}
        onSelect={onHourChange}
        testPrefix={`${testID}-hour`}
        a11yLabel={a11yLabel}
      />
      <WheelColumn
        values={minutes}
        selected={minute}
        onSelect={onMinuteChange}
        testPrefix={`${testID}-minute`}
        a11yLabel={a11yLabel}
      />
    </View>
  );
}

/**
 * 时间输入字段：默认只显示 HH:MM 输入框，点击后才展开滚轮（滑块）。
 * 所有时间设置点共用本组件，保证「点击输入时才出现滑块」在闹钟时刻 / 起始 / 结束一致生效；
 * 展开态只影响呈现，时间值与保存契约不变（HH:MM 由调用方 t() 之外的纯数据渲染）。
 */
export function TimeWheelField(props: TimeWheelPickerProps): React.ReactElement {
  const { hour, minute, testID, a11yLabel } = props;
  const [expanded, setExpanded] = useState(false);
  return (
    <View style={styles.fieldWrap} testID={`${testID}-field`}>
      <Pressable
        onPress={() => setExpanded((prev) => !prev)}
        testID={`${testID}-input`}
        accessibilityRole="button"
        accessibilityLabel={a11yLabel}
        accessibilityState={{ expanded }}
        style={styles.timeInput}
      >
        <Text style={styles.timeInputText}>{formatHHMM(hour, minute)}</Text>
      </Pressable>
      {expanded ? <TimeWheelPicker {...props} /> : null}
    </View>
  );
}

const styles = StyleSheet.create({
  fieldWrap: { gap: 8 },
  timeInput: {
    minHeight: 40,
    borderRadius: 12,
    borderWidth: 1,
    borderColor: tokens.remind.cardBorder,
    backgroundColor: tokens.remind.tabBar,
    paddingHorizontal: 12,
    paddingVertical: 8,
    justifyContent: 'center',
  },
  timeInputText: { color: tokens.text, fontSize: tokens.fontSize.body },
  row: { flexDirection: 'row', gap: 10 },
  column: { flex: 1 },
  viewport: {
    height: WHEEL_ROWS * ITEM_HEIGHT,
    borderRadius: 12,
    borderWidth: 1,
    borderColor: tokens.remind.cardBorder,
    backgroundColor: tokens.remind.tabBar,
    overflow: 'hidden',
  },
  band: {
    position: 'absolute',
    left: 0,
    right: 0,
    top: (WHEEL_ROWS / 2 - 0.5) * ITEM_HEIGHT,
    height: ITEM_HEIGHT,
    backgroundColor: tokens.remind.cardGradient,
    borderTopWidth: 1,
    borderBottomWidth: 1,
    borderColor: tokens.remind.cardBorder,
  },
  item: { height: ITEM_HEIGHT, alignItems: 'center', justifyContent: 'center' },
  itemText: { fontSize: tokens.fontSize.body, color: tokens.subText },
  itemTextSelected: {
    fontSize: tokens.fontSize.header,
    color: tokens.text,
    fontWeight: '700',
  },
});
