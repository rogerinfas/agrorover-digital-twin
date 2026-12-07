/*
 * =========================================================================
 *  MAPA GENERAL DE CONEXIONES — ROBOT ESP32 DEVKIT V1 (30 PINES)
 * =========================================================================
 *  1. CARRITO 4WD (Puente H L298N — jumpers ENA, ENB y 5V puestos):
 *     - IN1 -> D2   | IN2 -> D4   (Lado izquierdo: OUT1 / OUT2)
 *     - IN3 -> D18  | IN4 -> D19  (Lado derecho:   OUT3 / OUT4)
 *     - 12V / GND <- Portapilas 2x18650 (7.4V - 8.4V)
 *     - GND -> Columna AZUL (-) izquierda del protoboard
 *     - Autonomía (solo sin USB-C): bornero 5V del L298N -> pin VIN del ESP32
 *
 *  2. SERVOMOTORES (5 activos):
 *     - Energía de los 5 servos: Rojo (+) -> Columna ROJA (+) DERECHA (4xAA)
 *                                Café (-) -> Columna AZUL (-) DERECHA (GND)
 *     - Servo 1 · Base Circular (MG995)       -> D23 | Rango: 75° a 180°
 *     - Servo 2 · Articulación (SG90 azul)    -> D22 | Cable AMARILLO | 0° a 180°
 *     - Servo 3 · Garra Izquierda (SG90)      -> D25 | Cable VERDE    | 60° a 150° (espejo)
 *     - Servo 4 · Garra Derecha (SG90)        -> D26 | Cable NEGRO    | 120° a 30° (180°-α)
 *     - Servo 5 · Sonda Humedad (SG90)        -> D13 | Cable AZUL     | 0° a 135°
 *
 *  3. SENSOR DE HUMEDAD DE SUELO (YL-69 / FC-28):
 *     - Tenedor <-> 2 pines traseros de la plaquita azul (sin polaridad)
 *     - VCC -> 3V3 del ESP32 (NUNCA 5V)
 *     - GND -> Columna AZUL (-) izquierda del protoboard
 *     - AO  -> VP (GPIO36) del ESP32 (ADC1 compatible con Wi-Fi)
 *     - DO  -> Sin conectar
 *
 *  4. LÁSER ROJO MIRA (KY-008 / HW-493):
 *     - S   -> D33 del ESP32
 *     - (-) -> Columna AZUL (-) del protoboard
 *     - Pin del medio -> Sin conectar (cabecita vacía)
 *
 *  5. TIERRA COMÚN (GND):
 *     - Columna AZUL (-) izquierda puenteada con Columna AZUL (-) derecha.
 *     - NUNCA unir Columna ROJA (+) izquierda con Columna ROJA (+) derecha.
 * =========================================================================
 */

#include <WiFi.h>
#include <WebServer.h>
#include <esp_arduino_version.h>

// ================= CONFIGURACIÓN WI-FI (ACCESS POINT) =================
const char* AP_SSID = "ESP32_Carrito";
const char* AP_PASS = "12345678";

// ================= PINES DEL L298N (CARRITO 4WD) =================
// Lado izquierdo (Canal A: OUT1 y OUT2)
const int IN1 = 2;
const int IN2 = 4;

// Lado derecho (Canal B: OUT3 y OUT4)
const int IN3 = 18;
const int IN4 = 19;

// Calibración verificada del carrito:
const bool INVERT_LEFT  = true;
const bool INVERT_RIGHT = true;

// ================= SERVOS ACTIVOS (AGREGAMOS UNO A UNO) =================
// Servo 1 (MG995 · Base circular) -> Pin D23 (LIMITADO 75° a 180°)
// Servo 2 (SG90 azul)             -> Pin D22 | Cable señal: AMARILLO (0° a 180°)
// Servo 3 (SG90 · Garra Izq)      -> Pin D25 | Cable señal: VERDE (LIMITADO 60° a 150°, espejo con D26)
// Servo 4 (SG90 · Garra Der)      -> Pin D26 | Cable señal: NEGRO (espejo: 180° - alpha -> 120° a 30°)
// Servo 5 (SG90 · Sonda Humedad)  -> Pin D13 | Cable señal: AZUL (Subir/Bajar sensor, LIMITADO 0° a 135°)
const int NUM_SERVOS = 5;
const int SERVO_PINS[NUM_SERVOS] = {  23,  22,  25,  26,  13 };
const int SERVO_CH[NUM_SERVOS]   = {   0,   1,   2,   3,   4 }; // Para Core 2.x
const int SERVO_MIN[NUM_SERVOS]  = {  75,   0,  60,  30,   0 };
const int SERVO_MAX[NUM_SERVOS]  = { 180, 180, 150, 120, 135 };
const int SERVO_INIT[NUM_SERVOS] = {  90,  90,  90,  90,  90 };

const int SERVO_FREQ = 50; // 50 Hz estándar
const int SERVO_RES  = 16; // 16 bits de resolución

