# Tareas: Detector de Gas y Temperatura

> Creado el 2026-11-15. Actualizado el 2026-11-19.
> Plan para eliminar los supuestos y cerrar los puntos críticos de `por_hacer.md`.
> **Regla:** una tarea solo se marca `[x]` cuando tiene su **prueba** (captura, medición anotada o salida del comando). Sin prueba, sigue abierta.
> Los números de las tareas no cambian; las tareas nuevas llevan letra (6b, 11b…).

## 📌 Estado al 2026-11-19 (resumen; el detalle sigue abajo)

**Hecho y probado en placa:** fórmulas reales (`mV/10`, `mV/1000`); umbral de gas 0.60/0.45 (encendedor → `gas=1` y buzzer); calor con 3 lecturas seguidas; la base vuelve a recibir datos tras el descarte del 400; ESP32 → relé → bomba funciona; tierra en estrella armada.

**Hecho, solo compilado (falta probar en placa):** falla por piso del ADC con antirrebote de 3 lecturas; temperatura limitada a 1..125 al enviar; aviso en la web si la base no guarda datos; título del Serial `Detector v4 · fecha`.

**v5 (2026-12-02), aplicada en el código y sin probar:** S1, S3–S6, F1–F5 y S2 con alternativa. Pruebas:
- [x] **V1.** Puesta en marcha de la v5 (`SEGURIDAD_Y_ESTANDARES.md`, sección 6). **2026-12-02:** hecha por el usuario. Primer intento con "Firma inválida" (en `HMAC_KEY` estaba el UUID que devuelve `vault.create_secret`, no la clave); corregido. Prueba: la base acepta los envíos firmados (V3).
- [x] **V2.** `buscar_pin.ino` → "16/16 PASAN". **Prueba (2026-12-02):** `16:48:45 -> === 16/16 PASAN (todo bien) ===`.
- [x] **V3.** `detector.ino` v5. **Prueba (2026-12-02, 17:01):** `AUTOPRUEBA sensores: LM35 OK (259 mV)`, `AUTOPRUEBA red: WiFi OK · hora NTP OK · TLS con certificado OK · firma aceptada`, `[Red] OK · último dato guardado hace 4 s`. ✅ S1 (certificado) y S6 (firma) funcionan con la base real. Un error suelto de `obtener_comando` (-11, tiempo de espera), se recuperó solo. Además, entre 17:01:57 y 17:02:10 hubo saltos del LM35 (55.1, 14.2, 48.1, 18.1 °C) y **los filtros evitaron falsas bombas y falsa falla** (`calor=0`, `falla=0`); causa raíz sin resolver (tarea 11e).
- [x] **V4.** WiFi apagado > 3 min → Telegram "SIN CONEXIÓN"; al volver, "reconectado". **Prueba (2026-12-02):** llegaron los dos mensajes (usuario).
- [x] **V5.** Ciclo de bombas 2/1 min, con la prueba forzada en `buscar_pin` (escribir `b`). **Prueba (2026-12-02, 17:37–17:41):** `[0 s] ENCENDIDAS` → `[120 s] DESCANSO (1 min)` → `[180 s] REANUDAN (2 min)` → fin a los 240 s con las bombas apagadas, tal como lo esperado. Dos líneas del Serial salieron con caracteres corruptos (a los 40 s y a los 150 s), sin reinicio; es el mismo síntoma de antes, sin causa conocida.
- [x] **V6.** Reiniciar con calor → bombas de nuevo. **Prueba (2026-12-02, 17:50):** con `calor=1` (62 °C) se pulsó EN → `F2: había CALOR antes del reinicio -> bombas de nuevo encendidas` y `>> Bombas ENCENDIDAS` en la primera lectura (0.8 s después del arranque), **antes de que hubiera WiFi**. El motivo del reinicio dice "encendido normal" porque el botón EN del ESP32 produce un POWERON_RESET (rst:0x1).
- [x] **V7.** 6 PIN incorrectos seguidos → el sexto recibe "Demasiados intentos". **Prueba (2026-12-02, ~20:25):** confirmado por el usuario en la web desplegada; las filas aparecieron en `intentos_pin`. Lo del hash de la IP se resolvió en V10.
- [x] **V8.** Web desplegada: sin errores de CSP en la consola; "en vivo (sin verificar)". **Prueba (2026-12-02, ~23:20):** en producción (`detector-bay-three.vercel.app`) llegan las cabeceras CSP (host exacto de Supabase), HSTS, X-Frame-Options, nosniff, Referrer-Policy y Permissions-Policy (revisado con curl); estilos cargados. El canal en vivo falló primero por dos errores de configuración del usuario: `SUPABASE_PUBLISHABLE_KEY` nunca se había puesto en Vercel (`vivo: null`) y, al ponerla, se coló un carácter extra al final (Supabase: `401 Invalid API key`). Corregido y redesplegado: WebSocket 101 y valores cada 1 s (confirmado por el usuario).
- [x] **V9.** S7 (cuentas): doble factor en Supabase, Vercel y GitHub; variables sensibles. **2026-12-02:** el usuario indicó que las 3 cuentas ya están configuradas (no lo comprobé yo). Las variables de Vercel tienen el candado (*Sensitive*), visto en su captura. El repositorio es **público**; revisé lo subido y el historial: solo valores de ejemplo, ninguna llave real.
- [ ] **V10. Endurecimiento final (2026-12-02, aplicado en código, falta desplegar y probar):** (1) la IP de los intentos fallidos se guarda con HMAC-SHA256 y la clave `IP_PEPPER` (solo en Vercel), ya no con SHA-256 simple; (2) `ADMIN_PIN` mínimo 12 caracteres (antes 8) y PIN de más de 128 caracteres rechazado; (3) cabeceras `Cross-Origin-Opener-Policy` y `Cross-Origin-Resource-Policy`. **Prueba:** crear `IP_PEPPER` en Vercel, redesplegar, 1 PIN incorrecto → "PIN incorrecto" (no "Servicio no disponible"), y el PIN correcto reinicia el ESP32. Si sale "Servicio no disponible": falta `IP_PEPPER` (o tiene menos de 32 caracteres) o `ADMIN_PIN` tiene menos de 12.
  - **Revisión externa de la base (2026-12-02, con la llave pública, solo lectura):** las 6 tablas responden 401 `42501` (sin permiso); el esquema OpenAPI exige llave secreta; la versión vieja de `registrar_lectura` sin firma ya no existe (404); `obtener_comando` con token falso → "Token inválido"; `revisar_conexion` → sin permiso. **Sin cambios necesarios en la base.**

