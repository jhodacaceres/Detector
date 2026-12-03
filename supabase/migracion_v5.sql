-- =====================================================================
--  Detector de Gas y Temperatura · Migración v5 (2026-12-02)
--
--  EXCEPCIÓN a la base congelada, aprobada por el usuario el 2026-12-02
--  para preparar la prueba de ciberseguridad. Solo AGREGA objetos y
--  reemplaza la RPC registrar_lectura. No borra tablas ni datos.
--  Después de esta migración la base vuelve a quedar congelada.
--
--  Qué agrega (detalle en contexto proyecto/SEGURIDAD_Y_ESTANDARES.md):
--    S3  intentos_pin: límite de intentos del PIN del botón Reiniciar.
--    S6  Firma HMAC-SHA256 en cada envío del ESP32 + protección contra repetición.
--    F4  Aviso por Telegram si el ESP32 deja de enviar datos (y cuando vuelve).
--
--  S2 (canal en vivo privado) NO se incluye: según la documentación de Supabase,
--  los canales privados son solo para clientes con sesión iniciada y el servidor
--  ignora las llaves sb_* como token. La web no tiene login. Ver SEGURIDAD_Y_ESTANDARES.md.
--
--  ANTES de ejecutar (si no, el ESP32 queda sin poder guardar datos):
--    1. Generar una clave HMAC aleatoria de 32+ caracteres.
--    2. Guardarla en Vault con el nombre hmac_dispositivo_<id> (paso 0 de abajo).
--    3. Poner la MISMA clave en ESP32/detector/secrets.h (HMAC_KEY) y subir el firmware nuevo.
--
--  Ejecutar en Supabase → SQL Editor. Al final hay consultas de verificación.
-- =====================================================================

-- ---------------------------------------------------------------------
-- 0. Clave HMAC del dispositivo (ejecutar UNA vez, aparte, con la clave real;
--    no guardes esta línea con la clave en ningún archivo)
-- ---------------------------------------------------------------------
-- select vault.create_secret('<CLAVE_HMAC_ALEATORIA>', 'hmac_dispositivo_1', 'Clave de firma del ESP32 (dispositivo 1)');
-- Para ver el id del dispositivo:  select id, nombre from public.dispositivos;

begin;

-- ---------------------------------------------------------------------
-- 1. Columnas nuevas en dispositivos
-- ---------------------------------------------------------------------
alter table public.dispositivos
  add column if not exists ultimo_ts         bigint,                         -- S6: última hora firmada aceptada (Unix)
  add column if not exists aviso_desconexion boolean not null default false; -- F4: ya se avisó "sin conexión"

-- ---------------------------------------------------------------------
-- 2. S3: intentos fallidos del PIN (solo los usa /api/comando con la secret key)
-- ---------------------------------------------------------------------
create table if not exists public.intentos_pin (
  id      bigint generated always as identity primary key,
  ip_hash text        not null,                 -- SHA-256 de la IP (no se guarda la IP)
  creado  timestamptz not null default now()
);
create index if not exists intentos_pin_ip_creado on public.intentos_pin (ip_hash, creado);
create index if not exists intentos_pin_creado    on public.intentos_pin (creado);
alter table public.intentos_pin enable row level security;   -- sin políticas: nadie externo la ve
revoke all on table public.intentos_pin from anon, authenticated;

-- Limpieza diaria: los intentos de más de 1 día no sirven para el límite
create or replace function public.limpiar_intentos_pin()
returns integer
language plpgsql
security definer
set search_path = public
as $$
declare v_borrados integer;
begin
  delete from public.intentos_pin where creado < now() - interval '1 day';
  get diagnostics v_borrados = row_count;
  return v_borrados;
end;
$$;
revoke all on function public.limpiar_intentos_pin() from public, anon, authenticated;
select cron.schedule('limpiar-intentos-pin', '30 7 * * *', $cron$select public.limpiar_intentos_pin();$cron$);

-- ---------------------------------------------------------------------
-- 3. S6: registrar_lectura con firma HMAC
--    Cadena firmada (idéntica en ESP32/detector/logica.h → cadenaFirma):
--      ts|temp|gas|calor|alerta_gas|falla|sin_agua|precalentando
--    temp y gas con 2 decimales; booleanos como true/false.
-- ---------------------------------------------------------------------
drop function if exists public.registrar_lectura(text, double precision, double precision, boolean, boolean,
  boolean, boolean, boolean, double precision, double precision, double precision, double precision, integer, timestamptz);