int servoAngles[NUM_SERVOS]  = { 90, 90, 90, 90, 90 };
int servoTargets[NUM_SERVOS] = { 90, 90, 90, 90, 90 };

// Rampa suave no-bloqueante para TODOS los servos (protege pilas 4xAA de picos bruscos)
// MG995 (idx 0) avanza 1° cada 15 ms para evitar golpe de corriente; SG90 avanzan 2° cada 12 ms
const int SERVO_STEP_DEG[NUM_SERVOS]          = {  1,  2,  2,  2,  2 };
const unsigned long SERVO_STEP_MS[NUM_SERVOS] = { 15, 12, 12, 12, 12 };
unsigned long lastServoStep[NUM_SERVOS]       = {  0,  0,  0,  0,  0 };

// ================= SENSOR DE HUMEDAD DE SUELO (YL-69 / FC-28) =================
// VCC -> 3V3 | GND -> columna azul (-) | AO -> VP (GPIO36, ADC1 compatible con Wi-Fi)
const int PIN_MOISTURE = 36;
const int MOISTURE_DRY = 4095; // Valor ADC en aire / completamente seco (0%)
const int MOISTURE_WET = 1400; // Valor ADC en agua / muy húmedo (100%)

// ================= LÁSER ROJO KY-008 =================
// S -> D33 | - -> columna azul (-) | Pin del medio sin conectar
const int PIN_LASER = 33;
// 0 = apagado, 1 = encendido fijo, 2 = parpadeo
int laserMode = 0;
bool laserPinState = false;
unsigned long lastLaserToggle = 0;

// Temporizador de auto-parada para pruebas seguras por USB/Serie
unsigned long motorAutoStopAt = 0;

WebServer server(80);

// ================= CONTROL DE MOTORES TT =================
void setLeftMotors(int dir) {
  if (INVERT_LEFT) dir = -dir;
  if (dir > 0) {
    digitalWrite(IN1, HIGH);
    digitalWrite(IN2, LOW);
  } else if (dir < 0) {
    digitalWrite(IN1, LOW);
    digitalWrite(IN2, HIGH);
  } else {
    digitalWrite(IN1, LOW);
    digitalWrite(IN2, LOW);
  }
}

void setRightMotors(int dir) {
  if (INVERT_RIGHT) dir = -dir;
  if (dir > 0) {
    digitalWrite(IN3, HIGH);
    digitalWrite(IN4, LOW);
  } else if (dir < 0) {
    digitalWrite(IN3, LOW);
    digitalWrite(IN4, HIGH);
  } else {
    digitalWrite(IN3, LOW);
    digitalWrite(IN4, LOW);
  }
}

void stopMotors()   { setLeftMotors(0);  setRightMotors(0);  }
void moveForward()  { setLeftMotors(-1); setRightMotors(-1); }
void moveBackward() { setLeftMotors(1);  setRightMotors(1);  }
void turnLeft()     { setLeftMotors(-1); setRightMotors(1);  }
void turnRight()    { setLeftMotors(1);  setRightMotors(-1); }
void testRightFwd() { setLeftMotors(0);  setRightMotors(-1); }
void testRightBwd() { setLeftMotors(0);  setRightMotors(1);  }
void testLeftFwd()  { setLeftMotors(-1); setRightMotors(0);  }
void testLeftBwd()  { setLeftMotors(1);  setRightMotors(0);  }

// ================= CONTROL DE SERVOS (LEDC NATIVO + RAMPA SUAVE) =================
void writeServoHardware(int idx, int angle) {
  if (idx < 0 || idx >= NUM_SERVOS) return;
  angle = constrain(angle, SERVO_MIN[idx], SERVO_MAX[idx]);
  servoAngles[idx] = angle;

  uint32_t us = map(angle, 0, 180, 500, 2400);
  uint32_t duty = (us * 65535UL) / 20000UL;

#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  ledcWrite(SERVO_PINS[idx], duty);
#else
  ledcWrite(SERVO_CH[idx], duty);
#endif
}

// Define ángulo objetivo de la garra (D25 = alpha, D26 = 180 - alpha) con rampa suave
void setClawTarget(int alpha) {
  alpha = constrain(alpha, SERVO_MIN[2], SERVO_MAX[2]);
  servoTargets[2] = alpha;
  servoTargets[3] = 180 - alpha;
}

// Define ángulo objetivo para cualquier servo individual con rampa suave
void setServoTarget(int idx, int angle) {
  if (idx < 0 || idx >= NUM_SERVOS) return;
  if (idx == 2) {
    setClawTarget(angle);
    return;
  }
  if (idx == 3) {
    setClawTarget(180 - angle);
    return;
  }
  servoTargets[idx] = constrain(angle, SERVO_MIN[idx], SERVO_MAX[idx]);
}