**Pendiente del usuario (hardware), en orden:**
1. Desconectar el OUT del LM35 → a los ~3 s `falla=1`, 2 pitidos por segundo, alerta en la web y Telegram; al reconectar se normaliza en ~3 s.
2. LM35 contra un termómetro de referencia (llegó a 108 °C con llama; el LM35DZ está especificado de 0 a 100 °C).
3. Multímetro en AO del MQ-7 en el pico de gas (tarea 6; riesgo para el GPIO35 si pasa de 3.3 V).
4. Corriente de cada bomba y voltaje del riel con las dos encendidas (tarea 13: ¿alcanza el cargador de 2 A?).
5. Zona del buzzer: ¿el (−) o el colector tocan GND al mover el circuito? (pitidos sin estado activo).
6. Relé apagado con `INPUT` (tarea 12).
7. Prueba de 30 min estable (tarea 25) y el resto de la fase 5.

**Decisiones pendientes del usuario:** tope de tiempo de las bombas (14–16); ¿el ambiente real baja de 14.5 °C? (si baja, la falla por piso daría falsas fallas).

**Despliegue sin verificar:** `URL_APP` del keepalive (tarea 5), Vercel publicando la última versión (tarea 4), consulta SQL de la tarea 3.

**Límites conocidos:** un MQ-7 desconectado no se detecta por software; la mediana solo filtra perturbaciones de menos de ~8 ms; los datos de la base anteriores al 2026-11-19 están en la escala vieja (× 0.806); el umbral de gas es de demostración (butano), no ppm de CO.

---

## 🛒 Compras (previstas para el 2026-11-17)

> **2026-11-17: comprado todo excepto el cargador** (el usuario buscará uno en su casa). Resistencia conseguida: **67 Ω según el usuario** (el valor estándar más cercano es 68 Ω). Falta anotar qué LM35 se consiguió (CZ o DZ). La planilla `ESP32/conexiones_esp32_gas.xlsx` ya incluye los diodos, el cable UTP y el amortiguador. *(2026-11-19: ahora son 36 conexiones, con tierra en estrella y sin los capacitores de 100/47 µF.)*

| Componente | Cantidad | Para qué | Tarea |
|---|---|---|---|
| Diodo **1N4007** (sirve cualquiera entre 1N4001 y 1N4007) | 2 (uno por bomba) | Picos de las bombas: caídas de tensión, pines dañados (como el GPIO27) y contactos del relé | 10 |
| Resistencia de **75 Ω** | 1 (mejor 2) | Amortiguador R-C del LM35 para el cable largo (hoja de datos de TI, figura 13) | 11 |
| Capacitor **de 1 µF cerámico o de poliéster** (no electrolítico) | 1 (mejor 2) | El mismo amortiguador, en serie con la de 75 Ω | 11 |
| **Cable de red UTP** (par trenzado) | El largo de la distancia ESP32 → LM35 | Par trenzado para OUT + GND | 11 |
| **LM35 de repuesto** | 1 | Va cerca del fuego y puede dañarse. Ver la variante en la tarea 11c | 11d |
| **Cargador de 5 V y 3 A** (5 V fijos, no "carga rápida") | 1 | **El actual es de 5 V y 0.7 A** (confirmado por el usuario el 2026-11-17). Se eligen 3 A con margen porque el consumo de las bombas **no se pudo medir** | 13 |
## 📏 Cuando haya multímetro

| Medición | Para qué | Tarea |
|---|---|---|
| **VIN–GND** del ESP32, con el LM35 conectado | El LM35 necesita **mínimo 4 V** (hoja de datos) | 6b |
| **OUT–GND** del LM35 mientras corre `buscar_pin.ino` | Si el multímetro está estable y el Serie salta: ruido en el cable o en el ESP32. Si el multímetro también salta: sensor o alimentación | 6c |
| **AO–GND** del MQ-7, caliente y con gas | Saber si pasa de 3.3 V | 6 |

---

## Fase 0: Inventario de componentes (agregado el 2026-11-17)

> Motivo: la documentación daba por hecho un cargador de "2 A o más" y el real es de 0.7 A. Nadie había verificado los datos de cada componente.
> Para cada uno: **foto de la inscripción o etiqueta** (o el dato escrito). Con eso, el asistente revisa la hoja de datos de ese modelo exacto antes de dar por bueno nada.

| # | Componente | Qué hace falta | Dato |
|---|---|---|---|
| 0.1 | Cargador de pared | Foto de la etiqueta (salida en V y A) | 5 V / 0.7 A ✅ (dato del usuario) |
| 0.2 | Cable USB adaptado | ¿Es grueso o delgado? ¿Cuánto mide? | `______` |
| 0.3 | ESP32 | Foto de la placa por arriba y por abajo (modelo y regulador) | 2026-11-17 (fotos): placa de **30 pines**, reverso "ESP32S", módulo **"ZY-ESP32 WiFi+BT"** (no dice ESP32-WROOM-32 de Espressif). Tiene los GPIO 34, 35, 25, 26 y 32 que usa el proyecto. **Falta:** foto del lado del conector USB (regulador y chip USB). Se comprará otro ESP32 |
| 0.4 | LM35 | Inscripción de la cápsula (LM35DZ, LM35CZ…) | **LM35DZ** (dato del usuario, 2026-11-17): rango de 0 a ~100 °C. El sensor viejo y el nuevo son **los dos DZ**. Montaje inicial: todo en la protoboard; el cable UTP queda para el montaje final |
| 0.5 | Módulo MQ-7 | Foto de la placa (modelo y si trae potenciómetro o salida DO) | 2026-11-17 (foto): módulo **keyes**, pines GND/VCC/DO/AO, potenciómetro (ajusta solo DO), comparador de 8 patas, R1 = 5R1 (5.1 Ω), R4 = 152 (1.5 kΩ), R5 = 103 (10 kΩ). AO sale directo del sensor: **puede subir hacia los 5 V** con mucho gas, así que la tarea 6 sigue siendo necesaria |
| 0.6 | Módulo de relés | Foto por ambos lados (optoacopladores, jumper JD-VCC, tipo de disparo) | 2026-11-17 (foto): ✅ **SRD-05VDC-SL-C** ×2 (contactos 10 A 30 VDC), **con 2 optoacopladores**, diodos de bobina D1/D2 y **jumper JD-VCC puesto** (las bobinas se alimentan del mismo VCC: suman consumo al cargador). Los diodos D1/D2 protegen al relé, **no** a las bombas |
| 0.7 | Bombas | Etiqueta o datos de la compra (V, mA o W) | 2026-11-17: **sin etiqueta ni caja**. Único camino: **medir la corriente** con el multímetro |
| 0.8 | Buzzer | ¿Activo o pasivo? ¿A qué tensión? Inscripción | `______` |
| 0.9 | Transistor NPN del buzzer | Inscripción (2N2222, BC547, S8050…) | **2N2222** (dato del usuario, 2026-11-19). Falta el prefijo completo: PN2222A y P2N2222A tienen las patas en orden distinto |
| 0.10 | Capacitores 470 / 100 / 100 / 47 µF | **Tensión** escrita en cada uno (por ejemplo 16 V) | ✅ (dato del usuario, 2026-11-18): **470 µF 16 V**, **100 µF 16 V** (los dos), **47 µF 50 V**. Todos superan con margen los 5 V del riel. Falta la tensión del cerámico de 1 µF (105) |
| 0.11 | Resistencia del buzzer | Colores o medición (la documentación dice 1 kΩ) | `______` |
| 0.12 | Protoboard | ¿Los rieles laterales están cortados a la mitad? | `______` |

