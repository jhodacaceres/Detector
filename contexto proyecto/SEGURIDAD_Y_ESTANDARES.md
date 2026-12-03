# Seguridad y estándares: Detector de Gas y Temperatura

> Revisión del 2026-12-02, para preparar la prueba de ciberseguridad y de funcionalidad.
> **Actualización 2026-12-02:** S1, S3–S6 y F1–F5 aplicados en el código; S2 con una alternativa (ver la sección 5). Falta probarlos en placa y en la nube (sección 6).
> Etiquetas: **[verificado]** = comprobado en el código, con comandos o en la fuente oficial · **[supuesto]** = sin verificar.

---

## 1. Búsqueda de llaves y contraseñas

**Método:** búsqueda de patrones en los 27 archivos versionados o nuevos no ignorados y en todo el historial de git (`git log --all -p`). Se buscaron llaves de Supabase (`sb_secret_`, `sb_publishable_`, JWT `eyJ…`, `service_role`), cadenas `postgresql://`, tokens de bot de Telegram, tokens de GitHub y AWS, contraseñas y PIN con valor, IDs de chat y correos.

| Dónde | Resultado |
|---|---|
| Código y documentos del repositorio | ✅ **Sin llaves reales.** Solo hay marcadores en `.env.example` y `ESP32/detector/secrets.example.h` (`sb_secret_XXXX…`, `CONTRASENA_DE_TU_WIFI`, `PEGAR_AQUI_EL_TOKEN…`). [verificado] |
| `ESP32/detector/secrets.h` y `.env.local` | Existen **solo en local** y están ignorados (`git check-ignore`). [verificado] |
| `contexto_detector.txt` (conversación exportada) | Sin llaves, correo ni referencia del proyecto. Igual conviene decidir si se sube. [verificado] |
| Historial de git | ✅ Sin llaves. Detalles de bajo riesgo: la **referencia del proyecto de Supabase** en la guía del commit `eead080` (la URL es pública, no es un secreto) y un SSID y una contraseña de ejemplo en V1 (`"123456789"`, un marcador). No hace falta reescribir el historial. [verificado] |
| Monitor Serie | El firmware **no imprime** el token, la key ni la contraseña del WiFi. [verificado] |
| Comprimidos | `.gitignore` ignora `*.rar`, `*.zip`, `*.7z` y `ESP32/proteus/` desde el 2026-11-19. Antes hubo un `ESP32/detector.rar` con `secrets.h` adentro, ya borrado. [verificado] |

**Dónde viven los secretos (correcto):**
- Vercel: `SUPABASE_SECRET_KEY`, `ADMIN_PIN`.
- `secrets.h`: WiFi, key publishable y `DEVICE_TOKEN`.
- Supabase Vault: token y chats de Telegram.
- La base guarda solo el **SHA-256** del token del dispositivo.

## 2. Hallazgos

| # | Riesgo | Hallazgo | Dónde | Cruce con estándares |
|---|---|---|---|---|
| H1 | 🔴 | **El ESP32 no valida el certificado TLS.** Alguien en la misma red WiFi puede interceptar la conexión (ataque de intermediario), **leer el `DEVICE_TOKEN`** y enviar lecturas falsas | `detector.ino:401` (`setInsecure`), `:539` (`beginSSL(..., "", "")`) | OWASP Top 10:2025 **A04 Fallas criptográficas**; ETSI EN 303 645 (comunicación segura) |
| H2 | 🔴 | **Canal en vivo público.** La key publishable es pública por diseño (`/api/estado` la entrega) y con ella cualquiera puede emitir en `realtime:detector`: la web mostraría valores falsos "en vivo" | `app.js` (canal), configuración de Realtime | A01 Control de acceso roto; A08 Integridad de datos |
| H3 | 🟠 | **El PIN de `/api/comando` se puede atacar con fuerza bruta en paralelo:** la espera de 1 s es por petición y no hay límite por IP ni bloqueo | `api/comando.js:35-38` | A07 Fallas de autenticación; OWASP API Security Top 10 (2023): consumo de recursos sin límite y autenticación rota |
| H4 | 🟡 | Cabeceras: `connect-src wss://*.supabase.co` con comodín; sin `Strict-Transport-Security` declarado (no se verificó si Vercel lo agrega solo); `style-src 'unsafe-inline'` | `vercel.json` | A02 Configuración insegura |
| H5 | 🟡 | Los 503 revelan detalles de configuración ("faltan variables…", "ADMIN_PIN tiene menos de 8") | `api/estado.js`, `api/comando.js` | A02 Configuración insegura |
| H6 | 🟡 | `DEVICE_TOKEN` en texto plano en la flash del ESP32: con acceso físico se puede extraer | firmware | ETSI EN 303 645 (guardado seguro de parámetros sensibles) |
| H7 | 🟡 | Una alerta con `notificada=true` significa "encolada en pg_net", no "entregada en Telegram" | `migracion_v3.sql` | A09 Fallas de registro y alerta |

