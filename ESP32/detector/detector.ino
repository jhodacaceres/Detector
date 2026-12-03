// ============================================================
//  Detector de Gas y Temperatura - ESP32 (v5, 2026-12-02)
//
//  - Control local SIEMPRE activo (con o sin WiFi): buzzer, bombas, control de agua.
//  - La red corre en otra tarea (core 0) y nunca bloquea las alarmas (core 1).
//  - Envía a Supabase por la RPC registrar_lectura (con token del dispositivo).
//  - Revisa comandos remotos (botón "Reiniciar" de la web).
//  - Valores EN VIVO cada 1 s por Supabase Realtime (WebSocket), solo mientras
//    alguien mira la web (la web avisa "mirando" cada 10 s). No se guardan en la base.
//    Requiere la librería "WebSockets" de Markus Sattler (Gestor de librerías).
//
//  Seguridad (2026-12-02): TLS con certificado validado (certificados.h) y cada envío
//  firmado con HMAC-SHA256 (HMAC_KEY en secrets.h; requiere supabase/migracion_v5.sql).
//  Lógica pura en logica.h (probada con ESP32/buscar_pin/buscar_pin.ino).
//  Credenciales en secrets.h (copiar desde secrets.example.h).
//  Documentación: contexto proyecto/CONTEXTO_PROYECTO.md y PLAN_CONTINGENCIAS.md
// ============================================================
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebSocketsClient.h>
#include <esp_task_wdt.h>
#include <esp_system.h>
#include <esp_arduino_version.h>
#include <time.h>
#include <Preferences.h>
#include "secrets.h"
#include "certificados.h"
#include "logica.h"

#ifndef HMAC_KEY
#error "Falta HMAC_KEY en secrets.h (ver secrets.example.h y supabase/migracion_v5.sql)"
#endif

// ---------------- Pines ----------------        
const int PIN_LM35   = 34;   // ADC1
const int PIN_MQ7    = 35;   // ADC1
const int PIN_BOMBA1 = 25;   // Relé IN1 (activo en LOW)
const int PIN_BOMBA2 = 26;   // Relé IN2 (activo en LOW)
const int PIN_BUZZER = 32;   // Transistor NPN (HIGH = suena). Era el 27: ese pin se dañó (no baja a 0 V)

// ---------------- Umbrales con histéresis ----------------
const float TEMP_ON  = 45.0;   // °C: enciende bombas
const float TEMP_OFF = 43.0;   // °C: apaga bombas
const int   LECTURAS_CALOR = 3; // lecturas seguidas necesarias para encender/apagar (≈ 3 s)
// F1 (decisión del usuario, 2026-12-02): con calor, las bombas funcionan 2 min y descansan 1 min,
// en ciclo mientras siga el calor. Evita que giren sin límite (caudal sin calibrar) si el LM35 falla.
const unsigned long BOMBA_ON_MS       = 120000;
const unsigned long BOMBA_DESCANSO_MS = 60000;
const float GAS_ON   = 0.60;   // V reales: activa alarma de gas (2026-11-19: reposo 0.14, encendedor 0.94-1.13)
const float GAS_OFF  = 0.45;   // V reales: desactiva alarma de gas (histéresis 0.15 V)

// Divisor de tensión en el MQ-7 (AOUT puede superar 3.3 V).
// Sin divisor: 1.0 | Con divisor 10k (arriba) / 20k (abajo): 1.5
const float FACTOR_DIVISOR_MQ7 = 1.0;

// ---------------- Validez de los sensores ----------------
const float TEMP_MIN_VALIDA = 1.0;     // por debajo: LM35 desconectado
const float TEMP_MAX_VALIDA = 125.0;   // por encima: entrada flotando o sensor dañado
// LÍMITE CONOCIDO (2026-11-19): esta condición NUNCA se cumple. El ADC no baja de ~0.14 V y en
// aire limpio el MQ-7 también lee 0.14 V, así que un MQ-7 desconectado NO se detecta por software.
// Se cubre con la prueba manual del encendedor (PLAN_CONTINGENCIAS.md). Se deja por si cambia el hardware.
const float GAS_MIN_VALIDO  = 0.01;
// 2026-11-19: el ADC no baja de 142 mV (14.2 °C), así que TEMP_MIN_VALIDA nunca detectaba un
// LM35 sin salida (se vieron 19 lecturas fijas en 14.2 con falla=0). Una lectura en el piso
// cuenta como falla cruda; el antirrebote (LECTURAS_FALLA) pide 3 seguidas para avisar.
// Limitación: con un ambiente real por debajo de ~14.5 °C también marcaría falla.
const float TEMP_PISO_ADC   = 14.5;    // °C: en o por debajo de esto, la lectura está en el piso del ADC
// Antirrebote de falla (2026-11-19): 3 lecturas seguidas para activar y para desactivar.
// Sin esto, cada parpadeo generaba una alerta y un Telegram de "Normalizado".
const int   LECTURAS_FALLA  = 3;

