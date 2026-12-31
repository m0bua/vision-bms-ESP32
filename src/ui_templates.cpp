#include <Arduino.h>

extern const char UI_THEME_BASE_VARS[] PROGMEM = R"rawliteral(
  --bg:#121212;
  --text:#f2f2f2;
  --muted:#a8a8a8;
  --ok:#4caf50;
  --warn:#ffb74d;
  --bad:#ef5350;
  --accent:#557700;
  --accent-text:#b5d36b;
  --panel:#1d1d1d;
  --panel2:#262626;
  --line:#353535;
  --cell-low-bg:#181818;
  --cell-high-bg:#242424;
  --fill-low:#6e6e6e;
  --fill-mid:#9c9c9c;
  --fill-high:#d0d0d0;
)rawliteral";

extern const char UI_THEME_CUSTOM_VARS[] PROGMEM = "";

extern const char UI_SHARED_CSS[] PROGMEM = R"rawliteral(
  *{box-sizing:border-box}
    body{margin:0;font-family:Arial,Helvetica,sans-serif;background:var(--bg);color:var(--text)}
  .muted{color:var(--muted)}
  .ok{color:var(--ok)} .warn{color:var(--warn)} .bad{color:var(--bad)}
  button,.btn{appearance:none;display:inline-flex;align-items:center;justify-content:center;gap:6px;padding:8px 12px;border:1px solid var(--line);border-radius:10px;background:var(--panel2);color:var(--text);font:inherit;font-size:13px;font-weight:600;line-height:1.2;cursor:pointer;transition:border-color .15s ease,background .15s ease,opacity .15s ease}
  button:hover,.btn:hover{border-color:var(--accent);background:rgba(85,119,0,.14)}
  button:disabled,.btn:disabled{opacity:.55;cursor:wait}
  .btn.secondary{background:var(--panel2);color:var(--text)}
  a{color:var(--accent-text);text-decoration:none}
  .top-nav{display:flex;align-items:center;gap:10px;flex-wrap:wrap;justify-content:flex-end}
  .top-nav a{display:inline-flex;align-items:center;padding:6px 12px;border-radius:999px;border:1px solid var(--line);background:var(--panel2);color:var(--text);font-size:13px;line-height:1.2;white-space:nowrap}
  .top-nav a:hover{border-color:var(--accent)}
  .top-nav .active{display:inline-flex;align-items:center;padding:6px 12px;border-radius:999px;border:1px solid var(--accent);background:rgba(85,119,0,.18);color:var(--accent-text);font-size:13px;line-height:1.2;white-space:nowrap;pointer-events:none;cursor:default}
  .reg-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(9.5em,1fr));gap:12px;margin-top:12px}
  .can-grid{grid-template-columns:repeat(auto-fill,minmax(18.5em,1fr))}
  .reg-card,.can-card{padding:12px;border-radius:14px;background:var(--panel2);border:1px solid var(--line);display:flex;flex-direction:column;gap:4px;position:relative;overflow:hidden}
  .reg-line{line-height:1.35}.reg-code,.reg-dec{word-break:break-word}.reg-code{font:12px Consolas,Monaco,'Courier New',monospace;color:var(--muted)}.reg-name{font-size:14px;font-weight:700;margin:2px 0 1px}.reg-dec{font-size:12px;color:var(--muted);margin-top:auto}
  .can-row{display:flex;justify-content:space-between;gap:12px;align-items:baseline;line-height:1.35;margin-top:4px}.can-k{color:var(--muted);font-size:12px;white-space:nowrap}.can-v{font-size:12px;text-align:right;word-break:break-word}
  .reg-card-pack,.can-card-pack{border-color:#4a7bb8}.reg-card-cell,.can-card-cell{border-color:#2c7a68}.reg-card-temp,.can-card-temp{border-color:#8a6fbf}.reg-card-config,.can-card-config{border-color:#8b5e3c}.reg-card-meta,.reg-card-unknown,.can-card-meta,.can-card-unknown{border-color:#555}
  .tech details{margin-top:10px;padding:10px;border:1px solid var(--line);border-radius:10px;background:var(--panel2)}.tech details summary{cursor:pointer;font-weight:600}.tech details[open]>summary{margin-bottom:10px}
  .build-badge{position:fixed;right:12px;bottom:12px;z-index:30;max-width:min(360px,calc(100vw - 24px));padding:5px 10px;border-radius:999px;border:1px solid var(--line);background:rgba(22,22,22,.9);color:var(--muted);font:600 11px/1.2 Consolas,Monaco,'Courier New',monospace;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;pointer-events:none;box-shadow:0 10px 24px rgba(0,0,0,.22)}
  @media (max-width:560px){.top-nav{justify-content:flex-start}.top-nav a,.top-nav .active{padding:6px 10px;font-size:12px}}
  @media (max-width:560px){.build-badge{right:8px;bottom:8px;max-width:calc(100vw - 16px);font-size:10px}}
)rawliteral";

extern const char UI_SHARED_JS[] PROGMEM = R"rawliteral(
  const byId = (id) => document.getElementById(id);
  const hex16 = (n) => '0x' + (n >>> 0).toString(16).toUpperCase().padStart(4, '0');
  const fmt = (v, d = 0) => Number(v).toFixed(d);
  const clamp = (v, min, max) => Math.max(min, Math.min(max, v));
  const formatUptime = (totalSeconds) => {
    const sec = Math.max(0, Math.floor(Number(totalSeconds || 0)));
    const days = Math.floor(sec / 86400);
    const hours = Math.floor((sec % 86400) / 3600);
    const minutes = Math.floor((sec % 3600) / 60);
    const seconds = sec % 60;
    return days + 'd ' + hours + 'h ' + minutes + 'm ' + seconds + 's';
  };
  const setText = (id, val) => {
    const el = byId(id);
    if (el) el.textContent = val;
  };
  function badgeForOnline(online) {
    return online ? { text: 'ONLINE', cls: 'ok' } : { text: 'OFFLINE', cls: 'bad' };
  }
  function deriveOperatingText(data) {
    const status = data.status || {};
    const pack = data.pack || {};
    const raw = status.raw || {};
    if (!status.online) return 'Offline';
    const currentA = Number(pack.current_a || 0);
    const soc = Number(pack.soc_pct || 0);
    const warning = Number(raw.warning || 0);
    const protect = Number(raw.protect || 0);
    const statusBits = Number(raw.status || 0);
    if (warning === 2 && protect === 4096 && statusBits === 0 && Math.abs(currentA) < 0.5 && soc >= 95) return 'Standby';
    if (currentA > 0.05) return 'Charging';
    if (currentA < -0.05) return 'Discharging';
    return status.text || status.operating_text || status.health_text || '-';
  }
  function extractCellSlots(data) {
    const cells = [];
    if (data.cells && Array.isArray(data.cells.voltages_v)) {
      data.cells.voltages_v.forEach((v, index) => {
        cells.push({ index: index + 1, v: Number(v || 0) });
      });
    }
    return cells;
  }
  function cellDeviation(voltage, average, maxDiff) {
    const deviation = Math.round((voltage - average) * 1000);
    const distance = Math.abs(deviation);
    const relative = distance / Math.max(1, maxDiff);
    const tone = distance > 30 ? 'bad' : distance > 10 ? 'warn' : distance > 5 ? 'good' : '';
    return { deviation, tone };
  }
  function setCellGridColumns(grid, count) {
    const maxColumns = Math.min(window.innerWidth < 500 ? 2 : window.innerWidth < 700 ? 3 : 6, count);
    const targetColumns = Math.sqrt(count);
    let columns = 1, bestScore = Infinity;
    for (let candidate = 2; candidate <= maxColumns; candidate++) {
      const remainder = count % candidate;
      const score = (remainder === 1 ? 100 : 0) + Math.abs(candidate - targetColumns) - candidate * 0.001;
      if (score < bestScore) { bestScore = score; columns = candidate; }
    }
    grid.style.gridTemplateColumns = `repeat(${columns}, minmax(0, 1fr))`;
  }
)rawliteral";

extern const char DASHBOARD_HTML[] PROGMEM = R"rawliteral(
<!doctype html>
<html lang="uk">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Battery Dashboard</title>
  <style>
    __UI_SHARED_CSS__
    body{__UI_THEME_BASE_VARS__padding:18px}
    __CUSTOM_CSS__
    .wrap{max-width:1100px;margin:0 auto;padding-bottom:72px}
    .hero{display:flex;justify-content:space-between;align-items:flex-end;gap:16px;margin-bottom:18px;padding-bottom:14px;border-bottom:1px solid rgba(255,255,255,.08)}
    .card{background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:16px;margin-bottom:14px}
    .top-overview{display:grid;grid-template-columns:minmax(155px,.72fr) minmax(0,2.28fr);gap:14px;align-items:stretch;margin-bottom:14px}
    .top-overview.soc-hidden{grid-template-columns:1fr}
    .top-overview>.card{margin-bottom:0}
    .soc-panel{display:flex;align-items:center;justify-content:center}
    .soc-gauge{width:132px;height:132px;border-radius:50%;flex:none;display:grid;place-items:center;background:conic-gradient(var(--accent) 0deg,var(--accent) var(--soc-angle,0deg),var(--panel2) var(--soc-angle,0deg),var(--panel2) 360deg)}
    .soc-gauge-inner{width:110px;height:110px;border-radius:50%;background:var(--panel);border:1px solid var(--line);display:flex;flex-direction:column;align-items:center;justify-content:center;gap:3px}
    .soc-reading{font-size:30px;line-height:1;font-weight:800}
    .soc-caption{color:var(--muted);font-size:12px;text-transform:uppercase;letter-spacing:.06em}
    .stats{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:10px}
    .primary-stats{grid-template-columns:repeat(3,minmax(0,1fr))}
    .summary-stats{grid-template-columns:repeat(4,minmax(0,1fr))}
    .balance-grid{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:10px;margin-top:10px}
    .stat{padding:12px;border-radius:12px;background:var(--panel2);border:1px solid var(--line)}
    .label{font-size:12px;color:var(--muted);text-transform:uppercase;letter-spacing:.06em}
    .value{font-size:20px;font-weight:700;margin-top:5px;overflow-wrap:anywhere}
    .grid-cells{display:grid;grid-template-columns:repeat(5,minmax(0,1fr));gap:10px;margin-top:12px}
    .cell{padding:10px;border-radius:12px;background:var(--panel2);border:1px solid var(--line)}
    .cell-name{color:var(--muted);font-size:12px}.cell-voltage{font-weight:700;margin-top:5px}
    .cell-delta{color:var(--muted);font-size:11px;margin-top:4px}.cell-delta.good{color:var(--ok)}.cell-delta.warn{color:var(--warn)}.cell-delta.bad{color:var(--bad)}
    .balance-settings-form label{display:flex;flex-direction:column;gap:6px;color:var(--muted);font-size:13px}
    .balance-settings-form input{min-width:145px}
    [hidden]{display:none!important}
    .tech summary{cursor:pointer;font-weight:700}.tech[open] summary{margin-bottom:12px}
    @media(max-width:850px){.top-overview{grid-template-columns:150px minmax(0,1fr)}.primary-stats{grid-template-columns:repeat(2,minmax(0,1fr))}.balance-grid{grid-template-columns:repeat(2,minmax(0,1fr))}}
    @media(max-width:700px){body{padding:12px}.card{padding:12px}.top-overview,.top-overview.soc-hidden{grid-template-columns:1fr;gap:10px}.soc-panel{min-height:148px}.stats,.summary-stats,.balance-grid{grid-template-columns:repeat(2,minmax(0,1fr))}.primary-stats{grid-template-columns:repeat(auto-fit,minmax(135px,1fr))}.stat{padding:10px}.label{font-size:11px;letter-spacing:.04em}.value{font-size:17px}.grid-cells{grid-template-columns:repeat(3,minmax(0,1fr))}.soc-gauge{width:min(68vw,280px);height:auto;aspect-ratio:1}.soc-gauge-inner{width:calc(100% - 22px);height:auto;aspect-ratio:1}.soc-reading{font-size:clamp(34px,9vw,48px)}}
    @media(max-width:500px){.hero{flex-direction:column;align-items:flex-start}.grid-cells{grid-template-columns:repeat(2,minmax(0,1fr))}}
  </style>
