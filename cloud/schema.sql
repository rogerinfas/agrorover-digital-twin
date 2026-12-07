-- Esquema relacional Cloudflare D1 para AgroRover Digital Twin

CREATE TABLE IF NOT EXISTS missions (
  id TEXT PRIMARY KEY,
  name TEXT NOT NULL,
  crop_profile TEXT NOT NULL DEFAULT 'cebolla',
  crop_stage TEXT NOT NULL DEFAULT 'cosecha',
  started_at TEXT NOT NULL,
  ended_at TEXT,
  distance_cm REAL NOT NULL DEFAULT 0,
  samples_count INTEGER NOT NULL DEFAULT 0,
  harvests_count INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE IF NOT EXISTS trajectory_points (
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
);

CREATE INDEX IF NOT EXISTS idx_traj_mission ON trajectory_points(mission_id, id);

CREATE TABLE IF NOT EXISTS soil_samples (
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
);

CREATE INDEX IF NOT EXISTS idx_samples_mission ON soil_samples(mission_id, id);

CREATE TABLE IF NOT EXISTS harvest_events (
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
);

CREATE INDEX IF NOT EXISTS idx_harvests_mission ON harvest_events(mission_id, id);
