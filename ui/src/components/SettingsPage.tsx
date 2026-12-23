import { Moon, Sun } from 'lucide-react';
import type { HydraxConfig, Lang, Theme } from '../types';
import { getDict } from '../i18n';
import { InfoTip, KeyCaptureButton, ToggleSwitch } from './Controls';

interface SettingsPageProps {
  config: HydraxConfig;
  lang: Lang;
  connected: boolean;
  capturingTarget: string | null;
  onStartCapture: (targetId: string, mode: 'hotkey' | 'key') => void;
  onCancelCapture: () => void;
  onUpdate: (next: HydraxConfig) => void;
}

export function SettingsPage({
  config,
  lang,
  connected,
  capturingTarget,
  onStartCapture,
  onCancelCapture,
  onUpdate,
}: SettingsPageProps) {
  const t = getDict(lang);

  const hotkeyRows = [
    { id: 'lockRmb', label: t.hkLock, value: config.hotkeys.lockRmb },
    { id: 'spamKey', label: t.hkSpam, value: config.hotkeys.spamKey },
    { id: 'combo', label: t.hkCombo, value: config.hotkeys.combo },
    { id: 'recordCombo', label: t.hkRecord, value: config.hotkeys.recordCombo },
    { id: 'emergencyStop', label: t.hkStop, value: config.hotkeys.emergencyStop },
  ] as const;

  return (
    <div className="space-y-4">
      {/* Hotkeys */}
      <section className="panel divide-y divide-[var(--line)]">
        <div className="px-5 py-3 text-[13px] font-medium text-[var(--muted)]">{t.hotkeysSection}</div>
        {hotkeyRows.map((row) => (
          <div key={row.id} className="flex flex-wrap items-center justify-between gap-3 px-5 py-3">
            <span className="font-medium text-[var(--ink)]">{row.label}</span>
            <KeyCaptureButton
              value={row.value}
              capturing={capturingTarget === `hk:${row.id}`}
              disabled={!connected}
              allowClear
              pressPrompt={t.pressKey}
              bindLabel={t.bindKey}
              clearLabel={t.clearKey}
              cancelLabel={t.cancel}
              onStartCapture={() => onStartCapture(`hk:${row.id}`, 'hotkey')}
              onCancelCapture={onCancelCapture}
              onClear={() => onUpdate({ ...config, hotkeys: { ...config.hotkeys, [row.id]: '' } })}
            />
          </div>
        ))}
      </section>

      {/* Window + Appearance */}
      <section className="panel divide-y divide-[var(--line)]">
        <div className="flex items-center justify-between gap-4 px-5 py-3.5">
          <div className="flex items-center gap-2">
            <span className="font-medium text-[var(--ink)]">{t.allowAnyTitle}</span>
            <InfoTip text={t.allowAnyTip} />
          </div>
          <ToggleSwitch
            checked={config.allowAnyWindow}
            disabled={!connected}
            label={t.allowAnyTitle}
            onChange={(allowAnyWindow) => onUpdate({ ...config, allowAnyWindow })}
          />
        </div>

        <div className="flex flex-wrap items-center justify-between gap-4 px-5 py-3.5">
          <span className="font-medium text-[var(--ink)]">{t.themeLabel}</span>
          <div className="inline-flex rounded-lg bg-[var(--soft)] p-0.5">
            {([
              { id: 'light', label: t.themeLight, icon: Sun },
              { id: 'dark', label: t.themeDark, icon: Moon },
            ] as const).map((opt) => {
              const Icon = opt.icon;
              const selected = config.theme === opt.id;
              return (
                <button
                  key={opt.id}
                  type="button"
                  aria-pressed={selected}
                  onClick={() => onUpdate({ ...config, theme: opt.id as Theme })}
                  className={`inline-flex items-center gap-1.5 rounded-md px-3 py-1 text-[13px] font-medium transition-colors ${
                    selected ? 'bg-[var(--card)] text-[var(--ink)] shadow-sm' : 'text-[var(--muted)] hover:text-[var(--ink)]'
                  }`}
                >
                  <Icon size={14} strokeWidth={1.5} /> {opt.label}
                </button>
              );
            })}
          </div>
        </div>

        <div className="flex flex-wrap items-center justify-between gap-4 px-5 py-3.5">
          <span className="font-medium text-[var(--ink)]">{t.langLabel}</span>
          <div className="inline-flex rounded-lg bg-[var(--soft)] p-0.5">
            {([
              { id: 'vi', label: 'Tiếng Việt' },
              { id: 'en', label: 'English' },
            ] as const).map((opt) => {
              const selected = config.lang === opt.id;
              return (
                <button
                  key={opt.id}
                  type="button"
                  aria-pressed={selected}
                  onClick={() => onUpdate({ ...config, lang: opt.id as Lang })}
                  className={`rounded-md px-3 py-1 text-[13px] font-medium transition-colors ${
                    selected ? 'bg-[var(--card)] text-[var(--ink)] shadow-sm' : 'text-[var(--muted)] hover:text-[var(--ink)]'
                  }`}
                >
                  {opt.label}
                </button>
              );
            })}
          </div>
        </div>
      </section>

      {/* About */}
      <section className="panel divide-y divide-[var(--line)]">
        <div className="flex items-center justify-between gap-2 px-5 py-3 text-[13px]">
          <span className="text-[var(--muted)]">{t.versionLabel}</span>
          <span className="font-mono font-medium text-[var(--ink)]">Hydrax v1.0.0</span>
        </div>
        <div className="flex items-center justify-between gap-2 px-5 py-3 text-[13px]">
          <span className="text-[var(--muted)]">{t.ipcLabel}</span>
          <span className="font-mono font-medium text-[var(--ink)] tnum">127.0.0.1:47750</span>
        </div>
        <div className="flex items-center justify-between gap-2 px-5 py-3 text-[13px]">
          <span className="flex items-center gap-1.5 text-[var(--muted)]">
            {t.configFileLabel}
            <InfoTip text={t.trayTip} />
          </span>
          <span className="font-mono font-medium text-[var(--ink)] truncate max-w-[65%]">
            {config.configPath || 'hydrax.ini'}
          </span>
        </div>
      </section>
    </div>
  );
}