</head>
<body>
  <div class="wrap">
    <div class="hero">
      <div><h1 style="margin:0">Dashboard</h1></div>
      __TOP_ACTION__
    </div>
    <div class="top-overview soc-hidden" id="topOverview">
    <div class="card soc-panel" id="socPanel" hidden>
      <div class="soc-gauge" id="socGauge" role="img" aria-label="State of charge">
        <div class="soc-gauge-inner"><div class="soc-reading" id="soc">-</div><div class="soc-caption">SOC</div></div>
      </div>
    </div>
    <div class="card">
      <div class="stats primary-stats">
        <div class="stat" id="sourceTile" style="grid-column:1/-1"><div class="label">Source</div><div class="value" id="source">-</div></div>
        <div class="stat" id="batteryStatusTile" hidden><div class="label">Status</div><div class="value" id="batteryStatus">-</div></div>
        <div class="stat" id="sohTile" hidden><div class="label">Health</div><div class="value" id="soh">-</div></div>
        <div class="stat" id="packVoltageTile" hidden><div class="label">Pack voltage</div><div class="value" id="packVoltage">-</div></div>
        <div class="stat" id="currentTile" hidden><div class="label">Current</div><div class="value" id="current">-</div></div>
        <div class="stat" id="powerTile" hidden><div class="label">Power</div><div class="value" id="power">-</div></div>
      </div>
    </div>
    </div>
    <div class="card" id="cellSummaryCard" hidden>
      <div class="stats summary-stats">
        <div class="stat"><div class="label">Minimum cell</div><div class="value" id="minCell">-</div></div>
        <div class="stat"><div class="label">Average cell</div><div class="value" id="avgCell">-</div></div>
        <div class="stat"><div class="label">Maximum cell</div><div class="value" id="maxCell">-</div></div>
        <div class="stat"><div class="label">Cell count</div><div class="value" id="cellCount">-</div></div>
      </div>
      <div class="balance-grid" id="balanceGrid"></div>
    </div>
    <div class="card" id="cellCard" hidden>
      <div class="label" id="cellSource">Cells</div>
      <div class="grid-cells" id="cellGrid"></div>
    </div>
  </div>
  __BUILD_BADGE__
  <script>
    const byId = (id) => document.getElementById(id);
    const setText = (id, value) => { byId(id).textContent = value; };
    const setTileVisible = (id, visible) => { byId(id).hidden = !visible; };
    function renderCells(entries) {
      const grid = byId('cellGrid');
      grid.replaceChildren();
      if (!entries.length) return;
      const average = entries.reduce((sum, entry) => sum + entry.voltage, 0) / entries.length;
      const maxColumns = Math.min(window.innerWidth < 500 ? 2 : window.innerWidth < 700 ? 3 : 6, entries.length);
      const targetColumns = Math.sqrt(entries.length);
      let columns = 1, bestScore = Infinity;
      for (let candidate = 2; candidate <= maxColumns; candidate++) {
        const remainder = entries.length % candidate;
        const singletonPenalty = remainder === 1 ? 100 : 0;
        const score = singletonPenalty + Math.abs(candidate - targetColumns) - candidate * 0.001;
        if (score < bestScore) { bestScore = score; columns = candidate; }
      }
      grid.style.gridTemplateColumns = `repeat(${columns}, minmax(0, 1fr))`;
      entries.forEach((entry) => {
        const voltage = entry.voltage;
        const cell = document.createElement('div');
        const deviation = Math.round((voltage - average) * 1000);
        const distance = Math.abs(deviation);
        const tone = distance > 30 ? 'bad' : distance > 10 ? 'warn' : distance > 5 ? 'good' : '';
        cell.className = 'cell';
        const name = document.createElement('div');
        name.className = 'cell-name';
        name.textContent = 'Cell ' + entry.index;
        const value = document.createElement('div');
        value.className = 'cell-voltage';
        value.textContent = voltage.toFixed(3) + ' V';
        const delta = document.createElement('div');
        delta.className = 'cell-delta' + (tone ? ' ' + tone : '');
        delta.textContent = (deviation > 0 ? '+' : '') + deviation + ' mV';
        cell.append(name, value, delta);
        grid.append(cell);
      });
    }
    function getCellEntries(array) {
      if (!Array.isArray(array)) return [];
      return array.map((value, index) => ({index: index + 1, voltage: Number(value)}))
        .filter((entry) => Number.isFinite(entry.voltage) && entry.voltage > 0);
    }
    function renderBalanceCompact(data, bms, deltaMv) {
      const grid = byId('balanceGrid');
      grid.replaceChildren();
      const add = (label, value) => {
        if (value == null || value === '') return;
        const tile = document.createElement('div'); tile.className = 'stat';
        const title = document.createElement('div'); title.className = 'label'; title.textContent = label;
        const content = document.createElement('div'); content.className = 'value'; content.textContent = value;
        tile.append(title, content); grid.append(tile);
      };
      let bmsState = false;
      let setting = false;
      if (bms.model === 'jkong' && bms.transport === 'bluetooth') {
        if (bms.jk_balance_state_valid) {
          bmsState = true;
          add('Balance status', Number(bms.jk_balance_action) ? 'Balancing' : 'Off');
          add('Current', Number(bms.jk_balance_current_a || 0).toFixed(3) + ' A');
        }
        if (bms.jk_balancer_enabled_setting_valid) {
          setting = true;
          add('Balancing setting', bms.jk_balancer_enabled_setting ? 'Enabled' : 'Disabled');
        }
      } else if (bms.model === 'daly') {
        if (bms.daly_balance_state_valid) {
          bmsState = true;
          const cell = Number(bms.daly_balancing_cell || 0);
          add('Balance status', cell ? 'Balancing · cell ' + cell : bms.daly_recent_balance_valid ? 'Recently active · cell ' + bms.daly_recent_balance_cell : 'Off');
        }
        if (bms.daly_balance_current_valid) add('Current', (Number(bms.daly_balance_current_ma || 0) / 1000).toFixed(3) + ' A');
        if (bms.daly_settings_valid) {
          setting = true;
          add('Balancing setting', (Number(bms.daly_balance_start_mv || 0) / 1000).toFixed(3) + ' V / ' + Number(bms.daly_balance_delta_mv || 0) + ' mV');
        }
      }
      const balancer = data.balancer || {};
      if (balancer.enabled) {
        if (balancer.balance_state_valid) {
          const activeCells = Array.isArray(balancer.balancing_cells) ? balancer.balancing_cells : [];
          add(bmsState ? 'DALY status' : 'Balance status', activeCells.length ? 'Balancing · cells ' + activeCells.join(', ') : 'Off');
        } else if (balancer.connected && !bmsState) add('Balance status', 'Connected');
        if (balancer.settings_valid && !setting) {
          add('Balancing setting', (Number(balancer.balance_start_mv || 0) / 1000).toFixed(3) + ' V / ' + Number(balancer.balance_delta_mv || 0) + ' mV');
        }
      }
      if (Number.isFinite(deltaMv)) add('Cell delta', deltaMv + ' mV');
      return grid.children.length > 0;
    }
    async function refresh() {
      try {
        const response = await fetch('/json', {cache: 'no-store'});
        if (!response.ok) throw new Error('Telemetry HTTP ' + response.status);
        const data = await response.json();
        const bms = data.bms || {};
        const balancer = data.balancer || {};
        const pack = bms.pack || {};
        const bmsOnline = !!((bms.status && bms.status.online) || bms.online);
        const currentValue = Number(pack.current_a);
        const hasCurrent = bmsOnline && Number.isFinite(currentValue);
        const status = bms.status || {};
        const category = String(status.category || '').toLowerCase();
        const statusText = String(status.text || status.operating_text || '').trim();
        let batteryStatus = '';
        if (bmsOnline && category === 'protected') batteryStatus = statusText || 'Protected';
        else if (bmsOnline && category === 'warning') batteryStatus = statusText || 'Warning';
        else if (bmsOnline && (category === 'charging' || category === 'discharging')) batteryStatus = statusText || (category === 'charging' ? 'Charging' : 'Discharging');
        else if (bmsOnline && category && category !== 'status' && category !== 'offline') batteryStatus = statusText || category;
        else if (bmsOnline && statusText && statusText.toLowerCase() !== 'offline') batteryStatus = statusText;
        else if (hasCurrent) batteryStatus = Math.abs(currentValue) < 0.1 ? 'Idle' : currentValue > 0 ? 'Charging' : 'Discharging';
        if (batteryStatus) {
          setText('batteryStatus', batteryStatus); setTileVisible('batteryStatusTile', true);
        } else setTileVisible('batteryStatusTile', false);

        const inverter = data.inverter || {};
        const inverterPack = inverter.pack || inverter.battery || {};
        const bmsVoltage = Number(pack.voltage_v);
        const inverterVoltage = Number(inverter.pack_voltage_v ?? inverter.battery_voltage_v ?? inverter.voltage_v ?? inverterPack.voltage_v);
        const hasBmsVoltage = bmsOnline && Number.isFinite(bmsVoltage) && bmsVoltage > 0;
        const hasInverterVoltage = Number.isFinite(inverterVoltage) && inverterVoltage > 0;
        const packVoltage = hasBmsVoltage ? bmsVoltage : hasInverterVoltage ? inverterVoltage : NaN;
        const bmsCells = bmsOnline ? getCellEntries((bms.cells || {}).voltages_v) : [];
        const balancerCells = balancer.enabled && balancer.cells_valid ? getCellEntries(balancer.voltages_v) : [];
        const cellEntries = bmsCells.length ? bmsCells : balancerCells;
        const cellSource = bmsCells.length ? 'BMS' : balancerCells.length ? 'DALY balancer' : '';
        setText('source', bmsOnline ? 'BMS' : hasInverterVoltage ? 'Inverter' : cellSource || 'No data');
        setTileVisible('packVoltageTile', Number.isFinite(packVoltage));
        if (Number.isFinite(packVoltage)) setText('packVoltage', packVoltage.toFixed(2) + ' V');
        const soc = Number(pack.soc_pct), soh = Number(pack.soh_pct);
        byId('socPanel').hidden = !(bmsOnline && Number.isFinite(soc));
        setTileVisible('sohTile', bmsOnline && Number.isFinite(soh));
        if (bmsOnline && Number.isFinite(soc)) {
          const clampedSoc = Math.max(0, Math.min(100, soc));
          setText('soc', soc + '%');
          byId('socGauge').style.setProperty('--soc-angle', (clampedSoc * 3.6) + 'deg');
        }
        const hasSoc = bmsOnline && Number.isFinite(soc);
        byId('topOverview').classList.toggle('soc-hidden', !hasSoc);
        if (bmsOnline && Number.isFinite(soh)) setText('soh', soh + '%');
        setTileVisible('currentTile', hasCurrent);
        setTileVisible('powerTile', hasCurrent && Number.isFinite(packVoltage));
        if (hasCurrent) setText('current', currentValue.toFixed(2) + ' A');
        if (hasCurrent && Number.isFinite(packVoltage)) setText('power', (packVoltage * currentValue).toFixed(0) + ' W');
        const visiblePrimaryTiles = Array.from(document.querySelectorAll('.primary-stats > .stat')).filter((tile) => !tile.hidden).length;
        byId('sourceTile').style.gridColumn = visiblePrimaryTiles === 1 ? '1 / -1' : '';
        byId('cellCard').hidden = !cellEntries.length;
        byId('cellSource').textContent = cellSource ? cellSource + ' cell voltages' : 'Cells';
        renderCells(cellEntries);
        let cellDeltaMv = NaN;
        if (cellEntries.length) {
          const values = cellEntries.map((entry) => entry.voltage);
          const min = Math.min(...values), max = Math.max(...values);
          const average = values.reduce((sum, value) => sum + value, 0) / values.length;
          cellDeltaMv = Math.round((max - min) * 1000);
          setText('cellCount', values.length);
          setText('minCell', min.toFixed(3) + ' V');
          setText('avgCell', average.toFixed(3) + ' V');
          setText('maxCell', max.toFixed(3) + ' V');
        } else {
          setText('cellCount', '-'); setText('minCell', '-'); setText('avgCell', '-'); setText('maxCell', '-');
        }
        document.querySelector('.summary-stats').hidden = !cellEntries.length;
        if (!Number.isFinite(cellDeltaMv)) {
          const reportedDelta = Number((bms.cells || {}).delta_v ?? balancer.delta_v);
          if (Number.isFinite(reportedDelta) && reportedDelta >= 0) cellDeltaMv = Math.round(reportedDelta * 1000);
        }
        const hasBalanceTelemetry = renderBalanceCompact(data, bms, cellDeltaMv);
        byId('cellSummaryCard').hidden = !cellEntries.length && !hasBalanceTelemetry;
      } catch (error) {
        setText('source', 'Unavailable');
        byId('topOverview').classList.add('soc-hidden');
        byId('sourceTile').style.gridColumn = '1 / -1';
        setTileVisible('batteryStatusTile', false); setTileVisible('packVoltageTile', false);
        setTileVisible('currentTile', false); setTileVisible('powerTile', false);
        byId('socPanel').hidden = true; setTileVisible('sohTile', false);
        byId('cellSummaryCard').hidden = true;
        document.querySelector('.summary-stats').hidden = true;
        byId('cellCard').hidden = true;
        byId('cellGrid').replaceChildren();
        byId('balanceGrid').replaceChildren();
      }
    }
    refresh();
    setInterval(refresh, 1500);
  </script>
</body>
</html>
)rawliteral";

extern const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!doctype html>
<html lang="uk">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>BMS</title>
  <style>
    __UI_SHARED_CSS__
    body{__UI_THEME_BASE_VARS__}
    __CUSTOM_CSS__
    .wrap{max-width:1280px;margin:0 auto;padding:20px 20px 72px}
    .hero{display:flex;justify-content:space-between;align-items:flex-end;gap:16px;margin-bottom:18px;padding-bottom:14px;border-bottom:1px solid rgba(255,255,255,.08)}
    .hero-actions{display:flex;align-items:center;gap:14px;flex-wrap:wrap;justify-content:flex-end}
    h1{margin:0;font-size:28px}
    .sub{color:var(--muted);margin-top:6px}
    .pill{display:inline-block;padding:4px 10px;border-radius:999px;background:var(--panel2);border:1px solid var(--line);color:var(--muted);font-size:12px}
    .pill.live{color:var(--ok)}
    .pill.offline{color:var(--bad)}
    .grid{display:grid;grid-template-columns:repeat(12,1fr);gap:14px}
    .card{grid-column:span 12;background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:16px}
    .tech.card{margin-top:14px}
    .half{grid-column:span 6}
    .stats{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:12px}
    .stat{padding:14px;border-radius:14px;background:var(--panel2);border:1px solid var(--line)}
    #crc{font-size:.7em}
    .label{color:var(--muted);font-size:12px;text-transform:uppercase;letter-spacing:.08em}
    .value{font-size:22px;font-weight:700;margin-top:6px}
    .row{display:flex;gap:12px;flex-wrap:wrap;align-items:center}
    .grid-cells{display:grid;grid-template-columns:repeat(5,minmax(0,1fr));gap:10px;margin-top:12px}
    .cell{padding:10px;border-radius:12px;background:var(--panel2);border:1px solid var(--line)}
    .cell .a{color:var(--muted);font-size:12px}
    .cell .v{font-weight:700;margin-top:6px}
    .cell .cell-delta{color:var(--muted);font-size:11px;margin-top:4px}.cell-delta.good{color:var(--ok)}.cell-delta.warn{color:var(--warn)}.cell-delta.bad{color:var(--bad)}
    .tech summary{cursor:pointer;font-weight:700}.tech[open] summary{margin-bottom:12px}
    #jkAlarmList .bad{display:block;color:var(--bad);padding:4px 0}
    .control-actions{display:flex;gap:8px;flex-wrap:wrap;margin-top:12px}
    .settings-form{margin-top:16px;padding:14px;border:1px solid var(--line);border-radius:12px;background:var(--panel2)}
    .settings-form h3{margin:0 0 12px}
    .settings-form .form-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px;margin-bottom:12px}
    .settings-form label{display:flex;flex-direction:column;gap:6px;color:var(--muted);font-size:13px}
    .settings-form input{width:100%;box-sizing:border-box;padding:10px 12px;border:1px solid var(--line);border-radius:10px;background:var(--panel);color:var(--text);font:inherit}
    .jk-settings-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
    .jk-setting-row{display:grid;grid-template-columns:minmax(0,1fr) auto;gap:8px;align-items:end;padding:10px;border:1px solid var(--line);border-radius:10px;background:var(--panel)}
    .jk-setting-row .jk-setting-status{grid-column:1/-1;font-size:12px;color:var(--muted);min-height:1em}
    .bms-control-spoiler{margin-top:14px}
    .bar{height:10px;background:var(--panel);border:1px solid var(--line);border-radius:999px;overflow:hidden}
    .fill{height:100%;background:var(--fill-mid)}
    .fill.low{background:var(--fill-low)}
    .fill.mid{background:var(--fill-mid)}
    .fill.high{background:var(--fill-high)}
    .overview-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
    .overview-tile{min-width:0;padding:12px;border-radius:12px;background:var(--panel2);border:1px solid var(--line)}
    .overview-status{font-size:24px;font-weight:700;margin-top:4px}
    .overview-values{display:flex;gap:8px 14px;flex-wrap:wrap;margin-top:8px}
    .overview-value{font-size:16px}.overview-value strong{font-size:18px}
    .overview-sub{color:var(--muted);font-size:12px;margin-top:7px}
    .soc-line{display:flex;justify-content:space-between;align-items:baseline;gap:8px;margin-top:5px}
    .soc-number{font-size:22px;font-weight:700}.soc-remaining{font-size:13px;color:var(--muted)}
    .temp-list{display:flex;gap:6px 12px;flex-wrap:wrap;margin-top:8px;font-size:13px}
    .temp-raw{margin-top:6px;font-size:12px;color:var(--muted);overflow-wrap:anywhere}
    @media (max-width:1100px){.grid-cells{grid-template-columns:repeat(3,minmax(0,1fr))}}
    @media (max-width:900px){.half{grid-column:span 12}.stats{grid-template-columns:repeat(2,minmax(0,1fr))}.grid-cells{grid-template-columns:repeat(5,minmax(0,1fr))}}
    @media (max-width:650px){.grid-cells{grid-template-columns:repeat(3,minmax(0,1fr))}}
    @media (max-width:700px){.jk-settings-grid{grid-template-columns:1fr}}
    @media (max-width:560px){.hero{flex-direction:column;align-items:flex-start}.hero-actions{justify-content:flex-start}.stats{grid-template-columns:1fr}.overview-grid{grid-template-columns:1fr}.settings-form .form-grid{grid-template-columns:1fr}}
  </style>
