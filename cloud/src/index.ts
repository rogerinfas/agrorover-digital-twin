import { CropProfile, CropStage, evaluateAgronomy } from "./agronomy";

export interface Env {
  DB: D1Database;
  ROVER_HUB: DurableObjectNamespace;
  ASSETS: Fetcher;
  ROVER_INGEST_KEY?: string;
}

interface TelemetryPayload {
  event?: "STATE" | "SOIL_SAMPLE" | "CROP_HARVESTED" | "RESET_POSE";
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
  uptime_s?: number;
}

interface HubState {
  missionId: string;
  missionName: string;
  cropProfile: CropProfile;
  cropStage: CropStage;
  roverOnline: boolean;
  lastSeenIso: string | null;
  pose: { x_cm: number; y_cm: number; theta_deg: number; distance_cm: number };
  motion: string;
  laserMode: "off" | "on" | "blink";
  servos: [number, number, number, number, number];
  moisture: { raw: number; pct: number };
  rssi: number;
  samplesCount: number;
  harvestsCount: number;
  resetRequested: boolean;
}

async function ensureSchema(db: D1Database): Promise<void> {
  await db.batch([
    db.prepare(`CREATE TABLE IF NOT EXISTS missions (
      id TEXT PRIMARY KEY,
      name TEXT NOT NULL,
      crop_profile TEXT NOT NULL DEFAULT 'cebolla',
      crop_stage TEXT NOT NULL DEFAULT 'cosecha',
      started_at TEXT NOT NULL,
      ended_at TEXT,
      distance_cm REAL NOT NULL DEFAULT 0,
      samples_count INTEGER NOT NULL DEFAULT 0,
      harvests_count INTEGER NOT NULL DEFAULT 0
    )`),
    db.prepare(`CREATE TABLE IF NOT EXISTS trajectory_points (
      id INTEGER PRIMARY KEY AUTOINCREMENT,
      mission_id TEXT NOT NULL,
      ts_ms INTEGER NOT NULL,
      x_cm REAL NOT NULL,
      y_cm REAL NOT NULL,
      theta_deg REAL NOT NULL,
      motion TEXT NOT NULL,
      laser_mode TEXT NOT NULL,
      s1 INTEGER NOT NULL,
      s2 INTEGER NOT NULL,
      s3 INTEGER NOT NULL,
      s4 INTEGER NOT NULL,
      s5 INTEGER NOT NULL,
      moisture_pct INTEGER NOT NULL,
      moisture_raw INTEGER NOT NULL
    )`),
    db.prepare(`CREATE TABLE IF NOT EXISTS soil_samples (
      id INTEGER PRIMARY KEY AUTOINCREMENT,
      mission_id TEXT NOT NULL,
      ts_iso TEXT NOT NULL,
      x_cm REAL NOT NULL,
      y_cm REAL NOT NULL,
      theta_deg REAL NOT NULL,
      moisture_raw INTEGER NOT NULL,
      moisture_pct INTEGER NOT NULL,
      crop_profile TEXT NOT NULL,
      crop_stage TEXT NOT NULL,
      diagnosis_status TEXT NOT NULL,
      prescription TEXT NOT NULL
    )`),
    db.prepare(`CREATE TABLE IF NOT EXISTS harvest_events (
      id INTEGER PRIMARY KEY AUTOINCREMENT,
      mission_id TEXT NOT NULL,
      ts_iso TEXT NOT NULL,
      x_cm REAL NOT NULL,
      y_cm REAL NOT NULL,
      theta_deg REAL NOT NULL,
      crop_profile TEXT NOT NULL,
      moisture_pct INTEGER NOT NULL,
      laser_aligned INTEGER NOT NULL DEFAULT 0,
      s1 INTEGER NOT NULL,
      s2 INTEGER NOT NULL,
      s3 INTEGER NOT NULL,
      s4 INTEGER NOT NULL,
      s5 INTEGER NOT NULL,
      diagnosis_status TEXT NOT NULL
    )`),
  ]);
}

function makeMissionId(): string {
  const now = new Date();
  const ymd = now.toISOString().slice(0, 10).replace(/-/g, "");
  const hms = now.toISOString().slice(11, 19).replace(/:/g, "");
  return `MSN-${ymd}-${hms}`;
}

export class AgroRoverHub implements DurableObject {
  private state: DurableObjectState;
  private env: Env;
  private hub: HubState;
  private initialized = false;
  private lastPersistedAt = 0;
  private lastPersistedX = 0;
  private lastPersistedY = 0;
  private lastPersistedMotion = "stop";

