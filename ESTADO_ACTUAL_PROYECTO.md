# Estado actual del proyecto: Detector de Gas y Temperatura

> Escrito el 2026-12-02. **La última información verificada es del 2026-11-19**; desde entonces no hubo pruebas registradas ni commits (último commit: `eead080`).
> Etiquetas: **[medido]** = probado en placa o con multímetro · **[código]** = leído o compilado · **[supuesto]** = sin verificar.
> Detalle y evidencia: [`tareas.md`](tareas.md) (plan con pruebas), [`por_hacer.md`](por_hacer.md) (supuestos y riesgos), [`contexto proyecto/`](contexto%20proyecto/) (contexto, historial, contingencias, guía).

---

## 1. Qué es

ESP32 con LM35DZ (temperatura) y MQ-7 (gas). Enciende 2 bombas por relé cuando hay calor y hace sonar un buzzer con gas o falla. Envía los datos a Supabase (base v4, esquema congelado). Web en Vercel con valores en vivo y alertas por Telegram.

- **Conexiones:** sección 2b de este archivo (las 36, con su justificación). Diagrama sin internet: [`ESP32/armado_detector.html`](ESP32/armado_detector.html). Tabla original: [`ESP32/conexiones_esp32_gas.xlsx`](ESP32/conexiones_esp32_gas.xlsx).
- **Seguridad y estándares:** [`contexto proyecto/SEGURIDAD_Y_ESTANDARES.md`](contexto%20proyecto/SEGURIDAD_Y_ESTANDARES.md).

## 2. Hardware

| Parte | Estado |
|---|---|
| ESP32 (ZY-ESP32, 30 pines) | Funciona. **D27 dañado**: no usar. [medido] |
| LM35DZ en D34 | Pegado al ESP32, con amortiguador 67 Ω + 1 µF de OUT a GND (figura 13 de TI). **Llegó a 108 °C con llama** y su rango es de 0 a 100 °C: puede estar dañado. [medido] |
| MQ-7 (módulo keyes) en D35 | Responde al encendedor: reposo 0.14 V, picos de 0.94 a 1.13 V. **AO sin medir con multímetro**: si pasa de 3.3 V daña el pin y no hay divisor. [medido] |
| Relés (2 canales) en D25 y D26 | Clic y bombas funcionando. Falta confirmar que se apagan con `INPUT` (tarea 12). [medido] |
| Bombas con diodos 1N4007 | Conectadas y funcionando. **Diodos soldados en los bornes de cada bomba** (dato del usuario, 2026-12-02). **Corriente sin medir.** [medido] |
| Buzzer en D32 (transistor 2N2222) | Suena con gas. **Pitidos sueltos sin causa conocida** (una vez con las bombas, otra al mover cables). [medido] |
| Alimentación | Cargador de 5 V y 2 A con capacitor de 470 µF. Alcanza solo si cada bomba consume ≤ ~370 mA. [supuesto] |
| Tierra | En estrella: GND de señal (ESP32, LM35, 1 µF), GND de potencia (relés, bombas, diodos, buzzer) y punto ★ en el − del cargador. El MQ-7 tiene cable propio al ★. |
| Capacitores de 100 µF y 47 µF | **Quitados** el 2026-11-19 (no había dato que los respaldara). |
| Aislamiento | Diurex provisional: falta cambiarlo por cinta aislante. |

**Regla de VIN:** con el USB conectado, VIN desconectado; sin USB, VIN al riel de 5 V. **Nunca los dos a la vez.**

## 2b. Conexiones (36) y por qué

Origen de cada justificación: **[hoja]** = hoja de datos del fabricante consultada (TI SNIS159H para el LM35, Hanwei para el MQ-7, Songle para el relé, Espressif para el ESP32) · **[medido]** = prueba propia (tarea 11e de `tareas.md`) · **[supuesto]** = práctica habitual, sin verificar en este proyecto.

### Alimentación y tierra en estrella

| # | Elemento | Pin | Conecta a |
|---|---|---|---|
| 1 | Cargador 5 V / 2 A | Hilo rojo (+5 V) | Riel de 5 V (+) |
| 2 | Cargador 5 V / 2 A | Hilo negro (GND) | Riel GND de potencia, en el extremo del ESP32: **punto estrella ★** |
| 34 | Capacitor 470 µF | Pata larga (+) | Riel de 5 V, junto a la entrada del cargador |
| 35 | Capacitor 470 µF | Franja (−) | Punto estrella ★ |
| 36 | Cable puente GND | Riel GND de señal | Punto estrella ★ (**único** cable entre los dos rieles GND) |