create or replace function public.registrar_lectura(
  p_token            text,
  p_temperatura      double precision,
  p_gas              double precision,
  p_calor            boolean,
  p_alerta_gas       boolean,
  p_ts               bigint,
  p_firma            text,
  p_falla            boolean          default false,
  p_sin_agua         boolean          default false,
  p_precalentando    boolean          default false,
  p_agua_ml          double precision default null,
  p_capacidad_ml     double precision default null,
  p_caudal_ml_por_s  double precision default null,
  p_reserva_ml       double precision default null,
  p_num_bombas       integer          default null,
  p_fecha            timestamptz      default null
)
returns void
language plpgsql
security definer
set search_path = public, extensions
as $$
declare
  v_id      integer;
  v_ultimo  timestamptz;
  v_ult_ts  bigint;
  v_clave   text;
  v_cadena  text;
  v_fecha   timestamptz := now();
begin
  select id, ultimo_envio, ultimo_ts into v_id, v_ultimo, v_ult_ts
    from public.dispositivos
   where token_hash = encode(extensions.digest(p_token, 'sha256'), 'hex')
     and activo
   for update;

  if v_id is null then
    raise exception 'Token inválido o dispositivo inactivo' using errcode = '42501';
  end if;

  -- Límite de frecuencia: 1 envío por segundo por dispositivo (HTTP 429)
  if v_ultimo is not null and now() - v_ultimo < interval '1 second' then
    raise exception 'Demasiadas solicitudes' using errcode = 'PT429';
  end if;

  -- S6: hora firmada reciente (±120 s) y siempre creciente (contra repetición)
  if p_ts is null or abs(extract(epoch from now()) - p_ts) > 120 then
    raise exception 'Firma vencida o reloj desfasado' using errcode = '28000';
  end if;
  if v_ult_ts is not null and p_ts <= v_ult_ts then
    raise exception 'Firma repetida' using errcode = '28000';
  end if;

  select decrypted_secret into v_clave from vault.decrypted_secrets where name = 'hmac_dispositivo_' || v_id;
  if v_clave is null then
    raise exception 'Falta la clave HMAC del dispositivo en Vault' using errcode = '28000';
  end if;

  v_cadena := p_ts::text
    || '|' || to_char(p_temperatura, 'FM999990.00')
    || '|' || to_char(p_gas, 'FM999990.00')
    || '|' || p_calor::text || '|' || p_alerta_gas::text || '|' || coalesce(p_falla, false)::text
    || '|' || coalesce(p_sin_agua, false)::text || '|' || coalesce(p_precalentando, false)::text;

  if p_firma is null or lower(p_firma) <> encode(extensions.hmac(v_cadena, v_clave, 'sha256'), 'hex') then
    raise exception 'Firma inválida' using errcode = '28000';
  end if;

  -- Validación de rangos (NaN también queda fuera)
  if p_temperatura is null or not (p_temperatura between -50 and 300) then
    raise exception 'Temperatura fuera de rango: %', p_temperatura using errcode = '22003';
  end if;
  if p_gas is null or not (p_gas between 0 and 5) then
    raise exception 'Gas fuera de rango: %', p_gas using errcode = '22003';
  end if;
  if p_agua_ml is not null and not (p_agua_ml between 0 and 1000000) then
    raise exception 'Agua fuera de rango: %', p_agua_ml using errcode = '22003';
  end if;

  if p_fecha is not null and p_fecha between now() - interval '24 hours' and now() + interval '1 minute' then
    v_fecha := p_fecha;
  end if;

  insert into public.registros (
    fecha, lectura_temperatura, lectura_gas, calor, gas, falla, sin_agua, precalentando, agua_ml, id_dispositivo
  ) values (
    v_fecha, p_temperatura, p_gas, p_calor, p_alerta_gas, p_falla, p_sin_agua, p_precalentando, p_agua_ml, v_id
  );

  update public.dispositivos
     set ultimo_envio    = now(),
         ultimo_ts       = p_ts,
         capacidad_ml    = coalesce(p_capacidad_ml, capacidad_ml),
         caudal_ml_por_s = coalesce(p_caudal_ml_por_s, caudal_ml_por_s),
         reserva_ml      = coalesce(p_reserva_ml, reserva_ml),
         num_bombas      = coalesce(p_num_bombas, num_bombas)
   where id = v_id;
