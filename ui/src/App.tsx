import { useEffect, useRef, useState } from 'react';
import {
  AlertTriangle,
  CheckCircle2,
  LayoutDashboard,
  PanelsTopLeft,
  MousePointer2,
  Pause,
  Play,
  Settings,
  OctagonX,
  X,
  Zap,
} from 'lucide-react';
import type { HydraxConfig, LiveTelemetry, TabId } from './types';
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
  lang: 'en',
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
    document.documentElement.lang = config.lang;
  }, [config]);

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
      icon: PanelsTopLeft,
      badge: telemetry.recording ? 'REC' : telemetry.comboRunning ? 'RUN' : undefined,
    },
    { id: 'settings', label: t.navSettings, icon: Settings },
  ];

  return (
    <div className="shell">
      <nav className="sidebar" aria-label="Hydrax">
        <button className="brand" aria-label="Hydrax" onClick={() => navigate('overview')}>
          <img src="/hydrax.png" alt="" width={30} height={30} />
        </button>
        {navItems.map(({id, label, icon: Icon, badge}) => (
          <button key={id} aria-label={label} aria-current={activeTab === id ? 'page' : undefined}
            className="nav-item" onClick={() => navigate(id)}>
            <Icon size={19} strokeWidth={1.7} />
            {badge && <i className={badge === 'REC' ? 'rec-dot bg-[var(--danger)]' : 'bg-[var(--ok)]'} />}
            <span className="tip-card">{label}</span>
          </button>
        ))}
      </nav>
      <div className="min-w-0">
        <header className="topbar">
          <strong className="text-[15px] tracking-tight">Hydrax</strong>
          {connected && (config.allowAnyWindow ?
            <span className="chip chip-warn" title={t.testModeTip}><AlertTriangle size={13}/>{t.testMode}</span> :
            <span
              className="target"
              data-active={telemetry.robloxRunning}
              title={
                telemetry.robloxRunning
                  ? telemetry.targetActive
                    ? t.robloxFocusedTip
                    : t.robloxRunningBgTip
                  : t.robloxWaiting
              }
            >
              {telemetry.robloxRunning ? t.robloxFocused : t.robloxWaiting}
            </span>)}
          <button disabled={!connected} onClick={togglePaused}
            className={telemetry.paused ? 'btn-primary ml-auto' : 'btn-soft ml-auto'}>
            {telemetry.paused ? <Play size={14}/> : <Pause size={14}/>}
            {telemetry.paused ? t.resume : t.pauseAll}
          </button>
          <button disabled={!connected} className="btn-danger-soft" onClick={() => sendStateAction('emergency_stop')}>
            <OctagonX size={15}/>{t.stopLabel}
            {config.hotkeys.emergencyStop && <kbd>{formatKeyLabel(config.hotkeys.emergencyStop)}</kbd>}
          </button>
        </header>
        <main key={activeTab} className={isWide ? 'content' : 'content content-narrow'}>
          <h1>{navItems.find(item => item.id === activeTab)?.label}</h1>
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
              key={config.activeComboId}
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
