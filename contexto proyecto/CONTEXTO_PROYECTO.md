# Contexto del proyecto: Detector de Gas y Temperatura (ESP32)

> Este archivo da contexto a una IA o asistente sobre el estado del proyecto.
> Las credenciales se muestran como marcadores `<...>`. Los valores reales están **solo** en `ESP32/detector/secrets.h`, `.env.local` y las variables de entorno de Vercel, todos fuera de git.
> Última actualización: 2026-11-16 (base de datos v4, verificada el 2026-11-16).
> **2026-12-02 · v5 (en código, sin probar):** `supabase/migracion_v5.sql` (excepción aprobada a la base congelada), firmware con `certificados.h` (TLS validado) y `logica.h` (lógica probada por `buscar_pin.ino`), firma HMAC (`HMAC_KEY` en `secrets.h`), bombas 2/1 min, estilos en `styles.css`. Detalle y pasos: [`SEGURIDAD_Y_ESTANDARES.md`](SEGURIDAD_Y_ESTANDARES.md).
> Estado e historial: [`ESTADO_Y_HISTORIAL.md`](ESTADO_Y_HISTORIAL.md). Tareas pendientes: [`../tareas.md`](../tareas.md).
> Ver también: [`PLAN_CONTINGENCIAS.md`](PLAN_CONTINGENCIAS.md).

## 1. Qué es

Es un sistema IoT de demostración que **simula un sistema real de seguridad**: debe contemplar todo lo que puede fallar.

1. Mide la **temperatura** (LM35) y el **gas CO** (MQ-7) con un ESP32.
2. Actúa en el lugar, **con o sin internet**:
   - **Gas** → buzzer continuo.
   - **Calor** → 2 bombas de agua (relé de 2 canales) con un **depósito limitado**. Al agotarse el agua, las bombas se bloquean.
   - **Falla de sensor** → pitidos cortos.
   - **Sin agua** → pitido largo y alterno.
3. Guarda las lecturas en **Supabase** mediante una RPC autenticada con el token del dispositivo.
4. Avisa por **Telegram** cuando ocurre un evento (alerta y normalización).
5. Muestra el estado en una **web en Vercel**, que lee mediante funciones del servidor; ninguna key llega al navegador. La web permite **reiniciar el ESP32** con un PIN después de recargar el depósito.

## 2. Arquitectura (v3)

```
┌─────────────┐  RPC registrar_lectura (token)   ┌──────────────────── Supabase ────────────────────┐
│   ESP32     │ ───────────────────────────────▶ │ registros ─trigger─▶ alertas ─trigger─▶ Telegram  │
│ core1: alarma│ ◀── RPC obtener/confirmar_comando│ comandos   dispositivos   (pg_net + Vault)        │
│ core0: red  │                                   │ pg_cron: retención diaria + control de espacio    │
└─────────────┘                                   └───────────────▲──────────────────────────────────┘
                                                                  │ secret key (solo en el servidor)
┌─────────────┐   GET /api/estado  · POST /api/comando  ┌─────────┴────────┐
│ Navegador   │ ───────────────────────────────────────▶│ Vercel Functions │
└─────────────┘   (sin keys)                            └──────────────────┘
GitHub Actions (keepalive cada 3 días) ──▶ /api/estado ──▶ evita que Supabase se pause
```

**Permisos:**
- La key **publishable** del ESP32 (rol `anon`) **solo** puede ejecutar 3 RPC: `registrar_lectura`, `obtener_comando` y `confirmar_comando`. No tiene acceso directo a ninguna tabla.
- La **secret key** solo existe en Vercel y en `.env.local`. Con ella, `/api/estado` lee y `/api/comando` inserta comandos.
- Firebase se usó en V1 y **ya no se usa**.

## 3. Estructura de carpetas

