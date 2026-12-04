"use client";

import {
  Activity, AlertTriangle, ArrowUpRight, Bell, Check, ChevronDown,
  CircleHelp, Clock3, Cpu, Droplets, Gauge, Home, Lightbulb, LoaderCircle,
  Radio, RefreshCw, ShieldCheck, SlidersHorizontal, Sun, Thermometer, X,
  Wifi, WifiOff, Zap,
} from "lucide-react";
import { useCallback, useEffect, useRef, useState } from "react";

type DeviceId = "room-guardian-sim" | "room-guardian-hw";
type DeviceStatus = "online" | "offline" | "stale";
type Mode = "simulation" | "hardware";
type SensorKey = "temperature_c" | "humidity_pct" | "brightness_pct" | "distance_cm";
type Telemetry = {
  schema_version: 1;
  device_id: DeviceId;
  sequence: number;
  uptime_ms: number;
  temperature_c: number | null;
  humidity_pct: number | null;
  brightness_pct: number | null;
  distance_cm: number | null;
  light_on: boolean;
  relay_on: boolean;
  automation_mode: "AUTO" | "MANUAL";
  alert: { active: boolean; code: string | null; message: string | null };
};
type DeviceSnapshot = {
  device_id: DeviceId;
  status: DeviceStatus;
  last_seen: string | null;
  telemetry: Telemetry | null;
};
type HistoryPoint = {
  sequence: number;
  uptime_ms: number;
  at: string;
  temperature_c: number | null;
  humidity_pct: number | null;
  brightness_pct: number | null;
  distance_cm: number | null;
  alert: Telemetry["alert"];
};
type CommandTarget = "light" | "relay" | "automation_mode";
type CommandState = {
  deviceId: DeviceId;
  target: CommandTarget;
  state: "pending" | "success" | "failed";
  message: string;
};
type LiveNotification = {
  id: number;
  title: string;
  message: string;
  kind: "info" | "success" | "warning";
};

const API_BASE = (process.env.NEXT_PUBLIC_API_URL || "http://localhost:8000").replace(/\/$/, "");
const DEVICE_FOR_MODE: Record<Mode, DeviceId> = {
  simulation: "room-guardian-sim",
  hardware: "room-guardian-hw",
};
const DEVICE_LABEL: Record<DeviceId, string> = {
  "room-guardian-sim": "Wokwi Simulation",
  "room-guardian-hw": "Physical Hardware",
};
const SERIES: { key: SensorKey; title: string; unit: string; color: string; icon: typeof Thermometer }[] = [
  { key: "temperature_c", title: "Temperature", unit: "°C", color: "#d88458", icon: Thermometer },
  { key: "humidity_pct", title: "Humidity", unit: "%", color: "#648b9b", icon: Droplets },
  { key: "brightness_pct", title: "Brightness", unit: "%", color: "#c39b4b", icon: Sun },
  { key: "distance_cm", title: "Proximity", unit: "cm", color: "#8475a6", icon: Gauge },
];

function initialSnapshot(deviceId: DeviceId): DeviceSnapshot {
  return { device_id: deviceId, status: "offline", last_seen: null, telemetry: null };
}

function asSnapshot(value: unknown): DeviceSnapshot | null {
  if (!value || typeof value !== "object") return null;
  const record = value as Partial<DeviceSnapshot>;
  if (
    (record.device_id !== "room-guardian-sim" && record.device_id !== "room-guardian-hw") ||
    (record.status !== "online" && record.status !== "offline" && record.status !== "stale")
  ) return null;
  return {
    device_id: record.device_id,
    status: record.status,
    last_seen: typeof record.last_seen === "string" ? record.last_seen : null,
    telemetry: record.telemetry ?? null,
  };
}

function formatValue(value: number | null | undefined, digits = 1): string {
  if (value == null || !Number.isFinite(value)) return "—";
  return Number.isInteger(value) ? String(value) : value.toFixed(digits);
}

function formatRelativeTime(value: string | null): string {
  if (!value) return "Waiting for first reading";
  const age = Date.now() - new Date(value).getTime();
  if (!Number.isFinite(age) || age < 10_000) return "Just now";
  if (age < 60_000) return String(Math.floor(age / 1000)) + " sec ago";
  if (age < 3_600_000) return String(Math.floor(age / 60_000)) + " min ago";
  return String(Math.floor(age / 3_600_000)) + " hr ago";
}