// ---------------- Agua (depósito limitado) ----------------
const float CAPACIDAD_ML    = 500.0;   // ajustar al depósito real
// Caudal REAL por bomba en ml/s. 0 = SIN CALIBRAR (todavía no medido).
// Sin calibrar: no se descuenta agua ni se bloquean las bombas (funcionan mientras
// haya calor) -> VIGILAR EL DEPÓSITO A LA VISTA. Para medirlo: una bomba llena un vaso
// durante 10 s; caudal = ml llenados / 10. Al poner el valor, el control de agua se activa solo.
const float CAUDAL_ML_POR_S = 0.0;
const float RESERVA_ML      = 50.0;    // nunca se consume (evita que las bombas trabajen en seco)
const int   NUM_BOMBAS      = 2;
const bool  AGUA_CALIBRADA  = CAUDAL_ML_POR_S > 0;

// Relé: apagar dejando el pin en alta impedancia (INPUT).
// Así un módulo de 5 V se apaga aunque el ESP32 trabaje a 3.3 V.
// Si tu módulo se ENCIENDE con INPUT, cambia a false (se apagará con HIGH).
const bool APAGAR_RELE_CON_INPUT = true;

// ---------------- Tiempos ----------------
const unsigned long PRECALENTAMIENTO_MS = 60000;  // MQ-7 sin evaluar al arrancar
const unsigned long LECTURA_MS          = 1000;   // lectura de sensores
const unsigned long ENVIO_MS            = 5000;   // envío periódico
const unsigned long COMANDO_MS          = 5000;   // revisión de comandos remotos
const unsigned long REINTENTO_WIFI_MS   = 30000;  // forzar reconexión si no conecta
const unsigned long RED_TRABADA_MS      = 60000;  // tarea de red sin "señal de vida": forzar reconexión
const unsigned long RED_REINICIO_MS     = 180000; // sigue trabada: reiniciar el ESP32
const unsigned long RED_REPORTE_MS      = 60000;  // mensaje de estado de la red en el Monitor Serie
const unsigned long VIVO_MS             = 1000;   // valores en vivo mientras alguien mira la web
const unsigned long VIVO_ESPECTADOR_MS  = 30000;  // sin aviso "mirando" en 30 s: se deja de transmitir
const unsigned long VIVO_HEARTBEAT_MS   = 25000;  // latido del canal Realtime (si no, el servidor lo cierra)
const uint32_t      WDT_TIMEOUT_S       = 10;     // watchdog
const int           MAX_EVENTOS         = 50;     // buffer de eventos sin red

// ---------------- Tipos ----------------
struct Lectura {
  float  temp;
  float  gas_v;
  bool   calor, gas, falla, sin_agua, precalentando;
  float  agua_ml;
  unsigned long creadoMs;   // millis() al tomar la lectura (para saber su antigüedad)
};

// ---------------- Estado (solo lo toca el loop, core 1) ----------------
float temp = 0, gasV = 0;
bool  calor = false, gas = false, falla = false, sinAgua = false, precalentando = true;
bool  bombasEncendidas = false;
float aguaMl = CAPACIDAD_ML;
bool  prevCalor = false, prevGas = false, prevFalla = false, prevSinAgua = false;
unsigned long ultimaLectura = 0, ultimoEnvio = 0, ultimoTickAgua = 0;
Histeresis  histCalor(TEMP_ON, TEMP_OFF, LECTURAS_CALOR);   // logica.h
Antirrebote antiFalla(LECTURAS_FALLA);                      // logica.h
CicloBombas cicloBombas(BOMBA_ON_MS, BOMBA_DESCANSO_MS);    // logica.h (F1)
Preferences prefs;                                          // F2: estado que sobrevive a un reinicio

// Compartido entre tareas (escrito por la red, leído por el loop)
volatile unsigned long latidoRed     = 0;   // "señal de vida": la tarea de red no está trabada
volatile unsigned long ultimoEnvioOk = 0;   // último dato guardado con éxito (0 = ninguno)
volatile unsigned long latidoVivo    = 0;   // "señal de vida" de la tarea en vivo

QueueHandle_t colaUltima;    // última lectura periódica (largo 1)
QueueHandle_t colaVivo;      // lectura más reciente para el canal en vivo (largo 1)
QueueHandle_t colaEventos;   // cambios de estado pendientes de envío

// ============================================================
//  Sensores (fórmulas en uso, sin cambios)
// ============================================================
// Mediana de 5 lecturas (2 ms entre cada una): descarta lecturas sueltas falsas.
// Motivo (2026-11-19): con las bombas encendidas aparecieron caídas de una sola muestra
// (202 y 142 mV en el LM35) y antes una lectura suelta encendió las bombas. No cambia la fórmula.
float medianaMilliVolts(int pin) {
  int v[5];
  for (int i = 0; i < 5; i++) {
    v[i] = analogReadMilliVolts(pin);
    if (i < 4) delay(2);
  }
  return medianaDe5(v);                     // logica.h
}

