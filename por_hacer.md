# Por hacer: Detector de Gas y Temperatura

> Revisión del 2026-11-13, actualizada el 2026-11-19.
> El plan de trabajo, con la prueba que cierra cada tarea, está en [`tareas.md`](tareas.md).
> Contrasta la documentación de `contexto proyecto/` con el código real.
> Primero van los supuestos y errores del asistente, y después los puntos críticos pendientes.

---

## A. Supuestos y errores del asistente

### Errores ya corregidos (registrados en `ESTADO_Y_HISTORIAL.md`)

1. Cambió las fórmulas sin revisar el historial de git.
2. Dijo que el ESP32 "solo inserta" y la web "solo lee", cuando ambos usaban el rol `anon` y cualquiera podía escribir.
3. Presentó como datos unas cifras del ADC que había inventado.
4. Dijo que los valores salían "1000 veces menores". En realidad la diferencia es de un ~20 %.
5. Escribió un `setup()` que se bloqueaba sin WiFi, y sin WiFi no había alarma ni bombas.
6. Hizo que se creara una alerta por cada lectura, en vez de solo al cambiar el estado.
7. Asumió que el agua era ilimitada.
8. Cambió la fecha sin preguntar.
9. Estuvo a punto de asumir un caudal para las bombas. Quedó en 0 = sin calibrar.

### Supuestos de la revisión

10. Presentó su memoria como verdadera sin contrastarla con el código. La revisión lo corrigió y encontró discrepancias (sección B).
11. Interpretó "abrir el archivo" como abrirlo con el programa predeterminado.
12. Su memoria resume decisiones, no razonamientos. Puede faltar contexto.

### Supuestos detectados del 2026-11-15 al 2026-11-16

13. Repitió esta lista como verdadera sin verificarla en el código (solo revisó 4 constantes).
14. Dio la v4 por aplicada cuando la documentación se contradecía. **Ahora sí está verificada** (sección C).
15. Dijo que el firmware funciona sin WiFi sin haber leído el `setup()`. Después lo leyó: no se bloquea. Falta probarlo con el equipo.
16. Clasificó como "riesgos aceptados" puntos que en realidad estaban pendientes (reinicio con el depósito lleno y relé pegado).
17. Priorizó el commit sobre la seguridad física (MQ-7 a 5 V y diodos de las bombas).
18. Afirmó que Vercel publicaba la versión antigua sin revisar el despliegue.
19. La cifra "1 dato por segundo llenaría la base en ~1 mes" fue una estimación suya; no se guardó el cálculo.
20. **Recomendó un capacitor de 0.1 µF directo entre OUT y GND del LM35 sin consultar la hoja de datos.** La hoja de datos de TI dice que el LM35 solo soporta 50 pF sin precauciones; se corrigió por un amortiguador de 75 Ω + 1 µF.
21. Pidió en `tareas.md` un capacitor de 470 µF para las bombas que ya estaba puesto desde el 2026-11-14.
22. Dijo que el ADC del ESP32 mide desde ~150 mV "según Espressif" sin haberlo verificado.
23. El usuario dijo que el ESP32 guarda en la base, pero los logs mostraban `WiFi=sin conexión`. Queda sin prueba (tarea 3 de `tareas.md`).
24. Dijo que el LM35 "aguanta hasta 150 °C" sin saber la variante. Ese rango es solo del LM35 metálico; los de plástico TO-92 son C/CA (110 °C) o D (~100 °C). Corregido el 2026-11-17.
25. La documentación daba por hecho un cargador de "2 A o más"; el real es de 0.7 A (dato del usuario, 2026-11-17).

### Supuestos detectados en la auditoría del 2026-11-19

