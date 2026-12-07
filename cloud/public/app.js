(() => {
  const SERVO_META = [
    { name: "S1 · Elevación MG995 (D23)", min: 80, max: 150 },
    { name: "S2 · Giro Lateral (D22)", min: 0, max: 180 },
    { name: "S3 · Garra Izq. (D25)", min: 45, max: 85 },
    { name: "S4 · Garra Der. Espejo (D26)", min: 95, max: 135 },
    { name: "S5 · Brazo Sonda (D13)", min: 0, max: 105 },
  ];

  const MOTION_LABELS = {
    stop: "DETENIDO",
    forward: "ADELANTE",
    backward: "ATRÁS",
    left: "GIRO IZQ.",
    right: "GIRO DER.",
  };

  let appState = {
    roverOnline: false,
    pose: { x_cm: 0, y_cm: 0, theta_deg: 90, distance_cm: 0 },
    motion: "stop",
    laserMode: "off",
    servos: [90, 90, 85, 95, 90],
    moisture: { raw: 4095, pct: 0 },
  };

  let trail = [{ x_cm: 0, y_cm: 0 }];
  let persistedCount = 0;
  let laserBlinkTick = false;

  const canvas = document.getElementById("mapCanvas");
  const ctx = canvas.getContext("2d");

  const servoBarsEl = document.getElementById("servoBars");
  SERVO_META.forEach((m, idx) => {
    const row = document.createElement("div");
    row.className = "servo-row";
    row.innerHTML = `
      <div class="servo-row-top">
        <span>${m.name}</span>
        <strong id="sVal${idx}">90°</strong>
      </div>
      <div class="servo-bar-track">
        <div class="servo-bar-fill" id="sBar${idx}" style="width:50%"></div>
      </div>
    `;
    servoBarsEl.appendChild(row);
  });

  function classifyMoisture(pct) {
    if (pct < 35) return "Seco";
    if (pct < 75) return "Óptimo";
    return "Húmedo";
  }

  function resizeCanvas() {
    const rect = canvas.parentElement.getBoundingClientRect();
    const dpr = window.devicePixelRatio || 1;
    canvas.width = Math.max(280, Math.floor(rect.width * dpr));
    canvas.height = Math.max(220, Math.floor(rect.height * dpr));
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    drawMap();
  }

  new ResizeObserver(resizeCanvas).observe(canvas.parentElement);

  function drawMap() {
    const w = canvas.clientWidth;
    const h = canvas.clientHeight;
    ctx.clearRect(0, 0, w, h);

    let minX = -60, maxX = 60, minY = -40, maxY = 80;
    const pts = [...trail, appState.pose];
    for (const p of pts) {
      if (typeof p.x_cm === "number") {
        minX = Math.min(minX, p.x_cm - 35);
        maxX = Math.max(maxX, p.x_cm + 35);
      }
      if (typeof p.y_cm === "number") {
        minY = Math.min(minY, p.y_cm - 35);
        maxY = Math.max(maxY, p.y_cm + 35);
      }
    }

    const spanX = Math.max(100, maxX - minX);
    const spanY = Math.max(80, maxY - minY);
    const scale = Math.min((w - 40) / spanX, (h - 40) / spanY);
    const cx = w / 2 - ((minX + maxX) / 2) * scale;
    const cy = h / 2 + ((minY + maxY) / 2) * scale;
    const toScreen = (x, y) => [cx + x * scale, cy - y * scale];

    // Cuadrícula de referencia cada 20 cm
    const stepCm = 20;
    ctx.strokeStyle = "#e8efe6";
    ctx.lineWidth = 1;
    for (let gx = Math.floor(minX / stepCm) * stepCm; gx <= Math.ceil(maxX / stepCm) * stepCm; gx += stepCm) {
      const [sx] = toScreen(gx, 0);
      ctx.beginPath();
      ctx.moveTo(sx, 0);
      ctx.lineTo(sx, h);
      ctx.stroke();
    }
    for (let gy = Math.floor(minY / stepCm) * stepCm; gy <= Math.ceil(maxY / stepCm) * stepCm; gy += stepCm) {
      const [, sy] = toScreen(0, gy);
      ctx.beginPath();
      ctx.moveTo(0, sy);
      ctx.lineTo(w, sy);
      ctx.stroke();
    }

    // Cruz de origen (0, 0)
    const [ox, oy] = toScreen(0, 0);
    ctx.strokeStyle = "#9bb097";
    ctx.lineWidth = 1.4;
    ctx.beginPath();
    ctx.moveTo(ox - 10, oy);
    ctx.lineTo(ox + 10, oy);
    ctx.moveTo(ox, oy - 10);
    ctx.lineTo(ox, oy + 10);
    ctx.stroke();

    // Trazo del recorrido único
    if (trail.length > 1) {
      ctx.strokeStyle = "#1f6f43";
      ctx.lineWidth = 2.6;
      ctx.lineJoin = "round";
      ctx.beginPath();
      trail.forEach((pt, idx) => {
        const [px, py] = toScreen(pt.x_cm, pt.y_cm);
        if (idx === 0) ctx.moveTo(px, py);
        else ctx.lineTo(px, py);
      });
      ctx.stroke();
    }

    // Chasis del Rover + haz láser frontal
    const [rx, ry] = toScreen(appState.pose.x_cm, appState.pose.y_cm);
    const rad = (-appState.pose.theta_deg * Math.PI) / 180;

    ctx.save();
    ctx.translate(rx, ry);
    ctx.rotate(rad);

    const showLaser =
      appState.laserMode === "on" ||
      (appState.laserMode === "blink" && laserBlinkTick);
    if (showLaser) {
      ctx.strokeStyle = "#dc2626";
      ctx.lineWidth = 2;
      ctx.setLineDash([5, 4]);
      ctx.beginPath();
      ctx.moveTo(14, 0);
      ctx.lineTo(90, 0);
      ctx.stroke();
      ctx.setLineDash([]);
    }

    ctx.fillStyle = "#1f6f43";
    ctx.strokeStyle = "#14452b";
    ctx.lineWidth = 1.6;
    ctx.beginPath();
    ctx.roundRect(-13, -9, 26, 18, 3);
    ctx.fill();
    ctx.stroke();

    ctx.fillStyle = "#ffffff";
    ctx.beginPath();
    ctx.moveTo(11, 0);
    ctx.lineTo(3, -4.5);
    ctx.lineTo(3, 4.5);
    ctx.closePath();
    ctx.fill();
    ctx.restore();

    ctx.fillStyle = "#5a6b5f";
    ctx.font = "11px monospace";
    ctx.fillText("Origen (0,0) · Escala: 20 cm / div", 10, h - 10);
  }

  function updateUI() {
    const pct = appState.moisture.pct;
    document.getElementById("kpiMoist").textContent = `${pct}%`;
    document.getElementById("kpiAdc").textContent = `${classifyMoisture(pct)} · ADC GPIO36: ${appState.moisture.raw}`;
    document.getElementById("kpiPose").textContent = `(${appState.pose.x_cm}, ${appState.pose.y_cm}) cm`;
    document.getElementById("kpiHeading").textContent = `Orientación: ${appState.pose.theta_deg}°`;
    document.getElementById("kpiDist").textContent = `${appState.pose.distance_cm} cm`;
    const mKey = appState.motion || "stop";
    document.getElementById("kpiMotion").textContent = `Estado: ${MOTION_LABELS[mKey] || mKey.toUpperCase()}`;
    document.getElementById("kpiLaser").textContent = (appState.laserMode || "off").toUpperCase();
    document.getElementById("trailCountLabel").textContent = `Puntos en D1: ${persistedCount}`;

    appState.servos.forEach((ang, idx) => {
      const meta = SERVO_META[idx];
      const barPct = Math.max(0, Math.min(100, ((ang - meta.min) / (meta.max - meta.min)) * 100));
      document.getElementById(`sVal${idx}`).textContent = `${ang}°`;
      document.getElementById(`sBar${idx}`).style.width = `${barPct}%`;
    });

    const armPitch = -5 - ((appState.servos[0] - 80) / 70) * 58;
    document.getElementById("svgArmGroup").setAttribute("transform", `translate(198, 136) rotate(${armPitch.toFixed(1)})`);

    const panDeg = ((appState.servos[1] - 90) / 90) * 80;
    document.getElementById("svgPanNeedle").setAttribute("transform", `rotate(${panDeg.toFixed(1)})`);

    const spread = Math.max(3, ((85 - appState.servos[2]) / 40) * 17 + 3);
    document.getElementById("svgJawTop").setAttribute("y2", String(-spread));
    document.getElementById("svgJawBot").setAttribute("y2", String(spread));

    const probeRot = -45 + ((105 - appState.servos[4]) / 105) * 52;
    document.getElementById("svgProbeGroup").setAttribute("transform", `translate(95, 144) rotate(${probeRot.toFixed(1)})`);

    const showLaser =
      appState.laserMode === "on" ||
      (appState.laserMode === "blink" && laserBlinkTick);
    document.getElementById("svgLaserBeam").setAttribute("opacity", showLaser ? "1" : "0");

    drawMap();
  }

  async function loadInitialSnapshot() {
    try {
      const res = await fetch("/api/state");
      const data = await res.json();
      if (data.state) appState = data.state;
      const dbTrail = data.trail || [];
      persistedCount = dbTrail.length;
      trail = dbTrail.length > 0 ? [{ x_cm: 0, y_cm: 0 }, ...dbTrail] : [{ x_cm: 0, y_cm: 0 }];
      if (typeof data.viewers === "number") {
        document.getElementById("viewersCount").textContent = String(data.viewers);
      }
      updateUI();
    } catch {
      drawMap();
    }
  }

  function connectWebSocket() {
    const proto = location.protocol === "https:" ? "wss:" : "ws:";
    const ws = new WebSocket(`${proto}//${location.host}/ws`);
    const pill = document.getElementById("connPill");
    const txt = document.getElementById("connText");

    ws.onopen = () => {
      pill.className = "status-tag online";
      txt.textContent = "En línea";
    };

    ws.onmessage = (ev) => {
      const msg = JSON.parse(ev.data);
      if (typeof msg.viewers === "number") {
        document.getElementById("viewersCount").textContent = String(msg.viewers);
      }
      if (msg.type === "WELCOME") {
        appState = msg.state;
        updateUI();
      } else if (msg.type === "TRAIL_CLEARED") {
        appState = msg.state;
        trail = [{ x_cm: 0, y_cm: 0 }];
        persistedCount = 0;
        updateUI();
      } else if (msg.type === "TELEMETRY") {
        appState = msg.state;
        const last = trail[trail.length - 1];
        if (!last || Math.hypot(appState.pose.x_cm - last.x_cm, appState.pose.y_cm - last.y_cm) >= 2.0) {
          trail.push({ x_cm: appState.pose.x_cm, y_cm: appState.pose.y_cm });
          persistedCount += 1;
        }
        updateUI();
      }
    };

    ws.onclose = () => {
      pill.className = "status-tag offline";
      txt.textContent = "Reconectando...";
      setTimeout(connectWebSocket, 2000);
    };
  }

  setInterval(() => {
    laserBlinkTick = !laserBlinkTick;
    if (appState.laserMode === "blink") updateUI();
  }, 260);

  document.getElementById("btnReset").addEventListener("click", async () => {
    const btn = document.getElementById("btnReset");
    btn.disabled = true;
    btn.textContent = "Limpiando...";
    try {
      await fetch("/api/reset", { method: "POST" });
    } finally {
      btn.disabled = false;
      btn.textContent = "Limpiar recorrido";
    }
  });

  document.getElementById("btnQr").addEventListener("click", () => {
    const url = window.location.origin;
    document.getElementById("qrUrlText").textContent = url;
    document.getElementById("qrImg").src =
      `https://api.qrserver.com/v1/create-qr-code/?size=210x210&data=${encodeURIComponent(url)}`;
    document.getElementById("qrModal").classList.add("open");
  });
  document.getElementById("btnCloseQr").addEventListener("click", () => {
    document.getElementById("qrModal").classList.remove("open");
  });

  loadInitialSnapshot();
  connectWebSocket();
})();