float leerTemperatura() {
  float lectemp = medianaMilliVolts(PIN_LM35);
  return lectemp / 10.0;   // LM35: 10 mV/°C (TI SNIS159H). Corregido 2026-11-19: antes *3.3/4095*100 (80.6 % del real)
}

float leerGas() {
  float lecmq7 = medianaMilliVolts(PIN_MQ7);
  return (lecmq7 / 1000.0) * FACTOR_DIVISOR_MQ7;   // V reales en el pin. Corregido 2026-11-19: antes *3.3/4095 (80.6 % del real)
}

// ============================================================
//  Actuadores
// ============================================================
void apagarRele(int pin) {
  if (APAGAR_RELE_CON_INPUT) {
    pinMode(pin, INPUT);
  } else {
    digitalWrite(pin, HIGH);
    pinMode(pin, OUTPUT);
  }
}

void encenderRele(int pin) {
  digitalWrite(pin, LOW);   // primero el nivel, luego la salida: sin pulsos
  pinMode(pin, OUTPUT);
}

void aplicarBombas(bool encender) {
  if (encender == bombasEncendidas) return;
  if (encender) { encenderRele(PIN_BOMBA1); encenderRele(PIN_BOMBA2); }
  else          { apagarRele(PIN_BOMBA1);   apagarRele(PIN_BOMBA2); }
  bombasEncendidas = encender;
  Serial.println(encender ? ">> Bombas ENCENDIDAS" : ">> Bombas APAGADAS");
}

// Patrones del buzzer (prioridad: gas > falla > sin agua)
void actualizarBuzzer(unsigned long ahora) {
  bool on = false;
  if (gas) {
    on = true;                                       // gas: continuo
  } else if (falla) {
    unsigned long f = ahora % 1000;                  // falla: 2 pitidos cortos por segundo
    on = (f < 100) || (f >= 200 && f < 300);
  } else if (sinAgua) {
    on = (ahora % 2000) < 1000;                      // sin agua: largo y alterno
  }
  digitalWrite(PIN_BUZZER, on ? HIGH : LOW);
}

// ============================================================
//  Lecturas y eventos
// ============================================================
float autonomiaSegundos() {
  if (!AGUA_CALIBRADA) return 0;
  float util = aguaMl - RESERVA_ML;
  if (util < 0) util = 0;
  return util / (NUM_BOMBAS * CAUDAL_ML_POR_S);
}

Lectura armarLectura() {
  Lectura l;
  l.temp = temp;
  l.gas_v = gasV;
  l.calor = calor;
  l.gas = gas;
  l.falla = falla;
  l.sin_agua = sinAgua;
  l.precalentando = precalentando;
  l.agua_ml = aguaMl;
  l.creadoMs = millis();
  return l;
}

// Guarda el evento; si el buffer está lleno, descarta el más antiguo.
void encolarEvento() {
  Lectura l = armarLectura();
  if (xQueueSend(colaEventos, &l, 0) != pdTRUE) {
    Lectura descartada;
    xQueueReceive(colaEventos, &descartada, 0);
    xQueueSend(colaEventos, &l, 0);
    Serial.println("[Buffer] Lleno: se descartó el evento más antiguo");
  }
}

void revisarCambios() {
  if (calor != prevCalor) {
    prefs.putBool("calor", calor);   // F2: solo al cambiar (no en cada lectura: cuida la flash)
  }
  if (calor != prevCalor || gas != prevGas || falla != prevFalla || sinAgua != prevSinAgua) {
    encolarEvento();
    prevCalor = calor; prevGas = gas; prevFalla = falla; prevSinAgua = sinAgua;
  }
}

void controlAgua(unsigned long ahora) {
  float dt = (ahora - ultimoTickAgua) / 1000.0;
  ultimoTickAgua = ahora;
  if (!AGUA_CALIBRADA || !bombasEncendidas) return;   // sin calibrar: no se inventa el consumo

  aguaMl -= NUM_BOMBAS * CAUDAL_ML_POR_S * dt;
  if (aguaMl <= RESERVA_ML) {
    if (aguaMl < 0) aguaMl = 0;
    sinAgua = true;
    aplicarBombas(false);
    Serial.println("!! SIN AGUA: bombas bloqueadas. Recargar el depósito y reiniciar (web o botón EN).");
    revisarCambios();
  }
}