**Mediciones con el multímetro** (se suman a las de arriba):
- [ ] Cargador **sin carga** y **con las bombas encendidas** (en el riel): `____ V` / `____ V`
  - 2026-11-18: cargador de 2 A en el riel, con el circuito conectado y **sin bombas**: **5.24 V** (multímetro del usuario, verificado que funciona).
- [ ] VIN del ESP32 con las bombas encendidas: `____ V`
- [ ] Continuidad de los rieles de la protoboard de punta a punta: `______`

---

## Fase 1: Averiguar la verdad (sin cambiar nada)

- [x] **1. ¿Está aplicada la v4 de la base?** ✅ **Cerrada el 2026-11-16.**
  - Prueba (consultas en el SQL Editor de Supabase):
    - No existe `registros_archivo`; `dispositivos` tiene `capacidad_ml`, `caudal_ml_por_s`, `reserva_ml` y `num_bombas`; `registros_resumen` tiene `id` y FK a `dispositivos`.
    - Las 9 funciones esperadas. `registrar_lectura` con 14 parámetros; `mantenimiento_registros(p_dias)` con **1** parámetro (la v3 tenía 2).
    - Triggers activos: `registros.trg_crear_alerta` y `alertas.trg_notificar_alerta`.
    - RLS activo en las 5 tablas, **0 policies** y ningún permiso de tabla para `anon` ni `authenticated` (el panel muestra "API DISABLED": es lo esperado).
    - `anon` solo ejecuta `registrar_lectura`, `obtener_comando` y `confirmar_comando`.
    - Cron: `mantenimiento-registros` (`0 7 * * *`) y `control-espacio-bd` (`0 12 * * *`).
  - ⚠️ No pulsar "Set up trigger" en Authentication → Policies: modificaría la base (esquema congelado).
- [ ] **2. Arranque del ESP32.** Abrir el Monitor Serie a 115200 baudios.
  - Quién: tú · Prueba: copia de las primeras 20 líneas del arranque **con `detector.ino`** (motivo del reinicio, banner, WiFi)
  - Visto el 2026-11-16: el banner todavía dice `=== Detector v3 ===` (tarea 19).
- [ ] **3. ¿El ESP32 guarda datos?** 🟡 **2026-11-18:** con todo armado (USB + cargador de 2 A, VIN fuera del riel), el Monitor Serie mostró `WiFi=ok` y `[Red] OK · último dato guardado hace 1 s`. Falta confirmarlo en la base con la consulta de abajo. Antes: En los logs del 2026-11-16 el detector mostraba `WiFi=sin conexión` y `[Red] Aún no se ha guardado ningún dato`. Los datos viejos de `registros` no prueban que guarde hoy.
  - Antes: confirmar que la red de `secrets.h` está disponible donde esté el ESP32 (el 2026-11-16 el usuario no estaba en su casa).
  - Quién: tú · Prueba: resultado de
    ```sql
    select id_registro, fecha_bolivia, lectura_temperatura, lectura_gas
    from registros order by id_registro desc limit 10;
    ```
    con filas de la hora actual, separadas ~5 s.
- [ ] **4. ¿Qué hay publicado en Vercel?** 🟡 **Parcial.**
  - ✅ Variables en Vercel: confirmado por el usuario el 2026-11-16 (no se revisaron una por una; se suponía que incluía `SUPABASE_PUBLISHABLE_KEY`). **Corrección 2026-12-02:** el usuario confirmó que `SUPABASE_PUBLISHABLE_KEY` nunca se puso en Vercel; `/api/estado` de producción devolvía `vivo: null` y la web no abría el canal en vivo (visto en la prueba V8).
  - ✅ Push verificado: commit `eead080 actualización` en `origin/main`, sin `secrets.h` ni `.env.local`.
  - ⏳ Falta: que Vercel publicó `eead080` y que la web carga datos **sin 503**.
- [ ] **5. Keepalive de Supabase.** Supabase gratis pausa la base tras 7 días sin uso; el workflow `.github/workflows/keepalive.yml` abre la web cada 3 días para evitarlo.
  - Pasos: GitHub → repositorio **Detector** → **Settings** → **Secrets and variables** → **Actions** → pestaña **Variables** → **New repository variable** → Name `URL_APP`, Value `https://<tu-app>.vercel.app` (sin `/` al final) → pestaña **Actions** → **Keepalive Supabase** → **Run workflow**.
  - Prueba: ✅ verde en Actions.
