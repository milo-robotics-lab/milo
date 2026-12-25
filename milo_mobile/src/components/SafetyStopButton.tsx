import React from 'react';
import { TouchableOpacity, Text, StyleSheet } from 'react-native';

interface SafetyStopButtonProps {
  isStopped: boolean;
  onStop: () => void;
  onRestart: () => void;
}

export const SafetyStopButton: React.FC<SafetyStopButtonProps> = ({
  isStopped,
  onStop,
  onRestart,
}) => {
  if (isStopped) {
    return (
      <TouchableOpacity style={styles.restartButton} onPress={onRestart}>
        <Text style={styles.buttonText}>Restart MILO</Text>
      </TouchableOpacity>
    );
  }

  return (
    <TouchableOpacity style={styles.stopButton} onPress={onStop}>
      <Text style={styles.buttonText}>Safety Stop</Text>
    </TouchableOpacity>
  );
};

const styles = StyleSheet.create({
  stopButton: {
    backgroundColor: '#DC2626',
    borderRadius: 12,
    paddingVertical: 15,
    alignItems: 'center',
  },
  restartButton: {
    backgroundColor: '#16A34A',
    borderRadius: 12,
    paddingVertical: 15,
    alignItems: 'center',
  },
  buttonText: {
    color: '#FFFFFF',
    fontSize: 16,
    fontWeight: '700',
  },
});