end;
$$;

revoke all on function public.registrar_lectura(text, double precision, double precision, boolean, boolean,
  bigint, text, boolean, boolean, boolean, double precision, double precision, double precision, double precision,
  integer, timestamptz) from public, anon, authenticated;
grant execute on function public.registrar_lectura(text, double precision, double precision, boolean, boolean,
  bigint, text, boolean, boolean, boolean, double precision, double precision, double precision, double precision,
  integer, timestamptz) to anon;

-- ---------------------------------------------------------------------
-- 4. F4: aviso "ESP32 sin conexión" y "reconectado" por Telegram
--    El ESP32 envía una lectura cada 5 s AUNQUE no haya alarmas, y cada envío
--    actualiza ultimo_envio. Por eso "sin fallos" no se confunde con "sin conexión":
--    solo avisa si no llega NINGÚN dato en 3 minutos.
-- ---------------------------------------------------------------------
create or replace function public.revisar_conexion()
returns void
language plpgsql
security definer
set search_path = public
as $$
declare r record;
begin
  for r in select id, nombre, ultimo_envio, aviso_desconexion from public.dispositivos where activo loop
    if r.ultimo_envio is null then
      continue;   -- nunca envió: todavía no está instalado
    end if;
    if not r.aviso_desconexion and r.ultimo_envio < now() - interval '3 minutes' then
      perform public.enviar_telegram('⚠️ ' || r.nombre || ' SIN CONEXIÓN desde las '
        || to_char(r.ultimo_envio at time zone 'America/La_Paz', 'HH24:MI')
        || '. Revisar energía y WiFi. La alarma local (buzzer y bombas) sigue funcionando si tiene energía.');
      update public.dispositivos set aviso_desconexion = true where id = r.id;
    elsif r.aviso_desconexion and r.ultimo_envio >= now() - interval '3 minutes' then
      perform public.enviar_telegram('✅ ' || r.nombre || ' reconectado: vuelve a enviar datos.');
      update public.dispositivos set aviso_desconexion = false where id = r.id;
    end if;
  end loop;
end;
$$;
revoke all on function public.revisar_conexion() from public, anon, authenticated;
select cron.schedule('revisar-conexion', '* * * * *', $cron$select public.revisar_conexion();$cron$);

-- Permisos de las tablas (por si alguna cambió)
revoke all on table public.registros, public.alertas, public.dispositivos, public.comandos,
  public.registros_resumen, public.intentos_pin from anon, authenticated;

commit;

-- =====================================================================
--  Verificación (ejecutar después; cada consulta debe dar lo indicado)
-- =====================================================================
-- a) Columnas nuevas (2 filas):
--    select column_name from information_schema.columns
--     where table_schema = 'public' and table_name = 'dispositivos' and column_name in ('ultimo_ts', 'aviso_desconexion');
-- b) Tabla intentos_pin con RLS (rowsecurity = true):
--    select tablename, rowsecurity from pg_tables where schemaname = 'public' and tablename = 'intentos_pin';
-- c) anon solo puede ejecutar registrar_lectura, obtener_comando y confirmar_comando (3 filas):
--    select p.proname from pg_proc p join pg_namespace n on n.oid = p.pronamespace
--     where n.nspname = 'public' and has_function_privilege('anon', p.oid, 'execute');
-- d) Tareas programadas (deben aparecer revisar-conexion y limpiar-intentos-pin):
--    select jobname, schedule from cron.job order by jobname;
-- e) Clave HMAC presente (1 fila; no muestra la clave):
--    select name from vault.secrets where name like 'hmac_dispositivo_%';
-- f) Vector de prueba de la firma (debe coincidir con la prueba de buscar_pin.ino):
--    select encode(extensions.hmac('1764633600|25.10|0.14|false|false|false|false|false', 'clave-de-prueba', 'sha256'), 'hex');
