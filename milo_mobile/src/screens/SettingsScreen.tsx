import React, { useEffect, useState } from 'react';
import {
  Keyboard,
  StyleSheet,
  Switch,
  Text,
  TextInput,
  TouchableOpacity,
  View,
} from 'react-native';
import { SafeAreaView } from 'react-native-safe-area-context';
import Slider from '@react-native-community/slider';
import { useNavigation } from '@react-navigation/native';
import { useMilo } from '../context/MiloContext';
import { KeyboardScreen } from '../components/KeyboardScreen';
import { ArrowLeftIcon } from '../components/Icons';

export const SettingsScreen: React.FC = () => {
  const navigation = useNavigation<any>();
  const { safety, updateSafety, logout, showToast } = useMilo();

  const [speedText, setSpeedText] = useState(String(safety.maxDriveSpeed));
  const [isEditingSpeed, setIsEditingSpeed] = useState(false);

  // Sync from context only when the user is NOT actively typing
  useEffect(() => {
    if (!isEditingSpeed) {
      setSpeedText(String(safety.maxDriveSpeed));
    }
  }, [safety.maxDriveSpeed, isEditingSpeed]);

  const handleSpeedInputChange = (raw: string) => {
    const digitsOnly = raw.replace(/[^0-9]/g, '');

    // Block typing values above 100 (e.g., typing "150" ignores the "0")
    if (digitsOnly !== '' && Number(digitsOnly) > 100) {
      return;
    }

    // Update local state only — do NOT call updateSafety() while typing
    setSpeedText(digitsOnly);
  };

  const commitSpeedInput = () => {
    setIsEditingSpeed(false);

    if (speedText.trim() === '') {
      setSpeedText(String(safety.maxDriveSpeed));
      showToast('Enter a maximum speed between 10 and 100.', 'error');
      return;
    }

    const parsed = Number(speedText);
    if (Number.isNaN(parsed) || parsed < 10 || parsed > 100) {
      setSpeedText(String(safety.maxDriveSpeed));
      showToast('Enter a maximum speed between 10 and 100.', 'error');
      return;
    }

    // Commit once on Done or blur
    updateSafety({ maxDriveSpeed: parsed });
    setSpeedText(String(parsed));
  };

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

          <Text style={styles.title}>Settings</Text>

          <Text style={styles.sectionLabel}>CONNECTION & SECURITY</Text>
          <View style={styles.card}>
            <View style={styles.row}>
              <Text style={styles.rowTitle}>MILO Status</Text>
              <Text style={styles.statusConnected}>Connected</Text>
            </View>
            <View style={styles.divider} />
            <View style={styles.row}>
              <Text style={styles.rowTitle}>Privacy</Text>
              <Text style={styles.statusEncrypted}>End-to-End Encrypted</Text>
            </View>
          </View>

          <Text style={styles.sectionLabel}>SAFETY PREFERENCES</Text>
          <View style={styles.card}>
            <View style={styles.row}>
              <Text style={styles.rowTitle}>Require password for Manual Drive</Text>
              <Switch
                value={safety.requirePinForManualDrive}
                onValueChange={(value) =>
                  updateSafety({ requirePinForManualDrive: value })
                }
                trackColor={{ false: '#CBD5E1', true: '#0284C7' }}
                thumbColor="#FFFFFF"
              />
            </View>

            <View style={styles.divider} />

            <View style={styles.speedBlock}>
              <View style={styles.speedHeader}>
                <View style={styles.speedLabelWrap}>
                  <Text style={styles.rowTitle}>Maximum speed</Text>
                  <Text style={styles.speedSubtitle}>
                    Caps the 100% ceiling on Manual Drive
                  </Text>
                </View>

                <View style={styles.speedInputWrap}>
                  <TextInput
                    value={speedText}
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
                minimumValue={10}
                maximumValue={100}
                step={5}
                value={safety.maxDriveSpeed}
                onSlidingComplete={(value) => {
                  const rounded = Math.round(value);
                  updateSafety({ maxDriveSpeed: rounded });
                  setSpeedText(String(rounded));
                }}
                minimumTrackTintColor="#0284C7"
                maximumTrackTintColor="#CBD5E1"
                thumbTintColor="#0F172A"
              />
            </View>

            <View style={styles.divider} />

            <View style={styles.row}>
              <Text style={styles.rowTitle}>Auto-Pause on signal loss</Text>
              <Switch
                value={safety.autoPauseOnSignalLoss}
                onValueChange={(value) => updateSafety({ autoPauseOnSignalLoss: value })}
                trackColor={{ false: '#CBD5E1', true: '#0284C7' }}
                thumbColor="#FFFFFF"
              />
            </View>
          </View>
        </View>

        <TouchableOpacity style={styles.logoutButton} onPress={logout}>
          <Text style={styles.logoutText}>Log Out</Text>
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
    marginBottom: 8,
  },
  sectionLabel: {
    fontSize: 12,
    fontWeight: '700',
    letterSpacing: 0.6,
    color: '#64748B',
    marginTop: 8,
    marginBottom: 2,
  },
  card: {
    backgroundColor: '#FFFFFF',
    borderRadius: 16,
    paddingHorizontal: 16,
    paddingVertical: 4,
    shadowColor: '#0F172A',
    shadowOpacity: 0.04,
    shadowRadius: 8,
    shadowOffset: { width: 0, height: 2 },
    elevation: 2,
  },
  row: {
    flexDirection: 'row',
    alignItems: 'center',
    justifyContent: 'space-between',
    paddingVertical: 14,
    gap: 12,
  },
  rowTitle: {
    flex: 1,
    fontSize: 15,
    fontWeight: '600',
    color: '#0F172A',
  },
  statusConnected: {
    fontSize: 14,
    fontWeight: '700',
    color: '#16A34A',
  },
  statusEncrypted: {
    fontSize: 14,
    fontWeight: '700',
    color: '#0284C7',
  },
  divider: {
    height: 1,
    backgroundColor: '#E2E8F0',
  },
  speedBlock: {
    paddingVertical: 14,
    gap: 10,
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
  },
  logoutButton: {
    marginTop: 24,
    backgroundColor: '#FFFFFF',
    borderRadius: 14,
    paddingVertical: 15,
    alignItems: 'center',
    borderWidth: 1,
    borderColor: '#FECACA',
  },
  logoutText: {
    fontSize: 15,
    fontWeight: '700',
    color: '#DC2626',
  },
});
