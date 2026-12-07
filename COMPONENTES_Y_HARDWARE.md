# Componentes e Implementos de Hardware — AgroRover Digital Twin

Este documento detalla todos los módulos electrónicos, actuadores, sensores, estructura mecánica y fuentes de alimentación utilizados en el prototipo **AgroRover Digital Twin** (excluyendo el detalle de cables puente / jumpers individuales).

---

## 1. Unidad de Procesamiento y Comunicaciones

| Componente | Modelo / Especificación | Cantidad | Función en el Rover |
| :--- | :--- | :---: | :--- |
| **Microcontrolador con Wi-Fi/BT** | **ESP32 DevKit V1** (30 pines, puerto USB-C, SoC `ESP32-D0WD-V3` Dual-Core 240 MHz, lógica de `3.3 V`) | 1 | Cerebro central del robot: ejecuta el servidor/cliente de red, genera las 5 señales PWM de 16 bits (`LEDC` a 50 Hz), controla el driver de tracción, gestiona el láser y digitaliza la humedad mediante `ADC1` (12 bits). |

---

## 2. Sistema de Locomoción y Tracción (Chasis Móvil 4WD)

| Componente | Modelo / Especificación | Cantidad | Función en el Rover |
| :--- | :--- | :---: | :--- |
| **Chasis estructural** | Plataforma acrílica robótica de doble nivel para tracción 4WD + soporte superior tipo torreta | 1 | Estructura mecánica principal que aloja motores, baterías, electrónica de control, brazo recolector y mecanismo de sonda. |
| **Motorreductores DC** | **Motores TT amarillos** con caja reductora (3 V – 6 V DC, eje doble) | 4 | Propulsión diferencial tipo tanque (2 motores izquierdos y 2 derechos) que permite avance, retroceso y giros sobre su propio eje en terreno irregular. |
| **Ruedas de tracción** | Llantas de goma con banda de rodadura agrícola/todoterreno para eje TT (65 mm) | 4 | Transmisión mecánica de tracción al suelo. |
| **Driver de potencia DC** | **Módulo Puente H Doble L298N** (con regulador integrado de 5 V y disipador térmico) | 1 | Etapa de potencia que recibe las señales lógicas de `3.3 V` del ESP32 y conmuta la corriente de las baterías Li-Ion hacia los dos canales de motores TT. |

---

## 3. Sistema Manipulador Robótico y Actuador de Sonda (5 Servomotores)

| Componente | Modelo / Especificación | Cantidad | Rango Operativo | Función en el Rover |
| :--- | :--- | :---: | :---: | :--- |
| **Servomotor de alto torque** | **TowerPro MG995** (engranajes metálicos, ~9–11 kg·cm a 6 V, 180°) | 1 | `75° – 180°` | **Elevación principal (Arriba / Abajo)** del brazo recolector, soportando el peso del conjunto articulado y del cultivo recolectado. |
| **Micro servomotor lateral** | **SG90** (9 g, ~1.8 kg·cm, 180°) | 1 | `0° – 180°` | **Articulación horizontal (Izquierda / Derecha)** para orientar lateralmente el cabezal del brazo hacia el cultivo. |
| **Micro servomotores de efector final** | **SG90** (par sincronizado en espejo por software: `α` y `180° - α`) | 2 | `60° – 150°` / `120° – 30°` | **Garra recolectora de doble mordaza** con cierre simétrico y rampa suave controlada para sujetar cultivos sin dañarlos ni forzar topes mecánicos. |
| **Micro servomotor de muestreo** | **SG90** (9 g, 180°) | 1 | `0° – 135°` | **Brazo elevador de sonda edáfica**: desciende el sensor hacia el sustrato únicamente en los puntos de muestreo y lo repliega durante el desplazamiento. |

---

## 4. Sensórica Agrícola e Instrumentación Óptica

| Componente | Modelo / Especificación | Cantidad | Función en el Rover |
| :--- | :--- | :---: | :--- |
| **Sensor de humedad de suelo** | **Sonda horquilla `YL-69` + Módulo acondicionador `FC-28` (`LM393`)** operado a `3.3 V` en salida analógica (`AO`) | 1 | Mide la conductividad/humedad relativa del sustrato (lectura continua de 12 bits `0 – 4095` convertida a escala `0 % – 100 %`) al insertar la sonda en el terreno. |
| **Módulo emisor láser** | **Láser rojo `KY-008` (`HW-493`)** (650 nm, 5 mW, ~12 mA a `3.3 V`) | 1 | **Sistema de alineación y puntería óptica frontal** para calibrar visualmente hacia dónde apunta el brazo/garra antes de recolectar, además de actuar como baliza luminosa de operación activa. |

---

## 5. Sistema de Alimentación Eléctrica Independiente y Distribución

Para evitar caídas de tensión (*brownouts*) o ruido electromagnético de los motores sobre el microcontrolador, el rover emplea **dos bancos de energía aislados en positivo** con referencia de tierra (`GND`) común:

| Componente | Modelo / Especificación | Cantidad | Función en el Rover |
| :--- | :--- | :---: | :--- |
| **Banco de Baterías 1 (Tracción + Lógica)** | **Baterías recargables Li-Ion `18650` PKCELL** (`ICR18650`, 3.7 V nominales, 1500 mAh / 5.55 Wh c/u) | 2 | Conectadas en serie (`7.4 V` nominales / `8.4 V` a carga completa) para alimentar la etapa de potencia del puente H `L298N` y, en modo autónomo, el regulador de `5 V` hacia el ESP32. |
| **Portabaterías 18650** | Soporte plástico **`18650×2` en serie** | 1 | Alojamiento seguro del banco de tracción Li-Ion sobre el chasis. |
| **Banco de Baterías 2 (5 Servomotores)** | **Pilas `AA` Alcalinas (`LR6`, 1.5 V)** *(o recargables `NiMH` de alta descarga)* | 4 | Fuente dedicada exclusivamente a la barra de potencia de los 5 servomotores (`~6.0 V` alcalinas / `~4.8–5.2 V` NiMH) para absorber picos de corriente del `MG995` y la garra doble. |
| **Portapilas 4×AA** | Portapilas **`4×AA` en serie con interruptor integrado** (`ON/OFF`) | 1 | Permite energizar o cortar de inmediato la potencia mecánica del brazo, garra y sonda de forma independiente. |
| **Placa de distribución** | **Protoboard de 400 puntos** | 1 | Nodo central de distribución de buses separados de potencia y tierra común (`GND`) del sistema. |
| **Controlador de operador externo** | **Smartphone + Teclado inalámbrico Bluetooth** | 1 | Estación de mando ergonómica en tiempo real conectada a la interfaz embebida del rover. |
| **Módulo en reserva (opcional)** | **Convertidor DC-DC Buck `LM2596` (`HW-411`)** | 1 | Regulador reductor ajustable disponible en reserva para futura unificación regulada a `5.0 V` previa calibración con multímetro. |