function appendHistory(current: HistoryPoint[], telemetry: Telemetry | null, receivedAt: string | null): HistoryPoint[] {
  if (!telemetry) return current;
  const previous = current[current.length - 1];
  if (previous?.sequence === telemetry.sequence && previous.uptime_ms === telemetry.uptime_ms) return current;
  if (previous && receivedAt && Date.parse(receivedAt) < Date.parse(previous.at)) return current;
  const point: HistoryPoint = {
    sequence: telemetry.sequence,
    uptime_ms: telemetry.uptime_ms,
    at: receivedAt || new Date().toISOString(),
    temperature_c: telemetry.temperature_c,
    humidity_pct: telemetry.humidity_pct,
    brightness_pct: telemetry.brightness_pct,
    distance_cm: telemetry.distance_cm,
    alert: telemetry.alert,
  };
  return [...current, point].slice(-36);
}

function MetricCard({
  title, value, unit, detail, icon: Icon, tint, history, field, status,
}: {
  title: string;
  value: string;
  unit: string;
  detail: string;
  icon: typeof Thermometer;
  tint: string;
  history: HistoryPoint[];
  field: SensorKey;
  status: DeviceStatus;
}) {
  const values = history.map((point) => point[field]).filter((item): item is number => item != null);
  return (
    <article className="metric-card glass-card">
      <div className="metric-head">
        <span className="metric-icon" style={{ color: tint, backgroundColor: tint + "1b" }}><Icon size={18} strokeWidth={1.8} /></span>
        <span className="metric-label">{title}</span><span className={status === "online" ? "metric-live" : "metric-live metric-not-live"}><span />{status === "online" ? "LIVE" : status === "stale" ? "STALE" : "WAIT"}</span>
      </div>
      <div className="metric-value-row"><strong>{value}</strong><span>{unit}</span></div>
      <div className="metric-foot"><span>{detail}</span><MiniLine values={values} color={tint} /></div>
    </article>
  );
}

function MiniLine({ values, color }: { values: number[]; color: string }) {
  if (values.length < 2) return <span className="mini-line-empty" aria-hidden="true" />;
  const low = Math.min(...values);
  const range = Math.max(...values) - low || 1;
  const points = values.map((value, index) => {
    const x = (index / (values.length - 1)) * 100;
    const y = 25 - ((value - low) / range) * 20;
    return String(x) + "," + String(y);
  }).join(" ");
  return <svg className="mini-line" viewBox="0 0 100 28" preserveAspectRatio="none" aria-hidden="true"><polyline points={points} fill="none" stroke={color} strokeWidth="2.2" strokeLinecap="round" strokeLinejoin="round" /></svg>;
}

function HistoryChart({
  history, field, color, unit, title,
}: {
  history: HistoryPoint[];
  field: SensorKey;
  color: string;
  unit: string;
  title: string;
}) {
  const samples = history
    .map((point) => ({ at: point.at, value: point[field] }))
    .filter((point): point is { at: string; value: number } => point.value != null && Number.isFinite(point.value));
  const width = 700;
  const height = 220;
  const left = 42;
  const right = 16;
  const top = 16;
  const bottom = 28;
  const plotWidth = width - left - right;
  const plotHeight = height - top - bottom;
  const min = samples.length ? Math.min(...samples.map((sample) => sample.value)) : 0;
  const max = samples.length ? Math.max(...samples.map((sample) => sample.value)) : 1;
  const padding = (max - min) * 0.18 || Math.max(Math.abs(max) * 0.12, 1);
  const low = min - padding;
  const high = max + padding;
  const coordinates = samples.map((sample, index) => ({
    x: left + (samples.length === 1 ? plotWidth / 2 : (index / (samples.length - 1)) * plotWidth),
    y: top + plotHeight - ((sample.value - low) / (high - low)) * plotHeight,
  }));
  const line = coordinates.map((point, index) => (index === 0 ? "M" : "L") + point.x + "," + point.y).join(" ");
  const area = coordinates.length > 1
    ? line + " L" + coordinates[coordinates.length - 1].x + "," + (top + plotHeight) + " L" + coordinates[0].x + "," + (top + plotHeight) + " Z"
    : "";
  const ticks = [0, 1, 2, 3].map((index) => low + ((high - low) * index) / 3);
  return (
    <div className="chart-wrap">
      {samples.length === 0 ? (
        <div className="chart-empty"><div className="empty-wave"><Activity size={21} /></div><strong>Waiting for sensor history</strong><span>New readings will appear here as the device reports in.</span></div>
      ) : (
        <svg className="history-chart" viewBox={"0 0 " + width + " " + height} role="img" aria-label={title + " history in " + unit}>
          <defs><linearGradient id={"fill-" + field} x1="0" x2="0" y1="0" y2="1"><stop offset="0%" stopColor={color} stopOpacity="0.22" /><stop offset="100%" stopColor={color} stopOpacity="0" /></linearGradient></defs>
          {ticks.map((tick, index) => {
            const y = top + plotHeight - (index / 3) * plotHeight;
            return <g key={index}><line x1={left} x2={width - right} y1={y} y2={y} className="chart-grid" /><text x={left - 9} y={y + 4} textAnchor="end" className="chart-tick">{formatValue(tick, 0)}</text></g>;
          })}
          {area && <path d={area} fill={"url(#fill-" + field + ")"} />}
          {line && <path d={line} fill="none" stroke={color} strokeWidth="3" strokeLinecap="round" strokeLinejoin="round" />}
          {coordinates.length === 1 && <circle cx={coordinates[0].x} cy={coordinates[0].y} r="5" fill={color} />}
          {coordinates.length > 1 && coordinates.map((point, index) => <circle key={String(index) + "-" + String(point.x)} cx={point.x} cy={point.y} r="2.8" fill={color} stroke="#f7f0e7" strokeWidth="1.5" />)}
          <text x={left} y={height - 5} className="chart-tick">{samples[0] ? new Date(samples[0].at).toLocaleTimeString([], { hour: "2-digit", minute: "2-digit" }) : ""}</text>
          <text x={width - right} y={height - 5} textAnchor="end" className="chart-tick">{samples.length > 1 ? new Date(samples[samples.length - 1].at).toLocaleTimeString([], { hour: "2-digit", minute: "2-digit" }) : "Latest"}</text>
        </svg>
      )}
    </div>
  );
}

