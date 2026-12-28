import React, { useState, useRef } from 'react';
import {
  View,
  Text,
  TextInput,
  TouchableOpacity,
  StyleSheet,
  SafeAreaView,
  Modal,
  ScrollView,
  ActivityIndicator,
  Platform,
  Keyboard,
} from 'react-native';
import { NativeStackScreenProps } from '@react-navigation/native-stack';
import { RootStackParamList } from '../types/milo';
import { useMilo } from '../context/MiloContext';
import { LiveCameraCard } from '../components/LiveCameraCard';
import { SafetyStopButton } from '../components/SafetyStopButton';
import { KeyboardScreen } from '../components/KeyboardScreen';
import {
  BatteryIcon,
  SettingsIcon,
  ChevronDownIcon,
  MicIcon,
  CloseIcon,
  AlertCircleIcon,
} from '../components/Icons';
import { buildSimulatedSensors, queryMiloLlm } from '../services/miloAi';

type Props = NativeStackScreenProps<RootStackParamList, 'Dashboard'>;

const ROOMS = ['Living Room', 'Kitchen', 'Bedroom', 'Charging Dock'];

export const DashboardScreen: React.FC<Props> = ({ navigation }) => {
  const {
    robotState,
    isStopped,
    batteryPercent,
    safety,
    verifyManualPin,
    showToast,
    sendAiCommand,
    selectWaypoint,
    triggerSafetyStop,
    restartRobot,
    setRobotState,
  } = useMilo();

  const [command, setCommand] = useState('');
  const [isSendingAi, setIsSendingAi] = useState(false);
  const [aiResponse, setAiResponse] = useState<string | null>(null);

  const [isListening, setIsListening] = useState(false);
  const [micStatus, setMicStatus] = useState<string>('Mic ready: tap icon to test & dictate');
  const [transcript, setTranscript] = useState<string>('');
  const recognitionRef = useRef<any>(null);

  const [selectedRoom, setSelectedRoom] = useState<string | null>(null);
  const [roomModalOpen, setRoomModalOpen] = useState(false);

  const [pinModalOpen, setPinModalOpen] = useState(false);
  const [verifyPin, setVerifyPin] = useState('');
  const [pinError, setPinError] = useState<string | null>(null);
  const [showEmergencyModal, setShowEmergencyModal] = useState(false);

  const handleAiSubmit = async () => {
    Keyboard.dismiss();
    if (isStopped) {
      showToast('Safety Stop is active. Restart MILO before sending commands.', 'error');
      return;
    }
    const cleanCmd = command.trim();
    if (!cleanCmd) {
      showToast('Enter a command for MILO first.', 'error');
      return;
    }

    sendAiCommand(cleanCmd);
    setIsSendingAi(true);
    setAiResponse(null);

    const sensors = buildSimulatedSensors(batteryPercent, selectedRoom, robotState);
    const result = await queryMiloLlm(cleanCmd, sensors);

    setIsSendingAi(false);

    if (!result.ok) {
      setRobotState('Standby');
      showToast(result.error || 'Failed to get response from MILO AI.', 'error');
      return;
    }

    setAiResponse(result.reply);
    setCommand('');
    showToast('MILO processed your command.', 'success');
  };

  const stopSpeechRecognition = () => {
    if (recognitionRef.current) {
      try {
        recognitionRef.current.stop();
      } catch {
        // Ignore already-stopped recognition
      }
      recognitionRef.current = null;
    }
    setIsListening(false);
  };

  const handleMicToggle = async () => {
    if (isStopped) return;
    if (isListening) {
      stopSpeechRecognition();
      setMicStatus('Microphone stopped');
      return;
    }

    if (
      Platform.OS === 'web' &&
      typeof navigator !== 'undefined' &&
      navigator.mediaDevices?.getUserMedia
    ) {
      try {
        const stream = await navigator.mediaDevices.getUserMedia({ audio: true });
        stream.getTracks().forEach((track) => track.stop());
        setMicStatus('Mic hardware verified • Listening...');
      } catch {
        const errMsg = 'Microphone access denied or no mic detected.';
        setMicStatus(errMsg);
        showToast(errMsg, 'error');
        return;
      }
    } else if (Platform.OS === 'web') {
      const errMsg = 'Microphone API unavailable in this browser context.';
      setMicStatus(errMsg);
      showToast(errMsg, 'error');
      return;
    }

    setIsListening(true);

    if (Platform.OS === 'web' && typeof window !== 'undefined') {
      const SpeechRecognition =
        (window as any).SpeechRecognition || (window as any).webkitSpeechRecognition;

      if (SpeechRecognition) {
        const recognition = new SpeechRecognition();
        recognition.lang = 'en-US';
        recognition.interimResults = true;
        recognition.continuous = false;

        recognition.onresult = (event: any) => {
          let combined = '';
          for (let i = 0; i < event.results.length; i++) {
            combined += event.results[i][0].transcript;
          }
          setTranscript(combined);
          setCommand(combined);
        };

        recognition.onerror = (event: any) => {
          const msg = `Speech recognition error: ${event.error || 'unknown'}`;
          setMicStatus(msg);
          showToast(msg, 'error');
          setIsListening(false);
        };

        recognition.onend = () => {
          setIsListening(false);
          setMicStatus('Mic hardware verified • Transcript ready');
        };

        recognitionRef.current = recognition;
        recognition.start();
        return;
      }
    }

    setMicStatus('Mic verified (SpeechRecognition API unsupported in this browser)');
    showToast('Microphone hardware verified, but browser speech-to-text is unavailable.', 'info');
    setIsListening(false);
  };

  const handleOpenManualDrive = () => {
    if (safety.requirePinForManualDrive) {
      setVerifyPin('');
      setPinError(null);
      setPinModalOpen(true);
    } else {
      setRobotState('Manual Drive');
      navigation.navigate('ManualDrive');
    }
  };

  const closePinModal = () => {
    Keyboard.dismiss();
    setPinModalOpen(false);
    setVerifyPin('');
    setPinError(null);
  };

  const handleConfirmPin = () => {
    Keyboard.dismiss();
    const check = verifyManualPin(verifyPin);
    if (!check.ok) {
      setPinError(check.error ?? 'Invalid password.');
      return;
    }
    closePinModal();
    setRobotState('Manual Drive');
    navigation.navigate('ManualDrive');
  };

  const handleSafetyStop = () => {
    stopSpeechRecognition();
    setRoomModalOpen(false);
    triggerSafetyStop();
    setShowEmergencyModal(true);
  };

  return (
    <SafeAreaView style={styles.container}>
      <KeyboardScreen>
        <ScrollView contentContainerStyle={styles.scrollContent} keyboardShouldPersistTaps="handled">
          {/* Top Bar */}
          <View style={styles.topBar}>
            <View style={styles.statusPill}>
              <View
                style={[
                  styles.statusDot,
                  robotState === 'Safety Stopped'
                    ? { backgroundColor: '#DC2626' }
                    : robotState === 'Navigating'
                    ? { backgroundColor: '#0284C7' }
                    : { backgroundColor: '#16A34A' },
                ]}
              />
              <Text style={styles.statusText}>{robotState}</Text>
            </View>

            <View style={styles.topRight}>
              <View style={styles.batteryRow}>
                <BatteryIcon size={22} color="#16A34A" percent={batteryPercent} />
                <Text style={styles.batteryText}>{batteryPercent}%</Text>
              </View>
              <TouchableOpacity onPress={() => navigation.navigate('Settings')} hitSlop={10}>
                <SettingsIcon size={22} color="#0F172A" />
              </TouchableOpacity>
            </View>
          </View>

          <LiveCameraCard height={190} />

          {/* Enlarged AI Command Box */}
          <View style={styles.sectionCard}>
            <Text style={styles.label}>AI Command</Text>
            <View
              style={[
                styles.commandBox,
                isListening && styles.commandBoxActive,
                isStopped && styles.disabledControl,
              ]}
            >
              <TextInput
                style={styles.commandInput}
                placeholder={
                  isStopped
                    ? 'Safety Stop active — restart MILO to send commands'
                    : isListening
                    ? 'Listening...'
                    : 'What would you like MILO to do?'
                }
                placeholderTextColor="#94A3B8"
                value={command}
                onChangeText={setCommand}
                editable={!isStopped}
                multiline
                numberOfLines={2}
                textAlignVertical="top"
              />
              <View style={styles.commandActions}>
                <TouchableOpacity
                  style={[
                    styles.micBtn,
                    isListening && styles.micBtnActive,
                    isStopped && styles.disabledBtn,
                  ]}
                  onPress={handleMicToggle}
                  disabled={isStopped}
                  accessibilityState={{ disabled: isStopped }}
                  hitSlop={8}
                >
                  <MicIcon size={20} color={isListening ? '#FFFFFF' : '#0284C7'} />
                </TouchableOpacity>

                <TouchableOpacity
                  style={[styles.sendBtn, (isSendingAi || isStopped) && styles.disabledBtn]}
                  onPress={handleAiSubmit}
                  disabled={isSendingAi || isStopped}
                  accessibilityState={{ disabled: isSendingAi || isStopped }}
                >
                  {isSendingAi ? (
                    <ActivityIndicator size="small" color="#FFFFFF" />
                  ) : (
                    <Text style={styles.sendBtnText}>Send</Text>
                  )}
                </TouchableOpacity>
              </View>
            </View>

            <View style={styles.transcriptBox}>
              <Text style={styles.transcriptHeader}>{micStatus}</Text>
              <Text style={styles.transcriptText}>
                {transcript ? `"${transcript}"` : 'Speech-to-text transcript will appear here...'}
              </Text>
            </View>

            {aiResponse && (
              <View style={styles.aiReplyBox}>
                <Text style={styles.aiReplyLabel}>MILO Response (Simulated Sensor Context)</Text>
                <Text style={styles.aiReplyText}>{aiResponse}</Text>
              </View>
            )}
          </View>

          {/* Room / Waypoint Selector */}
          <TouchableOpacity
            style={[styles.dropdown, isStopped && styles.disabledControl]}
            onPress={() => setRoomModalOpen(true)}
            disabled={isStopped}
            accessibilityState={{ disabled: isStopped }}
            activeOpacity={0.75}
          >
            <Text style={[styles.dropdownText, !selectedRoom && styles.placeholderText]}>
              {selectedRoom ?? 'Select Room / Waypoint'}
            </Text>
            <ChevronDownIcon size={20} color="#475569" />
          </TouchableOpacity>

          {/* Dashboard Safety Stop / Restart */}
          <SafetyStopButton
            isStopped={isStopped}
            onStop={handleSafetyStop}
            onRestart={restartRobot}
          />

          {/* Manual Drive Trigger */}
          <TouchableOpacity style={styles.manualButton} onPress={handleOpenManualDrive}>
            <Text style={styles.manualButtonText}>Manual Drive</Text>
          </TouchableOpacity>
        </ScrollView>
      </KeyboardScreen>

      {/* Waypoint Modal */}
      <Modal
        visible={roomModalOpen}
        transparent
        animationType="fade"
        onRequestClose={() => setRoomModalOpen(false)}
      >
        <View style={styles.modalBackdrop}>
          <View style={styles.modalCard}>
            <View style={styles.modalHeader}>
              <Text style={styles.modalTitle}>Select Room / Waypoint</Text>
              <TouchableOpacity
                onPress={() => setRoomModalOpen(false)}
                hitSlop={{ top: 8, bottom: 8, left: 8, right: 8 }}
              >
                <CloseIcon size={20} color="#475569" />
              </TouchableOpacity>
            </View>
            {ROOMS.map((room) => (
              <TouchableOpacity
                key={room}
                style={[styles.roomOption, isStopped && styles.disabledControl]}
                disabled={isStopped}
                accessibilityState={{ disabled: isStopped }}
                onPress={() => {
                  if (isStopped) return;
                  setSelectedRoom(room);
                  selectWaypoint(room);
                  setRoomModalOpen(false);
                  showToast(`Navigating to ${room}`, 'info');
                }}
              >
                <Text style={styles.roomOptionText}>{room}</Text>
              </TouchableOpacity>
            ))}
          </View>
        </View>
      </Modal>

      {/* Manual Drive Safety Lock Modal */}
      <Modal
        visible={pinModalOpen}
        transparent
        animationType="fade"
        onRequestClose={closePinModal}
      >
        <View style={styles.modalBackdrop}>
          <View style={styles.modalCard}>
            <View style={styles.modalHeader}>
              <Text style={styles.modalTitle}>Manual Drive Safety Lock</Text>
              <TouchableOpacity
                onPress={closePinModal}
                hitSlop={{ top: 8, bottom: 8, left: 8, right: 8 }}
                accessibilityLabel="Close password dialog"
              >
                <CloseIcon size={20} color="#475569" />
              </TouchableOpacity>
            </View>

            <Text style={styles.modalSubtitle}>Enter your password to unlock manual controls.</Text>

            {pinError && (
              <View style={styles.inlineErrorBox}>
                <AlertCircleIcon size={15} color="#DC2626" />
                <Text style={styles.inlineErrorText}>{pinError}</Text>
              </View>
            )}

            <TextInput
              style={[styles.pinInput, pinError ? styles.pinInputError : null]}
              placeholder="Password (e.g. Milo#2026)"
              placeholderTextColor="#94A3B8"
              secureTextEntry
              autoCapitalize="none"
              returnKeyType="done"
              value={verifyPin}
              onChangeText={(val) => {
                setVerifyPin(val);
                if (pinError) setPinError(null);
              }}
              onSubmitEditing={handleConfirmPin}
            />

            <View style={styles.modalActions}>
              <TouchableOpacity style={styles.modalCancel} onPress={closePinModal}>
                <Text style={styles.modalCancelText}>Cancel</Text>
              </TouchableOpacity>
              <TouchableOpacity style={styles.modalConfirm} onPress={handleConfirmPin}>
                <Text style={styles.modalConfirmText}>Unlock</Text>
              </TouchableOpacity>
            </View>
          </View>
        </View>
      </Modal>

      {/* Emergency Stop Confirmation Dialog */}
      <Modal
        visible={showEmergencyModal}
        transparent
        animationType="fade"
        onRequestClose={() => setShowEmergencyModal(false)}
      >
        <View style={styles.modalBackdrop}>
          <View style={styles.modalCard}>
            <View style={styles.modalHeader}>
              <View style={{ flexDirection: 'row', alignItems: 'center', gap: 8 }}>
                <AlertCircleIcon size={22} color="#DC2626" />
                <Text style={[styles.modalTitle, { color: '#991B1B' }]}>
                  Emergency Stop Activated
                </Text>
              </View>
              <TouchableOpacity
                onPress={() => setShowEmergencyModal(false)}
                hitSlop={{ top: 8, bottom: 8, left: 8, right: 8 }}
              >
                <CloseIcon size={20} color="#475569" />
              </TouchableOpacity>
            </View>

            <Text style={styles.modalSubtitle}>
              MILO has performed an immediate emergency stop. Tap Restart MILO when it is safe to
              resume.
            </Text>

            <TouchableOpacity
              style={[styles.modalConfirm, { backgroundColor: '#DC2626', alignItems: 'center' }]}
              onPress={() => setShowEmergencyModal(false)}
            >
              <Text style={styles.modalConfirmText}>Acknowledge</Text>
            </TouchableOpacity>
          </View>
        </View>
      </Modal>
    </SafeAreaView>
  );
};

