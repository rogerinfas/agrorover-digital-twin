export interface Env {
  DB: D1Database;
  ROVER_HUB: DurableObjectNamespace;
  ASSETS: Fetcher;
}

interface TelemetryPayload {
  x_cm?: number;
  y_cm?: number;
  theta_deg?: number;
  distance_cm?: number;
  motion?: string;
  laser_mode?: "off" | "on" | "blink";
  servos?: [number, number, number, number, number];
  moisture_raw?: number;
  moisture_pct?: number;
  rssi?: number;
}

interface HubState {
  roverOnline: boolean;
  lastSeenIso: string | null;
  pose: { x_cm: number; y_cm: number; theta_deg: number; distance_cm: number };
  motion: string;
  laserMode: "off" | "on" | "blink";
  servos: [number, number, number, number, number];
  moisture: { raw: number; pct: number };
  rssi: number;
  resetRequested: boolean;
}

function defaultHubState(): HubState {
  return {
    roverOnline: false,
    lastSeenIso: null,
    pose: { x_cm: 0, y_cm: 0, theta_deg: 90, distance_cm: 0 },
    motion: "stop",
    laserMode: "off",
    servos: [90, 90, 85, 95, 90],
    moisture: { raw: 4095, pct: 0 },
    rssi: 0,
    resetRequested: false,
  };
}

async function ensureSchema(db: D1Database): Promise<void> {
  await db
    .prepare(
      `CREATE TABLE IF NOT EXISTS telemetry_trail (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        ts_ms INTEGER NOT NULL,
        x_cm REAL NOT NULL,
        y_cm REAL NOT NULL,
        theta_deg REAL NOT NULL,
        moisture_pct INTEGER NOT NULL
      )`
    )
    .run();
}

export class AgroRoverHub implements DurableObject {
  private state: DurableObjectState;
  private env: Env;
  private hub: HubState = defaultHubState();
  private initialized = false;
  private lastSavedX = 0;
  private lastSavedY = 0;

  constructor(state: DurableObjectState, env: Env) {
    this.state = state;
    this.env = env;
  }

  private async initIfNeeded(): Promise<void> {
    if (this.initialized) return;
    await ensureSchema(this.env.DB);
    const saved = await this.state.storage.get<Partial<HubState>>("hub_state");
    if (saved && saved.pose) {
      this.hub = { ...defaultHubState(), ...saved };
      this.lastSavedX = this.hub.pose.x_cm;
      this.lastSavedY = this.hub.pose.y_cm;
    }
    this.initialized = true;
  }

  private broadcast(msg: unknown): void {
    const raw = JSON.stringify(msg);
    for (const ws of this.state.getWebSockets()) {
      try {
        ws.send(raw);
      } catch {
        // Ignore closed socket
      }
    }
  }