function StatusBadge({ status }: { status: DeviceStatus | "connecting" }) {
  const label = status === "online" ? "Online" : status === "stale" ? "Stale" : status === "connecting" ? "Connecting" : "Offline";
  const Icon = status === "online" ? Wifi : status === "connecting" ? LoaderCircle : WifiOff;
  return <span className={"status-badge status-" + status}><Icon size={14} className={status === "connecting" ? "spin" : undefined} />{label}</span>;
}

function SectionTitle({ eyebrow, title, trailing }: { eyebrow?: string; title: string; trailing?: React.ReactNode }) {
  return <div className="section-title-row"><div>{eyebrow && <div className="eyebrow">{eyebrow}</div>}<h2>{title}</h2></div>{trailing}</div>;
}

function CommandFeedback({ command }: { command: CommandState }) {
  const Icon = command.state === "pending" ? LoaderCircle : command.state === "success" ? Check : AlertTriangle;
  return <div className={"command-feedback command-" + command.state} role="status"><Icon size={14} className={command.state === "pending" ? "spin" : undefined} /><span>{command.message}</span></div>;
}

export default function Dashboard() {
  const [mode, setMode] = useState<Mode>("simulation");
  const deviceId = DEVICE_FOR_MODE[mode];
  const [devices, setDevices] = useState<Record<DeviceId, DeviceSnapshot>>({
    "room-guardian-sim": initialSnapshot("room-guardian-sim"),
    "room-guardian-hw": initialSnapshot("room-guardian-hw"),
  });
  const [histories, setHistories] = useState<Record<DeviceId, HistoryPoint[]>>({
    "room-guardian-sim": [],
    "room-guardian-hw": [],
  });
  const [readyDeviceId, setReadyDeviceId] = useState<DeviceId | null>(null);
  const [selectedSeries, setSelectedSeries] = useState<SensorKey>("temperature_c");
  const [commandState, setCommandState] = useState<CommandState | null>(null);
  const [apiReachable, setApiReachable] = useState<boolean | null>(null);
  const [socketConnected, setSocketConnected] = useState(false);
  const [apiError, setApiError] = useState<string | null>(null);
  const [clock, setClock] = useState<Date | null>(null);
  const [notifications, setNotifications] = useState<LiveNotification[]>([]);
  const selectedRef = useRef<DeviceId>(deviceId);
  const latestDevicesRef = useRef(devices);
  const knownDevicesRef = useRef(new Set<DeviceId>());
  const notificationIdRef = useRef(0);
  const notificationDedupeRef = useRef(new Map<string, number>());
  const updateRef = useRef<(snapshot: DeviceSnapshot) => void>(() => undefined);
  selectedRef.current = deviceId;

  const notify = useCallback((
    title: string,
    message: string,
    kind: LiveNotification["kind"] = "info",
    dedupeKey?: string,
  ) => {
    const now = Date.now();
    if (dedupeKey) {
      const previous = notificationDedupeRef.current.get(dedupeKey);
      if (previous && now - previous < 6000) return;
      notificationDedupeRef.current.set(dedupeKey, now);
    }
    const id = ++notificationIdRef.current;
    setNotifications((current) => [...current, { id, title, message, kind }].slice(-4));
    window.setTimeout(() => setNotifications((current) => current.filter((item) => item.id !== id)), 6500);
  }, []);

  const applySnapshot = useCallback((snapshot: DeviceSnapshot) => {
    const id = snapshot.device_id;
    const previous = latestDevicesRef.current[id];
    const alreadyKnown = knownDevicesRef.current.has(id);
    const oldTelemetry = previous.telemetry;
    const incoming = snapshot.telemetry;
    if (oldTelemetry && incoming && incoming.uptime_ms >= oldTelemetry.uptime_ms && incoming.sequence < oldTelemetry.sequence) return;

    if (alreadyKnown && previous.status !== snapshot.status) {
      notify(DEVICE_LABEL[id], `Device is ${snapshot.status}.`, snapshot.status === "online" ? "success" : "warning", `status:${id}:${snapshot.status}`);
    }
    if (alreadyKnown && incoming) {
      if (!oldTelemetry) {
        notify(DEVICE_LABEL[id], "First sensor readings received.", "success", `reading:${id}:${incoming.sequence}`);
      } else if (incoming.sequence !== oldTelemetry.sequence) {
        const changes: string[] = [];
        const sensorFields: { key: SensorKey; label: string; unit: string }[] = [
          { key: "temperature_c", label: "Temperature", unit: "°C" },
          { key: "humidity_pct", label: "Humidity", unit: "%" },
          { key: "brightness_pct", label: "Brightness", unit: "%" },
          { key: "distance_cm", label: "Proximity", unit: "cm" },
        ];
        sensorFields.forEach(({ key, label, unit }) => {
          if (incoming[key] !== oldTelemetry[key] && incoming[key] != null) {
            changes.push(`${label}: ${formatValue(incoming[key])}${unit}`);
          }
        });
        if (incoming.light_on !== oldTelemetry.light_on) changes.push(`Light ${incoming.light_on ? "turned on" : "turned off"}`);
        if (incoming.relay_on !== oldTelemetry.relay_on) changes.push(`Relay ${incoming.relay_on ? "turned on" : "turned off"}`);
        if (incoming.automation_mode !== oldTelemetry.automation_mode) changes.push(`Automation set to ${incoming.automation_mode}`);
        if (changes.length) {
          notify(DEVICE_LABEL[id] + " updated", changes.join(" · "), "info", `reading:${id}:${incoming.sequence}`);
        }
        if (incoming.alert.active && (!oldTelemetry.alert.active || incoming.alert.code !== oldTelemetry.alert.code)) {
          notify("Room alert", incoming.alert.message || "A room alert is active.", "warning", `alert:${id}:${incoming.sequence}`);
        } else if (!incoming.alert.active && oldTelemetry.alert.active) {
          notify("Room alert cleared", oldTelemetry.alert.message || "The room condition returned to normal.", "success", `alert-cleared:${id}:${incoming.sequence}`);
        }
      }
    }
    latestDevicesRef.current = { ...latestDevicesRef.current, [id]: snapshot };
    knownDevicesRef.current.add(id);
    setDevices((current) => {
      return { ...current, [id]: snapshot };
    });
    if (snapshot.telemetry) {
      setHistories((current) => ({ ...current, [id]: appendHistory(current[id], snapshot.telemetry, snapshot.last_seen) }));
    }
    if (selectedRef.current === id) setReadyDeviceId(id);
  }, [notify]);
  updateRef.current = applySnapshot;

  useEffect(() => {
    setClock(new Date());
    const interval = window.setInterval(() => setClock(new Date()), 30_000);
    return () => window.clearInterval(interval);
  }, []);

  useEffect(() => {
    let active = true;
    let socket: WebSocket | null = null;
    let reconnectTimer = 0;
    let retryMs = 900;
    const address = new URL(API_BASE);
    address.protocol = address.protocol === "https:" ? "wss:" : "ws:";
    address.pathname = address.pathname.replace(/\/$/, "") + "/ws/devices";
    address.search = "";
    const connect = () => {
      if (!active) return;
      const currentSocket = new WebSocket(address.toString());
      socket = currentSocket;
      currentSocket.onopen = () => { retryMs = 900; setSocketConnected(true); };
      currentSocket.onmessage = (message) => {
        try {
          const event: unknown = JSON.parse(message.data);
          if (!event || typeof event !== "object") return;
          const value = event as {
            type?: string;
            devices?: unknown[];
            device_id?: DeviceId;
            command_id?: string;
            success?: boolean;
            message?: string;
          };
          if (value.type === "snapshot" && Array.isArray(value.devices)) {
            value.devices.forEach((item) => {
              const snapshot = asSnapshot(item);
              if (snapshot) updateRef.current(snapshot);
            });
          } else if (value.type === "ack" && (value.device_id === "room-guardian-sim" || value.device_id === "room-guardian-hw")) {
            notify(DEVICE_LABEL[value.device_id], value.message || (value.success ? "Command acknowledged." : "Command rejected."), value.success ? "success" : "warning", value.command_id ? `command:${value.command_id}` : undefined);
          } else {
            const snapshot = asSnapshot(value);
            if (snapshot) updateRef.current(snapshot);
          }
        } catch {
          setApiError("The live connection sent an unreadable update.");
        }
      };
      currentSocket.onerror = () => currentSocket.close();
      currentSocket.onclose = () => {
        setSocketConnected(false);
        if (!active) return;
        reconnectTimer = window.setTimeout(connect, retryMs);
        retryMs = Math.min(retryMs * 1.7, 12_000);
      };
    };
    connect();
    return () => { active = false; window.clearTimeout(reconnectTimer); socket?.close(); };
  }, [notify]);

  useEffect(() => {
    let active = true;
    let controller: AbortController | null = null;
    let refreshing = false;
    setReadyDeviceId(null);
    setCommandState(null);
    setApiError(null);
    const refresh = async () => {
      if (refreshing) return;
      refreshing = true;
      controller = new AbortController();
      try {
        const responses = await Promise.all([
          fetch(API_BASE + "/api/devices/" + deviceId + "/state", { signal: controller.signal, cache: "no-store" }),
          fetch(API_BASE + "/health", { signal: controller.signal, cache: "no-store" }),
        ]);
        const stateResponse = responses[0];
        const healthResponse = responses[1];
        if (!stateResponse.ok) throw new Error("State request failed (" + stateResponse.status + ")");
        const snapshot = asSnapshot(await stateResponse.json());
        if (!snapshot || snapshot.device_id !== deviceId) throw new Error("The API returned a different device.");
        if (!active) return;
        applySnapshot(snapshot);
        setReadyDeviceId(deviceId);
        setApiReachable(healthResponse.ok);
        setApiError(healthResponse.ok ? null : "The backend is responding with a health error.");
      } catch (error) {
        if (!active || (error instanceof DOMException && error.name === "AbortError")) return;
        setApiReachable(false);
        setReadyDeviceId(deviceId);
        const previous = latestDevicesRef.current[deviceId];
        const status: DeviceStatus = previous.telemetry ? "stale" : "offline";
        if (knownDevicesRef.current.has(deviceId) && previous.status !== status) {
          notify(DEVICE_LABEL[deviceId], `Device is ${status}.`, "warning", `status:${deviceId}:${status}`);
        }
        const updated = { ...previous, status };
        latestDevicesRef.current = { ...latestDevicesRef.current, [deviceId]: updated };
        setDevices((current) => ({ ...current, [deviceId]: updated }));
        setApiError(error instanceof Error ? error.message : "Could not reach the backend.");
      } finally {
        refreshing = false;
      }
    };
    void refresh();
    const interval = window.setInterval(() => void refresh(), 7000);
    return () => { active = false; controller?.abort(); window.clearInterval(interval); };
  }, [deviceId, applySnapshot, notify]);

  const currentDevice = readyDeviceId === deviceId ? devices[deviceId] : null;
  const telemetry = currentDevice?.telemetry ?? null;
  const history = histories[deviceId];
  const selectedSeriesInfo = SERIES.find((series) => series.key === selectedSeries) ?? SERIES[0];
  const isConnected = Boolean(currentDevice?.status === "online" && telemetry);
  const controlsEnabled = isConnected && apiReachable !== false;
  const activeAlerts = telemetry?.alert.active
    ? [{ sequence: telemetry.sequence, at: currentDevice?.last_seen || new Date().toISOString(), message: telemetry.alert.message || "Active room alert" }]
    : [];
  const recentAlerts = history.filter((point) => point.alert.active).slice(-4).reverse();

  const sendCommand = async (target: CommandTarget, value: boolean | "AUTO" | "MANUAL") => {
    if (!controlsEnabled) return;
    setCommandState({ deviceId, target, state: "pending", message: "Sending command…" });
    try {
      const response = await fetch(API_BASE + "/api/devices/" + deviceId + "/commands", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ target, action: "SET", value }),
      });
      const result = await response.json().catch(() => ({})) as { success?: boolean; message?: string; detail?: string; command_id?: string };
      if (!response.ok) throw new Error(result.detail || "Command failed (" + response.status + ")");
      if (!result.success) {
        setCommandState({ deviceId, target, state: "failed", message: result.message || "The device rejected the command." });
        notify(DEVICE_LABEL[deviceId], result.message || "The device rejected the command.", "warning", result.command_id ? `command:${result.command_id}` : undefined);
        return;
      }
      setCommandState({ deviceId, target, state: "success", message: result.message || "Command acknowledged." });
      notify(DEVICE_LABEL[deviceId], result.message || "Command acknowledged.", "success", result.command_id ? `command:${result.command_id}` : undefined);
    } catch (error) {
      const message = error instanceof Error ? error.message : "Command could not be sent.";
      setCommandState({ deviceId, target, state: "failed", message });
      notify(DEVICE_LABEL[deviceId], message, "warning");
    }
  };

  const status = currentDevice?.status ?? "offline";
  const reading = telemetry;
  const readingSubtitle = !readyDeviceId ? "Connecting to the selected device" : status === "online" ? "Live sensor reading" : status === "stale" ? "Last reported values · device is stale" : "No live readings received";
  const isManual = reading?.automation_mode === "MANUAL";
  const commandFor = (target: CommandTarget) => commandState?.deviceId === deviceId && commandState.target === target ? commandState : null;
  const modeCommand = commandFor("automation_mode");
  const lightCommand = commandFor("light");
  const relayCommand = commandFor("relay");
  const nowLabel = clock?.toLocaleDateString([], { weekday: "short", month: "short", day: "numeric" }) ?? "TODAY";

  return (
    <main className="app-frame">
      <aside className="sidebar" aria-label="Main navigation">
        <a href="#overview" className="brand-mark" aria-label="Smart Room Guardian home">
          <span className="brand-symbol"><Home size={20} strokeWidth={2.1} /></span><span className="brand-wordmark">room<span>guard</span></span>
        </a>
        <div className="sidebar-divider" />
        <nav className="sidebar-nav">
          <a href="#overview" className="rail-link active" aria-label="Overview" title="Overview"><Gauge size={19} /></a>
          <a href="#history" className="rail-link" aria-label="Sensor history" title="Sensor history"><Activity size={19} /></a>
          <a href="#controls" className="rail-link" aria-label="Device controls" title="Device controls"><SlidersHorizontal size={19} /></a>
        </nav>
        <div className="sidebar-bottom">
          <a href={API_BASE + "/docs"} target="_blank" rel="noreferrer" className="rail-link" aria-label="API help" title="API documentation"><CircleHelp size={19} /></a>
          <div className="profile-dot" title="Smart Room Guardian">SG</div>
        </div>
      </aside>

      <div className="workspace">
        <div className="notification-stack" role="status" aria-live="polite" aria-atomic="false">
          {notifications.map((notification) => (
            <article className={`live-notification notification-${notification.kind}`} key={notification.id}>
              <span className="live-notification-mark">{notification.kind === "warning" ? <AlertTriangle size={16} /> : notification.kind === "success" ? <Check size={16} /> : <Activity size={16} />}</span>
              <div><strong>{notification.title}</strong><span>{notification.message}</span></div>
              <button onClick={() => setNotifications((current) => current.filter((item) => item.id !== notification.id))} aria-label="Dismiss notification"><X size={15} /></button>
            </article>
          ))}
        </div>
        <header className="topbar">
          <div className="workspace-label"><span className="workspace-kicker">HOME MONITORING</span><span className="workspace-separator">/</span><span className="workspace-current">Overview</span></div>
          <div className="topbar-actions">
            <div className="mode-switch" role="group" aria-label="Select device mode">
              <button className={mode === "simulation" ? "mode-option selected" : "mode-option"} onClick={() => setMode("simulation")} aria-pressed={mode === "simulation"}><Radio size={14} /> Simulation</button>
              <button className={mode === "hardware" ? "mode-option selected" : "mode-option"} onClick={() => setMode("hardware")} aria-pressed={mode === "hardware"}><Cpu size={14} /> Hardware</button>
            </div>
            <span className="topbar-divider" />
            <button className="icon-button notification-button" aria-label="Alerts" onClick={() => document.getElementById("alerts")?.scrollIntoView({ behavior: "smooth" })}>
              <Bell size={17} />{activeAlerts.length > 0 && <span className="notification-dot" />}
            </button>
            <span className="user-button"><span className="user-avatar">S</span><span className="user-label">Guardian</span><ChevronDown size={14} /></span>
          </div>
        </header>

        <div className="dashboard-content" id="overview">
          <section className="welcome-row">
            <div><div className="eyebrow welcome-eyebrow"><span className="eyebrow-line" />{nowLabel.toUpperCase()}</div><h1>Room overview<span className="heading-period">.</span></h1><p className="welcome-subtitle">A calm look at what’s happening in your space.</p></div>
            <div className="device-summary glass-card">
              <div className="device-summary-icon"><Radio size={18} /></div>
              <div className="device-summary-copy"><span className="summary-kicker">ACTIVE DEVICE</span><strong>{DEVICE_LABEL[deviceId]}</strong><span className="device-id">{deviceId}</span></div>
              <div className="device-summary-status"><StatusBadge status={!readyDeviceId ? "connecting" : status} /><span className="last-seen"><Clock3 size={12} />{formatRelativeTime(currentDevice?.last_seen ?? null)}</span></div>
            </div>
          </section>

          {apiError && <div className="connection-banner" role="status"><WifiOff size={16} /><span><strong>Dashboard connection issue.</strong> {apiError} Check that the API is running at {API_BASE}.</span><button onClick={() => window.location.reload()} aria-label="Retry dashboard connection"><RefreshCw size={15} /></button></div>}

          <section className="section-block sensor-section" aria-label="Live sensor readings">
            <SectionTitle eyebrow="ROOM SENSORS" title="Your environment" trailing={<div className="reading-state"><span className={isConnected ? "pulse-dot" : "pulse-dot muted"} />{readingSubtitle}</div>} />
            <div className="metric-grid">
              <MetricCard title="Temperature" value={formatValue(reading?.temperature_c)} unit="°C" detail="Room temperature" icon={Thermometer} tint="#c87953" history={history} field="temperature_c" status={status} />
              <MetricCard title="Humidity" value={formatValue(reading?.humidity_pct, 0)} unit="%" detail="Relative humidity" icon={Droplets} tint="#668c9e" history={history} field="humidity_pct" status={status} />
              <MetricCard title="Brightness" value={formatValue(reading?.brightness_pct, 0)} unit="%" detail="Ambient light level" icon={Sun} tint="#b5924c" history={history} field="brightness_pct" status={status} />
              <MetricCard title="Proximity" value={formatValue(reading?.distance_cm)} unit="cm" detail="Nearby object distance" icon={Gauge} tint="#8173a0" history={history} field="distance_cm" status={status} />
            </div>
          </section>

          <section className="primary-grid section-block">
            <article className="chart-card glass-card" id="history">
              <div className="chart-heading-row"><div><div className="eyebrow">LIVE HISTORY</div><h2>Sensor activity</h2><p>Recent readings from {DEVICE_LABEL[deviceId]}.</p></div><div className="chart-period"><span className="period-dot" />Live</div></div>
              <div className="series-tabs" role="tablist" aria-label="Choose sensor chart">
                {SERIES.map((series) => <button key={series.key} role="tab" aria-selected={selectedSeries === series.key} className={selectedSeries === series.key ? "series-tab active" : "series-tab"} onClick={() => setSelectedSeries(series.key)} style={{ "--series-color": series.color } as React.CSSProperties}><series.icon size={14} />{series.title}</button>)}
              </div>
              <HistoryChart history={history} field={selectedSeries} color={selectedSeriesInfo.color} unit={selectedSeriesInfo.unit} title={selectedSeriesInfo.title} />
              <div className="chart-foot"><span>{history.length} recent samples</span><span>Updates as telemetry arrives</span></div>
            </article>

            <article className="room-card glass-card">
              <div className="room-card-head"><div><div className="eyebrow">ROOM STATE</div><h2>At a glance</h2></div><span className="room-spark"><Activity size={15} /></span></div>
              <div className={reading?.light_on ? "room-illustration lit" : "room-illustration"}>
                <div className="room-glow" /><div className="room-window"><span /><span /><span /><span /></div><div className="room-floor" />
                <div className="room-lamp"><div className="lamp-shade" /><div className="lamp-stem" /><div className="lamp-base" /></div>
                <div className="room-chair"><span /><i /></div><div className="room-plant"><i /><i /><i /><b /></div>
                <span className="scene-label"><span className={reading?.light_on ? "scene-indicator on" : "scene-indicator"} />{reading ? (reading.light_on ? "Light on" : "Light off") : "Awaiting device"}</span>
              </div>
              <div className="room-condition-list">
                <div className="condition-row"><span className="condition-icon"><Sun size={15} /></span><span>Ambient light</span><strong>{reading?.brightness_pct == null ? "No reading" : reading.brightness_pct < 30 ? "Dim" : "Bright"}</strong></div>
                <div className="condition-row"><span className="condition-icon"><Activity size={15} /></span><span>Proximity</span><strong>{reading?.distance_cm == null ? "No reading" : reading.distance_cm <= 100 ? "Nearby" : "Clear"}</strong></div>
              </div>
            </article>
          </section>

          <section className="secondary-grid section-block">
            <article className="controls-card glass-card" id="controls">
              <div className="controls-heading"><div><div className="eyebrow">DEVICE CONTROLS</div><h2>Make it yours</h2></div><span className="control-lock"><ShieldCheck size={15} />{controlsEnabled ? "Connected" : "Read only"}</span></div>
              <div className="control-group mode-control">
                <div className="control-copy"><span className="control-icon amber"><Activity size={17} /></span><div><strong>Automation</strong><span>Let the room respond automatically</span></div></div>
                <div className="toggle-pair" role="group" aria-label="Automation mode">
                  <button disabled={!controlsEnabled || modeCommand?.state === "pending"} onClick={() => void sendCommand("automation_mode", "AUTO")} className={!isManual ? "toggle-choice chosen" : "toggle-choice"} aria-pressed={!isManual}>Auto</button>
                  <button disabled={!controlsEnabled || modeCommand?.state === "pending"} onClick={() => void sendCommand("automation_mode", "MANUAL")} className={isManual ? "toggle-choice chosen" : "toggle-choice"} aria-pressed={Boolean(isManual)}>Manual</button>
                </div>
              </div>
              {modeCommand && <CommandFeedback command={modeCommand} />}
              <div className="control-group">
                <div className="control-copy"><span className={reading?.light_on ? "control-icon coral" : "control-icon neutral"}><Lightbulb size={17} /></span><div><strong>Room light</strong><span>{reading?.light_on ? "The light is currently on" : "The light is currently off"}</span></div></div>
                <button className={reading?.light_on ? "switch switch-on" : "switch"} role="switch" aria-checked={Boolean(reading?.light_on)} aria-label="Toggle room light" disabled={!controlsEnabled || !isManual || lightCommand?.state === "pending"} onClick={() => void sendCommand("light", !reading?.light_on)}>{lightCommand?.state === "pending" ? <LoaderCircle size={15} className="spin" /> : <span />}</button>
              </div>
              {lightCommand && <CommandFeedback command={lightCommand} />}
              {!isManual && <p className="control-hint">Switch to Manual to control the light directly.</p>}
              <div className="control-group relay-control">
                <div className="control-copy"><span className={reading?.relay_on ? "control-icon coral" : "control-icon neutral"}><Zap size={17} /></span><div><strong>Relay output</strong><span>{reading?.relay_on ? "Active · low-voltage output" : "Inactive · low-voltage output"}</span></div></div>
                <button className={reading?.relay_on ? "switch switch-on" : "switch"} role="switch" aria-checked={Boolean(reading?.relay_on)} aria-label="Toggle relay output" disabled={!controlsEnabled || relayCommand?.state === "pending"} onClick={() => void sendCommand("relay", !reading?.relay_on)}>{relayCommand?.state === "pending" ? <LoaderCircle size={15} className="spin" /> : <span />}</button>
              </div>
              {relayCommand && <CommandFeedback command={relayCommand} />}
              {!controlsEnabled && <p className="control-hint offline-hint">Controls are disabled until this device is online.</p>}
            </article>

            <article className="alerts-card glass-card" id="alerts">
              <div className="alerts-heading"><div><div className="eyebrow">ROOM ALERTS</div><h2>Keep an eye on things</h2></div><span className={activeAlerts.length > 0 ? "alert-count has-alert" : "alert-count"}>{activeAlerts.length.toString().padStart(2, "0")}</span></div>
              {activeAlerts.length > 0 || recentAlerts.length > 0 ? (
                <div className="alert-list">{activeAlerts.length > 0
                  ? activeAlerts.map((alert) => <div className="alert-item" key={String(alert.sequence) + "-" + alert.at}><span className="alert-mark"><AlertTriangle size={16} /></span><div><strong>{alert.message}</strong><span>Active · {formatRelativeTime(alert.at)}</span></div><ArrowUpRight size={15} className="alert-arrow" /></div>)
                  : recentAlerts.map((alert) => <div className="alert-item alert-cleared" key={String(alert.sequence) + "-" + alert.at}><span className="alert-mark"><Check size={16} /></span><div><strong>{alert.alert.message || "Room alert"}</strong><span>Cleared · {formatRelativeTime(alert.at)}</span></div><Check size={15} className="alert-arrow" /></div>)}</div>
              ) : (
                <div className="all-clear"><span className="all-clear-icon">{reading ? <Check size={19} /> : <Clock3 size={19} />}</span><div><strong>{reading ? "All clear" : "No alert data yet"}</strong><span>{reading ? "No active temperature, proximity, or dim brightness alerts." : "Alerts appear when a device reports a reading."}</span></div></div>
              )}
              <div className="alert-note"><ShieldCheck size={14} />Local alerts continue even when the dashboard is closed.</div>
            </article>
          </section>

          <footer className="dashboard-footer">
            <span><span className={socketConnected ? "footer-dot online" : "footer-dot"} />{socketConnected ? "Live updates connected" : "Reconnecting live updates"}</span>
            <span>API {apiReachable ? "reachable" : apiReachable === false ? "unavailable" : "checking"}</span>
            <span>Smart Room Guardian <b>·</b> Phase 3</span>
          </footer>
        </div>
      </div>
    </main>
  );
}
