import type { ComboProfile, ComboStep } from './types';

export function formatKeyLabel(key: string): string {
  if (!key) return '—';
  switch (key) {
    case 'XButton1': return 'MB4';
    case 'XButton2': return 'MB5';
    case 'LButton': return 'LMB';
    case 'RButton': return 'RMB';
    case 'MButton': return 'MMB';
    case 'Escape': return 'Esc';
    case 'Backspace': return 'Bksp';
    case 'CapsLock': return 'Caps';
    case 'PrintScreen': return 'PrtSc';
    case 'ScrollLock': return 'ScrLk';
    default:
      return key.length === 1 ? key.toUpperCase() : key;
  }
}

export function stepLabel(step: ComboStep): string {
  if (step.type === 'lmb') return 'LMB';
  if (step.type === 'rmb') return 'RMB';
  if (step.type === 'wait') return 'Wait';
  return formatKeyLabel(step.key);
}

export function stepEffectiveMs(
  profile: ComboProfile,
  step: ComboStep,
  index: number
): { hold: number; delay: number; total: number } {
  const isLast = index === profile.steps.length - 1;
  const rawHold = profile.overrideAll ? profile.defaultHoldMs : step.holdMs;
  const rawDelay = profile.overrideAll ? profile.defaultDelayMs : step.delayMs;
  const hold = step.type === 'wait' ? 0 : Math.max(0, rawHold);
  const delay = step.type === 'wait' ? Math.max(0, rawDelay) : isLast ? 0 : Math.max(0, rawDelay);
  return { hold, delay, total: hold + delay };
}

export function computeComboTotalMs(profile: ComboProfile, ignoreOverride = false): number {
  const n = profile.steps.length;
  if (n === 0) return 0;
  let total = 0;
  for (let i = 0; i < n; i++) {
    const step = profile.steps[i];
    const useOverride = !ignoreOverride && profile.overrideAll;
    const hold = Math.max(0, useOverride ? profile.defaultHoldMs : step.holdMs);
    const delay = Math.max(0, useOverride ? profile.defaultDelayMs : step.delayMs);
    if (step.type === 'wait') {
      total += delay;
    } else {
      total += hold;
      if (i + 1 < n) total += delay;
    }
  }
  return total;
}

export function formatMsExact(ms: number): string {
  return `${Math.max(0, Math.trunc(ms)).toLocaleString('en-US').replace(/,/g, ' ')} ms`;
}

// Truncate instead of rounding up (e.g. 1999 ms -> 1.99 s, never 2.0 s).
export function formatDurationCompact(ms: number): string {
  const safe = Math.max(0, Math.trunc(ms));
  if (safe < 1000) return `${safe} ms`;
  const truncatedHundredths = Math.floor(safe / 10);
  const sec = (truncatedHundredths / 100).toFixed(truncatedHundredths % 10 === 0 ? 1 : 2);
  return `${sec} s`;
}

export function formatShare(part: number, total: number): string {
  if (total <= 0 || part <= 0) return '0%';
  const pct = (part / total) * 100;
  if (pct < 0.1) return '<0.1%';
  return `${Math.floor(pct)}%`;
}

export function formatCps(downMs: number, upMs: number): string {
  const cycle = Math.max(1, downMs + upMs);
  const rate = 1000 / cycle;
  if (rate >= 10) return `${Math.floor(rate)}`;
  return rate.toFixed(1).replace(/\.0$/, '');
}

export const COMMON_KEYS = [
  '1','2','3','4','5','6','7','8','9','0',
  'q','w','e','r','t','y','u','i','o','p',
  'a','s','d','f','g','h','j','k','l',
  'z','x','c','v','b','n','m',
  'Space','LShift','RShift','LCtrl','RCtrl','LAlt','Tab','Enter',
  'F1','F2','F3','F4','F5','F6','F7','F8','F9','F10','F11','F12',
];