// Avanza todos los servos paso a paso sin bloquear el Wi-Fi ni el carrito
void updateServosSmooth() {
  unsigned long now = millis();

  // Servos individuales: 0 (Base MG995), 1 (Articulacion SG90), 4 (Sonda SG90)
  const int singles[3] = { 0, 1, 4 };
  for (int k = 0; k < 3; k++) {
    int i = singles[k];
    if (servoAngles[i] == servoTargets[i]) continue;
    if (now - lastServoStep[i] < SERVO_STEP_MS[i]) continue;
    lastServoStep[i] = now;

    int nextAngle;
    if (servoAngles[i] < servoTargets[i]) {
      nextAngle = min(servoAngles[i] + SERVO_STEP_DEG[i], servoTargets[i]);
    } else {
      nextAngle = max(servoAngles[i] - SERVO_STEP_DEG[i], servoTargets[i]);
    }
    writeServoHardware(i, nextAngle);
  }

  // Garra doble sincronizada en espejo: idx 2 (D25) e idx 3 (D26 = 180 - alpha)
  if (servoAngles[2] != servoTargets[2] && (now - lastServoStep[2] >= SERVO_STEP_MS[2])) {
    lastServoStep[2] = now;
    int nextAlpha;
    if (servoAngles[2] < servoTargets[2]) {
      nextAlpha = min(servoAngles[2] + SERVO_STEP_DEG[2], servoTargets[2]);
    } else {
      nextAlpha = max(servoAngles[2] - SERVO_STEP_DEG[2], servoTargets[2]);
    }
    writeServoHardware(2, nextAlpha);
    writeServoHardware(3, 180 - nextAlpha);
  }
}

// ================= LECTURA DE HUMEDAD DE SUELO =================
int readMoistureRaw() {
  long sum = 0;
  for (int i = 0; i < 8; i++) {
    sum += analogRead(PIN_MOISTURE);
    delay(2);
  }
  return (int)(sum / 8);
}

int moistureRawToPct(int raw) {
  return constrain(map(raw, MOISTURE_DRY, MOISTURE_WET, 0, 100), 0, 100);
}