```
Detector/
├── index.html                 # Dashboard: temperatura, gas, agua/bombas, alertas, botón de reinicio
├── app.js                     # Valores en vivo (Realtime, 1 s) + /api/estado (2 s, o 5 s con el canal en vivo) y /api/comando
├── api/
│   ├── _supabase.js           # Utilidades compartidas (no es un endpoint)
│   ├── estado.js              # GET: última lectura y 5 alertas
│   └── comando.js             # POST {pin}: ordena reiniciar el ESP32
├── vercel.json                # Encabezados de seguridad (CSP, etc.)
├── .env.example               # Plantilla de variables (versionada)
├── .env.local                 # Valores reales (IGNORADO)
├── .gitignore                 # .env, .env*.local, secrets.h, *.rar/*.zip/*.7z, ESP32/proteus/, respaldos/, .vercel
├── .github/workflows/keepalive.yml
├── ESP32/
│   ├── detector/
│   │   ├── detector.ino       # Firmware v4 (el título del Monitor Serie dice "Detector v4 · fecha (cambios)")
│   │   ├── secrets.example.h  # Plantilla de credenciales
│   │   └── secrets.h          # Credenciales reales (IGNORADO)
│   ├── buscar_pin/
│   │   └── buscar_pin.ino     # Sketch para TODAS las pruebas de hardware (hoy: prueba del LM35)
│   └── conexiones_esp32_gas.xlsx
├── supabase/
│   ├── migracion_v2.sql       # Ya aplicada
│   ├── migracion_v3.sql       # Seguridad, eventos, Telegram, comandos, retención (aplicada)
│   ├── migracion_v4.sql       # Normalización (aplicada y verificada el 2026-11-16)
│   ├── configuracion_manual.sql  # Token del dispositivo, Telegram, pruebas
│   └── respaldo.ps1           # pg_dump con rotación (8 respaldos)
├── tareas.md                  # Tareas pendientes, cada una con su prueba
├── por_hacer.md               # Supuestos del asistente y puntos críticos
└── contexto proyecto/
    ├── CONTEXTO_PROYECTO.md   # Este archivo
    ├── ESTADO_Y_HISTORIAL.md  # Estado actual, decisiones e historial
    ├── PLAN_CONTINGENCIAS.md
    └── GUIA_PUESTA_EN_MARCHA.md  # Pasos de instalación en orden
```

Repositorio: GitHub `jhodacaceres/Detector`, rama `main`. Cada push a GitHub publica automáticamente en Vercel.

## 4. Hardware

| Componente | Detalle |
|---|---|
| ESP32 | Con WiFi de 2.4 GHz. ADC1: GPIO34 y GPIO35, que funcionan con el WiFi activo |
| LM35 | Temperatura, 10 mV/°C, alimentado desde **VIN** (la hoja de datos pide de 4 a 30 V; **no** usar 3V3). Su salida nunca supera 1.5 V. Rango según la variante (hoja de datos): LM35 metálico −55 a 150 °C; en plástico TO-92 solo LM35C/CA (−40 a 110 °C) o LM35D (desde 0 °C, ~100 °C). **Variante en uso: LM35DZ (0 a ~100 °C)**, confirmada por el usuario el 2026-11-17. Con la fórmula del proyecto, 100 °C reales se leen como ~81. **El cable de OUT capta ruido** (comprobado el 2026-11-16: con 30 cm la lectura saltaba hasta 20 °C en 10 s; junto al GPIO34, menos de 2 °C) |
| MQ-7 | Módulo con R1–R4 y C2–C3, AOUT a GPIO35, alimentado a 5 V |
| Relé | Módulo de 2 canales **SRD-05VDC-SL-C**, VCC a 5 V, activo en LOW |
| Bombas | 2 bombas de agua de 5 V conectadas a COM/NO de cada relé |
| Depósito | **500 ml** como referencia mínima; en un caso real la capacidad la define el usuario |
| Buzzer | Mediante transistor NPN y resistor de 1 kΩ en GPIO32 |
| Fuente | **Cargador de pared de 5 V y 0.7 A** (confirmado el 2026-11-17; la planilla de conexiones dice "2 A o más", que no se cumple: se comprará uno de 2 A o más) (cable USB adaptado) al riel de 5 V y GND común. El ESP32 además va por USB a la PC para el Monitor Serie. **Un puerto USB de PC no alcanza para las bombas** (entrega 500–900 mA): el ESP32 se reinicia al arrancarlas |
| Capacitores | **470 µF** junto a la entrada del cargador, − en el punto estrella (pico de arranque de las bombas) · **1 µF** cerámico + 67 Ω de OUT del LM35 a GND (amortiguador, hoja de TI). **2026-11-19: el usuario quitó los dos de 100 µF (relé y buzzer) y el de 47 µF (LM35)**: nunca se midió su efecto y no había dato que los respaldara; las pruebas posteriores mostraron que buzzer y bobinas de relé no afectan la lectura |
| Diodos flyback | Hasta el 2026-11-16 eran riesgo aceptado (no se disponía de ellos). **Ahora se compran:** un 1N4007 (sirve 1N4001–1N4007) en paralelo con cada bomba, franja al +. Mientras no estén, los picos de las bombas pueden dañar pines del ESP32 o los contactos del relé |
| Pendiente: LM35 a distancia | En el montaje final el LM35 va lejos del ESP32, cerca del fuego. Según la hoja de datos de TI (SNIS159H, 8.1.1), el LM35 solo soporta 50 pF de carga: usar cable de **par trenzado** (OUT con GND), un **amortiguador R-C de 75 Ω en serie con 1 µF** de OUT a GND junto al sensor y el cable lejos de relés y bombas. **No** poner un capacitor directo entre OUT y GND (corrige la indicación anterior de 100 nF). Nunca dentro de la llama |