**Ya cumple (es un punto a favor en la prueba):**
- RLS en todas las tablas sin políticas y `revoke` a `anon`/`authenticated`: `anon` solo ejecuta 3 RPC.
- Funciones `security definer` con `search_path` fijo.
- Token del dispositivo guardado como hash.
- Límite de 1 envío por segundo por dispositivo.
- Validación de rangos en la RPC.
- Secretos de Telegram en Vault.
- La secret key nunca llega al navegador: proxy `/api`.
- PIN de 8 caracteres o más comparado en tiempo constante.
- CSP sin scripts en línea, `X-Frame-Options: DENY`, `nosniff`, `Referrer-Policy: no-referrer`, `Permissions-Policy`.
- Sin `innerHTML` ni `eval`.
- Errores de Supabase solo en los logs del servidor.
- Sin OTA: no se puede cargar firmware a distancia.

## 3. Estándares recomendados

Versiones confirmadas en las páginas oficiales el 2026-12-02.

| Capa | Estándar | Por qué encaja con este proyecto |
|---|---|---|
| ESP32 | **ETSI EN 303 645 V3.1.3** (septiembre 2024), línea base de seguridad para IoT de consumo · etsi.org | Está pensada para dispositivos pequeños como este: sin contraseñas por defecto, credenciales guardadas de forma segura, comunicación segura, menor superficie de ataque, resiliencia ante cortes y validación de entradas. *Los títulos literales de sus 13 disposiciones no se pudieron extraer del PDF; revisar el documento antes de citarlo en el informe.* |
| Web y API (`/api`) | **OWASP ASVS 5.0.0** (30 de mayo de 2025) · asvs.owasp.org | Lista de requisitos verificables. Para este tamaño, el nivel básico. *Confirmar los nombres de los niveles en el PDF de la 5.0.* |
| API | **OWASP API Security Top 10 (2023)** · owasp.org | Cubre autenticación, límite de peticiones y exposición de datos de `/api/estado` y `/api/comando`. |
| Referencia general de la prueba | **OWASP Top 10:2025** · top10.owasp.org | La usan muchos evaluadores. Categorías: A01 Control de acceso roto · A02 Configuración insegura · A03 Cadena de suministro · A04 Fallas criptográficas · A05 Inyección · A06 Diseño inseguro · A07 Autenticación · A08 Integridad de software y datos · A09 Registro y alertas · A10 Manejo de condiciones excepcionales. |
| Base de datos | **Lista de producción de Supabase** · supabase.com/docs/guides/security/production-checklist | Oficial del proveedor: RLS, SSL y restricciones de red, acceso a la cuenta (MFA) y revisión de amenazas. |

## 4. Recomendaciones de código (NO aplicadas)

### Seguridad
| # | Recomendación | Resuelve | Choca con la base congelada |
|---|---|---|---|
| S1 | **Validar el certificado en el ESP32**: `cliente.setCACert(<CA raíz del certificado de supabase.co>)` y lo mismo en el WebSocket. Mantener NTP antes del primer envío, porque la validación necesita la hora. Ojo: si Supabase cambia de autoridad certificadora habrá que actualizar el firmware | H1 | No |
| S2 | **Canal en vivo privado**: Supabase permite canales privados donde emitir y recibir se controla con RLS en `realtime.messages` (`private: true` y "Allow public access" desactivado) [verificado en la documentación oficial]. Alternativa sin tocar la base: la web etiqueta los valores en vivo como "no verificados" y manda la base ante una diferencia | H2 | **Sí** (políticas en el esquema `realtime`) |
| S3 | **Límite de intentos del PIN**: bloqueo progresivo por IP en `/api/comando`, o una regla de límite en el firewall de Vercel (disponibilidad en el plan [supuesto]). Guardar los intentos en una tabla nueva chocaría con la base | H3 | Depende de dónde se guarden los intentos |
| S4 | **Cabeceras**: `connect-src` solo con `wss://<proyecto>.supabase.co`; `Strict-Transport-Security: max-age=31536000; includeSubDomains`; quitar `unsafe-inline` si `index.html` no tiene estilos en línea | H4 | No |
| S5 | **503 genéricos** ("Servicio no disponible"), con el detalle solo en `console.error` | H5 | No |
| S6 | **Firma HMAC por envío** (opcional): protege si el token se filtra. Requiere que la RPC verifique la firma | H1, H6 | **Sí** (cambia la RPC) |
| S7 | Cuentas: MFA en Supabase, Vercel y GitHub; variables de Vercel marcadas como sensibles; *push protection* y escaneo de secretos de GitHub si el repositorio es público | Prevención | No (configuración) |

