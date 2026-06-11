#pragma once

#include <Arduino.h>

static const char WEB_UI_HTML[] PROGMEM = R"HTML(
<!doctype html>
<html lang="ru">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Air Monitoring</title>
  <style>
    :root {
      color-scheme: dark;
      --bg: #071015;
      --panel: #101d24;
      --line: #23404b;
      --text: #e9f5f4;
      --muted: #89a6aa;
      --ok: #37d67a;
      --warn: #f6cc4f;
      --bad: #ff5a5f;
      --info: #46c7f4;
    }
    * { box-sizing: border-box; }
    body {
      margin: 0;
      font-family: system-ui, -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif;
      background: var(--bg);
      color: var(--text);
    }
    main {
      width: min(960px, calc(100vw - 28px));
      margin: 18px auto 32px;
    }
    header {
      display: flex;
      align-items: end;
      justify-content: space-between;
      gap: 18px;
      padding: 18px 0;
      border-bottom: 1px solid var(--line);
    }
    h1 {
      margin: 0;
      font-size: clamp(26px, 6vw, 48px);
      letter-spacing: 0;
    }
    .subtitle { color: var(--muted); margin-top: 6px; }
    .status {
      min-width: 150px;
      text-align: center;
      padding: 10px 12px;
      border: 1px solid var(--line);
      background: var(--panel);
      border-radius: 8px;
      font-weight: 700;
    }
    .grid {
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(150px, 1fr));
      gap: 10px;
      margin-top: 18px;
    }
    .card {
      min-height: 104px;
      padding: 16px;
      border: 1px solid var(--line);
      background: var(--panel);
      border-radius: 8px;
    }
    .label {
      color: var(--muted);
      font-size: 13px;
      text-transform: uppercase;
    }
    .value {
      margin-top: 10px;
      font-size: 30px;
      font-weight: 800;
    }
    pre {
      overflow: auto;
      padding: 14px;
      border: 1px solid var(--line);
      border-radius: 8px;
      background: #050b0f;
      color: var(--muted);
    }
    [data-state="normal"] { color: var(--ok); }
    [data-state="warning"] { color: var(--warn); }
    [data-state="danger"], [data-state="sensor_error"] { color: var(--bad); }
    [data-state="no_connection"] { color: var(--info); }
  </style>
</head>
<body>
<main>
  <header>
    <div>
      <h1>AIR MONITORING</h1>
      <div class="subtitle">Беспроводной цифровой монитор воздуха</div>
    </div>
    <div id="status" class="status" data-state="no_connection">НЕТ СВЯЗИ</div>
  </header>

  <section class="grid">
    <article class="card"><div class="label">Температура</div><div id="temp" class="value">--</div></article>
    <article class="card"><div class="label">Влажность</div><div id="hum" class="value">--</div></article>
    <article class="card"><div class="label">CO2</div><div id="co2" class="value">--</div></article>
    <article class="card"><div class="label">PM2.5</div><div id="pm25" class="value">--</div></article>
    <article class="card"><div class="label">PM1 / PM10</div><div id="pmx" class="value">--</div></article>
    <article class="card"><div class="label">Давление</div><div id="pressure" class="value">--</div></article>
    <article class="card"><div class="label">Шум</div><div id="noise" class="value">--</div></article>
    <article class="card"><div class="label">BLE / возраст</div><div id="ble" class="value">--</div></article>
  </section>

  <h2>JSON</h2>
  <pre id="raw">{}</pre>
</main>

<script>
const statusRu = {
  normal: "НОРМА",
  warning: "ВНИМАНИЕ",
  danger: "ОПАСНО",
  sensor_error: "ОШИБКА",
  no_connection: "НЕТ СВЯЗИ"
};
function value(v, unit) {
  if (v === undefined || v === null || v < 0) return "--";
  return `${v} ${unit}`;
}
async function refresh() {
  try {
    const state = await fetch("/api/state", {cache: "no-store"}).then(r => r.json());
    const d = state.data || {};
    const s = state.status || "no_connection";
    document.getElementById("status").textContent = statusRu[s] || s;
    document.getElementById("status").dataset.state = s;
    document.getElementById("temp").textContent = value(d.temp, "°C");
    document.getElementById("hum").textContent = value(d.hum, "%");
    document.getElementById("co2").textContent = value(d.co2, "ppm");
    document.getElementById("pm25").textContent = value(d.pm25, "µg");
    document.getElementById("pmx").textContent = `${value(d.pm1, "µg")} / ${value(d.pm10, "µg")}`;
    document.getElementById("pressure").textContent = value(d.pressure, "mm");
    document.getElementById("noise").textContent = value(d.noise, "dB");
    document.getElementById("ble").textContent = `${state.ble_connected ? "OK" : "--"} / ${state.last_packet_age_ms} ms`;
    document.getElementById("raw").textContent = JSON.stringify(state, null, 2);
  } catch (err) {
    document.getElementById("status").textContent = "НЕТ СВЯЗИ";
    document.getElementById("status").dataset.state = "no_connection";
  }
}
refresh();
setInterval(refresh, 2000);
</script>
</body>
</html>
)HTML";