</head>
<body>
  <div class="wrap">
    <div class="hero">
      <div>
        <div style="display:flex;align-items:center;gap:12px;flex-wrap:wrap">
          <h1>BMS</h1>
          <div class="pill" id="pollState">loading</div>
        </div>
        <div class="sub">__BMS_MODEL_LABEL__</div>
      </div>
      <div class="hero-actions">
        __TOP_ACTION__
      </div>
    </div>

    <div class="grid">
      <div class="card">
        <div class="stats">
          <div class="stat"><div class="label">Wi-Fi</div><div class="value" id="wifiState">-</div><div class="muted" id="wifiIp">-</div></div>
          <div class="stat"><div class="label">Uptime</div><div class="value" id="uptime">-</div><div class="muted" id="lastUpdate">-</div></div>
          <div class="stat"><div class="label">BMS link</div><div class="value" id="bmsLink">-</div></div>
        </div>
      </div>

      <div class="card half">
        <div class="overview-grid">
          <div class="overview-tile">
            <div class="label">Operating state</div>
            <div class="overview-status" id="statusText">-</div>
            <div class="overview-sub">Status: <strong id="statusSummary">-</strong></div>
          </div>
          <div class="overview-tile">
            <div class="label">State of charge</div>
            <div class="soc-line"><span class="soc-number" id="socText">-</span><span class="soc-remaining"><strong id="remainingAh">-</strong> Ah left</span></div>
            <div class="bar"><div class="fill" id="socBar" style="width:0%"></div></div>
          </div>
          <div class="overview-tile">
            <div class="label">Pack</div>
            <div class="overview-values">
              <div class="overview-value">Voltage <strong id="packV">-</strong></div>
              <div class="overview-value">Current <strong id="currentA">-</strong></div>
            </div>
          </div>
          <div class="overview-tile">
            <div class="label">Health</div>
            <div class="overview-values">
              <div class="overview-value"><strong id="healthText">-</strong></div>
              <div class="overview-value">SOH <strong id="soh">-</strong></div>
              <div class="overview-value">Cells <strong id="cellCount">-</strong></div>
            </div>
          </div>
          <div class="overview-tile" id="temperatureTile" hidden>
            <div class="label">Temperature</div>
            <div class="temp-list" id="tempSummary"></div>
            <div class="temp-list" id="tempSensors"></div>
          </div>
          <div class="overview-tile">
            <div class="label">Cell voltage</div>
            <div class="temp-list">
              <span>Min <strong id="cellMin">-</strong></span>
              <span>Avg <strong id="cellAvg">-</strong></span>
              <span>Max <strong id="cellMax">-</strong></span>
              <span>Delta <strong id="cellDelta">-</strong></span>
            </div>
          </div>
        </div>
      </div>

      <div class="card half">
        <div class="label">Cells</div>
        <div class="grid-cells" id="cellGrid"></div>
      </div>

    </div>
    <details class="card tech" id="jkAlarmSpoiler" hidden>
      <summary>JK errors and balancing</summary>
      <div class="stats" style="margin-top:12px">
        <div class="stat"><div class="label">Balancer</div><div class="value" id="jkBalancingState">-</div></div>
        <div class="stat"><div class="label">Balance current</div><div class="value" id="jkBalanceCurrent">-</div></div>
        <div class="stat"><div class="label">Status byte 201 (raw)</div><div class="value" id="jkStatusByte201">-</div></div>
        <div class="stat"><div class="label">Balancer setting</div><div class="value" id="jkBalancerSetting">-</div></div>
        <div class="stat"><div class="label">Start / delta</div><div class="value" id="jkBalanceLimits">-</div></div>
        <div class="stat"><div class="label">JK status age</div><div class="value" id="jkStatusAge">-</div></div>
      </div>
      <div id="jkAlarmList" class="muted" style="margin-top:12px"></div>
    </details>
    __BMS_TECHNICAL__
  </div>
  __BUILD_BADGE__
  <script>
__UI_SHARED_JS__
    function renderCells(data, packVoltage) {
      const grid = byId('cellGrid');
      grid.innerHTML = '';
      const cellSlots = extractCellSlots(data).filter((slot) => slot.v != null && slot.v > 0);
      if (!cellSlots.length) return;
      const totalVoltage = Number.isFinite(packVoltage) && packVoltage > 0
        ? packVoltage
        : cellSlots.reduce((sum, slot) => sum + slot.v, 0);
      const average = totalVoltage / cellSlots.length;
      const maxDiff = Math.max(1, ...cellSlots.map((slot) => Math.abs(Math.round((slot.v - average) * 1000))));
      setCellGridColumns(grid, cellSlots.length);
      cellSlots.forEach((slot) => {
        const v = Number(slot.v).toFixed(3);
        const el = document.createElement('div');
        el.className = 'cell';
        const { deviation, tone } = cellDeviation(slot.v, average, maxDiff);
        const delta = (deviation > 0 ? '+' : '') + deviation + ' mV';
        el.innerHTML = '<div class="a">Cell ' + slot.index + '</div>' +
                       '<div class="v">' + v + ' V</div>' +
                       '<div class="cell-delta' + (tone ? ' ' + tone : '') + '">' + delta + '</div>';
        grid.appendChild(el);
      });
    }
    let refreshInFlight = false;
    async function refresh() {
      if (refreshInFlight) return;
      refreshInFlight = true;
      const controller = new AbortController();
      const requestTimeout = setTimeout(() => controller.abort(), 8000);
      try {
        const res = await fetch('/json', { cache: 'no-store', signal: controller.signal });
        if (!res.ok) throw new Error('Telemetry HTTP ' + res.status);
        const data = await res.json();
        const system = data.system || {};
        const status = data.status || {};
        const pack = data.pack || {};
        const temperatures = data.temperatures || {};
        const limits = data.limits || {};
        const cells = data.cells || {};
        setText('pollState', 'live');
        byId('pollState').className = 'pill live';
        byId('pollState').title = '';
        setText('wifiState', system.wifi.connected ? 'connected' : 'disconnected');
        byId('wifiState').className = 'value ' + (system.wifi.connected ? 'ok' : 'bad');
        setText('wifiIp', 'IP: ' + system.wifi.ip);
        setText('uptime', formatUptime(system.uptime_ms / 1000));
        setText('lastUpdate', system.last_update_ms ? ('last update: ' + Math.floor((system.uptime_ms - system.last_update_ms) / 1000) + ' s ago') : 'no data yet');
        const s = badgeForOnline(status.online);
        setText('bmsLink', s.text);
        setText('statusText', s.text);
        byId('statusText').className = 'overview-status ' + s.cls;
        setText('statusSummary', status.text || '-');
        setText('healthText', status.health_text || '-');
        setText('packV', fmt(pack.voltage_v || 0, 2) + ' V');
        setText('currentA', fmt(pack.current_a || 0, 2) + ' A');
        setText('soh', (pack.soh_pct ?? '-') + '%');
        const addTemperature = (container, label, value) => {
          if (value == null || !Number.isFinite(Number(value))) return false;
          const item = document.createElement('span');
          item.append(document.createTextNode(label + ' '));
          const reading = document.createElement('strong');
          reading.textContent = Number(value) + ' °C';
          item.append(reading);
          container.append(item);
          return true;
        };
        const tempSummary = byId('tempSummary');
        tempSummary.replaceChildren();
        let hasTemperature = addTemperature(tempSummary, 'PCB', temperatures.pcb_c);
        const tempSensors = byId('tempSensors');
        tempSensors.replaceChildren();
        const cellTemps = Array.isArray(temperatures.cell_sensors_c) ? temperatures.cell_sensors_c : [];
        let validSensorCount = 0;
        cellTemps.forEach((value, index) => {
          if (addTemperature(tempSensors, 'T' + (index + 1), value)) validSensorCount++;
        });
        if (validSensorCount > 1) {
          hasTemperature = addTemperature(tempSummary, 'Min', temperatures.cell_min_c) || hasTemperature;
          hasTemperature = addTemperature(tempSummary, 'Avg', temperatures.temp_avg_c) || hasTemperature;
          hasTemperature = addTemperature(tempSummary, 'Max', temperatures.cell_max_c) || hasTemperature;
        }
        byId('temperatureTile').hidden = !hasTemperature && !tempSensors.children.length;
        setText('remainingAh', limits.remaining_ah ?? '-');
        setText('cellMin', fmt(cells.min_v || 0, 3) + ' V');
        setText('cellAvg', fmt(cells.avg_v || 0, 3) + ' V');
        setText('cellMax', fmt(cells.max_v || 0, 3) + ' V');
        setText('cellDelta', fmt(cells.delta_v || 0, 3) + ' V');
        const bmsSettings = data.bms || {};
        const jkAlarmSpoiler = byId('jkAlarmSpoiler');
        const jkAlarmList = byId('jkAlarmList');
        if (jkAlarmSpoiler && jkAlarmList) {
          const jkAlarms = Array.isArray(bmsSettings.jk_alarms) ? bmsSettings.jk_alarms : [];
          const showJkAlarmSpoiler = bmsSettings.model === 'jkong' && bmsSettings.transport === 'bluetooth' && bmsSettings.enabled;
          jkAlarmSpoiler.hidden = !showJkAlarmSpoiler;
          jkAlarmList.replaceChildren();
          jkAlarmList.className = 'muted';
          const balanceAction = Number(bmsSettings.jk_balance_action || 0);
          const balanceLabels = ['Off', 'Charging balance', 'Discharging balance'];
          setText('jkBalancingState', bmsSettings.jk_balance_state_valid ? (balanceLabels[balanceAction] || ('Unknown (' + balanceAction + ')')) : 'Unavailable');
          setText('jkBalanceCurrent', bmsSettings.jk_balance_state_valid ? Number(bmsSettings.jk_balance_current_a || 0).toFixed(3) + ' A' : '-');
          setText('jkStatusByte201', bmsSettings.jk_balance_state_valid ? ('0x' + Number(bmsSettings.jk_status_byte_201 || 0).toString(16).toUpperCase().padStart(2, '0')) : '-');
          setText('jkBalancerSetting', bmsSettings.jk_balancer_enabled_setting_valid ? (bmsSettings.jk_balancer_enabled_setting ? 'Enabled' : 'Disabled') : '-');
          setText('jkBalanceLimits', bmsSettings.settings_valid ? (Number(bmsSettings.jk_balance_start_mv || 0) / 1000).toFixed(3) + ' V / ' + bmsSettings.jk_balance_trigger_mv + ' mV' : '-');
          setText('jkStatusAge', bmsSettings.jk_alarm_valid ? Math.floor(Number(bmsSettings.jk_status_age_ms || 0) / 1000) + ' s' : 'stale / unavailable');
          if (!bmsSettings.connected) {
            jkAlarmList.textContent = 'JK BMS is offline; current alarm status is unavailable.';
          } else if (!bmsSettings.jk_alarm_valid) {
            jkAlarmList.textContent = 'Waiting for a fresh JK status frame.';
          } else if (jkAlarms.length === 0) {
            jkAlarmList.textContent = 'No active errors or alerts.';
          } else {
            jkAlarms.forEach((alarm) => {
              const item = document.createElement('div');
              item.className = 'bad';
              item.textContent = alarm.name || ('JK alert bit ' + alarm.bit);
              jkAlarmList.appendChild(item);
            });
          }
          if (!bmsSettings.jk_alarm_valid && bmsSettings.jk_alarm_frame_valid && jkAlarms.length) {
            jkAlarms.forEach((alarm) => {
              const item = document.createElement('div');
              item.className = 'bad';
              item.textContent = 'Last reported: ' + (alarm.name || ('JK alert bit ' + alarm.bit));
              jkAlarmList.appendChild(item);
            });
          }
          const wireMask = Number(bmsSettings.jk_wire_resistance_bitmap || 0) >>> 0;
          if (bmsSettings.jk_wire_resistance_valid && wireMask) {
            const warnedCells = [];
            for (let i = 0; i < 32; i++) if (wireMask & (1 << i)) warnedCells.push(i + 1);
            const wire = document.createElement('div');
            wire.className = 'bad';
            wire.textContent = 'Balance-wire resistance warning: cell(s) ' + warnedCells.join(', ') + ' (' + (bmsSettings.jk_wire_resistance_hex || '-') + ')';
            jkAlarmList.appendChild(wire);
          }
          const voltageValues = Array.isArray(cells.voltages_v) ? cells.voltages_v.map(Number).filter((v) => Number.isFinite(v) && v > 0) : [];
          if (voltageValues.length > 1) {
            const minV = Math.min(...voltageValues);
            const maxV = Math.max(...voltageValues);
            const spreadMv = Math.round((maxV - minV) * 1000);
            if (spreadMv >= 30) {
              const spread = document.createElement('div');
              spread.className = 'bad';
              spread.textContent = 'Cell voltage spread is high: ' + spreadMv + ' mV (cell ' + (voltageValues.indexOf(maxV) + 1) + ' highest, cell ' + (voltageValues.indexOf(minV) + 1) + ' lowest).';
              jkAlarmList.appendChild(spread);
            }
          }
          const raw = document.createElement('div');
          const alarmBitmap = Number(bmsSettings.jk_alarm_bitmap || 0) >>> 0;
          raw.className = alarmBitmap ? 'bad' : 'muted';
          raw.style.marginTop = '8px';
          raw.textContent = 'JK errors bitmap: ' + (bmsSettings.jk_alarm_valid ? bmsSettings.jk_alarm_hex : (bmsSettings.jk_alarm_last_hex || 'unavailable')) +
            (bmsSettings.jk_alarm_valid ? '' : ' (last received; current status unavailable)');
          jkAlarmList.appendChild(raw);
        }
        const jkBleDiagnostics = byId('jkBleDiagnostics');
        if (jkBleDiagnostics && bmsSettings.model === 'jkong') {
          setText('jkBleState', bmsSettings.ble_state || '-');
          setText('jkBleLink', bmsSettings.connected ? 'connected' : 'disconnected');
          setText('jkBleAge', bmsSettings.ble_data_valid ? Math.floor(Number(bmsSettings.ble_data_age_ms) / 1000) + ' s' : 'no valid frame');
          setText('jkBleFrames', (bmsSettings.ble_frame_count ?? 0) + ' / ' + (bmsSettings.ble_checksum_fail_count ?? 0));
          setText('jkBleNotifications', (bmsSettings.ble_notification_count ?? 0) + ' / ' + (bmsSettings.ble_notification_bytes ?? 0));
          setText('jkBleNotify', (bmsSettings.ble_notify_cccd_found ? 'CCCD found' : 'CCCD missing') + ', ' + (bmsSettings.ble_notify_subscribed ? 'subscribed' : 'not subscribed'));
          setText('jkBleLastRequest', Number(bmsSettings.ble_request_count || 0) === 0 ? 'none' : ('0x' + Number(bmsSettings.ble_last_request_command).toString(16).toUpperCase() + ' / ' + (bmsSettings.ble_last_request_ok ? 'accepted' : 'not accepted')));
          setText('jkBleAlarmBitmap', bmsSettings.jk_alarm_frame_valid ? (bmsSettings.jk_alarm_last_hex || '-') : 'no JK status frame received');
        }
        const dalyInfo = byId('dalyBalanceInfo');
        if (dalyInfo) {
          const supported = bmsSettings.model === 'daly';
          const hasData = bmsSettings.daly_state_valid || bmsSettings.daly_balance_state_valid || bmsSettings.daly_balance_current_valid;
          dalyInfo.style.display = supported && hasData ? '' : 'none';
          if (supported) {
            const states = ['Idle', 'Charging', 'Discharging'];
            setText('dalyOperatingState', bmsSettings.daly_state_valid ? (states[Number(bmsSettings.daly_operating_state)] || 'Unknown') : '-');
            setText('dalyMosState', bmsSettings.daly_state_valid ? ('Charge ' + (bmsSettings.daly_charge_mos_on ? 'ON' : 'OFF') + ' · Discharge ' + (bmsSettings.daly_discharge_mos_on ? 'ON' : 'OFF')) : '-');
            setText('dalyBalancingState', bmsSettings.daly_balance_state_valid ? (Number(bmsSettings.daly_balancing_cell) ? 'Active · cell ' + bmsSettings.daly_balancing_cell : bmsSettings.daly_recent_balance_valid ? 'Recently active · cell ' + bmsSettings.daly_recent_balance_cell : 'Not active') : '-');
            setText('dalyBalanceCurrent', bmsSettings.daly_balance_current_valid ? (Number(bmsSettings.daly_balance_current_ma) / 1000).toFixed(3) + ' A' : '-');
          }
        }
        const dalySettings = byId('dalySettings');
        if (dalySettings) {
          const available = bmsSettings.model === 'daly' && bmsSettings.daly_settings_valid;
          dalySettings.style.display = available ? '' : 'none';
          const start = byId('dalyBmsStartMv');
          const delta = byId('dalyBmsDeltaMv');
          if (available && start && delta) {
            if (document.activeElement !== start) start.value = bmsSettings.daly_balance_start_mv;
            if (document.activeElement !== delta) delta.value = bmsSettings.daly_balance_delta_mv;
          }
          const status = byId('dalySettingsStatus');
          if (status) {
            const writeState = Number(bmsSettings.daly_settings_write_status || 0);
            status.textContent = writeState === 1 ? 'Waiting for BMS read-back…' : writeState === 2 ? 'BMS confirmed these limits.' : writeState === 3 ? 'Read-back differs from the requested limits.' : writeState === 4 ? 'BMS did not accept the write.' : writeState === 5 ? 'No read-back confirmation received.' : '';
          }
        }
        const settingsContainer = byId('jkSettingsFields');
        const settingsMessage = byId('jkSettingsMessage');
        if (settingsContainer && settingsMessage && bmsSettings.settings_valid && bmsSettings.device_info_valid) {
          const definitions = bmsSettings.settings_definitions || [];
          const signature = definitions.map((definition) => definition.command).join(',');
          if (settingsContainer.dataset.commands !== signature) {
            settingsContainer.innerHTML = '';
            settingsContainer.dataset.commands = signature;
            definitions.forEach((definition) => {
              const row = document.createElement('div');
              row.className = 'jk-setting-row';
              const label = document.createElement('label');
              label.textContent = definition.label + ' (' + definition.unit + ')';
              const input = document.createElement('input');
              input.type = 'number';
              input.min = definition.minimum;
              input.max = definition.maximum;
              input.step = definition.step;
              input.required = true;
              input.dataset.command = definition.command;
              const decimals = Number(definition.step) < 0.01 ? 3 : Number(definition.step) < 1 ? 1 : 0;
              input.value = (Number(bmsSettings.settings_values_raw[definition.command]) / Number(definition.raw_per_unit)).toFixed(decimals);
              label.appendChild(input);
              const save = document.createElement('button');
              save.type = 'button';
              save.className = 'btn secondary';
              save.textContent = 'Save';
              const status = document.createElement('div');
              status.className = 'jk-setting-status';
              save.addEventListener('click', async () => {
                if (!input.reportValidity()) return;
                save.disabled = true;
                status.textContent = 'Sending setting...';
                try {
                  const response = await fetch('/bms/settings', {method:'POST', headers:{'Content-Type':'application/x-www-form-urlencoded'}, body:new URLSearchParams({command:String(definition.command), value:input.value})});
                  const result = await response.json();
                  status.textContent = result.message || result.error || 'Request failed';
                  if (!response.ok) status.textContent = result.error || result.message || 'Request failed';
                } catch (error) { status.textContent = 'Could not send setting.'; }
                save.disabled = false;
              });
              row.appendChild(label);
              row.appendChild(save);
              row.appendChild(status);
              settingsContainer.appendChild(row);
            });
            settingsMessage.textContent = definitions.length ? 'Options shown are advertised by ' + (bmsSettings.device_id || 'this JK device') + '.' : 'This JK device did not advertise writable settings supported by this interface.';
          }
          const writeState = Number(bmsSettings.settings_write_status || 0);
          const writeCommand = Number(bmsSettings.settings_write_command || 0);
          const row = settingsContainer.querySelector('[data-command="' + writeCommand + '"]')?.closest('.jk-setting-row');
          if (row && writeState >= 3) {
            const input = row.querySelector('input');
            const definition = definitions.find((item) => Number(item.command) === writeCommand);
            if (definition && document.activeElement !== input) {
              const decimals = Number(definition.step) < 0.01 ? 3 : Number(definition.step) < 1 ? 1 : 0;
              input.value = (Number(bmsSettings.settings_values_raw[writeCommand]) / Number(definition.raw_per_unit)).toFixed(decimals);
            }
            row.querySelector('.jk-setting-status').textContent = writeState === 3 ? 'JK confirmed this value.' : writeState === 4 ? 'Read-back did not match; current value shown.' : writeState === 5 ? 'JK did not accept the write request.' : 'JK did not return updated settings in time.';
          } else if (row && (writeState === 1 || writeState === 2)) {
            row.querySelector('.jk-setting-status').textContent = 'Waiting for JK read-back...';
          }
        } else if (settingsContainer && settingsMessage && !bmsSettings.device_info_valid) {
          settingsContainer.innerHTML = '';
          settingsContainer.dataset.commands = '';
          settingsMessage.textContent = 'Waiting for JK model capabilities and settings.';
        }
        const cellSlots = extractCellSlots(data);
        const cellCount = Number(cells.count || cellSlots.length || 0);
        setText('cellCount', cellCount > 0 ? String(cellCount) : '-');
        const soc = clamp(Number(pack.soc_pct || 0), 0, 100);
        byId('socBar').style.width = soc + '%';
        byId('socBar').className = 'fill ' + (soc < 20 ? 'low' : soc < 80 ? 'mid' : 'high');
        setText('socText', soc + '%');
        renderCells(data, Number(pack.voltage_v || 0));
      } catch (e) {
        setText('pollState', 'Update error');
        byId('pollState').className = 'pill offline';
        byId('pollState').title = e && e.name === 'AbortError' ? 'Telemetry request timed out after 8 seconds' : String(e && e.message ? e.message : e);
      } finally {
        clearTimeout(requestTimeout);
        refreshInFlight = false;
      }
    }
    refresh();
    setInterval(refresh, 1500);
    const dalySettingsForm = byId('dalySettingsForm');
    if (dalySettingsForm) dalySettingsForm.addEventListener('submit', async (event) => {
      event.preventDefault();
      if (!dalySettingsForm.reportValidity()) return;
      const button = dalySettingsForm.querySelector('button[type="submit"]');
      const status = byId('dalySettingsStatus');
      button.disabled = true;
      status.textContent = 'Sending limits…';
      try {
        const response = await fetch('/bms/daly-settings', {method:'POST', headers:{'Content-Type':'application/x-www-form-urlencoded'}, body:new URLSearchParams({start_mv:byId('dalyBmsStartMv').value, delta_mv:byId('dalyBmsDeltaMv').value})});
        const result = await response.json();
        status.textContent = result.error || result.message || 'Request failed.';
      } catch (error) { status.textContent = 'Could not send limits.'; }
      button.disabled = false;
    });
    document.querySelectorAll('[data-bms-control]').forEach((button) => {
      button.addEventListener('click', async () => {
        const enabled = button.dataset.enabled === '1';
        const control = button.dataset.bmsControl;
        if (!enabled && !confirm('Turn off ' + control + '? This changes the BMS output state.')) return;
        button.disabled = true;
        try {
          const response = await fetch('/bms/control', {method:'POST', headers:{'Content-Type':'application/x-www-form-urlencoded'}, body:new URLSearchParams({control, enabled:enabled ? '1' : '0'})});
          const result = await response.json();
          setText('controlMessage', result.message || result.error || 'Request failed');
          if (!response.ok) setText('controlMessage', result.error || result.message || 'Request failed');
        } catch (error) { setText('controlMessage', 'Could not send control command.'); }
        button.disabled = false;
      });
    });
  </script>