### Funcionalidad
| # | Recomendación | Por qué |
|---|---|---|
| F1 | **Tiempo máximo de bombas** con descanso, configurable (decisiones 14–16) | Hoy no hay tope: con `CAUDAL_ML_POR_S = 0` y un LM35 en falla pueden quedar encendidas para siempre |
| F2 | **Conservar el estado al reiniciar** (`Preferences`/NVS): `calor`, falla y motivo del reinicio; enviar un evento "reinicio" | Un reinicio en medio de un incendio deja `calor` en falso (~3 s para volver) y el gas ciego 60 s |
| F3 | **Autoprueba al arrancar**: el LM35 fuera del piso del ADC y la red disponible; resultado en el Serial y en el primer envío | Detecta un sensor mal conectado antes de que haga falta |
| F4 | **Aviso de "ESP32 sin conexión"** por Telegram cuando `ultimo_envio` tenga más de X min | Hoy solo se ve si alguien abre la web. **Choca con la base congelada** (función o cron nuevo) |
| F5 | **Pruebas automáticas** de la lógica pura (mediana, antirrebote, histéresis, límites) separada en funciones y ejecutada en la PC (p. ej. PlatformIO `native`) | Evidencia repetible para la prueba de funcionalidad |
| F6 | **Contadores en el reporte periódico** del Serial: envíos fallidos, registros descartados (400), reinicios de WiFi | Diagnóstico sin adivinar |
| F7 | **No agregar OTA** | Aumentaría la superficie de ataque (ETSI pide minimizarla) |

### Orden sugerido
1. **S1** (interceptación: el hallazgo más visible en una prueba).
2. S4 y S5.
3. S3.
4. F1 y F2.
5. F5.
6. Decidir S2, S6 y F4, que chocan con la base congelada.

---

## 5. Estado de aplicación (2026-12-02)

Aplicado en el código; **falta probarlo en placa y en la nube** (pasos en la sección 6). Todo compila: firmware al 88 % de la flash, pruebas de `buscar_pin` al 22 %. `node --check` sin errores y `vercel.json` válido.

