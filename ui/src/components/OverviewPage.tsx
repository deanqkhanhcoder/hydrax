import { Clock, ListOrdered, MousePointer2, Play, Power, ShieldAlert, Zap } from 'lucide-react';
import type { HydraxConfig, LiveTelemetry, Lang, TabId } from '../types';
import { getDict } from '../i18n';
import {
  computeComboTotalMs,
  formatCps,
  formatDurationCompact,
  formatKeyLabel,
  formatMsExact,
} from '../keys';
import { StatusChip } from './Controls';
import { TimelineBar } from './TimelineBar';

interface OverviewPageProps {
  config: HydraxConfig;
  telemetry: LiveTelemetry;
  lang: Lang;
  connected: boolean;
  onNavigate: (tab: TabId) => void;
  onAction: (action: 'toggle_lock' | 'toggle_spam' | 'run_combo' | 'emergency_stop') => void;
}

export function OverviewPage({
  config,
  telemetry,
  lang,
  connected,
  onNavigate,
  onAction,
}: OverviewPageProps) {
  const t = getDict(lang);
  const activeCombo = config.combos.find((c) => c.id === config.activeComboId) ?? config.combos[0];
  const totalMs = activeCombo ? computeComboTotalMs(activeCombo) : 0;
  const savedMs = activeCombo ? computeComboTotalMs(activeCombo, true) : 0;
  const cps = formatCps(config.spam.downMs, config.spam.upMs);

  const lockKind =
    telemetry.lockState === 'lock' ? 'lock' : telemetry.lockState === 'wait' ? 'wait' : 'off';
  const lockLabel =
    telemetry.lockState === 'lock' ? t.statusLock : telemetry.lockState === 'wait' ? t.statusWait : t.statusOff;

  return (
    <div className="space-y-4">
      {/* KPI strip: single panel with hairline dividers, action beside each number */}
      <section className="panel kpi-strip" aria-label={t.navOverview}>
        {/* Lock RMB */}
        <div className="kpi-cell">
          <div className={`kpi-inner ${telemetry.lockState !== 'off' ? 'is-selected' : ''}`}>
            <div className="flex items-center justify-between gap-2">
              <span className="inline-flex items-center gap-2 text-[13px] text-[var(--ink-2)]">
                <span className="icon-tile"><MousePointer2 size={14} strokeWidth={1.4} /></span>
                {t.kpiLock}
              </span>
              <StatusChip kind={lockKind} label={lockLabel} />
            </div>
            <div className="flex items-baseline justify-between gap-2">
              <span className="tnum text-[26px] font-semibold tracking-[-.03em] text-[var(--ink)]">
                {formatKeyLabel(config.hotkeys.lockRmb)}
              </span>
              <span className="text-[12px] text-[var(--muted)]">
                {config.lockMouse.enabled ? t.on : t.off}
              </span>
            </div>
            <div className="flex items-center gap-1.5">
              <button
                type="button"
                disabled={!connected || telemetry.paused || !config.lockMouse.enabled}
                onClick={() => onAction('toggle_lock')}
                className="btn-soft flex-1 rounded-lg px-2.5 py-1.5 text-[12px] inline-flex items-center justify-center gap-1.5"
              >
                <Power size={13} strokeWidth={1.5} /> {t.toggle}
              </button>
              <button
                type="button"
                onClick={() => onNavigate('lock')}
                className="btn-quiet rounded-lg px-2 py-1.5 text-[12px]"
              >
                {t.edit}
              </button>
            </div>
          </div>
        </div>

        {/* Spam */}
        <div className="kpi-cell">
          <div className={`kpi-inner ${telemetry.spamActive ? 'is-selected' : ''}`}>
            <div className="flex items-center justify-between gap-2">
              <span className="inline-flex items-center gap-2 text-[13px] text-[var(--ink-2)]">
                <span className="icon-tile"><Zap size={14} strokeWidth={1.4} /></span>
                {t.kpiSpam}
              </span>
              <StatusChip
                kind={telemetry.spamActive ? 'spam' : 'off'}
                label={telemetry.spamActive ? t.statusSpam : t.statusOff}
              />
            </div>
            <div
              className="flex items-baseline justify-between gap-2"
              title={t.cpsTip(config.spam.downMs, config.spam.upMs, cps)}
            >
              <span className="tnum text-[26px] font-semibold tracking-[-.03em] text-[var(--ink)]">
                {formatKeyLabel(config.spam.key)}
              </span>
              <span className="tnum text-[12px] text-[var(--muted)]">
                {formatKeyLabel(config.hotkeys.spamKey)} · {t.cpsUnit(cps)}
              </span>
            </div>
            <div className="flex items-center gap-1.5">
              <button
                type="button"
                disabled={!connected || telemetry.paused || !config.spam.enabled}
                onClick={() => onAction('toggle_spam')}
                className="btn-soft flex-1 rounded-lg px-2.5 py-1.5 text-[12px] inline-flex items-center justify-center gap-1.5"
              >
                <Power size={13} strokeWidth={1.5} /> {t.toggle}
              </button>
              <button
                type="button"
                onClick={() => onNavigate('spam')}
                className="btn-quiet rounded-lg px-2 py-1.5 text-[12px]"
              >
                {t.edit}
              </button>
            </div>
          </div>
        </div>

        {/* Combo */}
        <div className="kpi-cell">
          <div className={`kpi-inner ${telemetry.comboRunning ? 'is-selected' : ''}`}>
            <div className="flex items-center justify-between gap-2">
              <span className="inline-flex items-center gap-2 text-[13px] text-[var(--ink-2)]">
                <span className="icon-tile"><ListOrdered size={14} strokeWidth={1.4} /></span>
                {t.kpiCombo}
              </span>
              <StatusChip
                kind={telemetry.comboRunning ? 'run' : 'off'}
                label={
                  telemetry.comboRunning
                    ? `${telemetry.comboStepIndex + 1}/${telemetry.comboStepCount}`
                    : t.statusOff
                }
              />
            </div>
            <div className="flex items-baseline justify-between gap-2 min-w-0">
              <span className="truncate text-[18px] font-semibold tracking-[-.02em] text-[var(--ink)]">
                {activeCombo?.name || '—'}
              </span>
              <span className="font-mono text-[12px] text-[var(--muted)] shrink-0">
                {formatKeyLabel(config.hotkeys.combo)}
              </span>
            </div>
            <div className="flex items-center gap-1.5">
              <button
                type="button"
                disabled={!connected || telemetry.paused || !activeCombo?.steps.length || telemetry.comboRunning}
                onClick={() => onAction('run_combo')}
                className="btn-primary flex-1 rounded-lg px-2.5 py-1.5 text-[12px] inline-flex items-center justify-center gap-1.5"
              >
                <Play size={13} strokeWidth={1.5} /> {t.run}
              </button>
              <button
                type="button"
                onClick={() => onNavigate('combo')}
                className="btn-quiet rounded-lg px-2 py-1.5 text-[12px]"
              >
                {t.edit}
              </button>
            </div>
          </div>
        </div>

        {/* Duration */}
        <div className="kpi-cell">
          <div className="kpi-inner">
            <div className="flex items-center justify-between gap-2">
              <span className="inline-flex items-center gap-2 text-[13px] text-[var(--ink-2)]">
                <span className="icon-tile"><Clock size={14} strokeWidth={1.4} /></span>
                {t.kpiDuration}
              </span>
              {activeCombo?.overrideAll && (
                <span className="chip chip-accent">{t.overrideTag}</span>
              )}
            </div>
            <div className="flex items-baseline justify-between gap-2" title={formatMsExact(totalMs)}>
              <span className="tnum text-[26px] font-semibold tracking-[-.03em] text-[var(--ink)]">
                {formatDurationCompact(totalMs)}
              </span>
              <span className="tnum text-[12px] text-[var(--muted)]">
                {activeCombo ? t.stepsUnit(activeCombo.steps.length) : '—'}
              </span>
            </div>
            <div className="flex items-center justify-between gap-2 text-[12px] text-[var(--muted)] tnum min-h-[30px]">
              <span>
                {activeCombo?.overrideAll && totalMs !== savedMs
                  ? t.vsSaved(savedMs)
                  : activeCombo
                  ? formatMsExact(totalMs)
                  : '—'}
              </span>
            </div>
          </div>
        </div>
      </section>

      {/* Main view: scrubbable timeline */}
      {activeCombo && (
        <TimelineBar
          profile={activeCombo}
          running={telemetry.comboRunning && telemetry.activeComboId === activeCombo.id}
          activeStepIndex={telemetry.comboStepIndex}
          title={t.timelineTitle}
          emptyLabel={t.noSteps}
          savedLabel={t.vsSaved(savedMs)}
          action={
            <button
              type="button"
              onClick={() => onNavigate('combo')}
              className="btn-soft rounded-lg px-3 py-1.5 text-[12px]"
            >
              {t.edit}
            </button>
          }
        />
      )}

      {/* Compact Hotkey Strip */}
      <section className="panel px-5 py-4 flex flex-wrap items-center justify-between gap-3">
        <div className="flex flex-wrap items-center gap-x-5 gap-y-2">
          {[
            { label: t.hkLock, key: config.hotkeys.lockRmb },
            { label: t.hkSpam, key: config.hotkeys.spamKey },
            { label: t.hkCombo, key: config.hotkeys.combo },
            { label: t.hkRecord, key: config.hotkeys.recordCombo },
            { label: t.hkStop, key: config.hotkeys.emergencyStop },
          ].map((item, i) => (
            <div key={i} className="inline-flex items-center gap-2 text-[13px]">
              <span className="text-[var(--muted)]">{item.label}</span>
              <kbd className="rounded-md border border-[var(--line-strong)] bg-[var(--soft)] px-2 py-0.5 font-mono text-[12px] font-medium text-[var(--ink)]">
                {formatKeyLabel(item.key)}
              </kbd>
            </div>
          ))}
        </div>

        <button
          type="button"
          disabled={!connected}
          onClick={() => onAction('emergency_stop')}
          className="btn-danger-soft rounded-lg px-3 py-1.5 text-[12px] inline-flex items-center gap-1.5"
        >
          <ShieldAlert size={13} strokeWidth={1.5} /> {t.stopLabel}
        </button>
      </section>
    </div>
  );
}