void cicloSensores(unsigned long ahora) {
  temp = leerTemperatura();
  gasV = leerGas();
  precalentando = ahora < PRECALENTAMIENTO_MS;

  // Fallas CRUDAS (una sola lectura). El estado "falla" que se avisa lleva antirrebote más abajo.
  bool fallaTemp = (temp < TEMP_MIN_VALIDA) || (temp > TEMP_MAX_VALIDA) || (temp <= TEMP_PISO_ADC);
  bool fallaGas  = !precalentando && (gasV < GAS_MIN_VALIDO);

  // Calor con histéresis. Si el LM35 falla, se conserva el último estado:
  // en un incendio el sensor puede quemarse y las bombas deben seguir.
  // 2026-11-19: hacen falta LECTURAS_CALOR lecturas seguidas (1 por segundo) para encender
  // o apagar. Lecturas sueltas de 46-58 °C (contacto flojo del LM35) encendieron las bombas
  // 4 veces, y con las bombas encendidas hubo caídas sueltas que podrían apagarlas en un incendio.
  if (!fallaTemp) calor = histCalor.actualizar(temp);   // logica.h: misma lógica, ahora probada

  // Gas con histéresis (no se evalúa durante el precalentamiento)
  if (precalentando || fallaGas) {
    gas = false;
  } else {
    if (!gas && gasV > GAS_ON)  gas = true;
    else if (gas && gasV < GAS_OFF) gas = false;
  }

  // Antirrebote: LECTURAS_FALLA lecturas crudas seguidas para activar y para desactivar
  falla = antiFalla.actualizar(fallaTemp || fallaGas);   // logica.h

  // F1: ciclo 2 min encendidas / 1 min de descanso mientras haya calor
  bool descansoAntes = cicloBombas.enDescanso;
  bool encender = cicloBombas.actualizar(calor && !sinAgua, ahora);
  if (cicloBombas.enDescanso != descansoAntes)
    Serial.println(cicloBombas.enDescanso ? ">> Bombas en DESCANSO (1 min): sigue el calor"
                                          : ">> Bombas REANUDAN (2 min)");
  aplicarBombas(encender);
  revisarCambios();

  Lectura vivo = armarLectura();
  xQueueOverwrite(colaVivo, &vivo);   // siempre la más reciente; la tarea en vivo decide si se envía

  if (ahora - ultimoEnvio >= ENVIO_MS) {
    ultimoEnvio = ahora;
    Lectura l = armarLectura();
    xQueueOverwrite(colaUltima, &l);
  }

  char textoAgua[24];
  if (AGUA_CALIBRADA) snprintf(textoAgua, sizeof(textoAgua), "%.0f ml%s", aguaMl, sinAgua ? " SIN AGUA" : "");
  else                snprintf(textoAgua, sizeof(textoAgua), "sin calibrar");
  Serial.printf("Temp: %.2f °C | Gas (V): %.2f%s | calor=%d gas=%d falla=%d | agua=%s | WiFi=%s\n",
                temp, gasV, precalentando ? " (precalentando)" : "",
                calor, gas, falla, textoAgua,
                WiFi.status() == WL_CONNECTED ? "ok" : "sin conexión");
}

// ============================================================
//  Red (tarea en core 0)
// ============================================================
const char* b(bool v) { return v ? "true" : "false"; }

int llamarRPC(WiFiClientSecure& cliente, const char* funcion, const String& cuerpo, String* respuesta) {
  HTTPClient http;
  String url = String(SUPABASE_URL) + "/rest/v1/rpc/" + funcion;
  // Conexión NUEVA en cada envío: reutilizar una conexión TLS que el servidor
  // cerró por inactividad puede dejar el ESP32 esperando para siempre.
  http.setReuse(false);
  if (!http.begin(cliente, url)) { cliente.stop(); return -1; }
  http.setConnectTimeout(3000);
  http.setTimeout(3000);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("apikey", SUPABASE_KEY);
  http.addHeader("Authorization", String("Bearer ") + SUPABASE_KEY);

  int codigo = http.POST(cuerpo);
  if (codigo > 0) {
    String cuerpoResp = http.getString();
    if (respuesta) *respuesta = cuerpoResp;
    if (codigo >= 300) Serial.printf("[Supabase] %s -> HTTP %d: %s\n", funcion, codigo, cuerpoResp.c_str());
  } else {
    char err[96] = "";
    cliente.lastError(err, sizeof(err));   // con S1, un certificado inválido aparece aquí
    Serial.printf("[Supabase] %s -> error de conexión (%d) %s\n", funcion, codigo, err);
  }
  http.end();
  cliente.stop();   // cerrar siempre: la próxima llamada abre una conexión limpia
  return codigo;
}

