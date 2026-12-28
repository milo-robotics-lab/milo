import React, { createContext, useContext, useState, useRef, useEffect } from 'react';
import AsyncStorage from '@react-native-async-storage/async-storage';
import { RobotState, SafetySettings } from '../types/milo';
import { ToastBanner, ToastMessage } from '../components/ToastBanner';

const ROBOT_WS_URL = process.env.EXPO_PUBLIC_ROBOT_WS_URL ?? 'ws://localhost:8765';
const SAFETY_SETTINGS_KEY = '@milo/safety_settings';

const DEFAULT_SAFETY_SETTINGS: SafetySettings = {
  requirePinForManualDrive: true,
  maxDriveSpeed: 70,
  autoPauseOnSignalLoss: true,
};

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
  sendDriveVector: (x: number, y: number, sliderPercent?: number) => void;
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
    const wsRef = useRef<WebSocket | null>(null);

  useEffect(() => {
    const ws = new WebSocket(ROBOT_WS_URL);
    wsRef.current = ws;

    ws.onopen = () => {
      console.log('[WS] Connected to', ROBOT_WS_URL);
    };

    ws.onmessage = (event) => {
      try {
        const msg = JSON.parse(event.data);
        console.log('[WS <- Robot]', msg);
        if (msg.type === 'reply' && msg.text) {
          showToast(msg.text, 'info');
        }
      } catch (err) {
        console.log('[WS] Bad JSON from robot:', event.data);
      }
    };

    ws.onerror = (err) => {
      console.log('[WS] Error:', err);
    };

    ws.onclose = () => {
      console.log('[WS] Disconnected');
    };

    return () => {
      ws.close();
    };
  }, []);


  const [safety, setSafety] = useState<SafetySettings>(DEFAULT_SAFETY_SETTINGS);
  const safetyRef = useRef<SafetySettings>(DEFAULT_SAFETY_SETTINGS);
  const userUpdatedSafetyRef = useRef(false);

  useEffect(() => {
    let cancelled = false;
    (async () => {
      try {
        const raw = await AsyncStorage.getItem(SAFETY_SETTINGS_KEY);
        if (cancelled || !raw) return;

        const parsed = JSON.parse(raw) as Partial<SafetySettings>;
        const restored: Partial<SafetySettings> = {};

        if (typeof parsed.requirePinForManualDrive === 'boolean') {
          restored.requirePinForManualDrive = parsed.requirePinForManualDrive;
        }
        if (
          typeof parsed.maxDriveSpeed === 'number' &&
          Number.isFinite(parsed.maxDriveSpeed) &&
          parsed.maxDriveSpeed >= 10 &&
          parsed.maxDriveSpeed <= 100
        ) {
          restored.maxDriveSpeed = Math.round(parsed.maxDriveSpeed);
        }
        if (typeof parsed.autoPauseOnSignalLoss === 'boolean') {
          restored.autoPauseOnSignalLoss = parsed.autoPauseOnSignalLoss;
        }

        if (Object.keys(restored).length > 0 && !userUpdatedSafetyRef.current) {
          const next: SafetySettings = { ...DEFAULT_SAFETY_SETTINGS, ...restored };
          safetyRef.current = next;
          setSafety(next);
        }
      } catch (err) {
        console.warn('[Storage] Failed to load safety settings:', err);
      }
    })();

    return () => {
      cancelled = true;
    };
  }, []);

  const isStopped = robotState === 'Safety Stopped';
  const isStoppedRef = useRef(isStopped);
  isStoppedRef.current = isStopped;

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
    userUpdatedSafetyRef.current = true;
    const next: SafetySettings = { ...safetyRef.current, ...partial };
    safetyRef.current = next;
    setSafety(next);
    AsyncStorage.setItem(SAFETY_SETTINGS_KEY, JSON.stringify(next)).catch((err) => {
      console.warn('[Storage] Failed to save safety settings:', err);
    });
  };

  const sendAiCommand = (text: string) => {
    if (isStoppedRef.current) {
      console.warn('[WS -> AI Node] Command blocked: Safety Stop active');
      showToast('Safety Stop is active. Restart MILO before sending commands.', 'error');
      return;
    }
    console.log('[WS -> AI Node] Command:', { type: 'text', text });
    if (wsRef.current && wsRef.current.readyState === WebSocket.OPEN) {
      wsRef.current.send(JSON.stringify({ type: 'text', text}));
    } else {
      showToast('Robot WebSocket is not connected yet.', 'error');
    }
    setRobotState('Navigating');
  };

  const selectWaypoint = (room: string) => {
    if (isStoppedRef.current) {
      console.warn('[WS -> ROS 2] Waypoint blocked: Safety Stop active');
      showToast('Safety Stop is active. Restart MILO before selecting a waypoint.', 'error');
      return;
    }
    console.log('[WS -> ROS 2] Waypoint:', { type: 'nav_waypoint', room });
    setRobotState('Navigating');
  };

  const sendDriveVector = (x: number, y: number, sliderPercent = 0) => {
    if (isStoppedRef.current) {
      console.warn('[WS -> ROS 2] Drive blocked: Safety Stop active');
      return;
    }
    // Scale 0-100% slider against master maxDriveSpeed setting
    const effectiveSpeed = Math.round((sliderPercent / 100) * safetyRef.current.maxDriveSpeed);
    console.log('[WS -> ROS 2] Twist:', {
      type: 'cmd_vel',
      effective_speed: effectiveSpeed,
      max_speed: safetyRef.current.maxDriveSpeed,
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