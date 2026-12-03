// ============================================================
//  F5 (2026-12-02): pruebas automáticas de la lógica del detector.
//  Prueba las MISMAS funciones que usa detector.ino (logica.h), con casos fijos.
//  No usa sensores, relés ni WiFi: se puede correr con el circuito desconectado.
//  Abrir el Monitor Serie a 115200: al final muestra "N/N PASAN".
// ============================================================
// Ruta absoluta: el IDE compila desde una carpeta temporal y una ruta relativa (../) no funcionaría.
#include "C:/Users/jhona/Desktop/Detector/ESP32/detector/logica.h"

const int PIN_BOMBA1 = 25, PIN_BOMBA2 = 26, PIN_BUZZER = 32;   // igual que detector.ino
int total = 0, pasan = 0;

void probar(const char* nombre, bool ok) {
  total++;
  if (ok) pasan++;
  Serial.printf("%s  %s\n", ok ? "PASA " : "FALLA", nombre);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== Pruebas de logica.h (detector v5) ===");

  // --- Mediana de 5 ---
  { int v[5] = {295, 142, 296, 294, 297}; probar("mediana descarta una caída al piso (142 mV)", medianaDe5(v) == 295); }
  { int v[5] = {295, 3145, 296, 294, 297}; probar("mediana descarta un pico al tope (3145 mV)", medianaDe5(v) == 296); }
  { int v[5] = {142, 142, 142, 300, 300}; probar("mediana NO tapa una falla de 3 de 5 muestras", medianaDe5(v) == 142); }

  // --- Calor: 45/43 °C con 3 lecturas seguidas ---
  {
    Histeresis h(45.0, 43.0, 3);
    h.actualizar(30); bool a = h.actualizar(60); bool b = h.actualizar(30);
    probar("una lectura suelta de 60 °C NO enciende", !a && !b);
  }
  {
    Histeresis h(45.0, 43.0, 3);
    bool a = h.actualizar(46.9), b = h.actualizar(53.8), c = h.actualizar(62.5);
    probar("3 lecturas seguidas > 45 encienden (46.9, 53.8, 62.5)", !a && !b && c);
  }
  {
    Histeresis h(45.0, 43.0, 3);
    h.actualizar(50); h.actualizar(50); h.actualizar(50);
    bool a = h.actualizar(43.0), b = h.actualizar(43.0), c = h.actualizar(43.0);
    probar("43.0 °C exacto NO cuenta para apagar", a && b && c);
  }
  {
    Histeresis h(45.0, 43.0, 3);
    h.actualizar(50); h.actualizar(50); h.actualizar(50);
    bool a = h.actualizar(42.1), b = h.actualizar(41.6), c = h.actualizar(41.2);
    probar("3 lecturas seguidas < 43 apagan (42.1, 41.6, 41.2)", a && b && !c);
  }
  {
    Histeresis h(45.0, 43.0, 3);
    h.actualizar(50); h.actualizar(50); h.actualizar(50);
    h.actualizar(20); bool a = h.actualizar(50);
    probar("una caída suelta NO apaga las bombas en un incendio", a);
  }

  // --- Antirrebote de falla ---
  {
    Antirrebote f(3);
    bool a = f.actualizar(true), b = f.actualizar(false), c = f.actualizar(true);
    probar("falla parpadeante NO se avisa", !a && !b && !c);
  }
  {
    Antirrebote f(3);
    f.actualizar(true); f.actualizar(true); bool a = f.actualizar(true);
    f.actualizar(false); f.actualizar(false); bool b = f.actualizar(false);
    probar("falla: 3 seguidas la activan y 3 normales la quitan", a && !b);
  }

  // --- F1: ciclo de bombas 2 min / 1 min (tiempo simulado) ---
  {
    CicloBombas c(120000, 60000);
    bool t0   = c.actualizar(true, 0);
    bool t119 = c.actualizar(true, 119000);
    bool t120 = c.actualizar(true, 120000);   // empieza el descanso
    bool t179 = c.actualizar(true, 179000);
    bool t180 = c.actualizar(true, 180000);   // reanudan
    probar("bombas: 2 min encendidas, 1 min descanso, reanudan", t0 && t119 && !t120 && !t179 && t180);
  }
  {
    CicloBombas c(120000, 60000);
    c.actualizar(true, 0);
    bool sinCalor = c.actualizar(false, 5000);
    bool otraVez  = c.actualizar(true, 6000);
    probar("sin calor se apagan y el ciclo empieza de nuevo", !sinCalor && otraVez && !c.enDescanso);
  }

  // --- Temperatura limitada al enviar ---
  probar("limitar(314.5) = 125 (la base acepta el registro de falla)", limitar(314.5, 1.0, 125.0) == 125.0f);
  probar("limitar(29.5) no cambia una lectura normal", limitar(29.5, 1.0, 125.0) == 29.5f);

  // --- S6: firma HMAC (vector calculado en Python y en la consulta f de migracion_v5.sql) ---
  {
    char cadena[128], firma[65];
    cadenaFirma(cadena, sizeof(cadena), 1764633600UL, "25.10", "0.14", false, false, false, false, false);
    bool cadenaOk = strcmp(cadena, "1764633600|25.10|0.14|false|false|false|false|false") == 0;
    bool firmaOk = firmaHmac("clave-de-prueba", cadena, firma) &&
                   strcmp(firma, "2984ae6af492135cd7d7493861121197a3b1ac5a7078f0104242083586b20b27") == 0;
    probar("cadena canónica de la firma igual a la de la base", cadenaOk);
    probar("HMAC-SHA256 igual al calculado en Python", firmaOk);
  }

  Serial.printf("\n=== %d/%d PASAN %s ===\n", pasan, total, pasan == total ? "(todo bien)" : "<-- REVISAR LAS QUE FALLAN");

  // Relés apagados mientras no se pida la prueba de bombas
  pinMode(PIN_BOMBA1, INPUT); pinMode(PIN_BOMBA2, INPUT);
  digitalWrite(PIN_BUZZER, LOW); pinMode(PIN_BUZZER, OUTPUT);
  Serial.println("\nPrueba forzada de bombas (V5): escribe  b  y pulsa Enviar.");
  Serial.println("OJO: las bombas van a funcionar. Con agua en el depósito o con el COM desconectado (se oye el clic).");
}