### Pines

| GPIO | Uso | Lógica |
|---|---|---|
| 34 | LM35 | Analógico |
| 35 | MQ-7 AOUT | Analógico |
| 25 | Relé IN1 → bomba 1 | **Encender:** `OUTPUT` + `LOW`. **Apagar:** `INPUT` (alta impedancia) |
| 26 | Relé IN2 → bomba 2 | Igual que el GPIO25 |
| 32 | Buzzer | `HIGH` = suena. **El GPIO27 de esta placa está dañado** (no baja a 0 V, el buzzer sonaba siempre): no usarlo |

La tabla completa de conexiones está en `ESP32/conexiones_esp32_gas.xlsx` (36 conexiones desde el 2026-11-19: tierra en estrella, sin los capacitores de 100 µF y 47 µF, diodos de las bombas, cable UTP y amortiguador del LM35).

**¿Por qué el relé se apaga con `INPUT`?** El módulo funciona a 5 V y el ESP32 entrega solo 3.3 V en HIGH, lo que a veces no alcanza para apagarlo. En alta impedancia no circula corriente y el relé se apaga con seguridad. Además, al arrancar los pines ya son entradas, así que las bombas empiezan apagadas. Si un módulo se encendiera con `INPUT`, se cambia `APAGAR_RELE_CON_INPUT = false`.

## 5. Firmware (`ESP32/detector/detector.ino`)

### Fórmulas en uso (no modificar sin acordarlo)

```cpp
temp      = analogReadMilliVolts(34) / 10.0;                                          // °C (desde 2026-11-19)
valor_mq7 = (analogReadMilliVolts(35) / 1000.0) * FACTOR_DIVISOR_MQ7;               // V (desde 2026-11-19)
```

- `analogReadMilliVolts()` ya devuelve milivoltios calibrados con los datos de fábrica del chip. Esos datos se graban una sola vez en la memoria **eFuse** del ESP32.
- La escala `3.3/4095` corresponde a `analogRead()` (valor crudo de 0 a 4095). Al aplicarla sobre milivoltios, **los valores salen al 80.6 % de los reales**.
- **2026-11-19: la temperatura se corrigió a `mV / 10`** por pedido del usuario (LM35 = 10 mV/°C, hoja de datos TI SNIS159H). Desde ahí `TEMP_ON = 45` significa 45 °C reales (antes ≈ 56 °C reales). Los datos de temperatura guardados antes de esa fecha en Supabase están en la escala vieja (× 0.806).
- **2026-11-19: el gas también se corrigió a `mV / 1000`** (voltios reales en el pin, aprobado por el usuario). Umbrales elegidos por el usuario el mismo día con lecturas limpias (reposo 0.14 V; encendedor 0.94–1.13 V): **`GAS_ON = 0.60`, `GAS_OFF = 0.45`**. Es un umbral de **demostración con encendedor**, no equivale a ppm de CO (sensor sin calibrar). Falta confirmar el pico con el multímetro (tarea 6). Los datos de gas anteriores están en la escala vieja (× 0.806).
- `FACTOR_DIVISOR_MQ7 = 1.0`. Si se agrega un divisor de 10k/20k, pasa a `1.5`.
- **Historia:** V1 (commit `6cbd540`) usaba `temp = (mV − 78.05)/8.627` y el gas como Rs/R0 con `R0 = 1655` (`gas = ratio < 10`). Ya no se usa.

