import type { HydraxConfig, LiveTelemetry, Lang, SpamMode } from '../types';
import { getDict } from '../i18n';
import { formatCps } from '../keys';
import { InfoTip, KeyCaptureButton, StatusChip, ToggleSwitch } from './Controls';

interface SpamKeyPageProps {
  config: HydraxConfig;
  telemetry: LiveTelemetry;
  lang: Lang;
  connected: boolean;
  capturingTarget: string | null;
  onStartCapture: (targetId: string, mode: 'hotkey' | 'key') => void;
  onCancelCapture: () => void;
  onUpdate: (next: HydraxConfig) => void;
}

export function SpamKeyPage({
  config,
  telemetry,
  lang,
  connected,
  capturingTarget,
  onStartCapture,
  onCancelCapture,
  onUpdate,
}: SpamKeyPageProps) {
  const t = getDict(lang);
  const cps = formatCps(config.spam.downMs, config.spam.upMs);

  const clampMs = (raw: string, fallback: number) => {
    const n = parseInt(raw, 10);
    if (!Number.isFinite(n)) return fallback;
    return Math.min(60000, Math.max(1, n));
  };

  return (
    <div className="space-y-4">
      <section className="panel divide-y divide-[var(--line)]">
        {/* Enable */}
        <div className="flex items-center justify-between gap-4 px-5 py-4">
          <div className="flex items-center gap-2">
            <span className="font-medium text-[var(--ink)]">{t.spamEnable}</span>
            <InfoTip text={t.spamEnableTip} />
          </div>
          <div className="flex items-center gap-3">
            <StatusChip
              kind={telemetry.spamActive ? 'spam' : 'off'}
              label={telemetry.spamActive ? t.statusSpam : t.statusOff}
            />
            <ToggleSwitch
              checked={config.spam.enabled}
              disabled={!connected}
              label={t.spamEnable}
              onChange={(enabled) => onUpdate({ ...config, spam: { ...config.spam, enabled } })}
            />
          </div>
        </div>

        {/* Keys */}
        <div className="grid grid-cols-1 divide-y divide-[var(--line)] sm:grid-cols-2 sm:divide-x sm:divide-y-0">
          <div className="flex items-center justify-between gap-3 px-5 py-4">
            <span className="font-medium text-[var(--ink)]">{t.spamHotkey}</span>
            <KeyCaptureButton
              value={config.hotkeys.spamKey}
              capturing={capturingTarget === 'hk:spamKey'}
              disabled={!connected}
              allowClear
              pressPrompt={t.pressKey}
              bindLabel={t.bindKey}
              clearLabel={t.clearKey}
              cancelLabel={t.cancel}
              onStartCapture={() => onStartCapture('hk:spamKey', 'hotkey')}
              onCancelCapture={onCancelCapture}
              onClear={() => onUpdate({ ...config, hotkeys: { ...config.hotkeys, spamKey: '' } })}
            />
          </div>

          <div className="flex items-center justify-between gap-3 px-5 py-4">
            <span className="font-medium text-[var(--ink)]">{t.spamTargetKey}</span>
            <KeyCaptureButton
              value={config.spam.key}
              capturing={capturingTarget === 'spam:key'}
              disabled={!connected}
              pressPrompt={t.pressKey}
              bindLabel={t.bindKey}
              clearLabel={t.clearKey}
              cancelLabel={t.cancel}
              onStartCapture={() => onStartCapture('spam:key', 'key')}
              onCancelCapture={onCancelCapture}
            />
          </div>
        </div>

        {/* Timings + Rate */}
        <div className="grid grid-cols-1 gap-4 px-5 py-4 sm:grid-cols-3 sm:items-end">
          <label className="space-y-1.5 block">
            <span className="text-[12px] text-[var(--muted)]">{t.spamDownMs}</span>
            <input
              type="number"
              min={1}
              max={60000}
              disabled={!connected}
              value={config.spam.downMs}
              onChange={(e) =>
                onUpdate({ ...config, spam: { ...config.spam, downMs: clampMs(e.target.value, 5) } })
              }
              className="input-clean w-full tnum"
            />
          </label>

          <label className="space-y-1.5 block">
            <span className="text-[12px] text-[var(--muted)]">{t.spamUpMs}</span>
            <input
              type="number"
              min={1}
              max={60000}
              disabled={!connected}
              value={config.spam.upMs}
              onChange={(e) =>
                onUpdate({ ...config, spam: { ...config.spam, upMs: clampMs(e.target.value, 5) } })
              }
              className="input-clean w-full tnum"
            />
          </label>

          <div
            className="flex items-baseline justify-between rounded-lg bg-[var(--soft)] px-3.5 py-2"
            title={t.cpsTip(config.spam.downMs, config.spam.upMs, cps)}
          >
            <span className="text-[12px] text-[var(--muted)]">{t.spamRate}</span>
            <span className="tnum text-[18px] font-semibold text-[var(--ink)]">
              {t.cpsUnit(cps)}
            </span>
          </div>
        </div>

        {/* Mode segmented control */}
        <div className="flex flex-wrap items-center justify-between gap-3 px-5 py-4">
          <span className="font-medium text-[var(--ink)]">{t.spamMode}</span>
          <div className="inline-flex rounded-lg bg-[var(--soft)] p-0.5">
            {([
              { id: 'toggle', label: t.spamModeToggle, tip: t.spamModeToggleTip },
              { id: 'hold', label: t.spamModeHold, tip: t.spamModeHoldTip },
            ] as const).map((opt) => {
              const selected = config.spam.mode === opt.id;
              return (
                <button
                  key={opt.id}
                  type="button"
                  title={opt.tip}
                  aria-pressed={selected}
                  disabled={!connected}
                  onClick={() =>
                    onUpdate({ ...config, spam: { ...config.spam, mode: opt.id as SpamMode } })
                  }
                  className={`rounded-md px-3.5 py-1.5 text-[13px] font-medium transition-colors duration-150 ${
                    selected
                      ? 'bg-[var(--card)] text-[var(--ink)] shadow-sm'
                      : 'text-[var(--muted)] hover:text-[var(--ink)]'
                  }`}
                >
                  {opt.label}
                </button>
              );
            })}
          </div>
        </div>

        {/* Overlay legend */}
        <div className="flex flex-wrap items-center justify-between gap-3 px-5 py-3.5 text-[12px]">
          <span className="font-medium text-[var(--ink-2)]">{t.spamOverlayLabel}</span>
          <div className="flex flex-wrap items-center gap-3 text-[var(--muted)] font-medium">
            <span className="inline-flex items-center gap-1.5">
              <i className="inline-block h-2.5 w-2.5 rounded-full bg-[#ef4444] ring-1 ring-[#0f1219]/40" />
              {t.spamOverlayRed}
            </span>
            <span className="inline-flex items-center gap-1.5">
              <i className="inline-block h-2.5 w-2.5 rounded-full bg-[#facc15] ring-1 ring-[#0f1219]/40" />
              {t.spamOverlayYellow}
            </span>
            <span className="inline-flex items-center gap-1.5">
              <i className="inline-block h-2.5 w-2.5 rounded-full bg-[#22c55e] ring-1 ring-[#0f1219]/40" />
              {t.spamOverlayGreen}
            </span>
          </div>
        </div>
      </section>
    </div>
  );
}
