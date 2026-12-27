import { useState } from 'react';
import {
  ArrowLeft,
  ArrowRight,
  CircleDot,
  Copy,
  Keyboard,
  Play,
  Plus,
  Square,
  Trash2,
} from 'lucide-react';
import type { ComboProfile, ComboStep, HydraxConfig, LiveTelemetry, Lang, StepType } from '../types';
import { getDict } from '../i18n';
import {
  COMMON_KEYS,
  computeComboTotalMs,
  formatKeyLabel,
  formatShare,
  stepEffectiveMs,
} from '../keys';
import { InfoTip, KeyCaptureButton, ToggleSwitch } from './Controls';
import { TimelineBar } from './TimelineBar';

interface ComboBuilderPageProps {
  config: HydraxConfig;
  telemetry: LiveTelemetry;
  lang: Lang;
  connected: boolean;
  capturingTarget: string | null;
  onStartCapture: (targetId: string, mode: 'hotkey' | 'key') => void;
  onCancelCapture: () => void;
  onUpdate: (next: HydraxConfig, toast?: string) => void;
  onStartRecord: (comboId: string) => void;
  onStopRecord: () => void;
  onRunCombo: () => void;
}

function clampMs(raw: string, fallback = 0): number {
  const n = parseInt(raw, 10);
  if (!Number.isFinite(n)) return fallback;
  return Math.min(60000, Math.max(0, n));
}

