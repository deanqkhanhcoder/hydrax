import { useEffect, useRef, useState } from 'react';
import {
  AlertTriangle,
  CheckCircle2,
  LayoutDashboard,
  ListOrdered,
  Menu,
  Moon,
  MousePointer2,
  Pause,
  Play,
  Settings,
  ShieldAlert,
  Sun,
  X,
  Zap,
} from 'lucide-react';
import type { HydraxConfig, LiveTelemetry, TabId, Theme, Lang } from './types';
import { DEFAULT_TELEMETRY } from './types';
import { getDict } from './i18n';
import { formatKeyLabel } from './keys';
import { OverviewPage } from './components/OverviewPage';
import { LockMousePage } from './components/LockMousePage';
import { SpamKeyPage } from './components/SpamKeyPage';
import { ComboBuilderPage } from './components/ComboBuilderPage';
import { SettingsPage } from './components/SettingsPage';

const SESSION_TOKEN_KEY = 'hydrax_session_token';

function resolveSessionToken(): string {
  try {
    const hash = window.location.hash;
    if (hash.startsWith('#')) {
      const tok = new URLSearchParams(hash.slice(1)).get('token');
      if (tok) {
        try { sessionStorage.setItem(SESSION_TOKEN_KEY, tok); } catch { /* ignore */ }
        window.history.replaceState(null, '', window.location.pathname + window.location.search);
        return tok;
      }
    }
    return sessionStorage.getItem(SESSION_TOKEN_KEY) ?? '';
  } catch {
    return '';
  }
}

const FALLBACK_CONFIG: HydraxConfig = {
  allowAnyWindow: false,
  theme: 'light',
  lang: 'vi',
  activeComboId: 'default-blox',
  hotkeys: {
    lockRmb: 'F1',
    spamKey: 'XButton1',
    combo: 'XButton2',
    emergencyStop: 'F10',
    recordCombo: 'F9',
  },
  lockMouse: { enabled: true, lockImmediately: false },
  spam: { enabled: true, key: 'r', downMs: 5, upMs: 5, mode: 'toggle' },
  combos: [],
};

