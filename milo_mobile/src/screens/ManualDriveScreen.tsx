import React, { useCallback, useEffect, useRef, useState } from 'react';
import {
  AppState,
  AppStateStatus,
  Keyboard,
  StyleSheet,
  Text,
  TextInput,
  TouchableOpacity,
  View,
} from 'react-native';
import { SafeAreaView } from 'react-native-safe-area-context';
import Slider from '@react-native-community/slider';
import { useFocusEffect, useNavigation } from '@react-navigation/native';
import { useMilo } from '../context/MiloContext';
import { KeyboardScreen } from '../components/KeyboardScreen';
import { VirtualJoystick } from '../components/VirtualJoystick';
import { ArrowLeftIcon } from '../components/Icons';

export const ManualDriveScreen: React.FC = () => {
  const navigation = useNavigation<any>();
  const {
    safety,
    isStopped,
    sendDriveVector,
    triggerSafetyStop,
    restartRobot,
    showToast,
  } = useMilo();

  const [speedPercent, setSpeedPercent] = useState(50);
  const [speedInput, setSpeedInput] = useState('50');
  const [isEditingSpeed, setIsEditingSpeed] = useState(false);

  const sendDriveVectorRef = useRef(sendDriveVector);
  useEffect(() => {
    sendDriveVectorRef.current = sendDriveVector;
  }, [sendDriveVector]);

  // Stop the robot whenever the screen blurs or unmounts
  useFocusEffect(
    useCallback(() => {
      return () => {
        sendDriveVectorRef.current(0, 0);
      };
    }, [])
  );

  // Stop the robot if the app is backgrounded or becomes inactive
  useEffect(() => {
    const handleAppStateChange = (nextAppState: AppStateStatus) => {
      if (nextAppState === 'background' || nextAppState === 'inactive') {
        sendDriveVectorRef.current(0, 0);
      }
    };

    const subscription = AppState.addEventListener('change', handleAppStateChange);
    return () => {
      subscription.remove();
    };
  }, []);

  // Sync input from slider only when not actively typing
  useEffect(() => {
    if (!isEditingSpeed) {
      setSpeedInput(String(speedPercent));
    }
  }, [speedPercent, isEditingSpeed]);

  const handleSpeedInputChange = (raw: string) => {
    const digitsOnly = raw.replace(/[^0-9]/g, '');

    // Block typing values above 100
    if (digitsOnly !== '' && Number(digitsOnly) > 100) {
      return;
    }

    // Update local state only while typing
    setSpeedInput(digitsOnly);
  };

  const commitSpeedInput = () => {
    setIsEditingSpeed(false);

    if (speedInput.trim() === '') {
      setSpeedInput(String(speedPercent));
      showToast('Enter a speed percentage between 0 and 100.', 'error');
      return;
    }

    const parsed = Number(speedInput);
    if (Number.isNaN(parsed) || parsed < 0 || parsed > 100) {
      setSpeedInput(String(speedPercent));
      showToast('Enter a speed percentage between 0 and 100.', 'error');
      return;
    }

    // Commit once on Done or blur
    setSpeedPercent(parsed);
    setSpeedInput(String(parsed));
  };

  const effectiveSpeed = Math.round((speedPercent / 100) * safety.maxDriveSpeed);
  const halfMax = Math.round(safety.maxDriveSpeed / 2);

  return (
    <SafeAreaView style={styles.safeArea} edges={['top', 'left', 'right', 'bottom']}>
      <KeyboardScreen contentContainerStyle={styles.container}>
        <View style={styles.topSection}>
          <TouchableOpacity
            style={styles.backButton}
            onPress={() => navigation.goBack()}
            hitSlop={{ top: 10, bottom: 10, left: 10, right: 10 }}
          >
            <ArrowLeftIcon size={20} color="#0F172A" />
            <Text style={styles.backText}>Back</Text>
          </TouchableOpacity>

          <Text style={styles.title}>Manual Drive</Text>

          <View style={styles.card}>
            <View style={styles.speedHeader}>
              <View style={styles.speedLabelWrap}>
                <Text style={styles.rowTitle}>Manual drive speed</Text>
                <Text style={styles.speedSubtitle}>
                  Effective output: {effectiveSpeed} (max {safety.maxDriveSpeed})
                </Text>
              </View>

              <View style={styles.speedInputWrap}>
                <TextInput
                  value={speedInput}
                  onChangeText={handleSpeedInputChange}
                  onFocus={() => setIsEditingSpeed(true)}
                  onBlur={commitSpeedInput}
                  onSubmitEditing={() => {
                    commitSpeedInput();
                    Keyboard.dismiss();
                  }}
                  keyboardType="number-pad"
                  returnKeyType="done"
                  maxLength={3}
                  style={styles.speedInput}
                />
                <Text style={styles.percentSign}>%</Text>
              </View>
            </View>

            <Slider
              style={styles.slider}
              minimumValue={0}
              maximumValue={100}
              step={5}
              value={speedPercent}
              onSlidingComplete={(value) => {
                const rounded = Math.round(value);
                setSpeedPercent(rounded);
                setSpeedInput(String(rounded));
              }}
              minimumTrackTintColor="#0284C7"
              maximumTrackTintColor="#CBD5E1"
              thumbTintColor="#0F172A"
            />

            <View style={styles.tickRow}>
              <Text style={styles.tickText}>0% (0)</Text>
              <Text style={styles.tickText}>50% ({halfMax})</Text>
              <Text style={styles.tickText}>100% ({safety.maxDriveSpeed})</Text>
            </View>
          </View>

          <View style={[styles.card, styles.joystickCard]}>
            <Text style={styles.controllerTitle}>Steering Controller</Text>
            <VirtualJoystick
              disabled={isStopped}
              onMove={(x, y) => sendDriveVector(x, y, speedPercent)}
            />
          </View>
        </View>

        <TouchableOpacity
          style={[styles.safetyButton, isStopped ? styles.restartButton : styles.stopButton]}
          onPress={isStopped ? restartRobot : triggerSafetyStop}
        >
          <Text style={styles.safetyButtonText}>
            {isStopped ? 'Restart MILO' : 'Safety Stop'}
          </Text>
        </TouchableOpacity>
      </KeyboardScreen>
    </SafeAreaView>
  );
};