</body>
</html>
)rawliteral";

extern const char INVERTER_HTML[] PROGMEM = R"rawliteral(
<!doctype html>
<html lang="uk">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Deye Inverter</title>
  <style>
    __UI_SHARED_CSS__
    body{__UI_THEME_BASE_VARS__padding:18px}
    __CUSTOM_CSS__
    .wrap{max-width:1100px;margin:0 auto;padding-bottom:72px}
    .hero{display:flex;justify-content:space-between;align-items:flex-end;gap:16px;margin-bottom:18px;padding-bottom:14px;border-bottom:1px solid rgba(255,255,255,.08)}
    .card{background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:16px;margin-bottom:14px}
    .stats{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:10px}
    .stat{padding:12px;border-radius:12px;background:var(--panel2);border:1px solid var(--line)}
    .label{font-size:12px;color:var(--muted);text-transform:uppercase;letter-spacing:.06em}
    .value{font-size:20px;font-weight:700;margin-top:5px;overflow-wrap:anywhere}
    .tech summary{cursor:pointer;font-weight:700}.tech[open] summary{margin-bottom:12px}
    @media(max-width:700px){.stats{grid-template-columns:repeat(2,minmax(0,1fr))}}
    @media(max-width:500px){.hero{flex-direction:column;align-items:flex-start}}
  </style>
</head>
<body>
  <div class="wrap">
    <div class="hero"><div><h1 style="margin:0">Deye Inverter</h1><div class="muted">CAN telemetry output</div></div>__TOP_ACTION__</div>
    <div class="card">
      <div class="stats">
        <div class="stat"><div class="label">CAN output</div><div class="value" id="canState">-</div></div>
        <div class="stat"><div class="label">BMS source</div><div class="value" id="bmsState">-</div></div>
        <div class="stat"><div class="label">Pack voltage</div><div class="value" id="packVoltage">-</div></div>
        <div class="stat"><div class="label">Current / SOC</div><div class="value" id="currentSoc">-</div></div>
      </div>
      <div id="message" class="muted" style="margin-top:12px"></div>
    </div>
    __INVERTER_TECHNICAL__
  </div>
  __BUILD_BADGE__
  <script>
    const byId = (id) => document.getElementById(id);
    const setText = (id, value) => { byId(id).textContent = value; };
    async function refresh() {
      try {
        const response = await fetch('/json', {cache: 'no-store'});
        const data = await response.json();
        const system = data.system || {}, debug = (data.diagnostics || {}).debug || {}, pack = data.pack || {};
        const enabled = !!debug.can_started;
        const online = !!(data.status && data.status.online);
        setText('canState', enabled ? (debug.can_state || 'started') : 'disabled');
        setText('bmsState', online ? 'online' : 'offline');
        setText('packVoltage', online ? Number(pack.voltage_v || 0).toFixed(2) + ' V' : '-');
        setText('currentSoc', online ? Number(pack.current_a || 0).toFixed(2) + ' A / ' + (pack.soc_pct ?? '-') + '%' : '-');
        setText('message', !enabled ? 'CAN output is disabled or failed to start.' : online ? 'Deye CAN output is active and uses wired BMS telemetry.' : 'CAN output is enabled; waiting for wired BMS telemetry.');
      } catch (error) { setText('message', 'Could not read inverter state.'); }
    }
    refresh(); setInterval(refresh, 1500);
  </script>
</body>
</html>
)rawliteral";

extern const char BALANCER_HTML[] PROGMEM = R"rawliteral(
<!doctype html>
<html lang="uk">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>DALY Active Balancer</title>
  <style>
    __UI_SHARED_CSS__
    body{__UI_THEME_BASE_VARS__padding:18px}
    __CUSTOM_CSS__
    .wrap{max-width:1100px;margin:0 auto;padding-bottom:72px}
    .hero{display:flex;justify-content:space-between;align-items:flex-end;gap:16px;margin-bottom:18px;padding-bottom:14px;border-bottom:1px solid rgba(255,255,255,.08)}
    .card{background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:16px;margin-bottom:14px}
    .stats{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:10px}
    .stat{padding:12px;border-radius:12px;background:var(--panel2);border:1px solid var(--line)}
    .label{font-size:12px;color:var(--muted);text-transform:uppercase;letter-spacing:.06em}
    .value{font-size:20px;font-weight:700;margin-top:5px;overflow-wrap:anywhere}
    .grid-cells{display:grid;grid-template-columns:repeat(5,minmax(0,1fr));gap:10px;margin-top:12px}
    .cell{padding:10px;border-radius:12px;background:var(--panel2);border:1px solid var(--line)}
    .cell-name{color:var(--muted);font-size:12px}.cell-voltage{font-weight:700;margin-top:5px}
    .cell-delta{color:var(--muted);font-size:11px;margin-top:4px}.cell-delta.good{color:var(--ok)}.cell-delta.warn{color:var(--warn)}.cell-delta.bad{color:var(--bad)}
    .settings-form{margin-top:10px;padding:14px;border:1px solid var(--line);border-radius:12px;background:var(--panel2)}
    .settings-form .form-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px;margin-bottom:12px}
    .settings-form label{display:flex;flex-direction:column;gap:6px;color:var(--muted);font-size:13px}
    .settings-form input{width:100%;box-sizing:border-box;padding:10px 12px;border:1px solid var(--line);border-radius:10px;background:var(--panel);color:var(--text);font:inherit}
    .tech summary{cursor:pointer;font-weight:700}.tech[open] summary{margin-bottom:12px}
    @media(max-width:700px){.stats{grid-template-columns:repeat(2,minmax(0,1fr))}.grid-cells{grid-template-columns:repeat(3,minmax(0,1fr))}}
    @media(max-width:500px){.hero{flex-direction:column;align-items:flex-start}.grid-cells{grid-template-columns:repeat(2,minmax(0,1fr))}.settings-form .form-grid{grid-template-columns:1fr}}
  </style>
</head>
<body>
  <div class="wrap">
    <div class="hero">
      <div><h1 style="margin:0">DALY Active Balancer</h1></div>
      __TOP_ACTION__
    </div>
    <div class="card">
      <div class="stats">
        <div class="stat"><div class="label">Monitor</div><div class="value" id="monitorState">-</div></div>
        <div class="stat"><div class="label">BLE device</div><div class="value" id="deviceAddress">-</div></div>
        <div class="stat"><div class="label">Cell delta</div><div class="value" id="cellDelta">-</div></div>
        <div class="stat"><div class="label">Cell data age</div><div class="value" id="dataAge">-</div></div>
      </div>
      <div id="message" class="muted" style="margin-top:12px"></div>
    </div>
    <div class="card">
      <div class="stats">
        <div class="stat"><div class="label">Minimum cell</div><div class="value" id="minCell">-</div></div>
        <div class="stat"><div class="label">Maximum cell</div><div class="value" id="maxCell">-</div></div>
        <div class="stat"><div class="label">Cells</div><div class="value" id="cellCount">-</div></div>
        <div class="stat"><div class="label">Balancing</div><div class="value" id="balanceState">-</div></div>
      </div>
      <div class="grid-cells" id="cellGrid"></div>
    </div>
    __BALANCER_TECHNICAL__
    __BALANCER_SETTINGS__
  </div>
  __BUILD_BADGE__
  <script>