const styles = StyleSheet.create({
  container: { flex: 1, backgroundColor: '#F1F5F9' },
  scrollContent: {
    paddingHorizontal: 20,
    paddingVertical: 16,
    gap: 14,
  },
  topBar: { flexDirection: 'row', justifyContent: 'space-between', alignItems: 'center' },
  statusPill: {
    flexDirection: 'row',
    alignItems: 'center',
    backgroundColor: '#FFFFFF',
    borderWidth: 1,
    borderColor: '#E2E8F0',
    paddingHorizontal: 12,
    paddingVertical: 6,
    borderRadius: 20,
    gap: 7,
  },
  statusDot: { width: 8, height: 8, borderRadius: 4 },
  statusText: { fontSize: 13, fontWeight: '600', color: '#0F172A' },
  topRight: { flexDirection: 'row', alignItems: 'center', gap: 14 },
  batteryRow: { flexDirection: 'row', alignItems: 'center', gap: 6 },
  batteryText: { fontSize: 14, fontWeight: '700', color: '#0F172A' },
  sectionCard: {
    backgroundColor: '#FFFFFF',
    borderRadius: 16,
    padding: 14,
    borderWidth: 1,
    borderColor: '#E2E8F0',
    gap: 10,
  },
  label: { fontSize: 13, fontWeight: '700', color: '#334155' },
  commandBox: {
    borderWidth: 1.5,
    borderColor: '#CBD5E1',
    borderRadius: 12,
    backgroundColor: '#F8FAFC',
    padding: 12,
    minHeight: 84,
    justifyContent: 'space-between',
  },
  commandBoxActive: { borderColor: '#DC2626', backgroundColor: '#FEF2F2' },
  commandInput: {
    fontSize: 16,
    color: '#0F172A',
    minHeight: 44,
    marginBottom: 8,
  },
  commandActions: {
    flexDirection: 'row',
    justifyContent: 'flex-end',
    alignItems: 'center',
    gap: 10,
  },
  micBtn: {
    padding: 8,
    borderRadius: 10,
    backgroundColor: '#E0F2FE',
  },
  micBtnActive: {
    backgroundColor: '#DC2626',
  },
  sendBtn: {
    backgroundColor: '#0284C7',
    paddingHorizontal: 16,
    paddingVertical: 9,
    borderRadius: 10,
    minWidth: 68,
    alignItems: 'center',
  },
  sendBtnText: { color: '#FFFFFF', fontSize: 14, fontWeight: '700' },
  transcriptBox: {
    backgroundColor: '#F8FAFC',
    borderWidth: 1,
    borderColor: '#E2E8F0',
    borderRadius: 10,
    padding: 10,
  },
  transcriptHeader: { fontSize: 11, fontWeight: '700', color: '#0284C7', marginBottom: 3 },
  transcriptText: { fontSize: 13, color: '#475569', fontStyle: 'italic' },
  aiReplyBox: {
    backgroundColor: '#F0F9FF',
    borderWidth: 1,
    borderColor: '#BAE6FD',
    borderRadius: 10,
    padding: 12,
  },
  aiReplyLabel: { fontSize: 11, fontWeight: '700', color: '#0369A1', marginBottom: 4 },
  aiReplyText: { fontSize: 14, color: '#0F172A', lineHeight: 20 },
  dropdown: {
    flexDirection: 'row',
    justifyContent: 'space-between',
    alignItems: 'center',
    backgroundColor: '#FFFFFF',
    borderWidth: 1,
    borderColor: '#CBD5E1',
    borderRadius: 12,
    paddingHorizontal: 16,
    height: 52,
  },
  dropdownText: { fontSize: 15, fontWeight: '600', color: '#0F172A' },
  placeholderText: { color: '#64748B', fontWeight: '500' },
  manualButton: {
    backgroundColor: '#0F172A',
    borderRadius: 12,
    paddingVertical: 16,
    alignItems: 'center',
  },
  manualButtonText: { color: '#FFFFFF', fontSize: 16, fontWeight: '700' },
  modalBackdrop: {
    flex: 1,
    backgroundColor: 'rgba(15, 23, 42, 0.5)',
    justifyContent: 'center',
    paddingHorizontal: 24,
  },
  modalCard: {
    backgroundColor: '#FFFFFF',
    borderRadius: 16,
    padding: 20,
    maxWidth: 420,
    width: '100%',
    alignSelf: 'center',
  },
  modalHeader: {
    flexDirection: 'row',
    justifyContent: 'space-between',
    alignItems: 'center',
    marginBottom: 8,
  },
  modalTitle: { fontSize: 17, fontWeight: '700', color: '#0F172A' },
  modalSubtitle: { fontSize: 13, color: '#64748B', marginBottom: 14 },
  inlineErrorBox: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: 6,
    backgroundColor: '#FEF2F2',
    borderWidth: 1,
    borderColor: '#FECACA',
    borderRadius: 8,
    paddingHorizontal: 10,
    paddingVertical: 8,
    marginBottom: 12,
  },
  inlineErrorText: { fontSize: 12, fontWeight: '600', color: '#B91C1C', flex: 1 },
  roomOption: { paddingVertical: 13, borderBottomWidth: 1, borderBottomColor: '#F1F5F9' },
  roomOptionText: { fontSize: 15, fontWeight: '500', color: '#0F172A' },
  pinInput: {
    backgroundColor: '#F8FAFC',
    borderWidth: 1,
    borderColor: '#CBD5E1',
    borderRadius: 10,
    padding: 12,
    fontSize: 16,
    color: '#0F172A',
    marginBottom: 16,
  },
  pinInputError: { borderColor: '#EF4444', backgroundColor: '#FEF2F2' },
  modalActions: { flexDirection: 'row', justifyContent: 'flex-end', gap: 12 },
  modalCancel: { paddingVertical: 10, paddingHorizontal: 16 },
  modalCancelText: { color: '#64748B', fontWeight: '600' },
  modalConfirm: {
    backgroundColor: '#0284C7',
    paddingVertical: 10,
    paddingHorizontal: 18,
    borderRadius: 10,
  },
  modalConfirmText: { color: '#FFFFFF', fontWeight: '700' },
  disabledControl: { opacity: 0.5 },
  disabledBtn: { opacity: 0.45 },
});