**Por qué:**
- Cargador de pared y no el USB de la PC: con el USB (500–900 mA) el ESP32 se reiniciaba al arrancar las bombas. [medido, 2026-11-14] El consumo sin bombas es de ≈ 0.59 A típico y ≈ 0.85 A en el peor caso (cálculo con las hojas de Espressif, Songle, Hanwei y TI). Con 2 A alcanza solo si cada bomba consume ≤ ~370 mA. [supuesto: falta medir]
- 470 µF en la entrada: reserva para el pico de arranque de los motores. [supuesto: su efecto no se midió]
- Tierra en estrella: la corriente de relés, bombas y buzzer no pasa por el GND de los sensores. Antes, la referencia del LM35 se desplazaba hasta 0.10–0.11 V con los relés encendidos. [medido] Los dos rieles se unen solo en el ★, en la entrada del cargador.

### ESP32

| # | Elemento | Pin | Conecta a |
|---|---|---|---|
| 3 | ESP32 | VIN | Riel de 5 V **solo con el USB desconectado** |
| 4 | ESP32 | GND | Riel GND de señal |

**Por qué:**
- VIN y USB a la vez conectan dos fuentes en paralelo. [supuesto: práctica habitual]
- El GND del ESP32 va en el riel de señal porque es la referencia del ADC: tiene que ser el mismo punto que el GND del LM35. [medido: desplazamiento de GND, tarea 11e]

### LM35DZ (temperatura) con amortiguador

| # | Elemento | Pin | Conecta a |
|---|---|---|---|
| 5 | LM35 | VCC | Riel de 5 V |
| 6 | LM35 | GND | Riel GND de señal |
| 7 | LM35 | OUT | GPIO34, con el LM35 pinchado junto al pin y el cable de OUT lo más corto posible |
| 8 | Resistencia 67 Ω | Pata 1 | OUT del LM35 (misma fila) |
| 9 | Resistencia 67 Ω | Pata 2 | Fila libre, junto al capacitor de 1 µF |
| 10 | Capacitor 1 µF (105) | Otra pata | Riel GND de señal, junto al LM35 |
| 11 | Cable UTP | Hilos sobrantes | Solo en el montaje final |

**Por qué:**
- 5 V y no 3.3 V: el LM35 pide de 4 a 30 V. [hoja TI] Su salida es de 10 mV/°C, no depende de la alimentación, y a 100 °C da 1.0 V: segura para el pin. [hoja TI]
- GPIO34 está en el **ADC1**; según la documentación de Espressif, el ADC2 no se puede usar con el WiFi encendido. [supuesto: no verificado en esta sesión]
- OUT corto: con 30 cm de cable había saltos de hasta 20 °C, y junto al pin menos de 2 °C. [medido]
- Amortiguador de 67 Ω + 1 µF de OUT a GND: el LM35 solo admite 50 pF de carga, y la figura 13 de TI usa R-C en serie (75 Ω + 1 µF) para cables largos. **No** se pone un capacitor directo en OUT. [hoja TI] El valor de 67 Ω es dato del usuario; TI usa 75 Ω. [supuesto: la diferencia no se evaluó]
- UTP trenzado (OUT con GND) para el montaje final con el LM35 lejos. [hoja TI]

### MQ-7 (gas)

| # | Elemento | Pin | Conecta a |
|---|---|---|---|
| 12 | MQ-7 | VCC | Riel de 5 V |
| 13 | MQ-7 | GND | **Cable propio** hasta el punto estrella ★ |
| 14 | MQ-7 | AOUT | GPIO35 |

**Por qué:**
- El calentador es de 33 Ω ±5 %, unos 152 mA a 5 V. [hoja Hanwei] Es una corriente grande y constante: por eso su GND va con cable propio al ★ y no comparte camino con el GND de señal.
- GPIO35 también está en el ADC1, por el mismo motivo.
- ⚠️ AOUT sale directo del sensor y puede subir hacia 5 V; el pin admite unos 3.3 V. Se vio hasta 1.13 V, sin multímetro. Si pasa de 3.3 V hace falta un divisor 10k/20k (tarea 6). [medido parcial]

### Buzzer con transistor

| # | Elemento | Pin | Conecta a |
|---|---|---|---|
| 15 | Buzzer | (+) | Riel de 5 V |
| 16 | Buzzer | (−) | Colector del transistor |
| 17 | Transistor NPN (2N2222) | Emisor | Riel GND de potencia |
| 18 | Transistor NPN | Base | Resistencia de 1 kΩ |
| 19 | Resistencia 1 kΩ | Otro extremo | GPIO32 |

