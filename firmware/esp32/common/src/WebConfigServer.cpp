#include "WebConfigServer.h"
#include <WiFi.h>

static const char WEB_HTML[] PROGMEM = R"rawliteral(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>CrowPanel 7" Home Assistant Dashboard</title>
<style>
  :root { --bg:#0f172a; --card:#1e293b; --border:#334155; --text:#f8fafc; --muted:#94a3b8; --accent:#38bdf8; --ok:#22c55e; --warn:#f59e0b; }
  * { box-sizing:border-box; }
  body { margin:0 auto; font-family:system-ui,-apple-system,sans-serif; background:var(--bg); color:var(--text); padding:20px; max-width:1120px; }
  h1 { margin:0 0 6px; font-size:22px; }
  h3 { margin:0 0 12px; font-size:15px; color:var(--accent); }
  .sub { color:var(--muted); margin-bottom:18px; font-size:14px; display:flex; gap:10px; flex-wrap:wrap; align-items:center; }
  .card { background:var(--card); border:1px solid var(--border); border-radius:12px; padding:16px; margin-bottom:16px; }
  .row { display:flex; gap:10px; flex-wrap:wrap; align-items:center; }
  label { display:block; font-size:12px; color:var(--muted); margin-bottom:4px; }
  input, select { background:#0f172a; color:var(--text); border:1px solid var(--border); border-radius:8px; padding:8px 10px; font-size:14px; }
  input[type=text], input[type=password], input[type=number] { width:100%; }
  input[type=range] { width:100%; padding:0; accent-color:var(--accent); }
  button { background:var(--accent); color:#0f172a; border:none; border-radius:8px; padding:9px 14px; font-weight:600; cursor:pointer; font-size:14px; }
  button.sec { background:#334155; color:var(--text); }
  button.ok { background:var(--ok); color:#052e16; }
  button.danger { background:#ef4444; color:#fff; }
  .badge { display:inline-block; padding:3px 10px; border-radius:999px; font-size:12px; font-weight:600; }
  .badge.ok { background:#14532d; color:#86efac; }
  .badge.warn { background:#78350f; color:#fde68a; }
  .grid { display:grid; grid-template-columns:repeat(4,1fr); gap:10px; margin-top:12px; }
  @media (max-width:920px){ .grid { grid-template-columns:repeat(2,1fr); } }
  @media (max-width:560px){ .grid { grid-template-columns:1fr; } }
  .tile-ed { background:#0f172a; border:1px solid var(--border); border-radius:10px; padding:10px; display:flex; flex-direction:column; gap:6px; }
  .tile-ed h4 { margin:0; font-size:13px; color:var(--accent); display:flex; justify-content:space-between; align-items:center; }
  .tabs { display:flex; gap:8px; flex-wrap:wrap; margin-bottom:12px; }
  .tab { background:#334155; color:var(--text); padding:6px 12px; border-radius:8px; cursor:pointer; font-size:13px; }
  .tab.active { background:var(--accent); color:#0f172a; font-weight:700; }
  #msg { font-size:13px; color:var(--ok); margin-left:8px; }
</style>
</head>
<body>
  <h1>CrowPanel Advance 7.0&Prime; &bull; Home Assistant Dashboard</h1>
  <div class="sub">
    <span>ESP32-S3 Standalone 800&times;480 (4&times;2 Tiles)</span>
    <span id="wifiBadge" class="badge warn">Wi-Fi...</span>
    <span id="statusBadge" class="badge warn">HA...</span>
    <span id="meshBadge" class="badge warn">Mesh...</span>
    <span id="msg"></span>
  </div>

  <div class="card">
    <h3>1. Wi-Fi &amp; Display Settings</h3>
    <div class="row" style="align-items:flex-end;margin-bottom:12px;">
      <div style="flex:1;min-width:200px;">
        <label>Wi-Fi SSID</label>
        <input id="wifiSsid" type="text" list="wifiList" placeholder="Your Wi-Fi network name">
      </div>
      <div style="flex:1;min-width:200px;">
        <label>Wi-Fi Password</label>
        <input id="wifiPass" type="password" placeholder="Leave blank to keep existing">
      </div>
      <div>
        <button class="sec" onclick="scanWifi()">Scan Wi-Fi</button>
        <button class="ok" onclick="saveWifi()">Save Wi-Fi</button>
      </div>
    </div>
    <div class="row" style="align-items:flex-end;">
      <div style="flex:1;min-width:170px;">
        <label>Backlight Brightness: <strong id="briVal">85%</strong></label>
        <input id="brightness" type="range" min="5" max="100" value="85" oninput="document.getElementById('briVal').textContent=this.value+'%'">
      </div>
      <div style="width:150px;">
        <label>Sleep Timeout (s, 0=off)</label>
        <input id="dimTimeout" type="number" min="0" max="86400" value="0">
      </div>
      <div style="width:140px;">
        <label>Sleep Action</label>
        <select id="sleepOff" style="width:100%;">
          <option value="false">Dim (10%)</option>
          <option value="true">Screen Off (0%)</option>
        </select>
      </div>
      <div style="width:120px;">
        <label>DnD Mode</label>
        <select id="dndEnabled" style="width:100%;">
          <option value="false">Off</option>
          <option value="true">On</option>
        </select>
      </div>
      <div style="width:130px;">
        <label>DnD Schedule</label>
        <select id="dndSched" style="width:100%;">
          <option value="false">Off</option>
          <option value="true">Auto</option>
        </select>
      </div>
      <div style="width:90px;">
        <label>DnD From</label>
        <input id="dndStart" type="number" min="0" max="23" value="22">
      </div>
      <div style="width:90px;">
        <label>DnD To</label>
        <input id="dndEnd" type="number" min="0" max="23" value="7">
      </div>
      <div style="flex:1;min-width:200px;">
        <label>Timezone (POSIX TZ string)</label>
        <input id="tzPosix" type="text" placeholder="CET-1CEST,M3.5.0,M10.5.0/3">
      </div>
      <div>
        <button class="sec" onclick="saveDevice()">Apply Display</button>
        <button class="danger" onclick="rebootDev()">Reboot</button>
      </div>
    </div>
  </div>

  <div class="card">
    <h3>2. Home Assistant Connection</h3>
    <div class="row" style="align-items:flex-end;">
      <div style="flex:1;min-width:220px;">
        <label>Home Assistant URL</label>
        <input id="haUrl" type="text" placeholder="http://homeassistant.local:8123">
      </div>
      <div style="flex:2;min-width:260px;">
        <label>Long-Lived Access Token (Profile &rarr; Security &rarr; Long-Lived Access Tokens)</label>
        <input id="haToken" type="password" placeholder="Paste Home Assistant token...">
      </div>
      <div>
        <button class="ok" onclick="saveConnection()">Save &amp; Connect</button>
      </div>
    </div>
  </div>

  <div class="card">
    <h3>3. UniversalMesh Sensor Node</h3>
    <div class="row" style="align-items:flex-end;margin-bottom:10px;">
      <div style="min-width:150px;">
        <label>Sensor Node Mode</label>
        <select id="umEnabled" style="width:100%;">
          <option value="true">Enabled (Sensor Node)</option>
          <option value="false">Disabled</option>
        </select>
      </div>
      <div style="flex:1;min-width:160px;">
        <label>Node Name</label>
        <input id="umNodeName" type="text" placeholder="CrowPanel-7">
      </div>
      <div style="width:120px;">
        <label>Interval (sec)</label>
        <input id="umInterval" type="number" min="10" max="3600" value="60">
      </div>
      <div style="width:110px;">
        <label>RF Fallback Ch</label>
        <input id="umChannel" type="number" min="1" max="13" value="1">
      </div>
    </div>
    <div class="row" style="align-items:flex-end;margin-bottom:10px;">
      <div style="flex:1;min-width:160px;">
        <label>Mesh Channel ("1" = Public, or custom encrypted name)</label>
        <input id="umMeshCh" type="text" placeholder="1">
      </div>
      <div style="flex:1;min-width:160px;">
        <label>Encryption Salt (lowsecc)</label>
        <input id="umSalt" type="password" placeholder="Leave blank to keep existing">
      </div>
      <div style="flex:1;min-width:180px;">
        <label>Network Key (per-network secret)</label>
        <input id="umNetKey" type="password" placeholder="Leave blank to keep existing">
      </div>
      <div>
        <button class="ok" onclick="saveMesh()">Save Mesh</button>
        <button class="sec" onclick="meshScan()">Scan Wijks</button>
        <button class="sec" onclick="meshSend()">Send Sensor</button>
      </div>
    </div>
    <div id="meshDetails" style="font-size:13px;color:var(--muted);">Loading UniversalMesh status...</div>
  </div>

  <div class="card">
    <h3>4. Pages &amp; 4&times;2 Tiles (8 per page)</h3>
    <div class="row" style="justify-content:space-between;margin-bottom:10px;">
      <div class="tabs" id="pageTabs"></div>
      <div class="row">
        <button class="sec" onclick="addPage()">+ Page</button>
        <button class="sec" onclick="autoFill()">Auto-fill from HA</button>
        <button class="ok" onclick="savePages()">Save Layout to Screen</button>
      </div>
    </div>
    <div class="row" style="margin-bottom:8px;">
      <label style="margin:0;">Page Title:</label>
      <input id="pageTitle" type="text" style="width:220px;" oninput="updatePageTitle(this.value)">
      <button class="danger" onclick="deletePage()" style="padding:6px 10px;font-size:12px;">Delete Page</button>
    </div>
    <div class="grid" id="tileGrid"></div>
  </div>

  <datalist id="entityList"></datalist>
  <datalist id="wifiList"></datalist>

<script>
let state = { config: { ha_url:'', pages:[{title:'Home',tiles:[]}] }, entities: [], connected: false, status_msg: '' };
let curPage = 0;

const ICONS = ['light','cover','climate','switch','scene','media','sensor','lock','fan','temp','power','home'];
const CARD_TYPES = [
  ['auto','Auto'], ['slider','Slider'], ['toggle','Toggle'],
  ['cover','Blinds/Cover'], ['climate','Airco/Climate'], ['sensor','Sensor']
];
const COLORS = [
  ['FD20','Amber'], ['05DF','Cyan'], ['266B','Green'], ['A25F','Purple'],
  ['3B5F','Blue'], ['F986','Red'], ['F8B2','Pink'], ['FFFF','White']
];

async function refresh() {
  try {
    const res = await fetch('/api/status');
    state = await res.json();
    document.getElementById('wifiSsid').value = state.config.wifi_ssid || '';
    document.getElementById('haUrl').value = state.config.ha_url || 'http://homeassistant.local:8123';
    document.getElementById('tzPosix').value = state.config.tz_posix || 'CET-1CEST,M3.5.0,M10.5.0/3';
    const bri = state.config.brightness ?? 85;
    document.getElementById('brightness').value = bri;
    document.getElementById('briVal').textContent = bri + '%';
    document.getElementById('dimTimeout').value = state.config.dim_timeout ?? 0;
    document.getElementById('sleepOff').value = state.config.sleep_off ? 'true' : 'false';
    document.getElementById('dndEnabled').value = state.config.dnd_enabled ? 'true' : 'false';
    document.getElementById('dndSched').value = state.config.dnd_schedule ? 'true' : 'false';
    document.getElementById('dndStart').value = state.config.dnd_start_h ?? 22;
    document.getElementById('dndEnd').value = state.config.dnd_end_h ?? 7;

    if (state.has_token && !document.getElementById('haToken').value) {
      document.getElementById('haToken').placeholder = 'Token saved (leave blank to keep existing)';
    }

    const wb = document.getElementById('wifiBadge');
    wb.textContent = state.wifi_status || 'Wi-Fi';
    wb.className = 'badge ' + (state.wifi_connected ? 'ok' : 'warn');

    const b = document.getElementById('statusBadge');
    b.textContent = state.connected ? `HA Connected (${state.entities.length} entities)` : ('HA: ' + state.status_msg);
    b.className = 'badge ' + (state.connected ? 'ok' : 'warn');

    if (state.mesh) {
      document.getElementById('umEnabled').value = state.mesh.enabled ? 'true' : 'false';
      document.getElementById('umNodeName').value = state.mesh.node_name || 'CrowPanel-7';
      document.getElementById('umInterval').value = state.mesh.interval_sec || 60;
      document.getElementById('umChannel').value = state.config.um_channel || 1;
      document.getElementById('umMeshCh').value = state.mesh.mesh_channel || '1';
      if (state.mesh.has_salt && !document.getElementById('umSalt').value) {
        document.getElementById('umSalt').placeholder = 'Salt saved (blank = keep, "-" = clear)';
      }
      if (state.mesh.has_net_key && !document.getElementById('umNetKey').value) {
        document.getElementById('umNetKey').placeholder = 'Key saved (blank = keep, "-" = clear)';
      }
      const mb = document.getElementById('meshBadge');
      mb.textContent = state.mesh.enabled ? (state.mesh.registered ? 'Mesh: Joined' : 'Mesh: Sensor ON') : 'Mesh: OFF';
      mb.className = 'badge ' + (state.mesh.enabled ? 'ok' : 'warn');
      const encTxt = state.mesh.encrypted ? ('lowsecc' + (state.mesh.has_net_key ? '+Key' : '') + (state.mesh.has_salt ? '+Salt' : '')) : 'Public Ch 1';
      document.getElementById('meshDetails').textContent =
        `MAC: ${state.mesh.local_mac} | Wijk: ${state.mesh.home_wijk_name || state.mesh.home_wijk_mac} | Mesh Ch: ${state.mesh.mesh_channel} (${state.mesh.channel_hash}) [${encTxt}] | RF Ch: ${state.mesh.channel} | CPU: ${state.mesh.cpu_temp.toFixed(1)}C | TX: ${state.mesh.tx} RX: ${state.mesh.rx} 112: ${state.mesh.emg112}`;
    }

    const dl = document.getElementById('entityList');
    dl.innerHTML = state.entities.map(e => `<option value="${e.entity_id}">${e.name} (${e.state})</option>`).join('');
    renderPages();
  } catch (err) {
    flashMsg('Status fetch error');
  }
}

function renderPages() {
  const pages = state.config.pages || [{title:'Home', tiles:[]}];
  if (curPage >= pages.length) curPage = 0;
  document.getElementById('pageTabs').innerHTML = pages.map((p, i) =>
    `<div class="tab ${i===curPage?'active':''}" onclick="selectPage(${i})">${i+1}. ${p.title||'Page'}</div>`
  ).join('');
  document.getElementById('pageTitle').value = pages[curPage].title || '';

  const tiles = pages[curPage].tiles || [];
  let html = '';
  for (let i = 0; i < 8; i++) {
    const t = tiles[i] || { entity_id:'', label:'', icon:'light', color:'FD20', card_type:'auto' };
    html += `<div class="tile-ed">
      <h4><span>Tile ${i+1}</span><button class="sec" style="padding:2px 8px;font-size:11px;" onclick="testTap(${i})">Tap</button></h4>
      <input list="entityList" placeholder="entity_id (e.g. cover.living_blind)" value="${t.entity_id||''}" onchange="setTile(${i},'entity_id',this.value)">
      <input placeholder="Custom label (optional)" value="${t.label||''}" onchange="setTile(${i},'label',this.value)">
      <div class="row">
        <select style="flex:1" onchange="setTile(${i},'card_type',this.value)">
          ${CARD_TYPES.map(([k,nm]) => `<option value="${k}" ${(t.card_type||'auto')===k?'selected':''}>${nm}</option>`).join('')}
        </select>
        <select style="flex:1" onchange="setTile(${i},'icon',this.value)">
          ${ICONS.map(ic => `<option value="${ic}" ${t.icon===ic?'selected':''}>${ic}</option>`).join('')}
        </select>
        <select style="flex:1" onchange="setTile(${i},'color',this.value)">
          ${COLORS.map(([hex,nm]) => `<option value="${hex}" ${(t.color||'FD20').toUpperCase()===hex?'selected':''}>${nm}</option>`).join('')}
        </select>
      </div>
    </div>`;
  }
  document.getElementById('tileGrid').innerHTML = html;
}

function selectPage(i) { curPage = i; renderPages(); }
function updatePageTitle(v) { state.config.pages[curPage].title = v; document.querySelectorAll('.tab')[curPage].textContent = (curPage+1)+'. '+(v||'Page'); }
function addPage() { state.config.pages.push({ title: 'Page ' + (state.config.pages.length+1), tiles: [] }); curPage = state.config.pages.length - 1; renderPages(); }
function deletePage() { if (state.config.pages.length <= 1) return; state.config.pages.splice(curPage, 1); curPage = 0; renderPages(); }

function setTile(idx, key, val) {
  const tiles = state.config.pages[curPage].tiles;
  while (tiles.length <= idx) tiles.push({entity_id:'', label:'', icon:'light', color:'FD20', card_type:'auto'});
  tiles[idx][key] = val.trim();
}

async function scanWifi() {
  flashMsg('Scanning Wi-Fi...');
  const res = await fetch('/api/wifi-scan');
  const nets = await res.json();
  document.getElementById('wifiList').innerHTML = nets.map(n => `<option value="${n.ssid}">${n.ssid} (${n.rssi} dBm)</option>`).join('');
  flashMsg(`Found ${nets.length} networks (click SSID field)`);
}

async function saveWifi() {
  const payload = {
    wifi_ssid: document.getElementById('wifiSsid').value.trim(),
    wifi_pass: document.getElementById('wifiPass').value
  };
  await fetch('/api/wifi', { method:'POST', headers:{'Content-Type':'application/json'}, body: JSON.stringify(payload) });
  document.getElementById('wifiPass').value = '';
  flashMsg('Wi-Fi saved! Connecting...');
  setTimeout(refresh, 4000);
}

async function saveDevice() {
  const payload = {
    brightness: parseInt(document.getElementById('brightness').value, 10),
    dim_timeout: parseInt(document.getElementById('dimTimeout').value, 10) || 0,
    sleep_off: document.getElementById('sleepOff').value === 'true',
    dnd_enabled: document.getElementById('dndEnabled').value === 'true',
    dnd_schedule: document.getElementById('dndSched').value === 'true',
    dnd_start_h: parseInt(document.getElementById('dndStart').value, 10),
    dnd_end_h: parseInt(document.getElementById('dndEnd').value, 10),
    tz_posix: document.getElementById('tzPosix').value.trim()
  };
  await fetch('/api/device', { method:'POST', headers:{'Content-Type':'application/json'}, body: JSON.stringify(payload) });
  flashMsg('Display settings applied!');
}

async function saveConnection() {
  const payload = {
    ha_url: document.getElementById('haUrl').value.trim(),
    ha_token: document.getElementById('haToken').value.trim()
  };
  await fetch('/api/connection', { method:'POST', headers:{'Content-Type':'application/json'}, body: JSON.stringify(payload) });
  document.getElementById('haToken').value = '';
  flashMsg('Connecting to Home Assistant...');
  setTimeout(refresh, 2000);
}

async function saveMesh() {
  const payload = {
    um_enabled: document.getElementById('umEnabled').value === 'true',
    um_node_name: document.getElementById('umNodeName').value.trim(),
    um_telemetry_sec: parseInt(document.getElementById('umInterval').value, 10) || 60,
    um_channel: parseInt(document.getElementById('umChannel').value, 10) || 1,
    um_mesh_ch: document.getElementById('umMeshCh').value.trim() || '1',
    um_salt: document.getElementById('umSalt').value,
    um_net_key: document.getElementById('umNetKey').value
  };
  await fetch('/api/mesh', { method:'POST', headers:{'Content-Type':'application/json'}, body: JSON.stringify(payload) });
  document.getElementById('umSalt').value = '';
  document.getElementById('umNetKey').value = '';
  flashMsg('UniversalMesh updated!');
  setTimeout(refresh, 800);
}

async function meshScan() {
  await fetch('/api/mesh/scan', { method:'POST' });
  flashMsg('Scanning local Wijks...');
  setTimeout(refresh, 1500);
}

async function meshSend() {
  const res = await fetch('/api/mesh/send', { method:'POST' });
  const d = await res.json();
  flashMsg(d.ok ? 'Sensor telemetry sent (ACK)!' : 'Sensor telemetry queued/sent');
  setTimeout(refresh, 800);
}

async function savePages() {
  await fetch('/api/pages', { method:'POST', headers:{'Content-Type':'application/json'}, body: JSON.stringify({ pages: state.config.pages, page_index: curPage }) });
  flashMsg('Updated 7" screen!');
}

async function autoFill() {
  const res = await fetch('/api/autofill', { method:'POST' });
  const data = await res.json();
  if (data.pages) {
    state.config.pages = data.pages;
    curPage = 0;
    renderPages();
    flashMsg('Auto-filled from HA!');
  }
}

async function testTap(slot) {
  await fetch('/api/tap', { method:'POST', headers:{'Content-Type':'application/json'}, body: JSON.stringify({ page: curPage, slot }) });
  flashMsg('Sent tap ' + (slot+1));
}

async function rebootDev() {
  if (!confirm('Reboot CrowPanel 7"?')) return;
  await fetch('/api/reboot', { method:'POST' });
  flashMsg('Rebooting...');
}

function flashMsg(txt) {
  const el = document.getElementById('msg');
  el.textContent = txt;
  setTimeout(() => { if (el.textContent === txt) el.textContent = ''; }, 3500);
}

refresh();
setInterval(() => { if (!state.connected) refresh(); }, 6000);
</script>
</body>
</html>)rawliteral";

void WebConfigServer::begin(AppConfig *cfg, HAClient *ha, UniversalMeshNode *mesh, const WebCallbacks &cb) {
    _cfg = cfg;
    _ha = ha;
    _mesh = mesh;
    _cb = cb;

    _server.on("/", HTTP_GET, [this]() { handleRoot(); });
    _server.on("/api/status", HTTP_GET, [this]() { handleStatus(); });
    _server.on("/api/wifi-scan", HTTP_GET, [this]() { handleWifiScan(); });
    _server.on("/api/wifi", HTTP_POST, [this]() { handleSaveWifi(); });
    _server.on("/api/device", HTTP_POST, [this]() { handleSaveDevice(); });
    _server.on("/api/connection", HTTP_POST, [this]() { handleSaveConnection(); });
    _server.on("/api/mesh", HTTP_POST, [this]() { handleSaveMesh(); });
    _server.on("/api/mesh/send", HTTP_POST, [this]() { handleMeshSend(); });
    _server.on("/api/mesh/scan", HTTP_POST, [this]() { handleMeshScan(); });
    _server.on("/api/pages", HTTP_POST, [this]() { handleSavePages(); });
    _server.on("/api/autofill", HTTP_POST, [this]() { handleAutoFill(); });
    _server.on("/api/tap", HTTP_POST, [this]() { handleTap(); });
    _server.on("/api/reboot", HTTP_POST, [this]() { handleReboot(); });
    _server.onNotFound([this]() { handleNotFound(); });

    _server.begin();
    Serial.println("[web] HTTP Configurator listening on port 80");
}

void WebConfigServer::setCaptivePortal(bool enabled, IPAddress apIp) {
    if (enabled && !_dnsRunning) {
        _dns.start(53, "*", apIp);
        _dnsRunning = true;
    } else if (!enabled && _dnsRunning) {
        _dns.stop();
        _dnsRunning = false;
    }
}

void WebConfigServer::loop() {
    if (_dnsRunning) {
        _dns.processNextRequest();
    }
    _server.handleClient();
}

void WebConfigServer::sendJson(const JsonDocument &doc, int code) {
    String body;
    serializeJson(doc, body);
    _server.send(code, "application/json", body);
}

void WebConfigServer::handleRoot() {
    _server.send_P(200, "text/html; charset=utf-8", WEB_HTML);
}

void WebConfigServer::handleNotFound() {
    if (_dnsRunning) {
        _server.sendHeader("Location", "http://192.168.4.1/", true);
        _server.send(302, "text/plain", "");
        return;
    }
    _server.send(404, "text/plain", "Not Found");
}

void WebConfigServer::handleStatus() {
    SpiRamAllocator alloc;
    JsonDocument doc(&alloc);

    bool wifiOk = (WiFi.status() == WL_CONNECTED);
    doc["wifi_connected"] = wifiOk;
    doc["wifi_status"] = _cb.getNetworkStatus ? _cb.getNetworkStatus() : (wifiOk ? WiFi.localIP().toString() : "AP Setup");
    doc["connected"] = _ha->isConnected();
    doc["status_msg"] = _ha->statusMessage();
    doc["has_token"] = !_cfg->haToken.isEmpty();
    doc["current_page"] = _cb.getCurrentPage ? _cb.getCurrentPage() : 0;

    JsonObject cObj = doc["config"].to<JsonObject>();
    cObj["wifi_ssid"] = _cfg->wifiSsid;
    cObj["ha_url"] = _cfg->haUrl;
    cObj["tz_posix"] = _cfg->tzPosix;
    cObj["brightness"] = _cfg->brightness;
    cObj["dim_timeout"] = _cfg->dimTimeoutSec;
    cObj["sleep_off"] = _cfg->sleepTurnOff;
    cObj["dnd_enabled"] = _cfg->dndEnabled;
    cObj["dnd_schedule"] = _cfg->dndSchedule;
    cObj["dnd_start_h"] = _cfg->dndStartHour;
    cObj["dnd_end_h"] = _cfg->dndEndHour;
    cObj["um_enabled"] = _cfg->umEnabled;
    cObj["um_node_name"] = _cfg->umNodeName;
    cObj["um_channel"] = _cfg->umChannel;
    cObj["um_telemetry_sec"] = _cfg->umTelemetrySec;
    cObj["um_mesh_ch"] = _cfg->umMeshChannel;

    if (_mesh) {
        MeshStatusSnapshot ms = _mesh->getStatus();
        JsonObject mObj = doc["mesh"].to<JsonObject>();
        mObj["enabled"] = ms.enabled;
        mObj["running"] = ms.running;
        mObj["registered"] = ms.registered;
        mObj["node_name"] = ms.nodeName;
        mObj["mesh_channel"] = ms.meshChannel;
        char hashBuf[10];
        snprintf(hashBuf, sizeof(hashBuf), "0x%04X", (unsigned)ms.channelHash);
        mObj["channel_hash"] = hashBuf;
        mObj["encrypted"] = ms.encrypted;
        mObj["has_salt"] = ms.hasSalt;
        mObj["has_net_key"] = ms.hasNetworkKey;
        mObj["local_mac"] = ms.localMac;
        mObj["home_wijk_mac"] = ms.homeWijkMac;
        mObj["home_wijk_name"] = ms.homeWijkName;
        mObj["channel"] = ms.channel;
        mObj["interval_sec"] = ms.intervalSec;
        mObj["cpu_temp"] = ms.cpuTempC;
        mObj["tx"] = ms.txPackets;
        mObj["rx"] = ms.rxPackets;
        mObj["fwd"] = ms.forwarded;
        mObj["emg112"] = ms.emergency112;
        mObj["sensor_tx"] = ms.sensorTxCount;
        mObj["last_rx"] = ms.lastRxMsg;
    }

    JsonArray pagesArr = cObj["pages"].to<JsonArray>();
    for (const auto &p : _cfg->pages) {
        JsonObject pObj = pagesArr.add<JsonObject>();
        pObj["title"] = p.title;
        JsonArray tArr = pObj["tiles"].to<JsonArray>();
        for (size_t i = 0; i < p.tiles.size() && i < 8; i++) {
            JsonObject tObj = tArr.add<JsonObject>();
            tObj["entity_id"] = p.tiles[i].entityId;
            tObj["label"]     = p.tiles[i].label;
            tObj["icon"]      = p.tiles[i].icon;
            tObj["color"]     = p.tiles[i].color;
            tObj["card_type"] = p.tiles[i].cardType.isEmpty() ? "auto" : p.tiles[i].cardType;
        }
    }

    JsonArray entArr = doc["entities"].to<JsonArray>();
    for (const auto &kv : _ha->states()) {
        const auto &st = kv.second;
        if (st.state == "unavailable" || st.state == "unknown") continue;
        JsonObject eObj = entArr.add<JsonObject>();
        eObj["entity_id"] = st.entityId;
        eObj["name"] = st.friendlyName.isEmpty() ? st.entityId : st.friendlyName;
        eObj["state"] = st.state;
    }

    sendJson(doc);
}

void WebConfigServer::handleWifiScan() {
    int n = WiFi.scanNetworks();
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    for (int i = 0; i < n && i < 20; i++) {
        JsonObject o = arr.add<JsonObject>();
        o["ssid"] = WiFi.SSID(i);
        o["rssi"] = WiFi.RSSI(i);
    }
    WiFi.scanDelete();
    sendJson(doc);
}

void WebConfigServer::handleSaveWifi() {
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain"))) {
        _server.send(400, "application/json", "{\"error\":\"invalid json\"}");
        return;
    }
    String ssid = doc["wifi_ssid"] | "";
    String pass = doc["wifi_pass"] | "";
    ssid.trim();
    if (!ssid.isEmpty()) {
        _cfg->wifiSsid = ssid;
        if (!pass.isEmpty()) {
            _cfg->wifiPass = pass;
        }
        ConfigStore::save(*_cfg);
        _server.send(200, "application/json", "{\"ok\":true}");
        if (_cb.onWifiSaved) _cb.onWifiSaved();
        return;
    }
    _server.send(400, "application/json", "{\"error\":\"empty ssid\"}");
}

void WebConfigServer::handleSaveDevice() {
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain"))) {
        _server.send(400, "application/json", "{\"error\":\"invalid json\"}");
        return;
    }
    if (doc["brightness"].is<int>()) {
        int b = doc["brightness"].as<int>();
        _cfg->brightness = (uint8_t)constrain(b, 5, 100);
    }
    if (doc["dim_timeout"].is<int>()) {
        int d = doc["dim_timeout"].as<int>();
        _cfg->dimTimeoutSec = (uint16_t)constrain(d, 0, 86400);
    }
    if (doc["sleep_off"].is<bool>()) {
        _cfg->sleepTurnOff = doc["sleep_off"].as<bool>();
    }
    if (doc["dnd_enabled"].is<bool>()) {
        _cfg->dndEnabled = doc["dnd_enabled"].as<bool>();
    }
    if (doc["dnd_schedule"].is<bool>()) {
        _cfg->dndSchedule = doc["dnd_schedule"].as<bool>();
    }
    if (doc["dnd_start_h"].is<int>()) {
        _cfg->dndStartHour = (uint8_t)constrain(doc["dnd_start_h"].as<int>(), 0, 23);
    }
    if (doc["dnd_end_h"].is<int>()) {
        _cfg->dndEndHour = (uint8_t)constrain(doc["dnd_end_h"].as<int>(), 0, 23);
    }
    String tz = doc["tz_posix"] | "";
    tz.trim();
    if (!tz.isEmpty()) {
        _cfg->tzPosix = tz;
    }
    ConfigStore::save(*_cfg);
    if (_cb.onDeviceSaved) _cb.onDeviceSaved();
    _server.send(200, "application/json", "{\"ok\":true}");
}

void WebConfigServer::handleSaveConnection() {
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain"))) {
        _server.send(400, "application/json", "{\"error\":\"invalid json\"}");
        return;
    }
    String url = doc["ha_url"] | "";
    String tok = doc["ha_token"] | "";
    url.trim();
    while (url.endsWith("/")) url.remove(url.length() - 1);
    tok.trim();

    if (!url.isEmpty()) _cfg->haUrl = url;
    if (!tok.isEmpty()) _cfg->haToken = tok;

    ConfigStore::save(*_cfg);
    if (_cb.onConnectionSaved) _cb.onConnectionSaved();
    _server.send(200, "application/json", "{\"ok\":true}");
}

void WebConfigServer::handleSaveMesh() {
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain"))) {
        _server.send(400, "application/json", "{\"error\":\"invalid json\"}");
        return;
    }
    if (doc["um_enabled"].is<bool>()) {
        _cfg->umEnabled = doc["um_enabled"].as<bool>();
    }
    String nm = doc["um_node_name"] | "";
    nm.trim();
    if (!nm.isEmpty()) {
        _cfg->umNodeName = nm.substring(0, 22);
    }
    if (doc["um_telemetry_sec"].is<int>()) {
        _cfg->umTelemetrySec = (uint16_t)constrain(doc["um_telemetry_sec"].as<int>(), 10, 3600);
    }
    if (doc["um_channel"].is<int>()) {
        _cfg->umChannel = (uint8_t)constrain(doc["um_channel"].as<int>(), 1, 13);
    }
    String mch = doc["um_mesh_ch"] | "";
    mch.trim();
    if (!mch.isEmpty()) {
        _cfg->umMeshChannel = mch.substring(0, 22);
    }
    String salt = doc["um_salt"] | "";
    if (salt == "-") {
        _cfg->umSalt = "";
    } else if (!salt.isEmpty()) {
        _cfg->umSalt = salt.substring(0, 31);
    }
    String nkey = doc["um_net_key"] | "";
    if (nkey == "-") {
        _cfg->umNetworkKey = "";
    } else if (!nkey.isEmpty()) {
        _cfg->umNetworkKey = nkey.substring(0, 32);
    }
    ConfigStore::save(*_cfg);
    if (_cb.onMeshSaved) _cb.onMeshSaved();
    _server.send(200, "application/json", "{\"ok\":true}");
}

void WebConfigServer::handleMeshSend() {
    bool ok = _cb.onMeshSendNow ? _cb.onMeshSendNow() : false;
    _server.send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
}

void WebConfigServer::handleMeshScan() {
    bool ok = _cb.onMeshScanWijks ? _cb.onMeshScanWijks() : false;
    _server.send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
}

void WebConfigServer::handleSavePages() {
    SpiRamAllocator alloc;
    JsonDocument doc(&alloc);
    if (deserializeJson(doc, _server.arg("plain"))) {
        _server.send(400, "application/json", "{\"error\":\"invalid json\"}");
        return;
    }
    JsonArray pagesArr = doc["pages"].as<JsonArray>();
    if (!pagesArr.isNull() && pagesArr.size() > 0) {
        _cfg->pages.clear();
        for (JsonObject pObj : pagesArr) {
            PageConfig pc;
            pc.title = pObj["title"] | "Page";
            JsonArray tArr = pObj["tiles"].as<JsonArray>();
            if (!tArr.isNull()) {
                for (JsonObject tObj : tArr) {
                    if (pc.tiles.size() >= 8) break;
                    TileConfig tc;
                    tc.entityId = tObj["entity_id"] | "";
                    tc.label    = tObj["label"]     | "";
                    tc.icon     = tObj["icon"]      | "";
                    tc.color    = tObj["color"]     | "";
                    tc.cardType = tObj["card_type"] | "auto";
                    pc.tiles.push_back(tc);
                }
            }
            _cfg->pages.push_back(pc);
        }
        ConfigStore::ensureValidPages(*_cfg);
        ConfigStore::save(*_cfg);
        int pageIdx = doc["page_index"] | 0;
        if (_cb.onPagesSaved) _cb.onPagesSaved(pageIdx);
    }
    _server.send(200, "application/json", "{\"ok\":true}");
}

void WebConfigServer::handleAutoFill() {
    if (_cb.onAutoFill) _cb.onAutoFill();

    SpiRamAllocator alloc;
    JsonDocument doc(&alloc);
    doc["ok"] = true;
    JsonArray pagesArr = doc["pages"].to<JsonArray>();
    for (const auto &p : _cfg->pages) {
        JsonObject pObj = pagesArr.add<JsonObject>();
        pObj["title"] = p.title;
        JsonArray tArr = pObj["tiles"].to<JsonArray>();
        for (size_t i = 0; i < p.tiles.size() && i < 8; i++) {
            JsonObject tObj = tArr.add<JsonObject>();
            tObj["entity_id"] = p.tiles[i].entityId;
            tObj["label"]     = p.tiles[i].label;
            tObj["icon"]      = p.tiles[i].icon;
            tObj["color"]     = p.tiles[i].color;
            tObj["card_type"] = p.tiles[i].cardType.isEmpty() ? "auto" : p.tiles[i].cardType;
        }
    }
    sendJson(doc);
}

void WebConfigServer::handleTap() {
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain"))) {
        _server.send(400, "application/json", "{\"error\":\"invalid json\"}");
        return;
    }
    int page = doc["page"] | 0;
    int slot = doc["slot"] | -1;
    if (_cb.onTestTap) _cb.onTestTap(page, slot);
    _server.send(200, "application/json", "{\"ok\":true}");
}

void WebConfigServer::handleReboot() {
    _server.send(200, "application/json", "{\"ok\":true}");
    delay(250);
    ESP.restart();
}
