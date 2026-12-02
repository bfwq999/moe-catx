/**
 * remind inline SVG icons + switch widget (owner 20261102_moecat-remind, tasks.md T12).
 * DEC-6: zero bitmap registration this phase - all visuals are inline SVG whose strokes and
 * fills come from the remind token group (zero color literals, S-2).
 * RemindSwitch (52x32 per DM-5 layout) is the shared two-state toggle used by the alarm rows,
 * reminder rows and the editor form; the optimistic flip / rollback logic stays with callers.
 */
import React from 'react';
import { Pressable, StyleSheet, View } from 'react-native';
import Svg, { Circle, Defs, LinearGradient, Path, Rect, Stop } from 'react-native-svg';
import { tokens } from '../theme/tokens';

const L = tokens.remind.layout;

/** Header back arrow (UI-C1 back button). */
export function BackIcon(): React.ReactElement {
  return (
    <Svg width={22} height={22} viewBox="0 0 24 24" fill="none">
      <Path
        d="M15 5l-7 7 7 7"
        stroke={tokens.text}
        strokeWidth={2}
        strokeLinecap="round"
        strokeLinejoin="round"
      />
    </Svg>
  );
}

/** Dashed add-entry plus sign (alarm area / custom area). */
export function AddIcon(): React.ReactElement {
  return (
    <Svg width={18} height={18} viewBox="0 0 24 24" fill="none">
      <Path d="M12 5v14M5 12h14" stroke={tokens.remind.addText} strokeWidth={2} strokeLinecap="round" />
    </Svg>
  );
}

/** Water-drop icon for reminder rows (prototype inline SVG). */
export function WaterIcon(): React.ReactElement {
  return (
    <Svg width={22} height={22} viewBox="0 0 24 24" fill="none">
      <Path
        d="M12 3.2c3.2 4 5.6 7.2 5.6 10.2A5.6 5.6 0 0 1 12 19a5.6 5.6 0 0 1-5.6-5.6c0-3 2.4-6.2 5.6-10.2z"
        stroke={tokens.remind.iconWater}
        strokeWidth={1.8}
        strokeLinejoin="round"
      />
      <Path d="M9.6 13.4a2.6 2.6 0 0 0 2 2.4" stroke={tokens.remind.iconWater} strokeWidth={1.4} strokeLinecap="round" />
    </Svg>
  );
}

/** Sedentary-person icon for reminder rows (prototype inline SVG). */
export function SedentaryIcon(): React.ReactElement {
  return (
    <Svg width={22} height={22} viewBox="0 0 24 24" fill="none">
      <Circle cx="12" cy="5.4" r="2.2" stroke={tokens.remind.iconSedentary} strokeWidth={1.8} />
      <Path
        d="M12 8v5M12 13l-3.4 5.4M12 13l3.4 5.4M8.6 10.4h6.8"
        stroke={tokens.remind.iconSedentary}
        strokeWidth={1.8}
        strokeLinecap="round"
        strokeLinejoin="round"
      />
    </Svg>
  );
}

interface RemindSwitchProps {
  on: boolean;
  onToggle: () => void;
  disabled?: boolean;
  accessibilityLabel: string;
  testID?: string;
}

/** 52x32 two-state switch: gradient track when on, flat track when off (DM-5). */
export function RemindSwitch({ on, onToggle, disabled, accessibilityLabel, testID }: RemindSwitchProps): React.ReactElement {
  return (
    <Pressable
      onPress={onToggle}
      disabled={disabled}
      accessibilityRole="switch"
      accessibilityLabel={accessibilityLabel}
      accessibilityState={{ checked: on, disabled: disabled === true }}
      testID={testID}
      style={styles.switchTrack}
      hitSlop={6}
    >
      {on ? (
        <Svg width={L.switchWidth} height={L.switchHeight} style={StyleSheet.absoluteFill}>
          <Defs>
            <LinearGradient id="remindSwitchOnGradient" x1="0" y1="0" x2="1" y2="0">
              <Stop offset="0" stopColor={tokens.remind.switchOnGradient[0]} />
              <Stop offset="1" stopColor={tokens.remind.switchOnGradient[1]} />
            </LinearGradient>
          </Defs>
          <Rect x={0} y={0} width={L.switchWidth} height={L.switchHeight} rx={L.switchHeight / 2} fill="url(#remindSwitchOnGradient)" />
        </Svg>
      ) : null}
      <View style={[styles.switchKnob, on ? styles.switchKnobOn : styles.switchKnobOff]} />
    </Pressable>
  );
}

const styles = StyleSheet.create({
  switchTrack: {
    width: L.switchWidth,
    height: L.switchHeight,
    borderRadius: L.switchHeight / 2,
    backgroundColor: tokens.remind.switchOffBg,
    justifyContent: 'center',
  },
  switchKnob: {
    width: L.switchHeight - 6,
    height: L.switchHeight - 6,
    borderRadius: (L.switchHeight - 6) / 2,
    backgroundColor: tokens.remind.switchKnob,
    position: 'absolute',
    top: 3,
  },
  switchKnobOn: { left: L.switchWidth - L.switchHeight + 3 },
  switchKnobOff: { left: 3 },
});
