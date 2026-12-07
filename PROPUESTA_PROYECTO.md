# Propuesta Final de Proyecto: AgroRover Digital Twin
**Rover Agrícola Recolector y Mapeador Edáfico con Gemelo Digital en el Edge**

---

## 1. Problemática y Aplicabilidad Real

En zonas agrícolas de alto valor comercial (como la campiña de Arequipa e irrigaciones de Majes y La Joya), los pequeños y medianos productores enfrentan dos limitaciones críticas:
1. **Costo y puntos ciegos del monitoreo fijo:** Instrumentar parcelas completas con redes densas de sensores estacionarios de humedad resulta costoso y deja zonas sin cobertura entre surcos.
2. **Pérdidas de calidad y postcosecha por decisiones a ciegas:** La recolección y el riego suelen ejecutarse sin un diagnóstico hídrico *in-situ* diferenciado por tipo de cultivo y etapa fenológica, provocando estrés hídrico, menor calibre comercial o pudrición postcosecha en almacén.

**Solución propuesta:** **AgroRover Digital Twin**, un robot móvil 4WD equipado con brazo robótico articulado, garra de recolección en espejo, sonda motorizada de humedad edáfica y sistema frontal de alineación óptica láser, sincronizado en tiempo real con un **Gemelo Digital en el Edge (Cloudflare)** que dibuja la trayectoria recorrida, mapea espacialmente la humedad del terreno y emite diagnósticos agronómicos prescriptivos.

---

## 2. Fundamentación Agronómica Integrada (FAO-56 / INIA)

El motor de reglas en la nube evalúa cada lectura edáfica en función de la **Capacidad de Campo (CC)** y el **Punto de Marchitez Permanente (PMP)** mediante perfiles reales de cultivo seleccionables en vivo:

| Cultivo objetivo | Requerimiento hídrico (Desarrollo) | Condición óptima en Cosecha | Regla prescriptiva del sistema |
| :--- | :--- | :--- | :--- |
| **Fresa** (*Fragaria × ananassa*) | **70 % – 85 %** de humedad útil (raíz superficial de 20–30 cm, muy sensible al déficit). | Mantener humedad estable sin saturación. | `< 50 %`: Alerta de estrés hídrico y prescripción de riego localizado.<br>`> 88 %`: Riesgo fúngico (*Botrytis* / *Phytophthora*). |
| **Cebolla Roja Arequipeña** (*Allium cepa*) | **65 % – 80 %** durante formación y llenado de bulbo. | **Corte de riego (< 35 %)** 2 a 3 semanas antes de cosechar para sellar el cuello del bulbo. | En etapa de cosecha, si detecta suelo húmedo (`> 40 %`) alerta **riesgo de pudrición postcosecha**; si detecta suelo seco (`< 35 %`) **habilita recolección**. |
| **Ajo** (*Allium sativum*) | **> 75 %** en diferenciación e hinchamiento de dientes (evita *"ajo encañado"*). | **Suelo seco (< 35 %)** para extracción limpia y curado del bulbo. | Evalúa aptitud de extracción por coordenada `(x, y)` antes de accionar el brazo recolector. |

---

## 3. Objetivos del Proyecto

### Objetivo General
Implementar un rover agrícola 4WD con brazo robótico de recolección y sonda motorizada de humedad de suelo, integrado a una arquitectura IoT Edge-Cloud con Gemelo Digital en tiempo real para mapeo edáfico espacial y apoyo a la toma de decisiones agronómicas.

### Objetivos Específicos
1. Controlar de forma precisa y sin bloqueos la locomoción 4WD, 5 servomotores con rampas suaves de aceleración, puntería óptica láser y lectura analógica filtrada de humedad sobre un **ESP32 DevKit V1**.
2. Estimar y graficar en tiempo real la trayectoria 2D `(x, y, θ)` del rover mediante **odometría por *Dead-Reckoning*** basada en vectores temporales de tracción, georreferenciando cada muestra de suelo y cada evento de cosecha.
3. Implementar **secuencias semi-autónomas** de muestreo edáfico y asistencia óptica láser para alineación frontal previa al agarre de cultivos con la garra sincronizada en espejo.
4. Desplegar una plataforma **Edge-Cloud en Cloudflare** (*Workers + Durable Objects WebSockets + D1 SQL + Pages*) accesible desde enlace público y código QR con roles separados de **Operador** y **Espectador**.

---

## 4. Arquitectura Tecnológica (Hardware + FreeRTOS + Edge Cloud)

### A. Capa Embebida en el Rover (ESP32 Dual-Core + `WIFI_AP_STA`)
- **Core 1 (Control Determinístico en Tiempo Real):**
  - Tracción diferencial tipo tanque sobre 4 motores TT mediante puente H `L298N`.
  - Control PWM nativo (`LEDC` a 50 Hz / 16 bits) con interpolación suave no-bloqueante en los 5 servomotores para proteger la fuente de energía frente a picos transitorios de corriente.
  - **Módulo de Alineación y Puntería Óptica (`KY-008`):** Proyecta un haz láser frontal para calibrar visualmente el eje de ataque del brazo/garra sobre el cultivo antes del cierre, y actúa como baliza óptica intermitente durante maniobras automáticas de muestreo.
  - **Sobremuestreo ADC1 (`YL-69`):** Promedio filtrado sobre `GPIO36 (VP)` a lógica segura de `3.3 V`, compatible con operación Wi-Fi simultánea.
  - **Operación Multimodal:** Interfaz táctil móvil + control físico de baja latencia mediante **teclado inalámbrico Bluetooth**.
- **Core 0 (Telemetría IoT Asíncrona):**
  - Tarea dedicada en FreeRTOS comunicada por cola (`xQueue`) que transmite tramas JSON de posición, ángulos de servos, láser y humedad hacia la nube vía Hotspot, sin introducir latencia en el lazo de control de motores.
  - Conectividad híbrida `WIFI_AP_STA`: salida simultánea a Internet y punto de acceso local de respaldo para garantizar continuidad operativa al 100 %.

### B. Capa Edge-Cloud y Gemelo Digital (Cloudflare Stack)
- **Cloudflare Workers & Durable Objects (WebSockets Stateful):** Concentrador de baja latencia (< 50 ms) que recibe el flujo del ESP32 y sincroniza en vivo todas las pantallas conectadas (proyector y dispositivos móviles).
- **Cloudflare D1 (Base de Datos SQL Serverless):** Persistencia estructurada de misiones (`missions`), trazas de recorrido (`trajectory_points`), muestreos edáficos (`soil_samples`) y recolecciones (`harvest_events`), permitiendo **Modo Replay** y exportación **CSV**.
- **Cloudflare Pages (Dashboard y Gemelo Digital Web):**
  - **Mapa Espacial 2D en Vivo (Canvas):** Traza el camino `(x, y, θ)` del rover, proyecta el vector rojo del láser cuando está activo, ubica pines térmicos de humedad y registra los puntos exactos de cosecha.
  - **Gemelo Cinemático del Brazo y Sonda:** Representación articulada en tiempo real de los 5 grados de actuación (`MG995` vertical, giro lateral, garra doble en espejo y brazo de sonda).
  - **Modo Espectador Público:** Permite al docente y audiencia seguir toda la telemetría en vivo desde sus propios teléfonos sin interferir con los controles del operador.