### Umbrales (con histéresis, para que el relé no oscile)

| Señal | Activa | Desactiva |
|---|---|---|
| Calor (bombas) | `temp > 45` en **3 lecturas seguidas** (desde 2026-11-19) | `temp < 43` en 3 lecturas seguidas |
| Gas (buzzer) | `valor_mq7 > 0.60` | `valor_mq7 < 0.45` |
| Falla de sensor (2 pitidos/s) | 3 lecturas seguidas con `temp ≤ 14.5` (piso del ADC), `< 1` o `> 125` (antirrebote desde 2026-11-19) | 3 lecturas seguidas válidas |

Con falla del LM35, la temperatura se envía a la base **limitada a 1..125** (la base rechaza fuera de −50..300). Un MQ-7 desconectado **no se detecta** por software: se revisa con la prueba del encendedor.

### Estados y comportamiento

| Estado | Condición | Acción |
|---|---|---|
| Precalentamiento | Primeros 60 s tras arrancar | El gas no se evalúa; la temperatura sí |
| Falla de sensor | `temp < 1` o `temp > 125`; `gas < 0.01` (después del precalentamiento) | 2 pitidos cortos por segundo y alerta. **Si falla el LM35 con las bombas encendidas, siguen encendidas** (un incendio puede quemar el sensor) |
| Sin agua | Contador ≤ `RESERVA_ML` | Bombas bloqueadas aunque siga el calor, pitido largo alterno y alerta |

**Prioridad del buzzer:** gas (continuo) > falla > sin agua.

### Control de agua (estimado, no hay sensor de nivel)

- `CAPACIDAD_ML = 500` y `RESERVA_ML = 50`.
- **`CAUDAL_ML_POR_S = 0` = SIN CALIBRAR (estado actual).** El caudal no se ha medido y **no se asume ningún valor**. Mientras sea 0:
  - **Firmware:** no descuenta agua ni bloquea las bombas (funcionan mientras haya calor), envía `agua_ml = null` y avisa en el Monitor Serie.
  - **Web:** muestra "Caudal SIN CALIBRAR" y la franja pide **vigilar el depósito a la vista**.
  - **Riesgo activo:** las bombas pueden trabajar en seco.
- **Para calibrarlo:** una bomba llena un vaso durante 10 s; `caudal = ml ÷ 10`. Se pone ese valor en el firmware y se vuelve a subir. El control se activa solo: `agua -= bombas × caudal × dt` y el bloqueo ocurre al llegar a `RESERVA_ML`.
- Al arrancar se asume el **depósito lleno**. Para recargar: llenar el depósito y reiniciar desde la web (con PIN) o con el botón EN de la placa.

### Red y robustez

- **El control local nunca depende de la red.**
  - El `loop`, en el core 1, lee y actúa cada 1 s.
  - La tarea `tareaRed`, en el core 0, envía los datos.
  - No hay `while` bloqueante esperando el WiFi.
- **Envío:**
  - Cada 5 s, la última lectura (`xQueueOverwrite`).
  - En cada cambio de `calor`, `gas`, `falla` o `sin_agua`, un **evento** en un buffer de 50 que se conserva sin red y se envía al volver.
