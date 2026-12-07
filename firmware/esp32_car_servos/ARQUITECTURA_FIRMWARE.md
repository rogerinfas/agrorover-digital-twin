# Arquitectura y Estructura del Firmware ESP32

Este documento explica la organización modular del firmware de **AgroRover Digital Twin**, el motivo de cada carpeta y cómo se combinan **Programación Orientada a Objetos (POO)** y **Programación Funcional** sin añadir complejidad innecesaria.

---

## 1. ¿Por qué se separó el archivo `.ino` monolítico?

Un único archivo `.ino` de casi 1,000 líneas mezclaba pines, cálculos matemáticos, control PWM de servos, puente H, tareas FreeRTOS, red HTTPS y código HTML. Separarlo en módulos pequeños (de **23 a 154 líneas** en toda la lógica C++) aporta cuatro ventajas directas:

1. **Responsabilidad Única (SRP):** Cada archivo resuelve un solo problema. Si falla un motor se revisa `motor_driver.cpp`; si cambia la calibración de humedad se edita `config.h`.
2. **Fácil lectura y sustentación:** Ningún archivo de lógica supera las ~150 líneas, permitiendo explicar cualquier clase o función de principio a fin en segundos.
3. **Desacoplamiento entre matemáticas y hardware:** Los cálculos puros viven separados de las llamadas físicas (`digitalWrite`, `ledcWrite`, `analogRead`).
4. **Compatibilidad nativa con Arduino (`src/`):** Arduino IDE y `arduino-cli` compilan recursivamente cualquier subcarpeta ubicada dentro de `src/`, manteniendo un único sketch estándar.

---

## 2. Árbol de Carpetas y Justificación

```text
firmware/esp32_car_servos/
├── esp32_car_servos.ino          # Punto de entrada (setup, loop y rutas HTTP locales)
├── ARQUITECTURA_FIRMWARE.md      # Explicación de decisiones de diseño
└── src/
    ├── config/
    │   └── config.h              # Pines, límites calibrados de servos y credenciales Wi-Fi
    ├── functional/
    │   └── pure_functions.h      # Programación Funcional: funciones puras sin efectos secundarios
    ├── hardware/
    │   ├── motor_driver.h/.cpp   # POO: Clase MotorDriver (tracción diferencial L298N 4WD)
    │   ├── servo_arm.h/.cpp      # POO: Clase ServoArm (5 servos con rampa suave + garra espejo)
    │   └── sensors_laser.h/.cpp  # POO: Clases SoilSensor (YL-69) y LaserPointer (KY-008)
    └── iot/
        ├── cloud_client.h/.cpp   # POO: Clase CloudClient (cola FreeRTOS Core 0 + HTTPS Cloudflare)
        └── web_ui.h              # Interfaz web local en memoria Flash (PROGMEM)
```

### ¿Por qué estas 4 subcarpetas?

| Carpeta | Responsabilidad | ¿Por qué está separada? |
| :--- | :--- | :--- |
| **`src/config/`** | Constantes del sistema (`constexpr`) | Centraliza pines, límites físicos de los 5 servos, umbrales ADC y red en un solo lugar sin números mágicos dispersos en el código. |
| **`src/functional/`** | Cálculos matemáticos puros (`Pure::`) | Aísla las fórmulas (PWM, garra en espejo, porcentaje de humedad y cinemática 2D) para que no dependan de pines ni variables globales. |
| **`src/hardware/`** | Clases de actuadores y sensores físicos | Cada componente electrónico conectado al ESP32 tiene su propia clase con estado privado y métodos claros (`begin`, `update`, etc.). |
| **`src/iot/`** | Conectividad Edge-Cloud e interfaz web | Separa toda la comunicación Wi-Fi/HTTP/HTTPS y el HTML local del control mecánico del robot. |

---

## 3. Aplicación de Programación Orientada a Objetos (POO)

Se aplicó **POO directa basada en encapsulamiento y composición** (evitando herencia múltiple o interfaces abstractas innecesarias):

- **`MotorDriver` (`hardware/motor_driver.h`):** Encapsula los 4 pines del puente H `L298N` y el sentido actual (`currentMotion_`), exponiendo acciones de dominio claras: `forward()`, `backward()`, `turnLeft()`, `turnRight()` y `stop()`.
- **`ServoArm` (`hardware/servo_arm.h`):** Encapsula los arreglos privados de ángulos actuales (`angles_`), ángulos objetivo (`targets_`) y temporizadores (`lastStep_`) de los 5 servomotores para moverlos con rampa suave no-bloqueante (`millis()`).
- **`SoilSensor` y `LaserPointer` (`hardware/sensors_laser.h`):** Encapsulan el muestreo filtrado del ADC1 (`GPIO36 / VP`) y la máquina de parpadeo no-bloqueante del láser frontal (`D33`).
- **`CloudClient` (`iot/cloud_client.h`):** Encapsula la cola `QueueHandle_t` de FreeRTOS y la tarea asíncrona fijada al **Core 0**, ocultando al archivo principal toda la complejidad de TLS y reconexión Wi-Fi.

En `esp32_car_servos.ino` se aplica **composición simple**: el programa principal instancia estos objetos y los coordina dentro de `setup()` y `loop()`.

---

## 4. Aplicación de Programación Funcional

El módulo `src/functional/pure_functions.h` aplica los principios centrales de la **Programación Funcional**:

1. **Funciones Puras y Determinismo:** Dada la misma entrada, siempre retornan exactamente la misma salida (`angleToPwmDuty(90)` o `mirrorClawAngle(30)` jamás cambian su comportamiento por estado externo).
2. **Cero Efectos Secundarios (*No Side Effects*):** Ninguna función en `Pure::` lee sensores, modifica registros GPIO, usa `Serial` ni altera variables globales.
3. **Inmutabilidad en Odometría (`Pure::nextPose`):**
   - En lugar de que una función modifique variables globales `poseX`, `poseY` y `poseTheta`, `Pure::nextPose(const Pose2D& p, ...)` recibe el estado actual como referencia constante (`const`) y **retorna una nueva estructura `Pose2D`** calculada matemáticamente:
   ```cpp
   pose = Pure::nextPose(pose, motors.motion(), dtMs / 1000.0f,
                         Config::SPEED_CM_PER_SEC, Config::TURN_DEG_PER_SEC);
   ```

---

## 5. Flujo de Ejecución Dual-Core (Tiempo Real + IoT)

```text
[Core 1 — Control en Tiempo Real (loop)]          [Core 0 — Tarea IoT Cloud (CloudClient)]
  ├─ WebServer local (192.168.4.1)                  ├─ Reconexión Wi-Fi STA en segundo plano
  ├─ MotorDriver (L298N sin latencia)               ├─ Lee TelemetryFrame de la cola FreeRTOS
  ├─ ServoArm::update() (rampas suaves ms)          ├─ Envía HTTP POST JSON a Cloudflare Edge
  ├─ Pure::nextPose() (odometría 2D)                └─ Recibe bandera resetPose si se limpia
  └─ CloudClient::enqueue() ──── Cola FreeRTOS ────►   el recorrido en la web
```

Gracias a esta separación, aunque la red de Internet tenga latencia o se desconecte temporalmente, el **Core 1** nunca se bloquea y el control del carrito y de los 5 servomotores responde de forma instantánea.
