// ============================================================
//  Lógica pura del detector (sin hardware): la usan detector.ino y las
//  pruebas automáticas de ESP32/buscar_pin/buscar_pin.ino (F5, 2026-12-02).
//  Si se cambia algo aquí, volver a correr las pruebas.
// ============================================================
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include "mbedtls/md.h"   // HMAC-SHA256 (viene con el núcleo del ESP32)

// Mediana de 5 valores (no modifica el arreglo original).
// Motivo (2026-11-19): con las bombas encendidas hubo caídas de una sola muestra.
inline int medianaDe5(const int entrada[5]) {
  int v[5];
  for (int i = 0; i < 5; i++) v[i] = entrada[i];
  for (int i = 1; i < 5; i++) {              // ordenar (inserción)
    int x = v[i], j = i - 1;
    while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; }
    v[j + 1] = x;
  }
  return v[2];
}

// Histéresis con confirmación: activa con n lecturas seguidas > on,
// desactiva con n lecturas seguidas < off. (Calor: 45/43 °C, n = 3.)
struct Histeresis {
  float on, off;
  int   n;
  bool  estado = false;
  int   arriba = 0, abajo = 0;
  Histeresis(float on_, float off_, int n_) : on(on_), off(off_), n(n_) {}
  bool actualizar(float v) {
    arriba = (v > on)  ? arriba + 1 : 0;
    abajo  = (v < off) ? abajo + 1  : 0;
    if (!estado && arriba >= n)     estado = true;
    else if (estado && abajo >= n)  estado = false;
    return estado;
  }
};

// Antirrebote de una condición booleana: n seguidas para activar y n para desactivar.
struct Antirrebote {
  int  n;
  bool estado = false;
  int  si = 0, no = 0;
  explicit Antirrebote(int n_) : n(n_) {}
  bool actualizar(bool cruda) {
    si = cruda ? si + 1 : 0;
    no = cruda ? 0 : no + 1;
    if (!estado && si >= n)      estado = true;
    else if (estado && no >= n)  estado = false;
    return estado;
  }
};

// F1 (decisión del usuario, 2026-12-02): mientras haya demanda (calor), las bombas
// funcionan onMs y descansan descansoMs, en ciclo. Sin demanda: apagadas y el ciclo se reinicia.
struct CicloBombas {
  unsigned long onMs, descansoMs;
  bool activo = false, enDescanso = false;
  unsigned long inicio = 0;
  CicloBombas(unsigned long on_, unsigned long d_) : onMs(on_), descansoMs(d_) {}
  // Devuelve true si las bombas deben estar encendidas en este momento.
  bool actualizar(bool demanda, unsigned long ahora) {
    if (!demanda) { activo = false; enDescanso = false; return false; }
    if (!activo)  { activo = true; enDescanso = false; inicio = ahora; }
    unsigned long t = ahora - inicio;
    if (!enDescanso && t >= onMs)           { enDescanso = true;  inicio = ahora; }
    else if (enDescanso && t >= descansoMs) { enDescanso = false; inicio = ahora; }
    return !enDescanso;
  }
};

// Limita un valor al rango [mn, mx].
inline float limitar(float v, float mn, float mx) { return v < mn ? mn : (v > mx ? mx : v); }

// S6: cadena que se firma con HMAC-SHA256. DEBE coincidir con registrar_lectura
// en supabase/migracion_v5.sql:  ts|temp|gas|calor|alerta_gas|falla|sin_agua|precalentando
// temp y gas ya formateados con 2 decimales (los MISMOS textos que van en el JSON).
inline int cadenaFirma(char* buf, size_t n, uint32_t ts, const char* tempTxt, const char* gasTxt,
                       bool calor, bool alertaGas, bool falla, bool sinAgua, bool precal) {
  return snprintf(buf, n, "%lu|%s|%s|%s|%s|%s|%s|%s", (unsigned long)ts, tempTxt, gasTxt,
                  calor ? "true" : "false", alertaGas ? "true" : "false", falla ? "true" : "false",
                  sinAgua ? "true" : "false", precal ? "true" : "false");
}

// S6: HMAC-SHA256 de msg con clave, en hexadecimal minúsculo (65 bytes con el fin de cadena).
// Devuelve false si mbedtls falla.
inline bool firmaHmac(const char* clave, const char* msg, char hex[65]) {
  uint8_t out[32];
  const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if (!info || mbedtls_md_hmac(info, (const unsigned char*)clave, strlen(clave),
                               (const unsigned char*)msg, strlen(msg), out) != 0) return false;
  for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", out[i]);
  return true;
}