const styles = StyleSheet.create({
  safeArea: {
    flex: 1,
    backgroundColor: '#F1F5F9',
  },
  container: {
    flexGrow: 1,
    justifyContent: 'space-between',
    paddingHorizontal: 16,
    paddingTop: 12,
    paddingBottom: 24,
  },
  topSection: {
    gap: 12,
  },
  backButton: {
    flexDirection: 'row',
    alignItems: 'center',
    alignSelf: 'flex-start',
    gap: 6,
    paddingVertical: 4,
  },
  backText: {
    fontSize: 15,
    fontWeight: '600',
    color: '#0F172A',
  },
  title: {
    fontSize: 28,
    fontWeight: '800',
    color: '#0F172A',
    marginBottom: 4,
  },
  card: {
    backgroundColor: '#FFFFFF',
    borderRadius: 16,
    padding: 16,
    shadowColor: '#0F172A',
    shadowOpacity: 0.04,
    shadowRadius: 8,
    shadowOffset: { width: 0, height: 2 },
    elevation: 2,
  },
  speedHeader: {
    flexDirection: 'row',
    alignItems: 'center',
    justifyContent: 'space-between',
    gap: 12,
  },
  speedLabelWrap: {
    flex: 1,
  },
  rowTitle: {
    fontSize: 15,
    fontWeight: '600',
    color: '#0F172A',
  },
  speedSubtitle: {
    fontSize: 12,
    color: '#64748B',
    marginTop: 2,
  },
  speedInputWrap: {
    flexDirection: 'row',
    alignItems: 'center',
    borderWidth: 1,
    borderColor: '#CBD5E1',
    borderRadius: 10,
    backgroundColor: '#F8FAFC',
    paddingHorizontal: 10,
    paddingVertical: 6,
    gap: 4,
  },
  speedInput: {
    minWidth: 38,
    textAlign: 'right',
    fontSize: 15,
    fontWeight: '700',
    color: '#0F172A',
    padding: 0,
  },
  percentSign: {
    fontSize: 14,
    fontWeight: '600',
    color: '#64748B',
  },
  slider: {
    width: '100%',
    height: 36,
    marginTop: 8,
  },
  tickRow: {
    flexDirection: 'row',
    justifyContent: 'space-between',
    marginTop: 2,
  },
  tickText: {
    fontSize: 11,
    fontWeight: '600',
    color: '#64748B',
  },
  joystickCard: {
    alignItems: 'center',
    paddingVertical: 22,
    gap: 14,
  },
  controllerTitle: {
    fontSize: 15,
    fontWeight: '700',
    color: '#0F172A',
  },
  safetyButton: {
    marginTop: 20,
    borderRadius: 14,
    paddingVertical: 15,
    alignItems: 'center',
  },
  stopButton: {
    backgroundColor: '#DC2626',
  },
  restartButton: {
    backgroundColor: '#16A34A',
  },
  safetyButtonText: {
    fontSize: 16,
    fontWeight: '700',
    color: '#FFFFFF',
  },
});