// Devuelve 1 = guardado, 0 = falló (reintentar), -1 = la base rechazó el dato (descartar).
// 2026-11-19: un evento con 314.5 °C (fuera del rango -50..300 de registrar_lectura) volvía
// con HTTP 400 y, al reintentarse para siempre, bloqueaba todos los envíos siguientes.
// Solo se descarta con 400 (dato inválido, errcode 22003). 429 y errores de conexión se reintentan.
int enviarLectura(WiFiClientSecure& cliente, const Lectura& l) {
  // S6: la firma necesita la hora real (NTP). Sin hora todavía, se reintenta más tarde.
  time_t ts = time(nullptr);
  if (ts < 1700000000) return 0;
  char tempTxt[16], gasTxt[16], cadena[128], firma[65];
  snprintf(tempTxt, sizeof(tempTxt), "%.2f", limitar(l.temp, TEMP_MIN_VALIDA, TEMP_MAX_VALIDA));
  snprintf(gasTxt,  sizeof(gasTxt),  "%.2f", l.gas_v);
  cadenaFirma(cadena, sizeof(cadena), (uint32_t)ts, tempTxt, gasTxt,
              l.calor, l.gas, l.falla, l.sin_agua, l.precalentando);
  if (!firmaHmac(HMAC_KEY, cadena, firma)) { Serial.println("[Red] No se pudo calcular la firma HMAC"); return 0; }

  String json = "{\"p_token\":\"" + String(DEVICE_TOKEN) + "\"";
  json += ",\"p_ts\":" + String((uint32_t)ts);
  json += ",\"p_firma\":\"" + String(firma) + "\"";
  // 2026-11-19: una lectura imposible (p. ej. 314.5 °C) hacía que la base rechazara el registro
  // (rango -50..300) y el evento de falla nunca llegaba: sin alerta ni Telegram. Fuera del rango
  // válido del sensor se envía limitada a [TEMP_MIN_VALIDA, TEMP_MAX_VALIDA] (1..125); el valor
  // límite no es una medición, la marca de falla indica que la lectura es inválida.
  json += ",\"p_temperatura\":"   + String(tempTxt);   // mismo texto que se firmó
  json += ",\"p_gas\":"           + String(gasTxt);
  json += ",\"p_calor\":"         + String(b(l.calor));
  json += ",\"p_alerta_gas\":"    + String(b(l.gas));
  json += ",\"p_falla\":"         + String(b(l.falla));
  json += ",\"p_sin_agua\":"      + String(b(l.sin_agua));
  json += ",\"p_precalentando\":" + String(b(l.precalentando));
  if (AGUA_CALIBRADA) json += ",\"p_agua_ml\":" + String(l.agua_ml, 1);   // sin calibrar: se guarda null
  // Configuración del depósito: la base la guarda en "dispositivos", no en cada lectura
  json += ",\"p_capacidad_ml\":"    + String(CAPACIDAD_ML, 1);
  json += ",\"p_caudal_ml_por_s\":" + String(CAUDAL_ML_POR_S, 2);
  json += ",\"p_reserva_ml\":"      + String(RESERVA_ML, 1);
  json += ",\"p_num_bombas\":"      + String(NUM_BOMBAS);
  // Hora: una lectura reciente usa la hora de Supabase (siempre exacta).
  // Solo un evento que esperó sin red (más de 15 s) envía su hora, calculada
  // con el reloj NTP del ESP32 menos su antigüedad.
  unsigned long edadMs = millis() - l.creadoMs;
  time_t ahoraEpoch = time(nullptr);
  if (edadMs > 15000 && ahoraEpoch > 1700000000) {
    time_t momento = ahoraEpoch - (time_t)(edadMs / 1000);
    char buf[25];
    struct tm t;
    gmtime_r(&momento, &t);
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &t);
    json += ",\"p_fecha\":\"" + String(buf) + "\"";
  }
  json += "}";

  int codigo = llamarRPC(cliente, "registrar_lectura", json, nullptr);
  if (codigo >= 200 && codigo < 300) return 1;
  if (codigo == 400) {
    Serial.printf("[Red] Dato rechazado por la base (temp %.1f, gas %.2f): se descarta para no bloquear los envíos\n",
                  l.temp, l.gas_v);
    return -1;
  }
  return 0;
}

void revisarComandos(WiFiClientSecure& cliente) {
  String resp;
  String cuerpo = "{\"p_token\":\"" + String(DEVICE_TOKEN) + "\"}";
  if (llamarRPC(cliente, "obtener_comando", cuerpo, &resp) != 200) return;
  if (resp.indexOf("\"comando\":\"reiniciar\"") < 0) return;

  int i = resp.indexOf("\"id\":");
  if (i < 0) return;
  long id = resp.substring(i + 5).toInt();

  String confirmar = "{\"p_token\":\"" + String(DEVICE_TOKEN) + "\",\"p_id\":" + String(id) + "}";
  int codigo = llamarRPC(cliente, "confirmar_comando", confirmar, nullptr);
  if (codigo >= 200 && codigo < 300) {
    Serial.println(">> Comando remoto: reiniciando (depósito recargado)...");
    delay(200);
    ESP.restart();
  }
}

