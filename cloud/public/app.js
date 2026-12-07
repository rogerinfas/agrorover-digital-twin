(() => {
  const SERVO_META = [
    { name: "S1 · MG995 Elevación (D23)", min: 75, max: 180 },
    { name: "S2 · Articulación Lat. (D22)", min: 0, max: 180 },
    { name: "S3 · Garra Izq. (D25)", min: 60, max: 150 },
    { name: "S4 · Garra Der. Espejo (D26)", min: 30, max: 120 },
    { name: "S5 · Sonda Humedad (D13)", min: 0, max: 135 },
  ];

  let appState = {
    missionId: "",
    missionName: "Misión Activa",
    cropProfile: "cebolla",
    cropStage: "cosecha",
    roverOnline: false,
    pose: { x_cm: 0, y_cm: 0, theta_deg: 90, distance_cm: 0 },
    motion: "stop",
    laserMode: "off",
    servos: [90, 90, 90, 90, 90],
    moisture: { raw: 4095, pct: 0 },
    samplesCount: 0,
    harvestsCount: 0,
  };

  let trail = [{ x_cm: 0, y_cm: 0 }];
  let samples = [];
  let harvests = [];
  let laserBlinkTick = false;
  let replayTimer = null;
  let demoRunning = false;

  const canvas = document.getElementById("mapCanvas");
  const ctx = canvas.getContext("2d");

  // Build Servo Progress Bars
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

  function resizeCanvas() {
    const rect = canvas.parentElement.getBoundingClientRect();
    const dpr = window.devicePixelRatio || 1;
    canvas.width = Math.max(300, Math.floor(rect.width * dpr));
    canvas.height = Math.max(220, Math.floor(rect.height * dpr));
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    drawMap();
  }

  new ResizeObserver(resizeCanvas).observe(canvas.parentElement);

  function sampleColor(status) {
    if (status === "OPTIMO" || status === "APTO_COSECHA") return "#22c55e";
    if (status === "EXCESO_RIESGO") return "#3b82f6";
    return "#ef4444";
  }

  function drawMap() {
    const w = canvas.clientWidth;
    const h = canvas.clientHeight;
    ctx.clearRect(0, 0, w, h);

    // Dynamic auto-scaling camera bounding box around trail + origin + rover
    let minX = -60, maxX = 60, minY = -40, maxY = 80;
    const pts = [...trail, ...samples, ...harvests, appState.pose];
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

    // Draw 20 cm metric grid
    const stepCm = 20;
    ctx.strokeStyle = "#162033";
    ctx.lineWidth = 1;
    const startGX = Math.floor(minX / stepCm) * stepCm;
    const endGX = Math.ceil(maxX / stepCm) * stepCm;
    for (let gx = startGX; gx <= endGX; gx += stepCm) {
      const [sx] = toScreen(gx, 0);
      ctx.beginPath();
      ctx.moveTo(sx, 0);
      ctx.lineTo(sx, h);
      ctx.stroke();
    }
    const startGY = Math.floor(minY / stepCm) * stepCm;
    const endGY = Math.ceil(maxY / stepCm) * stepCm;
    for (let gy = startGY; gy <= endGY; gy += stepCm) {
      const [, sy] = toScreen(0, gy);
      ctx.beginPath();
      ctx.moveTo(0, sy);
      ctx.lineTo(w, sy);
      ctx.stroke();
    }

    // Origin axes
    const [ox, oy] = toScreen(0, 0);
    ctx.strokeStyle = "#2b3b59";
    ctx.lineWidth = 1.4;
    ctx.beginPath();
    ctx.moveTo(ox - 10, oy);
    ctx.lineTo(ox + 10, oy);
    ctx.moveTo(ox, oy - 10);
    ctx.lineTo(ox, oy + 10);
    ctx.stroke();

    // Draw trajectory path
    if (trail.length > 1) {
      ctx.strokeStyle = "#38bdf8";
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

    // Draw soil moisture pins
    for (const s of samples) {
      const [sx, sy] = toScreen(s.x_cm, s.y_cm);
      const col = sampleColor(s.diagnosis_status);
      ctx.fillStyle = col;
      ctx.globalAlpha = 0.22;
      ctx.beginPath();
      ctx.arc(sx, sy, 16, 0, Math.PI * 2);
      ctx.fill();
      ctx.globalAlpha = 1;

      ctx.beginPath();
      ctx.arc(sx, sy, 6, 0, Math.PI * 2);
      ctx.fillStyle = col;
      ctx.fill();
      ctx.strokeStyle = "#0b0f17";
      ctx.lineWidth = 1.5;
      ctx.stroke();

      ctx.fillStyle = "#e2e8f0";
      ctx.font = "bold 11px sans-serif";
      ctx.fillText(`${s.moisture_pct}%`, sx + 9, sy - 6);
    }

    // Draw harvest markers
    harvests.forEach((hv, idx) => {
      const [hx, hy] = toScreen(hv.x_cm, hv.y_cm);
      ctx.font = "15px sans-serif";
      ctx.fillText("🌱", hx - 8, hy + 5);
      ctx.fillStyle = "#86efac";
      ctx.font = "bold 10px sans-serif";
      ctx.fillText(`#${idx + 1}`, hx + 8, hy + 8);
    });

    // Draw Rover + Front Optical Laser
    const [rx, ry] = toScreen(appState.pose.x_cm, appState.pose.y_cm);
    const rad = (-appState.pose.theta_deg * Math.PI) / 180;

    ctx.save();
    ctx.translate(rx, ry);
    ctx.rotate(rad);

    // Laser beam (KY-008)
    const showLaser =
      appState.laserMode === "on" ||
      (appState.laserMode === "blink" && laserBlinkTick);
    if (showLaser) {
      ctx.strokeStyle = "#ef4444";
      ctx.lineWidth = 2.2;
      ctx.setLineDash([6, 4]);
      ctx.beginPath();
      ctx.moveTo(14, 0);
      ctx.lineTo(95, 0);
      ctx.stroke();
      ctx.setLineDash([]);
    }

    // Rover body
    ctx.fillStyle = "#0284c7";
    ctx.strokeStyle = "#f8fafc";
    ctx.lineWidth = 1.8;
    ctx.beginPath();
    ctx.roundRect(-13, -10, 26, 20, 4);
    ctx.fill();
    ctx.stroke();

    // Heading nose arrow
    ctx.fillStyle = "#facc15";
    ctx.beginPath();
    ctx.moveTo(13, 0);
    ctx.lineTo(5, -5);
    ctx.lineTo(5, 5);
    ctx.closePath();
    ctx.fill();
    ctx.restore();

    // Scale legend bottom-left
    ctx.fillStyle = "#8b9bb4";
    ctx.font = "11px monospace";
    ctx.fillText("Grilla: 20 cm/cuadro", 10, h - 10);
  }

  function updateUI(diagnosis) {
    document.getElementById("kpiMoist").textContent = `${appState.moisture.pct}%`;
    document.getElementById("kpiAdc").textContent = `ADC VP: ${appState.moisture.raw}`;
    document.getElementById("kpiPose").textContent = `(${appState.pose.x_cm}, ${appState.pose.y_cm}) cm`;
    document.getElementById("kpiHeading").textContent = `Rumbo θ: ${appState.pose.theta_deg}°`;
    document.getElementById("kpiDist").textContent = `${appState.pose.distance_cm} cm`;
    document.getElementById("kpiMotion").textContent = `Tracción: ${(appState.motion || "stop").toUpperCase()}`;
    document.getElementById("kpiLaser").textContent = (appState.laserMode || "off").toUpperCase();
    document.getElementById("kpiSamples").textContent = String(appState.samplesCount);
    document.getElementById("kpiHarvests").textContent = String(appState.harvestsCount);
    document.getElementById("missionBadge").textContent = `${appState.missionName} (${appState.missionId || "local"})`;

    document.getElementById("selCrop").value = appState.cropProfile;
    document.getElementById("selStage").value = appState.cropStage;

    // Servo bars & SVG Kinematic Digital Twin
    appState.servos.forEach((ang, idx) => {
      const meta = SERVO_META[idx];
      const pct = Math.max(0, Math.min(100, ((ang - meta.min) / (meta.max - meta.min)) * 100));
      document.getElementById(`sVal${idx}`).textContent = `${ang}°`;
      document.getElementById(`sBar${idx}`).style.width = `${pct}%`;
    });

    // S1 MG995 (75..180 -> arm pitch -5°..-65°)
    const armPitch = -5 - ((appState.servos[0] - 75) / 105) * 58;
    document.getElementById("svgArmGroup").setAttribute("transform", `translate(198, 138) rotate(${armPitch.toFixed(1)})`);

    // S2 Lateral pan needle (0..180 -> -80°..+80°)
    const panDeg = ((appState.servos[1] - 90) / 90) * 80;
    document.getElementById("svgPanNeedle").setAttribute("transform", `rotate(${panDeg.toFixed(1)})`);

    // S3/S4 Claw mirror spread (60..150)
    const spread = Math.max(3, ((150 - appState.servos[2]) / 90) * 18 + 3);
    document.getElementById("svgJawTop").setAttribute("y2", String(-spread));
    document.getElementById("svgJawBot").setAttribute("y2", String(spread));

    // S5 Probe (0..135 -> lowered touches soil at ~20°..35°)
    const probeRot = -45 + ((135 - appState.servos[4]) / 135) * 52;
    document.getElementById("svgProbeGroup").setAttribute("transform", `translate(95, 145) rotate(${probeRot.toFixed(1)})`);

    // SVG Laser
    const showLaser =
      appState.laserMode === "on" ||
      (appState.laserMode === "blink" && laserBlinkTick);
    document.getElementById("svgLaserBeam").setAttribute("opacity", showLaser ? "1" : "0");

    if (diagnosis) {
      const banner = document.getElementById("diagBanner");
      banner.className = `diag-banner ${diagnosis.color || "amber"}`;
      document.getElementById("diagBadge").textContent = diagnosis.badge;
      document.getElementById("diagText").textContent = diagnosis.prescription;
    }

    drawMap();
  }

  function pushFeedItem(title, badge, detail) {
    const list = document.getElementById("feedList");
    const div = document.createElement("div");
    div.className = "feed-item";
    const time = new Date().toLocaleTimeString();
    div.innerHTML = `
      <div class="feed-top"><span>${title}</span><span>${badge} · ${time}</span></div>
      <div class="feed-sub">${detail}</div>
    `;
    list.prepend(div);
    while (list.children.length > 40) list.removeChild(list.lastChild);
    document.getElementById("feedCount").textContent = `${list.children.length} eventos`;
  }

  async function loadMissionsList() {
    try {
      const res = await fetch("/api/missions");
      const data = await res.json();
      const sel = document.getElementById("selMission");
      sel.innerHTML = "";
      (data.missions || []).forEach((m) => {
        const opt = document.createElement("option");
        opt.value = m.id;
        opt.textContent = `${m.name} (${m.samples_count} muestras, ${m.harvests_count}🌱)`;
        if (m.id === appState.missionId) opt.selected = true;
        sel.appendChild(opt);
      });
    } catch {
      // ignore offline
    }
  }

  async function loadInitialSnapshot() {
    try {
      const res = await fetch("/api/state");
      const data = await res.json();
      if (data.state) appState = data.state;
      trail = (data.trail && data.trail.length > 0) ? data.trail : [{ x_cm: 0, y_cm: 0 }];
      samples = data.samples || [];
      harvests = data.harvests || [];
      if (typeof data.viewers === "number") {
        document.getElementById("viewersCount").textContent = String(data.viewers);
      }
      updateUI(data.diagnosis);
      await loadMissionsList();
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
      pill.className = "pill online";
      txt.textContent = "Edge Conectado · En Vivo";
    };

    ws.onmessage = (ev) => {
      const msg = JSON.parse(ev.data);
      if (typeof msg.viewers === "number") {
        document.getElementById("viewersCount").textContent = String(msg.viewers);
      }
      if (msg.type === "WELCOME" || msg.type === "CONFIG_UPDATED") {
        appState = msg.state;
        updateUI(msg.diagnosis);
      } else if (msg.type === "MISSION_RESET") {
        appState = msg.state;
        trail = [{ x_cm: 0, y_cm: 0 }];
        samples = [];
        harvests = [];
        pushFeedItem("Nueva misión iniciada", appState.missionId, `Cultivo: ${appState.cropProfile} (${appState.cropStage})`);
        updateUI(msg.diagnosis);
        loadMissionsList();
      } else if (msg.type === "TELEMETRY") {
        if (replayTimer) return; // Don't overwrite active replay
        appState = msg.state;
        const last = trail[trail.length - 1];
        if (!last || Math.hypot(appState.pose.x_cm - last.x_cm, appState.pose.y_cm - last.y_cm) >= 1.5) {
          trail.push({ x_cm: appState.pose.x_cm, y_cm: appState.pose.y_cm });
        }
        if (msg.sample) {
          samples.push(msg.sample);
          pushFeedItem(
            `📍 Muestra Edáfica (${msg.sample.moisture_pct}%)`,
            msg.sample.diagnosis_status,
            `Pos (${msg.sample.x_cm}, ${msg.sample.y_cm}) cm — ${msg.sample.prescription}`
          );
          loadMissionsList();
        }
        if (msg.harvest) {
          harvests.push(msg.harvest);
          pushFeedItem(
            `🌱 Cultivo Recolectado #${harvests.length}`,
            msg.harvest.laser_aligned ? "Láser OK" : "Manual",
            `Pos (${msg.harvest.x_cm}, ${msg.harvest.y_cm}) cm · Humedad zona: ${msg.harvest.moisture_pct}%`
          );
          loadMissionsList();
        }
        updateUI(msg.diagnosis);
      }
    };

    ws.onclose = () => {
      pill.className = "pill offline";
      txt.textContent = "Reconectando Edge...";
      setTimeout(connectWebSocket, 2000);
    };
  }

  // Blink timer for laser animation
  setInterval(() => {
    laserBlinkTick = !laserBlinkTick;
    if (appState.laserMode === "blink") updateUI();
  }, 260);

  // Crop / Stage change handlers
  async function updateCropConfig() {
    const cropProfile = document.getElementById("selCrop").value;
    const cropStage = document.getElementById("selStage").value;
    await fetch("/api/config", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ cropProfile, cropStage }),
    });
  }
  document.getElementById("selCrop").addEventListener("change", updateCropConfig);
  document.getElementById("selStage").addEventListener("change", updateCropConfig);

  // New Mission
  document.getElementById("btnNewMission").addEventListener("click", async () => {
    if (replayTimer) {
      clearInterval(replayTimer);
      replayTimer = null;
    }
    const name = prompt("Nombre de la nueva misión agrícola:", `Surco AQP ${new Date().toLocaleTimeString()}`);
    if (name === null) return;
    await fetch("/api/missions/new", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        name,
        cropProfile: document.getElementById("selCrop").value,
        cropStage: document.getElementById("selStage").value,
      }),
    });
  });

  // CSV Export
  document.getElementById("btnExportCsv").addEventListener("click", () => {
    const id = document.getElementById("selMission").value || appState.missionId;
    if (!id) return;
    window.open(`/api/missions/${encodeURIComponent(id)}/export.csv`, "_blank");
  });

  // Mission Replay from Cloudflare D1
  document.getElementById("btnReplay").addEventListener("click", async () => {
    if (replayTimer) {
      clearInterval(replayTimer);
      replayTimer = null;
      document.getElementById("btnReplay").textContent = "▶ Replay";
      await loadInitialSnapshot();
      return;
    }
    const id = document.getElementById("selMission").value || appState.missionId;
    if (!id) return;
    const res = await fetch(`/api/missions/${encodeURIComponent(id)}`);
    const data = await res.json();
    const pts = data.trail || [];
    if (pts.length === 0) return;

    document.getElementById("btnReplay").textContent = "⏹ Detener";
    trail = [];
    samples = data.samples || [];
    harvests = data.harvests || [];
    let idx = 0;

    replayTimer = setInterval(() => {
      if (idx >= pts.length) {
        clearInterval(replayTimer);
        replayTimer = null;
        document.getElementById("btnReplay").textContent = "▶ Replay";
        return;
      }
      const p = pts[idx++];
      appState.pose = {
        x_cm: p.x_cm,
        y_cm: p.y_cm,
        theta_deg: p.theta_deg,
        distance_cm: appState.pose.distance_cm,
      };
      appState.motion = p.motion;
      appState.laserMode = p.laser_mode;
      appState.servos = [p.s1, p.s2, p.s3, p.s4, p.s5];
      appState.moisture = { raw: p.moisture_raw, pct: p.moisture_pct };
      trail.push({ x_cm: p.x_cm, y_cm: p.y_cm });
      updateUI();
    }, 120);
  });

  // QR Modal
  document.getElementById("btnQr").addEventListener("click", () => {
    const url = window.location.origin;
    document.getElementById("qrUrlText").textContent = url;
    document.getElementById("qrImg").src =
      `https://api.qrserver.com/v1/create-qr-code/?size=220x220&data=${encodeURIComponent(url)}`;
    document.getElementById("qrModal").classList.add("open");
  });
  document.getElementById("btnCloseQr").addEventListener("click", () => {
    document.getElementById("qrModal").classList.remove("open");
  });

  // Built-in Demo Mission Simulator (tests Cloudflare Durable Object + D1 end-to-end)
  document.getElementById("btnDemoSim").addEventListener("click", async () => {
    if (demoRunning) return;
    demoRunning = true;
    const btn = document.getElementById("btnDemoSim");
    btn.textContent = "⏳ Simulando...";

    const steps = [
      { x_cm: 0, y_cm: 20, theta_deg: 90, distance_cm: 20, motion: "forward", laser_mode: "off", servos: [95, 90, 90, 90, 110], moisture_pct: 24, moisture_raw: 3450, event: "STATE" },
      { x_cm: 0, y_cm: 42, theta_deg: 90, distance_cm: 42, motion: "stop", laser_mode: "blink", servos: [100, 90, 90, 90, 25], moisture_pct: 26, moisture_raw: 3390, event: "SOIL_SAMPLE" },
      { x_cm: 0, y_cm: 42, theta_deg: 90, distance_cm: 42, motion: "stop", laser_mode: "on", servos: [125, 85, 130, 50, 110], moisture_pct: 26, moisture_raw: 3390, event: "CROP_HARVESTED" },
      { x_cm: 22, y_cm: 58, theta_deg: 35, distance_cm: 70, motion: "right", laser_mode: "off", servos: [90, 110, 90, 90, 110], moisture_pct: 74, moisture_raw: 2100, event: "STATE" },
      { x_cm: 48, y_cm: 74, theta_deg: 35, distance_cm: 100, motion: "stop", laser_mode: "blink", servos: [90, 110, 90, 90, 20], moisture_pct: 78, moisture_raw: 1980, event: "SOIL_SAMPLE" },
    ];

    for (const st of steps) {
      await fetch("/api/telemetry", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify(st),
      });
      await new Promise((r) => setTimeout(r, 650));
    }

    btn.textContent = "🧪 Simular Demo";
    demoRunning = false;
  });

  loadInitialSnapshot();
  connectWebSocket();
})();