__UI_SHARED_JS__
    function render(data) {
      setText('monitorState', (data.enabled ? '' : 'off · ') + (data.state || 'unknown'));
      setText('deviceAddress', data.address || 'No device selected');
      setText('balanceRaw', data.balance_raw_valid ? data.balance_raw_hex : 'No 0x97 response yet');
      setText('balanceAge', data.balance_raw_valid ? Math.floor(data.balance_age_ms / 1000) + ' s' : '-');
      const balanceCells = Array.isArray(data.balancing_cells) ? data.balancing_cells : [];
      setText('balanceState', data.balance_state_valid ? (balanceCells.length ? 'Active · cells ' + balanceCells.join(', ') : 'Not active') : '-');
      const settings = byId('balancerSettings');
      if (settings) {
        const available = data.connected && data.settings_valid && Number(data.settings_age_ms || 0) < 15000;
        settings.style.display = available ? '' : 'none';
        const start = byId('balancerStartMv');
        const delta = byId('balancerDeltaMv');
        if (available && start && delta) {
          if (document.activeElement !== start) start.value = data.balance_start_mv;
          if (document.activeElement !== delta) delta.value = data.balance_delta_mv;
        }
        const status = byId('balancerSettingsStatus');
        if (status) status.textContent = data.write_status === 'pending' ? 'Waiting for device read-back…' : data.write_status === 'confirmed' ? 'Device confirmed the values.' : data.write_status === 'mismatch' ? 'Read-back differs from the requested values.' : data.write_status === 'timeout' ? 'No read-back confirmation received.' : '';
      }
      const lastCommand = Number(data.last_response_command || 0);
      const frameMask = Number(data.cell_frame_mask || 0);
      const receivedFrames = [0, 1, 2, 3, 4].filter((index) => frameMask & (1 << index)).map((index) => index + 1).join(',') || 'none';
      setText('rxDiagnostics', 'Valid BLE frames: ' + Number(data.response_count || 0) + ' · Last command: ' + (lastCommand ? '0x' + lastCommand.toString(16).toUpperCase().padStart(2, '0') : 'none') + ' · Cell frame numbers this cycle: ' + receivedFrames);
      const grid = byId('cellGrid');
      grid.replaceChildren();
      if (!data.cells_valid || !Array.isArray(data.cells_mv) || data.cells_mv.length === 0) {
        setText('message', data.enabled ? 'Connected monitor is waiting for cell-voltage frames.' : 'Balancer monitor is disabled in Settings.');
        setText('cellCount', '0');
        setText('cellDelta', '-');
        setText('minCell', '-');
        setText('maxCell', '-');
        setText('dataAge', '-');
        return;
      }
      const cells = data.cells_mv.map(Number);
      const min = Math.min(...cells);
      const max = Math.max(...cells);
      setText('message', data.connected ? 'DALY BLE telemetry' : 'Showing last readings; connection is currently down.');
      setText('cellCount', String(cells.length));
      setText('cellDelta', (Number(data.delta_mv || max - min)) + ' mV');
      setText('minCell', (min / 1000).toFixed(3) + ' V');
      setText('maxCell', (max / 1000).toFixed(3) + ' V');
      setText('dataAge', Math.floor(Number(data.cell_age_ms || 0) / 1000) + ' s');
      const volts = cells.map((mv) => mv / 1000);
      const average = volts.reduce((sum, value) => sum + value, 0) / volts.length;
      const maxDiff = Math.max(1, ...volts.map((value) => Math.abs(Math.round((value - average) * 1000))));
      setCellGridColumns(grid, cells.length);
      cells.forEach((mv, index) => {
        const cell = document.createElement('div');
        cell.className = 'cell';
        const { deviation, tone } = cellDeviation(mv / 1000, average, maxDiff);
        const name = document.createElement('div');
        name.className = 'cell-name';
        name.textContent = 'Cell ' + (index + 1);
        const voltage = document.createElement('div');
        voltage.className = 'cell-voltage';
        voltage.textContent = (mv / 1000).toFixed(3) + ' V';
        const delta = document.createElement('div');
        delta.className = 'cell-delta' + (tone ? ' ' + tone : '');
        delta.textContent = (deviation > 0 ? '+' : '') + deviation + ' mV';
        cell.append(name, voltage, delta);
        grid.append(cell);
      });
    }
    async function refresh() {
      try {
        const response = await fetch('/daly/data', {cache: 'no-store'});
        render(await response.json());
      } catch (error) {
        setText('monitorState', 'web API offline');
      }
    }
    refresh();
    setInterval(refresh, 1500);
    const settingsForm = byId('balancerSettingsForm');
    if (settingsForm) settingsForm.addEventListener('submit', async (event) => {
      event.preventDefault();
      const button = settingsForm.querySelector('button[type="submit"]');
      const status = byId('balancerSettingsStatus');
      button.disabled = true;
      status.textContent = 'Sending settings…';
      try {
        const response = await fetch('/daly/settings', {method:'POST', headers:{'Content-Type':'application/x-www-form-urlencoded'}, body:new URLSearchParams({start_mv:byId('balancerStartMv').value, delta_mv:byId('balancerDeltaMv').value})});
        const result = await response.json();
        status.textContent = result.error || result.message || 'Request failed.';
      } catch (error) { status.textContent = 'Could not send settings.'; }
      button.disabled = false;
    });
  </script>
</body>
</html>
)rawliteral";