void tareaRed(void* parametro) {
  WiFiClientSecure cliente;
  // S1 (2026-12-02): se valida el certificado de Supabase con las autoridades raíz de certificados.h.
  // Antes era setInsecure(): alguien en la misma red podía interceptar el token.
  cliente.setCACert(CA_SUPABASE);
  cliente.setHandshakeTimeout(5);

  bool ntpConfigurado = false;
  unsigned long espera = 0, inicioEspera = 0, ultimoComando = 0, ultimoIntentoWifi = millis();
  unsigned long ultimoReporte = millis();

  for (;;) {
    latidoRed = millis();   // si esto deja de actualizarse, el loop sabe que la red se trabó

    // Reporte periódico: permite ver en el Monitor Serie que la red sigue viva
    if (millis() - ultimoReporte >= RED_REPORTE_MS) {
      ultimoReporte = millis();
      if (ultimoEnvioOk == 0) Serial.println("[Red] Aún no se ha guardado ningún dato");
      else Serial.printf("[Red] OK · último dato guardado hace %lu s\n", (millis() - ultimoEnvioOk) / 1000);
    }

    if (WiFi.status() != WL_CONNECTED) {
      if (millis() - ultimoIntentoWifi >= REINTENTO_WIFI_MS) {
        ultimoIntentoWifi = millis();
        WiFi.disconnect();
        WiFi.begin(WIFI_SSID, WIFI_PASS);
      }
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    ultimoIntentoWifi = millis();

    if (!ntpConfigurado) {
      configTime(-4 * 3600, 0, "pool.ntp.org", "time.google.com");   // Bolivia: UTC-4
      ntpConfigurado = true;
    }
    // S1 y S6 necesitan la hora real (validez del certificado y firma). Sin hora no se envía.
    if (time(nullptr) < 1700000000) {
      static bool avisado = false;
      if (!avisado) { Serial.println("[Red] Esperando la hora por NTP (necesaria para TLS y la firma)"); avisado = true; }
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }

    if (espera > 0 && millis() - inicioEspera < espera) {
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }

    bool ok = true;
    Lectura l;

    // 1. Eventos pendientes (incluye los guardados mientras no había red)
    while (ok && xQueueReceive(colaEventos, &l, 0) == pdTRUE) {
      latidoRed = millis();
      int r = enviarLectura(cliente, l);
      if (r == 0) { ok = false; xQueueSendToFront(colaEventos, &l, 0); }   // reintentar más tarde
      else {                                                               // guardado (1) o descartado (-1)
        if (r == 1) ultimoEnvioOk = millis();
        vTaskDelay(pdMS_TO_TICKS(1100));   // la RPC acepta 1 envío por segundo
      }
    }

    // 2. Última lectura periódica
    latidoRed = millis();
    if (ok && xQueueReceive(colaUltima, &l, 0) == pdTRUE) {
      int r = enviarLectura(cliente, l);
      if (r == 0) ok = false;
      else {
        if (r == 1 && ultimoEnvioOk == 0)   // F3: primera vez que todo el camino funciona
          Serial.println("AUTOPRUEBA red: WiFi OK · hora NTP OK · TLS con certificado OK · firma aceptada");
        if (r == 1) ultimoEnvioOk = millis();
        vTaskDelay(pdMS_TO_TICKS(1100));
      }
    }
    latidoRed = millis();

    // 3. Comandos remotos
    if (ok && millis() - ultimoComando >= COMANDO_MS) {
      ultimoComando = millis();
      revisarComandos(cliente);
    }

    if (ok) {
      espera = 0;
    } else {
      espera = (espera == 0) ? 5000 : min(espera * 2, 60000UL);
      inicioEspera = millis();
      Serial.printf("[Red] Fallo de envío, reintento en %lu s\n", espera / 1000);
    }
    vTaskDelay(pdMS_TO_TICKS(200));
  }
}

// ============================================================
//  En vivo: Supabase Realtime Broadcast (tarea en core 0)
//  Protocolo Phoenix sobre WebSocket: unirse al canal, latido cada 25 s,
//  escuchar "mirando" (web abierta) y enviar "lectura" cada 1 s.
// ============================================================
WebSocketsClient ws;
const char* CANAL_VIVO = "realtime:detector";
bool vivoUnido = false;                 // solo lo tocan la tarea en vivo y su callback (misma tarea)
unsigned long ultimoEspectador = 0;
unsigned long refVivo = 2;              // la referencia "1" es la del ingreso al canal

void enviarPhoenix(const char* topico, const char* evento, const String& payload) {
  String m = String("{\"topic\":\"") + topico + "\",\"event\":\"" + evento +
             "\",\"payload\":" + payload + ",\"ref\":\"" + String(refVivo++) + "\",\"join_ref\":\"1\"}";
  ws.sendTXT(m);
}

void alEventoVivo(WStype_t tipo, uint8_t* datos, size_t largo) {
  if (tipo == WStype_CONNECTED) {
    vivoUnido = false;
    String unirse = String("{\"topic\":\"") + CANAL_VIVO + "\",\"event\":\"phx_join\",\"ref\":\"1\",\"join_ref\":\"1\","
      "\"payload\":{\"config\":{\"broadcast\":{\"self\":false,\"ack\":false},\"presence\":{\"key\":\"\"},\"private\":false}}}";
    ws.sendTXT(unirse);
  } else if (tipo == WStype_DISCONNECTED) {
    if (vivoUnido) Serial.println("[Vivo] Canal desconectado (se reintenta solo)");
    vivoUnido = false;
  } else if (tipo == WStype_TEXT) {
    String m((const char*)datos, largo);
    if (m.indexOf("\"phx_reply\"") >= 0 && m.indexOf("\"ref\":\"1\"") >= 0) {
      vivoUnido = m.indexOf("\"status\":\"ok\"") >= 0;
      Serial.println(vivoUnido ? "[Vivo] Canal en vivo listo" : "[Vivo] El canal rechazó el ingreso");
    } else if (m.indexOf("\"broadcast\"") >= 0 && m.indexOf("mirando") >= 0) {
      if (ultimoEspectador == 0 || millis() - ultimoEspectador >= VIVO_ESPECTADOR_MS)
        Serial.println("[Vivo] Alguien mira la web: enviando cada 1 s");
      ultimoEspectador = millis();
    } else if (m.indexOf("\"phx_error\"") >= 0 || m.indexOf("\"phx_close\"") >= 0) {
      vivoUnido = false;
      ws.disconnect();   // la librería vuelve a conectar y se reingresa al canal
    }
  }
}

void tareaVivo(void* parametro) {
  String url = SUPABASE_URL;
  String host = url.substring(url.indexOf("//") + 2);
  String ruta = String("/realtime/v1/websocket?apikey=") + SUPABASE_KEY + "&vsn=1.0.0";
  bool iniciado = false, transmitiendo = false;
  unsigned long ultimoVivo = 0, ultimoLatido = 0;

  for (;;) {
    latidoVivo = millis();
    if (WiFi.status() != WL_CONNECTED) {
      vivoUnido = false;
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    if (!iniciado) {
      if (time(nullptr) < 1700000000) { vTaskDelay(pdMS_TO_TICKS(500)); continue; }   // TLS necesita la hora
      ws.beginSslWithCA(host.c_str(), 443, ruta.c_str(), CA_SUPABASE, "");   // S1: certificado validado
      ws.onEvent(alEventoVivo);
      ws.setReconnectInterval(5000);
      iniciado = true;
    }
    ws.loop();
    latidoVivo = millis();

    unsigned long ahora = millis();
    if (ws.isConnected() && ahora - ultimoLatido >= VIVO_HEARTBEAT_MS) {
      ultimoLatido = ahora;
      String latido = "{\"topic\":\"phoenix\",\"event\":\"heartbeat\",\"payload\":{},\"ref\":\"" + String(refVivo++) + "\"}";
      ws.sendTXT(latido);
    }

    // Solo se transmite mientras alguien mira la web (cuida la cuota mensual de Realtime)
    bool hayEspectador = ultimoEspectador != 0 && ahora - ultimoEspectador < VIVO_ESPECTADOR_MS;
    if (transmitiendo && !hayEspectador) Serial.println("[Vivo] Nadie mira la web: transmisión en pausa");
    transmitiendo = hayEspectador;

    Lectura l;
    if (vivoUnido && hayEspectador && ahora - ultimoVivo >= VIVO_MS &&
        xQueuePeek(colaVivo, &l, 0) == pdTRUE) {
      ultimoVivo = ahora;
      String p = "{\"type\":\"broadcast\",\"event\":\"lectura\",\"payload\":{";
      p += "\"t\":" + String(l.temp, 2);
      p += ",\"g\":" + String(l.gas_v, 2);
      p += ",\"calor\":" + String(b(l.calor));
      p += ",\"gas\":" + String(b(l.gas));
      p += ",\"falla\":" + String(b(l.falla));
      p += ",\"sin_agua\":" + String(b(l.sin_agua));
      p += ",\"precal\":" + String(b(l.precalentando));
      p += "}}";
      enviarPhoenix(CANAL_VIVO, "broadcast", p);
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

// Vigilante de la red: corre en el loop (core 1) porque una tarea trabada
// no puede vigilarse a sí misma. Solo actúa si la tarea de red deja de dar
// "señal de vida"; si Supabase falla, la tarea sigue viva reintentando y NO se reinicia nada.
void vigilarRed(unsigned long ahora) {
  static bool reconexionForzada = false;
  // Se vigilan las dos tareas de red: la de envíos (base) y la de valores en vivo
  unsigned long lr = latidoRed, lv = latidoVivo;
  unsigned long sinRed  = (ahora > lr) ? ahora - lr : 0;
  unsigned long sinVivo = (ahora > lv) ? ahora - lv : 0;
  unsigned long sinLatido = max(sinRed, sinVivo);
  const char* cual = (sinRed >= sinVivo) ? "de red" : "en vivo";

  if (sinLatido >= RED_REINICIO_MS) {
    Serial.printf("!! [Red] Tarea %s trabada hace %lu s: reiniciando el ESP32\n", cual, sinLatido / 1000);
    delay(100);
    ESP.restart();
  }
  if (sinLatido >= RED_TRABADA_MS && !reconexionForzada) {
    // Cortar el WiFi hace que la conexión trabada falle y la tarea de red continúe
    Serial.printf("!! [Red] Tarea %s trabada hace %lu s: forzando reconexión WiFi\n", cual, sinLatido / 1000);
    reconexionForzada = true;
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASS);
  }
  if (sinLatido < RED_TRABADA_MS && reconexionForzada) {
    reconexionForzada = false;
    Serial.println("[Red] Recuperada");
  }
}

// ============================================================
//  Arranque
// ============================================================
const char* motivoReinicio() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "encendido normal";
    case ESP_RST_SW:       return "reinicio por software (comando remoto)";
    case ESP_RST_EXT:      return "botón EN / reinicio externo";
    case ESP_RST_PANIC:    return "error del programa (panic)";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "WATCHDOG: el programa se colgó";
    case ESP_RST_BROWNOUT: return "CAÍDA DE TENSIÓN (brownout): revisar fuente, bombas, diodos y capacitor";
    default:               return "otro";
  }
}

void iniciarWatchdog() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  esp_task_wdt_config_t cfg = {};
  cfg.timeout_ms = WDT_TIMEOUT_S * 1000;
  cfg.idle_core_mask = 0;
  cfg.trigger_panic = true;
  if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) esp_task_wdt_init(&cfg);
#else
  esp_task_wdt_init(WDT_TIMEOUT_S, true);
#endif
  esp_task_wdt_add(NULL);   // vigila el loop
}

