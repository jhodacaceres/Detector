// POST /api/comando   body: { "pin": "..." }
// Ordena al ESP32 reiniciarse (se usa después de recargar el depósito de agua).
// Protegido por ADMIN_PIN (variable de entorno de Vercel).
const crypto = require("crypto");
const { configuracion, consultar } = require("./_supabase");

const PIN_MIN = 12;           // PIN corto = fácil de adivinar (2026-12-02: de 8 a 12, recomendación S7)
const PIN_MAX = 128;          // nadie escribe más; evita procesar cuerpos enormes
const PEPPER_MIN = 32;        // largo mínimo de IP_PEPPER
const ESPERA_MIN_S = 30;      // anti-abuso entre comandos
const VIGENCIA_S = 120;       // el ESP32 ignora comandos más viejos
// S3 (2026-12-02): límite de intentos guardado en la base (tabla intentos_pin, migracion_v5.sql).
// En memoria no sirve: Vercel reinicia las funciones y el contador se pierde.
const VENTANA_MIN = 15;       // minutos que se miran hacia atrás
const MAX_POR_IP = 5;         // fallos por IP en la ventana
const MAX_GLOBAL = 30;        // fallos totales en la ventana (frena ataques desde muchas IP)

function pinCorrecto(recibido, esperado) {
  // Comparación en tiempo constante (hash para igualar longitudes)
  const a = crypto.createHash("sha256").update(String(recibido)).digest();
  const b = crypto.createHash("sha256").update(String(esperado)).digest();
  return crypto.timingSafeEqual(a, b);
}

// IP del cliente según Vercel (documentación de cabeceras de Vercel).
// 2026-12-02: se guarda su HMAC-SHA256 con la clave IP_PEPPER (solo en Vercel), no un SHA-256 simple:
// hay unos 4 300 millones de IPv4, así que un SHA-256 sin clave se revierte probándolas todas.
// Sin la clave, la tabla intentos_pin no sirve para averiguar ninguna IP.
function hashIp(req, pepper) {
  const h = req.headers || {};
  const ip = String(h["x-vercel-forwarded-for"] || h["x-real-ip"] || h["x-forwarded-for"] || "desconocida")
    .split(",")[0].trim();
  return crypto.createHmac("sha256", pepper).update(ip).digest("hex");
}

async function contarFallos(cfg, ipHash) {
  const desde = new Date(Date.now() - VENTANA_MIN * 60000).toISOString();
  const opciones = { method: "HEAD", headers: { Prefer: "count=exact" } };
  const contar = async (filtro) => {
    const r = await fetch(cfg.url + "/rest/v1/intentos_pin?select=id&creado=gte." + encodeURIComponent(desde) + filtro, {
      ...opciones,
      headers: { apikey: cfg.key, ...(cfg.key.startsWith("eyJ") ? { Authorization: "Bearer " + cfg.key } : {}), ...opciones.headers },
      signal: AbortSignal.timeout(5000)
    });
    if (!r.ok) throw new Error("Supabase HTTP " + r.status);
    const rango = r.headers.get("content-range") || "*/0";   // "0-4/5" o "*/0"
    return Number(rango.split("/")[1]) || 0;
  };
  const [porIp, global] = await Promise.all([contar("&ip_hash=eq." + ipHash), contar("")]);
  return { porIp, global };
}

module.exports = async function handler(req, res) {
  res.setHeader("Cache-Control", "no-store");
  if (req.method !== "POST") {
    res.setHeader("Allow", "POST");
    return res.status(405).json({ ok: false, mensaje: "Método no permitido" });
  }

  const cfg = configuracion();
  const adminPin = process.env.ADMIN_PIN;
  const pepper = process.env.IP_PEPPER;
  if (!cfg || !adminPin || adminPin.length < PIN_MIN || !pepper || pepper.length < PEPPER_MIN) {
    console.error(`Configuración incompleta: faltan variables, ADMIN_PIN tiene menos de ${PIN_MIN} caracteres ` +
                  `o IP_PEPPER tiene menos de ${PEPPER_MIN}`);
    return res.status(503).json({ ok: false, mensaje: "Servicio no disponible" });   // S5: sin detalles
  }

  const pin = req.body && typeof req.body.pin === "string" ? req.body.pin : "";
  if (pin.length > PIN_MAX) return res.status(400).json({ ok: false, mensaje: "PIN incorrecto" });
  const ipHash = hashIp(req, pepper);

  // S3: antes de comparar el PIN se revisa si esta IP (o el total) superó el límite.
  // Si la base no responde, se rechaza (falla cerrada): sin límite no se acepta ningún PIN.
  try {
    const { porIp, global } = await contarFallos(cfg, ipHash);
    if (porIp >= MAX_POR_IP || global >= MAX_GLOBAL) {
      return res.status(429).json({ ok: false, mensaje: `Demasiados intentos. Espera ${VENTANA_MIN} minutos.` });
    }
  } catch (error) {
    console.error(error);
    return res.status(503).json({ ok: false, mensaje: "Servicio no disponible" });
  }

  if (!pinCorrecto(pin, adminPin)) {
    try {
      await consultar(cfg, "intentos_pin", {
        method: "POST", headers: { Prefer: "return=minimal" }, body: JSON.stringify({ ip_hash: ipHash })
      });
    } catch (error) { console.error(error); }
    await new Promise((r) => setTimeout(r, 1000));   // además frena cada intento
    return res.status(401).json({ ok: false, mensaje: "PIN incorrecto" });
  }

  try {
    const ultimos = await consultar(cfg, "comandos?select=creado,ejecutado&order=creado.desc&limit=1");
    if (ultimos.length) {
      const edad = (Date.now() - new Date(ultimos[0].creado).getTime()) / 1000;
      const pendiente = !ultimos[0].ejecutado && edad < VIGENCIA_S;
      if (edad < ESPERA_MIN_S || pendiente) {
        return res.status(429).json({
          ok: false,
          mensaje: pendiente
            ? "Ya hay un reinicio pendiente: espera a que el ESP32 lo ejecute"
            : `Espera ${Math.ceil(ESPERA_MIN_S - edad)} s antes de volver a intentarlo`
        });
      }
    }

    await consultar(cfg, "comandos", {
      method: "POST",
      headers: { Prefer: "return=minimal" },
      body: JSON.stringify({ comando: "reiniciar" })
    });

    return res.status(200).json({
      ok: true,
      mensaje: "Orden enviada: el ESP32 se reiniciará en unos segundos. El gas queda 60 s en precalentamiento."
    });
  } catch (error) {
    console.error(error);
    return res.status(503).json({ ok: false, mensaje: "Servicio no disponible" });
  }
};