export default function App() {
  const [authToken] = useState<string>(resolveSessionToken);
  const [activeTab, setActiveTab] = useState<TabId>('overview');
  const [mobileMenuOpen, setMobileMenuOpen] = useState(false);
  const [connected, setConnected] = useState(false);
  const [config, setConfig] = useState<HydraxConfig>(FALLBACK_CONFIG);
  const [telemetry, setTelemetry] = useState<LiveTelemetry>(DEFAULT_TELEMETRY);
  const [toast, setToast] = useState<{ msg: string; kind: 'ok' | 'err' } | null>(null);
  const [capturingTarget, setCapturingTarget] = useState<string | null>(null);

  const captureTargetRef = useRef<string | null>(null);
  const configRef = useRef<HydraxConfig>(config);
  const saveTimerRef = useRef<number | null>(null);
  const toastTimerRef = useRef<number | null>(null);
  const pendingSaveRef = useRef<HydraxConfig | null>(null);

  useEffect(() => {
    configRef.current = config;
    document.documentElement.classList.toggle('dark', config.theme === 'dark');
    document.documentElement.lang = config.lang;
  }, [config]);

  useEffect(() => {
    if (!mobileMenuOpen) return;
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') setMobileMenuOpen(false);
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [mobileMenuOpen]);

  const showToast = (msg: string, kind: 'ok' | 'err' = 'ok') => {
    setToast({ msg, kind });
    if (toastTimerRef.current) window.clearTimeout(toastTimerRef.current);
    toastTimerRef.current = window.setTimeout(() => setToast(null), 2400);
  };

  const apiFetch = async (path: string, body?: unknown) => {
    const headers: Record<string, string> = { 'Content-Type': 'application/json' };
    if (authToken) headers['X-Hydrax-Token'] = authToken;
    const res = await fetch(path, {
      method: body === undefined ? 'GET' : 'POST',
      headers,
      body: body === undefined ? undefined : JSON.stringify(body),
      signal: AbortSignal.timeout(5000),
    });
    const data = await res.json();
    if (!res.ok) throw new Error(data.error || `HTTP ${res.status}`);
    return data;
  };

  const commitConfig = async (next: HydraxConfig, customToast?: string) => {
    try {
      const saved: HydraxConfig = await apiFetch('/api/config', next);
      if (!pendingSaveRef.current) setConfig(saved);
      setConnected(true);
      if (customToast) showToast(customToast, 'ok');
    } catch {
      showToast(getDict(configRef.current.lang).saveError, 'err');
    }
  };

  const updateConfig = (next: HydraxConfig, customToast?: string) => {
    setConfig(next);
    configRef.current = next;
    pendingSaveRef.current = next;
    if (saveTimerRef.current) window.clearTimeout(saveTimerRef.current);
    saveTimerRef.current = window.setTimeout(() => {
      const snapshot = pendingSaveRef.current;
      pendingSaveRef.current = null;
      if (snapshot) void commitConfig(snapshot, customToast);
    }, 120);
  };

  const applyCapturedKey = (targetId: string, keyName: string) => {
    const cur = configRef.current;
    if (targetId.startsWith('hk:')) {
      const field = targetId.slice(3) as keyof HydraxConfig['hotkeys'];
      updateConfig({ ...cur, hotkeys: { ...cur.hotkeys, [field]: keyName } }, getDict(cur.lang).saved);
      return;
    }
    if (targetId === 'spam:key') {
      updateConfig({ ...cur, spam: { ...cur.spam, key: keyName } }, getDict(cur.lang).saved);
      return;
    }
    if (targetId.startsWith('step:')) {
      const [, comboId, idxStr] = targetId.split(':');
      const idx = parseInt(idxStr, 10);
      const combos = cur.combos.map((c) => {
        if (c.id !== comboId) return c;
        const steps = c.steps.map((s, i) => (i === idx ? { ...s, key: keyName, type: 'key' as const } : s));
        return { ...c, steps };
      });
      updateConfig({ ...cur, combos });
    }
  };

  useEffect(() => {
    let disposed = false;
    apiFetch('/api/config')
      .then((data: HydraxConfig) => {
        if (!disposed) {
          setConfig(data);
          setConnected(true);
        }
      })
      .catch(() => { if (!disposed) setConnected(false); });

    if (!authToken) return;
    const es = new EventSource(`/api/events?token=${encodeURIComponent(authToken)}`);

    es.addEventListener('telemetry', (e: MessageEvent) => {
      if (disposed) return;
      try {
        const data: LiveTelemetry = JSON.parse(e.data);
        setTelemetry(data);
        setConnected(true);
      } catch { /* ignore */ }
    });

    es.addEventListener('config_changed', (e: MessageEvent) => {
      if (disposed || pendingSaveRef.current) return;
      try {
        const data: HydraxConfig = JSON.parse(e.data);
        setConfig(data);
      } catch { /* ignore */ }
    });

    es.addEventListener('capture_result', (e: MessageEvent) => {
      if (disposed) return;
      try {
        const res = JSON.parse(e.data) as { cancelled: boolean; key?: string };
        const target = captureTargetRef.current;
        captureTargetRef.current = null;
        setCapturingTarget(null);
        if (!res.cancelled && res.key && target) {
          applyCapturedKey(target, res.key);
        }
      } catch { /* ignore */ }
    });

    es.addEventListener('record_done', (e: MessageEvent) => {
      if (disposed) return;
      try {
        const res = JSON.parse(e.data) as { comboId: string; stepCount: number };
        showToast(getDict(configRef.current.lang).stepRecordedToast(res.stepCount), 'ok');
      } catch { /* ignore */ }
    });

    es.onerror = () => {
      if (!disposed) setConnected(false);
    };

    return () => {
      disposed = true;
      es.close();
    };
  }, [authToken]);

  const startCapture = (targetId: string, mode: 'hotkey' | 'key') => {
    captureTargetRef.current = targetId;
    setCapturingTarget(targetId);
    void apiFetch('/api/capture/start', { mode }).catch(() => {
      captureTargetRef.current = null;
      setCapturingTarget(null);
    });
  };

  const cancelCapture = () => {
    captureTargetRef.current = null;
    setCapturingTarget(null);
    void apiFetch('/api/capture/stop', {}).catch(() => {});
  };

  const sendStateAction = (action: 'toggle_lock' | 'toggle_spam' | 'run_combo' | 'emergency_stop') => {
    void apiFetch('/api/state', { action }).catch(() => {});
  };

  const togglePaused = () => {
    void apiFetch('/api/state', { paused: !telemetry.paused }).catch(() => {});
  };

  const startRecord = (comboId: string) => {
    void apiFetch('/api/record/start', { comboId }).catch(() => {});
  };

  const stopRecord = () => {
    void apiFetch('/api/record/stop', { trimTrailingLmb: true }).catch(() => {});
  };

  const navigate = (tab: TabId) => {
    setActiveTab(tab);
    setMobileMenuOpen(false);
  };

  const t = getDict(config.lang);
  const isWide = activeTab === 'overview' || activeTab === 'combo';

  const navItems: { id: TabId; label: string; icon: typeof LayoutDashboard; badge?: string }[] = [
    { id: 'overview', label: t.navOverview, icon: LayoutDashboard },
    {
      id: 'lock',
      label: t.navLock,
      icon: MousePointer2,
      badge: telemetry.lockState !== 'off' ? telemetry.lockState.toUpperCase() : undefined,
    },
    { id: 'spam', label: t.navSpam, icon: Zap, badge: telemetry.spamActive ? 'ON' : undefined },
    {
      id: 'combo',
      label: t.navCombo,
      icon: ListOrdered,
      badge: telemetry.recording ? 'REC' : telemetry.comboRunning ? 'RUN' : undefined,
    },
    { id: 'settings', label: t.navSettings, icon: Settings },
  ];

  const pageTitles: Record<TabId, string> = {
    overview: t.navOverview,
    lock: t.navLock,
    spam: t.navSpam,
    combo: t.navCombo,
    settings: t.navSettings,
  };

  return (
    <div className="shell">
      {/* Desktop Left Sidebar */}
      <aside className="sidebar">
        <button
          type="button"
          onClick={() => navigate('overview')}
          className="flex items-center gap-2.5 rounded-xl px-2 py-1.5 text-left hover:bg-[var(--soft)] transition-colors"
        >
          <img src="/hydrax.png" width={30} height={30} alt="" className="rounded-lg shrink-0" />
          <div className="min-w-0">
            <div className="text-[15px] font-semibold tracking-tight text-[var(--ink)] leading-tight">Hydrax</div>
            <div className="text-[11px] text-[var(--muted)] leading-tight">{t.brandSub}</div>
          </div>
        </button>

        <nav aria-label="Navigation" className="flex flex-col gap-0.5 flex-1">
          {navItems.map((item) => {
            const Icon = item.icon;
            const active = activeTab === item.id;
            return (
              <button
                key={item.id}
                type="button"
                aria-current={active ? 'page' : undefined}
                onClick={() => navigate(item.id)}
                className={`nav-item ${active ? 'is-active' : ''}`}
              >
                <Icon size={16} strokeWidth={active ? 1.5 : 1.15} />
                <span className="flex-1 truncate">{item.label}</span>
                {item.badge && (
                  <span
                    className={`font-mono text-[10px] font-medium px-1.5 py-0.5 rounded-full ${
                      item.badge === 'REC' ? 'nav-badge-rec' : 'nav-badge-ok'
                    }`}
                  >
                    {item.badge}
                  </span>
                )}
              </button>
            );
          })}
        </nav>

        <div className="space-y-1.5 pt-3 border-t border-[var(--line)]">
          <button
            type="button"
            disabled={!connected}
            onClick={togglePaused}
            className={`w-full rounded-lg px-3 py-2 text-[13px] inline-flex items-center justify-center gap-1.5 ${
              telemetry.paused ? 'btn-primary' : 'btn-soft'
            }`}
          >
            {telemetry.paused ? <Play size={14} strokeWidth={1.5} /> : <Pause size={14} strokeWidth={1.5} />}
            <span>{telemetry.paused ? t.resume : t.pauseAll}</span>
          </button>

          <button
            type="button"
            disabled={!connected}
            onClick={() => sendStateAction('emergency_stop')}
            className="btn-danger-soft w-full rounded-lg px-3 py-2 text-[13px] inline-flex items-center justify-center gap-1.5"
          >
            <ShieldAlert size={14} strokeWidth={1.5} />
            <span>
              {t.stopLabel}
              {config.hotkeys.emergencyStop ? ` (${formatKeyLabel(config.hotkeys.emergencyStop)})` : ''}
            </span>
          </button>
        </div>
      </aside>

      {/* Main Workspace */}
      <div className="workspace">
        <header className="topbar">
          <div className="flex items-center gap-2.5 min-w-0">
            {/* Mobile menu trigger */}
            <button
              type="button"
              onClick={() => setMobileMenuOpen(true)}
              aria-label={t.menu}
              className="btn-soft md:hidden h-8 w-8 rounded-lg inline-flex items-center justify-center shrink-0"
            >
              <Menu size={16} strokeWidth={1.4} />
            </button>
            <h1 className="text-[16px] font-semibold tracking-tight text-[var(--ink)] truncate">
              {pageTitles[activeTab]}
            </h1>
          </div>

          <div className="flex items-center gap-1.5 min-w-0 justify-end">
            {config.allowAnyWindow && (
              <span className="chip chip-warn" title={t.testModeTip}>
                <AlertTriangle size={12} strokeWidth={1.6} />
                {t.testMode}
              </span>
            )}
            <span className={`chip mobile-target-chip ${telemetry.targetActive ? 'chip-ok' : 'chip-neutral'}`}>
              <span
                className={`h-1.5 w-1.5 rounded-full shrink-0 ${
                  telemetry.targetActive ? 'bg-[var(--ok)]' : 'bg-[var(--muted)]'
                }`}
                aria-hidden="true"
              />
              <span className="truncate">
                {telemetry.targetActive ? telemetry.targetName || t.robloxFocused : t.robloxWaiting}
              </span>
            </span>

            <button
              type="button"
              onClick={() => updateConfig({ ...config, lang: (config.lang === 'vi' ? 'en' : 'vi') as Lang })}
              className="btn-soft h-8 rounded-lg px-2.5 text-[12px] font-mono"
            >
              {config.lang.toUpperCase()}
            </button>

            <button
              type="button"
              aria-label={t.themeLabel}
              onClick={() => updateConfig({ ...config, theme: (config.theme === 'light' ? 'dark' : 'light') as Theme })}
              className="btn-soft h-8 w-8 rounded-lg inline-flex items-center justify-center"
            >
              {config.theme === 'dark' ? <Sun size={15} strokeWidth={1.4} /> : <Moon size={15} strokeWidth={1.4} />}
            </button>
          </div>
        </header>

        <main className={`content ${isWide ? 'content-wide' : 'content-narrow'}`}>
          {/* Single page-level error banner when daemon is unreachable */}
          {!connected && (
            <div className="offline-banner rounded-xl px-4 py-2.5 text-[13px] font-medium inline-flex items-center gap-2">
              <AlertTriangle size={15} strokeWidth={1.5} />
              <span>{t.offlineBanner}</span>
            </div>
          )}

          {activeTab === 'overview' && (
            <OverviewPage
              config={config}
              telemetry={telemetry}
              lang={config.lang}
              connected={connected}
              onNavigate={navigate}
              onAction={sendStateAction}
            />
          )}
          {activeTab === 'lock' && (
            <LockMousePage
              config={config}
              telemetry={telemetry}
              lang={config.lang}
              connected={connected}
              capturingTarget={capturingTarget}
              onStartCapture={startCapture}
              onCancelCapture={cancelCapture}
              onUpdate={updateConfig}
            />
          )}
          {activeTab === 'spam' && (
            <SpamKeyPage
              config={config}
              telemetry={telemetry}
              lang={config.lang}
              connected={connected}
              capturingTarget={capturingTarget}
              onStartCapture={startCapture}
              onCancelCapture={cancelCapture}
              onUpdate={updateConfig}
            />
          )}
          {activeTab === 'combo' && (
            <ComboBuilderPage
              config={config}
              telemetry={telemetry}
              lang={config.lang}
              connected={connected}
              capturingTarget={capturingTarget}
              onStartCapture={startCapture}
              onCancelCapture={cancelCapture}
              onUpdate={updateConfig}
              onStartRecord={startRecord}
              onStopRecord={stopRecord}
              onRunCombo={() => sendStateAction('run_combo')}
            />
          )}
          {activeTab === 'settings' && (
            <SettingsPage
              config={config}
              lang={config.lang}
              connected={connected}
              capturingTarget={capturingTarget}
              onStartCapture={startCapture}
              onCancelCapture={cancelCapture}
              onUpdate={updateConfig}
            />
          )}
        </main>
      </div>

      {/* Phone Navigation Grid Overlay (3 columns, icon over label) */}
      {mobileMenuOpen && (
        <div
          className="fixed inset-0 z-50 bg-black/40 p-4 flex items-start justify-center md:hidden"
          onClick={() => setMobileMenuOpen(false)}
        >
          <div
            className="panel w-full max-w-sm p-4 space-y-3"
            onClick={(e) => e.stopPropagation()}
          >
            <div className="flex items-center justify-between">
              <div className="flex items-center gap-2">
                <img src="/hydrax.png" width={24} height={24} alt="" className="rounded-md" />
                <span className="font-semibold text-[var(--ink)]">Hydrax</span>
              </div>
              <button
                type="button"
                aria-label={t.close}
                onClick={() => setMobileMenuOpen(false)}
                className="btn-quiet h-8 w-8 rounded-lg inline-flex items-center justify-center"
              >
                <X size={16} strokeWidth={1.5} />
              </button>
            </div>
            <div className="grid grid-cols-3 gap-2">
              {navItems.map((item) => {
                const Icon = item.icon;
                const active = activeTab === item.id;
                return (
                  <button
                    key={item.id}
                    type="button"
                    onClick={() => navigate(item.id)}
                    className={`profile-pill flex flex-col items-center justify-center gap-1.5 rounded-xl border border-[var(--line)] p-3 text-[12px] font-medium ${
                      active ? 'is-selected' : 'bg-[var(--soft)]'
                    }`}
                  >
                    <Icon size={18} strokeWidth={1.4} />
                    <span>{item.label}</span>
                  </button>
                );
              })}
            </div>
            <div className="grid grid-cols-2 gap-2 pt-2 border-t border-[var(--line)]">
              <button
                type="button"
                disabled={!connected}
                onClick={() => { togglePaused(); setMobileMenuOpen(false); }}
                className={`rounded-lg px-3 py-2 text-[12px] inline-flex items-center justify-center gap-1.5 ${
                  telemetry.paused ? 'btn-primary' : 'btn-soft'
                }`}
              >
                {telemetry.paused ? <Play size={13} /> : <Pause size={13} />}
                {telemetry.paused ? t.resume : t.pauseAll}
              </button>
              <button
                type="button"
                disabled={!connected}
                onClick={() => { sendStateAction('emergency_stop'); setMobileMenuOpen(false); }}
                className="btn-danger-soft rounded-lg px-3 py-2 text-[12px] inline-flex items-center justify-center gap-1.5"
              >
                <ShieldAlert size={13} /> {t.stopLabel}
              </button>
            </div>
          </div>
        </div>
      )}

      {/* One-line toast */}
      {toast && (
        <div
          role="status"
          className={`fixed bottom-4 right-4 z-50 flex items-center gap-2 rounded-xl px-3.5 py-2.5 text-[13px] font-medium tip-card`}
        >
          <CheckCircle2
            size={15}
            strokeWidth={1.6}
            className={toast.kind === 'err' ? 'text-[var(--danger)]' : 'text-[var(--ok)]'}
          />
          <span>{toast.msg}</span>
          <button
            type="button"
            aria-label={t.close}
            onClick={() => setToast(null)}
            className="opacity-70 hover:opacity-100"
          >
            <X size={13} />
          </button>
        </div>
      )}
    </div>
  );
}
