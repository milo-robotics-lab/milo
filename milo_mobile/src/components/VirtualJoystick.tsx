import React, { useMemo, useRef, useState } from 'react';
import { Keyboard, PanResponder, StyleSheet, Text, View } from 'react-native';

interface VirtualJoystickProps {
  size?: number;
  disabled?: boolean;
  onMove: (x: number, y: number) => void;
  onRelease?: () => void;
}

export const VirtualJoystick: React.FC<VirtualJoystickProps> = ({
  size = 180,
  disabled = false,
  onMove,
  onRelease,
}) => {
  const knobSize = Math.round(size * 0.34);
  const maxRadius = (size - knobSize) / 2;

  const [knobOffset, setKnobOffset] = useState({ x: 0, y: 0 });
  const lastEmitRef = useRef(0);

  const clampAndEmit = (dx: number, dy: number) => {
    const distance = Math.sqrt(dx * dx + dy * dy);
    const scale = distance > maxRadius ? maxRadius / distance : 1;

    const clampedX = dx * scale;
    const clampedY = dy * scale;

    setKnobOffset({ x: clampedX, y: clampedY });

    const now = Date.now();
    if (now - lastEmitRef.current >= 60) {
      lastEmitRef.current = now;
      // Normalized [-1, 1]; invert Y so pushing up sends positive forward velocity
      const normX = clampedX / maxRadius;
      const normY = -clampedY / maxRadius;
      onMove(Number(normX.toFixed(2)), Number(normY.toFixed(2)));
    }
  };

  const resetKnob = () => {
    setKnobOffset({ x: 0, y: 0 });
    onMove(0, 0);
    onRelease?.();
  };

  const panResponder = useMemo(
    () =>
      PanResponder.create({
        onStartShouldSetPanResponder: () => {
          Keyboard.dismiss();
          return !disabled;
        },
        onMoveShouldSetPanResponder: () => !disabled,
        onPanResponderGrant: () => {
          Keyboard.dismiss();
        },
        onPanResponderMove: (_evt, gestureState) => {
          if (disabled) return;
          clampAndEmit(gestureState.dx, gestureState.dy);
        },
        onPanResponderRelease: () => {
          resetKnob();
        },
        onPanResponderTerminate: () => {
          resetKnob();
        },
      }),
    [disabled, maxRadius]
  );

  return (
    <View style={styles.wrapper}>
      <View
        style={[
          styles.outerRing,
          {
            width: size,
            height: size,
            borderRadius: size / 2,
          },
          disabled && styles.disabledRing,
        ]}
        {...panResponder.panHandlers}
      >
        <View
          style={[
            styles.innerRing,
            {
              width: size * 0.62,
              height: size * 0.62,
              borderRadius: (size * 0.62) / 2,
            },
          ]}
        />
        <View
          style={[
            styles.knob,
            {
              width: knobSize,
              height: knobSize,
              borderRadius: knobSize / 2,
              transform: [{ translateX: knobOffset.x }, { translateY: knobOffset.y }],
            },
            disabled && styles.disabledKnob,
          ]}
        />
      </View>
      <Text style={styles.caption}>
        {disabled ? 'Locked while Safety Stop is active' : 'Drag to steer • Release to stop'}
      </Text>
    </View>
  );
};

const styles = StyleSheet.create({
  wrapper: {
    alignItems: 'center',
    gap: 10,
  },
  outerRing: {
    backgroundColor: '#E2E8F0',
    borderWidth: 2,
    borderColor: '#CBD5E1',
    alignItems: 'center',
    justifyContent: 'center',
  },
  innerRing: {
    position: 'absolute',
    backgroundColor: '#F1F5F9',
    borderWidth: 1,
    borderColor: '#CBD5E1',
  },
  knob: {
    backgroundColor: '#0284C7',
    shadowColor: '#0F172A',
    shadowOpacity: 0.22,
    shadowRadius: 6,
    shadowOffset: { width: 0, height: 3 },
    elevation: 4,
  },
  disabledRing: {
    opacity: 0.55,
  },
  disabledKnob: {
    backgroundColor: '#64748B',
  },
  caption: {
    fontSize: 12,
    fontWeight: '600',
    color: '#64748B',
  },
});