  constructor(state: DurableObjectState, env: Env) {
    this.state = state;
    this.env = env;
    this.hub = {
      missionId: "",
      missionName: "Misión Agrícola Inicial",
      cropProfile: "cebolla",
      cropStage: "cosecha",
      roverOnline: false,
      lastSeenIso: null,
      pose: { x_cm: 0, y_cm: 0, theta_deg: 90, distance_cm: 0 },
      motion: "stop",
      laserMode: "off",
      servos: [90, 90, 90, 90, 90],
      moisture: { raw: 4095, pct: 0 },
      rssi: -55,
      samplesCount: 0,
      harvestsCount: 0,
      resetRequested: false,
    };
  }

  private async initIfNeeded(): Promise<void> {
    if (this.initialized) return;
    await ensureSchema(this.env.DB);
    const saved = await this.state.storage.get<HubState>("hub_state");
    if (saved && saved.missionId) {
      this.hub = saved;
    } else {
      const id = makeMissionId();
      const started = new Date().toISOString();
      this.hub.missionId = id;
      await this.env.DB.prepare(
        `INSERT OR IGNORE INTO missions (id, name, crop_profile, crop_stage, started_at) VALUES (?, ?, ?, ?, ?)`
      )
        .bind(id, this.hub.missionName, this.hub.cropProfile, this.hub.cropStage, started)
        .run();
      await this.state.storage.put("hub_state", this.hub);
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

    // 1. WebSocket connection for real-time spectators & projector
    if (url.pathname === "/ws") {
      if (request.headers.get("Upgrade") !== "websocket") {
        return new Response("Expected WebSocket", { status: 426 });
      }
      const pair = new WebSocketPair();
      const [client, server] = Object.values(pair);
      this.state.acceptWebSocket(server);
      const diag = evaluateAgronomy(
        this.hub.cropProfile,
        this.hub.cropStage,
        this.hub.moisture.pct
      );
      server.send(
        JSON.stringify({
          type: "WELCOME",
          state: this.hub,
          diagnosis: diag,
          viewers: this.state.getWebSockets().length,
        })
      );
      this.broadcast({
        type: "VIEWERS",
        viewers: this.state.getWebSockets().length,
      });
      return new Response(null, { status: 101, webSocket: client });
    }

    // 2. Current state snapshot
    if (url.pathname === "/api/state" && request.method === "GET") {
      const diag = evaluateAgronomy(
        this.hub.cropProfile,
        this.hub.cropStage,
        this.hub.moisture.pct
      );
      const samples = await this.env.DB.prepare(
        `SELECT * FROM soil_samples WHERE mission_id = ? ORDER BY id ASC`
      )
        .bind(this.hub.missionId)
        .all();
      const harvests = await this.env.DB.prepare(
        `SELECT * FROM harvest_events WHERE mission_id = ? ORDER BY id ASC`
      )
        .bind(this.hub.missionId)
        .all();
      const trail = await this.env.DB.prepare(
        `SELECT x_cm, y_cm, theta_deg, motion, laser_mode, ts_ms FROM trajectory_points WHERE mission_id = ? ORDER BY id ASC LIMIT 1500`
      )
        .bind(this.hub.missionId)
        .all();

      return Response.json({
        state: this.hub,
        diagnosis: diag,
        viewers: this.state.getWebSockets().length,
        trail: trail.results ?? [],
        samples: samples.results ?? [],
        harvests: harvests.results ?? [],
      });
    }

    // 3. Change active crop profile / stage or create new mission
    if (url.pathname === "/api/config" && request.method === "POST") {
      const body = (await request.json()) as {
        cropProfile?: CropProfile;
        cropStage?: CropStage;
      };
      if (body.cropProfile) this.hub.cropProfile = body.cropProfile;
      if (body.cropStage) this.hub.cropStage = body.cropStage;
      await this.env.DB.prepare(
        `UPDATE missions SET crop_profile = ?, crop_stage = ? WHERE id = ?`
      )
        .bind(this.hub.cropProfile, this.hub.cropStage, this.hub.missionId)
        .run();
      await this.state.storage.put("hub_state", this.hub);
      const diag = evaluateAgronomy(
        this.hub.cropProfile,
        this.hub.cropStage,
        this.hub.moisture.pct
      );
      this.broadcast({ type: "CONFIG_UPDATED", state: this.hub, diagnosis: diag });
      return Response.json({ ok: true, state: this.hub, diagnosis: diag });
    }

    if (url.pathname === "/api/missions/new" && request.method === "POST") {
      const body = (await request.json().catch(() => ({}))) as {
        name?: string;
        cropProfile?: CropProfile;
        cropStage?: CropStage;
      };
      const nowIso = new Date().toISOString();
      await this.env.DB.prepare(`UPDATE missions SET ended_at = ? WHERE id = ?`)
        .bind(nowIso, this.hub.missionId)
        .run();

      const newId = makeMissionId();
      this.hub.missionId = newId;
      this.hub.missionName = body.name?.trim() || `Parcela ${newId.slice(-6)}`;
      if (body.cropProfile) this.hub.cropProfile = body.cropProfile;
      if (body.cropStage) this.hub.cropStage = body.cropStage;
      this.hub.pose = { x_cm: 0, y_cm: 0, theta_deg: 90, distance_cm: 0 };
      this.hub.samplesCount = 0;
      this.hub.harvestsCount = 0;
      this.hub.resetRequested = true;

      await this.env.DB.prepare(
        `INSERT INTO missions (id, name, crop_profile, crop_stage, started_at) VALUES (?, ?, ?, ?, ?)`
      )
        .bind(newId, this.hub.missionName, this.hub.cropProfile, this.hub.cropStage, nowIso)
        .run();
      await this.state.storage.put("hub_state", this.hub);

      const diag = evaluateAgronomy(
        this.hub.cropProfile,
        this.hub.cropStage,
        this.hub.moisture.pct
      );
      this.broadcast({ type: "MISSION_RESET", state: this.hub, diagnosis: diag });
      return Response.json({ ok: true, state: this.hub });
    }

    // 4. ESP32 / Simulator Real-Time Telemetry Ingestion
    if (url.pathname === "/api/telemetry" && request.method === "POST") {
      if (this.env.ROVER_INGEST_KEY) {
        const key = request.headers.get("x-rover-key");
        if (key !== this.env.ROVER_INGEST_KEY) {
          return Response.json({ error: "Unauthorized rover key" }, { status: 401 });
        }
      }
      const p = (await request.json()) as TelemetryPayload;
      const now = Date.now();
      const nowIso = new Date(now).toISOString();

      this.hub.roverOnline = true;
      this.hub.lastSeenIso = nowIso;
      if (typeof p.x_cm === "number") this.hub.pose.x_cm = Number(p.x_cm.toFixed(1));
      if (typeof p.y_cm === "number") this.hub.pose.y_cm = Number(p.y_cm.toFixed(1));
      if (typeof p.theta_deg === "number") this.hub.pose.theta_deg = Number(p.theta_deg.toFixed(1));
      if (typeof p.distance_cm === "number")
        this.hub.pose.distance_cm = Number(p.distance_cm.toFixed(1));
      if (p.motion) this.hub.motion = p.motion;
      if (p.laser_mode) this.hub.laserMode = p.laser_mode;
      if (Array.isArray(p.servos) && p.servos.length === 5) this.hub.servos = p.servos;
      if (typeof p.moisture_raw === "number") this.hub.moisture.raw = p.moisture_raw;
      if (typeof p.moisture_pct === "number") this.hub.moisture.pct = p.moisture_pct;
      if (typeof p.rssi === "number") this.hub.rssi = p.rssi;

      const diag = evaluateAgronomy(
        this.hub.cropProfile,
        this.hub.cropStage,
        this.hub.moisture.pct
      );

      // Persist trajectory points when moving, changing motion, or every 2.5s
      const dx = this.hub.pose.x_cm - this.lastPersistedX;
      const dy = this.hub.pose.y_cm - this.lastPersistedY;
      const moved = Math.hypot(dx, dy) >= 2.5;
      const motionChanged = this.hub.motion !== this.lastPersistedMotion;

      if (moved || motionChanged || now - this.lastPersistedAt >= 2500) {
        this.lastPersistedAt = now;
        this.lastPersistedX = this.hub.pose.x_cm;
        this.lastPersistedY = this.hub.pose.y_cm;
        this.lastPersistedMotion = this.hub.motion;

        await this.env.DB.batch([
          this.env.DB.prepare(
            `INSERT INTO trajectory_points
             (mission_id, ts_ms, x_cm, y_cm, theta_deg, motion, laser_mode, s1, s2, s3, s4, s5, moisture_pct, moisture_raw)
             VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)`
          ).bind(
            this.hub.missionId,
            now,
            this.hub.pose.x_cm,
            this.hub.pose.y_cm,
            this.hub.pose.theta_deg,
            this.hub.motion,
            this.hub.laserMode,
            this.hub.servos[0],
            this.hub.servos[1],
            this.hub.servos[2],
            this.hub.servos[3],
            this.hub.servos[4],
            this.hub.moisture.pct,
            this.hub.moisture.raw
          ),
          this.env.DB.prepare(`UPDATE missions SET distance_cm = ? WHERE id = ?`).bind(
            this.hub.pose.distance_cm,
            this.hub.missionId
          ),
        ]);
      }

      let createdSample: Record<string, unknown> | null = null;
      let createdHarvest: Record<string, unknown> | null = null;

      if (p.event === "SOIL_SAMPLE") {
        this.hub.samplesCount += 1;
        await this.env.DB.batch([
          this.env.DB.prepare(
            `INSERT INTO soil_samples
             (mission_id, ts_iso, x_cm, y_cm, theta_deg, moisture_raw, moisture_pct, crop_profile, crop_stage, diagnosis_status, prescription)
             VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)`
          ).bind(
            this.hub.missionId,
            nowIso,
            this.hub.pose.x_cm,
            this.hub.pose.y_cm,
            this.hub.pose.theta_deg,
            this.hub.moisture.raw,
            this.hub.moisture.pct,
            this.hub.cropProfile,
            this.hub.cropStage,
            diag.status,
            diag.prescription
          ),
          this.env.DB.prepare(`UPDATE missions SET samples_count = ? WHERE id = ?`).bind(
            this.hub.samplesCount,
            this.hub.missionId
          ),
        ]);
        createdSample = {
          ts_iso: nowIso,
          x_cm: this.hub.pose.x_cm,
          y_cm: this.hub.pose.y_cm,
          moisture_raw: this.hub.moisture.raw,
          moisture_pct: this.hub.moisture.pct,
          crop_profile: this.hub.cropProfile,
          crop_stage: this.hub.cropStage,
          diagnosis_status: diag.status,
          prescription: diag.prescription,
        };
      } else if (p.event === "CROP_HARVESTED") {
        this.hub.harvestsCount += 1;
        const laserAligned = this.hub.laserMode !== "off" ? 1 : 0;
        await this.env.DB.batch([
          this.env.DB.prepare(
            `INSERT INTO harvest_events
             (mission_id, ts_iso, x_cm, y_cm, theta_deg, crop_profile, moisture_pct, laser_aligned, s1, s2, s3, s4, s5, diagnosis_status)
             VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)`
          ).bind(
            this.hub.missionId,
            nowIso,
            this.hub.pose.x_cm,
            this.hub.pose.y_cm,
            this.hub.pose.theta_deg,
            this.hub.cropProfile,
            this.hub.moisture.pct,
            laserAligned,
            this.hub.servos[0],
            this.hub.servos[1],
            this.hub.servos[2],
            this.hub.servos[3],
            this.hub.servos[4],
            diag.status
          ),
          this.env.DB.prepare(`UPDATE missions SET harvests_count = ? WHERE id = ?`).bind(
            this.hub.harvestsCount,
            this.hub.missionId
          ),
        ]);
        createdHarvest = {
          ts_iso: nowIso,
          x_cm: this.hub.pose.x_cm,
          y_cm: this.hub.pose.y_cm,
          crop_profile: this.hub.cropProfile,
          moisture_pct: this.hub.moisture.pct,
          laser_aligned: laserAligned,
          diagnosis_status: diag.status,
        };
      }

      const resetAck = this.hub.resetRequested;
      if (resetAck) this.hub.resetRequested = false;
      await this.state.storage.put("hub_state", this.hub);

      this.broadcast({
        type: "TELEMETRY",
        event: p.event || "STATE",
        state: this.hub,
        diagnosis: diag,
        sample: createdSample,
        harvest: createdHarvest,
      });

      return Response.json({
        ok: true,
        missionId: this.hub.missionId,
        resetPose: resetAck,
        cropProfile: this.hub.cropProfile,
        cropStage: this.hub.cropStage,
        diagnosisStatus: diag.status,
      });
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
    "Access-Control-Allow-Headers": "Content-Type, x-rover-key",
  };
}

export default {
  async fetch(request: Request, env: Env): Promise<Response> {
    if (request.method === "OPTIONS") {
      return new Response(null, { status: 204, headers: corsHeaders() });
    }

    const url = new URL(request.url);

    // Route real-time WebSocket & stateful API calls to the singleton Durable Object
    if (
      url.pathname === "/ws" ||
      url.pathname === "/api/telemetry" ||
      url.pathname === "/api/state" ||
      url.pathname === "/api/config" ||
      url.pathname === "/api/missions/new"
    ) {
      const id = env.ROVER_HUB.idFromName("agrorover-primary");
      const stub = env.ROVER_HUB.get(id);
      const res = await stub.fetch(request);
      if (url.pathname === "/ws") return res;
      const headers = new Headers(res.headers);
      for (const [k, v] of Object.entries(corsHeaders())) headers.set(k, v);
      return new Response(res.body, { status: res.status, headers });
    }

    // List stored missions from Cloudflare D1
    if (url.pathname === "/api/missions" && request.method === "GET") {
      await ensureSchema(env.DB);
      const rows = await env.DB.prepare(
        `SELECT * FROM missions ORDER BY started_at DESC LIMIT 30`
      ).all();
      return Response.json(
        { missions: rows.results ?? [] },
        { headers: corsHeaders() }
      );
    }

    // Mission replay & CSV export endpoints
    const exportMatch = url.pathname.match(/^\/api\/missions\/([^/]+)\/export\.csv$/);
    if (exportMatch && request.method === "GET") {
      await ensureSchema(env.DB);
      const missionId = exportMatch[1];
      const samples = await env.DB.prepare(
        `SELECT * FROM soil_samples WHERE mission_id = ? ORDER BY id ASC`
      )
        .bind(missionId)
        .all();
      const harvests = await env.DB.prepare(
        `SELECT * FROM harvest_events WHERE mission_id = ? ORDER BY id ASC`
      )
        .bind(missionId)
        .all();

      const lines = [
        "tipo,timestamp,x_cm,y_cm,humedad_pct,adc_raw,cultivo,etapa,laser_alineado,diagnostico,prescripcion",
      ];
      for (const s of (samples.results ?? []) as Record<string, unknown>[]) {
        const presc = String(s.prescription ?? "").replace(/"/g, '""');
        lines.push(
          `MUESTRA_SUELO,${s.ts_iso},${s.x_cm},${s.y_cm},${s.moisture_pct},${s.moisture_raw},${s.crop_profile},${s.crop_stage},-,${s.diagnosis_status},"${presc}"`
        );
      }
      for (const h of (harvests.results ?? []) as Record<string, unknown>[]) {
        lines.push(
          `COSECHA_CULTIVO,${h.ts_iso},${h.x_cm},${h.y_cm},${h.moisture_pct},-,${h.crop_profile},-,${h.laser_aligned ? "SI" : "NO"},${h.diagnosis_status},"Cultivo recolectado"`
        );
      }

      return new Response(lines.join("\n"), {
        headers: {
          ...corsHeaders(),
          "Content-Type": "text/csv; charset=utf-8",
          "Content-Disposition": `attachment; filename="agrorover_${missionId}.csv"`,
        },
      });
    }

    const missionMatch = url.pathname.match(/^\/api\/missions\/([^/]+)$/);
    if (missionMatch && request.method === "GET") {
      await ensureSchema(env.DB);
      const missionId = missionMatch[1];
      const mission = await env.DB.prepare(`SELECT * FROM missions WHERE id = ?`)
        .bind(missionId)
        .first();
      const trail = await env.DB.prepare(
        `SELECT * FROM trajectory_points WHERE mission_id = ? ORDER BY id ASC LIMIT 2500`
      )
        .bind(missionId)
        .all();
      const samples = await env.DB.prepare(
        `SELECT * FROM soil_samples WHERE mission_id = ? ORDER BY id ASC`
      )
        .bind(missionId)
        .all();
      const harvests = await env.DB.prepare(
        `SELECT * FROM harvest_events WHERE mission_id = ? ORDER BY id ASC`
      )
        .bind(missionId)
        .all();

      return Response.json(
        {
          mission,
          trail: trail.results ?? [],
          samples: samples.results ?? [],
          harvests: harvests.results ?? [],
        },
        { headers: corsHeaders() }
      );
    }

    return env.ASSETS.fetch(request);
  },
};