  async fetch(request: Request): Promise<Response> {
    await this.initIfNeeded();
    const url = new URL(request.url);

    // 1. WebSocket en tiempo real para navegadores conectados
    if (url.pathname === "/ws") {
      if (request.headers.get("Upgrade") !== "websocket") {
        return new Response("Expected WebSocket", { status: 426 });
      }
      const pair = new WebSocketPair();
      const [client, server] = Object.values(pair);
      this.state.acceptWebSocket(server);
      server.send(
        JSON.stringify({
          type: "WELCOME",
          state: this.hub,
          viewers: this.state.getWebSockets().length,
        })
      );
      this.broadcast({
        type: "VIEWERS",
        viewers: this.state.getWebSockets().length,
      });
      return new Response(null, { status: 101, webSocket: client });
    }

    // 2. Estado inicial + puntos del unico recorrido en D1
    if (url.pathname === "/api/state" && request.method === "GET") {
      const trail = await this.env.DB.prepare(
        `SELECT x_cm, y_cm, theta_deg, moisture_pct FROM telemetry_trail ORDER BY id ASC LIMIT 2000`
      ).all();

      return Response.json({
        state: this.hub,
        viewers: this.state.getWebSockets().length,
        trail: trail.results ?? [],
      });
    }

    // 3. Limpiar recorrido (vacia la tabla D1 y reinicia posicion a 0,0)
    if (url.pathname === "/api/reset" && request.method === "POST") {
      await this.env.DB.prepare(`DELETE FROM telemetry_trail`).run();
      this.hub.pose = { x_cm: 0, y_cm: 0, theta_deg: 90, distance_cm: 0 };
      this.hub.motion = "stop";
      this.hub.resetRequested = true;
      this.lastSavedX = 0;
      this.lastSavedY = 0;
      await this.state.storage.put("hub_state", this.hub);

      this.broadcast({ type: "TRAIL_CLEARED", state: this.hub });
      return Response.json({ ok: true, state: this.hub });
    }

    // 4. Recepcion de telemetria en vivo desde el ESP32
    if (url.pathname === "/api/telemetry" && request.method === "POST") {
      const p = (await request.json()) as TelemetryPayload;
      const now = Date.now();

      this.hub.roverOnline = true;
      this.hub.lastSeenIso = new Date(now).toISOString();
      if (typeof p.x_cm === "number") this.hub.pose.x_cm = Number(p.x_cm.toFixed(1));
      if (typeof p.y_cm === "number") this.hub.pose.y_cm = Number(p.y_cm.toFixed(1));
      if (typeof p.theta_deg === "number") this.hub.pose.theta_deg = Number(p.theta_deg.toFixed(1));
      if (typeof p.distance_cm === "number") this.hub.pose.distance_cm = Number(p.distance_cm.toFixed(1));
      if (p.motion) this.hub.motion = p.motion;
      if (p.laser_mode) this.hub.laserMode = p.laser_mode;
      if (Array.isArray(p.servos) && p.servos.length === 5) this.hub.servos = p.servos;
      if (typeof p.moisture_raw === "number") this.hub.moisture.raw = p.moisture_raw;
      if (typeof p.moisture_pct === "number") this.hub.moisture.pct = p.moisture_pct;
      if (typeof p.rssi === "number") this.hub.rssi = p.rssi;

      // Guardar punto en D1 solo cuando el rover avanza al menos 2 cm
      const moved = Math.hypot(this.hub.pose.x_cm - this.lastSavedX, this.hub.pose.y_cm - this.lastSavedY) >= 2.0;
      if (moved) {
        this.lastSavedX = this.hub.pose.x_cm;
        this.lastSavedY = this.hub.pose.y_cm;
        await this.env.DB.prepare(
          `INSERT INTO telemetry_trail (ts_ms, x_cm, y_cm, theta_deg, moisture_pct) VALUES (?, ?, ?, ?, ?)`
        )
          .bind(now, this.hub.pose.x_cm, this.hub.pose.y_cm, this.hub.pose.theta_deg, this.hub.moisture.pct)
          .run();
      }

      const resetAck = this.hub.resetRequested;
      if (resetAck) this.hub.resetRequested = false;
      await this.state.storage.put("hub_state", this.hub);

      this.broadcast({ type: "TELEMETRY", state: this.hub });
      return Response.json({ ok: true, resetPose: resetAck });
    }

    return new Response("Not Found", { status: 404 });
  }

  async webSocketClose(): Promise<void> {
    this.broadcast({
      type: "VIEWERS",
      viewers: this.state.getWebSockets().length,
    });
  }
}

function corsHeaders(): Record<string, string> {
  return {
    "Access-Control-Allow-Origin": "*",
    "Access-Control-Allow-Methods": "GET, POST, OPTIONS",
    "Access-Control-Allow-Headers": "Content-Type",
  };
}

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    if (request.method === "OPTIONS") {
      return new Response(null, { status: 204, headers: corsHeaders() });
    }

    const url = new URL(request.url);
    if (
      url.pathname === "/ws" ||
      url.pathname === "/api/state" ||
      url.pathname === "/api/reset" ||
      url.pathname === "/api/telemetry"
    ) {
      const id = env.ROVER_HUB.idFromName("agrorover-primary");
      const res = await env.ROVER_HUB.get(id).fetch(request);
      if (url.pathname === "/ws") return res;
      const headers = new Headers(res.headers);
      for (const [k, v] of Object.entries(corsHeaders())) headers.set(k, v);
      return new Response(res.body, { status: res.status, headers });
    }

    return env.ASSETS.fetch(request);
  },
};