26. Afirmó "causa comprobada" (largo del cable de OUT) con solo tres corridas; después hubo saltos con otra causa.
27. Se ancló en el "desplazamiento de GND" (título 🔴 de la tarea 11e) cuando lo medido fue chico: 0.03–0.05 V y luego 0.10–0.11 V.
28. Completó de memoria el rango "0 a 100 °C" del LM35D (el texto extraído de la hoja se cortaba).
29. El "piso de ~150 mV según Espressif" sigue sin verificar; el firmware depende del piso **medido** (142 mV).
30. Recomendó capacitores de 100 µF y 47 µF sin dato que los respaldara; el usuario los quitó el 2026-11-19.
31. Resolvió síntomas en cadena (mediana, 3 lecturas, piso, descarte 400), cada uno justificado con la prueba del día, sin cerrar la causa raíz.
32. Trató "compila" y "una prueba estable" como cierre de una tarea.
33. Dejó textos viejos como si fueran verdad (fórmula ×0.806, 41 conexiones, "sin filtro", capacitores quitados). Corregidos el 2026-11-19.

---

## B. Puntos críticos

### 🔴 Seguridad física

- [ ] **1. Precalentamiento del MQ-7.** El 2026-11-13 estaba en `PRECALENTAMIENTO_MS = 0` (en un cambio sin commit), aunque la documentación y la web dicen 60 s. Con 0, el gas se evalúa con el sensor frío y pueden saltar falsas alarmas o una falla de sensor al arrancar.
  - **Revisión del 2026-11-14:** vuelve a estar en `60000`. Confirmar que se queda así en el commit.
  - **2026-11-16:** `60000` está en el commit `eead080` (verificado en el archivo, sin cambios pendientes en git).
- [ ] **2. Las bombas pueden trabajar en seco.** Con `CAUDAL_ML_POR_S = 0` no hay ningún bloqueo por falta de agua. Por ahora la única protección es vigilar el depósito a la vista.
- [ ] **3. Un reinicio hace que el sistema crea que el depósito está lleno.** Cualquier reinicio en medio de un incendio deja el agua en 100 % y las bombas apagadas hasta la siguiente lectura. Puede venir del watchdog, de una caída de tensión, del vigilante de red (a los 180 s) o del botón de la web. Cuando se calibre el caudal, esto se vuelve un riesgo real.
- [ ] **4. El ruido del LM35 genera alarmas falsas.** Hubo picos de 49–56 °C que encendieron las bombas sin calor real. **Desde el 2026-11-19 se filtra por software** (mediana, 3 lecturas para calor, antirrebote de falla): los síntomas están mitigados, la causa raíz no. Acciones:
  - **Una causa observada el 2026-11-16 (3 corridas): el largo del cable de OUT** (de saltos de hasta 20 °C en 10 s con 30 cm a menos de 2 °C con el LM35 junto al GPIO34). Detalle en `ESTADO_Y_HISTORIAL.md`, etapa 7. Los saltos del 2026-11-19 (hasta 197 y 314.5 °C, y los dos sensores cayendo juntos al piso) **no tienen causa comprobada**: tarea 11e.
  - Para el montaje final (LM35 lejos, cerca del fuego): par trenzado (OUT con GND) y amortiguador **75 Ω + 1 µF** de OUT a GND, según la hoja de datos de TI.
  - ~~Un capacitor de 0.1 µF entre OUT y GND.~~ **Incorrecto** según la hoja de datos (ver el supuesto 20).
  - El sensor lejos de los relés y las bombas.
  - Plan en `tareas.md`, tareas 11 a 11d.
- [ ] **5. Un relé pegado deja las bombas encendidas.** El software no puede apagarlo.
- [ ] **6. Fallas que nadie detecta:** si el MQ-7 deja de detectar, el buzzer se daña o una bomba se tapa, el sistema no avisa. Solo se descubren con las pruebas manuales del checklist.
- [ ] **7. El MQ-7 no es una alarma de CO certificada.** No tiene un ciclo real de calefacción.

### 🟠 Hardware sin verificar

