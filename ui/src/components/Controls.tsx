import { Circle, CircleDot, Clock, Info, Keyboard, Lock, Play, X, Zap } from 'lucide-react';
import { formatKeyLabel } from '../keys';

export type StatusKind = 'off' | 'wait' | 'lock' | 'spam' | 'run' | 'rec';

const STATUS_MAP: Record<StatusKind, { cls: string; icon: typeof Circle }> = {
  off: { cls: 'chip-neutral', icon: Circle },
  wait: { cls: 'chip-warn', icon: Clock },
  lock: { cls: 'chip-ok', icon: Lock },
  spam: { cls: 'chip-ok', icon: Zap },
  run: { cls: 'chip-accent', icon: Play },
  rec: { cls: 'chip-danger', icon: CircleDot },
};

// Shape + colour together so colour-blind readers can tell states apart.
export function StatusChip({ kind, label }: { kind: StatusKind; label: string }) {
  const cfg = STATUS_MAP[kind];
  const Icon = cfg.icon;
  return (
    <span className={`chip ${cfg.cls}`}>
      <Icon
        size={12}
        strokeWidth={1.6}
        className={kind === 'rec' ? 'rec-dot' : undefined}
        aria-hidden="true"
      />
      <span>{label}</span>
    </span>
  );
}

export function InfoTip({ text }: { text: string }) {
  const positionTip = (button: HTMLButtonElement) => {
    const center = button.getBoundingClientRect().left + button.offsetWidth / 2;
    const left = Math.max(128, Math.min(window.innerWidth - 128, center));
    button.parentElement?.style.setProperty('--shift', `${left - center}px`);
  };

  return (
    <span className="group relative inline-flex items-center">
      <button
        type="button"
        aria-label={text}
        onMouseEnter={e => positionTip(e.currentTarget)}
        onFocus={e => positionTip(e.currentTarget)}
        className="inline-flex h-5 w-5 items-center justify-center rounded-full text-[var(--muted)] hover:bg-[var(--soft)] hover:text-[var(--ink)]"
      >
        <Info size={13} strokeWidth={1.5} />
      </button>
      <span
        role="tooltip"
        style={{ marginLeft: 'var(--shift, 0px)' }}
        className="tip-card pointer-events-none hidden absolute bottom-full left-1/2 z-40 mb-2 w-60 -translate-x-1/2 px-3 py-2 text-xs font-normal leading-relaxed opacity-0 transition-opacity duration-100 group-hover:block group-hover:opacity-100 group-focus-within:block group-focus-within:opacity-100"
      >
        {text}
      </span>
    </span>
  );
}

interface KeyCaptureButtonProps {
  value: string;
  capturing: boolean;
  disabled?: boolean;
  allowClear?: boolean;
  pressPrompt: string;
  bindLabel: string;
  clearLabel: string;
  cancelLabel: string;
  onStartCapture: () => void;
  onCancelCapture: () => void;
  onClear?: () => void;
}

export function KeyCaptureButton({
  value,
  capturing,
  disabled,
  allowClear,
  pressPrompt,
  bindLabel,
  clearLabel,
  cancelLabel,
  onStartCapture,
  onCancelCapture,
  onClear,
}: KeyCaptureButtonProps) {
  return (
    <div className="inline-flex items-center gap-1.5">
      <button
        type="button"
        disabled={disabled}
        onClick={capturing ? onCancelCapture : onStartCapture}
        title={capturing ? cancelLabel : bindLabel}
        className={`inline-flex min-w-[88px] items-center justify-center gap-1.5 rounded-lg border px-3 py-1.5 text-[13px] font-medium transition ${
          capturing
            ? 'capture-active'
            : 'border-[var(--line-strong)] bg-[var(--card)] text-[var(--ink)] hover:bg-[var(--soft)]'
        }`}
      >
        <Keyboard size={14} strokeWidth={1.4} className={capturing ? 'text-[var(--accent)]' : 'text-[var(--muted)]'} />
        <span className="tnum">{capturing ? pressPrompt : formatKeyLabel(value)}</span>
      </button>
      {allowClear && value && !capturing && (
        <button
          type="button"
          disabled={disabled}
          onClick={onClear}
          title={clearLabel}
          aria-label={clearLabel}
          className="inline-flex h-8 w-8 items-center justify-center rounded-lg border border-[var(--line)] text-[var(--muted)] hover:bg-[var(--soft)] hover:text-[var(--danger)]"
        >
          <X size={14} strokeWidth={1.5} />
        </button>
      )}
    </div>
  );
}

interface SwitchProps {
  checked: boolean;
  disabled?: boolean;
  label: string;
  onChange: (next: boolean) => void;
}

export function ToggleSwitch({ checked, disabled, label, onChange }: SwitchProps) {
  return (
    <button
      type="button"
      role="switch"
      aria-checked={checked}
      aria-label={label}
      disabled={disabled}
      onClick={() => onChange(!checked)}
      className="switch"
    >
      <span className="switch-thumb" />
    </button>
  );
}