// ================= INTERFAZ WEB =================
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
  <title>ESP32 Carrito + Servo</title>
  <style>
    * { box-sizing: border-box; -webkit-tap-highlight-color: transparent; }
    body {
      margin: 0;
      padding: 14px 12px 28px;
      background: #0d1117;
      color: #e6edf3;
      font-family: system-ui, -apple-system, sans-serif;
      user-select: none;
      -webkit-user-select: none;
      display: flex;
      flex-direction: column;
      align-items: center;
      gap: 16px;
    }
    .wrap {
      width: 100%;
      max-width: 460px;
      display: flex;
      flex-direction: column;
      gap: 14px;
    }
    header {
      display: flex;
      justify-content: space-between;
      align-items: center;
      gap: 8px;
    }
    h1 { margin: 0; font-size: 1.2rem; color: #58a6ff; }
    #status {
      padding: 5px 12px;
      border-radius: 999px;
      background: #161b22;
      border: 1px solid #30363d;
      color: #7ee787;
      font-size: 0.82rem;
      font-weight: 600;
      white-space: nowrap;
    }
    .card {
      background: #161b22;
      border: 1px solid #30363d;
      border-radius: 16px;
      padding: 14px;
    }
    .section-title {
      margin: 0 0 12px 0;
      font-size: 0.92rem;
      color: #8b949e;
      text-transform: uppercase;
      letter-spacing: 0.6px;
      display: flex;
      justify-content: space-between;
      align-items: center;
    }
    .pad {
      display: grid;
      grid-template-columns: repeat(3, 84px);
      grid-template-rows: repeat(3, 74px);
      gap: 10px;
      justify-content: center;
    }
    .pad button {
      border: none;
      border-radius: 14px;
      font-size: 1.6rem;
      font-weight: 700;
      color: #fff;
      background: #2563eb;
      box-shadow: 0 4px 0 #1d4ed8;
      touch-action: none;
      cursor: pointer;
    }
    .pad button:active, .pad button.pressed {
      transform: translateY(3px);
      box-shadow: 0 1px 0 #1d4ed8;
      background: #3b82f6;
    }
    .pad button.stop {
      background: #dc2626;
      box-shadow: 0 4px 0 #991b1b;
      font-size: 1rem;
    }
    .pad button.stop:active, .pad button.stop.pressed {
      box-shadow: 0 1px 0 #991b1b;
      background: #ef4444;
    }
    .servo-list { display: flex; flex-direction: column; gap: 12px; }
    .servo-item {
      background: #0d1117;
      border: 1px solid #21262d;
      border-radius: 12px;
      padding: 10px 12px;
    }
    .servo-head {
      display: flex;
      justify-content: space-between;
      align-items: center;
      margin-bottom: 8px;
      gap: 8px;
    }
    .servo-name { font-weight: 700; font-size: 0.95rem; color: #58a6ff; }
    .servo-pin {
      font-size: 0.72rem;
      color: #8b949e;
      background: #161b22;
      border: 1px solid #30363d;
      padding: 2px 7px;
      border-radius: 999px;
    }
    .servo-val {
      font-weight: 800;
      font-size: 1.05rem;
      color: #3fb950;
      min-width: 44px;
      text-align: right;
    }
    input[type=range] {
      -webkit-appearance: none;
      width: 100%;
      height: 12px;
      border-radius: 6px;
      background: #21262d;
      outline: none;
      margin: 4px 0 8px;
    }
    input[type=range]::-webkit-slider-thumb {
      -webkit-appearance: none;
      width: 26px;
      height: 26px;
      border-radius: 50%;
      background: #58a6ff;
      cursor: pointer;
    }
    .presets {
      display: grid;
      grid-template-columns: repeat(5, 1fr);
      gap: 5px;
    }
    .presets button {
      background: #21262d;
      color: #e6edf3;
      border: 1px solid #30363d;
      border-radius: 7px;
      padding: 7px 0;
      font-size: 0.8rem;
      font-weight: 600;
      cursor: pointer;
      touch-action: manipulation;
    }
    .presets button:active { background: #30363d; }
    .moist-row {
      display: flex;
      align-items: baseline;
      justify-content: space-between;
      margin-bottom: 8px;
    }
    .moist-pct { font-size: 1.9rem; font-weight: 800; color: #38bdf8; }
    .moist-meta { text-align: right; font-size: 0.8rem; color: #8b949e; }
    .moist-state { font-weight: 700; color: #e6edf3; font-size: 0.9rem; }
    .moist-bar-bg {
      width: 100%;
      height: 10px;
      background: #21262d;
      border-radius: 999px;
      overflow: hidden;
    }
    .moist-bar {
      height: 100%;
      width: 0%;
      background: linear-gradient(90deg, #f59e0b, #22c55e, #38bdf8);
      transition: width 0.35s ease;
    }
    .laser-row {
      display: grid;
      grid-template-columns: repeat(3, 1fr);
      gap: 8px;
    }
    .laser-btn {
      background: #21262d;
      color: #e6edf3;
      border: 1px solid #30363d;
      border-radius: 10px;
      padding: 10px 6px;
      font-size: 0.85rem;
      font-weight: 700;
      cursor: pointer;
    }
    .laser-btn.active-off   { background: #30363d; border-color: #8b949e; }
    .laser-btn.active-on    { background: #dc2626; border-color: #f87171; color: #fff; box-shadow: 0 0 12px rgba(239,68,68,0.5); }
    .laser-btn.active-blink { background: #b45309; border-color: #fbbf24; color: #fff; }
    .kbd-grid {
      display: grid;
      grid-template-columns: 1fr 1fr;
      gap: 6px 10px;
      font-size: 0.78rem;
      color: #c9d1d9;
    }
    .kbd-key {
      display: inline-block;
      background: #0d1117;
      border: 1px solid #30363d;
      border-radius: 5px;
      padding: 1px 6px;
      font-family: monospace;
      font-weight: 700;
      color: #58a6ff;
    }
    #kbdBadge {
      color: #3fb950;
      font-weight: 700;
      text-transform: none;
    }
  </style>
</head>
<body>
  <div class="wrap">
    <header>
      <h1>ESP32 Carrito + Servos</h1>
      <div id="status">Detenido</div>
    </header>

    <!-- SENSOR DE HUMEDAD DE SUELO -->
    <section class="card">
      <div class="section-title"><span>Humedad de Suelo</span><span>Pin VP (GPIO36)</span></div>
      <div class="moist-row">
        <span class="moist-pct" id="moistPct">--%</span>
        <div class="moist-meta">
          <div class="moist-state" id="moistState">Leyendo...</div>
          <div id="moistRaw">ADC: --</div>
        </div>
      </div>
      <div class="moist-bar-bg"><div class="moist-bar" id="moistBar"></div></div>
    </section>

    <!-- LÁSER KY-008 -->
    <section class="card">
      <div class="section-title"><span>Láser Mira (KY-008)</span><span>Pin D33</span></div>
      <div class="laser-row">
        <button id="l_off"   class="laser-btn active-off" onclick="setLaser('off')">Apagado</button>
        <button id="l_on"    class="laser-btn"            onclick="setLaser('on')">Encendido</button>
        <button id="l_blink" class="laser-btn"            onclick="setLaser('blink')">Parpadeo</button>
      </div>
    </section>

    <!-- CONTROL DEL CARRITO -->
    <section class="card">
      <div class="section-title"><span>Control del Carrito</span><span>4WD</span></div>
      <div class="pad">
        <div></div>
        <button data-cmd="forward" aria-label="Adelante">&#9650;</button>
        <div></div>

        <button data-cmd="left" aria-label="Izquierda">&#9664;</button>
        <button data-cmd="stop" class="stop">STOP</button>
        <button data-cmd="right" aria-label="Derecha">&#9654;</button>

        <div></div>
        <button data-cmd="backward" aria-label="Atrás">&#9660;</button>
        <div></div>
      </div>
    </section>

    <!-- CONTROL DE SERVOS (UNO A UNO) -->
    <section class="card">
      <div class="section-title"><span>Control de Servos</span><span>5 servos</span></div>
      <div class="servo-list" id="servoList"></div>
    </section>

    <!-- ATAJOS TECLADO BLUETOOTH -->
    <section class="card">
      <div class="section-title"><span>Teclado Bluetooth</span><span id="kbdBadge">Listo</span></div>
      <div class="kbd-grid">
        <div><span class="kbd-key">WASD</span> / <span class="kbd-key">&uarr;&larr;&darr;&rarr;</span> Carrito</div>
        <div><span class="kbd-key">Espacio</span> STOP</div>
        <div><span class="kbd-key">I</span> / <span class="kbd-key">K</span> MG995 Arriba/Abajo</div>
        <div><span class="kbd-key">J</span> / <span class="kbd-key">L</span> Articul. Izq/Der</div>
        <div><span class="kbd-key">Q</span> / <span class="kbd-key">E</span> Garra Abrir/Cerrar</div>
        <div><span class="kbd-key">R</span> / <span class="kbd-key">F</span> Sonda Subir/Bajar</div>
        <div><span class="kbd-key">C</span> Centrar 90&deg;</div>
        <div><span class="kbd-key">X</span> Alternar L&aacute;ser</div>
      </div>
    </section>
  </div>

  <script>
    const statusEl = document.getElementById('status');
    const labels = {
      forward: 'Adelante',
      backward: 'Atrás',
      left: 'Izquierda',
      right: 'Derecha',
      stop: 'Detenido'
    };

    async function fetchFast(url) {
      const ctrl = new AbortController();
      const timer = setTimeout(() => ctrl.abort(), 1500);
      try {
        await fetch(url, { cache: 'no-store', signal: ctrl.signal });
      } finally {
        clearTimeout(timer);
      }
    }

    // ---- CONTROL DEL CARRITO ----
    let carInFlight = false;
    let carQueued = null;

    async function flushCar() {
      if (carInFlight || !carQueued) return;
      const cmd = carQueued;
      carQueued = null;
      carInFlight = true;
      statusEl.textContent = labels[cmd] || cmd;
      try {
        await fetchFast('/cmd?d=' + cmd);
      } catch (_) {
        statusEl.textContent = 'Sin conexión';
      } finally {
        carInFlight = false;
        if (carQueued) flushCar();
      }
    }

    function sendCar(cmd) {
      carQueued = cmd;
      flushCar();
    }

    document.querySelectorAll('button[data-cmd]').forEach(btn => {
      const cmd = btn.dataset.cmd;
      btn.addEventListener('pointerdown', (e) => {
        e.preventDefault();
        btn.classList.add('pressed');
        try { btn.setPointerCapture(e.pointerId); } catch (_) {}
        sendCar(cmd);
      });
      const rel = (e) => {
        e.preventDefault();
        btn.classList.remove('pressed');
        if (cmd !== 'stop') sendCar('stop');
      };
      btn.addEventListener('pointerup', rel);
      btn.addEventListener('pointercancel', rel);
    });

    window.addEventListener('blur', () => sendCar('stop'));
    document.addEventListener('visibilitychange', () => {
      if (document.hidden) sendCar('stop');
    });

    // ---- SERVOS ACTIVOS ----
    const servos = [
      { id: 1, claw: false, name: 'Servo 1 · Base (MG995)',       pin: 'D23',                   min: 75, max: 180, init: 90, presets: [75, 90, 120, 150, 180] },
      { id: 2, claw: false, name: 'Servo 2 (SG90 azul)',          pin: 'D22 amarillo',          min: 0,  max: 180, init: 90, presets: [0, 45, 90, 135, 180]   },
      { id: 3, claw: true,  name: 'Garra · Izq + Der (Espejo)',   pin: 'D25 verde + D26 negro', min: 60, max: 150, init: 90, presets: [60, 80, 90, 120, 150]  },
      { id: 5, claw: false, name: 'Sonda Humedad (Subir/Bajar)',  pin: 'D13 azul',              min: 0,  max: 135, init: 90, presets: [0, 35, 70, 100, 135]   }
    ];

    let servoInFlight = false;
    let lastServoActivity = 0;
    const servoQueue = new Map();
    const listEl = document.getElementById('servoList');

    async function flushServoQueue() {
      if (servoInFlight || servoQueue.size === 0) return;
      const [key, item] = servoQueue.entries().next().value;
      servoQueue.delete(key);
      servoInFlight = true;
      try {
        const url = item.s.claw
          ? ('/claw?ang=' + item.ang)
          : ('/servo?s=' + item.s.id + '&ang=' + item.ang);
        await fetchFast(url);
      } catch (_) {
      } finally {
        servoInFlight = false;
        if (servoQueue.size > 0) flushServoQueue();
      }
    }

    servos.forEach(s => {
      const div = document.createElement('div');
      div.className = 'servo-item';
      const presetBtns = s.presets
        .map(p => `<button onclick="setServo(${s.id}, ${p})">${p}°</button>`)
        .join('');
      const subText = s.claw
        ? `<div id="sub${s.id}" style="font-size:0.74rem;color:#8b949e;margin:-4px 0 6px;">Izq (D25): 90° | Der (D26): 90°</div>`
        : '';
      div.innerHTML = `
        <div class="servo-head">
          <div><span class="servo-name">${s.name}</span> <span class="servo-pin">${s.pin} · ${s.min}°-${s.max}°</span></div>
          <span class="servo-val" id="val${s.id}">${s.init}°</span>
        </div>
        ${subText}
        <input type="range" id="sl${s.id}" min="${s.min}" max="${s.max}" value="${s.init}">
        <div class="presets">${presetBtns}</div>
      `;
      listEl.appendChild(div);

      const sl = div.querySelector('input');
      sl.addEventListener('input', () => {
        updateServoUI(s, sl.value);
        sendServo(s, sl.value);
      });
      sl.addEventListener('change', () => {
        updateServoUI(s, sl.value);
        sendServo(s, sl.value);
      });
    });

    function updateServoUI(s, ang) {
      const a = Number(ang);
      document.getElementById('val' + s.id).textContent = a + '°';
      if (s.claw) {
        document.getElementById('sub' + s.id).textContent = `Izq (D25): ${a}° | Der (D26): ${180 - a}°`;
      }
    }

    function setServo(id, ang) {
      const s = servos.find(x => x.id === id);
      if (!s) return;
      document.getElementById('sl' + id).value = ang;
      updateServoUI(s, ang);
      sendServo(s, ang);
    }

    function sendServo(s, ang) {
      lastServoActivity = Date.now();
      servoQueue.set(s.id, { s, ang });
      flushServoQueue();
    }

    // ---- CONTROL DEL LÁSER KY-008 ----
    let currentLaserMode = 'off';
    function setLaser(mode) {
      currentLaserMode = mode;
      document.getElementById('l_off').className   = 'laser-btn' + (mode === 'off'   ? ' active-off'   : '');
      document.getElementById('l_on').className    = 'laser-btn' + (mode === 'on'    ? ' active-on'    : '');
      document.getElementById('l_blink').className = 'laser-btn' + (mode === 'blink' ? ' active-blink' : '');
      fetchFast('/laser?m=' + mode).catch(() => {});
    }

    // ---- CONTROL POR TECLADO BLUETOOTH ----
    const kbdBadge = document.getElementById('kbdBadge');
    const carKeyMap = {
      w: 'forward', arrowup: 'forward',
      s: 'backward', arrowdown: 'backward',
      a: 'left', arrowleft: 'left',
      d: 'right', arrowright: 'right'
    };
    const servoKeyMap = {
      i: { id: 1, delta:  5, label: 'MG995 Arriba' },
      k: { id: 1, delta: -5, label: 'MG995 Abajo'  },
      j: { id: 2, delta: -5, label: 'Articul. Izq' },
      l: { id: 2, delta:  5, label: 'Articul. Der' },
      q: { id: 3, delta: -5, label: 'Garra -'      },
      e: { id: 3, delta:  5, label: 'Garra +'      },
      u: { id: 3, delta: -5, label: 'Garra -'      },
      o: { id: 3, delta:  5, label: 'Garra +'      },
      r: { id: 5, delta:  5, label: 'Sonda +'      },
      f: { id: 5, delta: -5, label: 'Sonda -'      }
    };

    let heldCarKeys = [];
    let lastServoKeyAt = 0;

    function highlightPad(activeCmd) {
      document.querySelectorAll('button[data-cmd]').forEach(b => {
        b.classList.toggle('pressed', b.dataset.cmd === activeCmd);
      });
    }

    function stepServo(id, delta) {
      const s = servos.find(x => x.id === id);
      if (!s) return;
      const cur = Number(document.getElementById('sl' + id).value);
      const next = Math.max(s.min, Math.min(s.max, cur + delta));
      if (next !== cur) setServo(id, next);
      return next;
    }

    function resetAllKeyboardCar() {
      if (heldCarKeys.length > 0) {
        heldCarKeys = [];
        highlightPad(null);
        sendCar('stop');
      }
    }

    window.addEventListener('keydown', (e) => {
      const k = (e.key || '').toLowerCase();
      const isSpace = (e.code === 'Space' || k === ' ');
      if (!isSpace && !carKeyMap[k] && !servoKeyMap[k] && k !== 'c' && k !== 'x') return;

      e.preventDefault();
      if (document.activeElement && document.activeElement.blur && document.activeElement !== document.body) {
        document.activeElement.blur();
      }

      if (isSpace) {
        if (!e.repeat) {
          heldCarKeys = [];
          highlightPad('stop');
          sendCar('stop');
          kbdBadge.textContent = 'STOP';
          setTimeout(() => highlightPad(null), 180);
        }
        return;
      }

      if (carKeyMap[k]) {
        if (e.repeat) return;
        if (!heldCarKeys.includes(k)) heldCarKeys.push(k);
        const cmd = carKeyMap[k];
        highlightPad(cmd);
        sendCar(cmd);
        kbdBadge.textContent = k.toUpperCase() + ' · ' + (labels[cmd] || cmd);
        return;
      }

      if (servoKeyMap[k]) {
        const now = Date.now();
        if (e.repeat && (now - lastServoKeyAt < 90)) return;
        lastServoKeyAt = now;
        const m = servoKeyMap[k];
        const ang = stepServo(m.id, m.delta);
        kbdBadge.textContent = k.toUpperCase() + ' · ' + m.label + ' (' + ang + '°)';
        return;
      }

      if (k === 'c' && !e.repeat) {
        servos.forEach(s => setServo(s.id, 90));
        kbdBadge.textContent = 'C · Centrar 90°';
        return;
      }

      if (k === 'x' && !e.repeat) {
        const nextMode = currentLaserMode === 'off' ? 'on' : (currentLaserMode === 'on' ? 'blink' : 'off');
        setLaser(nextMode);
        kbdBadge.textContent = 'X · Láser ' + nextMode;
      }
    }, { passive: false });

    window.addEventListener('keyup', (e) => {
      const k = (e.key || '').toLowerCase();
      if (!carKeyMap[k]) return;
      e.preventDefault();
      heldCarKeys = heldCarKeys.filter(x => x !== k);
      if (heldCarKeys.length > 0) {
        const prevKey = heldCarKeys[heldCarKeys.length - 1];
        const cmd = carKeyMap[prevKey];
        highlightPad(cmd);
        sendCar(cmd);
        kbdBadge.textContent = prevKey.toUpperCase() + ' · ' + (labels[cmd] || cmd);
      } else {
        highlightPad(null);
        sendCar('stop');
        kbdBadge.textContent = 'Detenido';
      }
    }, { passive: false });

    window.addEventListener('blur', resetAllKeyboardCar);
    document.addEventListener('visibilitychange', () => {
      if (document.hidden) resetAllKeyboardCar();
    });

    // ---- LECTURA EN VIVO DE HUMEDAD DE SUELO ----
    async function pollMoisture() {
      if (document.hidden || carInFlight || servoInFlight || (Date.now() - lastServoActivity < 1200)) return;
      try {
        const ctrl = new AbortController();
        const timer = setTimeout(() => ctrl.abort(), 1500);
        const res = await fetch('/moisture', { cache: 'no-store', signal: ctrl.signal });
        clearTimeout(timer);
        if (!res.ok) return;
        const data = await res.json();
        document.getElementById('moistPct').textContent = data.pct + '%';
        document.getElementById('moistState').textContent = data.state;
        document.getElementById('moistRaw').textContent = 'ADC: ' + data.raw;
        document.getElementById('moistBar').style.width = data.pct + '%';
      } catch (_) {}
    }
    pollMoisture();
    setInterval(pollMoisture, 1500);
  </script>
</body>
</html>
)rawliteral";

// ================= RUTAS HTTP =================
void handleRoot() {
  server.send_P(200, "text/html", INDEX_HTML);
}

void handleCmd() {
  motorAutoStopAt = 0;
  String d = server.arg("d");
  if      (d == "forward")  moveForward();
  else if (d == "backward") moveBackward();
  else if (d == "left")     turnLeft();
  else if (d == "right")    turnRight();
  else if (d == "test_r")   testRightFwd();
  else if (d == "test_l")   testLeftFwd();
  else                      stopMotors();

  Serial.print("Carrito: ");
  Serial.println(d);
  server.send(200, "text/plain", "OK");
}

void handleServo() {
  if (!server.hasArg("s") || !server.hasArg("ang")) {
    server.send(400, "text/plain", "Faltan parametros");
    return;
  }
  int s = server.arg("s").toInt();
  int ang = server.arg("ang").toInt();
  if (s < 1 || s > NUM_SERVOS) {
    server.send(400, "text/plain", "Servo invalido");
    return;
  }
  setServoTarget(s - 1, ang);
  Serial.print("Servo objetivo ");
  Serial.print(s);
  Serial.print(" (D");
  Serial.print(SERVO_PINS[s - 1]);
  Serial.print(") -> ");
  Serial.print(servoTargets[s - 1]);
  Serial.println(" deg");
  server.send(200, "text/plain", "OK");
}

void handleClaw() {
  if (!server.hasArg("ang")) {
    server.send(400, "text/plain", "Falta parametro ang");
    return;
  }
  int alpha = server.arg("ang").toInt();
  setClawTarget(alpha);
  Serial.print("Garra objetivo -> Izq (D25): ");
  Serial.print(servoTargets[2]);
  Serial.print(" deg | Der (D26): ");
  Serial.print(servoTargets[3]);
  Serial.println(" deg");
  server.send(200, "text/plain", "OK");
}

void setLaserMode(int mode) {
  laserMode = mode;
  if (mode == 0) {
    laserPinState = false;
    digitalWrite(PIN_LASER, LOW);
  } else if (mode == 1) {
    laserPinState = true;
    digitalWrite(PIN_LASER, HIGH);
  } else if (mode == 2) {
    lastLaserToggle = millis();
    laserPinState = true;
    digitalWrite(PIN_LASER, HIGH);
  }
}

void updateLaser() {
  if (laserMode == 2 && millis() - lastLaserToggle >= 250) {
    lastLaserToggle = millis();
    laserPinState = !laserPinState;
    digitalWrite(PIN_LASER, laserPinState ? HIGH : LOW);
  }
}

void handleLaser() {
  String m = server.arg("m");
  if      (m == "on")    setLaserMode(1);
  else if (m == "blink") setLaserMode(2);
  else                   setLaserMode(0);
  Serial.print("Laser: ");
  Serial.println(m);
  server.send(200, "text/plain", "OK");
}

void handleMoisture() {
  int raw = readMoistureRaw();
  int pct = moistureRawToPct(raw);
  const char* state = (pct < 30) ? "Seco" : (pct < 70 ? "Humedo" : "Muy humedo");
  String json = "{\"raw\":" + String(raw) + ",\"pct\":" + String(pct) + ",\"state\":\"" + state + "\"}";
  server.send(200, "application/json", json);
}

void handleSerialTest() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'r') {
      testRightFwd();
      motorAutoStopAt = millis() + 1000;
      Serial.println("[TEST] Lado DERECHO adelante (1.0 s)...");
    } else if (c == 'R') {
      testRightBwd();
      motorAutoStopAt = millis() + 1000;
      Serial.println("[TEST] Lado DERECHO atras (1.0 s)...");
    } else if (c == 'l') {
      testLeftFwd();
      motorAutoStopAt = millis() + 1000;
      Serial.println("[TEST] Lado IZQUIERDO adelante (1.0 s)...");
    } else if (c == 'L') {
      testLeftBwd();
      motorAutoStopAt = millis() + 1000;
      Serial.println("[TEST] Lado IZQUIERDO atras (1.0 s)...");
    } else if (c == 's' || c == 'x') {
      stopMotors();
      motorAutoStopAt = 0;
      Serial.println("[TEST] STOP");
    } else if (c == '1') {
      Serial.println("[TEST] Servo 1 MG995 (D23) rampa suave -> 120 deg");
      setServoTarget(0, (servoTargets[0] == 90) ? 120 : 90);
    } else if (c == '2') {
      Serial.println("[TEST] Servo 2 SG90 (D22) rampa suave -> 120/90 deg");
      setServoTarget(1, (servoTargets[1] == 90) ? 120 : 90);
    } else if (c == 'm') {
      int raw = readMoistureRaw();
      int pct = moistureRawToPct(raw);
      Serial.print("[HUMEDAD] ADC=");
      Serial.print(raw);
      Serial.print(" -> ");
      Serial.print(pct);
      Serial.println("%");
    }
  }
  if (motorAutoStopAt != 0 && millis() >= motorAutoStopAt) {
    stopMotors();
    motorAutoStopAt = 0;
    Serial.println("[TEST] Auto-STOP completado");
  }
}

void setup() {
  Serial.begin(115200);

  // 1. Motores apagados desde el inicio
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  stopMotors();

  // 2. Configurar lectura del sensor de humedad de suelo (D34, 12 bits) y Láser (D33)
  analogReadResolution(12);
  pinMode(PIN_MOISTURE, INPUT);
  pinMode(PIN_LASER, OUTPUT);
  setLaserMode(0); // Apagado al iniciar por seguridad

  // 3. Configurar PWM de los servos activos
  for (int i = 0; i < NUM_SERVOS; i++) {
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
    ledcAttach(SERVO_PINS[i], SERVO_FREQ, SERVO_RES);
#else
    ledcSetup(SERVO_CH[i], SERVO_FREQ, SERVO_RES);
    ledcAttachPin(SERVO_PINS[i], SERVO_CH[i]);
#endif
    servoTargets[i] = SERVO_INIT[i];
    writeServoHardware(i, SERVO_INIT[i]);
    delay(180);
  }

  // 3. Iniciar Access Point Wi-Fi
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);

  Serial.println("\n=== ESP32 Carrito + 5 Servos con Rampa Suave ===");
  Serial.print("Wi-Fi: ");
  Serial.println(AP_SSID);
  Serial.print("Clave: ");
  Serial.println(AP_PASS);
  Serial.print("URL:   http://");
  Serial.println(WiFi.softAPIP());

  server.on("/", HTTP_GET, handleRoot);
  server.on("/cmd", HTTP_GET, handleCmd);
  server.on("/servo", HTTP_GET, handleServo);
  server.on("/claw", HTTP_GET, handleClaw);
  server.on("/moisture", HTTP_GET, handleMoisture);
  server.on("/laser", HTTP_GET, handleLaser);
  server.begin();
}

void loop() {
  server.handleClient();
  handleSerialTest();
  updateLaser();
  updateServosSmooth();
}