| # | Estado | Qué se hizo | Archivos |
|---|---|---|---|
| S1 | ✅ Aplicado | `setCACert(CA_SUPABASE)` en HTTPS y `beginSslWithCA` en el WebSocket. Paquete con GTS Root R4, GTS Root R1 y GlobalSign Root CA; validado contra la conexión real con openssl (código 0). Sin hora NTP no se conecta, porque la validación la necesita | `ESP32/detector/certificados.h`, `detector.ino` |
| S2 | ⚠️ Alternativa | **Canal privado no posible:** según la documentación de Supabase, los canales privados son solo para clientes con sesión iniciada y el servidor ignora las llaves `sb_*` como token. Se aplicó la alternativa: la web dice "en vivo (sin verificar)", descarta valores imposibles y, **si la base tiene una alarma reciente, la muestra aunque el valor en vivo diga "normal"**: un valor falso no puede ocultar un peligro, pero sí podría mostrar una falsa alarma. Para hacerlo completo haría falta un login (Supabase Auth) en la web y en el ESP32 | `app.js` |
| S3 | ✅ Aplicado y probado (V7) | Tabla `intentos_pin` (HMAC-SHA256 de la IP con la clave `IP_PEPPER`, sin guardar la IP; hasta el 2026-12-02 era SHA-256 simple, reversible probando las ~4 300 millones de IPv4). Máximo 5 fallos por IP y 30 en total en 15 min; después responde 429. Si la base no responde, no se acepta ningún PIN (falla cerrada). Limpieza diaria por cron | `supabase/migracion_v5.sql`, `api/comando.js` |
| S4 | ✅ Aplicado | `connect-src` solo con el host exacto del proyecto, `Strict-Transport-Security`, estilos en `styles.css` y sin `'unsafe-inline'` | `vercel.json`, `index.html`, `styles.css` |
| S5 | ✅ Aplicado | Los 503 dicen "Servicio no disponible"; el detalle queda solo en los logs de Vercel | `api/estado.js`, `api/comando.js` |
| S6 | ✅ Aplicado | Cada envío lleva `p_ts` (hora Unix) y `p_firma` = HMAC-SHA256(`ts|temp|gas|calor|alerta_gas|falla|sin_agua|precalentando`). La base exige la firma correcta, una hora a ±120 s y siempre creciente (contra repeticiones). Clave en Vault (`hmac_dispositivo_<id>`) y en `secrets.h` (`HMAC_KEY`). **Límite:** la clave vive en la misma flash que el token: protege la integridad y contra repeticiones, no contra el robo físico | `migracion_v5.sql`, `logica.h`, `detector.ino`, `secrets.example.h` |
| S7 | ✅ Hecho por el usuario (V9) | Pasos abajo (configuración de cuentas; no se hace con código). `ADMIN_PIN` ahora exige 12 caracteres en el código | `api/comando.js` |
| F1 | ✅ Aplicado | Bombas 2 min encendidas / 1 min de descanso mientras haya calor (decisión del usuario) | `logica.h` (`CicloBombas`), `detector.ino` |
| F2 | ✅ Aplicado | `calor` se guarda en la memoria permanente (NVS) solo cuando cambia; al arrancar, si había calor, las bombas vuelven de inmediato. El ciclo 2/1 empieza de nuevo | `detector.ino` |
| F3 | ✅ Aplicado | Autoprueba: sensores al arrancar; red (WiFi, hora, TLS, firma) con el primer envío aceptado | `detector.ino` |
| F4 | ✅ Aplicado | Cron cada minuto: si no llega **ningún** dato en 3 min, Telegram "⚠️ SIN CONEXIÓN"; al volver, "✅ reconectado". Como el ESP32 envía cada 5 s aunque no haya alarmas, "sin fallos" no se confunde con "sin conexión" | `migracion_v5.sql` |
| F5 | ✅ Aplicado | La lógica pasó a `logica.h` y tiene 16 pruebas automáticas que corren en el ESP32 | `logica.h`, `buscar_pin.ino` |
| F6 | No pedido | — | — |
| F7 | ✅ Se mantiene | Sin OTA | — |

### S7: pasos para el usuario (configuración de cuentas)
1. **Supabase:** Account → Security → activar MFA (doble factor). Revisar quién tiene acceso a la organización.
2. **Vercel:** Account Settings → Authentication → doble factor. En Project → Settings → Environment Variables, marcar `SUPABASE_SECRET_KEY`, `ADMIN_PIN` e `IP_PEPPER` como **Sensitive**.
3. **GitHub:** Settings → Password and authentication → doble factor. En el repositorio, si es público: Settings → Code security → activar **Secret scanning** y **Push protection**.
4. **ADMIN_PIN:** 12 caracteres o más (el código rechaza menos desde el 2026-12-02) y no compartirlo por chat.
6. **IP_PEPPER:** 32+ caracteres al azar, distinta de la clave HMAC del ESP32. Si se cambia, los conteos de intentos de los últimos 15 min se reinician (no es grave).
5. Guardar en un lugar seguro (no en el repositorio) el token del dispositivo y la clave HMAC.

## 6. Puesta en marcha de la v5 (en este orden; si se salta un paso, el ESP32 deja de guardar datos)
1. Generar una clave HMAC aleatoria de 32+ caracteres (por ejemplo con un gestor de contraseñas).
2. Supabase → SQL Editor: `select vault.create_secret('<CLAVE>', 'hmac_dispositivo_1', 'Clave de firma del ESP32');` (confirmar el id con `select id from public.dispositivos;`).
3. Ejecutar `supabase/migracion_v5.sql` y sus consultas de verificación a)–f). La f) debe dar `2984ae6a…0b27`.
4. Poner la misma clave en `ESP32/detector/secrets.h`: `#define HMAC_KEY "<CLAVE>"`.
5. Subir `buscar_pin.ino` → "16/16 PASAN".
6. Subir `detector.ino` → título "Detector v5", `AUTOPRUEBA sensores … OK` y, a los segundos, `AUTOPRUEBA red: … firma aceptada`.
7. Desplegar la web (commit + push a GitHub; Vercel publica) y comprobar en la consola del navegador que no haya errores de CSP.
