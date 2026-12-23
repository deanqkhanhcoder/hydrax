import { useState } from 'react';
import type { ComboProfile } from '../types';
import {
  computeComboTotalMs,
  formatDurationCompact,
  formatMsExact,
  stepEffectiveMs,
  stepLabel,
} from '../keys';

interface TimelineBarProps {
  profile: ComboProfile;
  running: boolean;
  activeStepIndex: number;
  title: string;
  emptyLabel: string;
  savedLabel?: string;
  action?: React.ReactNode;
}

export function TimelineBar({
  profile,
  running,
  activeStepIndex,
  title,
  emptyLabel,
  savedLabel,
  action,
}: TimelineBarProps) {
  const [hoverIdx, setHoverIdx] = useState<number | null>(null);
  const totalMs = computeComboTotalMs(profile);
  const savedMs = computeComboTotalMs(profile, true);
  const n = profile.steps.length;

  const focusedIdx = hoverIdx ?? (running && activeStepIndex >= 0 ? activeStepIndex : null);
  const focusedStep = focusedIdx !== null ? profile.steps[focusedIdx] : null;
  const focusedTiming =
    focusedIdx !== null && focusedStep
      ? stepEffectiveMs(profile, focusedStep, focusedIdx)
      : null;

  const headlineLabel = focusedStep && focusedIdx !== null
    ? `#${focusedIdx + 1} · ${stepLabel(focusedStep)}`
    : title;

  const headlineValue = focusedTiming
    ? focusedStep?.type === 'wait'
      ? `Wait ${formatMsExact(focusedTiming.delay)}`
      : `${formatMsExact(focusedTiming.hold)}${focusedTiming.delay > 0 ? ` + ${formatMsExact(focusedTiming.delay)}` : ''}`
    : formatDurationCompact(totalMs);

  const headlineSub = focusedTiming
    ? formatMsExact(focusedTiming.total)
    : profile.overrideAll && totalMs !== savedMs && savedLabel
    ? `${formatMsExact(totalMs)} · ${savedLabel}`
    : formatMsExact(totalMs);

  return (
    <section
      className="panel p-5 space-y-4"
      aria-label={`${title}: ${n} steps, ${formatMsExact(totalMs)}`}
    >
      <div className="flex flex-wrap items-start justify-between gap-3">
        <div aria-live="polite" className="min-w-0">
          <div className="text-[13px] font-normal text-[var(--muted)]">{headlineLabel}</div>
          <div className="flex items-baseline gap-2.5">
            <span className="tnum text-[26px] font-semibold tracking-[-.03em] text-[var(--ink)] leading-tight">
              {headlineValue}
            </span>
            <span className="tnum text-[12px] text-[var(--muted)]">{headlineSub}</span>
          </div>
        </div>
        {action}
      </div>

      {n === 0 ? (
        <div className="rounded-xl border border-dashed border-[var(--line-strong)] px-4 py-6 text-center text-[13px] text-[var(--muted)]">
          {emptyLabel}
        </div>
      ) : (
        <div
          className="space-y-2.5"
          onPointerLeave={() => setHoverIdx(null)}
        >
          {/* Proportional bar with interactive hover scrub */}
          <div className="flex h-11 w-full min-w-0 items-stretch gap-1 overflow-hidden rounded-xl bg-[var(--soft)] p-1.5">
            {profile.steps.map((step, i) => {
              const eff = stepEffectiveMs(profile, step, i);
              const isWait = step.type === 'wait';
              const isLit = focusedIdx === i;
              const isDim = focusedIdx !== null && focusedIdx !== i;
              const holdWeight = isWait ? 0 : Math.max(eff.hold, 42);
              const delayWeight = eff.delay > 0 ? Math.max(eff.delay, 18) : 0;

              const holdClass = isLit
                ? 'tl-lit'
                : isDim
                ? 'tl-dim'
                : step.type === 'lmb' || step.type === 'rmb'
                ? 'tl-mouse'
                : 'tl-key';

              return (
                <div
                  key={i}
                  className="contents"
                  onPointerEnter={() => setHoverIdx(i)}
                >
                  {!isWait && (
                    <button
                      type="button"
                      onFocus={() => setHoverIdx(i)}
                      onBlur={() => setHoverIdx(null)}
                      aria-label={`#${i + 1} ${stepLabel(step)}, hold ${eff.hold} ms, delay ${eff.delay} ms`}
                      style={{ flexGrow: holdWeight, flexBasis: 0 }}
                      className={`flex min-w-0 items-center justify-center rounded-lg px-0.5 sm:px-1 font-mono text-[10px] sm:text-[11px] font-medium transition-colors duration-150 ${holdClass}`}
                    >
                      <span className="truncate">{stepLabel(step)}</span>
                    </button>
                  )}
                  {delayWeight > 0 && (
                    <button
                      type="button"
                      onFocus={() => setHoverIdx(i)}
                      onBlur={() => setHoverIdx(null)}
                      aria-label={isWait ? `#${i + 1} Wait ${eff.delay} ms` : `Delay ${eff.delay} ms`}
                      style={{ flexGrow: delayWeight, flexBasis: 0 }}
                      className={`flex min-w-0 items-center justify-center rounded-md font-mono text-[10px] tnum transition-colors duration-150 ${
                        isLit && isWait ? 'tl-gap-lit' : isLit ? 'tl-gap-lit' : 'tl-gap'
                      }`}
                    >
                      {eff.delay >= 200 ? <span className="hidden sm:inline truncate">{eff.delay}</span> : null}
                    </button>
                  )}
                </div>
              );
            })}
          </div>

          {/* Compact sequence index chips */}
          <div className="flex flex-wrap items-center gap-x-1.5 gap-y-1 text-[12px] font-mono tnum">
            {profile.steps.map((step, i) => {
              const eff = stepEffectiveMs(profile, step, i);
              const isLit = focusedIdx === i;
              return (
                <span key={i} className="inline-flex items-center gap-1">
                  <button
                    type="button"
                    onPointerEnter={() => setHoverIdx(i)}
                    onFocus={() => setHoverIdx(i)}
                    onBlur={() => setHoverIdx(null)}
                    className={`seq-chip rounded-md px-1.5 py-0.5 transition-colors duration-150 ${
                      isLit ? 'is-lit' : ''
                    }`}
                  >
                    {stepLabel(step)}
                  </button>
                  {i + 1 < n && (
                    <span className="text-[11px] text-[var(--muted)]">
                      {eff.delay > 0 ? `${eff.delay}` : '·'}
                    </span>
                  )}
                </span>
              );
            })}
          </div>
        </div>
      )}
    </section>
  );
}
