import { useEffect, useMemo, useRef, useState } from 'react';
import { Minus, MousePointer2, Pause, Plus, Maximize2 } from 'lucide-react';
import type { ComboProfile, Lang, StepType } from '../types';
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
  title?: string;
  action?: React.ReactNode;
}

type ClipKind = 'key' | 'mouse' | 'rest';

interface TimelineSegment {
  id: string;
  stepIndex: number;
  kind: ClipKind;
  stepType: StepType;
  isDelay: boolean;
  label: string;
  startMs: number;
  durationMs: number;
  tip: string;
}

const ZOOM_STEPS = [0.22, 0.35, 0.55, 0.85, 1.3, 2.0]; // px per ms (default ~0.35)
const DEFAULT_ZOOM_IDX = 1;
const MIN_ACTION_PX = 52;
const MIN_REST_PX = 40;

function pickTickInterval(pxPerMs: number): number {
  const candidates = [50, 100, 200, 250, 500, 1000, 2000, 5000, 10000];
  for (const ms of candidates) {
    if (ms * pxPerMs >= 64) return ms;
  }
  return 10000;
}

function formatRulerTick(ms: number): string {
  if (ms === 0) return '0s';
  if (ms >= 1000 && ms % 1000 === 0) return `${ms / 1000}s`;
  if (ms >= 1000) return `${(ms / 1000).toFixed(1)}s`;
  return `${ms}ms`;
}