**Por qué:**
- El GPIO solo da la señal y el transistor conmuta la corriente del buzzer desde los 5 V. La resistencia de base limita la corriente del pin. [supuesto: el límite exacto de corriente del GPIO no se verificó en la hoja de Espressif]
- El emisor va al GND de potencia para que la corriente del buzzer no pase por el GND de los sensores. [medido: el buzzer no altera la temperatura]

### Relés y bombas (con diodos soldados)

| # | Elemento | Pin | Conecta a |
|---|---|---|---|
| 20 | Módulo de 2 relés | VCC | Riel de 5 V |
| 21 | Módulo de 2 relés | GND | Riel GND de potencia |
| 22 | Módulo de 2 relés | IN1 | GPIO25 (bomba 1) |
| 23 | Módulo de 2 relés | IN2 | GPIO26 (bomba 2) |
| 24 | Bomba 1 | (+) | COM del relé 1 |
| 25 | Bomba 1 | (−) | Riel GND de potencia |
| 26 | Relé 1 | NO | Riel de 5 V, cable directo a la fuente |
| 27 | Bomba 2 | (+) | COM del relé 2 |
| 28 | Bomba 2 | (−) | Riel GND de potencia |
| 29 | Relé 2 | NO | Riel de 5 V, cable directo a la fuente |
| 30 | Diodo 1N4007 (bomba 1) | Con franja (cátodo) | (+) de la bomba 1 (soldado en su borne) |
| 31 | Diodo 1N4007 (bomba 1) | Sin franja (ánodo) | (−) de la bomba 1 (soldado en su borne) |
| 32 | Diodo 1N4007 (bomba 2) | Con franja (cátodo) | (+) de la bomba 2 (soldado en su borne) |
| 33 | Diodo 1N4007 (bomba 2) | Sin franja (ánodo) | (−) de la bomba 2 (soldado en su borne) |

**Por qué:**
- El ESP32 no puede alimentar un motor: el relé lo aísla. El módulo tiene optoacopladores, jumper JD-VCC y diodos en las bobinas. [medido: inventario, foto] Cada bobina SRD-05VDC-SL-C consume 71.4 mA a 5 V. [hoja Songle]
- El módulo se activa con nivel bajo: el código **enciende** con `LOW` + `OUTPUT` y **apaga** con `INPUT`, para no dejar el pin forzado. [código; falta confirmar el apagado con `INPUT`, tarea 12]
- Contacto **NO** (normalmente abierto): si el ESP32 se apaga o reinicia, la bomba queda apagada. [supuesto: práctica habitual]
- Diodo en paralelo con cada bomba, con la franja hacia el (+): absorbe el pico de voltaje del motor al cortarse, que daña contactos y mete ruido. Soldado en los bornes queda más cerca de la fuente del pico que en la protoboard. [supuesto: práctica habitual con motores DC]
- Las bombas tienen su GND en el riel de potencia. Medido: con las bombas encendidas, el LM35 baja ≈ 5 mV de promedio y aparecen caídas sueltas, que el firmware filtra. [medido]

### Pines del ESP32 que no se usan

- **D27 dañado:** no usar. [medido]
- El resto queda libre.

> **Actualización 2026-12-02 (v5):** TLS con certificado validado, firma HMAC por envío, bombas 2 min / 1 min de descanso, estado de calor guardado, autoprueba, 16 pruebas automáticas, límite de intentos del PIN, cabeceras estrictas y aviso "sin conexión" por Telegram. **Aplicado en el código, sin probar** (tareas V1–V9 de `tareas.md`). Detalle: `contexto proyecto/SEGURIDAD_Y_ESTANDARES.md`, secciones 5 y 6. Lo de abajo describe la v4 y sigue vigente salvo esos cambios.

## 3. Firmware (`ESP32/detector/detector.ino`)

El título del Serial debe decir: `Detector v4 · 2026-11-19 (mediana + 3 lecturas + descarte HTTP 400 + falla en piso ADC + antirrebote falla)`.