- **Hora:** las lecturas recientes (15 s o menos) usan la **hora de Supabase**. Solo los eventos que esperaron sin red envían `p_fecha`, calculada con el reloj NTP del ESP32 menos su antigüedad. Se observó que el reloj del ESP32 se desfasaba unos 54 s.
- **Conexión nueva en cada envío** (`setReuse(false)` + `stop()`): reutilizar la conexión TLS provocó que la tarea de red se trabara (2026-11-13).
- **Errores:** reintentos con espera creciente de 5 s a 60 s; reconexión forzada del WiFi cada 30 s; timeouts de HTTP de 3 s y de TLS de 5 s.
- **Vigilante de la red** (en el `loop`, porque una tarea trabada no puede vigilarse a sí misma):
  - La tarea de red actualiza una "señal de vida" (`latidoRed`).
  - Si pasan 60 s sin señal, fuerza una reconexión WiFi; a los 180 s, reinicia el ESP32.
  - Si Supabase falla, la tarea sigue viva reintentando y **no** se reinicia nada.
  - Cada minuto el Monitor Serie muestra `[Red] OK · último dato guardado hace X s`.
- **Watchdog** de 10 s en el `loop`. Al arrancar se imprime el motivo del reinicio: watchdog, brownout, comando remoto, etc.
- **Valores en vivo cada 1 s** (tarea `tareaVivo`, core 0; librería **WebSockets 2.7.2** de Markus Sattler):
  - Mantiene abierto un WebSocket con **Supabase Realtime** (canal `realtime:detector`, broadcast público, latido cada 25 s).
  - La web envía `mirando` cada 10 s mientras la pestaña está visible. El ESP32 transmite `lectura` cada 1 s **solo si recibió `mirando` en los últimos 30 s**; si no, pausa.
  - **No se guarda en la base**: el historial y las alertas siguen saliendo de los envíos cada 5 s.
  - Motivo del diseño: el plan gratuito incluye 2 millones de mensajes Realtime al mes y cada broadcast cuenta 1 al enviarse más 1 por cada pantalla que lo recibe. Transmitir siempre (24 h) serían 2.6 millones al mes; así se gastan unos 2 mensajes por segundo **solo con la web abierta** (≈ 270 h de pantalla abierta al mes).
  - El vigilante también controla su señal de vida (`latidoVivo`), con las mismas reglas de 60 s y 180 s.
  - Monitor Serie: `[Vivo] Canal en vivo listo`, `[Vivo] Alguien mira la web: enviando cada 1 s`, `[Vivo] Nadie mira la web: transmisión en pausa`.
- **Comandos remotos:** cada unos 5 s llama a `obtener_comando`. Si hay un `reiniciar` con menos de 2 minutos de antigüedad, lo confirma y ejecuta `ESP.restart()`.
- `client.setInsecure()`: HTTPS sin validar el certificado (limitación conocida del prototipo).

### Credenciales (`secrets.h`, ignorado por git)

`WIFI_SSID`, `WIFI_PASS`, `SUPABASE_URL`, `SUPABASE_KEY` (`sb_publishable_...`) y `DEVICE_TOKEN`.

## 6. Supabase

### Tablas

| Tabla | Contenido | Acceso de `anon` |
|---|---|---|
| `dispositivos` | `id`, `nombre`, `token_hash` (SHA-256), `activo`, `ultimo_envio`, `capacidad_ml`, `caudal_ml_por_s`, `reserva_ml`, `num_bombas` | Ninguno |
| `registros` | `id_registro`, `fecha` (timestamptz, `now()`), `fecha_bolivia` (generada), `lectura_temperatura`, `lectura_gas`, `calor`, `gas`, `falla`, `sin_agua`, `precalentando`, `agua_ml`, `id_dispositivo` (FK) | Ninguno |
| `alertas` | `id_alertas`, `id_registro` (FK `on delete set null`), `fecha`, `fecha_bolivia`, `tipo` (`gas`/`calor`/`falla`/`sin_agua`), `lectura_temperatura`, `lectura_gas`, `notificada` | Ninguno |
| `comandos` | `id`, `id_dispositivo` (FK; null = todos), `comando` (`reiniciar`), `creado`, `ejecutado` | Ninguno |
| `registros_resumen` | `id`, `hora`, `id_dispositivo` (FK), promedio, mínimo y máximo de temperatura y gas, conteos de estados. Único por (hora, dispositivo) | Ninguno |

### Modelo y normalización (v4)

```
dispositivos 1 ──< registros 1 ──< alertas
     │ 1
     ├──< comandos
     └──< registros_resumen
```