- [ ] **6. Voltaje del MQ-7.** Multímetro en AO–GND con el sensor caliente y gas cerca (encendedor sin llama).
  - **2026-11-19:** la fórmula del gas pasó a `mV / 1000` (V reales); ahora el Serial y el multímetro deberían coincidir. Medir con `detector.ino` y el sensor caliente (unos 5 min): reposo en aire limpio 2 min `____ V`; pico del encendedor ×3 `____ / ____ / ____ V`; multímetro en el pico `____ V`. Con esos valores, el usuario elige `GAS_ON` y `GAS_OFF` (~~1.5/1.3~~ → **0.60/0.45, aplicado y probado**). Antes llegaba a 1.5 posiblemente por el desplazamiento de GND (+0.42 V medido en la 11e); sin verificar.
  - Lecturas limpias del 2026-11-19 (V reales): reposo **0.14** (piso del ADC); picos del encendedor **1.00, 0.99, 0.94, 1.13**. Falta el multímetro en AO en el pico.
  - **Umbral aplicado (2026-11-19, OK del usuario):** `GAS_ON = 0.60`, `GAS_OFF = 0.45` en `detector.ino`. Prueba pendiente: encendedor → `gas=1` y buzzer; al retirarlo → `gas=0`.
  - Prueba: valor máximo: `______ V`
- [ ] **6b. Voltaje de VIN** (alimenta al LM35, que necesita mínimo 4 V). Medir con el ESP32 por USB de la PC y con la fuente de pared.
  - Prueba: USB PC `______ V` · fuente de pared `______ V`
- [ ] **6c. OUT del LM35 con multímetro** mientras corre `buscar_pin.ino`.
  - Prueba: valor y si es estable o salta: `__________`
- [ ] **7. Caudal de las bombas.** Llenar un vaso medidor 10 s con cada bomba y dividir los ml entre 10.
  - Prueba: bomba 1 `____ ml/s` · bomba 2 `____ ml/s`
- [ ] **8. Capacidad del depósito.**
  - Prueba: `______ ml`

## Fase 2: Hardware

- [ ] **9. Divisor del MQ-7** (solo si la tarea 6 da más de 3.3 V): divisor 10k/20k y `FACTOR_DIVISOR_MQ7 = 1.5`.
  - Prueba: nueva medición en el pin ≤ 3.3 V
- [x] **10. Diodos flyback en las bombas:** un 1N4007 en paralelo con cada bomba, con la **franja hacia el +**.
  - **2026-12-02:** diodos **soldados en los bornes** de las dos bombas. **Polaridad comprobada por el usuario** (franja hacia el +). Prueba: confirmación del usuario.
  - **Corrección del 2026-11-16:** el capacitor de 470 µF **ya está puesto** desde el 2026-11-14 (planilla de conexiones y `CONTEXTO_PROYECTO.md`); solo faltan los diodos.
  - **Cambio de decisión:** antes era "riesgo aceptado, no se ponen"; el usuario decidió comprarlos (2026-11-17).
  - Prueba: foto del montaje
- [ ] **11. Ruido del LM35 con el cable largo del montaje final.**
  - **Corrección del 2026-11-16:** la acción anterior ("capacitor de 0.1 µF directo entre OUT y GND") **estaba mal**. La hoja de datos de TI (SNIS159H, sección 8.1.1) dice que el LM35 solo soporta **50 pF** de carga sin precauciones. Para cables o cargas mayores recomienda:
    - **Figura 13 (amortiguador R-C):** 75 Ω en serie con 1 µF (o 0.2 µF), de OUT a GND. Es la que recomienda con **relés, motores o radios cerca**, que es este caso, junto con un capacitor entre VCC y GND (ya está el de 47 µF).
    - **Figura 12:** alternativa con una resistencia de 2 kΩ en serie con la salida.
    - En sus ejemplos de sensor remoto usa **par trenzado**.
  - Montaje: cable UTP con **OUT trenzado con GND**, amortiguador 75 Ω + 1 µF junto al LM35 y el cable lejos de los cables de relés y bombas.
  - Prueba: con `buscar_pin.ino` **a la distancia final**, `dif` de la ráfaga parecida a la del cable corto (18–38 mV) y salto en 10 s de 2 °C o menos.
- [x] **11a. Diagnóstico del ruido del LM35.** ✅ **Cerrada el 2026-11-16.** Prueba con `buscar_pin.ino`: solo el LM35, WiFi apagado, todo lo demás desconectado, ESP32 por USB de la PC y LM35 en VIN.

  | Montaje | `dif` de la ráfaga (1 s) | Salto en 10 s |
  |---|---|---|
  | Cables de 30 cm | 64–246 mV | 5.6–20.5 °C |
  | Cables cortos, OUT lejos del GPIO34 | 13–86 mV | 1.5–4.4 °C |
  | **OUT junto al GPIO34** | **18–38 mV** | **1.05–1.93 °C** |

  - Conclusión (comprobada): el ruido entra por **el cable de OUT**. El sensor funciona bien (~22 °C estables con la fórmula del proyecto).
  - Descartados: WiFi, bombas, relés, buzzer, MQ-7 y el conflicto ADC2/WiFi (el GPIO34 es ADC1).
  - Visto con el cable largo: el mínimo de la ráfaga chocaba en ~142 mV y no bajaba de ahí. Posible límite inferior del ADC (dato de memoria del asistente, **sin verificar** en la documentación de Espressif).
- [ ] **11b. (Opcional) VCC del LM35 desde la fuente de pared**, con GND común y el **VIN del ESP32 desconectado del riel** mientras el USB de la PC esté conectado. Sirve para saber si el USB de la PC aporta ruido.
  - Prueba: log de `buscar_pin.ino` comparado con el de la tabla de la 11a
- [ ] **11c. Proteger el LM35 del fuego:** cerca del fuego pero **nunca dentro de la llama**. Los cables dupont no están hechos para el fuego.
  - **Corrección del 2026-11-17:** el rango de −55 a 150 °C es solo del LM35 en cápsula **metálica** (TO-CAN). Según la hoja de datos, en cápsula de **plástico** (TO-92, la negra de 3 patas) solo vienen el **LM35C/CA (−40 a 110 °C)** y el **LM35D (desde 0 °C; el texto extraído se corta en "1…", el valor conocido es 100 °C)**.
  - Inscripción: **LM35DZ** (2026-11-17) → **no debe pasar de ~100 °C**.
  - *(Superado el 2026-11-19: la fórmula ahora es `mV / 10`, el umbral de 45 son 45 °C reales.)* Con la fórmula vieja (×0.806, cuenta verificada): el umbral de 45 equivale a **~56 °C reales** (dentro del rango) y 100 °C reales se leen como **~81**. El límite de falla "> 125" del firmware **nunca se alcanza** con un LM35DZ en su rango (ver la decisión 18e).
  - Prueba: foto del montaje y distancia anotada
