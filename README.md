# AgroRover Digital Twin
**Rover Agrícola Recolector y Mapeador Edáfico con Gemelo Digital en el Edge**

Proyecto Final del curso **IoT y Robótica** — Carrera Profesional de Ingeniería de Software, Universidad La Salle (Arequipa, Perú).
**Autores:** Roger Euclides Infa Sanchez & Rodrigo Ojeda Arce  
**Gemelo Digital en Producción:** `https://agrorover.webcoresys.com`

## Estructura del Repositorio

- [`PROPUESTA_PROYECTO.md`](./PROPUESTA_PROYECTO.md): Propuesta técnica, arquitectura IoT Edge-Cloud, odometría *Dead-Reckoning*, alineación óptica láser y fundamentación agronómica.
- [`COMPONENTES_Y_HARDWARE.md`](./COMPONENTES_Y_HARDWARE.md): Catálogo técnico de sensores, actuadores, motores, controladores y fuentes de energía del rover.
- [`cloud/`](./cloud/): Gemelo Digital desplegado en Cloudflare Workers + Durable Objects (WebSockets en tiempo real) + Cloudflare D1 (`agrorover-db`).
- [`firmware/esp32_car_servos/`](./firmware/esp32_car_servos/): Firmware modular para ESP32 combinando **POO** y **Programación Funcional**:
  - `esp32_car_servos.ino`: Punto de entrada (`setup`, `loop`, rutas HTTP locales).
  - `src/config/config.h`: Constantes de pines, límites calibrados de servos y red Wi-Fi `AP+STA`.
  - `src/functional/pure_functions.h`: **Programación Funcional** — funciones puras sin efectos secundarios para conversión PWM, garra en espejo, humedad porcentual y odometría inmutable (`Pose2D`).
  - `src/hardware/`: **POO de Hardware** — clases `MotorDriver` (L298N 4WD), `ServoArm` (5 servos con rampa suave), `SoilSensor` (`YL-69`) y `LaserPointer` (`KY-008`).
  - `src/iot/`: **POO de Misión e IoT** — clases `SoilSampleMacro` (muestreo automático), `CloudClient` (cola FreeRTOS en Core 0 hacia Cloudflare) y `web_ui.h` (mando local web blanco y verde).
