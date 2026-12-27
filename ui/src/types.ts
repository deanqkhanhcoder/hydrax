export type StepType = 'key' | 'lmb' | 'rmb' | 'wait';
export type SpamMode = 'toggle' | 'hold';
export type LockState = 'off' | 'wait' | 'lock';
export type Theme = 'light' | 'dark';
export type Lang = 'vi' | 'en';
export type TabId = 'overview' | 'lock' | 'spam' | 'combo' | 'settings';

export interface ComboStep {
  type: StepType;
  key: string;
  holdMs: number;
  delayMs: number;
}

export interface ComboProfile {
  id: string;
  name: string;
  defaultDelayMs: number;
  defaultHoldMs: number;
  overrideAll: boolean;
  steps: ComboStep[];
}

export interface HotkeyConfig {
  lockRmb: string;
  spamKey: string;
  combo: string;
  emergencyStop: string;
  recordCombo: string;
}

export interface LockMouseConfig {
  enabled: boolean;
  lockImmediately: boolean;
}

export interface SpamConfig {
  enabled: boolean;
  key: string;
  downMs: number;
  upMs: number;
  mode: SpamMode;
}

export interface HydraxConfig {
  allowAnyWindow: boolean;
  theme: Theme;
  lang: Lang;
  activeComboId: string;
  configPath?: string;
  hotkeys: HotkeyConfig;
  lockMouse: LockMouseConfig;
  spam: SpamConfig;
  combos: ComboProfile[];
}

export interface LiveTelemetry {
  paused: boolean;
  targetActive: boolean;
  robloxRunning: boolean;
  targetName: string;
  allowAnyWindow: boolean;
  lockState: LockState;
  spamActive: boolean;
  comboRunning: boolean;
  comboStepIndex: number;
  comboStepCount: number;
  comboTotalMs: number;
  activeComboId: string;
  recording: boolean;
  recordingSteps: number;
  recordingElapsedMs: number;
  capturing: boolean;
  captureMode: string;
}

export const DEFAULT_TELEMETRY: LiveTelemetry = {
  paused: false,
  targetActive: false,
  robloxRunning: false,
  targetName: '',
  allowAnyWindow: false,
  lockState: 'off',
  spamActive: false,
  comboRunning: false,
  comboStepIndex: -1,
  comboStepCount: 0,
  comboTotalMs: 0,
  activeComboId: 'default-blox',
  recording: false,
  recordingSteps: 0,
  recordingElapsedMs: 0,
  capturing: false,
  captureMode: '',
};
