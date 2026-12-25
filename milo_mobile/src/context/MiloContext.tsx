import React, { createContext, useContext, useState, useRef } from 'react';
import { RobotState, SafetySettings } from '../types/milo';
import { ToastBanner, ToastMessage } from '../components/ToastBanner';

export const AUTHORIZED_USERS: Record<string, string> = {
  'milo-test': 'Milo#2026',
  nam: 'Milo#2026',
};

// At least 8 chars, 1 uppercase, 1 lowercase, 1 number, 1 symbol
export const PASSWORD_REGEX = /^(?=.*[a-z])(?=.*[A-Z])(?=.*\d)(?=.*[^A-Za-z\d]).{8,}$/;

interface LoginResult {
  ok: boolean;
  error?: string;
}

interface MiloContextType {
  userId: string;
  pin: string;
  isAuthenticated: boolean;
  robotState: RobotState;
  isStopped: boolean;
  batteryPercent: number;
  safety: SafetySettings;
  login: (id: string, userPassword: string) => LoginResult;
  logout: () => void;
  verifyManualPin: (inputPin: string) => { ok: boolean; error?: string };
  showToast: (text: string, type?: 'error' | 'info' | 'success') => void;
  updateSafety: (partial: Partial<SafetySettings>) => void;
  sendAiCommand: (text: string) => void;
  selectWaypoint: (room: string) => void;
  sendDriveVector: (x: number, y: number, sliderPercent: number) => void;
  triggerSafetyStop: () => void;
  restartRobot: () => void;
  setRobotState: (state: RobotState) => void;
}

const MiloContext = createContext<MiloContextType | undefined>(undefined);

export const MiloProvider: React.FC<{ children: React.ReactNode }> = ({ children }) => {
  const [userId, setUserId] = useState('');
  const [pin, setPin] = useState('');
  const [isAuthenticated, setIsAuthenticated] = useState(false);
  const [robotState, setRobotState] = useState<RobotState>('Standby');
  const [batteryPercent] = useState(85);
  const [toast, setToast] = useState<ToastMessage | null>(null);
  const toastTimerRef = useRef<ReturnType<typeof setTimeout> | null>(null);

  const [safety, setSafety] = useState<SafetySettings>({
    requirePinForManualDrive: true,
    maxDriveSpeed: 70,
    autoPauseOnSignalLoss: true,
  });

  const isStopped = robotState === 'Safety Stopped';

  const showToast = (text: string, type: 'error' | 'info' | 'success' = 'error') => {
    if (toastTimerRef.current) clearTimeout(toastTimerRef.current);
    setToast({ id: Date.now(), text, type });
    toastTimerRef.current = setTimeout(() => {
      setToast(null);
    }, 4500);
  };

  const login = (id: string, userPassword: string): LoginResult => {
    const cleanId = id.trim();
    const cleanPassword = userPassword.trim();

    if (!cleanId || !cleanPassword) {
      const msg = 'User ID and password are required.';
      showToast(msg, 'error');
      return { ok: false, error: msg };
    }

    if (!PASSWORD_REGEX.test(cleanPassword)) {
      const msg = 'Password must be 8+ characters with upper, lower, number, and symbol.';
      showToast(msg, 'error');
      return { ok: false, error: msg };
    }

    const expectedPassword = AUTHORIZED_USERS[cleanId];
    if (!expectedPassword || expectedPassword !== cleanPassword) {
      const msg = 'Invalid User ID or password.';
      showToast(msg, 'error');
      return { ok: false, error: msg };
    }

    setUserId(cleanId);
    setPin(cleanPassword);
    setIsAuthenticated(true);
    setRobotState('Standby');
    showToast(`Connected as ${cleanId}`, 'success');
    return { ok: true };
  };

  const logout = () => {
    setIsAuthenticated(false);
    setUserId('');
    setPin('');
  };

  const verifyManualPin = (inputPin: string): { ok: boolean; error?: string } => {
    const clean = inputPin.trim();
    if (!clean) {
      const msg = 'Please enter your password to unlock manual controls.';
      showToast(msg, 'error');
      return { ok: false, error: msg };
    }
    const activeSecret = pin || AUTHORIZED_USERS['milo-test'];
    if (clean !== activeSecret) {
      const msg = 'Invalid password. Manual controls remain locked.';
      showToast(msg, 'error');
      return { ok: false, error: msg };
    }
    return { ok: true };
  };

  const updateSafety = (partial: Partial<SafetySettings>) => {
    setSafety((prev) => ({ ...prev, ...partial }));
  };

  const sendAiCommand = (text: string) => {
    console.log('[WS -> AI Node] Command:', { type: 'ai_command', payload: text });
    setRobotState('Navigating');
  };

  const selectWaypoint = (room: string) => {
    console.log('[WS -> ROS 2] Waypoint:', { type: 'nav_waypoint', room });
    setRobotState('Navigating');
  };

  const sendDriveVector = (x: number, y: number, sliderPercent: number) => {
    if (robotState === 'Safety Stopped') {
      console.warn('[WS -> ROS 2] Drive blocked: Safety Stop active');
      return;
    }
    // Scale 0-100% slider against master maxDriveSpeed setting
    const effectiveSpeed = Math.round((sliderPercent / 100) * safety.maxDriveSpeed);
    console.log('[WS -> ROS 2] Twist:', {
      type: 'cmd_vel',
      effective_speed: effectiveSpeed,
      max_speed: safety.maxDriveSpeed,
      linear_x: Number((y * (effectiveSpeed / 100)).toFixed(2)),
      angular_z: Number((-x * (effectiveSpeed / 100)).toFixed(2)),
    });
  };

  const triggerSafetyStop = () => {
    console.warn('[WS -> ROS 2] IMMEDIATE SAFETY STOP');
    setRobotState('Safety Stopped');
  };

  const restartRobot = () => {
    console.log('[WS -> ROS 2] RESTART FROM SAFETY STOP');
    setRobotState('Standby');
    showToast('MILO restarted and returned to Standby.', 'success');
  };

  return (
    <MiloContext.Provider
      value={{
        userId,
        pin,
        isAuthenticated,
        robotState,
        isStopped,
        batteryPercent,
        safety,
        login,
        logout,
        verifyManualPin,
        showToast,
        updateSafety,
        sendAiCommand,
        selectWaypoint,
        sendDriveVector,
        triggerSafetyStop,
        restartRobot,
        setRobotState,
      }}
    >
      <ToastBanner toast={toast} onDismiss={() => setToast(null)} />
      {children}
    </MiloContext.Provider>
  );
};

export const useMilo = () => {
  const ctx = useContext(MiloContext);
  if (!ctx) throw new Error('useMilo must be used inside MiloProvider');
  return ctx;
};