export function TimelineBar({
  profile,
  lang,
  running,
  activeStepIndex,
  selected,
  onSelect,
  onMove,
  title,
  action,
}: TimelineBarProps) {
  const t = getDict(lang);
  const [drag, setDrag] = useState<number | null>(null);
  const [over, setOver] = useState<number | null>(null);
  const [preview, setPreview] = useState<string | null>(null);
  const [zoomIdx, setZoomIdx] = useState<number>(DEFAULT_ZOOM_IDX);
  const [fitMode, setFitMode] = useState<boolean>(false);
  const [viewportWidth, setViewportWidth] = useState<number>(720);
  const scrollRef = useRef<HTMLDivElement>(null);

  const total = computeComboTotalMs(profile);
  const current = running ? activeStepIndex : selected;

  // Measure timeline viewport for Fit zoom mode.
  useEffect(() => {
    const el = scrollRef.current;
    if (!el) return;
    const update = () => setViewportWidth(Math.max(240, el.clientWidth - 24));
    update();
    const ro = new ResizeObserver(update);
    ro.observe(el);
    return () => ro.disconnect();
  }, []);

  // Build separate sequential Action (Hold) and Rest (Delay/Wait) segments.
  const segments = useMemo<TimelineSegment[]>(() => {
    const out: TimelineSegment[] = [];
    let elapsed = 0;
    profile.steps.forEach((step, i) => {
      const ms = stepEffectiveMs(profile, step, i);
      if (step.type === 'wait') {
        const dur = Math.max(0, ms.delay);
        out.push({
          id: `${i}-wait`,
          stepIndex: i,
          kind: 'rest',
          stepType: 'wait',
          isDelay: false,
          label: t.typeWait,
          startMs: elapsed,
          durationMs: dur,
          tip: t.stepTip(i + 1, t.typeWait, 0, ms.delay),
        });
        elapsed += dur;
        return;
      }

      const label = stepLabel(step);
      const isMouse = step.type === 'lmb' || step.type === 'rmb';
      const tip = t.stepTip(i + 1, label, ms.hold, ms.delay);
      out.push({
        id: `${i}-act`,
        stepIndex: i,
        kind: isMouse ? 'mouse' : 'key',
        stepType: step.type,
        isDelay: false,
        label,
        startMs: elapsed,
        durationMs: Math.max(0, ms.hold),
        tip,
      });
      elapsed += Math.max(0, ms.hold);

      if (ms.delay > 0) {
        out.push({
          id: `${i}-gap`,
          stepIndex: i,
          kind: 'rest',
          stepType: step.type,
          isDelay: true,
          label: `${ms.delay}ms`,
          startMs: elapsed,
          durationMs: ms.delay,
          tip: t.delayTip(i + 1, ms.delay),
        });
        elapsed += ms.delay;
      }
    });
    return out;
  }, [profile, t]);

  const basePxPerMs = useMemo(() => {
    if (fitMode && total > 0) {
      return Math.max(0.08, Math.min(2.0, viewportWidth / total));
    }
    return ZOOM_STEPS[zoomIdx];
  }, [fitMode, total, viewportWidth, zoomIdx]);

  // Compute rendered pixel widths and cumulative X positions so playhead & ruler align cleanly.
  const layout = useMemo(() => {
    let x = 0;
    const items = segments.map((seg) => {
      const minW = seg.kind === 'rest' ? MIN_REST_PX : MIN_ACTION_PX;
      const rawW = seg.durationMs * basePxPerMs;
      const width = Math.max(minW, Math.round(rawW));
      const left = x;
      x += width + 3; // 3px crisp clip gap like an NLE timeline
      return { seg, left, width };
    });
    const trackWidth = Math.max(viewportWidth, x);
    return { items, trackWidth };
  }, [segments, basePxPerMs, viewportWidth]);

  // Playhead sits at the left edge of the active/running or selected step's first segment.
  const playheadX = useMemo(() => {
    if (current === undefined || current < 0) return 0;
    const target = layout.items.find((it) => it.seg.stepIndex === current && !it.seg.isDelay);
    return target ? target.left : 0;
  }, [layout.items, current]);

  // Build ruler ticks aligned with the rendered clips' actual start times (plus subdivisions).
  const ticks = useMemo(() => {
    if (layout.items.length === 0) return [{ left: 0, label: '0s', major: true }];
    const stepMs = pickTickInterval(basePxPerMs);
    const out: { left: number; label: string; major: boolean }[] = [];
    const lastEnd = total;
    const pxPerTotalMs = total > 0 ? layout.trackWidth / total : 1;

    // If segments are heavily clamped to minW, anchor major ticks directly at segment starts.
    const clampedHeavily = layout.trackWidth > Math.max(viewportWidth, total * basePxPerMs) * 1.15;
    if (clampedHeavily) {
      let lastLeft = -999;
      for (const it of layout.items) {
        if (it.seg.isDelay) continue;
        if (it.left - lastLeft >= 48) {
          out.push({ left: it.left, label: formatRulerTick(it.seg.startMs), major: true });
          lastLeft = it.left;
        }
      }
      return out;
    }

    const minorMs = Math.max(25, Math.round(stepMs / 2));
    for (let ms = 0; ms <= lastEnd + stepMs; ms += minorMs) {
      const left = Math.round(ms * pxPerTotalMs);
      if (left > layout.trackWidth) break;
      const major = ms % stepMs === 0;
      out.push({ left, label: major ? formatRulerTick(ms) : '', major });
    }
    return out;
  }, [layout.items, layout.trackWidth, basePxPerMs, total, viewportWidth]);

  // Auto-scroll active/selected clip into view.
  useEffect(() => {
    if (current === undefined || current < 0) return;
    const row = scrollRef.current;
    const target = layout.items.find((it) => it.seg.stepIndex === current && !it.seg.isDelay);
    if (!row || !target) return;
    const viewLeft = row.scrollLeft;
    const viewRight = viewLeft + row.clientWidth;
    if (target.left < viewLeft + 24) {
      row.scrollLeft = Math.max(0, target.left - 24);
    } else if (target.left + target.width > viewRight - 24) {
      row.scrollLeft = target.left + target.width - row.clientWidth + 24;
    }
  }, [current, layout.items]);

  const endDrag = () => {
    setDrag(null);
    setOver(null);
  };

  const handleZoomOut = () => {
    setFitMode(false);
    setZoomIdx((z) => Math.max(0, z - 1));
  };
  const handleZoomIn = () => {
    setFitMode(false);
    setZoomIdx((z) => Math.min(ZOOM_STEPS.length - 1, z + 1));
  };
  const handleFit = () => setFitMode((v) => !v);

  return (
    <section className="panel timeline">
      {/* Header row */}
      <div className="timeline-head">
        <div className="min-w-0 mr-auto">
          <div className="flex items-center gap-2">
            <h2 className="truncate font-semibold text-[15px] text-[var(--ink)]">
              {preview ?? title ?? profile.name}
            </h2>
          </div>
          <div className="text-xs text-[var(--muted)] mt-0.5 tnum" title={formatMsExact(total)}>
            {profile.name} · {t.stepsUnit(profile.steps.length)} · {formatDurationCompact(total)}
            {profile.overrideAll && ` · ${t.vsSaved(computeComboTotalMs(profile, true))}`}
          </div>
        </div>

        {/* Zoom controls */}
        <div className="nle-zoom" aria-label="Zoom">
          <button
            type="button"
            onClick={handleZoomOut}
            disabled={!fitMode && zoomIdx === 0}
            title={t.zoomOut}
            aria-label={t.zoomOut}
            className="btn-quiet h-7 w-7 rounded inline-flex items-center justify-center"
          >
            <Minus size={13} strokeWidth={2} />
          </button>
          <button
            type="button"
            onClick={handleFit}
            aria-pressed={fitMode}
            title={t.zoomFit}
            className={`nle-fit-btn ${fitMode ? 'is-active' : ''}`}
          >
            <Maximize2 size={11} strokeWidth={2} />
            <span>{fitMode ? t.zoomFit : `${Math.round(ZOOM_STEPS[zoomIdx] / ZOOM_STEPS[DEFAULT_ZOOM_IDX] * 100)}%`}</span>
          </button>
          <button
            type="button"
            onClick={handleZoomIn}
            disabled={!fitMode && zoomIdx === ZOOM_STEPS.length - 1}
            title={t.zoomIn}
            aria-label={t.zoomIn}
            className="btn-quiet h-7 w-7 rounded inline-flex items-center justify-center"
          >
            <Plus size={13} strokeWidth={2} />
          </button>
        </div>

        {action}
      </div>

      {/* Video-editor track canvas */}
      <div className="nle-shell">
        <div ref={scrollRef} className="nle-scroll">
          <div className="nle-stage" style={{ width: layout.trackWidth + 24 }}>
            {/* Time ruler */}
            <div className="nle-ruler" aria-hidden="true">
              {ticks.map((tick, idx) => (
                <div
                  key={`${tick.left}-${idx}`}
                  className={`nle-tick ${tick.major ? 'is-major' : ''}`}
                  style={{ left: tick.left + 12 }}
                >
                  {tick.major && <span>{tick.label}</span>}
                </div>
              ))}
            </div>

            {/* Playhead indicator */}
            {layout.items.length > 0 && (
              <div
                className="nle-playhead"
                data-running={running}
                style={{ left: playheadX + 12 }}
                aria-hidden="true"
              />
            )}

            {/* Clip lane */}
            <div className="nle-lane">
              {profile.steps.length === 0 && (
                <span className="nle-empty">{t.noSteps}</span>
              )}
              {layout.items.map(({ seg, left, width }) => {
                const isSelected = selected !== undefined && selected === seg.stepIndex;
                const isRunning = running && activeStepIndex === seg.stepIndex;
                const canDrag = !!onMove && !seg.isDelay;
                return (
                  <button
                    key={seg.id}
                    type="button"
                    title={seg.tip}
                    aria-label={seg.tip}
                    className={`nle-clip nle-clip-${seg.kind}`}
                    style={{ left: left + 12, width }}
                    aria-pressed={selected === undefined ? undefined : isSelected}
                    data-delay={seg.isDelay}
                    data-running={isRunning}
                    data-dragging={drag === seg.stepIndex && !seg.isDelay}
                    data-over={over === seg.stepIndex && drag !== null && drag !== seg.stepIndex && !seg.isDelay}
                    draggable={canDrag}
                    onClick={() => onSelect?.(seg.stepIndex)}
                    onFocus={() => !onSelect && setPreview(seg.tip)}
                    onBlur={() => setPreview(null)}
                    onMouseEnter={() => !onSelect && setPreview(seg.tip)}
                    onMouseLeave={() => setPreview(null)}
                    onDragStart={(e) => {
                      if (!canDrag) return;
                      e.dataTransfer.effectAllowed = 'move';
                      e.dataTransfer.setData('text/plain', String(seg.stepIndex));
                      setDrag(seg.stepIndex);
                    }}
                    onDragOver={(e) => {
                      if (drag === null || seg.isDelay) return;
                      e.preventDefault();
                      setOver(seg.stepIndex);
                    }}
                    onDrop={(e) => {
                      if (seg.isDelay) return;
                      e.preventDefault();
                      if (drag !== null) onMove?.(drag, seg.stepIndex);
                      endDrag();
                    }}
                    onDragEnd={endDrag}
                  >
                    {seg.kind === 'rest' ? (
                      <>
                        <span className="nle-rest-row">
                          <Pause size={10} strokeWidth={2.2} />
                          <span className="truncate">{seg.stepType === 'wait' ? t.typeWait : t.trackDelay}</span>
                        </span>
                        <span className="nle-dur tnum">{seg.durationMs}ms</span>
                      </>
                    ) : (
                      <>
                        <span className="nle-clip-top">
                          <span className="nle-idx tnum">#{seg.stepIndex + 1}</span>
                          {seg.kind === 'mouse' && <MousePointer2 size={11} strokeWidth={2.2} />}
                        </span>
                        <strong className="truncate">{seg.label}</strong>
                        <span className="nle-dur tnum">{seg.durationMs}ms</span>
                      </>
                    )}
                  </button>
                );
              })}
            </div>
          </div>
        </div>
      </div>

      {/* Compact legend bar */}
      <div className="nle-legend">
        <span><i className="dot-key" />{t.trackAction}</span>
        <span><i className="dot-mouse" />LMB / RMB</span>
        <span><i className="dot-rest" />{t.trackDelay} / {t.typeWait}</span>
      </div>
    </section>
  );
}