// ============================================================
//  V5 (2026-12-02): prueba forzada del ciclo de bombas 2 min / 1 min.
//  Usa CicloBombas de logica.h (la misma que detector.ino) con "calor" simulado:
//  no hace falta fuego. Los relés se manejan igual que en detector.ino.
// ============================================================
void reles(bool encender) {
  if (encender) {
    digitalWrite(PIN_BOMBA1, LOW); pinMode(PIN_BOMBA1, OUTPUT);
    digitalWrite(PIN_BOMBA2, LOW); pinMode(PIN_BOMBA2, OUTPUT);
  } else {
    pinMode(PIN_BOMBA1, INPUT); pinMode(PIN_BOMBA2, INPUT);
  }
}

void pruebaBombas() {
  const unsigned long DURACION_MS = 240000;               // 4 min
  CicloBombas ciclo(120000, 60000);                       // mismos valores que detector.ino
  Serial.println("\n=== Prueba de bombas: 4 min con calor simulado ===");
  Serial.println("Esperado: ENCENDIDAS 0-120 s, DESCANSO 120-180 s, REANUDAN desde 180 s");
  unsigned long inicio = millis(), ultimoReporte = 0;
  bool antes = false;
  bool primera = true;
  while (millis() - inicio < DURACION_MS) {
    unsigned long t = millis() - inicio;
    bool encender = ciclo.actualizar(true, t);
    if (primera || encender != antes) {
      reles(encender);
      Serial.printf("[%3lu s] %s\n", t / 1000,
                    encender ? (primera ? "ENCENDIDAS" : "REANUDAN (2 min)") : "DESCANSO (1 min)");
      antes = encender;
      primera = false;
    }
    if (t - ultimoReporte >= 10000) {
      ultimoReporte = t;
      Serial.printf("[%3lu s] bombas %s\n", t / 1000, encender ? "encendidas" : "apagadas (descanso)");
    }
    delay(50);
  }
  reles(false);
  Serial.println("=== Fin de la prueba: bombas apagadas. Escribe b para repetir. ===");
}

void loop() {
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'b' || c == 'B') pruebaBombas();
  }
}