- [ ] **11d. LM35 de repuesto** comprado y probado con `buscar_pin.ino`.
  - **2026-11-18:** el armado usa el **LM35 nuevo**. Leyó **30.7–34.8** (bajando), cuando el viejo leía ~22 el 16/11 (otro día, otro montaje). Pendiente: comparar los dos sensores en el mismo lugar y a la misma hora.
- [ ] **11e. 🟠 Lecturas falsas: síntomas mitigados por firmware, causa raíz sin resolver** *(título anterior: "Desplazamiento de GND"; lo medido fue chico, ver el supuesto 27 de `por_hacer.md`)* (2026-11-18, LM35 nuevo, bombas desconectadas del COM).
  - Evidencia: al activarse los relés (`>> Bombas ENCENDIDAS`), **la temperatura y el gas suben juntos y casi lo mismo en el pin**: temperatura de 43 a 79.9 (≈ +457 mV) y gas de 0.27 a 0.61 V (≈ +422 mV), en pocos segundos. Antes ya se había visto un salto conjunto de ≈ 50 mV en los dos (05:13:21).
  - Interpretación (sin verificar con medición): el GND de los sensores queda por encima del GND del ESP32 cuando circula corriente (bobinas de los relés y, con las bombas conectadas, mucho más). Los relés quedan **trabados encendidos**, porque la lectura falsa nunca baja de 43.
  - Armado real (foto y datos del usuario, 2026-11-18): protoboard larga; **ESP32 y entrada del − del cargador en un extremo**, **LM35 en el extremo opuesto**; rieles cortados a la mitad y unidos con cables. La corriente de los relés recorre el riel GND entre los sensores y el GND del ESP32.
  - Corrección propuesta (práctica habitual, a confirmar midiendo): LM35 y MQ-7 junto al ESP32 (como en la prueba del 16/11) y **tierra en estrella**: los GND de los relés y de las bombas van por cables propios hasta el − del cargador, sin pasar por la zona de los sensores.
  - **Medición del 2026-11-18** (prueba automática de relés en `buscar_pin.ino`, bombas desconectadas, WiFi apagado):
    - Multímetro entre el GND del ESP32 y el GND del LM35: **0–0.01 V con los relés apagados y 0.03–0.05 V encendidos**.
    - El ESP32 mide lo mismo en los ciclos estables: el LM35 sube **+7 a +48 mV** con los relés encendidos (≈ +0.5 a +4 °C). ✅ El desplazamiento de GND existe, pero en este armado es chico.
    - **Además: cortes intermitentes del LM35.** Muchas lecturas caen a 142 mV (el piso del ADC, salida en ~0 V), con los relés encendidos y apagados, a veces durante fases enteras, y una vez saltó a **1220 mV (98 °C)** y bajó en ~10 s. Indica **malos contactos** en el circuito del LM35 o en la unión de los rieles.
    - **El MQ-7 quedó fijo en 142 mV** (0.11 V) toda la prueba. Ya pasó el 14/11 y fue un mal contacto del cable (etapa 5 de `ESTADO_Y_HISTORIAL.md`).
    - **Hallazgo del usuario:** los **cables pelados del cargador (+ y −) se tocaban un poco** (cortocircuito parcial). Al separarlos, el multímetro (GND del ESP32 → GND del LM35) marcó **0.04–0.05 V con los relés apagados y 0.10–0.11 V encendidos** (≈ 9 °C de error con los relés encendidos). Pendiente: aislar con cinta y repetir.
    - Hipótesis para el salto de 0.45 V con los dos sensores juntos: una **mala unión en el riel GND** entre la mitad del ESP32 y la de los sensores. Sin verificar.
  - **Prueba del 2026-11-19 con `detector.ino`** (ya armado con tierra en estrella, bombas desconectadas, gas aplicado al MQ-7):
    - El gas **no** mueve la temperatura: con el gas en 1.16 V, la temperatura siguió estable entre 23.6 y 24.8 °C.
    - Poco después, **el LM35 se volvió inestable y siguió así con el gas ya en 0.11 V**: saltos de 11 a 55 °C de una lectura a la siguiente (1 s). Ningún objeto cambia así de temperatura en 1 s, así que la falla es eléctrica.
    - **11.44 °C = 142 mV = piso del ADC**, la misma caída de antes. 0.11 V del MQ-7 también es ese piso.
    - Las bombas se encendieron por **lecturas sueltas** (54.8 y 52.5 °C) y se apagaron en la lectura siguiente. `detector.ino` decide con **una sola lectura sin promediar** (líneas 107–110 y 224). Esta tarea no cambia el código; es una decisión aparte.
    - En la lectura que encendió las bombas, **el gas también subió** (de 0.23 a 0.50 V y de 1.07 a 1.33 V). Cuando los dos sensores saltan juntos, la causa probable está en algo que **comparten** (GND del ESP32, el ★, los rieles). Sin verificar.
    - **Repetición con fórmulas corregidas (2026-11-19, 03:25):** otra vez, justo al acercar el encendedor (solo gas), el LM35 salta: 14.2 (piso) → 44.2 → **68.7 °C (enciende las bombas)** → 14.2. En 03:25:30.9 **los dos sensores caen juntos al piso** (14.2 °C y 0.14 V) → causa común (GND/★/contacto), no el gas en sí. Picos de gas: 1.00, 0.99 (el 1.19 coincide con la perturbación, dudoso). Reposo 0.14 V (piso).
    - **Prueba simple en `buscar_pin.ino` (2026-11-19; sin WiFi, relés y buzzer apagados, todo conectado):** con el gas subiendo de 0.14 a 0.94 V y bajando, el LM35 quedó **estable entre 286 y 299 mV (28.6–29.9 °C)**, sin caídas a 142. ✅ El gas no mueve la temperatura. Diferencias con `detector.ino`: WiFi transmitiendo y relés que conmutan. Pendiente: tocar el MQ-7 con este código.
    - **Más pruebas del 2026-11-19 (cargador, VIN desconectado):** `buscar_pin` tocando y frotando el MQ-7 → estable (una lectura suelta de 251 mV). `buscar_pin` + WiFi conectado, tocando el MQ-7 → estable (2 líneas del Serial con caracteres corruptos, sin reinicio; causa desconocida). **`detector.ino` de nuevo, con el mismo armado y gas hasta 1.13 V → estable entre 28.6 y 30.0 °C, sin falsas alarmas.** Conclusión: la falla **no se reprodujo**; lo más compatible es un **contacto intermitente** que se acomodó al frotar los pines. No está demostrado cuál. Hay que vigilarlo.
    - **Prueba relés vs temperatura (`buscar_pin`, 2026-11-19, cargador, VIN desconectado, sin WiFi):**
      - COM **desconectado** (solo bobinas): diferencias −3, −3, −1 mV → ruido. ✅ Las bobinas de los relés no mueven la temperatura.
      - COM **conectado** (bombas funcionando): diferencias −2, −15, −8 mV (hasta −1.5 °C, la lectura **baja**), lecturas sueltas de 233, 259, 269 mV y **una de 153 mV** (casi el piso) en una fase apagada. Las bombas sí afectan, poco en promedio pero con picos sueltos. Consumo de las bombas sin medir.
    - **Prueba buzzer / relés (`buscar_pin`, 4 fases, 2026-11-19):**
      - COM desconectado: buzzer +1, relés −2, ambos −2 mV → sin efecto.
      - COM conectado (bombas): buzzer +2 / 0 mV → **el buzzer no afecta**. Relés −7 / −4 mV; ambos −0 / −12 mV (el −12 por **una lectura de 142 mV**, el piso). Otra lectura suelta de **202 mV** con las bombas.
      - Conclusión: **solo las bombas** producen caídas sueltas (de una lectura) y ≈ −5 mV de promedio. Buzzer y bobinas descartados.
    - **Acciones del 2026-11-19 (OK del usuario):**
      - `detector.ino`: **mediana de 5 lecturas** (2 ms entre cada una) para LM35 y MQ-7, en `medianaMilliVolts()`. La fórmula no cambia. Compila (arduino-cli, esp32 3.3.4). Prueba pendiente: bombas conectadas, sin lecturas sueltas en el Serial ni encendidos falsos.
      - El usuario quitó los capacitores de 100 µF (relé y buzzer) y el de 47 µF (LM35). El Excel pasó a **36 conexiones**, con la tierra en estrella, la regla de VIN, el cargador de 2 A y el puente GND #36. Página y copia sin conexión regeneradas. Respaldo: `scratchpad/conexiones_respaldo_2026-11-19.xlsx`.
    - **Prueba de `detector.ino` con mediana y bombas conectadas (2026-11-19, LM35 alejado con cable para calentarlo):**
      - Gas: 0.65 V → `gas=1` y suena el buzzer; al bajar a 0.15 → `gas=0`. ✅ Umbral 0.60/0.45 funciona.
      - Temperatura: 25 → 34 °C reales al calentar. Pero hubo **lecturas sueltas hacia arriba que la mediana no filtró**: 197 °C (`falla=1`) y 58.5 / 48.0 / 46.1 / 52.1 °C, que **encendieron las bombas 4 veces**, cada vez por 1 s. La primera ocurrió **con las bombas apagadas**, así que la causa no son las bombas. La perturbación duró más de ~8 ms (3 de 5 muestras); es compatible con un contacto intermitente en el cable alargado del LM35. Sin verificar.
      - **🔴 Error de red:** `registrar_lectura -> HTTP 400 "Temperatura fuera de rango: 314.5"` cada 60 s. Un evento con 314.5 °C (≈ 3145 mV, el tope del ADC) quedó primero en la cola: `tareaRed` (detector.ino:404–407) lo devuelve al frente y reintenta para siempre, y **bloquea todos los envíos** ("último dato guardado hace 118 → 178 → 238 s"). La base dejó de recibir datos.
      - El usuario dice que el buzzer sonó "con el calor". El código solo hace sonar el buzzer por gas, falla o sin agua; la lectura de 197 °C activó `falla` (2 pitidos). Falta saber si sonó también cuando se encendieron las bombas (el problema abierto del buzzer con los relés).
    - **Cambios aplicados (2026-11-19, OK del usuario; compila):** (1) `enviarLectura` descarta el dato si la base responde HTTP 400 y sigue con el resto; 429, token y errores de conexión se reintentan. (2) `calor` necesita **3 lecturas seguidas** por encima de 45 para encender y por debajo de 43 para apagar (`LECTURAS_CALOR`). Usuario: alargar el cable del LM35 **baja la lectura ~10 °C**, y el buzzer **sí sonó al encenderse las bombas**. Próximo paso: calentar el LM35 con el encendedor de lado (sin que la llama lo toque), sin cable alargado.
    - **Prueba de calentamiento (2026-11-19, 04:39–04:40; con encendedor, el usuario aclaró el 2026-12-02 que nunca se usó una taza):** el enfriamiento de 49.1 a 35.7 °C fue **suave, sin lecturas sueltas**, y la red responde "último dato guardado hace 1 s". ⚠️ **No cuadra:** las bombas se apagaron en la **primera** lectura bajo 43 (42.3); con `LECTURAS_CALOR = 3` deberían apagarse en la tercera. Falta confirmar qué versión se subió a la placa. Usuario: primero dijo que las bombas no se encendieron; después aclaró que **sí hubo clic y las bombas funcionaron**. ✅ La cadena ESP32 → relé → bomba funciona. **El buzzer no sonó** con las bombas en esta prueba, hecha después de reordenar el circuito y antes del título v4. Queda sin explicar por qué sonó en la prueba anterior; vigilarlo. El título del Serial ahora dice `Detector v4 · 2026-11-19 (…)` (tarea 19) para saber qué versión corre.
    - **Prueba con llama y el filtro ya cargado (2026-11-19):**
      - ✅ **3 lecturas confirmadas:** las bombas encienden en la 3.ª lectura sobre 45 (46.9 → 53.8 → 62.5) y se apagan en la 3.ª bajo 43 (42.1 → 41.6 → 41.2). El 43.4 y el 43.2 no cuentan, correcto.
      - Subida de 30 a 107.9 °C en ~12 s y bajada suave: **calor real de la llama**, no una falla (cambia de forma continua). El LM35DZ solo está especificado de 0 a 100 °C (TI); la llama directa lo saca de rango y puede dañarlo.
      - Al inicio, 19 lecturas fijas en **14.2 °C = piso del ADC** (LM35 sin salida, probablemente mientras se reconectaba) **con `falla=0`**: `TEMP_MIN_VALIDA = 1.0` nunca se cumple, porque el ADC no baja de 14.2. Hueco de detección. **El usuario eligió la opción A:** `falla` con 3 lecturas seguidas ≤ 14.5 °C (`TEMP_PISO_ADC`, `LECTURAS_PISO`). Compila. Prueba pendiente: desconectar el OUT del LM35 → a los ~3 s, `falla=1` y 2 pitidos por segundo.
      - Una lectura suelta de 40.3; el filtro la ignoró (no pasó de 45).
      - Errores de conexión (-1) con las bombas encendidas; se recuperó solo. La relación con las bombas no está verificada.
      - El usuario oyó un **pitido de menos de 1 s mientras movía el circuito**, sin `gas`, `falla` ni `sinAgua` en el Serial (el estado se imprime cada vez que cambia). No vino del código: sugiere un contacto eléctrico, por ejemplo que el (−) del buzzer o el colector toque GND al moverlo. Sin verificar.
    - **2026-12-02 (v5, WiFi apagado por la prueba V4):** muchas lecturas en el piso (14.2 °C) y saltos 14 → 38 → 16 °C. El sistema respondió bien: `falla=1` tras 3 lecturas en el piso y `falla=0` tras 3 normales; ninguna bomba encendida. El 59.4/59.9 °C final coincide con el encendedor (gas 0.49–0.51). **Causa probable (sin verificar): contacto intermitente del LM35.** Diagnóstico: multímetro VCC–GND en las patas del LM35 mientras aparece 14.2; si cae de ~5 V → alimentación; si no → mover de a uno OUT→D34, la resistencia y el capacitor. Arreglo para el montaje final: soldar los cables al LM35 o usar una bornera. **Cierre (2026-12-02, dicho por el usuario):** la causa eran conexiones medio flojas y movimiento del circuito; no se midió con multímetro.
    - Prueba de mover cables (2026-11-19): sin saltos, **excepto el cable de 5 V del LM35**: al moverlo, unos 10 °C durante 2 lecturas → posible mal contacto en ese cable.
    - **Cambio del usuario en el circuito (2026-11-19):** OUT del LM35 → una pata de la resistencia de 67 Ω, y esa misma pata → D34; la otra pata de la resistencia → capacitor de 1 µF → GND. Coincide con la figura 13 de TI (SNIS159H): el ADC lee directo en OUT. Pendiente: probar si con este cambio desaparecen los 11.44 °C.
  - ~~Mientras no se resuelva: bombas desconectadas del COM.~~ *(2026-11-19: las bombas ya están conectadas; el firmware filtra los síntomas.)*
  - Prueba pendiente: multímetro en DC entre el pin GND del ESP32 y la pata GND del LM35, con los relés apagados y encendidos. Revisar también si el riel GND de la protoboard está cortado a la mitad (inventario 0.12) y que el cable GND del ESP32 (#4) haga buen contacto.
- [ ] **12. Apagado del relé con `INPUT`:** con `APAGAR_RELE_CON_INPUT = true`, la bomba debe quedar **apagada** en reposo.
  - Prueba: resultado anotado (sí/no)
- [ ] **13. Fuente de pared de 5 V y 2 A o más.**
  - **2026-11-17:** el cargador actual es de **5 V y 0.7 A**. La documentación decía "2 A o más", y la etapa 5 de `ESTADO_Y_HISTORIAL.md` registra que con 500–900 mA (USB de la PC) el ESP32 se reiniciaba al arrancar las bombas. 0.7 A está en ese mismo rango.
  - Consumo de las bombas: **sin dato**. Leer la etiqueta o medirlo con el multímetro: bomba 1 `____ mA` · bomba 2 `____ mA`
  - **Cálculo del 2026-11-17** (hojas de datos verificadas: Espressif ESP32 v5.3, Songle SRD, Hanwei MQ-7, TI LM35):

    | Carga en el riel de 5 V | Típico | Peor caso | Fuente del dato |
    |---|---|---|---|
    | ESP32 (WiFi transmitiendo) | 240 mA | 500 mA | Espressif: TX 802.11b 240 mA; fuente recomendada "500 mA o más" |
    | 2 bobinas de relé SRD-05VDC-**SL**-C | 143 mA | 143 mA | Songle: "L" = 0.36 W → 71.4 mA por bobina a 5 V |
    | Calentador del MQ-7 (a 5 V continuos) | 152 mA | 160 mA | Hanwei: RH = 33 Ω ±5 % |
    | LM35 | 0.06 mA | 0.06 mA | TI: 56 µA |
    | Buzzer, LEDs y optoacopladores | 50 mA | 50 mA | **Reserva supuesta**, sin dato (medir) |
    | **Total sin bombas** | **≈ 585 mA** | **≈ 853 mA** | |

    - El cargador de 0.7 A **ya queda al límite o se pasa sin contar las bombas**.
    - Corriente máxima **por bomba** (las dos encienden juntas), usando el cargador al 80 % como margen (criterio del asistente):
      - Cargador de 2 A: (1600 − 853) / 2 ≈ **370 mA por bomba**.
      - Cargador de 3 A: (2400 − 853) / 2 ≈ **770 mA por bomba**.
    - El arranque de un motor pide más corriente durante un instante (sin dato); el capacitor de 470 µF ayuda.
    - Cerrar con la medición real de las bombas.
  - **2026-11-18:** se consiguió un cargador de **5 V y 2 A**. Según el cálculo, alcanza solo si cada bomba consume **≤ ~370 mA** (sin medir). Confirmar midiendo el riel con las bombas encendidas.
  - Prueba: 30 min con las bombas sin "brownout" en el Serie

## Fase 3: Decisiones (solo las tomas tú)

- [ ] **14.** Con el caudal medido, ¿se activa el control de agua o se queda desactivado? *(Hoy las bombas pueden trabajar en seco sin límite.)*
  - Decisión: `__________`
- [ ] **15.** Si el LM35 falla con las bombas encendidas, ¿siguen encendidas sin tiempo máximo o se les pone un límite?
  - Decisión: `__________`
- [ ] **16.** Tras un reinicio, ¿se asume el depósito lleno o se exige una confirmación? *(Solo importa si en la 14 se activa el control de agua.)*
  - Decisión: `__________`
- [ ] **17.** ¿Se quita de la web la lógica de "Sin agua" (`app.js`) o se deja por si se calibra?
  - Decisión: `__________`
- [ ] **18.** ¿Se cambia el include de `buscar_pin.ino` a una ruta relativa? *(La versión de menú, guardada en git, publica la ruta de tu PC; la prueba actual del LM35 no incluye `secrets.h`.)*
  - Decisión: `__________`
- [ ] **18b.** ¿A qué distancia del ESP32 irá el LM35 en el montaje final?
  - Decisión: `______ cm`
- [ ] **18c.** ¿Se mantiene el LM35? *(Alternativa conocida: sonda digital DS18B20, que tolera mejor los cables largos. Cambiaría la decisión de las fórmulas fijas y el firmware, y aguanta hasta 125 °C. Recomendación: mantener el LM35 con el amortiguador.)*
  - Decisión: `__________`
- [x] **18d.** ¿Filtrar por software? **Sí (2026-11-19):** mediana, 3 lecturas para calor y antirrebote de falla. Prueba: 3 lecturas verificadas en placa (46.9 → 53.8 → 62.5 enciende; 42.1 → 41.6 → 41.2 apaga).
  - Decisión: `__________`

- [ ] **18e.** Con un LM35DZ (máximo ~100 °C reales, que se leen como ~81), ¿se baja el límite de falla "> 125" del firmware, por ejemplo para avisar si el sensor se acerca a su máximo? *(Sin cambio hasta que decidas.)*
  - Decisión: `__________`

## Fase 4: Cambios en el código (Claude, uno por uno y con tu OK)

- [ ] **19.** ~~Banner `Detector v3` → `v4`~~ (hecho el 2026-11-19: `Detector v4 · fecha (cambios)`). Falta: mensaje del precalentamiento calculado con `PRECALENTAMIENTO_MS`.
  - Prueba: diff aprobado
- [ ] **20.** Aplicar las decisiones de la fase 3.
  - Prueba: diff aprobado
- [ ] **21.** `git status --short` y `git diff --cached --name-only`: comprobar que no aparecen `secrets.h`, `.env*` **ni comprimidos** (`.rar`, `.zip`, `.7z`: pueden llevar `secrets.h` adentro; el 2026-11-19 hubo un `ESP32/detector.rar` con `secrets.h`, ya borrado). Desde el 2026-11-19 `.gitignore` ignora `*.rar`, `*.zip`, `*.7z` y `ESP32/proteus/`.
  - Prueba: salida del comando
- [ ] **22.** Commit y push.
  - Prueba: Vercel publica el commit nuevo y la web carga sin 503
- [ ] **23.** Subir el firmware al ESP32 (**`buscar_pin.ino` tiene ahora la prueba del LM35**: volver a cargar `ESP32/detector/detector.ino`).
  - Prueba: el Serie muestra `=== Detector v4 ===`

## Fase 5: Pruebas reales

- [ ] **24. Sin WiFi** (router apagado): el buzzer y las bombas responden al gas y al calor.
  - Verificado en el código el 2026-11-15: el `setup()` no se bloquea sin WiFi. Falta probarlo con el equipo.
- [ ] **25. Red estable:** `[Red] OK · hace 1–6 s` durante 30 min o más, con las bombas funcionando.
- [ ] **26. Gas** (después de los 60 s): suena el buzzer, aparece la alerta en la web y llega el mensaje de Telegram.
- [ ] **27. Calor:** por encima de 45 °C se encienden las bombas; por debajo de 43 °C se apagan. **Con el LM35 a la distancia final.**
- [ ] **28. Falla de sensor:** al desconectar el LM35, 2 pitidos por segundo y una alerta.
- [ ] **29. Corte de luz durante una alarma:** el sistema arranca en estado seguro (bombas y buzzer apagados).
- [ ] **30. Reinicio con PIN desde la web:** funciona con el PIN correcto y lo rechaza con uno incorrecto.
- [ ] **31. Checklist completo de `PLAN_CONTINGENCIAS.md`:** cada fila marcada con su fecha.
- [ ] **32. Keepalive:** después de 3 días aparece en verde en GitHub Actions.

## Fase 6: Documentación

- [ ] **33.** Corregir la documentación con los resultados **reales**:
  - [x] La contradicción sobre la v4 en `ESTADO_Y_HISTORIAL.md` (corregida el 2026-11-16).
  - [x] El encabezado "(v3)" y el árbol de archivos de `CONTEXTO_PROYECTO.md` (corregidos el 2026-11-16).
  - [x] La recomendación del capacitor del LM35 en `CONTEXTO_PROYECTO.md`, `PLAN_CONTINGENCIAS.md` y `ESTADO_Y_HISTORIAL.md` (corregida el 2026-11-16).
  - [ ] El "depósito supuesto lleno" de `PLAN_CONTINGENCIAS.md:64`.
  - [ ] Actualizar con los resultados de las fases 1 a 5 a medida que se cierren.
- [ ] **34.** Actualizar `por_hacer.md`: ningún punto ✅ sin su prueba.

---

## Limitaciones aceptadas (se conocen y no se corrigen)

- El ESP32 usa HTTPS sin validar el certificado (`setInsecure()`).
- `/api/estado` es público: se ve el estado actual, pero no el historial.
- El PIN de reinicio tiene poca protección: usar un PIN de 8 caracteres o más.
- El MQ-7 no es una alarma de CO certificada.
- Durante los 60 s de precalentamiento no hay alarma de gas; vigilar en persona el primer minuto tras cada reinicio.

## Reglas para el asistente (para no asumir nada)

1. No afirmar nada que no esté leído en el código o medido o confirmado por el usuario. Si no se sabe, decir "no verificado".
2. No inventar valores físicos: si falta un dato, va en 0 = "sin calibrar".
3. Preguntar antes de cada cambio y esperar el OK.
4. No modificar el esquema de la base de datos (congelado desde la v4).
5. Las pruebas van en `ESP32/buscar_pin/buscar_pin.ino`, nunca en `detector.ino`.
6. Para el hardware, consultar la hoja de datos antes de recomendar un componente o un valor.

**Orden recomendado:** compras (17/11) → tarea 3 (WiFi y datos) → tareas 4 y 5 → tarea 10 (diodos) → tarea 11 (LM35 a la distancia final).