- [ ] **8. La salida del MQ-7 puede llegar a 5 V** y entra en el GPIO35, que soporta 3.3 V. Puede dañar el pin. Medirla con el multímetro; si pasa de 3.3 V, poner un divisor 10k/20k y `FACTOR_DIVISOR_MQ7 = 1.5`.
- [ ] **9. Faltan los diodos flyback en las bombas.** Eso puede causar caídas de tensión (brownout) y es la causa probable de que la red se trabe. Poner un diodo 1N4007 por bomba.
  - **Corrección del 2026-11-16:** el capacitor de 470 µF ya está puesto desde el 2026-11-14. Los diodos dejan de ser "riesgo aceptado": se compran el 2026-11-17 (`tareas.md`, tarea 10).
- [ ] **10. El apagado del relé con `INPUT` no está probado** en este módulo. Si el relé se enciende con `INPUT`, usar `APAGAR_RELE_CON_INPUT = false`.

### 🟠 Estado del despliegue

- [x] **11. Hay cambios sin guardar en git.** ✅ 2026-11-16: commit `eead080` en `origin/main`, verificado sin `secrets.h` ni `.env.local`. Falta comprobar que Vercel lo publicó (`tareas.md`, tarea 4).
- [ ] **12. Variables de Vercel.** 🟡 2026-11-16: el usuario confirmó que están cargadas. Falta la prueba: la web carga datos sin 503 (`tareas.md`, tarea 4).
- [ ] **13. Falta la variable `URL_APP` en GitHub.** Hay que definirla y ejecutar el keepalive; si no corre, Supabase se pausa a los 7 días sin actividad.
- [ ] **14. No está confirmado que el firmware v4 esté en el ESP32.** Si no está, la v4 de la base rechaza sus envíos. La v4 de la base sí está verificada (sección C). Además, el banner del firmware todavía dice "v3" (`tareas.md`, tareas 19 y 23).
- [ ] **15. El arreglo de la red trabada no está validado.** Confirmar que el Monitor Serie muestra `[Red] OK · hace 1–6 s` durante más de 30 minutos.

### 🟡 Documentación inconsistente

- [x] **16. `ESTADO_Y_HISTORIAL.md` se contradecía sobre la v4.** ✅ Corregido el 2026-11-16 con la verificación real.
- [x] **17. `CONTEXTO_PROYECTO.md` estaba desactualizado** (encabezado "v3" y árbol incompleto). ✅ Corregido el 2026-11-16.
- [ ] **18. El precalentamiento debe coincidir en el código, la web y la documentación** (60 s). Ver el punto 1.

### 🟡 Seguridad informática (limitaciones aceptadas)

- [ ] **19. HTTPS sin validar el certificado:** el ESP32 usa `setInsecure()`.
- [ ] **20. `/api/estado` es público:** cualquiera puede ver el estado actual, pero no el historial.
- [ ] **21. El PIN de reinicio tiene poca protección:** solo 1 s de espera por intento y 1 comando cada 30 s. Usar un PIN de 8 caracteres o más.

### Pendientes operativos

- [ ] Medir el caudal real de las bombas (ml llenados en 10 s ÷ 10) y ajustar `CAUDAL_ML_POR_S` y `CAPACIDAD_ML`.
- [ ] Prueba completa con el checklist de `PLAN_CONTINGENCIAS.md`.
- [ ] Antes de cada commit: `git status` y comprobar que `secrets.h` y `.env.local` no aparecen.

---

## C. Verificado como correcto

- `secrets.h` y `.env.local` están ignorados por git, y no están en el commit `eead080` (2026-11-16).
- El esquema de la base no se toca (congelado desde la v4).
- **v4 aplicada (verificado el 2026-11-16 en Supabase):** tablas, 9 funciones (`registrar_lectura` con 14 parámetros, `mantenimiento_registros` con 1), 2 triggers activos, RLS activo en las 5 tablas, 0 policies, ningún permiso de tabla para `anon`/`authenticated`, `anon` solo ejecuta las 3 funciones RPC y los 2 cron programados. Detalle en `ESTADO_Y_HISTORIAL.md`, etapa 7.
- El `setup()` del firmware no se bloquea sin WiFi (leído en el código el 2026-11-15; falta la prueba con el equipo).
- El LM35 funciona bien con un cable de OUT corto (prueba del 2026-11-16).
