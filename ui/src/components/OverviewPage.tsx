import { ChevronRight, MousePointer2, PanelsTopLeft, Play, Power, Zap } from 'lucide-react';
import type { HydraxConfig, LiveTelemetry, Lang, TabId } from '../types';
import { getDict } from '../i18n';
import { formatCps, formatKeyLabel } from '../keys';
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
  const { lockState, spamActive, comboRunning, recording } = telemetry;
  const rows = [
    {
      id: 'lock', icon: MousePointer2, label: t.navLock, key: config.hotkeys.lockRmb,
      detail: 'RMB', enabled: config.lockMouse.enabled, kind: lockState,
      status: lockState === 'lock' ? t.statusLock : lockState === 'wait' ? t.statusWait : t.statusOff,
      action: 'toggle_lock',
    },
    {
      id: 'spam', icon: Zap, label: t.navSpam, key: config.hotkeys.spamKey,
      detail: `${formatKeyLabel(config.spam.key)} · ${t.cpsUnit(formatCps(config.spam.downMs, config.spam.upMs))}`,
      enabled: config.spam.enabled, kind: spamActive ? 'spam' : 'off',
      status: spamActive ? t.statusSpam : t.statusOff, action: 'toggle_spam',
    },
    {
      id: 'combo', icon: PanelsTopLeft, label: t.navCombo, key: config.hotkeys.combo,
      detail: activeCombo?.name, enabled: !!activeCombo?.steps.length,
      kind: recording ? 'rec' : comboRunning ? 'run' : 'off',
      status: recording ? t.statusRec : comboRunning ? `${telemetry.comboStepIndex + 1}/${telemetry.comboStepCount}` : t.statusOff,
      action: 'run_combo',
    },
  ] as const;

  return (
    <>
      <section className="panel divide-y divide-[var(--line)]">
        {rows.map(({id, icon: Icon, label, key, detail, enabled, kind, status, action}) => (
          <div className="macro" key={id}>
            <button className="macro-name" onClick={() => onNavigate(id)}>
              <Icon size={18}/>{label}<ChevronRight size={14}/>
            </button>
            <span className="truncate text-[var(--muted)]">{detail}</span>
            <kbd>{formatKeyLabel(key)}</kbd>
            <StatusChip kind={kind} label={enabled ? status : t.off} />
            <button className={id === 'combo' ? 'btn-primary' : 'btn-soft'}
              disabled={!connected || telemetry.paused || !enabled || (id === 'combo' && (comboRunning || recording))}
              onClick={() => onAction(action)}>
              {id === 'combo' ? <Play size={14}/> : <Power size={14}/>}
              {id === 'combo' ? t.run : kind === 'off' ? t.start : t.stopLabel}
            </button>
          </div>
        ))}
      </section>
      {activeCombo && (
        <TimelineBar
          profile={activeCombo}
          lang={lang}
          title={t.sectionTimeline}
          running={comboRunning && telemetry.activeComboId === activeCombo.id}
          activeStepIndex={telemetry.comboStepIndex}
          action={
            <div className="flex items-center gap-2">
              <button
                type="button"
                className="btn-primary"
                disabled={!connected || telemetry.paused || activeCombo.steps.length === 0 || comboRunning || recording}
                onClick={() => onAction('run_combo')}
              >
                <Play size={14} />
                {t.run}
              </button>
              <button type="button" className="btn-soft" onClick={() => onNavigate('combo')}>
                {t.edit}
                <ChevronRight size={14} />
              </button>
            </div>
          }
        />
      )}
    </>
  );
}