extern const char LOG_HTML[] PROGMEM = R"rawliteral(
<!doctype html>
<html lang='uk'>
<head>
  <meta charset='utf-8'>
  <meta name='viewport' content='width=device-width, initial-scale=1'>
  <title>BMS Logs</title>
  <style>
    body{__UI_THEME_BASE_VARS__padding:18px}
    __CUSTOM_CSS__
    /* Keep the log page shell styled if common CSS injection is absent. */
    *,*::before,*::after{box-sizing:border-box}
    body{margin:0;font-family:Arial,Helvetica,sans-serif;background:var(--bg);color:var(--text)}
    a{color:var(--accent-text);text-decoration:none}
    .top-nav{display:flex;align-items:center;gap:10px;flex-wrap:wrap;justify-content:flex-end}
    .top-nav a,.top-nav .active{display:inline-flex;align-items:center;padding:6px 12px;border-radius:999px;border:1px solid var(--line);background:var(--panel2);color:var(--text);font-size:13px;line-height:1.2;white-space:nowrap}
    .top-nav a:hover{border-color:var(--accent)}
    .top-nav .active{border-color:var(--accent);background:rgba(85,119,0,.18);color:var(--accent-text);pointer-events:none;cursor:default}
    .build-badge{position:fixed;right:12px;bottom:12px;z-index:30;max-width:min(360px,calc(100vw - 24px));padding:5px 10px;border-radius:999px;border:1px solid var(--line);background:rgba(22,22,22,.9);color:var(--muted);font:600 11px/1.2 Consolas,Monaco,'Courier New',monospace;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;pointer-events:none;box-shadow:0 10px 24px rgba(0,0,0,.22)}
    .wrap{max-width:1100px;margin:0 auto;padding-bottom:72px}
    .hero{display:flex;justify-content:space-between;align-items:flex-end;gap:16px;margin-bottom:18px;padding-bottom:14px;border-bottom:1px solid rgba(255,255,255,.08)}
    h1{margin:0;font-size:30px}
    .card{margin:0 0 16px 0;padding:16px}
    .pill{display:inline-block;padding:4px 10px;border-radius:999px;background:var(--panel2);border:1px solid var(--line);color:var(--muted);font-size:12px}
    .pill.live{color:var(--ok)}
    .pill.offline{color:var(--bad)}
    .log-wrap{margin-top:12px;padding:12px;border:1px solid var(--line);border-radius:12px;background:rgba(20,20,20,.78);backdrop-filter:blur(6px);font-family:Consolas,Monaco,'Courier New',monospace;font-size:12px;line-height:1.45;resize:vertical;box-sizing:border-box}
    .hero{flex-wrap:wrap;min-width:0}.hero>div:first-child{min-width:0;flex:0 1 auto}.hero>.top-nav{min-width:0;max-width:100%;flex:0 1 auto}
    .log-wrap.live{overflow-y:auto;overflow-x:hidden;scrollbar-gutter:stable}
    .log-wrap.paused{overflow:auto}
    .log-head{display:flex;flex-direction:column;gap:10px;position:sticky;top:0;z-index:5;padding:0 0 12px;background:linear-gradient(to bottom, rgba(18,18,18,.99), rgba(18,18,18,.96) 72%, rgba(18,18,18,0))}
    .log-head h2{margin:0}
    .log-controls{display:flex;flex-direction:column;align-items:stretch;gap:8px;box-sizing:border-box;width:100%;min-width:0;padding:10px 12px;border:1px solid rgba(255,255,255,.06);border-radius:14px;background:rgba(24,24,24,.96);backdrop-filter:blur(8px)}
    .log-control-row{display:flex;align-items:center;justify-content:flex-start;gap:8px;flex-wrap:wrap;min-width:0}
    #logLiveState{min-width:11ch;text-align:center;justify-content:center;display:inline-flex}
    .log-line{display:flex;gap:10px;align-items:flex-start;padding:5px .3em;border-bottom:1px solid rgba(255,255,255,0.05);word-break:break-word}
    .log-line[hidden]{display:none !important}
    .log-line:last-child{border-bottom:0}
    .log-time{flex:0 0 auto;min-width:18ch;color:var(--muted);font-size:11px;letter-spacing:.02em}
    .log-tag{flex:0 0 auto;min-width:58px;text-align:center;padding:2px 8px;border-radius:999px;font-size:11px;font-weight:700;letter-spacing:.04em;border:1px solid transparent}
    .log-kind{flex:0 0 auto;min-width:72px;text-align:center;padding:2px 8px;border-radius:999px;font-size:11px;font-weight:700;letter-spacing:.04em;border:1px solid transparent;color:#fff;background:rgba(42,42,42,.48)}
    .log-msg{flex:1 1 auto;white-space:pre-wrap;color:var(--text)}
    .log-tag-bms{background:rgba(24,48,71,.78);color:#cfe7ff;border-color:rgba(49,101,144,.8)}
    .log-tag-can{background:rgba(23,57,47,.78);color:#c7f5e2;border-color:rgba(44,122,104,.8)}
    .log-tag-bal{background:rgba(38,48,24,.78);color:#d9f3a5;border-color:rgba(87,112,32,.8)}
    .log-tag-cfg{background:rgba(51,43,23,.78);color:#ffe6ad;border-color:rgba(129,101,32,.8)}
    .log-tag-boot{background:rgba(47,35,62,.78);color:#eadcff;border-color:rgba(110,90,143,.8)}
    .log-tag-wifi{background:rgba(20,47,45,.78);color:#c8f0ec;border-color:rgba(42,115,111,.8)}
    .log-tag-http{background:rgba(38,38,38,.78);color:#e4e4e4;border-color:rgba(85,85,85,.8)}
    .log-tag-ota{background:rgba(59,31,42,.78);color:#ffd7e5;border-color:rgba(138,66,95,.8)}
    .log-tag-ap{background:rgba(43,42,22,.78);color:#f4efb0;border-color:rgba(119,113,46,.8)}
    .log-tag-stat{background:rgba(29,45,29,.78);color:#d7f0d7;border-color:rgba(79,123,79,.8)}
    .log-tag-debug{background:rgba(32,32,32,.78);color:#d2d2d2;border-color:rgba(85,85,85,.8)}
    .log-tag-gen{background:rgba(38,38,38,.78);color:#dcdcdc;border-color:rgba(85,85,85,.8)}
    .log-kind-info{background:rgba(52,52,52,.48);border-color:rgba(102,102,102,.8)}
    .log-kind-warning{background:rgba(122,90,23,.48);border-color:rgba(184,139,43,.8)}
    .log-kind-fail{background:rgba(122,47,29,.48);border-color:rgba(192,90,62,.8)}
    .log-kind-error{background:rgba(122,31,40,.48);border-color:rgba(184,71,85,.8)}
    .log-kind-rx{background:rgba(31,79,120,.48);border-color:rgba(74,143,208,.8)}
    .log-kind-tx{background:rgba(111,45,92,.48);border-color:rgba(179,90,154,.8)}
    .log-btn{appearance:none;border:1px solid var(--line);background:var(--panel2);color:var(--text);padding:6px 12px;border-radius:999px;font:inherit;font-size:12px;cursor:pointer}
    .log-btn:hover{border-color:var(--accent)}
    .log-filter{appearance:none;border:1px solid var(--line);background:rgba(34,34,34,.86);color:var(--muted);padding:5px 10px;border-radius:999px;font:inherit;font-size:11px;cursor:pointer;white-space:nowrap;flex:0 0 auto}
    .log-filter.active{color:var(--text);box-shadow:inset 0 0 0 1px rgba(255,255,255,0.06)}
    .log-filter-bms.active{background:#183047;border-color:#316590;color:#cfe7ff}
    .log-filter-can.active{background:#17392f;border-color:#2c7a68;color:#c7f5e2}
    .log-filter-bal.active{background:#263018;border-color:#577020;color:#d9f3a5}
    .log-filter-stat.active{background:#1d2d1d;border-color:#4f7b4f;color:#d7f0d7}
    .log-filter-cfg.active{background:#332b17;border-color:#816520;color:#ffe6ad}
    .log-filter-boot.active{background:#2f233e;border-color:#6e5a8f;color:#eadcff}
    .log-filter-wifi.active{background:#142f2d;border-color:#2a736f;color:#c8f0ec}
    .log-filter-http.active{background:#262626;border-color:#555;color:#e4e4e4}
    .log-filter-ota.active{background:#3b1f2a;border-color:#8a425f;color:#ffd7e5}
    .log-filter-ap.active{background:#2b2a16;border-color:#77712e;color:#f4efb0}
    .log-filter-dbg.active{background:#202020;border-color:#555;color:#d2d2d2}
    .log-filter-gen.active{background:#262626;border-color:#555;color:#dcdcdc}
    .log-filter-info.active{background:rgba(52,52,52,.78);border-color:rgba(102,102,102,.8);color:#fff}
    .log-filter-warning.active{background:rgba(122,90,23,.78);border-color:rgba(184,139,43,.85);color:#fff2ba}
    .log-filter-fail.active{background:rgba(122,47,29,.78);border-color:rgba(192,90,62,.85);color:#ffd0c2}
    .log-filter-error.active{background:rgba(122,31,40,.78);border-color:rgba(184,71,85,.85);color:#ffd4d9}
    .log-filter-rx.active{background:rgba(31,79,120,.78);border-color:rgba(74,143,208,.85);color:#d8efff}
    .log-filter-tx.active{background:rgba(111,45,92,.78);border-color:rgba(179,90,154,.85);color:#f4d5eb}
    .log-filter-toggle.active{background:#43381a;border-color:#8f7a33;color:#fff2ba}
    .log-filter:hover{border-color:var(--accent)}
    @media (max-width:560px){.hero{flex-direction:column;align-items:flex-start}.build-badge{right:8px;bottom:8px;max-width:calc(100vw - 16px);font-size:10px}}
  </style>
</head>
<body>
  <div class='wrap'>
    <div class='hero'>
      <div><h1>Live Log</h1></div>
      __TOP_ACTION__
    </div>
    <div id='liveLogHost'>
      <div class='card' id='liveLogCard'>
        <div class='log-head'>
          <div class='log-controls'>
            <div class='log-control-row'>
              <span class='pill live' id='logLiveState'>live</span>
              <button type='button' class='log-btn' id='logToggle'>Pause</button>
              <button type='button' class='log-btn' id='logReload'>Reload</button>
            </div>
            <div class='log-control-row'>
              <button type='button' class='log-filter log-filter-info active' data-filter-kind='info'>info</button>
              <button type='button' class='log-filter log-filter-warning active' data-filter-kind='warning'>warning</button>
              <button type='button' class='log-filter log-filter-fail active' data-filter-kind='fail'>fail</button>
              <button type='button' class='log-filter log-filter-error active' data-filter-kind='error'>error</button>
              <button type='button' class='log-filter log-filter-rx active' data-filter-kind='rx'>rx</button>
              <button type='button' class='log-filter log-filter-tx active' data-filter-kind='tx'>tx</button>
              <button type='button' class='log-filter log-filter-toggle active' id='logKindsToggle'>Hide kinds</button>
            </div>
            <div class='log-control-row'>
              <button type='button' class='log-filter log-filter-bms active' data-filter-tag='BMS'>BMS</button>
              <button type='button' class='log-filter log-filter-can active' data-filter-tag='CAN'>CAN</button>
              <button type='button' class='log-filter log-filter-bal active' data-filter-tag='BAL'>Balancer</button>
              <button type='button' class='log-filter log-filter-stat active' data-filter-tag='STAT'>STAT</button>
              <button type='button' class='log-filter log-filter-cfg active' data-filter-tag='CFG'>CFG</button>
              <button type='button' class='log-filter log-filter-boot active' data-filter-tag='BOOT'>BOOT</button>
              <button type='button' class='log-filter log-filter-wifi active' data-filter-tag='WIFI'>WIFI</button>
              <button type='button' class='log-filter log-filter-http active' data-filter-tag='HTTP'>HTTP</button>
              <button type='button' class='log-filter log-filter-ota active' data-filter-tag='OTA'>OTA</button>
              <button type='button' class='log-filter log-filter-ap active' data-filter-tag='AP'>AP</button>
              <button type='button' class='log-filter log-filter-dbg active' data-filter-tag='D'>DBG</button>
              <button type='button' class='log-filter log-filter-gen active' data-filter-tag='GEN'>GEN</button>
              <button type='button' class='log-filter log-filter-toggle active' id='logTagsToggle'>Hide tags</button>
            </div>
          </div>
        </div>
        <div class='log-wrap'>
          <div class='soft'>Loading live log...</div>
        </div>
      </div>
    </div>
  </div>
  __BUILD_BADGE__
  <script>
    const logStateKey = 'bms.logPaused';
    const logFiltersKey = 'bms.logFilters';
    const logKindFiltersKey = 'bms.logKindFilters';
    const allLogTags = ['BMS', 'CAN', 'BAL', 'STAT', 'CFG', 'BOOT', 'WIFI', 'HTTP', 'OTA', 'AP', 'D', 'GEN'];
    const allLogKinds = ['info', 'warning', 'fail', 'error', 'rx', 'tx'];
    const defaultFilterState = Object.fromEntries(allLogTags.map((tag) => [tag, true]));
    const defaultKindFilterState = Object.fromEntries(allLogKinds.map((kind) => [kind, true]));
    const liveLogHost = document.getElementById('liveLogHost');
    const autoRefreshEnabled = false;
    let logPaused = localStorage.getItem(logStateKey) === '1';
    let logFilters = (() => {
      try {
        const parsed = JSON.parse(localStorage.getItem(logFiltersKey) || 'null');
        if (parsed && typeof parsed === 'object') return { ...defaultFilterState, ...parsed };
      } catch (e) {}
      return { ...defaultFilterState };
    })();
    let logKindFilters = (() => {
      try {
        const parsed = JSON.parse(localStorage.getItem(logKindFiltersKey) || 'null');
        if (parsed && typeof parsed === 'object') {
          const merged = { ...defaultKindFilterState, ...parsed };
          if (Object.prototype.hasOwnProperty.call(parsed, 'msg') && !Object.prototype.hasOwnProperty.call(parsed, 'info')) {
            merged.info = parsed.msg;
          }
          delete merged.msg;
          return merged;
        }
      } catch (e) {}
      return { ...defaultKindFilterState };
    })();
    let logSource = null;
    let logHistory = [];
    let logFetchAbort = null;
    let logStartupTimer = null;
    let logPageActive = true;

    const byId = (id) => document.getElementById(id);
    const formatElapsed = (value) => {
      const totalMs = Math.max(0, Math.floor(Number(value || 0)));
      const totalSeconds = Math.floor(totalMs / 1000);
      const millis = totalMs % 1000;
      const hours = Math.floor(totalSeconds / 3600);
      const rem = totalSeconds % 3600;
      const minutes = Math.floor(rem / 60);
      const seconds = rem % 60;
      return `+${String(hours).padStart(5, '0')}h ${String(minutes).padStart(2, '0')}m ${String(seconds).padStart(2, '0')}.${String(millis).padStart(3, '0')}s`;
    };
    const logTagClassForName = (tag) => {
      const upper = String(tag || 'GEN').toUpperCase();
      if (upper === 'BMS') return 'log-tag-bms';
      if (upper === 'CAN') return 'log-tag-can';
      if (upper === 'BAL') return 'log-tag-bal';
      if (upper === 'CFG') return 'log-tag-cfg';
      if (upper === 'BOOT') return 'log-tag-boot';
      if (upper === 'WIFI') return 'log-tag-wifi';
      if (upper === 'HTTP') return 'log-tag-http';
      if (upper === 'OTA') return 'log-tag-ota';
      if (upper === 'AP') return 'log-tag-ap';
      if (upper === 'STAT') return 'log-tag-stat';
      if (upper === 'D') return 'log-tag-debug';
      return 'log-tag-gen';
    };
    const logKindClassForName = (kind) => {
      const lower = String(kind || 'info').toLowerCase();
      if (lower === 'warning') return 'log-kind-warning';
      if (lower === 'fail') return 'log-kind-fail';
      if (lower === 'error') return 'log-kind-error';
      if (lower === 'rx') return 'log-kind-rx';
      if (lower === 'tx') return 'log-kind-tx';
      return 'log-kind-info';
    };
    const inferLogKindClass = (line) => {
      const lower = String(line || '').toLowerCase();
      const hasWord = (pattern) => new RegExp(pattern).test(lower);
      if (hasWord('\\berror\\b') || hasWord('\\bfailed\\b') || hasWord('\\btimeout\\b') || hasWord('\\boffline\\b') || hasWord('\\bbus-off\\b') || hasWord('\\bfault\\b')) return 'log-kind-error';
      if (hasWord('\\bwarn\\b') || hasWord('\\bdisabled\\b') || hasWord('\\bfallback\\b')) return 'log-kind-warning';
      if (lower.startsWith('rx ') || lower.startsWith('rx:') || lower.startsWith('rx=') || lower.includes(' rx=')) return 'log-kind-rx';
      if (lower.startsWith('tx ') || lower.startsWith('tx:') || lower.startsWith('tx=') || lower.includes(' tx=')) return 'log-kind-tx';
      if (hasWord('\\bfail\\b') || hasWord('\\bfailure\\b')) return 'log-kind-fail';
      return 'log-kind-info';
    };
    const normalizeLogEntry = (entry) => {
      if (typeof entry === 'string') {
        try { return normalizeLogEntry(JSON.parse(entry)); } catch (e) { return { ts: 0, line: entry }; }
      }
      if (!entry || typeof entry !== 'object') return { ts: 0, line: '' };
      const ts = Number(entry.ts ?? entry.time_ms ?? entry.time ?? 0);
      const line = String(entry.line ?? entry.raw ?? '');
      return { ts: Number.isFinite(ts) ? ts : 0, line };
    };
    const parseLogEntry = (entry) => {
      const { ts, line } = normalizeLogEntry(entry);
      let tag = 'GEN';
      let message = line;
      if (line.startsWith('[')) {
        const end = line.indexOf(']');
        if (end > 1) {
          tag = line.slice(1, end);
          message = line.slice(end + 1).trimStart();
        }
      }
      const tagUpper = tag.toUpperCase();
      const kindClass = inferLogKindClass(message || line);
      const kind = kindClass.replace('log-kind-', '');
      return { ts, line, tag, tagUpper, message, kindClass, kind };
    };
    const matchesLogFilters = (entry) => logFilters[entry.tagUpper] !== false && logKindFilters[entry.kind] !== false;
    const createLogEntryElement = (entry) => {
      const el = document.createElement('div');
      el.className = 'log-line ' + entry.kindClass;
      el.dataset.tag = entry.tagUpper;
      el.dataset.kind = entry.kind;
      el.dataset.logEntry = '1';
      const timeEl = document.createElement('span');
      timeEl.className = 'log-time';
      timeEl.textContent = entry.ts > 0 ? formatElapsed(entry.ts) : '';
      const tagEl = document.createElement('span');
      tagEl.className = 'log-tag ' + logTagClassForName(entry.tag);
      tagEl.textContent = entry.tag;
      const msgEl = document.createElement('span');
      msgEl.className = 'log-msg';
      msgEl.textContent = entry.message;
      el.appendChild(timeEl);
      el.appendChild(tagEl);
      if (entry.kindClass !== 'log-kind-info') {
        const kindEl = document.createElement('span');
        kindEl.className = 'log-kind ' + entry.kindClass;
        kindEl.textContent = entry.kind;
        el.appendChild(kindEl);
      }
      el.appendChild(msgEl);
      return el;
    };
    const preserveLiveScroll = (wrap, beforeScrollTop, beforeScrollHeight) => {
      const delta = wrap.scrollHeight - beforeScrollHeight;
      const nearTop = beforeScrollTop <= 24;
      wrap.scrollTop = nearTop ? 0 : Math.max(0, beforeScrollTop + delta);
    };
    const updateEmptyState = (wrap) => {
      const empty = wrap.querySelector('.soft');
      const visible = wrap.querySelector('.log-line:not([hidden])');
      if (visible) { if (empty) empty.remove(); return; }
      if (empty) {
        empty.textContent = logHistory.length === 0 ? 'No log entries yet.' : 'No log entries match current filters.';
      } else {
        const msg = document.createElement('div');
        msg.className = 'soft';
        msg.textContent = logHistory.length === 0 ? 'No log entries yet.' : 'No log entries match current filters.';
        wrap.appendChild(msg);
      }
    };
    const trimLogEntries = () => {
      if (!liveLogHost) return;
      const wrap = liveLogHost.querySelector('.log-wrap');
      if (!wrap) return;
      const logDomLimit = 1000;
      while (wrap.querySelectorAll('.log-line').length > logDomLimit) {
        const lines = Array.from(wrap.querySelectorAll('.log-line'));
        const hiddenLine = lines.reverse().find((line) => line.hidden);
        const toRemove = hiddenLine || wrap.querySelector('.log-line:last-of-type');
        if (!toRemove) break;
        toRemove.remove();
      }
      updateEmptyState(wrap);
    };
    const isAnyFilterEnabled = () => allLogTags.some((tag) => logFilters[tag] !== false);
    const isAllFilterEnabled = () => allLogTags.every((tag) => logFilters[tag] !== false);
    const isAnyKindEnabled = () => allLogKinds.some((kind) => logKindFilters[kind] !== false);
    const isAllKindEnabled = () => allLogKinds.every((kind) => logKindFilters[kind] !== false);
    const updateFilterButtons = () => {
      const kindsToggle = byId('logKindsToggle');
      if (kindsToggle) {
        const allVisible = isAllKindEnabled();
        kindsToggle.textContent = allVisible ? 'Hide kinds' : 'Show kinds';
        kindsToggle.className = 'log-filter log-filter-toggle' + (!allVisible ? ' active' : '');
      }
      const tagsToggle = byId('logTagsToggle');
      if (tagsToggle) {
        const allVisible = isAllFilterEnabled();
        tagsToggle.textContent = allVisible ? 'Hide tags' : 'Show tags';
        tagsToggle.className = 'log-filter log-filter-toggle' + (!allVisible ? ' active' : '');
      }
      document.querySelectorAll('[data-filter-tag]').forEach((btn) => {
        const tag = (btn.dataset.filterTag || 'GEN').toUpperCase();
        const enabled = logFilters[tag] !== false;
        btn.className = 'log-filter ' + logTagClassForName(tag).replace('log-tag-', 'log-filter-') + (enabled ? ' active' : '');
      });
      document.querySelectorAll('[data-filter-kind]').forEach((btn) => {
        const kind = (btn.dataset.filterKind || 'info').toLowerCase();
        const enabled = logKindFilters[kind] !== false;
        btn.className = 'log-filter ' + logKindClassForName(kind).replace('log-kind-', 'log-filter-') + (enabled ? ' active' : '');
      });
    };
    const setLogUi = () => {
      const button = byId('logToggle');
      const reload = byId('logReload');
      const state = byId('logLiveState');
      const wrap = liveLogHost ? liveLogHost.querySelector('.log-wrap') : null;
      const controls = liveLogHost ? liveLogHost.querySelector('.log-controls') : null;
      if (button) {
        button.textContent = logPaused ? 'Resume' : 'Pause';
      }
      if (reload) {
        reload.style.display = logPaused ? '' : 'none';
      }
      if (state) {
        state.textContent = logPaused ? 'paused' : 'live';
        state.className = 'pill ' + (logPaused ? 'offline' : 'live');
      }
      if (controls) controls.style.display = '';
      if (wrap) wrap.classList.toggle('paused', logPaused);
      updateFilterButtons();
      logHistory.forEach((entry) => {
        if (entry.el) entry.el.hidden = !matchesLogFilters(entry);
      });
      if (wrap) updateEmptyState(wrap);
    };
    const closeLogStream = () => {
      if (logSource) {
        logSource.close();
        logSource = null;
      }
    };
    const stopLiveLog = () => {
      logPageActive = false;
      if (logStartupTimer) {
        clearTimeout(logStartupTimer);
        logStartupTimer = null;
      }
      if (logFetchAbort) {
        logFetchAbort.abort();
        logFetchAbort = null;
      }
      closeLogStream();
    };
    const fetchLogHistory = async (preserveScroll = false) => {
      const wrap = liveLogHost.querySelector('.log-wrap');
      if (!wrap) return;
      const beforeScrollTop = preserveScroll ? wrap.scrollTop : 0;
      const beforeScrollHeight = preserveScroll ? wrap.scrollHeight : 0;
      try {
        if (logFetchAbort) logFetchAbort.abort();
        logFetchAbort = new AbortController();
        const response = await fetch('/log', { cache: 'no-store', signal: logFetchAbort.signal });
        const entries = await response.json();
        if (!logPageActive) return;
        logHistory = Array.isArray(entries) ? entries.map(parseLogEntry) : [];
        const frag = document.createDocumentFragment();
        for (let i = logHistory.length - 1; i >= 0; i--) {
          const entry = logHistory[i];
          const el = createLogEntryElement(entry);
          entry.el = el;
          el.hidden = !matchesLogFilters(entry);
          frag.appendChild(el);
        }
        wrap.innerHTML = '';
        wrap.appendChild(frag);
        trimLogEntries();
        updateEmptyState(wrap);
        if (preserveScroll) preserveLiveScroll(wrap, beforeScrollTop, beforeScrollHeight);
      } catch (err) {
        if (err && err.name === 'AbortError') return;
        wrap.innerHTML = "<div class='soft'>Failed to load live log.</div>";
      } finally {
        if (logFetchAbort && logFetchAbort.signal.aborted) {
          logFetchAbort = null;
        }
      }
    };
    const openLogStream = () => {
      if (!logPageActive || logPaused || !window.EventSource || logSource) return;
      closeLogStream();
      try {
        logSource = new EventSource('/log-stream');
        logSource.addEventListener('log', (event) => {
          if (logPaused || !liveLogHost) return;
          const wrap = liveLogHost.querySelector('.log-wrap');
          if (!wrap) return;
          const parsed = parseLogEntry(event.data);
          logHistory.push(parsed);
          const beforeScrollTop = wrap.scrollTop;
          const beforeScrollHeight = wrap.scrollHeight;
          const el = createLogEntryElement(parsed);
          parsed.el = el;
          el.hidden = !matchesLogFilters(parsed);
          wrap.insertBefore(el, wrap.firstChild);
          trimLogEntries();
          preserveLiveScroll(wrap, beforeScrollTop, beforeScrollHeight);
          updateEmptyState(wrap);
        });
      } catch (err) {
        closeLogStream();
      }
    };
    window.addEventListener('pagehide', stopLiveLog);
    window.addEventListener('beforeunload', stopLiveLog);
    if (liveLogHost) {
      liveLogHost.addEventListener('click', (event) => {
        const target = event.target.closest('button');
        if (!target) return;
        if (target.id === 'logToggle') {
          logPaused = !logPaused;
          localStorage.setItem(logStateKey, logPaused ? '1' : '0');
          setLogUi();
          if (logPaused) closeLogStream(); else openLogStream();
          return;
        }
        if (target.id === 'logReload') {
          if (!logPaused) return;
          fetchLogHistory(true).then(setLogUi);
          return;
        }
        if (target.id === 'logKindsToggle') {
          const shouldShowAll = !isAllKindEnabled();
          allLogKinds.forEach((kind) => { logKindFilters[kind] = shouldShowAll; });
          localStorage.setItem(logKindFiltersKey, JSON.stringify(logKindFilters));
          setLogUi();
          return;
        }
        if (target.id === 'logTagsToggle') {
          const shouldShowAll = !isAllFilterEnabled();
          allLogTags.forEach((tag) => { logFilters[tag] = shouldShowAll; });
          localStorage.setItem(logFiltersKey, JSON.stringify(logFilters));
          setLogUi();
          return;
        }
        const tag = target.dataset.filterTag;
        if (tag) {
          const upper = tag.toUpperCase();
          logFilters[upper] = logFilters[upper] === false;
          localStorage.setItem(logFiltersKey, JSON.stringify(logFilters));
          setLogUi();
          return;
        }
        const kind = target.dataset.filterKind;
        if (!kind) return;
        const lower = kind.toLowerCase();
        logKindFilters[lower] = logKindFilters[lower] === false;
        localStorage.setItem(logKindFiltersKey, JSON.stringify(logKindFilters));
        setLogUi();
      });
    }
    const startLiveLog = () => {
      if (!liveLogHost) return;
      logStartupTimer = window.setTimeout(() => {
        if (!logPageActive || document.hidden) return;
        fetchLogHistory(false).then(() => {
          if (!logPageActive) return;
          setLogUi();
          openLogStream();
        });
      }, 120);
    };
    startLiveLog();
  </script>
</body>
</html>
)rawliteral";

extern const char SETUP_HTML[] PROGMEM = R"rawliteral(
<!doctype html>
<html lang='uk'>
<head>
  <meta charset='utf-8'>
  <meta name='viewport' content='width=device-width, initial-scale=1'>
  <title>BMS Setup</title>
  <style>
    :root{
      --bg:#121212;--text:#f2f2f2;--muted:#a8a8a8;--ok:#4caf50;--warn:#ffb74d;--bad:#ef5350;
      --accent:#557700;--accent-text:#b5d36b;--panel:#1d1d1d;--panel2:#262626;--line:#353535;
      --cell-low-bg:#181818;--cell-high-bg:#262626;--fill-low:#6e6e6e;--fill-mid:#9c9c9c;--fill-high:#d0d0d0;
    }
    *{box-sizing:border-box}
    body{margin:0;padding:18px;font-family:Arial,Helvetica,sans-serif;background:var(--bg);color:var(--text)}
    a{color:var(--accent-text);text-decoration:none}
    .top-nav{display:flex;align-items:center;gap:10px;flex-wrap:wrap;justify-content:flex-end}
    .top-nav a,.top-nav .active{display:inline-flex;align-items:center;padding:6px 12px;border-radius:999px;border:1px solid var(--line);background:var(--panel2);color:var(--text);font-size:13px;line-height:1.2;white-space:nowrap}
    .top-nav a:hover{border-color:var(--accent)}
    .top-nav .active{border-color:var(--accent);background:rgba(85,119,0,.18);color:var(--accent-text);pointer-events:none;cursor:default}
    .card{background:var(--panel);border:1px solid var(--line);border-radius:12px}
    .build-badge{position:fixed;right:12px;bottom:12px;z-index:30;padding:5px 10px;border-radius:999px;border:1px solid var(--line);background:rgba(22,22,22,.9);color:var(--muted);font:600 11px/1.2 Consolas,Monaco,'Courier New',monospace}
    __CUSTOM_CSS__
    .wrap{max-width:1100px;margin:0 auto;padding-bottom:72px}
    .hero{display:flex;justify-content:space-between;align-items:flex-end;gap:16px;margin-bottom:18px}
    h1{margin:0;font-size:30px}
    .sub{color:var(--muted);margin-top:6px}
    .card{padding:18px}
    .banner{margin-bottom:16px;padding:12px 14px;border:1px solid var(--line);border-radius:12px;background:rgba(255,255,255,0.03)}
    .grid{display:grid;grid-template-columns:repeat(12,1fr);gap:14px}
    .section{grid-column:span 12;padding:16px;border:1px solid var(--line);border-radius:16px;background:rgba(255,255,255,0.02)}
    .section-title{margin:0 0 14px 0;font-size:14px;letter-spacing:.08em;text-transform:uppercase;color:var(--accent-text)}
    .settings-group{padding:0;overflow:hidden}
    .settings-group>summary{list-style:none;display:flex;align-items:center;gap:12px;padding:16px 18px;color:var(--accent-text);font-size:14px;font-weight:700;letter-spacing:.08em;text-transform:uppercase;cursor:pointer;user-select:none;background:rgba(255,255,255,.025)}
    .settings-group>summary::-webkit-details-marker{display:none}
    .settings-group>summary::after{content:'+';margin-left:auto;color:var(--muted);font-size:20px;font-weight:400;line-height:1}
    .settings-group[open]>summary::after{content:'−'}
    .settings-group[open]>summary{border-bottom:1px solid var(--line)}
    .settings-body{padding:16px}
    .settings-subtitle{margin:18px 0 12px;color:var(--muted);font-size:12px;letter-spacing:.08em;text-transform:uppercase}
    .section-grid{display:grid;grid-template-columns:repeat(12,1fr);gap:14px}
    .field{grid-column:span 6;display:flex;flex-direction:column;gap:8px}
    .field.third{grid-column:span 4}
    .field.half{grid-column:span 6}
    .field.full{grid-column:span 12}
    .field.toggle{justify-content:flex-start}
    label{font-size:12px;letter-spacing:.08em;text-transform:uppercase;color:var(--muted)}
    input[type=text],input[type=password],input[type=number],input[type=file],select,textarea{
      width:100%;padding:12px 14px;border-radius:12px;border:1px solid var(--line);
      background:var(--panel2);color:var(--text);font:inherit;outline:none;
    }
    textarea{min-height:160px;resize:vertical;font-family:monospace}
    .check{display:flex;align-items:center;gap:10px;padding:12px 14px;border-radius:12px;border:1px solid var(--line);background:var(--panel2);min-height:48px}
    .firmware-row{display:flex;gap:12px;align-items:flex-end;flex-wrap:wrap}
    .firmware-row .file-input{flex:1 1 320px}
    .firmware-row .upload-btn{white-space:nowrap}
    .actions{display:flex;gap:12px;flex-wrap:wrap;margin-top:18px}
    .footer-actions{display:flex;gap:12px;flex-wrap:wrap;justify-content:flex-start;margin-top:18px}
    .btn{appearance:none;border:1px solid var(--accent);background:var(--accent);color:#fff;padding:12px 18px;border-radius:12px;font:inherit;font-weight:700;cursor:pointer}
    .btn.secondary{background:transparent;color:var(--text)}
    .note{font-size:12px;color:var(--muted);margin-top:4px}
    @media (max-width:900px){.field,.field.third,.field.half{grid-column:span 12}}
  </style>
</head>
<body>
  <div class='wrap'>
    <div class='hero'>
      <div>
        <h1>BMS Setup</h1>
      </div>
      __TOP_ACTION__
    </div>

    <div class='banner'>__STATUS__</div>

    <form id='setup-form' data-bms-model='__BMS_MODEL_DATA__' method='post' action='/save'>
      <div class='card'>
        <div class='grid'>
          <details class='section settings-group'>
            <summary>Wi-Fi</summary>
            <div class='settings-body'>
            <div class='section-grid'>
              <div class='field third'>
                <label for='wifi_ssid'>Wi-Fi SSID</label>
                <input id='wifi_ssid' name='wifi_ssid' type='text' value='__WIFI_SSID__' autocomplete='off'>
              </div>
              <div class='field third'>
                <label for='wifi_password'>Wi-Fi password</label>
                <input id='wifi_password' name='wifi_password' type='password' value='' autocomplete='new-password' placeholder='leave blank to keep current'>
                <div class='note'>Empty password keeps the stored one.</div>
              </div>
              <div class='field third'>
                <label for='wifi_hidden'>Search hidden networks</label>
                <div class='check'>
                  <input id='wifi_hidden' name='wifi_hidden' type='checkbox' __WIFI_HIDDEN_CHECKED__>
                  <span class='note' style='margin:0'>Scan hidden SSIDs</span>
                </div>
              </div>
            </div>
            </div>
          </details>

          <details class='section settings-group'>
            <summary>Security</summary>
            <div class='settings-body'>
            <div class='section-grid'>
              <div class='field half'>
                <label for='auth_username'>Admin login</label>
                <input id='auth_username' name='auth_username' type='text' minlength='1' maxlength='32' autocomplete='username' placeholder='Current: __AUTH_USERNAME__'>
                <label for='auth_password'>Admin password</label>
                <input id='auth_password' name='auth_password' type='password' minlength='8' maxlength='64' autocomplete='new-password' placeholder='Leave blank to keep current'>
                <label for='auth_password_confirm' style='margin-top:10px'>Confirm new password</label>
                <input id='auth_password_confirm' name='auth_password_confirm' type='password' minlength='8' maxlength='64' autocomplete='new-password' placeholder='Enter the new password again'>
                <div class='note'>Status: <strong>__AUTH_PASSWORD_STATE__</strong>. A password is required for requests from outside this local subnet.</div>
                <div class='note'>Leave the login blank to keep the current one. HTTP traffic is not encrypted; use a trusted network or VPN for remote access.</div>
              </div>
              <div class='field half'>
                <label for='require_local_password'>Local network access</label>
                <div class='check'>
                  <input id='require_local_password' name='require_local_password' type='checkbox' __AUTH_LOCAL_CHECKED__>
                  <label for='require_local_password' style='margin:0'>Require password on the local network too</label>
                </div>
                <div class='note'>If unchecked, clients in the ESP32's subnet can open the interface without a password.</div>
              </div>
              <div class='field full'>
                <div class='check'>
                  <input id='dashboard_always_public' name='dashboard_always_public' type='checkbox' __DASH_PUBLIC_CHECKED__>
                  <label for='dashboard_always_public' style='margin:0'>Always show dashboard without a password</label>
                </div>
                <div class='note'>The dashboard and its read-only telemetry endpoint will be public, including outside the local network. Other pages and controls still require authorization.</div>
              </div>
              <div class='field full'>
                <button class='btn secondary' type='submit' name='clear_auth_password' value='1' formnovalidate onclick='return confirm("Clear the stored admin password?")'>Reset admin password</button>
                <div class='note'>Clearing the password blocks access from outside the local subnet.</div>
              </div>
            </div>
            </div>
          </details>

          <details class='section settings-group'>
            <summary>BMS</summary>
            <div class='settings-body'>
            <div class='field full' style='margin-bottom:12px'>
              <div class='check'>
                <input id='enable_bms' name='enable_bms' type='checkbox' __ENABLE_BMS_CHECKED__>
                <label for='enable_bms' style='margin:0'>Enable BMS</label>
              </div>
              <div class='note'>When disabled, BMS polling, Bluetooth monitoring, controls, logs, and the navigation tab are turned off.</div>
            </div>
            <div class='section-grid'>
              <div class='field full'>
                <label for='bms_model'>BMS model</label>
                <select id='bms_model' name='bms_model'>
                  <option value='vision_modbus' __BMS_MODEL_VISION_SELECTED__>Vision V-LFP48100 · Modbus RTU</option>
                  <option value='jkong' __BMS_MODEL_JKONG_SELECTED__>JKong</option>
                  <option value='daly' __BMS_MODEL_DALY_SELECTED__>DALY BMS</option>
                </select>
                <div class='note'>Vision uses Modbus RTU. JKong and DALY support both Bluetooth and wired modes.</div>
              </div>
              <div id='bms-transport-field' class='field full' hidden>
                <label for='bms_transport'>Connection</label>
                <select id='bms_transport' name='bms_transport'>
                  <option value='bluetooth' __BMS_BT_DISABLED__ __BMS_TRANSPORT_BLUETOOTH_SELECTED__>Bluetooth</option>
                  <option value='wired' __BMS_TRANSPORT_WIRED_SELECTED__>Wired UART / RS485</option>
                </select>
              </div>
            </div>
            <div id='bms-wired-common' hidden>
            <div class='section-grid'>
              <div class='field third'>
                <label for='bms_de_pin'>BMS DE pin</label>
                <input id='bms_de_pin' name='bms_de_pin' type='number' min='0' max='39' value='__BMS_DE_PIN__'>
              </div>
              <div class='field third'>
                <label for='bms_rx_pin'>BMS RX pin</label>
                <input id='bms_rx_pin' name='bms_rx_pin' type='number' min='0' max='39' value='__BMS_RX_PIN__'>
              </div>
              <div class='field third'>
                <label for='bms_tx_pin'>BMS TX pin</label>
                <input id='bms_tx_pin' name='bms_tx_pin' type='number' min='0' max='39' value='__BMS_TX_PIN__'>
              </div>
            </div>
            </div>
            <div id='bms-vision-options' hidden>
            <h3 class='settings-subtitle'>Vision Modbus address range</h3>
            <div class='section-grid'>
              <div class='field third'>
                <label for='preferred_bms_id'>Preferred BMS ID</label>
                <input id='preferred_bms_id' name='preferred_bms_id' type='number' min='1' max='16' value='__PREFERRED_BMS_ID__'>
              </div>
              <div class='field third'>
                <label for='bms_id_min'>BMS ID min</label>
                <input id='bms_id_min' name='bms_id_min' type='number' min='1' max='16' value='__BMS_ID_MIN__'>
              </div>
              <div class='field third'>
                <label for='bms_id_max'>BMS ID max</label>
                <input id='bms_id_max' name='bms_id_max' type='number' min='1' max='16' value='__BMS_ID_MAX__'>
              </div>
            </div>
            </div>
            <div id='bms-jkong-options' hidden>
              <h3 class='settings-subtitle'>JKong</h3>
              <div class='note'>Bluetooth uses JK02 BLE telemetry. Wired mode requires the JK BMS RS485 Modbus V1.0 protocol, 115200 8N1.</div>
              <div id='jk-wired-options' class='section-grid' hidden>
                <div class='field third'>
                  <label for='jk_bms_address'>JKong device address</label>
                  <input id='jk_bms_address' name='jk_bms_address' type='number' min='1' max='247' value='__JK_BMS_ADDRESS__'>
                </div>
              </div>
            </div>
            <div id='bms-daly-options' hidden>
              <h3 class='settings-subtitle'>DALY BMS</h3>
              <div class='note'>Bluetooth uses DALY BLE. Wired mode uses the DALY A5 UART protocol at 9600 8N1. The active balancer remains a separate BLE device.</div>
            </div>
            <div id='bms-ble-picker' hidden>
              <div class='note'>Selected BMS: <strong id='bms-ble-selected'>__BMS_BLE_SELECTED__</strong></div>
              <div class='firmware-row' style='margin-top:10px'>
                <button class='btn secondary' id='bms-ble-scan' type='button'>Scan for BMS</button>
                <span class='note' id='bms-ble-scan-status'>Scan starts only when requested.</span>
              </div>
              <div id='bms-ble-devices' style='display:grid;gap:8px;margin-top:12px'></div>
            </div>
            </div>
          </details>

          <details class='section settings-group'>
            <summary>Balancer</summary>
            <div class='settings-body'>
            <div class='field full' style='margin-bottom:12px'>
              <label for='balancer_model'>Balancer model</label>
              <select id='balancer_model' name='balancer_model'>
                <option value='daly_ble' __BALANCER_MODEL_DALY_SELECTED__>DALY Active Balancer · Bluetooth</option>
              </select>
            </div>
            <div id='balancer-daly-options'>
            <div class='field full' style='margin-bottom:12px'>
              <label for='balancer_password'>DALY parameter password</label>
              <input id='balancer_password' name='balancer_password' type='password' value='__BALANCER_PASSWORD__' maxlength='16' autocomplete='new-password'>
            </div>
            <div class='section-grid'>
              <div class='field full'>
                <div class='check'>
                  <input id='enable_daly_ble' name='enable_daly_ble' type='checkbox' __ENABLE_DALY_BT_CHECKED__>
                  <label for='enable_daly_ble' style='margin:0'>Enable balancer</label>
                </div>
                <div class='note' style='margin-top:6px'>When disabled, Bluetooth monitoring, scanning, logs, and the navigation tab are turned off.</div>
                <div class='note'>BMS and balancer BLE links can run at the same time. Starting a scan briefly pauses both monitors while nearby devices are discovered.</div>
                <div class='note'>Selected device: <strong id='daly-ble-selected'>__DALY_BLE_SELECTED__</strong></div>
                <div class='firmware-row' style='margin-top:10px'>
                  <button class='btn secondary' id='daly-ble-scan' type='button'>Scan for devices</button>
                  <span class='note' id='daly-ble-scan-status'>Scan starts only when requested.</span>
                </div>
                <div id='daly-ble-devices' style='display:grid;gap:8px;margin-top:12px'></div>
                <div class='note' style='margin-top:10px'>Save settings to apply the enable switch. Device selection is saved immediately.</div>
              </div>
            </div>
            </div>
            </div>
          </details>

          <details class='section settings-group'>
            <summary>Inverter</summary>
            <div class='settings-body'>
            <div class='field full' style='margin-bottom:12px'>
              <label for='inverter_model'>Inverter model</label>
              <select id='inverter_model' name='inverter_model'>
                <option value='deye_can' __INVERTER_MODEL_DEYE_SELECTED__>Deye · CAN</option>
              </select>
            </div>
            <div id='inverter-deye-options'>
            <div class='section-grid'>
              <div class='field third toggle'>
                <label for='enable_deye_can'>Enable inverter</label>
                <div class='check'>
                  <input id='enable_deye_can' name='enable_deye_can' type='checkbox' __ENABLE_CAN_CHECKED__>
                  <span class='note' style='margin:0'>Enables Deye CAN telemetry, diagnostics, logs, and the navigation tab</span>
                </div>
              </div>
              <div class='field third can-pin'>
                <label for='can_rx_pin'>CAN RX pin</label>
                <input id='can_rx_pin' name='can_rx_pin' type='number' min='0' max='39' value='__CAN_RX_PIN__'>
              </div>
              <div class='field third can-pin'>
                <label for='can_tx_pin'>CAN TX pin</label>
                <input id='can_tx_pin' name='can_tx_pin' type='number' min='0' max='39' value='__CAN_TX_PIN__'>
              </div>
            </div>
            </div>
            </div>
          </details>

          <details class='section settings-group'>
            <summary>System</summary>
            <div class='settings-body'>
            <div class='section-grid'>
              <div class='field full'>
                <label for='custom_css'>Custom CSS</label>
                <textarea id='custom_css' name='custom_css' placeholder='Add extra CSS rules here...'>__CUSTOM_CSS_TEXT__</textarea>
              </div>
            </div>
            <div class='footer-actions'>
              <button class='btn secondary' type='submit' formaction='/reboot' formmethod='post'>Reboot</button>
              <button class='btn secondary' type='submit' formaction='/reset' formmethod='post'>Reset config</button>
            </div>
            </div>
          </details>

          <details class='section settings-group'>
            <summary>Diagnostics</summary>
            <div class='settings-body'>
            <div class='section-grid'>
              <div class='field third'>
                <label for='log_buffer_size_default'>Device log buffer</label>
                <input id='log_buffer_size_default' name='log_buffer_size_default' type='number' min='1' max='__LOG_BUFFER_SIZE_MAX__' value='__LOG_BUFFER_SIZE_DEFAULT__'>
                <div class='note'>How many log entries are kept in RAM for non-BMS/CAN tags.</div>
              </div>
              <div class='field third'>
                <label for='log_buffer_size_bms_can'>BMS/CAN log buffer</label>
                <input id='log_buffer_size_bms_can' name='log_buffer_size_bms_can' type='number' min='1' max='__LOG_BUFFER_SIZE_MAX__' value='__LOG_BUFFER_SIZE_BMS_CAN__'>
                <div class='note'>How many log entries are kept in RAM for BMS and CAN.</div>
              </div>
              <div class='field third'>
                <label for='log_dom_limit'>Browser log limit</label>
                <input id='log_dom_limit' name='log_dom_limit' type='number' min='1' max='5000' value='__LOG_DOM_LIMIT__'>
                <div class='note'>How many rendered rows the browser keeps before trimming old ones.</div>
              </div>
            </div>
            <div class='firmware-row' style='margin-top:14px'>
              <a class='btn secondary' href='/logs'>Live logs</a>
              <a class='btn secondary' href='/bms'>BMS diagnostics</a>
              <a class='btn secondary' href='/balancer'>Balancer diagnostics</a>
              <a class='btn secondary' href='/inverter'>Inverter diagnostics</a>
            </div>
            </div>
          </details>
        </div>
        <div class='footer-actions'>
          <button class='btn' type='submit'>Save & reboot</button>
        </div>
      </div>
    </form>

    <form method='post' action='/update' enctype='multipart/form-data' style='margin-top:16px'>
      <details class='section settings-group'>
        <summary>Firmware update</summary>
        <div class='settings-body'>
          <div class='section-grid'>
            <div class='field full'>
              <label for='firmware_file'>Binary file</label>
              <div class='firmware-row'>
                <input class='file-input' id='firmware_file' name='firmware_file' type='file' accept='.bin,application/octet-stream'>
                <button class='btn upload-btn' type='submit'>Upload firmware</button>
              </div>
              <div class='note'>Device will reboot automatically after a successful upload.</div>
            </div>
          </div>
        </div>
      </details>
    </form>
  </div>
  __BUILD_BADGE__
  <script>
    const canToggle = document.getElementById('enable_deye_can');
    const canPins = document.querySelectorAll('.can-pin');
    const updateCanPins = () => {
      const show = canToggle && canToggle.checked;
      canPins.forEach((el) => {
        el.style.display = show ? '' : 'none';
      });
    };
    if (canToggle) {
      canToggle.addEventListener('change', updateCanPins);
      updateCanPins();
    }

    const bmsModelSelect = document.getElementById('bms_model');
    const bmsBlePicker = document.getElementById('bms-ble-picker');
    const bmsTransportField = document.getElementById('bms-transport-field');
    const bmsTransportSelect = document.getElementById('bms_transport');
    const bmsBluetoothOption = bmsTransportSelect.querySelector('option[value="bluetooth"]');
    const setupForm = document.getElementById('setup-form');
    const bmsWiredCommon = document.getElementById('bms-wired-common');
    const jkWiredOptions = document.getElementById('jk-wired-options');
    const bmsModelOptions = {
      vision_modbus: document.getElementById('bms-vision-options'),
      jkong: document.getElementById('bms-jkong-options'),
      daly: document.getElementById('bms-daly-options')
    };
    const updateBmsModelOptions = () => {
      Object.entries(bmsModelOptions).forEach(([model, panel]) => {
        panel.hidden = bmsModelSelect.value !== model;
      });
      const vision = bmsModelSelect.value === 'vision_modbus';
      setupForm.dataset.bmsModel = bmsModelSelect.value;
      bmsBluetoothOption.disabled = vision;
      bmsBluetoothOption.hidden = vision;
      if (vision) bmsTransportSelect.value = 'wired';
      const wired = vision || bmsTransportSelect.value === 'wired';
      bmsTransportField.hidden = vision;
      bmsWiredCommon.hidden = !wired;
      document.getElementById('bms-vision-options').hidden = !vision;
      jkWiredOptions.hidden = bmsModelSelect.value !== 'jkong' || !wired;
      bmsBlePicker.hidden = vision || wired;
    };
    bmsModelSelect.addEventListener('change', updateBmsModelOptions);
    bmsTransportSelect.addEventListener('change', updateBmsModelOptions);
    let activeBmsModel = bmsModelSelect.value;
    bmsModelSelect.addEventListener('change', () => {
      if (activeBmsModel === 'vision_modbus' && bmsModelSelect.value !== 'vision_modbus') bmsTransportSelect.value = 'bluetooth';
      if (bmsModelSelect.value === 'vision_modbus') bmsTransportSelect.value = 'wired';
      activeBmsModel = bmsModelSelect.value;
      updateBmsModelOptions();
    });
    updateBmsModelOptions();

    const balancerModelSelect = document.getElementById('balancer_model');
    const balancerDalyOptions = document.getElementById('balancer-daly-options');
    const updateBalancerModelOptions = () => {
      balancerDalyOptions.hidden = balancerModelSelect.value !== 'daly_ble';
    };
    balancerModelSelect.addEventListener('change', updateBalancerModelOptions);
    updateBalancerModelOptions();

    const inverterModelSelect = document.getElementById('inverter_model');
    const inverterDeyeOptions = document.getElementById('inverter-deye-options');
    const updateInverterModelOptions = () => {
      inverterDeyeOptions.hidden = inverterModelSelect.value !== 'deye_can';
    };
    inverterModelSelect.addEventListener('change', updateInverterModelOptions);
    updateInverterModelOptions();

    const dalyScanButton = document.getElementById('daly-ble-scan');
    const dalyScanStatus = document.getElementById('daly-ble-scan-status');
    const dalyDevices = document.getElementById('daly-ble-devices');
    const dalySelected = document.getElementById('daly-ble-selected');
    let dalyScanPollTimer = 0;

    function renderDalyDevices(data) {
      dalySelected.textContent = data.selected || 'No device selected';
      dalyDevices.replaceChildren();
      if (data.running) {
        dalyScanStatus.textContent = 'Scanning nearby BLE devices…';
        dalyScanButton.disabled = true;
        return;
      }

      dalyScanButton.disabled = false;
      if (!Array.isArray(data.devices) || data.devices.length === 0) {
        dalyScanStatus.textContent = 'Scan finished. No devices found.';
        return;
      }

      dalyScanStatus.textContent = 'Select the DALY device from the scan results.';
      data.devices.forEach((device) => {
        const row = document.createElement('div');
        row.style.cssText = 'display:flex;align-items:center;justify-content:space-between;gap:12px;padding:10px;border:1px solid var(--line);border-radius:10px;background:var(--panel2)';

        const details = document.createElement('div');
        details.style.cssText = 'min-width:0;overflow-wrap:anywhere';
        const title = document.createElement('strong');
        title.textContent = (device.name || 'Unnamed BLE device') + (device.daly_like ? ' · DALY' : '');
        const meta = document.createElement('div');
        meta.className = 'note';
        meta.textContent = (device.address || '') + ' · ' + Number(device.rssi || 0) + ' dBm';
        details.append(title, meta);

        const select = document.createElement('button');
        select.className = 'btn secondary';
        select.type = 'button';
        select.textContent = device.address === data.selected ? 'Selected' : 'Select';
        select.disabled = device.address === data.selected;
        select.addEventListener('click', async () => {
          select.disabled = true;
          try {
            const response = await fetch('/daly/select', {
              method: 'POST',
              headers: {'Content-Type': 'application/x-www-form-urlencoded'},
              body: new URLSearchParams({address: device.address, address_type: String(device.address_type || 0)})
            });
            const result = await response.json();
            if (!response.ok) throw new Error(result.error || 'Could not select device');
            dalySelected.textContent = result.selected;
            dalyScanStatus.textContent = 'Device selection saved.';
            renderDalyDevices({...data, selected: result.selected});
          } catch (error) {
            dalyScanStatus.textContent = error.message || 'Could not select device.';
            select.disabled = false;
          }
        });

        row.append(details, select);
        dalyDevices.append(row);
      });
    }

    async function pollDalyScan() {
      try {
        const response = await fetch('/daly/scan-status', {cache: 'no-store'});
        const data = await response.json();
        renderDalyDevices(data);
        if (data.running) dalyScanPollTimer = window.setTimeout(pollDalyScan, 900);
      } catch (error) {
        dalyScanButton.disabled = false;
        dalyScanStatus.textContent = 'Could not read BLE scan status.';
      }
    }

    dalyScanButton.addEventListener('click', async () => {
      if (dalyScanPollTimer) window.clearTimeout(dalyScanPollTimer);
      dalyScanButton.disabled = true;
      dalyScanStatus.textContent = 'Starting scan…';
      dalyDevices.replaceChildren();
      try {
        const response = await fetch('/daly/scan', {method: 'POST'});
        const result = await response.json();
        if (!response.ok) throw new Error(result.error || 'Could not start BLE scan');
        dalyScanPollTimer = window.setTimeout(pollDalyScan, 250);
      } catch (error) {
        dalyScanButton.disabled = false;
        dalyScanStatus.textContent = error.message || 'Could not start BLE scan.';
      }
    });

    const bmsScanButton = document.getElementById('bms-ble-scan');
    const bmsScanStatus = document.getElementById('bms-ble-scan-status');
    const bmsDevices = document.getElementById('bms-ble-devices');
    const bmsSelected = document.getElementById('bms-ble-selected');
    let bmsScanPollTimer = 0;

    async function pollBmsScan() {
      try {
        const response = await fetch('/daly/scan-status', {cache: 'no-store'});
        const data = await response.json();
        bmsSelected.textContent = data.bms_selected || 'No device selected';
        bmsDevices.replaceChildren();
        if (data.running) {
          bmsScanStatus.textContent = 'Scanning nearby BLE devices…';
          bmsScanButton.disabled = true;
          bmsScanPollTimer = window.setTimeout(pollBmsScan, 900);
          return;
        }
        bmsScanButton.disabled = false;
        const typedMatches = (data.devices || []).filter((device) => bmsModelSelect.value === 'jkong' ? device.jk_like : device.daly_like);
        const matches = typedMatches.length ? typedMatches : (data.devices || []);
        if (!matches.length) {
          bmsScanStatus.textContent = 'No matching BMS found. Check that it is powered and nearby.';
          return;
        }
        bmsScanStatus.textContent = 'Select the BMS to monitor.';
        matches.forEach((device) => {
          const row = document.createElement('div');
          row.style.cssText = 'display:flex;align-items:center;justify-content:space-between;gap:12px;padding:10px;border:1px solid var(--line);border-radius:10px;background:var(--panel2)';
          const details = document.createElement('div');
          details.style.cssText = 'min-width:0;overflow-wrap:anywhere';
          const title = document.createElement('strong');
          title.textContent = device.name || 'Unnamed BLE device';
          const meta = document.createElement('div');
          meta.className = 'note';
          meta.textContent = (device.address || '') + ' · ' + Number(device.rssi || 0) + ' dBm';
          details.append(title, meta);
          const select = document.createElement('button');
          select.className = 'btn secondary';
          select.type = 'button';
          select.textContent = device.address === data.bms_selected ? 'Selected' : 'Select';
          select.disabled = device.address === data.bms_selected;
          select.addEventListener('click', async () => {
            select.disabled = true;
            try {
              const response = await fetch('/bms/ble/select', {
                method: 'POST',
                headers: {'Content-Type': 'application/x-www-form-urlencoded'},
                body: new URLSearchParams({address: device.address})
              });
              const result = await response.json();
              if (!response.ok) throw new Error(result.error || 'Could not select BMS');
              bmsSelected.textContent = result.selected;
              bmsScanStatus.textContent = 'BMS selection saved.';
              pollBmsScan();
            } catch (error) {
              bmsScanStatus.textContent = error.message || 'Could not select BMS.';
              select.disabled = false;
            }
          });
          row.append(details, select);
          bmsDevices.append(row);
        });
      } catch (error) {
        bmsScanButton.disabled = false;
        bmsScanStatus.textContent = 'Could not read BLE scan status.';
      }
    }

    bmsScanButton.addEventListener('click', async () => {
      if (bmsScanPollTimer) window.clearTimeout(bmsScanPollTimer);
      bmsScanButton.disabled = true;
      bmsScanStatus.textContent = 'Starting scan…';
      bmsDevices.replaceChildren();
      try {
        const response = await fetch('/daly/scan', {method: 'POST'});
        const result = await response.json();
        if (!response.ok) throw new Error(result.error || 'Could not start scan');
        bmsScanPollTimer = window.setTimeout(pollBmsScan, 250);
      } catch (error) {
        bmsScanButton.disabled = false;
        bmsScanStatus.textContent = error.message || 'Could not start scan.';
      }
    });
  </script>
</body>
</html>
)rawliteral";
