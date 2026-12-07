#pragma once
#include <Arduino.h>

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
  <title>AgroRover - Mando Local</title>
  <style>
    * { box-sizing: border-box; -webkit-tap-highlight-color: transparent; }
    body {
      margin: 0; padding: 14px 12px 28px; background: #f4f7f3; color: #1c2822;
      font-family: system-ui, -apple-system, sans-serif; user-select: none;
      display: flex; flex-direction: column; align-items: center; gap: 12px;
    }
    .wrap { width: 100%; max-width: 460px; display: flex; flex-direction: column; gap: 12px; }
    header {
      background: #ffffff; border: 1px solid #d5e2d7; border-radius: 10px;
      padding: 11px 13px; display: flex; justify-content: space-between; align-items: center; gap: 8px; flex-wrap: wrap;
    }
    h1 { margin: 0; font-size: 1.05rem; color: #1f6f43; font-weight: 700; }
    .badges { display: flex; gap: 6px; align-items: center; }
    .pill {
      padding: 4px 10px; border-radius: 6px; background: #eef5f0;
      border: 1px solid #c6dccb; color: #1f6f43; font-size: 0.75rem; font-weight: 700;
    }
    .card { background: #ffffff; border: 1px solid #d5e2d7; border-radius: 10px; padding: 13px; }
    .section-title {
      margin: 0 0 10px 0; font-size: 0.78rem; color: #546b5d; text-transform: uppercase;
      font-weight: 700; letter-spacing: 0.4px; display: flex; justify-content: space-between; align-items: center;
    }
    .macro-row { display: grid; grid-template-columns: 1fr 1fr; gap: 8px; margin-top: 10px; }
    .macro-btn {
      border: 1px solid #1f6f43; background: #1f6f43; color: #ffffff; border-radius: 8px;
      padding: 10px 8px; font-size: 0.81rem; font-weight: 700; cursor: pointer;
    }
    .macro-btn.secondary { background: #eef5f0; color: #1f6f43; }
    .pad {
      display: grid; grid-template-columns: repeat(3, 84px); grid-template-rows: repeat(3, 70px);
      gap: 9px; justify-content: center;
    }
    .pad button {
      border: 1px solid #195936; border-radius: 10px; font-size: 1.45rem; font-weight: 700; color: #ffffff;
      background: #1f6f43; box-shadow: 0 3px 0 #14492c; touch-action: none; cursor: pointer;
    }
    .pad button:active, .pad button.pressed { transform: translateY(2px); box-shadow: 0 1px 0 #14492c; background: #278852; }
    .pad button.stop { background: #b91c1c; border-color: #991b1b; box-shadow: 0 3px 0 #7f1d1d; font-size: 0.95rem; }
    .servo-list { display: flex; flex-direction: column; gap: 10px; }
    .servo-item { background: #f8fbf8; border: 1px solid #dce7de; border-radius: 8px; padding: 9px 11px; }
    .servo-head { display: flex; justify-content: space-between; align-items: center; margin-bottom: 6px; gap: 8px; }
    .servo-name { font-weight: 700; font-size: 0.88rem; color: #1c2822; }
    .servo-pin { font-size: 0.69rem; color: #466050; background: #e9f2eb; border: 1px solid #c6dccb; padding: 2px 7px; border-radius: 4px; }
    .servo-val { font-weight: 800; font-size: 0.98rem; color: #1f6f43; min-width: 42px; text-align: right; }
    input[type=range] { -webkit-appearance: none; width: 100%; height: 9px; border-radius: 5px; background: #d6e4d9; outline: none; margin: 4px 0 8px; }
    input[type=range]::-webkit-slider-thumb { -webkit-appearance: none; width: 22px; height: 22px; border-radius: 50%; background: #1f6f43; cursor: pointer; }
    .presets { display: grid; grid-template-columns: repeat(5, 1fr); gap: 5px; }
    .presets button { background: #ffffff; color: #1c2822; border: 1px solid #c6dccb; border-radius: 6px; padding: 6px 0; font-size: 0.77rem; font-weight: 600; cursor: pointer; }
    .moist-row { display: flex; align-items: baseline; justify-content: space-between; margin-bottom: 8px; }
    .moist-pct { font-size: 1.75rem; font-weight: 800; color: #1f6f43; }
    .moist-meta { text-align: right; font-size: 0.78rem; color: #546b5d; }
    .moist-bar-bg { width: 100%; height: 9px; background: #e3ece5; border-radius: 999px; overflow: hidden; }
    .moist-bar { height: 100%; width: 0%; background: #1f6f43; transition: width 0.3s ease; }
    .laser-row { display: grid; grid-template-columns: repeat(3, 1fr); gap: 8px; }
    .laser-btn { background: #f8fbf8; color: #1c2822; border: 1px solid #c6dccb; border-radius: 8px; padding: 9px 6px; font-size: 0.82rem; font-weight: 700; cursor: pointer; }
    .laser-btn.active-off   { background: #e6efe8; border-color: #1f6f43; color: #1f6f43; }
    .laser-btn.active-on    { background: #b91c1c; border-color: #991b1b; color: #ffffff; }
    .laser-btn.active-blink { background: #b45309; border-color: #92400e; color: #ffffff; }
    .kbd-grid { display: grid; grid-template-columns: 1fr 1fr; gap: 6px 10px; font-size: 0.76rem; color: #2f4236; }
    .kbd-key { display: inline-block; background: #eef5f0; border: 1px solid #c6dccb; border-radius: 4px; padding: 1px 6px; font-family: monospace; font-weight: 700; color: #1f6f43; }
    #kbdBadge { color: #1f6f43; font-weight: 700; text-transform: none; }
  </style>
</head>
<body>
  <div class="wrap">
    <header>
      <h1>AgroRover &middot; Control Local</h1>
      <div class="badges">
        <div class="pill" id="cloudBadge">Cloud: --</div>
        <div class="pill" id="status">Detenido</div>
      </div>
    </header>

    <section class="card">
      <div class="section-title"><span>Humedad de Suelo y Misiones</span><span id="poseLabel">(0, 0) cm</span></div>
      <div class="moist-row">
        <span class="moist-pct" id="moistPct">--%</span>
        <div class="moist-meta">
          <div id="moistState" style="font-weight:700;color:#1c2822;">Leyendo...</div>
          <div id="moistRaw">ADC: --</div>
        </div>
      </div>
      <div class="moist-bar-bg"><div class="moist-bar" id="moistBar"></div></div>
      <div class="macro-row">
        <button class="macro-btn" onclick="triggerMacro('sample')">Muestrear Suelo (M)</button>
        <button class="macro-btn secondary" onclick="triggerMacro('harvest')">Registrar Cosecha (H)</button>
      </div>
    </section>

    <section class="card">
      <div class="section-title"><span>Laser Frontal (KY-008)</span><span>Pin D33</span></div>
      <div class="laser-row">
        <button id="l_off"   class="laser-btn active-off" onclick="setLaser('off')">Apagado</button>
        <button id="l_on"    class="laser-btn"            onclick="setLaser('on')">Alinear</button>
        <button id="l_blink" class="laser-btn"            onclick="setLaser('blink')">Baliza</button>
      </div>
    </section>

    <section class="card">
      <div class="section-title"><span>Traccion Diferencial</span><span>4WD</span></div>
      <div class="pad">
        <div></div><button data-cmd="forward">&#9650;</button><div></div>
        <button data-cmd="left">&#9664;</button><button data-cmd="stop" class="stop">STOP</button><button data-cmd="right">&#9654;</button>
        <div></div><button data-cmd="backward">&#9660;</button><div></div>
      </div>
    </section>

    <section class="card">
      <div class="section-title"><span>Servomotores</span><span>5 canales</span></div>
      <div class="servo-list" id="servoList"></div>
    </section>

    <section class="card">
      <div class="section-title"><span>Teclado Bluetooth</span><span id="kbdBadge">Listo</span></div>
      <div class="kbd-grid">
        <div><span class="kbd-key">WASD</span> / <span class="kbd-key">Flechas</span> Carrito</div>
        <div><span class="kbd-key">Espacio</span> STOP</div>
        <div><span class="kbd-key">I</span> / <span class="kbd-key">K</span> MG995 Arriba/Abajo</div>
        <div><span class="kbd-key">J</span> / <span class="kbd-key">L</span> Articul. Izq/Der</div>
        <div><span class="kbd-key">Q</span> / <span class="kbd-key">E</span> Garra Abrir/Cerrar</div>
        <div><span class="kbd-key">R</span> / <span class="kbd-key">F</span> Sonda Subir/Bajar</div>
        <div><span class="kbd-key">M</span> Macro Muestra Suelo</div>
        <div><span class="kbd-key">H</span> Registrar Cosecha</div>
        <div><span class="kbd-key">C</span> Centrar 90&deg;</div>
        <div><span class="kbd-key">X</span> Alternar Laser</div>
      </div>
    </section>
  </div>

  <script>
    const statusEl = document.getElementById('status');
    const labels = { forward: 'Adelante', backward: 'Atras', left: 'Izquierda', right: 'Derecha', stop: 'Detenido' };

    async function fetchFast(url) {
      const ctrl = new AbortController();
      const timer = setTimeout(() => ctrl.abort(), 1500);
      try { await fetch(url, { cache: 'no-store', signal: ctrl.signal }); }
      finally { clearTimeout(timer); }
    }

    function triggerMacro(action) {
      fetchFast('/macro?a=' + action).catch(() => {});
    }

    let carInFlight = false;
    let carQueued = null;
    async function flushCar() {
      if (carInFlight || !carQueued) return;
      const cmd = carQueued; carQueued = null; carInFlight = true;
      statusEl.textContent = labels[cmd] || cmd;
      try { await fetchFast('/cmd?d=' + cmd); }
      catch (_) { statusEl.textContent = 'Sin conexion'; }
      finally { carInFlight = false; if (carQueued) flushCar(); }
    }
    function sendCar(cmd) { carQueued = cmd; flushCar(); }

    document.querySelectorAll('button[data-cmd]').forEach(btn => {
      const cmd = btn.dataset.cmd;
      btn.addEventListener('pointerdown', (e) => {
        e.preventDefault(); btn.classList.add('pressed');
        try { btn.setPointerCapture(e.pointerId); } catch (_) {}
        sendCar(cmd);
      });
      const rel = (e) => { e.preventDefault(); btn.classList.remove('pressed'); if (cmd !== 'stop') sendCar('stop'); };
      btn.addEventListener('pointerup', rel);
      btn.addEventListener('pointercancel', rel);
    });

    const servos = [
      { id: 1, claw: false, name: 'Servo 1 - MG995 (Arriba/Abajo)', pin: 'D23', min: 80, max: 150, init: 90, presets: [80, 95, 115, 135, 150] },
      { id: 2, claw: false, name: 'Servo 2 - Articulacion (Izq/Der)', pin: 'D22', min: 0, max: 180, init: 90, presets: [0, 45, 90, 135, 180] },
      { id: 3, claw: true,  name: 'Garra - Izq + Der (Espejo)', pin: 'D25+D26', min: 0, max: 90, init: 90, presets: [0, 25, 45, 70, 90] },
      { id: 5, claw: false, name: 'Sonda Humedad (Subir/Bajar)', pin: 'D13', min: 0, max: 105, init: 90, presets: [0, 25, 55, 85, 105] }
    ];

    let servoInFlight = false;
    let lastServoActivity = 0;
    const servoQueue = new Map();
    const listEl = document.getElementById('servoList');

    async function flushServoQueue() {
      if (servoInFlight || servoQueue.size === 0) return;
      const [key, item] = servoQueue.entries().next().value;
      servoQueue.delete(key); servoInFlight = true;
      try {
        const url = item.s.claw ? ('/claw?ang=' + item.ang) : ('/servo?s=' + item.s.id + '&ang=' + item.ang);
        await fetchFast(url);
      } catch (_) {}
      finally { servoInFlight = false; if (servoQueue.size > 0) flushServoQueue(); }
    }

    servos.forEach(s => {
      const div = document.createElement('div');
      div.className = 'servo-item';
      const presetBtns = s.presets.map(p => `<button onclick="setServo(${s.id}, ${p})">${p}&deg;</button>`).join('');
      const subText = s.claw ? `<div id="sub${s.id}" style="font-size:0.73rem;color:#546b5d;margin:-3px 0 5px;">Izq (D25): 90&deg; | Der (D26): 90&deg;</div>` : '';
      div.innerHTML = `
        <div class="servo-head">
          <div><span class="servo-name">${s.name}</span> <span class="servo-pin">${s.pin}</span></div>
          <span class="servo-val" id="val${s.id}">${s.init}&deg;</span>
        </div>
        ${subText}
        <input type="range" id="sl${s.id}" min="${s.min}" max="${s.max}" value="${s.init}">
        <div class="presets">${presetBtns}</div>
      `;
      listEl.appendChild(div);
      const sl = div.querySelector('input');
      sl.addEventListener('input', () => { updateServoUI(s, sl.value); sendServo(s, sl.value); });
      sl.addEventListener('change', () => { updateServoUI(s, sl.value); sendServo(s, sl.value); });
    });

    function updateServoUI(s, ang) {
      const a = Number(ang);
      document.getElementById('val' + s.id).textContent = a + '\u00B0';
      if (s.claw) document.getElementById('sub' + s.id).textContent = `Izq (D25): ${a}\u00B0 | Der (D26): ${180 - a}\u00B0`;
    }
    function setServo(id, ang) {
      const s = servos.find(x => x.id === id); if (!s) return;
      document.getElementById('sl' + id).value = ang; updateServoUI(s, ang); sendServo(s, ang);
    }
    function sendServo(s, ang) { lastServoActivity = Date.now(); servoQueue.set(s.id, { s, ang }); flushServoQueue(); }

    let currentLaserMode = 'off';
    function setLaser(mode) {
      currentLaserMode = mode;
      document.getElementById('l_off').className   = 'laser-btn' + (mode === 'off'   ? ' active-off'   : '');
      document.getElementById('l_on').className    = 'laser-btn' + (mode === 'on'    ? ' active-on'    : '');
      document.getElementById('l_blink').className = 'laser-btn' + (mode === 'blink' ? ' active-blink' : '');
      fetchFast('/laser?m=' + mode).catch(() => {});
    }

    const kbdBadge = document.getElementById('kbdBadge');
    const carKeyMap = { w: 'forward', arrowup: 'forward', s: 'backward', arrowdown: 'backward', a: 'left', arrowleft: 'left', d: 'right', arrowright: 'right' };
    const servoKeyMap = {
      i: { id: 1, delta:  5, label: 'MG995 Arriba' }, k: { id: 1, delta: -5, label: 'MG995 Abajo' },
      j: { id: 2, delta: -5, label: 'Articul. Izq' }, l: { id: 2, delta:  5, label: 'Articul. Der' },
      q: { id: 3, delta: -5, label: 'Garra -'      }, e: { id: 3, delta:  5, label: 'Garra +'      },
      u: { id: 3, delta: -5, label: 'Garra -'      }, o: { id: 3, delta:  5, label: 'Garra +'      },
      r: { id: 5, delta:  5, label: 'Sonda +'      }, f: { id: 5, delta: -5, label: 'Sonda -'      }
    };
    let heldCarKeys = [];
    let lastServoKeyAt = 0;

    function highlightPad(activeCmd) {
      document.querySelectorAll('button[data-cmd]').forEach(b => b.classList.toggle('pressed', b.dataset.cmd === activeCmd));
    }
    function stepServo(id, delta) {
      const s = servos.find(x => x.id === id); if (!s) return 90;
      const cur = Number(document.getElementById('sl' + id).value);
      const next = Math.max(s.min, Math.min(s.max, cur + delta));
      if (next !== cur) setServo(id, next);
      return next;
    }
    function resetAllKeyboardCar() {
      if (heldCarKeys.length > 0) { heldCarKeys = []; highlightPad(null); sendCar('stop'); }
    }

    window.addEventListener('keydown', (e) => {
      const k = (e.key || '').toLowerCase();
      const isSpace = (e.code === 'Space' || k === ' ');
      if (!isSpace && !carKeyMap[k] && !servoKeyMap[k] && !['c','x','m','h'].includes(k)) return;
      e.preventDefault();
      if (document.activeElement && document.activeElement.blur && document.activeElement !== document.body) document.activeElement.blur();

      if (isSpace) {
        if (!e.repeat) { heldCarKeys = []; highlightPad('stop'); sendCar('stop'); kbdBadge.textContent = 'STOP'; setTimeout(() => highlightPad(null), 180); }
        return;
      }
      if (carKeyMap[k]) {
        if (e.repeat) return;
        if (!heldCarKeys.includes(k)) heldCarKeys.push(k);
        const cmd = carKeyMap[k]; highlightPad(cmd); sendCar(cmd);
        kbdBadge.textContent = k.toUpperCase() + ' - ' + (labels[cmd] || cmd);
        return;
      }
      if (servoKeyMap[k]) {
        const now = Date.now(); if (e.repeat && (now - lastServoKeyAt < 90)) return;
        lastServoKeyAt = now; const m = servoKeyMap[k]; const ang = stepServo(m.id, m.delta);
        kbdBadge.textContent = k.toUpperCase() + ' - ' + m.label + ' (' + ang + '\u00B0)';
        return;
      }
      if (k === 'm' && !e.repeat) { triggerMacro('sample'); kbdBadge.textContent = 'M - Macro Muestra'; return; }
      if (k === 'h' && !e.repeat) { triggerMacro('harvest'); kbdBadge.textContent = 'H - Cosecha +1'; return; }
      if (k === 'c' && !e.repeat) { servos.forEach(s => setServo(s.id, 90)); kbdBadge.textContent = 'C - Centrar 90\u00B0'; return; }
      if (k === 'x' && !e.repeat) {
        const nextMode = currentLaserMode === 'off' ? 'on' : (currentLaserMode === 'on' ? 'blink' : 'off');
        setLaser(nextMode); kbdBadge.textContent = 'X - Laser ' + nextMode;
      }
    }, { passive: false });

    window.addEventListener('keyup', (e) => {
      const k = (e.key || '').toLowerCase();
      if (!carKeyMap[k]) return;
      e.preventDefault();
      heldCarKeys = heldCarKeys.filter(x => x !== k);
      if (heldCarKeys.length > 0) {
        const prevKey = heldCarKeys[heldCarKeys.length - 1];
        const cmd = carKeyMap[prevKey]; highlightPad(cmd); sendCar(cmd);
        kbdBadge.textContent = prevKey.toUpperCase() + ' - ' + (labels[cmd] || cmd);
      } else {
        highlightPad(null); sendCar('stop'); kbdBadge.textContent = 'Detenido';
      }
    }, { passive: false });

    window.addEventListener('blur', resetAllKeyboardCar);
    document.addEventListener('visibilitychange', () => { if (document.hidden) resetAllKeyboardCar(); });

    async function pollMoisture() {
      if (document.hidden || carInFlight || servoInFlight || (Date.now() - lastServoActivity < 1200)) return;
      try {
        const res = await fetch('/moisture', { cache: 'no-store' });
        if (!res.ok) return;
        const data = await res.json();
        document.getElementById('moistPct').textContent = data.pct + '%';
        document.getElementById('moistState').textContent = data.state;
        document.getElementById('moistRaw').textContent = 'ADC: ' + data.raw;
        document.getElementById('moistBar').style.width = data.pct + '%';
        document.getElementById('poseLabel').textContent = `(${data.x}, ${data.y}) cm`;
        document.getElementById('cloudBadge').textContent = data.cloud ? 'Cloud: OK' : 'Cloud: Local';
      } catch (_) {}
    }
    pollMoisture();
    setInterval(pollMoisture, 1500);
  </script>
</body>
</html>
)rawliteral";
