# AgroRover Digital Twin
**Rover Agrícola Recolector y Mapeador Edáfico con Gemelo Digital en el Edge**

Proyecto Final del curso **IoT y Robótica** — Carrera Profesional de Ingeniería de Software, Universidad La Salle (Arequipa, Perú).

## Estructura actual del repositorio

- [`PROPUESTA_PROYECTO.md`](./PROPUESTA_PROYECTO.md): Propuesta técnica, arquitectura IoT Edge-Cloud, odometría *Dead-Reckoning*, alineación óptica láser y fundamentación agronómica (FAO-56 / INIA).
- [`COMPONENTES_Y_HARDWARE.md`](./COMPONENTES_Y_HARDWARE.md): Catálogo técnico detallado de todos los sensores, actuadores, motores, controladores y fuentes de energía empleados en el rover.
- [`firmware/esp32_car_servos/esp32_car_servos.ino`](./firmware/esp32_car_servos/esp32_car_servos.ino): Firmware base operativo del ESP32 (tracción diferencial 4WD, 5 servomotores con rampa suave no-bloqueante, sensor de humedad `YL-69`, módulo láser `KY-008`, interfaz web móvil y control en tiempo real mediante teclado Bluetooth).
