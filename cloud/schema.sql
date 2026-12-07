-- Tabla unica en Cloudflare D1 para persistir el recorrido actual del AgroRover
CREATE TABLE IF NOT EXISTS telemetry_trail (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  ts_ms INTEGER NOT NULL,
  x_cm REAL NOT NULL,
  y_cm REAL NOT NULL,
  theta_deg REAL NOT NULL,
  moisture_pct INTEGER NOT NULL
);