void setup() {
  // Estado seguro ANTES que nada: buzzer apagado y bombas apagadas
  digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_BUZZER, OUTPUT);
  apagarRele(PIN_BOMBA1);
  apagarRele(PIN_BOMBA2);

  Serial.begin(115200);
  delay(200);
  // Cambiar la fecha en cada cambio de firmware: así el Serial muestra qué versión corre en la placa.
  Serial.printf("\n=== Detector v5 · 2026-12-02 (TLS validado + firma HMAC + bombas 2/1 min + estado guardado + autoprueba) ===\nMotivo del reinicio: %s\n", motivoReinicio());

  // F2: recuperar el estado de calor (p. ej. un reinicio por caída de tensión en medio de un incendio)
  prefs.begin("detector", false);
  if (prefs.getBool("calor", false)) {
    histCalor.estado = true;
    calor = prevCalor = true;
    Serial.println("F2: había CALOR antes del reinicio -> bombas de nuevo encendidas; se apagan con 3 lecturas < 43 °C");
  }

  // F3: autoprueba de sensores (la de red se informa con el primer envío aceptado)
  {
    int mvT = (int)medianaMilliVolts(PIN_LM35), mvG = (int)medianaMilliVolts(PIN_MQ7);
    bool lm35ok = mvT / 10.0 > TEMP_PISO_ADC && mvT / 10.0 < TEMP_MAX_VALIDA;
    Serial.printf("AUTOPRUEBA sensores: LM35 %s (%d mV = %.1f C) · MQ-7 %.2f V (precalentando; desconectado no se detecta)\n",
                  lm35ok ? "OK" : "REVISAR: en el piso del ADC o fuera de rango", mvT, mvT / 10.0, mvG / 1000.0);
  }

  colaUltima  = xQueueCreate(1, sizeof(Lectura));
  colaEventos = xQueueCreate(MAX_EVENTOS, sizeof(Lectura));
  colaVivo    = xQueueCreate(1, sizeof(Lectura));

  iniciarWatchdog();

  // WiFi sin bloquear: el control local funciona aunque no haya red
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  latidoRed = millis();
  xTaskCreatePinnedToCore(tareaRed, "red", 12288, nullptr, 1, nullptr, 0);
  latidoVivo = millis();
  xTaskCreatePinnedToCore(tareaVivo, "vivo", 12288, nullptr, 1, nullptr, 0);

  aguaMl = CAPACIDAD_ML;   // al arrancar se asume el depósito recargado
  ultimoTickAgua = millis();
  if (AGUA_CALIBRADA) {
    Serial.printf("Depósito: %.0f ml | Autonomía con %d bombas: %.0f s\n",
                  CAPACIDAD_ML, NUM_BOMBAS, autonomiaSegundos());
  } else {
    Serial.println("⚠️ Caudal SIN CALIBRAR: control de agua desactivado. Las bombas funcionan mientras haya calor.");
    Serial.println("   Vigilar el depósito a la vista. Medir el caudal y ponerlo en CAUDAL_ML_POR_S.");
  }
  Serial.println("Precalentando MQ-7 (60 s): la alarma de gas se activa al terminar. La temperatura ya funciona.");
}

void loop() {
  esp_task_wdt_reset();
  unsigned long ahora = millis();

  controlAgua(ahora);
  vigilarRed(ahora);
  if (ahora - ultimaLectura >= LECTURA_MS) {
    ultimaLectura = ahora;
    cicloSensores(ahora);
  }
  actualizarBuzzer(ahora);

  delay(10);
}