export function ComboBuilderPage({
  config,
  telemetry,
  lang,
  connected,
  capturingTarget,
  onStartCapture,
  onCancelCapture,
  onUpdate,
  onStartRecord,
  onStopRecord,
  onRunCombo,
}: ComboBuilderPageProps) {
  const t = getDict(lang);
  const [selection, setSelection] = useState(0);
  const active = config.combos.find((c) => c.id === config.activeComboId) ?? config.combos[0];
  if (!active) return null;

  const totalMs = computeComboTotalMs(active);
  const idx = Math.max(0, Math.min(selection, active.steps.length - 1));
  const step = active.steps[idx];
  const isLast = idx === active.steps.length - 1;
  const isWait = step?.type === 'wait';
  const capId = `step:${active.id}:${idx}`;
  const isCapturing = capturingTarget === capId;
  const isRunningActive = telemetry.comboRunning && telemetry.activeComboId === active.id;

  const replaceCombo = (updated: ComboProfile, toast?: string) => {
    const combos = config.combos.map((c) => (c.id === updated.id ? updated : c));
    onUpdate({ ...config, combos }, toast);
  };

  const createProfile = () => {
    const id = `combo-${Date.now().toString(36)}`;
    const profile: ComboProfile = {
      id,
      name: t.newProfileName(config.combos.length + 1),
      defaultDelayMs: 100,
      defaultHoldMs: 50,
      overrideAll: false,
      steps: [
        { type: 'key', key: '1', holdMs: 50, delayMs: 100 },
        { type: 'key', key: 'c', holdMs: 50, delayMs: 0 },
      ],
    };
    setSelection(0);
    onUpdate({ ...config, combos: [...config.combos, profile], activeComboId: id });
  };

  const duplicateProfile = () => {
    const id = `combo-${Date.now().toString(36)}`;
    const copy: ComboProfile = {
      ...active,
      id,
      name: `${active.name} (2)`,
      steps: active.steps.map((s) => ({ ...s })),
    };
    setSelection(0);
    onUpdate({ ...config, combos: [...config.combos, copy], activeComboId: id });
  };

  const deleteProfile = () => {
    if (config.combos.length <= 1) return;
    if (!window.confirm(t.confirmDeleteProfile)) return;
    const combos = config.combos.filter((c) => c.id !== active.id);
    setSelection(0);
    onUpdate({ ...config, combos, activeComboId: combos[0].id });
  };

  const updateStep = (stepIdx: number, patch: Partial<ComboStep>) => {
    const steps = active.steps.map((s, i) => (i === stepIdx ? { ...s, ...patch } : s));
    replaceCombo({ ...active, steps });
  };

  const addStep = () => {
    setSelection(active.steps.length);
    const nextStep: ComboStep = {
      type: 'key',
      key: 'c',
      holdMs: active.defaultHoldMs,
      delayMs: active.defaultDelayMs,
    };
    replaceCombo({ ...active, steps: [...active.steps, nextStep] });
  };

  const duplicateStep = (stepIdx: number) => {
    const steps = [...active.steps];
    setSelection(stepIdx + 1);
    steps.splice(stepIdx + 1, 0, { ...steps[stepIdx] });
    replaceCombo({ ...active, steps });
  };

  const removeStep = (stepIdx: number) => {
    setSelection(Math.max(0, stepIdx - 1));
    replaceCombo({ ...active, steps: active.steps.filter((_, i) => i !== stepIdx) });
  };

  const moveStep = (from: number, to: number) => {
    if (from === to || to < 0 || to >= active.steps.length) return;
    const steps = [...active.steps];
    setSelection(to);
    const [moved] = steps.splice(from, 1);
    steps.splice(to, 0, moved);
    replaceCombo({ ...active, steps });
  };

  const applyDefaultsToAll = () => {
    const steps = active.steps.map((s, i) => ({
      ...s,
      holdMs: s.type === 'wait' ? 0 : active.defaultHoldMs,
      delayMs:
        s.type === 'wait'
          ? active.defaultDelayMs
          : i + 1 < active.steps.length
          ? active.defaultDelayMs
          : 0,
    }));
    replaceCombo({ ...active, steps }, t.applyAllDone);
  };

  return (
    <div className="space-y-4">
      <datalist id="hydrax-common-keys">
        {COMMON_KEYS.map((k) => (
          <option key={k} value={k} />
        ))}
      </datalist>

      {/* Block 1: Combo profiles */}
      <section className="panel divide-y divide-[var(--line)]">
        <div className="flex flex-wrap items-center justify-between gap-2 px-5 py-3">
          <div className="flex flex-wrap items-center gap-2 min-w-0">
            <span className="section-kicker mr-1">{t.sectionProfiles}</span>
            {config.combos.map((c) => {
              const isSelected = c.id === active.id;
              return (
                <button
                  key={c.id}
                  type="button"
                  aria-pressed={isSelected}
                  onClick={() => {
                    setSelection(0);
                    onUpdate({ ...config, activeComboId: c.id });
                  }}
                  className={`profile-pill inline-flex items-center gap-1.5 rounded-lg px-3 py-1.5 text-[13px] font-medium transition-colors duration-150 ${
                    isSelected ? 'is-selected' : ''
                  }`}
                >
                  <span className="truncate max-w-[180px]">{c.name}</span>
                  <span className="tnum text-[11px] opacity-80">{c.steps.length}</span>
                </button>
              );
            })}
          </div>

          <div className="flex items-center gap-1">
            <button
              type="button"
              disabled={!connected}
              onClick={createProfile}
              className="btn-soft rounded-lg px-2.5 py-1.5 text-[12px]"
            >
              <Plus size={13} strokeWidth={2} /> {t.newProfile}
            </button>
            <button
              type="button"
              disabled={!connected}
              onClick={duplicateProfile}
              title={t.duplicateProfile}
              aria-label={t.duplicateProfile}
              className="btn-quiet rounded-lg p-1.5"
            >
              <Copy size={14} strokeWidth={1.7} />
            </button>
            <button
              type="button"
              disabled={!connected || config.combos.length <= 1}
              onClick={deleteProfile}
              title={t.deleteProfile}
              aria-label={t.deleteProfile}
              className="btn-quiet rounded-lg p-1.5 hover:text-[var(--danger)]"
            >
              <Trash2 size={14} strokeWidth={1.7} />
            </button>
          </div>
        </div>

        <div className="flex flex-wrap items-end gap-4 px-5 py-3.5">
          <label className="space-y-1 block min-w-[180px] flex-1 max-w-[300px]">
            <span className="text-[12px] font-medium text-[var(--muted)]">{t.profileName}</span>
            <input
              type="text"
              maxLength={64}
              disabled={!connected}
              value={active.name}
              onChange={(e) => replaceCombo({ ...active, name: e.target.value })}
              className="input-clean w-full"
            />
          </label>

          <div className="space-y-1">
            <div className="flex items-center gap-1 text-[12px] font-medium text-[var(--muted)]">
              <span>{t.comboHotkey}</span>
              <InfoTip text={t.oneShotTip} />
            </div>
            <KeyCaptureButton
              value={config.hotkeys.combo}
              capturing={capturingTarget === 'hk:combo'}
              disabled={!connected}
              allowClear
              pressPrompt={t.pressKey}
              bindLabel={t.bindKey}
              clearLabel={t.clearKey}
              cancelLabel={t.cancel}
              onStartCapture={() => onStartCapture('hk:combo', 'hotkey')}
              onCancelCapture={onCancelCapture}
              onClear={() => onUpdate({ ...config, hotkeys: { ...config.hotkeys, combo: '' } })}
            />
          </div>
        </div>
      </section>

      {/* Block 2: Video-editor Timeline */}
      <TimelineBar
        profile={active}
        title={t.sectionTimeline}
        running={isRunningActive}
        activeStepIndex={telemetry.comboStepIndex}
        lang={lang}
        selected={idx}
        onSelect={setSelection}
        onMove={connected && !capturingTarget ? moveStep : undefined}
        action={
          <div className="flex flex-wrap items-center gap-2">
            {telemetry.recording ? (
              <button
                type="button"
                onClick={onStopRecord}
                className="btn-danger-soft tnum"
              >
                <CircleDot size={14} strokeWidth={1.8} className="rec-dot" />
                <span>{t.recordingLive(telemetry.recordingSteps, (telemetry.recordingElapsedMs / 1000).toFixed(1))}</span>
                <Square size={12} strokeWidth={2} />
              </button>
            ) : (
              <div className="inline-flex items-center gap-1">
                <button
                  type="button"
                  disabled={!connected || telemetry.paused}
                  onClick={() => onStartRecord(active.id)}
                  className="btn-soft"
                >
                  <CircleDot size={14} strokeWidth={1.8} className="text-[var(--danger)]" />
                  <span>{t.recordStart}</span>
                  <span className="text-[11px] text-[var(--muted)]">
                    {formatKeyLabel(config.hotkeys.recordCombo)}
                  </span>
                </button>
                <InfoTip text={t.recordTip} />
              </div>
            )}

            <button
              type="button"
              disabled={!connected || active.steps.length >= 128}
              onClick={addStep}
              className="btn-soft"
            >
              <Plus size={14} strokeWidth={2} /> {t.addStep}
            </button>

            <button
              type="button"
              disabled={!connected || telemetry.paused || active.steps.length === 0 || telemetry.comboRunning || telemetry.recording}
              onClick={onRunCombo}
              className="btn-primary"
            >
              <Play size={14} strokeWidth={2} /> {t.run}
            </button>
          </div>
        }
      />

      {/* Block 3: Selected step inspector */}
      {step && (
        <section className="panel divide-y divide-[var(--line)]">
          <div className="flex items-center justify-between gap-2 px-5 py-2.5">
            <span className="section-kicker inline-flex items-center gap-1.5">
              {t.sectionInspector} · #{idx + 1}
              <InfoTip text={t.reorderTip} />
            </span>
            <span className="tnum text-[12px] font-medium text-[var(--muted)]">
              {formatShare(stepEffectiveMs(active, step, idx).total, totalMs)}
            </span>
          </div>

          <div className="inspector">
            <select
              aria-label={t.colType}
              disabled={!connected}
              value={step.type}
              onChange={(e) => {
                const type = e.target.value as StepType;
                updateStep(idx, {
                  type,
                  key: type === 'key' ? step.key || 'c' : '',
                  holdMs: type === 'wait' ? 0 : step.holdMs || active.defaultHoldMs,
                });
              }}
              className="input-clean"
            >
              <option value="key">{t.typeKey}</option>
              <option value="lmb">{t.typeLmb}</option>
              <option value="rmb">{t.typeRmb}</option>
              <option value="wait">{t.typeWait}</option>
            </select>

            {step.type === 'key' ? (
              <div className="flex items-center gap-1.5">
                <input
                  type="text"
                  list="hydrax-common-keys"
                  aria-label={t.colKey}
                  disabled={!connected}
                  value={step.key}
                  onChange={(e) => updateStep(idx, { key: e.target.value.trim() })}
                  className="input-clean w-24"
                />
                <button
                  type="button"
                  disabled={!connected}
                  onClick={() => (isCapturing ? onCancelCapture() : onStartCapture(capId, 'key'))}
                  className={`inline-flex h-[32px] items-center gap-1 rounded-lg border-[1.5px] px-2.5 text-[12px] font-medium transition-colors ${
                    isCapturing
                      ? 'capture-active'
                      : 'border-[var(--line-strong)] bg-[var(--card)] text-[var(--ink-2)] hover:bg-[var(--soft)]'
                  }`}
                >
                  <Keyboard size={13} strokeWidth={1.7} />
                  <span>{isCapturing ? '...' : t.bindKey}</span>
                </button>
              </div>
            ) : (
              <span className="text-[12px] font-semibold text-[var(--muted)] px-1">
                {step.type === 'lmb' ? 'LMB' : step.type === 'rmb' ? 'RMB' : '—'}
              </span>
            )}

            <label>{t.colHold}
              <input
                type="number"
                min={0}
                max={60000}
                disabled={!connected || isWait || active.overrideAll}
                value={isWait ? 0 : active.overrideAll ? active.defaultHoldMs : step.holdMs}
                title={active.overrideAll && !isWait ? t.preservedTip(step.holdMs) : t.colHold}
                onChange={(e) => updateStep(idx, { holdMs: clampMs(e.target.value, 50) })}
                className="input-clean w-24 text-right tnum"
              />
            </label>

            {isLast && !isWait ? (
              <span className="text-right text-[12px] font-medium text-[var(--muted)] px-2">{t.endStep}</span>
            ) : (
              <label>{t.colDelay}
                <input
                  type="number"
                  min={0}
                  max={60000}
                  disabled={!connected || active.overrideAll}
                  value={active.overrideAll ? active.defaultDelayMs : step.delayMs}
                  title={active.overrideAll ? t.preservedTip(step.delayMs) : t.colDelay}
                  onChange={(e) => updateStep(idx, { delayMs: clampMs(e.target.value, 100) })}
                  className="input-clean w-24 text-right tnum"
                />
              </label>
            )}

            <div className="flex items-center justify-end gap-0.5 ml-auto">
              <button
                type="button"
                disabled={!connected || !!capturingTarget || idx === 0}
                onClick={() => moveStep(idx, idx - 1)}
                aria-label={t.moveLeft}
                title={t.moveLeft}
                className="btn-quiet h-8 w-8 rounded-md inline-flex items-center justify-center"
              >
                <ArrowLeft size={14} strokeWidth={1.8} />
              </button>
              <button
                type="button"
                disabled={!connected || !!capturingTarget || isLast}
                onClick={() => moveStep(idx, idx + 1)}
                aria-label={t.moveRight}
                title={t.moveRight}
                className="btn-quiet h-8 w-8 rounded-md inline-flex items-center justify-center"
              >
                <ArrowRight size={14} strokeWidth={1.8} />
              </button>
              <button
                type="button"
                disabled={!connected || active.steps.length >= 128}
                onClick={() => duplicateStep(idx)}
                aria-label={t.duplicate}
                title={t.duplicate}
                className="btn-quiet h-8 w-8 rounded-md inline-flex items-center justify-center"
              >
                <Copy size={13} strokeWidth={1.8} />
              </button>
              <button
                type="button"
                disabled={!connected}
                onClick={() => removeStep(idx)}
                aria-label={t.remove}
                title={t.remove}
                className="btn-quiet h-8 w-8 rounded-md inline-flex items-center justify-center hover:text-[var(--danger)]"
              >
                <Trash2 size={13} strokeWidth={1.8} />
              </button>
            </div>
          </div>
        </section>
      )}

      {/* Block 4: Default timing */}
      <section className="panel divide-y divide-[var(--line)]">
        <div className="px-5 py-2.5">
          <span className="section-kicker">{t.sectionDefaults}</span>
        </div>

        <div className="px-5 py-3.5 flex flex-wrap items-center justify-between gap-4">
          <div className="flex flex-wrap items-center gap-4">
            <label className="inline-flex items-center gap-2 text-[12px] font-medium text-[var(--muted)]">
              <span>{t.defaultHold}</span>
              <input
                type="number"
                min={0}
                max={60000}
                disabled={!connected}
                value={active.defaultHoldMs}
                onChange={(e) => replaceCombo({ ...active, defaultHoldMs: clampMs(e.target.value, 50) })}
                className="input-clean w-20 tnum"
              />
            </label>
            <label className="inline-flex items-center gap-2 text-[12px] font-medium text-[var(--muted)]">
              <span>{t.defaultDelay}</span>
              <input
                type="number"
                min={0}
                max={60000}
                disabled={!connected}
                value={active.defaultDelayMs}
                onChange={(e) => replaceCombo({ ...active, defaultDelayMs: clampMs(e.target.value, 100) })}
                className="input-clean w-20 tnum"
              />
            </label>
            <button
              type="button"
              disabled={!connected || active.steps.length === 0}
              onClick={applyDefaultsToAll}
              className="btn-soft"
            >
              {t.applyAll}
            </button>
          </div>

          <div className="inline-flex items-center gap-2">
            <span className="text-[13px] font-medium text-[var(--ink-2)]">{t.overrideAll}</span>
            <InfoTip text={t.overrideAllTip} />
            <ToggleSwitch
              checked={active.overrideAll}
              disabled={!connected}
              label={t.overrideAll}
              onChange={(overrideAll) => replaceCombo({ ...active, overrideAll })}
            />
          </div>
        </div>
      </section>
    </div>
  );
}
