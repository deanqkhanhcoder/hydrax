import { useEffect, useRef, useState } from 'react';
import type { ComboProfile, Lang } from '../types';
import { getDict } from '../i18n';
import { computeComboTotalMs, formatDurationCompact, formatMsExact, stepEffectiveMs, stepLabel } from '../keys';

interface TimelineBarProps {
  profile: ComboProfile;
  lang: Lang;
  running: boolean;
  activeStepIndex: number;
  selected?: number;
  onSelect?: (index: number) => void;
  onMove?: (from: number, to: number) => void;
  action: React.ReactNode;
}

export function TimelineBar({
  profile, lang, running, activeStepIndex, selected, onSelect, onMove, action,
}: TimelineBarProps) {
  const t = getDict(lang);
  const [drag, setDrag] = useState<number | null>(null);
  const [over, setOver] = useState<number | null>(null);
  const [preview, setPreview] = useState<string | null>(null);
  const track = useRef<HTMLDivElement>(null);
  const total = computeComboTotalMs(profile);
  const current = running ? activeStepIndex : selected;
  useEffect(() => {
    if (current !== undefined) {
      const row = track.current;
      const clip = row?.children[current];
      if (!row || !clip) return;
      const bounds = row.getBoundingClientRect();
      const { left, right } = clip.getBoundingClientRect();
      if (left < bounds.left) row.scrollLeft += left - bounds.left;
      if (right > bounds.right) row.scrollLeft += right - bounds.right;
    }
  }, [current]);

  const endDrag = () => {
    setDrag(null);
    setOver(null);
  };

  let elapsed = 0;
  return (
    <section className="panel timeline">
      <div className="flex items-center gap-3">
        <div className="min-w-0 mr-auto">
          <h2 className="truncate font-semibold">{preview ?? profile.name}</h2>
          <div className="text-xs text-[var(--muted)] mt-1" title={formatMsExact(total)}>
            {t.stepsUnit(profile.steps.length)} · {formatDurationCompact(total)}
            {profile.overrideAll && ` · ${t.vsSaved(computeComboTotalMs(profile, true))}`}
          </div>
        </div>
        {action}
      </div>
      <div ref={track} className="track">
        {profile.steps.length === 0 && <span className="m-auto text-[var(--muted)]">{t.noSteps}</span>}
        {profile.steps.map((step, i) => {
          const ms = stepEffectiveMs(profile, step, i);
          const start = elapsed;
          elapsed += ms.total;
          const label = step.type === 'wait' ? t.typeWait : stepLabel(step);
          const tip = t.stepTip(i + 1, label, ms.hold, ms.delay);
          return (
            <button key={i} type="button" title={tip} aria-label={tip}
              className="clip" style={{ flexGrow: ms.total || 1 }}
              aria-pressed={selected === undefined ? undefined : selected === i}
              data-running={running && current === i}
              data-dragging={drag === i} data-over={over === i && drag !== i}
              draggable={!!onMove}
              onClick={() => onSelect?.(i)}
              onFocus={() => !onSelect && setPreview(tip)}
              onBlur={() => setPreview(null)}
              onMouseEnter={() => !onSelect && setPreview(tip)}
              onMouseLeave={() => setPreview(null)}
              onDragStart={e => {
                e.dataTransfer.effectAllowed = 'move';
                e.dataTransfer.setData('text/plain', String(i));
                setDrag(i);
              }}
              onDragOver={e => {
                if (drag === null) return;
                e.preventDefault();
                setOver(i);
              }}
              onDrop={e => {
                e.preventDefault();
                if (drag !== null) onMove?.(drag, i);
                endDrag();
              }}
              onDragEnd={endDrag}>
              <small>{start / 1000}s</small>
              <span className="clip-body">
                <strong className="truncate">{label}</strong>
                <span>{ms.total} ms</span>
                <i style={{width: `${ms.total ? ms.hold / ms.total * 100 : 0}%`}} />
              </span>
            </button>
          );
        })}
      </div>
    </section>
  );
}