- **3FN:**
  - La configuración del depósito (capacidad, caudal, reserva, bombas) depende del **dispositivo**, así que está en `dispositivos` y no se repite en cada lectura.
  - La autonomía es un **dato derivado**: no se guarda, la calcula `/api/estado`.
- **Desnormalización intencional:** `alertas` copia `fecha`, `lectura_temperatura` y `lectura_gas` como una "foto" del momento. A los 90 días el registro se borra (`id_registro` queda en null), pero la alerta se conserva completa.
- **Derivado seguro:** `fecha_bolivia` es una columna generada, así que la base la mantiene siempre coherente.
- **No todas las tablas necesitan relacionarse:** una FK solo existe si hay una relación real. Aun así, todas las tablas actuales se relacionan con `dispositivos`.
- **Historia:** la v3 tenía `registros_archivo`, que era la misma entidad partida por antigüedad y rompía la relación alertas → registros. Se eliminó en la v4.

**Fecha:**
- `fecha` guarda el instante real (UTC).
- `fecha_bolivia` muestra la hora de La Paz en el Table Editor.
- Las filas anteriores a v2 tienen la fecha desfasada 4 horas, por el default `now() AT TIME ZONE ...` de la versión original. No se corrigen.

### Funciones

| Función | Quién la usa | Qué hace |
|---|---|---|
| `registrar_lectura(p_token, p_temperatura, p_gas, p_calor, p_alerta_gas, p_falla, p_sin_agua, p_precalentando, p_agua_ml, p_capacidad_ml, p_caudal_ml_por_s, p_reserva_ml, p_num_bombas, p_fecha)` | ESP32 (`anon`) | Valida el token y la frecuencia (1/s, HTTP 429), valida rangos, inserta la lectura y actualiza la configuración del depósito en `dispositivos` |
| `obtener_comando(p_token)` / `confirmar_comando(p_token, p_id)` | ESP32 (`anon`) | Comandos remotos |
| `crear_alerta()` (trigger en `registros`) | Interno | Alerta **solo al cambiar** un estado de false a true; aviso de "Normalizado" al volver de true a false |
| `notificar_alerta()` (trigger en `alertas`) | Interno | Envía el aviso a Telegram y marca `notificada` |
| `enviar_telegram(texto)` | Interno | `pg_net` hacia la API de Telegram; secretos en Vault; admite varios chats separados por coma |
| `mantenimiento_registros(90)` | `pg_cron` a las 03:00 de Bolivia | Resume por hora y dispositivo lo que tiene más de 90 días y luego lo borra |
| `uso_bd()` / `revisar_espacio_bd(80)` | `pg_cron` a las 08:00 de Bolivia | Avisa por Telegram si la base supera el 80 % de 500 MB |

### Retención

```
registros (90 días, detalle) ──diario 03:00──▶ registros_resumen (1 fila/hora/dispositivo, para siempre)
                              └──────────────▶ se borra
alertas: para siempre (con su "foto" de valores)
```

**Rapidez:** la web lee la última fila mediante índices (`id_registro`, `fecha`), así que el tamaño de la tabla no la hace lenta. **Espacio estimado:** unas 17 000 filas por día enviando cada 5 s y funcionando las 24 h; 90 días ≈ 200 MB de los 500 MB del plan gratuito. Si se acerca al 80 %, llega un aviso por Telegram (ver `PLAN_CONTINGENCIAS.md`, Procedimiento A).

### Orden de instalación

1. Respaldo con `supabase/respaldo.ps1`.
2. `migracion_v3.sql` y luego `migracion_v4.sql`.
3. `configuracion_manual.sql`:
   - Paso 1: token → `secrets.h`.
   - Paso 2: secretos de Telegram en Vault.
   - Paso 3: pruebas.

## 7. Web (Vercel)