| Función | Valor | Estado |
|---|---|---|
| Temperatura | `mV / 10` (antes daba el 80.6 % del real) | [medido] |
| Gas | `mV / 1000`, alarma > 0.60 V, se apaga < 0.45 V | Probado con encendedor. [medido] |
| Mediana de 5 lecturas | 2 ms entre lecturas | Filtra caídas de una muestra; **no** las de más de ~8 ms. [medido] |
| Calor con 3 lecturas seguidas | Enciende > 45 °C, apaga < 43 °C | Verificado en placa. [medido] |
| Falla del LM35 | 3 lecturas seguidas ≤ 14.5 °C, < 1 o > 125 (antirrebote) | **Solo compilado.** [código] |
| Temperatura enviada con falla | Limitada a 1..125 °C | **Solo compilado.** El primer registro puede ir con 125 y sin falla. [código] |
| Registro rechazado por la base (HTTP 400) | Se descarta y siguen los demás | Probado: la base volvió a recibir datos. [medido] |
| MQ-7 desconectado | **No se detecta** (el ADC no baja de 0.14 V) | Límite conocido. [código] |
| Control de agua | Desactivado (`CAUDAL_ML_POR_S = 0`) | **Bombas sin tope de tiempo.** [código] |

Compila con arduino-cli (`esp32:esp32:esp32`, núcleo 3.3.4). Compilar no prueba que funcione.

## 4. Web y nube

| Parte | Estado |
|---|---|
| Supabase v4 | Aplicada y verificada (RLS en 5 tablas, `anon` solo con 3 RPC, 2 tareas cron). **Esquema congelado.** |
| Web (`app.js`) | Nuevo aviso si la base no guarda datos hace más de 30 s. **Sin probar en el navegador ni desplegar.** |
| Vercel | No se confirmó que publique la última versión (tarea 4). |
| Keepalive de GitHub | `URL_APP` sin definir: no corre (tarea 5). |
| Datos anteriores al 2026-11-19 | Escala vieja (× 0.806), sin marca en la base. |

## 5. Puntos críticos

1. 🔴 **Bombas sin tope**: sin límite de agua ni de tiempo, y con falla del LM35 siguen encendidas. Decisiones 14–16 pendientes.
2. 🔴 **GPIO35 en riesgo**: falta medir el AO del MQ-7 en el pico de gas (tarea 6).
3. 🔴 **LM35 posiblemente dañado** por la llama: compararlo con un termómetro.
4. 🔴 **Causa raíz de las lecturas falsas sin resolver**: hubo 197 y 314.5 °C. Posible contacto flojo. El firmware tapa los síntomas.
5. 🟠 **Alimentación sin medir**: corriente de las bombas y voltaje del riel con las dos encendidas (tarea 13).
6. 🟠 **Buzzer** con pitidos sin estado activo.
7. 🟠 **Sin probar en placa**: falla y antirrebote, temperatura limitada, aviso de la web, relé con `INPUT`, pruebas 24 a 32.
8. 🟡 **Reinicio durante un incendio**: ~3 s para volver a encender y 60 s sin vigilar el gas.
9. 🟡 **No es una alarma de CO certificada**: el umbral está calibrado con butano.
10. 🟡 **Seguridad informática aceptada**: TLS sin validar el certificado, canal en vivo público, PIN que se puede probar en paralelo.

## 6. Próximos pasos (en orden)

1. Subir `detector.ino`, revisar el título y **desconectar el OUT del LM35** → a los ~3 s `falla=1`, 2 pitidos por segundo, alerta en la web y Telegram. Al reconectar, se normaliza en ~3 s.
2. LM35 contra un termómetro de referencia.
3. Multímetro en el AO del MQ-7 con gas.
4. Corriente de cada bomba y voltaje del riel.
5. Revisar la zona del buzzer y el transistor.
6. Relé apagado con `INPUT`.
7. Prueba de 30 min y el resto de la fase 5 de `tareas.md`.
8. Decidir: tope de las bombas (14–16) y ambiente real (¿baja de 14.5 °C?).
9. Desplegar: commit (con revisión de `git status`), verificar Vercel y definir `URL_APP`.

## 7. Repositorio

- **12 archivos modificados y 3 nuevos sin commit** (este archivo, `ESP32/armado_detector.html` y `contexto_detector.txt`).
- `contexto_detector.txt` es la conversación exportada: decidir si se sube o se agrega a `.gitignore` antes del commit.
- `.gitignore` cubre `secrets.h`, `.env*`, `*.rar`, `*.zip`, `*.7z`, `ESP32/proteus/` y `respaldos/`. Revisado el 2026-11-19: sin secretos ni comprimidos pendientes.
- **Antes de cada commit:** `git status --short` y `git diff --cached --name-only` (tarea 21).
