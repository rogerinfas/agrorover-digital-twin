# AgroRover Digital Twin
**Rover Agrícola con Gemelo Digital en Tiempo Real en el Edge**

Proyecto Final del curso **IoT y Robótica** — Carrera Profesional de Ingeniería de Software, Universidad La Salle (Arequipa, Perú).  
**Autores:** Roger Euclides Infa Sanchez & Rodrigo Ojeda Arce  
**Gemelo Digital en Producción:** `https://agrorover.webcoresys.com`

## Estructura del Repositorio

- [`docs/informe_agrorover.tex`](./docs/informe_agrorover.tex) / [`docs/informe_agrorover.pdf`](./docs/informe_agrorover.pdf): Informe final completo en LaTeX y PDF (Introducción, Problemática, Alcance, Objetivos, Implementación, Pruebas y Conclusiones).
- [`PROPUESTA_PROYECTO.md`](./PROPUESTA_PROYECTO.md): Propuesta técnica, arquitectura IoT Edge-Cloud y odometría *Dead-Reckoning*.
- [`COMPONENTES_Y_HARDWARE.md`](./COMPONENTES_Y_HARDWARE.md): Catálogo técnico de sensores, actuadores, motores, controladores y fuentes de energía del rover.
- [`cloud/`](./cloud/): Gemelo Digital en **Cloudflare Workers + Durable Objects (WebSockets) + Cloudflare D1** (`1` sola tabla `telemetry_trail` para el recorrido actual, reiniciable con un botón):
  - `schema.sql`: Tabla `telemetry_trail` (`id, ts_ms, x_cm, y_cm, theta_deg, moisture_pct`).
  - `src/index.ts`: API en tiempo real (`/ws`, `/api/state`, `/api/telemetry`, `/api/reset`).
  - `public/`: Interfaz web blanco y verde con el **Plano 2D del Recorrido**, **Estado Mecánico de los 5 Servos** y tarjetas de telemetría en vivo.
- [`firmware/esp32_car_servos/`](./firmware/esp32_car_servos/): Firmware modular para ESP32 combinando **POO** y **Programación Funcional**:
  - [`ARQUITECTURA_FIRMWARE.md`](./firmware/esp32_car_servos/ARQUITECTURA_FIRMWARE.md): Justificación de la división en carpetas, aplicación de POO, funciones puras y flujo Dual-Core.
  - `esp32_car_servos.ino`: Punto de entrada (`setup`, `loop`, rutas HTTP locales).
  - `src/config/config.h`: Pines, límites calibrados de servos (`80–150°`, `0–180°`, `45–85°`, `95–135°`, `0–105°`) y red Wi-Fi `AP+STA`.
  - `src/functional/pure_functions.h`: **Programación Funcional** — funciones puras sin efectos secundarios para conversión PWM, garra en espejo, humedad porcentual y odometría inmutable (`Pose2D`).
  - `src/hardware/`: **POO de Hardware** — clases `MotorDriver` (L298N 4WD), `ServoArm` (5 servos con rampa suave), `SoilSensor` (`YL-69`) y `LaserPointer` (`KY-008`).
  - `src/iot/`: **POO de Red e Interfaz** — clase `CloudClient` (cola FreeRTOS en Core 0 hacia Cloudflare) y `web_ui.h` (mando local web blanco y verde).