- **Variables de entorno en Vercel:** `SUPABASE_URL`, `SUPABASE_SECRET_KEY`, `ADMIN_PIN` (12 caracteres o más), `IP_PEPPER` (32+ caracteres al azar) y `SUPABASE_PUBLISHABLE_KEY` (la misma key pública del ESP32; habilita los valores en vivo). Las mismas van en `.env.local` para trabajar en local.
- `GET /api/estado`:
  - Devuelve `{ ultimo, alertas[5], servidor, vivo }`. `vivo` = `{ url, key publishable }` para el canal en vivo, o `null` si falta `SUPABASE_PUBLISHABLE_KEY` (la web funciona igual, solo con lo guardado). La secret key nunca sale del servidor.
  - Lo cachea la CDN durante 2 s.
  - Sin variables configuradas o si falla Supabase, responde `503`.
- `POST /api/comando` con `{pin}`:
  - `401`: PIN incorrecto (con 1 s de espera).
  - `429`: hay un comando pendiente o pasaron menos de 30 s desde el anterior.
  - `200`: comando creado.
- **Interfaz:**
  - Franja de estado. Prioridad: sin datos > sin agua > gas > falla > calor > precalentamiento > normal.
  - Tarjetas de temperatura, gas y **bombas** (activas / en espera / bloqueadas). Desde el 2026-11-14 **no se muestra el agua**: no hay un depósito fijo.
  - **En vivo:** los valores llegan cada 1 s por el canal Realtime (protocolo Phoenix escrito a mano en `app.js`, sin librerías). El pie dice "En vivo · hora". Si el canal no llega en 3 s, se vuelve a mostrar lo guardado ("Última lectura guardada").
  - Últimas alertas.
  - Botón de reinicio con PIN y confirmación.
- `vercel.json`: CSP `default-src 'self'` (más `connect-src wss://*.supabase.co` para el canal en vivo), `X-Frame-Options: DENY`, `nosniff`, `no-referrer`.
- **Limitación:** `/api/estado` es público. Cualquiera puede ver el estado actual, pero no el historial ni otras tablas.
- **Limitación del canal en vivo:** es un canal público (los canales privados exigirían cambiar la base, que está congelada). Con la key publishable, alguien podría mostrar valores falsos **en la pantalla en vivo** (no en la base ni en las alertas) o enviar `mirando` falsos para gastar la cuota. Ver `PLAN_CONTINGENCIAS.md`, sección 8.

## 8. Operación

- **Keepalive:** el workflow de GitHub llama a `/api/estado` cada 3 días. Requiere la *repository variable* `URL_APP`.
- **Respaldos:** `powershell -ExecutionPolicy Bypass -File supabase\respaldo.ps1`. Necesita `pg_dump` de una versión igual o mayor a la de la base y `SUPABASE_DB_URL` en `.env.local`. Conserva los 8 más recientes.

## 9. Supuestos no verificados

| Supuesto | Cómo verificarlo |
|---|---|
| Caudal de las bombas: **no medido** (`CAUDAL_ML_POR_S = 0`, control de agua desactivado) | Medir los ml llenados en 10 s con una bomba |
| El módulo de relé se apaga con `INPUT` | Probarlo; si se enciende, `APAGAR_RELE_CON_INPUT = false` |
| AOUT del MQ-7 por debajo de 3.3 V | Medirlo con un multímetro en presencia de gas; si lo supera, usar un divisor |
| `fecha_bolivia` como columna generada | Si la migración muestra el aviso "No se pudo crear", no existe |
| La key `sb_publishable` funciona también en `Authorization: Bearer` | Funciona en la práctica (la v2 llegó hasta RLS) |
| Compilación del firmware | Compila con el arduino-cli del Arduino IDE (`esp32:esp32:esp32`, núcleo 3.3.4), verificado el 2026-11-19. Compilar no prueba que funcione: las pruebas en placa están en `tareas.md` |
| SQL de la base | v4 aplicada y verificada contra la base real (tarea 1 de `tareas.md`). Esquema congelado |

## 10. Historial

- **V1** (commit `6cbd540`): ESP32 → Firebase (PUT de `temp`, `ratio`, `gas`, `calor`); la web leía Firebase y guardaba en Supabase.
- **V2:** el ESP32 escribía directo en `registros` con el rol `anon`; trigger de alerta por cada lectura.
- **V3** (actual): RPC con token, eventos, Telegram, agua limitada, comandos remotos, retención, proxy en Vercel y plan de contingencias.
