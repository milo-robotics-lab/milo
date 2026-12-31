export interface SimulatedSensors {
  batteryPercent: number;
  currentRoom: string;
  robotState: string;
  lidar: {
    frontClearMeters: number;
    leftClearMeters: number;
    rightClearMeters: number;
    obstaclesDetected: string[];
  };
  vision: {
    detectedObjects: string[];
    lighting: string;
  };
  audio: {
    ambientDb: number;
    voiceActive: boolean;
  };
}

export interface MiloAiReply {
  ok: boolean;
  reply: string;
  telemetryUsed: SimulatedSensors;
  error?: string;
}

export const buildSimulatedSensors = (
  batteryPercent: number,
  currentRoom: string | null,
  robotState: string
): SimulatedSensors => ({
  batteryPercent,
  currentRoom: currentRoom ?? 'Living Room',
  robotState,
  lidar: {
    frontClearMeters: 2.6,
    leftClearMeters: 1.4,
    rightClearMeters: 1.8,
    obstaclesDetected: ['coffee table at 1.9m front-left'],
  },
  vision: {
    detectedObjects: ['sofa', 'hallway doorway', 'charging dock LED'],
    lighting: 'indoor daylight',
  },
  audio: {
    ambientDb: 38,
    voiceActive: true,
  },
});

export async function queryMiloLlm(
  userCommand: string,
  sensors: SimulatedSensors
): Promise<MiloAiReply> {
  const apiKey = process.env.EXPO_PUBLIC_GEMINI_API_KEY?.trim();

  if (!apiKey) {
    return {
      ok: false,
      reply: '',
      telemetryUsed: sensors,
      error:
        'Missing EXPO_PUBLIC_GEMINI_API_KEY in .env. Add your free Google AI Studio key to .env and restart Expo.',
    };
  }

  const systemPrompt = [
    'You are MILO, an autonomous home assistant robot.',
    'Respond concisely in 1-3 sentences as if your onboard sensors are live.',
    `Simulated Robot Telemetry JSON: ${JSON.stringify(sensors)}`,
  ].join(' ');

  try {
    const response = await fetch(
      'https://generativelanguage.googleapis.com/v1beta/models/gemini-3.5-flash-lite:generateContent',
      {
        method: 'POST',
        headers: {
          'Content-Type': 'application/json',
          'x-goog-api-key': apiKey,
        },
        body: JSON.stringify({
          systemInstruction: {
            parts: [{ text: systemPrompt }],
          },
          contents: [
            {
              role: 'user',
              parts: [{ text: userCommand }],
            },
          ],
          generationConfig: {
            maxOutputTokens: 180,
            temperature: 0.4,
          },
        }),
      }
    );

    const data = await response.json();

    if (!response.ok) {
      const apiErr = data?.error?.message || `Gemini API error (${response.status})`;
      return {
        ok: false,
        reply: '',
        telemetryUsed: sensors,
        error: apiErr,
      };
    }

    const messageText =
      data?.candidates?.[0]?.content?.parts?.[0]?.text?.trim() ||
      'Command acknowledged by MILO.';

    return {
      ok: true,
      reply: messageText,
      telemetryUsed: sensors,
    };
  } catch (err) {
    const msg = err instanceof Error ? err.message : 'Network error contacting Gemini API.';
    return {
      ok: false,
      reply: '',
      telemetryUsed: sensors,
      error: msg,
    };
  }
}
