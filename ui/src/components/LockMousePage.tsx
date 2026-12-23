import type { HydraxConfig, LiveTelemetry, Lang } from '../types';
import { getDict } from '../i18n';
import { InfoTip, KeyCaptureButton, StatusChip, ToggleSwitch } from './Controls';

interface LockMousePageProps {
  config: HydraxConfig;
  telemetry: LiveTelemetry;
  lang: Lang;
  connected: boolean;
  capturingTarget: string | null;
  onStartCapture: (targetId: string, mode: 'hotkey' | 'key') => void;
  onCancelCapture: () => void;
  onUpdate: (next: HydraxConfig) => void;
}

export function LockMousePage({
  config,
  telemetry,
  lang,
  connected,
  capturingTarget,
  onStartCapture,
  onCancelCapture,
  onUpdate,
}: LockMousePageProps) {
  const t = getDict(lang);

  const lockKind =
    telemetry.lockState === 'lock' ? 'lock' : telemetry.lockState === 'wait' ? 'wait' : 'off';
  const lockLabel =
    telemetry.lockState === 'lock' ? t.statusLock : telemetry.lockState === 'wait' ? t.statusWait : t.statusOff;

  return (
    <div className="space-y-4">
      <section className="panel divide-y divide-[var(--line)]">
        {/* Status + Master toggle */}
        <div className="flex items-center justify-between gap-4 px-5 py-4">
          <div className="flex items-center gap-2">
            <span className="font-medium text-[var(--ink)]">{t.lockEnable}</span>
            <InfoTip text={t.lockEnableTip} />
          </div>
          <div className="flex items-center gap-3">
            <StatusChip kind={lockKind} label={lockLabel} />
            <ToggleSwitch
              checked={config.lockMouse.enabled}
              disabled={!connected}
              label={t.lockEnable}
              onChange={(enabled) =>
                onUpdate({ ...config, lockMouse: { ...config.lockMouse, enabled } })
              }
            />
          </div>
        </div>

        {/* Trigger key */}
        <div className="flex flex-wrap items-center justify-between gap-4 px-5 py-4">
          <span className="font-medium text-[var(--ink)]">{t.lockHotkey}</span>
          <KeyCaptureButton
            value={config.hotkeys.lockRmb}
            capturing={capturingTarget === 'hk:lockRmb'}
            disabled={!connected}
            allowClear
            pressPrompt={t.pressKey}
            bindLabel={t.bindKey}
            clearLabel={t.clearKey}
            cancelLabel={t.cancel}
            onStartCapture={() => onStartCapture('hk:lockRmb', 'hotkey')}
            onCancelCapture={onCancelCapture}
            onClear={() => onUpdate({ ...config, hotkeys: { ...config.hotkeys, lockRmb: '' } })}
          />
        </div>

        {/* Lock immediately */}
        <div className="flex items-center justify-between gap-4 px-5 py-4">
          <div className="flex items-center gap-2">
            <span className="font-medium text-[var(--ink)]">{t.lockImmediate}</span>
            <InfoTip text={t.lockImmediateTip} />
          </div>
          <ToggleSwitch
            checked={config.lockMouse.lockImmediately}
            disabled={!connected}
            label={t.lockImmediate}
            onChange={(lockImmediately) =>
              onUpdate({ ...config, lockMouse: { ...config.lockMouse, lockImmediately } })
            }
          />
        </div>
      </section>

      {/* State key legend (wordless) */}
      <section className="panel grid grid-cols-3 divide-x divide-[var(--line)]">
        {[
          { kind: 'off' as const, chip: t.statusOff, label: t.lockStateOffDesc },
          { kind: 'wait' as const, chip: t.statusWait, label: t.lockStateWaitDesc },
          { kind: 'lock' as const, chip: t.statusLock, label: t.lockStateLockDesc },
        ].map((st) => (
          <div key={st.kind} className="px-4 py-3.5 flex flex-col gap-1.5">
            <StatusChip kind={st.kind} label={st.chip} />
            <span className="text-[12px] text-[var(--muted)]">{st.label}</span>
          </div>
        ))}
      </section>
    </div>
  );
}
