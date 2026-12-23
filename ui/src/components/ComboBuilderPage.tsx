import { useState } from 'react';
import {
  ArrowDown,
  ArrowUp,
  CircleDot,
  Copy,
  GripVertical,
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
  formatMsExact,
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
  const [dragIdx, setDragIdx] = useState<number | null>(null);
  const [overIdx, setOverIdx] = useState<number | null>(null);

  const active = config.combos.find((c) => c.id === config.activeComboId) ?? config.combos[0];
  if (!active) return null;

  const totalMs = computeComboTotalMs(active);
  const savedMs = computeComboTotalMs(active, true);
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
    onUpdate({ ...config, combos: [...config.combos, copy], activeComboId: id });
  };

  const deleteProfile = () => {
    if (config.combos.length <= 1) return;
    if (!window.confirm(t.confirmDeleteProfile)) return;
    const combos = config.combos.filter((c) => c.id !== active.id);
    onUpdate({ ...config, combos, activeComboId: combos[0].id });
  };

  const updateStep = (idx: number, patch: Partial<ComboStep>) => {
    const steps = active.steps.map((s, i) => (i === idx ? { ...s, ...patch } : s));
    replaceCombo({ ...active, steps });
  };

  const addStep = () => {
    const nextStep: ComboStep = {
      type: 'key',
      key: 'c',
      holdMs: active.defaultHoldMs,
      delayMs: active.defaultDelayMs,
    };
    replaceCombo({ ...active, steps: [...active.steps, nextStep] });
  };

  const duplicateStep = (idx: number) => {
    const steps = [...active.steps];
    steps.splice(idx + 1, 0, { ...steps[idx] });
    replaceCombo({ ...active, steps });
  };

  const removeStep = (idx: number) => {
    replaceCombo({ ...active, steps: active.steps.filter((_, i) => i !== idx) });
  };

  const moveStep = (from: number, to: number) => {
    if (from === to || to < 0 || to >= active.steps.length) return;
    const steps = [...active.steps];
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

      {/* Profile toolbar */}
      <section className="panel divide-y divide-[var(--line)]">
        <div className="flex flex-wrap items-center justify-between gap-2 px-5 py-3.5">
          <div className="flex flex-wrap items-center gap-1.5 min-w-0">
            {config.combos.map((c) => {
              const isSelected = c.id === active.id;
              return (
                <button
                  key={c.id}
                  type="button"
                  aria-pressed={isSelected}
                  onClick={() => onUpdate({ ...config, activeComboId: c.id })}
                  className={`profile-pill inline-flex items-center gap-1.5 rounded-lg px-3 py-1.5 text-[13px] font-medium transition-colors duration-150 ${
                    isSelected ? 'is-selected' : ''
                  }`}
                >
                  <span className="truncate max-w-[180px]">{c.name}</span>
                  <span className="tnum font-mono text-[11px] text-[var(--muted)]">{c.steps.length}</span>
                </button>
              );
            })}
          </div>

          <div className="flex items-center gap-1">
            <button
              type="button"
              disabled={!connected}
              onClick={createProfile}
              className="btn-soft rounded-lg px-2.5 py-1.5 text-[12px] inline-flex items-center gap-1"
            >
              <Plus size={13} strokeWidth={1.6} /> {t.newProfile}
            </button>
            <button
              type="button"
              disabled={!connected}
              onClick={duplicateProfile}
              title={t.duplicateProfile}
              aria-label={t.duplicateProfile}
              className="btn-quiet rounded-lg p-1.5"
            >
              <Copy size={14} strokeWidth={1.5} />
            </button>
            <button
              type="button"
              disabled={!connected || config.combos.length <= 1}
              onClick={deleteProfile}
              title={t.deleteProfile}
              aria-label={t.deleteProfile}
              className="btn-quiet rounded-lg p-1.5 hover:text-[var(--danger)]"
            >
              <Trash2 size={14} strokeWidth={1.5} />
            </button>
          </div>
        </div>

        {/* Active profile controls */}
        <div className="flex flex-wrap items-end justify-between gap-3 px-5 py-4">
          <div className="flex flex-wrap items-end gap-3 flex-1 min-w-0">
            <label className="space-y-1 block min-w-[180px] flex-1 max-w-[280px]">
              <span className="text-[12px] text-[var(--muted)]">{t.profileName}</span>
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
              <div className="flex items-center gap-1 text-[12px] text-[var(--muted)]">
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

          <div className="flex items-center gap-2">
            {telemetry.recording ? (
              <button
                type="button"
                onClick={onStopRecord}
                className="btn-danger-soft rounded-lg px-3.5 py-2 text-[13px] inline-flex items-center gap-2 tnum"
              >
                <CircleDot size={14} strokeWidth={1.6} className="rec-dot" />
                <span>{t.recordingLive(telemetry.recordingSteps, (telemetry.recordingElapsedMs / 1000).toFixed(1))}</span>
                <Square size={12} strokeWidth={1.8} />
              </button>
            ) : (
              <div className="inline-flex items-center gap-1">
                <button
                  type="button"
                  disabled={!connected || telemetry.paused}
                  onClick={() => onStartRecord(active.id)}
                  className="btn-soft rounded-lg px-3 py-2 text-[13px] inline-flex items-center gap-1.5"
                >
                  <CircleDot size={14} strokeWidth={1.5} className="text-[var(--danger)]" />
                  <span>{t.recordStart}</span>
                  <span className="font-mono text-[11px] text-[var(--muted)]">
                    {formatKeyLabel(config.hotkeys.recordCombo)}
                  </span>
                </button>
                <InfoTip text={t.recordTip} />
              </div>
            )}

            <button
              type="button"
              disabled={!connected || telemetry.paused || active.steps.length === 0 || telemetry.comboRunning}
              onClick={onRunCombo}
              className="btn-primary rounded-lg px-3.5 py-2 text-[13px] inline-flex items-center gap-1.5"
            >
              <Play size={14} strokeWidth={1.6} /> {t.run}
            </button>
          </div>
        </div>
      </section>

      {/* Scrubbable Timeline */}
      <TimelineBar
        profile={active}
        running={isRunningActive}
        activeStepIndex={telemetry.comboStepIndex}
        title={active.name}
        emptyLabel={t.noSteps}
        savedLabel={t.vsSaved(savedMs)}
        action={
          <button
            type="button"
            disabled={!connected || active.steps.length >= 128}
            onClick={addStep}
            className="btn-primary rounded-lg px-3 py-1.5 text-[12px] inline-flex items-center gap-1"
          >
            <Plus size={14} strokeWidth={1.6} /> {t.addStep}
          </button>
        }
      />

      {/* Block Defaults strip */}
      <section className="panel px-5 py-3.5 flex flex-wrap items-center justify-between gap-4">
        <div className="flex flex-wrap items-center gap-4">
          <span className="text-[13px] font-medium text-[var(--ink-2)]">{t.blockDefaults}</span>
          <label className="inline-flex items-center gap-2 text-[12px] text-[var(--muted)]">
            <span>{t.defaultHold}</span>
            <input
              type="number"
              min={0}
              max={60000}
              disabled={!connected}
              value={active.defaultHoldMs}
              onChange={(e) => replaceCombo({ ...active, defaultHoldMs: clampMs(e.target.value, 50) })}
              className="input-clean w-20 font-mono tnum"
            />
          </label>
          <label className="inline-flex items-center gap-2 text-[12px] text-[var(--muted)]">
            <span>{t.defaultDelay}</span>
            <input
              type="number"
              min={0}
              max={60000}
              disabled={!connected}
              value={active.defaultDelayMs}
              onChange={(e) => replaceCombo({ ...active, defaultDelayMs: clampMs(e.target.value, 100) })}
              className="input-clean w-20 font-mono tnum"
            />
          </label>
          <button
            type="button"
            disabled={!connected || active.steps.length === 0}
            onClick={applyDefaultsToAll}
            className="btn-soft rounded-lg px-3 py-1.5 text-[12px]"
          >
            {t.applyAll}
          </button>
        </div>

        <div className="inline-flex items-center gap-2">
          <span className="text-[13px] text-[var(--ink-2)]">{t.overrideAll}</span>
          <InfoTip text={t.overrideAllTip} />
          <ToggleSwitch
            checked={active.overrideAll}
            disabled={!connected}
            label={t.overrideAll}
            onChange={(overrideAll) => replaceCombo({ ...active, overrideAll })}
          />
        </div>
      </section>

      {/* Hairline-divided Steps Table with 3px bottom share track */}
      <section className="panel overflow-hidden">
        <div className="flex items-center justify-between border-b border-[var(--line)] px-5 py-3">
          <div className="inline-flex items-center gap-1.5">
            <span className="text-[13px] font-medium text-[var(--ink)]">{t.stepsUnit(active.steps.length)}</span>
            <InfoTip text={t.reorderTip} />
          </div>
          <span className="tnum font-mono text-[12px] text-[var(--muted)]">{formatMsExact(totalMs)}</span>
        </div>

        {active.steps.length === 0 ? (
          <div className="px-5 py-10 text-center space-y-3">
            <div className="text-[13px] text-[var(--muted)]">{t.noSteps}</div>
            <button
              type="button"
              disabled={!connected}
              onClick={addStep}
              className="btn-primary rounded-lg px-3.5 py-2 text-[13px] inline-flex items-center gap-1.5"
            >
              <Plus size={14} strokeWidth={1.6} /> {t.addStep}
            </button>
          </div>
        ) : (
          <div>
            {/* Table head */}
            <div className="hidden md:grid grid-cols-[24px_32px_104px_1fr_92px_104px_56px_112px] items-center gap-2 border-b border-[var(--line)] px-3 py-2 text-[12px] text-[var(--muted)]">
              <span />
              <span>{t.colOrder}</span>
              <span>{t.colType}</span>
              <span>{t.colKey}</span>
              <span className="text-right">{t.colHold}</span>
              <span className="text-right">{t.colDelay}</span>
              <span className="text-right">%</span>
              <span />
            </div>

            {active.steps.map((step, idx) => {
              const isLast = idx === active.steps.length - 1;
              const isWait = step.type === 'wait';
              const eff = stepEffectiveMs(active, step, idx);
              const sharePct = totalMs > 0 ? Math.min(100, (eff.total / totalMs) * 100) : 0;
              const isStepRunning = isRunningActive && telemetry.comboStepIndex === idx;
              const capId = `step:${active.id}:${idx}`;
              const isCapturing = capturingTarget === capId;

              return (
                <div
                  key={idx}
                  draggable={connected}
                  onDragStart={() => setDragIdx(idx)}
                  onDragOver={(e) => {
                    e.preventDefault();
                    if (overIdx !== idx) setOverIdx(idx);
                  }}
                  onDragLeave={() => {
                    if (overIdx === idx) setOverIdx(null);
                  }}
                  onDrop={(e) => {
                    e.preventDefault();
                    if (dragIdx !== null && dragIdx !== idx) moveStep(dragIdx, idx);
                    setDragIdx(null);
                    setOverIdx(null);
                  }}
                  onDragEnd={() => {
                    setDragIdx(null);
                    setOverIdx(null);
                  }}
                  className={`step-row grid grid-cols-1 md:grid-cols-[24px_32px_104px_1fr_92px_104px_56px_112px] items-center gap-2 ${
                    isStepRunning ? 'is-running' : ''
                  } ${dragIdx === idx ? 'is-dragging' : ''} ${overIdx === idx && dragIdx !== idx ? 'is-drag-over' : ''}`}
                >
                  <div className="hidden md:flex items-center justify-center text-[var(--muted)] cursor-grab active:cursor-grabbing">
                    <GripVertical size={15} strokeWidth={1.3} />
                  </div>

                  <span
                    className={`tnum font-mono text-[12px] ${
                      isStepRunning ? 'font-semibold text-[var(--accent)]' : 'text-[var(--muted)]'
                    }`}
                  >
                    {idx + 1}
                  </span>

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
                    className="input-clean w-full"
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
                        className="input-clean w-24 font-mono"
                      />
                      <button
                        type="button"
                        disabled={!connected}
                        onClick={() => (isCapturing ? onCancelCapture() : onStartCapture(capId, 'key'))}
                        className={`inline-flex h-[31px] items-center gap-1 rounded-lg border px-2.5 text-[12px] font-medium transition-colors ${
                          isCapturing
                            ? 'capture-active'
                            : 'border-[var(--line-strong)] bg-[var(--card)] text-[var(--ink-2)] hover:bg-[var(--soft)]'
                        }`}
                      >
                        <Keyboard size={13} strokeWidth={1.4} />
                        <span>{isCapturing ? '...' : t.bindKey}</span>
                      </button>
                    </div>
                  ) : (
                    <span className="font-mono text-[12px] text-[var(--muted)] px-1">
                      {step.type === 'lmb' ? 'LMB' : step.type === 'rmb' ? 'RMB' : '—'}
                    </span>
                  )}

                  <input
                    type="number"
                    min={0}
                    max={60000}
                    disabled={!connected || isWait || active.overrideAll}
                    value={isWait ? 0 : active.overrideAll ? active.defaultHoldMs : step.holdMs}
                    title={active.overrideAll && !isWait ? t.preservedTip(step.holdMs) : t.colHold}
                    onChange={(e) => updateStep(idx, { holdMs: clampMs(e.target.value, 50) })}
                    className="input-clean w-full text-right font-mono tnum"
                  />

                  {isLast && !isWait ? (
                    <span className="text-right text-[12px] text-[var(--muted)] px-2">{t.endStep}</span>
                  ) : (
                    <input
                      type="number"
                      min={0}
                      max={60000}
                      disabled={!connected || active.overrideAll}
                      value={active.overrideAll ? active.defaultDelayMs : step.delayMs}
                      title={active.overrideAll ? t.preservedTip(step.delayMs) : t.colDelay}
                      onChange={(e) => updateStep(idx, { delayMs: clampMs(e.target.value, 100) })}
                      className="input-clean w-full text-right font-mono tnum"
                    />
                  )}

                  <span className="hidden md:block text-right font-mono tnum text-[12px] text-[var(--muted)]">
                    {formatShare(eff.total, totalMs)}
                  </span>

                  <div className="flex items-center justify-end gap-0.5">
                    <button
                      type="button"
                      disabled={!connected || idx === 0}
                      onClick={() => moveStep(idx, idx - 1)}
                      aria-label={t.moveUp}
                      title={t.moveUp}
                      className="btn-quiet h-7 w-7 rounded-md inline-flex items-center justify-center"
                    >
                      <ArrowUp size={14} strokeWidth={1.4} />
                    </button>
                    <button
                      type="button"
                      disabled={!connected || isLast}
                      onClick={() => moveStep(idx, idx + 1)}
                      aria-label={t.moveDown}
                      title={t.moveDown}
                      className="btn-quiet h-7 w-7 rounded-md inline-flex items-center justify-center"
                    >
                      <ArrowDown size={14} strokeWidth={1.4} />
                    </button>
                    <button
                      type="button"
                      disabled={!connected || active.steps.length >= 128}
                      onClick={() => duplicateStep(idx)}
                      aria-label={t.duplicate}
                      title={t.duplicate}
                      className="btn-quiet h-7 w-7 rounded-md inline-flex items-center justify-center"
                    >
                      <Copy size={13} strokeWidth={1.4} />
                    </button>
                    <button
                      type="button"
                      disabled={!connected}
                      onClick={() => removeStep(idx)}
                      aria-label={t.remove}
                      title={t.remove}
                      className="btn-quiet h-7 w-7 rounded-md inline-flex items-center justify-center hover:text-[var(--danger)]"
                    >
                      <Trash2 size={13} strokeWidth={1.4} />
                    </button>
                  </div>

                  {/* 3px share bar along the row bottom */}
                  <div className="step-share-track" aria-hidden="true">
                    <div className="step-share-fill" style={{ width: `${sharePct}%` }} />
                  </div>
                </div>
              );
            })}
          </div>
        )}
      </section>
    </div>
  );
}
