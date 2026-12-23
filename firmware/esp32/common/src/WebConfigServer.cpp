// ============================================================================
// ESP32 HA Display — Verdant-Nocturne Web Console
// Copyright (c) 2026 Joerg 'PD8JO' Stephan
// Project: https://github.com/johestephan/esp32-ha-display (Apache-2.0)
// ============================================================================
#include "WebConfigServer.h"
#include <WiFi.h>

static const char WEB_HTML[] PROGMEM = R"rawliteral(<!doctype html>
<!--
  ESP32 HA Display — Verdant-Nocturne Web Console
  Copyright (c) 2026 Joerg 'PD8JO' Stephan
  GitHub: https://github.com/johestephan/esp32-ha-display
  License: Apache-2.0
-->
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32 HA Display &bull; Console</title>
<style>
  :root {
    --bg-primary: #050b09;
    --bg-secondary: #08120e;
    --bg-card: rgba(11, 24, 19, 0.86);
    --bg-terminal: #040807;
    --border-subtle: rgba(52, 211, 153, 0.16);
    --border-accent: rgba(16, 185, 129, 0.42);
    --border-focus: #34d399;
    --text-primary: #f0fdf6;
    --text-secondary: #9cb8ac;
    --text-muted: #658478;
    --accent-emerald: #10b981;
    --accent-emerald-bright: #34d399;
    --accent-blue: #3b82f6;
    --accent-blue-bright: #60a5fa;
    --accent-purple: #8b5cf6;
    --accent-purple-bright: #c084fc;
    --accent-warn: #f59e0b;
    --accent-err: #ef4444;
    --brand-ribbon: linear-gradient(90deg, #059669 0%, #34d399 30%, #3b82f6 68%, #8b5cf6 100%);
    --card-surface: linear-gradient(160deg, rgba(13, 29, 23, 0.90) 0%, rgba(9, 18, 22, 0.93) 65%, rgba(18, 13, 31, 0.90) 100%);
    --font-display: 'Space Grotesk', system-ui, -apple-system, sans-serif;
    --font-sans: 'IBM Plex Sans', system-ui, -apple-system, sans-serif;
    --font-mono: 'IBM Plex Mono', ui-monospace, Menlo, Consolas, monospace;
    --radius-sm: 4px;
    --radius-md: 4px 14px 4px 14px;
    --transition: all 0.22s cubic-bezier(0.16, 1, 0.3, 1);
    --hc-contrast: 100%;
    --hc-bright: 100%;
  }
  /* Progressive High-Contrast Accessibility Mode (driven by visual-aid slider) */
  html.hc-high {
    --bg-primary: #000000;
    --bg-secondary: #000000;
    --bg-card: #000000;
    --bg-terminal: #000000;
    --card-surface: #040807;
    --border-subtle: rgba(110, 231, 183, 0.58);
    --border-accent: #34d399;
    --border-focus: #fde047;
    --text-primary: #ffffff;
    --text-secondary: #e2f5ec;
    --text-muted: #b7d7c9;
  }
  html.hc-max {
    --bg-primary: #000000;
    --bg-card: #000000;
    --bg-terminal: #000000;
    --card-surface: #000000;
    --border-subtle: #34d399;
    --border-accent: #fde047;
    --border-focus: #fde047;
    --text-primary: #ffffff;
    --text-secondary: #ffffff;
    --text-muted: #e5e7eb;
  }

  *, *::before, *::after { box-sizing: border-box; margin: 0; padding: 0; }
  html { filter: contrast(var(--hc-contrast)) brightness(var(--hc-bright)); }
  body {
    background-color: var(--bg-primary);
    color: var(--text-primary);
    font-family: var(--font-sans);
    line-height: 1.6;
    min-height: 100vh;
    overflow-x: hidden;
    display: flex;
    flex-direction: column;
  }
  body::before {
    content: ""; position: fixed; inset: 0; z-index: -2; pointer-events: none;
    background-image: radial-gradient(rgba(52, 211, 153, 0.07) 1px, transparent 1px),
                      radial-gradient(rgba(139, 92, 246, 0.05) 1px, transparent 1px);
    background-size: 36px 36px; background-position: 0 0, 18px 18px;
  }
  body::after {
    content: ""; position: fixed; inset: 0; z-index: -1; pointer-events: none;
    background: radial-gradient(circle at 15% 12%, rgba(16, 185, 129, 0.11) 0%, transparent 45%),
                radial-gradient(circle at 86% 22%, rgba(59, 130, 246, 0.09) 0%, transparent 42%),
                radial-gradient(circle at 74% 88%, rgba(139, 92, 246, 0.09) 0%, transparent 48%);
  }
  html.hc-high body::before, html.hc-high body::after,
  html.hc-max body::before, html.hc-max body::after { opacity: 0.12; }

  h1, h2, h3, h4, .brand, .nav-link, .nav-group-sum, .btn { font-family: var(--font-display); }
  a { color: var(--accent-emerald-bright); text-decoration: none; }
  a:hover { color: #6ee7b7; text-decoration: underline; }

  /* Sticky Top Header with Tri-Tone Ribbon + Always-Visible High-Contrast Slider */
  .site-header {
    position: sticky; top: 0; width: 100%; z-index: 100;
    background: rgba(5, 11, 9, 0.92);
    backdrop-filter: blur(14px); -webkit-backdrop-filter: blur(14px);
    border-bottom: 1px solid var(--border-subtle);
  }
  .site-header::before { content: ""; display: block; width: 100%; height: 3px; background: var(--brand-ribbon); }
  .header-inner {
    max-width: 1340px; margin: 0 auto; padding: 0 1.25rem;
    min-height: 66px; display: flex; align-items: center; justify-content: space-between; gap: 1rem; flex-wrap: wrap;
  }
  .brand { display: flex; align-items: center; gap: 0.65rem; font-weight: 700; font-size: 1.12rem; letter-spacing: -0.02em; white-space: nowrap; }
  .brand-mark {
    width: 34px; height: 34px; border-radius: 3px 10px 3px 10px;
    background: linear-gradient(135deg, #059669 0%, #2563eb 58%, #7c3aed 100%);
    display: flex; align-items: center; justify-content: center;
    font-size: 0.8rem; font-weight: 700; color: #fff; border: 1px solid rgba(52,211,153,0.45);
  }
  .brand-accent { background: linear-gradient(135deg, #34d399 0%, #60a5fa 55%, #c084fc 100%); -webkit-background-clip: text; -webkit-text-fill-color: transparent; }
  html.hc-max .brand-accent { -webkit-text-fill-color: #fde047; }

  .header-controls { display: flex; align-items: center; gap: 0.85rem; flex-wrap: wrap; }
  .hc-box {
    display: inline-flex; align-items: center; gap: 0.55rem;
    padding: 0.32rem 0.75rem; background: var(--bg-terminal);
    border: 1px solid var(--border-accent); border-radius: 3px 10px 3px 10px;
    font-family: var(--font-mono); font-size: 0.76rem; color: var(--text-primary);
  }
  .hc-box input[type=range] { width: 96px; accent-color: var(--accent-emerald-bright); }
  .hc-val { min-width: 34px; text-align: right; color: var(--accent-emerald-bright); font-weight: 700; }

  /* Two-Column App Shell: Main Workspace (Left) + Collapsible Menu Sidebar (Right) */
  .app-shell {
    flex: 1;
    width: 100%; max-width: 1340px; margin: 0 auto;
    padding: 1.35rem 1.25rem 2.5rem;
    display: flex; align-items: flex-start; gap: 1.35rem;
  }
  .main-col { flex: 1; min-width: 0; }

  /* Right-Side Collapsible Navigation Menu */
  .right-nav {
    width: 268px; flex-shrink: 0;
    position: sticky; top: 84px;
    background: var(--card-surface);
    border: 1px solid var(--border-subtle);
    border-right: 3px solid var(--accent-emerald);
    border-radius: var(--radius-md);
    padding: 0.9rem;
    box-shadow: 0 12px 28px rgba(0, 0, 0, 0.42);
    transition: var(--transition);
  }
  .right-nav.collapsed { display: none; }
  .nav-title {
    font-family: var(--font-mono); font-size: 0.72rem; text-transform: uppercase;
    letter-spacing: 0.1em; color: var(--text-muted); margin-bottom: 0.65rem;
    display: flex; align-items: center; justify-content: space-between;
  }
  .nav-group { margin-bottom: 0.55rem; border-bottom: 1px solid var(--border-subtle); padding-bottom: 0.5rem; }
  .nav-group:last-child { margin-bottom: 0; border-bottom: none; padding-bottom: 0; }
  .nav-group-sum {
    list-style: none; cursor: pointer; user-select: none;
    display: flex; align-items: center; justify-content: space-between;
    padding: 0.42rem 0.55rem; font-size: 0.84rem; font-weight: 700;
    color: var(--accent-emerald-bright); border-radius: var(--radius-sm);
    transition: var(--transition);
  }
  .nav-group-sum::-webkit-details-marker { display: none; }
  .nav-group-sum:hover { background: rgba(16, 185, 129, 0.08); }
  .nav-group-sum .chev { font-family: var(--font-mono); font-size: 0.75rem; color: var(--text-muted); transition: transform 0.2s; }
  .nav-group[open] .nav-group-sum .chev { transform: rotate(90deg); color: var(--accent-emerald-bright); }

  .nav-items { display: flex; flex-direction: column; gap: 0.22rem; padding: 0.28rem 0 0.1rem 0.25rem; }
  .nav-link {
    width: 100%; text-align: left; background: transparent; border: 1px solid transparent;
    color: var(--text-secondary); font-size: 0.88rem; font-weight: 500;
    padding: 0.48rem 0.7rem; cursor: pointer; border-radius: 3px 8px 3px 8px;
    transition: var(--transition); display: flex; align-items: center; justify-content: space-between;
  }
  .nav-link:hover { color: var(--text-primary); background: rgba(16, 185, 129, 0.10); border-color: var(--border-subtle); }
  .nav-link.active {
    color: #fff; font-weight: 700;
    background: linear-gradient(90deg, rgba(16, 185, 129, 0.22), rgba(59, 130, 246, 0.16));
    border-color: var(--border-accent);
    border-right: 3px solid var(--accent-emerald-bright);
  }

  /* Status Strip */
  .status-strip {
    display: flex; align-items: center; justify-content: space-between; flex-wrap: wrap; gap: 0.75rem;
    margin-bottom: 1.25rem; padding: 0.72rem 1rem;
    background: rgba(8, 18, 14, 0.88); border: 1px solid var(--border-subtle);
    border-left: 3px solid var(--accent-emerald-bright); border-radius: var(--radius-md);
  }
  .badges { display: flex; gap: 0.45rem; flex-wrap: wrap; align-items: center; }
  .badge {
    display: inline-flex; align-items: center; gap: 0.38rem;
    padding: 0.22rem 0.65rem; border-radius: 2px 8px 2px 8px;
    font-family: var(--font-mono); font-size: 0.75rem; font-weight: 600;
    border: 1px solid var(--border-subtle); background: var(--bg-terminal); color: var(--text-secondary);
  }
  .badge.ok { border-color: rgba(52, 211, 153, 0.45); background: rgba(16, 185, 129, 0.14); color: #6ee7b7; }
  .badge.warn { border-color: rgba(245, 158, 11, 0.45); background: rgba(245, 158, 11, 0.14); color: #fcd34d; }
  .badge.err { border-color: rgba(239, 68, 68, 0.45); background: rgba(239, 68, 68, 0.16); color: #fca5a5; }
  .badge.purple { border-color: rgba(139, 92, 246, 0.45); background: rgba(139, 92, 246, 0.15); color: #d8b4fe; }
  .status-dot { width: 7px; height: 7px; border-radius: 50%; background: currentColor; box-shadow: 0 0 8px currentColor; }
  #toast { font-family: var(--font-mono); font-size: 0.8rem; color: var(--accent-emerald-bright); }

  /* Panels & Cards */
  .panel { display: none; animation: fadeIn 0.18s ease-out; }
  .panel.active { display: block; }
  @keyframes fadeIn { from { opacity: 0; transform: translateY(4px); } to { opacity: 1; transform: none; } }

  .sec-head { margin-bottom: 1.15rem; }
  .sec-tag {
    display: inline-block; font-family: var(--font-mono); font-size: 0.72rem;
    color: var(--accent-purple-bright); background: rgba(139, 92, 246, 0.12);
    border: 1px solid rgba(139, 92, 246, 0.3); padding: 0.16rem 0.55rem;
    border-radius: 2px 6px 2px 6px; text-transform: uppercase; letter-spacing: 0.08em; margin-bottom: 0.35rem;
  }
  .sec-title { font-size: 1.5rem; font-weight: 700; letter-spacing: -0.025em; color: var(--text-primary); }
  .sec-desc { color: var(--text-secondary); font-size: 0.91rem; }

  .card {
    background: var(--card-surface); border: 1px solid var(--border-subtle);
    border-left: 3px solid var(--accent-emerald); border-radius: var(--radius-md);
    padding: 1.25rem 1.4rem; margin-bottom: 1.15rem;
    box-shadow: 0 10px 26px rgba(0, 0, 0, 0.38), inset 0 1px 0 rgba(52, 211, 153, 0.08);
  }
  .card.blue { border-left-color: var(--accent-blue); }
  .card.purple { border-left-color: var(--accent-purple); }
  .card.warn { border-left-color: var(--accent-warn); }
  .card h3 { font-size: 1.06rem; font-weight: 700; color: var(--text-primary); margin-bottom: 0.85rem; display: flex; align-items: center; justify-content: space-between; gap: 0.5rem; flex-wrap: wrap; }

  .stats-grid { display: grid; grid-template-columns: repeat(4, 1fr); gap: 0.9rem; margin-bottom: 1.15rem; }
  .stat-box {
    background: var(--bg-terminal); border: 1px solid var(--border-subtle);
    border-top: 2px solid var(--accent-emerald); border-radius: var(--radius-md); padding: 0.95rem 1rem;
  }
  .stat-box:nth-child(2) { border-top-color: var(--accent-blue); }
  .stat-box:nth-child(3) { border-top-color: var(--accent-purple); }
  .stat-box:nth-child(4) { border-top-color: var(--accent-emerald-bright); }
  .stat-lbl { font-size: 0.72rem; text-transform: uppercase; letter-spacing: 0.06em; color: var(--text-muted); font-family: var(--font-mono); }
  .stat-val { font-size: 1.15rem; font-weight: 700; font-family: var(--font-mono); color: var(--text-primary); margin: 0.22rem 0 0.14rem; word-break: break-word; }
  .stat-sub { font-size: 0.77rem; color: var(--text-secondary); }

  .grid-2 { display: grid; grid-template-columns: repeat(2, 1fr); gap: 1.05rem; }
  .row { display: flex; gap: 0.8rem; flex-wrap: wrap; align-items: flex-end; }
  .field { flex: 1; min-width: 175px; }
  .field-sm { width: 140px; }
  .field-xs { width: 100px; }
  label { display: block; font-size: 0.8rem; font-weight: 600; color: #d1fae5; margin-bottom: 0.35rem; }
  input[type=text], input[type=password], input[type=number], input[type=file], input[type=time], select, textarea {
    width: 100%; background: var(--bg-terminal); color: var(--text-primary);
    border: 1px solid var(--border-subtle); border-radius: var(--radius-sm);
    padding: 0.56rem 0.72rem; font-family: inherit; font-size: 0.9rem; transition: var(--transition);
  }
  input:focus, select:focus, textarea:focus {
    outline: none; border-color: var(--border-focus); box-shadow: 0 0 0 3px rgba(52, 211, 153, 0.18);
  }
  input[type=range] { width: 100%; accent-color: var(--accent-emerald-bright); cursor: pointer; }
  .hint { font-size: 0.78rem; color: var(--text-muted); margin-top: 0.35rem; }

  .btn {
    display: inline-flex; align-items: center; justify-content: center; gap: 0.42rem;
    padding: 0.55rem 1.05rem; font-size: 0.85rem; font-weight: 600;
    border-radius: 3px 10px 3px 10px; cursor: pointer; transition: var(--transition);
    border: 1px solid transparent; text-decoration: none; white-space: nowrap;
  }
  .btn-primary {
    background: linear-gradient(135deg, #059669 0%, #047857 50%, #1d4ed8 100%);
    color: #fff; border-color: rgba(52, 211, 153, 0.5);
    box-shadow: 0 4px 14px rgba(16, 185, 129, 0.25);
  }
  .btn-primary:hover { background: linear-gradient(135deg, #10b981 0%, #2563eb 65%, #7c3aed 100%); transform: translateY(-1px); }
  .btn-outline { background: rgba(11, 24, 19, 0.8); color: var(--text-primary); border-color: var(--border-accent); }
  .btn-outline:hover { border-color: var(--accent-emerald-bright); color: var(--accent-emerald-bright); }
  .btn-danger { background: rgba(239, 68, 68, 0.16); color: #fca5a5; border-color: rgba(239, 68, 68, 0.5); }
  .btn-danger:hover { background: #dc2626; color: #fff; }
  .btn-sm { padding: 0.34rem 0.68rem; font-size: 0.78rem; }

  .tabs { display: flex; gap: 0.45rem; flex-wrap: wrap; margin-bottom: 0.9rem; }
  .tab {
    background: var(--bg-terminal); color: var(--text-secondary); border: 1px solid var(--border-subtle);
    padding: 0.4rem 0.85rem; border-radius: 3px 10px 3px 10px; cursor: pointer; font-size: 0.83rem; font-family: var(--font-display);
  }
  .tab.active { background: linear-gradient(135deg, #059669, #1d4ed8); color: #fff; border-color: var(--accent-emerald-bright); font-weight: 700; }
  .tile-grid { display: grid; grid-template-columns: repeat(4, 1fr); gap: 0.8rem; margin-top: 0.9rem; }
  .tile-ed {
    background: var(--bg-terminal); border: 1px solid var(--border-subtle); border-radius: var(--radius-md);
    padding: 0.8rem; display: flex; flex-direction: column; gap: 0.42rem;
  }
  .tile-ed h4 { font-size: 0.81rem; color: var(--accent-emerald-bright); display: flex; justify-content: space-between; align-items: center; }

  pre {
    background: var(--bg-terminal); border: 1px solid var(--border-subtle); border-left: 3px solid var(--accent-purple);
    border-radius: var(--radius-sm); padding: 0.85rem 1rem; overflow-x: auto;
    font-family: var(--font-mono); font-size: 0.78rem; color: #d1fae5; line-height: 1.55; margin-top: 0.6rem;
  }
  .prog-wrap { width: 100%; height: 14px; background: var(--bg-terminal); border: 1px solid var(--border-subtle); border-radius: 999px; overflow: hidden; margin-top: 0.65rem; display: none; }
  .prog-fill { height: 100%; width: 0%; background: var(--brand-ribbon); transition: width 0.2s; }

  .alert-banner {
    display: none; padding: 0.78rem 1rem; margin-bottom: 1.1rem;
    background: rgba(245, 158, 11, 0.14); border: 1px solid rgba(245, 158, 11, 0.45);
    border-left: 4px solid var(--accent-warn); border-radius: var(--radius-md);
    font-size: 0.85rem; color: #fde68a;
  }

  /* Footer with Copyright & GitHub Project Link */
  .site-footer {
    margin-top: auto;
    background: #030706; border-top: 1px solid var(--border-subtle);
    padding: 1.2rem 1.25rem; font-family: var(--font-mono); font-size: 0.78rem; color: var(--text-secondary);
  }
  .footer-inner {
    max-width: 1340px; margin: 0 auto;
    display: flex; align-items: center; justify-content: space-between; flex-wrap: wrap; gap: 0.75rem;
  }
  .footer-legal { display: flex; align-items: center; gap: 0.9rem; flex-wrap: wrap; }

  @media (max-width: 1120px) {
    .stats-grid { grid-template-columns: repeat(2, 1fr); }
    .tile-grid { grid-template-columns: repeat(2, 1fr); }
    .grid-2 { grid-template-columns: 1fr; }
  }
  @media (max-width: 860px) {
    .app-shell { flex-direction: column-reverse; }
    .right-nav { width: 100%; position: static; }
    .tile-grid, .stats-grid { grid-template-columns: 1fr; }
  }
</style>
</head>
<body>
  <header class="site-header">
    <div class="header-inner">
      <div class="brand">
        <div class="brand-mark">HA</div>
        <span>ESP32 <span class="brand-accent">HA Display</span></span>
      </div>
      <div class="header-controls">
        <div class="hc-box" title="High Contrast Visual Aid">
          <span>Contrast</span>
          <input id="hcSlider" type="range" min="0" max="100" value="0" aria-label="High Contrast Visual Aid" oninput="applyContrast(this.value)">
          <span id="hcVal" class="hc-val">0%</span>
        </div>
        <button id="menuToggleBtn" class="btn btn-outline btn-sm" onclick="toggleRightNav()">Menu &equiv;</button>
      </div>
    </div>
  </header>

  <div class="app-shell">
    <!-- Left / Main Workspace -->
    <main class="main-col">
      <div class="status-strip">
        <div class="badges">
          <span id="fwBadge" class="badge purple"><span class="status-dot"></span>v--</span>
          <span id="wifiBadge" class="badge warn"><span class="status-dot"></span>Wi-Fi...</span>
          <span id="haBadge" class="badge warn"><span class="status-dot"></span>HA...</span>
          <span id="meshBadge" class="badge warn"><span class="status-dot"></span>Mesh...</span>
          <span id="voiceBadge" class="badge ok"><span class="status-dot"></span>Voice...</span>
          <span id="alarmBadge" class="badge purple"><span class="status-dot"></span>Alarm...</span>
        </div>
        <span id="toast">Ready</span>
      </div>

      <div id="defaultPwBanner" class="alert-banner">
        <strong>Security Notice:</strong> Default <code>admin / admin</code> credentials are active.
        <button class="btn btn-outline btn-sm" style="margin-left:10px;" onclick="showSec('security')">Change Password</button>
      </div>

      <!-- 1. OVERVIEW -->
      <section id="sec-overview" class="panel active">
        <div class="sec-head">
          <span class="sec-tag">Telemetry &amp; Control</span>
          <h1 class="sec-title">Device Overview</h1>
          <p class="sec-desc">Live status for your standalone ESP32-S3 Home Assistant touchscreen, Bedroom Alarm Clock, Voice Assistant, and UniversalMesh node.</p>
        </div>
        <div class="stats-grid">
          <div class="stat-box">
            <div class="stat-lbl">Network</div>
            <div class="stat-val" id="ovWifi">--</div>
            <div class="stat-sub" id="ovWifiSub">--</div>
          </div>
          <div class="stat-box">
            <div class="stat-lbl">Home Assistant</div>
            <div class="stat-val" id="ovHa">--</div>
            <div class="stat-sub" id="ovHaSub">--</div>
          </div>
          <div class="stat-box">
            <div class="stat-lbl">UniversalMesh v2</div>
            <div class="stat-val" id="ovMesh">--</div>
            <div class="stat-sub" id="ovMeshSub">--</div>
          </div>
          <div class="stat-box">
            <div class="stat-lbl">Firmware &amp; Memory</div>
            <div class="stat-val" id="ovFw">--</div>
            <div class="stat-sub" id="ovMem">--</div>
          </div>
        </div>
        <div class="card blue">
          <h3>Quick Actions</h3>
          <div class="row">
            <button class="btn btn-primary" onclick="showSec('tiles')">Edit 4&times;2 Tiles</button>
            <button class="btn btn-outline" onclick="openAlarmClock()">Open Night Clock</button>
            <button class="btn btn-outline" onclick="forceResync()">Resync HA Entities</button>
            <button class="btn btn-outline" onclick="testVoice()">Trigger Voice Assist</button>
            <button class="btn btn-outline" onclick="downloadConfig(false)">Download Config</button>
            <button class="btn btn-danger" onclick="rebootDev()">Reboot Display</button>
          </div>
        </div>
      </section>

      <!-- 2. ALARM CLOCK (TRUE DARK BEDROOM MODE) -->
      <section id="sec-alarm" class="panel">
        <div class="sec-head">
          <span class="sec-tag">Bedroom True-Dark Mode</span>
          <h1 class="sec-title">Alarm Clock &amp; Night Display</h1>
          <p class="sec-desc">Pure-black (<code>#000000</code>) bedroom clock with ultra-dim 1%&ndash;25% backlight and melatonin-friendly Deep Red or Amber numerals. Set as your first screen for bedside panels like the Waveshare 3.5&Prime; or CrowPanel 7&Prime;.</p>
        </div>
        <div class="grid-2">
          <div class="card">
            <h3>Alarm Schedule</h3>
            <div class="row" style="margin-bottom:0.85rem;">
              <div class="field">
                <label>Show Alarm Clock as First Screen</label>
                <select id="alarmHome">
                  <option value="false">Disabled (Start on HA Dashboard)</option>
                  <option value="true">Enabled (Boot &amp; Return to True-Dark Clock)</option>
                </select>
              </div>
              <div class="field-sm">
                <label>Auto Night Clock Delay</label>
                <select id="alarmIdleSec">
                  <option value="0">Disabled</option>
                  <option value="30">30 seconds</option>
                  <option value="60">1 minute (Default)</option>
                  <option value="120">2 minutes</option>
                  <option value="300">5 minutes</option>
                  <option value="600">10 minutes</option>
                </select>
              </div>
              <div class="field-sm">
                <label>Alarm Armed</label>
                <select id="alarmEnabled">
                  <option value="false">Off</option>
                  <option value="true">On</option>
                </select>
              </div>
            </div>
            <div class="row" style="margin-bottom:0.85rem;">
              <div class="field-sm">
                <label>Wake Time</label>
                <input id="alarmTime" type="time" value="07:00">
              </div>
              <div class="field">
                <label>Repeat Schedule</label>
                <select id="alarmRepeat">
                  <option value="1">Daily (Every Day)</option>
                  <option value="2">Weekdays (Mon&ndash;Fri)</option>
                  <option value="0">Once</option>
                </select>
              </div>
              <div class="field-xs">
                <label>Snooze (m)</label>
                <input id="alarmSnooze" type="number" min="1" max="30" value="9">
              </div>
            </div>
            <div class="hint">Fires HA event <code>esp32_ha_display_alarm</code> (<code>ringing</code> / <code>snoozed</code> / <code>stopped</code>) so you can automate bedroom MotionBlinds or wake-up lights!</div>
          </div>

          <div class="card purple">
            <h3>True-Dark Night Appearance</h3>
            <div class="row" style="margin-bottom:0.85rem;">
              <div class="field">
                <label>Night Glow Brightness: <strong id="nightBriVal">3%</strong></label>
                <input id="alarmNightBri" type="range" min="1" max="25" value="3" oninput="document.getElementById('nightBriVal').textContent=this.value+'%'">
              </div>
            </div>
            <div class="row" style="margin-bottom:0.85rem;">
              <div class="field">
                <label>Night Clock Numeral Color</label>
                <select id="alarmColor">
                  <option value="0">Deep Red (Best for Sleep / Melatonin)</option>
                  <option value="1">Dim Warm Amber</option>
                  <option value="2">Dim Emerald (Verdant-Nocturne)</option>
                  <option value="3">Dim Stealth Gray</option>
                </select>
              </div>
              <div class="field">
                <label>Optional Bedroom Sensor Entity</label>
                <input id="alarmSensor" type="text" list="entityList" placeholder="e.g. sensor.bedroom_temperature">
              </div>
            </div>
            <div class="row">
              <button class="btn btn-primary" onclick="saveAlarm()">Save Alarm Settings</button>
              <button class="btn btn-outline" onclick="openAlarmClock()">Preview Night Clock</button>
              <button class="btn btn-outline" onclick="testAlarmRing()">Test Alarm Ring</button>
            </div>
          </div>
        </div>
      </section>

      <!-- 3. DISPLAY & VOICE -->
      <section id="sec-display" class="panel">
        <div class="sec-head">
          <span class="sec-tag">Hardware &amp; AI Voice</span>
          <h1 class="sec-title">Display, Sleep, DnD &amp; &ldquo;Okay Nabu&rdquo; Voice</h1>
          <p class="sec-desc">Tune daytime backlight brightness, screen sleep timeout, Do Not Disturb quiet hours, and on-device wake-word detection.</p>
        </div>
        <div class="grid-2">
          <div class="card">
            <h3>Display &amp; Power</h3>
            <div class="row" style="margin-bottom:0.85rem;">
              <div class="field">
                <label>Daytime Brightness: <strong id="briVal">85%</strong></label>
                <input id="brightness" type="range" min="1" max="100" value="85" oninput="document.getElementById('briVal').textContent=this.value+'%'">
              </div>
            </div>
            <div class="row" style="margin-bottom:0.85rem;">
              <div class="field-sm">
                <label>Sleep Timeout (s)</label>
                <input id="dimTimeout" type="number" min="0" max="86400" value="0">
              </div>
              <div class="field">
                <label>Sleep Action</label>
                <select id="sleepOff">
                  <option value="false">Dim Screen (or Night Clock)</option>
                  <option value="true">Backlight Off (0%)</option>
                </select>
              </div>
            </div>
            <div class="row">
              <div class="field">
                <label>Timezone (POSIX TZ)</label>
                <input id="tzPosix" type="text" placeholder="CET-1CEST,M3.5.0,M10.5.0/3">
              </div>
              <div class="field-sm">
                <label>UI Language / 语言</label>
                <select id="uiLang">
                  <option value="0">English</option>
                  <option value="1">&#31616;&#20307;&#20013;&#25991; (Simplified Chinese)</option>
                </select>
              </div>
            </div>
          </div>

          <div class="card purple">
            <h3>Do Not Disturb (112 Still Alerts)</h3>
            <div class="row" style="margin-bottom:0.85rem;">
              <div class="field">
                <label>Manual DnD</label>
                <select id="dndEnabled"><option value="false">Off</option><option value="true">On</option></select>
              </div>
              <div class="field">
                <label>Quiet Hours Schedule</label>
                <select id="dndSched"><option value="false">Off</option><option value="true">Automatic (NTP)</option></select>
              </div>
            </div>
            <div class="row">
              <div class="field-sm">
                <label>Quiet From (0-23h)</label>
                <input id="dndStart" type="number" min="0" max="23" value="22">
              </div>
              <div class="field-sm">
                <label>Quiet Until (0-23h)</label>
                <input id="dndEnd" type="number" min="0" max="23" value="7">
              </div>
            </div>
            <div class="hint">During DnD, non-emergency toasts are muted and brightness is capped. Channel 112 emergencies and Alarms always override DnD.</div>
          </div>
        </div>

        <div class="card blue" id="voiceCard">
          <h3>&ldquo;Okay Nabu&rdquo; On-Device Voice Assistant <span id="voiceDetail" class="badge ok">Ready</span></h3>
          <div class="row" style="margin-bottom:0.85rem;">
            <div class="field">
              <label>&ldquo;Okay Nabu&rdquo; Wake Word</label>
              <select id="voiceEnabled"><option value="true">Enabled (Hands-Free)</option><option value="false">Disabled (Push-to-Talk Only)</option></select>
            </div>
            <div class="field">
              <label>Speaker TTS &amp; Chimes</label>
              <select id="voiceTts"><option value="true">Enabled</option><option value="false">Muted</option></select>
            </div>
            <div class="field-sm">
              <label>Mic Pre-Gain (1-16x)</label>
              <input id="voiceGain" type="number" min="1" max="16" value="6">
            </div>
            <div>
              <button class="btn btn-outline" onclick="testVoice()">Speak Now</button>
              <button class="btn btn-primary" onclick="saveDevice()">Save Display &amp; Voice</button>
            </div>
          </div>
          <div class="hint" id="assistPipeHint">HA Assist pipeline: checking...</div>
        </div>
      </section>

      <!-- 4. WI-FI -->
      <section id="sec-wifi" class="panel">
        <div class="sec-head">
          <span class="sec-tag">Connectivity</span>
          <h1 class="sec-title">Wi-Fi Settings</h1>
          <p class="sec-desc">Connect to your local 2.4 GHz network. UniversalMesh automatically synchronizes its ESP-NOW RF channel to your router.</p>
        </div>
        <div class="card">
          <h3>Station Configuration</h3>
          <div class="row">
            <div class="field">
              <label>Wi-Fi SSID</label>
              <input id="wifiSsid" type="text" list="wifiList" placeholder="Your Wi-Fi network name">
            </div>
            <div class="field">
              <label>Wi-Fi Password</label>
              <input id="wifiPass" type="password" placeholder="Leave blank to keep existing password">
            </div>
            <div>
              <button class="btn btn-outline" onclick="scanWifi()">Scan Networks</button>
              <button class="btn btn-primary" onclick="saveWifi()">Save &amp; Connect</button>
            </div>
          </div>
          <div class="hint" id="wifiScanInfo">Click "Scan Networks" to populate the SSID dropdown with nearby 2.4 GHz access points.</div>
        </div>
      </section>

      <!-- 5. HOME ASSISTANT -->
      <section id="sec-ha" class="panel">
        <div class="sec-head">
          <span class="sec-tag">Smart Home Bridge</span>
          <h1 class="sec-title">Home Assistant Connection</h1>
          <p class="sec-desc">Targeted <code>subscribe_entities</code> WebSockets for watched tiles and fast 4 KB buffered smart-home entity sync into PSRAM.</p>
        </div>
        <div class="card blue">
          <h3>Server &amp; Access Token</h3>
          <div class="row" style="margin-bottom:0.85rem;">
            <div class="field">
              <label>Home Assistant URL</label>
              <input id="haUrl" type="text" placeholder="http://homeassistant.local:8123">
            </div>
            <div class="field">
              <label>Long-Lived Access Token</label>
              <input id="haToken" type="password" placeholder="Paste token (leave blank to keep existing)">
            </div>
          </div>
          <div class="row">
            <button class="btn btn-primary" onclick="saveConn()">Save &amp; Connect</button>
            <button class="btn btn-outline" onclick="forceResync()">Resync Entities Now</button>
            <button class="btn btn-outline" onclick="autoFill()">Auto-Fill 4&times;2 Pages</button>
          </div>
          <div class="hint" id="haAssistInfo" style="margin-top:0.85rem;">Assist Pipeline: --</div>
        </div>
      </section>

      <!-- 6. DASHBOARD TILES -->
      <section id="sec-tiles" class="panel">
        <div class="sec-head">
          <span class="sec-tag">Touchscreen Grid</span>
          <h1 class="sec-title">Dashboard Pages &amp; 4&times;2 Tiles</h1>
          <p class="sec-desc">Assign Home Assistant entities (lights, MotionBlinds covers, Airco climate units, switches, scenes, sensors) to each touchscreen page.</p>
        </div>
        <div class="card">
          <h3>Page Editor
            <div class="row" style="gap:0.45rem;">
              <button class="btn btn-outline btn-sm" onclick="addPage()">+ Add Page</button>
              <button class="btn btn-danger btn-sm" onclick="delPage()">Delete Page</button>
              <button class="btn btn-primary btn-sm" onclick="savePages()">Save &amp; Push to Display</button>
            </div>
          </h3>
          <div class="tabs" id="pageTabs"></div>
          <div class="row">
            <div class="field" style="max-width:340px;">
              <label>Page Title</label>
              <input id="pageTitle" type="text" oninput="pages[curPage].title=this.value; renderTabs();">
            </div>
            <div class="hint" id="entCountHint">0 entities synced</div>
          </div>
          <div class="tile-grid" id="tileGrid"></div>
        </div>
      </section>

      <!-- 7. UNIVERSALMESH -->
      <section id="sec-mesh" class="panel">
        <div class="sec-head">
          <span class="sec-tag">ESP-NOW Mesh Sensor</span>
          <h1 class="sec-title">UniversalMesh v2 Node</h1>
          <p class="sec-desc">Neighborhood Wijk sensor node with configurable <code>lowsecc</code> encryption and always-on Channel 112 emergency overrides.</p>
        </div>
        <div class="card purple">
          <h3>Mesh Configuration &amp; Encryption</h3>
          <div class="row" style="margin-bottom:0.85rem;">
            <div class="field-sm">
              <label>Sensor Node</label>
              <select id="umEnabled"><option value="true">Enabled</option><option value="false">Disabled</option></select>
            </div>
            <div class="field">
              <label>Node Name</label>
              <input id="umName" type="text" maxlength="22" placeholder="CrowPanel-7">
            </div>
            <div class="field-sm">
              <label>Mesh Channel</label>
              <input id="umMeshCh" type="text" maxlength="22" placeholder="1 (Public)">
            </div>
            <div class="field-xs">
              <label>RF Ch (1-13)</label>
              <input id="umCh" type="number" min="1" max="13" value="1">
            </div>
            <div class="field-xs">
              <label>Interval (s)</label>
              <input id="umInt" type="number" min="10" max="3600" value="60">
            </div>
          </div>
          <div class="row" style="margin-bottom:0.95rem;">
            <div class="field">
              <label>lowsecc Encryption Salt <span id="saltState" style="color:var(--accent-emerald-bright);"></span></label>
              <input id="umSalt" type="password" placeholder="Leave blank to keep (enter '-' to clear)">
            </div>
            <div class="field">
              <label>Network Key <span id="keyState" style="color:var(--accent-emerald-bright);"></span></label>
              <input id="umNetKey" type="password" placeholder="Leave blank to keep (enter '-' to clear)">
            </div>
          </div>
          <div class="row">
            <button class="btn btn-primary" onclick="saveMesh()">Save Mesh Settings</button>
            <button class="btn btn-outline" onclick="scanWijks()">Scan Local Wijks</button>
            <button class="btn btn-outline" onclick="sendMeshNow()">Send Sensor Packet</button>
          </div>
          <div class="hint" id="meshStats" style="margin-top:0.85rem;">Loading mesh stats...</div>
        </div>
      </section>

      <!-- 8. FIRMWARE & OTA -->
      <section id="sec-ota" class="panel">
        <div class="sec-head">
          <span class="sec-tag">Over-the-Air Updates</span>
          <h1 class="sec-title">Firmware &amp; Home Assistant OTA</h1>
          <p class="sec-desc">Dual 3 MB OTA partitions (<code>ota_0</code> / <code>ota_1</code>). Update directly from a Home Assistant button, pull from a URL, or upload a <code>.bin</code> file.</p>
        </div>
        <div class="grid-2">
          <div class="card">
            <h3>OTA Firmware Source <span id="otaPartBadge" class="badge purple">app0</span></h3>
            <div class="row" style="margin-bottom:0.85rem;">
              <div class="field">
                <label>Firmware .bin or Manifest .json URL</label>
                <input id="otaUrl" type="text">
              </div>
            </div>
            <div class="row" style="margin-bottom:0.9rem;">
              <div class="field">
                <label>Home Assistant Update Button Entity</label>
                <input id="otaTriggerEntity" type="text" placeholder="input_button.ha_display_ota">
              </div>
            </div>
            <div class="row">
              <button class="btn btn-outline" onclick="saveOtaSettings()">Save OTA Settings</button>
              <button class="btn btn-outline" onclick="checkOta()">Check for Update</button>
              <button class="btn btn-primary" onclick="triggerUrlOta()">Install Update Now</button>
            </div>
            <div class="hint" id="otaStatusTxt" style="margin-top:0.8rem;">Installed v--</div>
          </div>

          <div class="card blue">
            <h3>Direct Browser .bin Upload</h3>
            <p class="hint" style="margin-bottom:0.85rem;">Upload a compiled <code>firmware.bin</code> file directly over LAN with live progress on the display.</p>
            <div class="row" style="margin-bottom:0.85rem;">
              <div class="field">
                <label>Select Firmware Binary (.bin)</label>
                <input id="otaFile" type="file" accept=".bin">
              </div>
            </div>
            <button class="btn btn-primary" onclick="uploadOtaBin()">Upload &amp; Flash Firmware</button>
            <div class="prog-wrap" id="otaProgWrap"><div class="prog-fill" id="otaProgFill"></div></div>
            <div class="hint" id="otaUploadTxt"></div>
          </div>
        </div>

        <div class="card purple">
          <h3>Home Assistant Update Button Integration
            <button class="btn btn-outline btn-sm" onclick="copyHaOtaYaml()">Copy YAML</button>
          </h3>
          <pre id="haOtaYaml"></pre>
        </div>
      </section>

      <!-- 9. SECURITY & BACKUP -->
      <section id="sec-security" class="panel">
        <div class="sec-head">
          <span class="sec-tag">Access &amp; Portability</span>
          <h1 class="sec-title">Security &amp; Configuration Backup</h1>
          <p class="sec-desc">Change your admin credentials (default <code>admin / admin</code>) and download or restore your complete JSON configuration.</p>
        </div>
        <div class="grid-2">
          <div class="card warn">
            <h3>Admin Password Protection</h3>
            <div class="row" style="margin-bottom:0.75rem;">
              <div class="field">
                <label>Admin Username</label>
                <input id="secUser" type="text" value="admin">
              </div>
              <div class="field">
                <label>Current Password</label>
                <input id="secCurPass" type="password" placeholder="Default: admin">
              </div>
            </div>
            <div class="row" style="margin-bottom:0.9rem;">
              <div class="field">
                <label>New Password (min 4 chars)</label>
                <input id="secNewPass" type="password" placeholder="Enter new password">
              </div>
              <div class="field">
                <label>Confirm New Password</label>
                <input id="secNewPass2" type="password" placeholder="Repeat new password">
              </div>
            </div>
            <button class="btn btn-primary" onclick="changePassword()">Update Credentials</button>
          </div>

          <div class="card">
            <h3>Configuration Backup &amp; Restore</h3>
            <p class="hint" style="margin-bottom:0.85rem;">Export all pages, tiles, alarm clock, voice, OTA, and UniversalMesh settings as JSON.</p>
            <div class="row" style="margin-bottom:0.85rem; align-items:center;">
              <label style="display:flex;align-items:center;gap:0.5rem;margin:0;cursor:pointer;">
                <input id="incSecrets" type="checkbox" style="width:auto;">
                <span>Include sensitive secrets (Wi-Fi pass, HA token, Mesh keys)</span>
              </label>
            </div>
            <div class="row" style="margin-bottom:1.1rem;">
              <button class="btn btn-primary" onclick="downloadConfig(document.getElementById('incSecrets').checked)">Download Configuration (.json)</button>
            </div>
            <hr style="border:0;border-top:1px solid var(--border-subtle);margin:0.85rem 0;">
            <div class="row">
              <div class="field">
                <label>Restore From Backup (.json)</label>
                <input id="cfgFile" type="file" accept=".json,application/json">
              </div>
              <button class="btn btn-outline" onclick="restoreConfig()">Restore Config</button>
            </div>
          </div>
        </div>
      </section>
    </main>

    <!-- Right-Side Collapsible Navigation Sidebar (per StyleGuide/style.txt) -->
    <aside class="right-nav" id="rightNav" aria-label="Console Navigation">
      <div class="nav-title">
        <span>Navigation</span>
        <button class="btn btn-outline btn-sm" style="padding:0.15rem 0.45rem;font-size:0.7rem;" onclick="toggleAllGroups()">Collapse All</button>
      </div>

      <details class="nav-group" open>
        <summary class="nav-group-sum"><span>Device &amp; Bedroom</span><span class="chev">&#9656;</span></summary>
        <div class="nav-items">
          <button class="nav-link active" data-sec="overview" onclick="showSec('overview')">Overview</button>
          <button class="nav-link" data-sec="alarm" onclick="showSec('alarm')">Alarm Clock</button>
          <button class="nav-link" data-sec="display" onclick="showSec('display')">Display &amp; Voice</button>
        </div>
      </details>

      <details class="nav-group" open>
        <summary class="nav-group-sum"><span>Smart Home &amp; Mesh</span><span class="chev">&#9656;</span></summary>
        <div class="nav-items">
          <button class="nav-link" data-sec="wifi" onclick="showSec('wifi')">Wi-Fi</button>
          <button class="nav-link" data-sec="ha" onclick="showSec('ha')">Home Assistant</button>
          <button class="nav-link" data-sec="tiles" onclick="showSec('tiles')">Dashboard Tiles</button>
          <button class="nav-link" data-sec="mesh" onclick="showSec('mesh')">UniversalMesh</button>
        </div>
      </details>

      <details class="nav-group" open>
        <summary class="nav-group-sum"><span>System &amp; Security</span><span class="chev">&#9656;</span></summary>
        <div class="nav-items">
          <button class="nav-link" data-sec="ota" onclick="showSec('ota')">Firmware &amp; OTA</button>
          <button class="nav-link" data-sec="security" onclick="showSec('security')">Security &amp; Backup</button>
        </div>
      </details>
    </aside>
  </div>

  <footer class="site-footer">
    <div class="footer-inner">
      <div class="footer-legal">
        <span>&copy; 2026 Joerg &lsquo;PD8JO&rsquo; Stephan</span>
        <span>&bull;</span>
        <a href="https://github.com/johestephan/esp32-ha-display" target="_blank" rel="noopener">GitHub: johestephan/esp32-ha-display</a>
      </div>
      <span>ESP32 HA Display &bull; Apache-2.0 &bull; Verdant-Nocturne</span>
    </div>
  </footer>

  <datalist id="entityList"></datalist>
  <datalist id="wifiList"></datalist>

<script>
const ICONS = ["", "light", "cover", "climate", "switch", "scene", "media", "sensor", "lock", "fan", "temp", "power", "home"];
const CARD_TYPES = ["auto", "slider", "toggle", "cover", "climate", "sensor"];
const COLORS = [
  ["", "Auto"], ["FD20", "Amber"], ["05DF", "Cyan"], ["266B", "Emerald"],
  ["A25F", "Purple"], ["3B5F", "Blue"], ["F986", "Red"], ["F8B2", "Pink"]
];
let pages = [{ title: "Home", tiles: [] }];
let curPage = 0;

function toast(t, isErr) {
  const el = document.getElementById("toast");
  el.textContent = t;
  el.style.color = isErr ? "#f87171" : "#34d399";
}

function applyContrast(val) {
  const v = Math.max(0, Math.min(100, parseInt(val, 10) || 0));
  document.getElementById("hcVal").textContent = v + "%";
  document.getElementById("hcSlider").value = v;
  const root = document.documentElement;
  root.style.setProperty("--hc-contrast", (100 + Math.round(v * 0.45)) + "%");
  root.style.setProperty("--hc-bright", (100 + Math.round(v * 0.14)) + "%");
  root.classList.toggle("hc-high", v >= 35 && v < 75);
  root.classList.toggle("hc-max", v >= 75);
  try { localStorage.setItem("ha_display_hc", String(v)); } catch (e) {}
}

function toggleRightNav() {
  document.getElementById("rightNav").classList.toggle("collapsed");
}

function toggleAllGroups() {
  const gs = Array.from(document.querySelectorAll(".nav-group"));
  const anyOpen = gs.some(g => g.open);
  gs.forEach(g => { g.open = !anyOpen; });
}

function showSec(id) {
  document.querySelectorAll(".panel").forEach(p => p.classList.remove("active"));
  document.querySelectorAll(".nav-link").forEach(b => b.classList.toggle("active", b.dataset.sec === id));
  const target = document.getElementById("sec-" + id);
  if (target) target.classList.add("active");
}

async function api(path, opts) {
  const r = await fetch(path, opts);
  if (r.status === 401) { toast("Authentication required", true); throw new Error("401"); }
  return r.json();
}

async function loadStatus() {
  try {
    const d = await api("/api/status");
    const c = d.config || {};

    document.getElementById("fwBadge").innerHTML = '<span class="status-dot"></span>v' + (d.fw_version || "1.3.0");
    document.getElementById("defaultPwBanner").style.display = d.default_password ? "block" : "none";

    const wb = document.getElementById("wifiBadge");
    wb.innerHTML = '<span class="status-dot"></span>' + (d.wifi_connected ? ("Wi-Fi: " + d.wifi_status) : ("AP: " + d.wifi_status));
    wb.className = "badge " + (d.wifi_connected ? "ok" : "warn");

    const hb = document.getElementById("haBadge");
    hb.innerHTML = '<span class="status-dot"></span>' + (d.connected ? ("HA (" + (d.entities ? d.entities.length : 0) + ")") : ("HA: " + d.status_msg));
    hb.className = "badge " + (d.connected ? "ok" : "warn");

    const mb = document.getElementById("meshBadge");
    const m = d.mesh || {};
    mb.innerHTML = '<span class="status-dot"></span>' + (m.enabled ? ("Mesh: Ch " + (m.mesh_channel || "1")) : "Mesh: OFF");
    mb.className = "badge " + (m.enabled ? (m.registered ? "ok" : "purple") : "warn");

    const hasAudio = (d.has_audio !== false);
    const vb = document.getElementById("voiceBadge");
    vb.style.display = hasAudio ? "" : "none";
    const vc = document.getElementById("voiceCard");
    if (vc) vc.style.display = hasAudio ? "" : "none";
    vb.innerHTML = '<span class="status-dot"></span>' + (c.voice_enabled ? "Nabu: ON" : "Voice: PTT");
    vb.className = "badge " + (c.voice_enabled ? "ok" : "warn");

    const ab = document.getElementById("alarmBadge");
    const hh = String(c.alarm_hour ?? 7).padStart(2, "0");
    const mm = String(c.alarm_min ?? 0).padStart(2, "0");
    ab.innerHTML = '<span class="status-dot"></span>' + (c.alarm_enabled ? ("Alarm " + hh + ":" + mm) : (c.alarm_home ? "Night Clock" : "Alarm: OFF"));
    ab.className = "badge " + (c.alarm_enabled ? "ok" : (c.alarm_home ? "purple" : "warn"));

    // Overview
    document.getElementById("ovWifi").textContent = d.wifi_connected ? (c.wifi_ssid || "Connected") : "Setup AP";
    document.getElementById("ovWifiSub").textContent = d.wifi_status || "";
    document.getElementById("ovHa").textContent = d.connected ? "Connected" : (d.status_msg || "Offline");
    document.getElementById("ovHaSub").textContent = (d.entities ? d.entities.length : 0) + " entities synced";
    document.getElementById("ovMesh").textContent = m.enabled ? (m.registered ? ("Wijk: " + (m.home_wijk_name || m.home_wijk_mac)) : "Scanning...") : "Disabled";
    document.getElementById("ovMeshSub").textContent = m.enabled ? ("TX " + m.tx + " / RX " + m.rx + " | " + (m.cpu_temp || 0).toFixed(1) + " C") : "Disabled";
    document.getElementById("ovFw").textContent = "v" + (d.fw_version || "1.3.0") + " (" + (d.ota ? d.ota.partition : "app0") + ")";
    document.getElementById("ovMem").textContent = "DRAM " + Math.round((d.free_heap || 0) / 1024) + " KB | PSRAM " + ((d.free_psram || 0) / 1048576).toFixed(2) + " MB";

    // Alarm Clock inputs
    document.getElementById("alarmHome").value = String(Boolean(c.alarm_home));
    document.getElementById("alarmIdleSec").value = String(c.alarm_idle_sec !== undefined ? c.alarm_idle_sec : 60);
    document.getElementById("alarmEnabled").value = String(Boolean(c.alarm_enabled));
    document.getElementById("alarmTime").value = hh + ":" + mm;
    document.getElementById("alarmRepeat").value = String(c.alarm_repeat ?? 1);
    document.getElementById("alarmSnooze").value = c.alarm_snooze || 9;
    document.getElementById("alarmNightBri").value = c.alarm_night_bri || 3;
    document.getElementById("nightBriVal").textContent = (c.alarm_night_bri || 3) + "%";
    document.getElementById("alarmColor").value = String(c.alarm_color ?? 0);
    document.getElementById("alarmSensor").value = c.alarm_sensor || "";

    // Display, Wi-Fi, HA, Mesh, OTA, Security
    document.getElementById("wifiSsid").value = c.wifi_ssid || "";
    document.getElementById("haUrl").value = c.ha_url || "";
    document.getElementById("haToken").placeholder = d.has_token ? "Token saved (leave blank to keep)" : "Paste Long-Lived Access Token";
    document.getElementById("tzPosix").value = c.tz_posix || "CET-1CEST,M3.5.0,M10.5.0/3";
    document.getElementById("uiLang").value = String(c.ui_lang || 0);
    document.getElementById("brightness").value = c.brightness || 85;
    document.getElementById("briVal").textContent = (c.brightness || 85) + "%";
    document.getElementById("dimTimeout").value = c.dim_timeout || 0;
    document.getElementById("sleepOff").value = String(Boolean(c.sleep_off));
    document.getElementById("dndEnabled").value = String(Boolean(c.dnd_enabled));
    document.getElementById("dndSched").value = String(Boolean(c.dnd_schedule));
    document.getElementById("dndStart").value = (c.dnd_start_h !== undefined) ? c.dnd_start_h : 22;
    document.getElementById("dndEnd").value = (c.dnd_end_h !== undefined) ? c.dnd_end_h : 7;

    document.getElementById("voiceEnabled").value = String(c.voice_enabled !== false);
    document.getElementById("voiceTts").value = String(c.voice_tts !== false);
    document.getElementById("voiceGain").value = c.voice_gain || 6;
    document.getElementById("voiceDetail").textContent = d.voice_summary || "Ready";
    document.getElementById("assistPipeHint").textContent = "Home Assistant Assist: " + (d.assist_summary || "--");
    document.getElementById("haAssistInfo").textContent = "Assist Pipeline: " + (d.assist_summary || "--");

    document.getElementById("umEnabled").value = String(c.um_enabled !== false);
    document.getElementById("umName").value = c.um_node_name || "CrowPanel-7";
    document.getElementById("umMeshCh").value = c.um_mesh_ch || "1";
    document.getElementById("umCh").value = c.um_channel || 1;
    document.getElementById("umInt").value = c.um_telemetry_sec || 60;
    document.getElementById("saltState").textContent = m.has_salt ? "(set)" : "(default)";
    document.getElementById("keyState").textContent = m.has_net_key ? "(set)" : "(open)";
    document.getElementById("meshStats").textContent =
      "UM v" + (m.um_version || "2.0.0-beta.5") +
      " | MAC: " + (m.local_mac || "--") + " | Ch: " + (m.mesh_channel || "1") + " (" + (m.channel_hash || "0x0001") + ")" +
      " | Enc: " + (m.encrypted ? "lowsecc" : "public") + " | RF: " + (m.channel || 1) +
      " | Wijk: " + (m.registered ? (m.home_wijk_name || m.home_wijk_mac) : "Scanning...") +
      " | TX: " + (m.tx || 0) + " RX: " + (m.rx || 0) + " 112: " + (m.emg112 || 0);

    document.getElementById("otaUrl").value = c.ota_url || "";
    const trig = c.ota_trigger_entity || "input_button.ha_display_ota";
    document.getElementById("otaTriggerEntity").value = trig;
    const ota = d.ota || {};
    document.getElementById("otaPartBadge").textContent = ota.partition || "app0";
    document.getElementById("otaStatusTxt").textContent =
      "Installed v" + (ota.installed || d.fw_version) + " | Latest: v" + (ota.latest || d.fw_version) + " — " + (ota.message || "Ready");
    const btnSlug = trig.includes(".") ? trig.split(".")[1] : trig;
    document.getElementById("haOtaYaml").textContent =
      "input_button:\n  " + btnSlug + ":\n    name: Update HA Display Firmware\n    icon: mdi:cellphone-arrow-down\n\n" +
      "# Optional REST trigger alternative:\nrest_command:\n  ha_display_ota:\n    url: http://ha-display.local/api/ota/trigger\n    method: POST\n    username: " + (c.web_user || "admin") + "\n    password: YOUR_WEB_PASSWORD";

    document.getElementById("secUser").value = c.web_user || "admin";

    const dl = document.getElementById("entityList");
    dl.innerHTML = "";
    (d.entities || []).forEach(e => {
      const opt = document.createElement("option");
      opt.value = e.entity_id;
      opt.label = (e.name || e.entity_id) + " [" + e.state + "]";
      dl.appendChild(opt);
    });
    document.getElementById("entCountHint").textContent = (d.entities ? d.entities.length : 0) + " smart-home entities available";

    if (c.pages && c.pages.length) {
      pages = c.pages.map(p => ({ title: p.title || "Home", tiles: p.tiles || [] }));
    }
    curPage = Math.min(d.current_page || 0, Math.max(0, pages.length - 1));
    renderTabs();
    renderGrid();
  } catch (e) { console.error(e); }
}

function renderTabs() {
  const el = document.getElementById("pageTabs");
  el.innerHTML = "";
  pages.forEach((p, idx) => {
    const b = document.createElement("button");
    b.className = "tab" + (idx === curPage ? " active" : "");
    b.textContent = (idx + 1) + ". " + (p.title || "Page");
    b.onclick = () => { curPage = idx; renderTabs(); renderGrid(); };
    el.appendChild(b);
  });
}

function renderGrid() {
  const p = pages[curPage];
  document.getElementById("pageTitle").value = p.title || "";
  while (p.tiles.length < 8) p.tiles.push({ entity_id:"", label:"", icon:"", color:"", card_type:"auto" });
  const g = document.getElementById("tileGrid");
  g.innerHTML = "";
  for (let i = 0; i < 8; i++) {
    const t = p.tiles[i];
    const card = document.createElement("div");
    card.className = "tile-ed";
    card.innerHTML = `
      <h4><span>Slot ${i + 1}</span>
        <button class="btn btn-outline btn-sm" onclick="testTap(${i})">Test</button>
      </h4>
      <input type="text" list="entityList" placeholder="entity_id (e.g. cover.blinds)" value="${t.entity_id || ""}" oninput="pages[curPage].tiles[${i}].entity_id=this.value">
      <input type="text" placeholder="Custom label (optional)" value="${t.label || ""}" oninput="pages[curPage].tiles[${i}].label=this.value">
      <div class="row" style="gap:6px;">
        <select style="flex:1;" onchange="pages[curPage].tiles[${i}].card_type=this.value">
          ${CARD_TYPES.map(ct => `<option value="${ct}" ${(t.card_type||"auto")===ct?"selected":""}>${ct}</option>`).join("")}
        </select>
        <select style="flex:1;" onchange="pages[curPage].tiles[${i}].icon=this.value">
          ${ICONS.map(ic => `<option value="${ic}" ${(t.icon||"")===ic?"selected":""}>${ic||"icon:auto"}</option>`).join("")}
        </select>
      </div>
      <select onchange="pages[curPage].tiles[${i}].color=this.value">
        ${COLORS.map(([v, n]) => `<option value="${v}" ${(t.color||"")===v?"selected":""}>Color: ${n}</option>`).join("")}
      </select>`;
    g.appendChild(card);
  }
}

function addPage() { pages.push({ title: "Page " + (pages.length + 1), tiles: [] }); curPage = pages.length - 1; renderTabs(); renderGrid(); }
function delPage() { if (pages.length <= 1) return toast("Keep at least 1 page", true); pages.splice(curPage, 1); curPage = Math.max(0, curPage - 1); renderTabs(); renderGrid(); }

async function saveAlarm() {
  const parts = (document.getElementById("alarmTime").value || "07:00").split(":");
  await api("/api/alarm", { method:"POST", headers:{"Content-Type":"application/json"},
    body: JSON.stringify({
      alarm_home: document.getElementById("alarmHome").value === "true",
      alarm_enabled: document.getElementById("alarmEnabled").value === "true",
      alarm_hour: parseInt(parts[0], 10) || 7,
      alarm_min: parseInt(parts[1], 10) || 0,
      alarm_repeat: parseInt(document.getElementById("alarmRepeat").value, 10) || 0,
      alarm_snooze: parseInt(document.getElementById("alarmSnooze").value, 10) || 9,
      alarm_night_bri: parseInt(document.getElementById("alarmNightBri").value, 10) || 3,
      alarm_color: parseInt(document.getElementById("alarmColor").value, 10) || 0,
      alarm_idle_sec: parseInt(document.getElementById("alarmIdleSec").value, 10) || 0,
      alarm_sensor: document.getElementById("alarmSensor").value.trim()
    }) });
  toast("Alarm Clock settings saved!");
  setTimeout(loadStatus, 500);
}
async function openAlarmClock() { await api("/api/alarm/open", { method:"POST" }); toast("Switched display to True-Dark Night Clock"); }
async function testAlarmRing() { await api("/api/alarm/test", { method:"POST" }); toast("Testing alarm ring on display!"); }

async function scanWifi() {
  toast("Scanning Wi-Fi...");
  const nets = await api("/api/wifi/scan");
  const dl = document.getElementById("wifiList"); dl.innerHTML = "";
  nets.forEach(n => { const o = document.createElement("option"); o.value = n.ssid; o.label = n.ssid + " (" + n.rssi + " dBm)"; dl.appendChild(o); });
  document.getElementById("wifiScanInfo").textContent = "Found " + nets.length + " networks.";
  toast("Found " + nets.length + " Wi-Fi networks");
}

async function saveWifi() {
  await api("/api/wifi", { method:"POST", headers:{"Content-Type":"application/json"},
    body: JSON.stringify({ wifi_ssid: document.getElementById("wifiSsid").value.trim(), wifi_pass: document.getElementById("wifiPass").value }) });
  toast("Wi-Fi saved — connecting..."); setTimeout(loadStatus, 4500);
}

async function saveDevice() {
  await api("/api/device", { method:"POST", headers:{"Content-Type":"application/json"},
    body: JSON.stringify({
      brightness: parseInt(document.getElementById("brightness").value, 10),
      dim_timeout: parseInt(document.getElementById("dimTimeout").value, 10) || 0,
      sleep_off: document.getElementById("sleepOff").value === "true",
      dnd_enabled: document.getElementById("dndEnabled").value === "true",
      dnd_schedule: document.getElementById("dndSched").value === "true",
      dnd_start_h: parseInt(document.getElementById("dndStart").value, 10) || 22,
      dnd_end_h: parseInt(document.getElementById("dndEnd").value, 10) || 7,
      tz_posix: document.getElementById("tzPosix").value.trim(),
      ui_lang: parseInt(document.getElementById("uiLang").value, 10) || 0,
      voice_enabled: document.getElementById("voiceEnabled").value === "true",
      voice_tts: document.getElementById("voiceTts").value === "true",
      voice_gain: parseInt(document.getElementById("voiceGain").value, 10) || 6
    }) });
  toast("Display & Voice settings applied!"); setTimeout(loadStatus, 600);
}

async function saveConn() {
  await api("/api/connection", { method:"POST", headers:{"Content-Type":"application/json"},
    body: JSON.stringify({ ha_url: document.getElementById("haUrl").value.trim(), ha_token: document.getElementById("haToken").value.trim() }) });
  toast("Home Assistant saved — reconnecting..."); setTimeout(loadStatus, 3000);
}

async function forceResync() { await api("/api/ha/resync", { method:"POST" }); toast("Resyncing Home Assistant entities..."); setTimeout(loadStatus, 3000); }

async function saveMesh() {
  await api("/api/mesh", { method:"POST", headers:{"Content-Type":"application/json"},
    body: JSON.stringify({
      um_enabled: document.getElementById("umEnabled").value === "true",
      um_node_name: document.getElementById("umName").value.trim(),
      um_mesh_ch: document.getElementById("umMeshCh").value.trim() || "1",
      um_salt: document.getElementById("umSalt").value,
      um_net_key: document.getElementById("umNetKey").value,
      um_channel: parseInt(document.getElementById("umCh").value, 10) || 1,
      um_telemetry_sec: parseInt(document.getElementById("umInt").value, 10) || 60
    }) });
  document.getElementById("umSalt").value = ""; document.getElementById("umNetKey").value = "";
  toast("UniversalMesh settings saved!"); setTimeout(loadStatus, 1000);
}

async function scanWijks() { await api("/api/mesh/scan", { method:"POST" }); toast("Scanning local Wijks..."); setTimeout(loadStatus, 2000); }
async function sendMeshNow() { const d = await api("/api/mesh/send", { method:"POST" }); toast(d.ok ? "Sensor packet ACK!" : "Sensor packet sent"); setTimeout(loadStatus, 800); }
async function savePages() { await api("/api/pages", { method:"POST", headers:{"Content-Type":"application/json"}, body: JSON.stringify({ current_page: curPage, pages }) }); toast("Pages saved & pushed to touchscreen!"); }
async function autoFill() { const d = await api("/api/autofill", { method:"POST" }); if (d.pages) { pages = d.pages; curPage = 0; renderTabs(); renderGrid(); } toast("Auto-filled 4x2 pages!"); }
async function testTap(slot) { await api("/api/tap", { method:"POST", headers:{"Content-Type":"application/json"}, body: JSON.stringify({ page: curPage, slot }) }); toast("Triggered tile " + (slot + 1)); }
async function testVoice() { await api("/api/voice/test", { method:"POST" }); toast("Voice Assistant listening — speak near display!"); }

async function saveOtaSettings() {
  await api("/api/ota/settings", { method:"POST", headers:{"Content-Type":"application/json"},
    body: JSON.stringify({ ota_url: document.getElementById("otaUrl").value.trim(), ota_trigger_entity: document.getElementById("otaTriggerEntity").value.trim() }) });
  toast("OTA settings saved!"); setTimeout(loadStatus, 500);
}

async function checkOta() {
  toast("Checking for firmware update...");
  const d = await api("/api/ota/check", { method:"POST" });
  document.getElementById("otaStatusTxt").textContent = d.message || "Check complete";
  toast(d.message || "Checked"); setTimeout(loadStatus, 500);
}

async function triggerUrlOta() {
  const url = document.getElementById("otaUrl").value.trim();
  if (!url) return toast("Enter a firmware .bin or manifest .json URL first", true);
  if (!confirm("Download and flash firmware from:\n" + url + "\n\nThe display will reboot automatically.")) return;
  await api("/api/ota/trigger", { method:"POST", headers:{"Content-Type":"application/json"}, body: JSON.stringify({ url }) });
  toast("OTA update started — watch progress on the display!");
}

function uploadOtaBin() {
  const file = document.getElementById("otaFile").files[0];
  if (!file) return toast("Pick a firmware .bin file first", true);
  if (!confirm("Flash " + file.name + " (" + Math.round(file.size / 1024) + " KB) to the display?")) return;
  const wrap = document.getElementById("otaProgWrap");
  const fill = document.getElementById("otaProgFill");
  const txt  = document.getElementById("otaUploadTxt");
  wrap.style.display = "block"; fill.style.width = "0%"; txt.textContent = "Uploading...";
  const fd = new FormData(); fd.append("firmware", file, file.name);
  const xhr = new XMLHttpRequest();
  xhr.open("POST", "/api/ota/upload", true);
  xhr.upload.onprogress = e => { if (e.lengthComputable) { const p = Math.round((e.loaded / e.total) * 100); fill.style.width = p + "%"; txt.textContent = "Flashing... " + p + "%"; } };
  xhr.onload = () => {
    if (xhr.status === 200) { fill.style.width = "100%"; txt.textContent = "Firmware verified! Rebooting..."; toast("OTA complete — rebooting..."); setTimeout(() => location.reload(), 6500); }
    else { txt.textContent = "Upload failed: " + xhr.responseText; toast("OTA upload failed", true); }
  };
  xhr.onerror = () => { txt.textContent = "Network error during upload"; toast("Upload error", true); };
  xhr.send(fd);
}

function copyHaOtaYaml() { navigator.clipboard.writeText(document.getElementById("haOtaYaml").textContent); toast("Home Assistant YAML copied!"); }

async function changePassword() {
  const u = document.getElementById("secUser").value.trim() || "admin";
  const cur = document.getElementById("secCurPass").value;
  const p1 = document.getElementById("secNewPass").value;
  const p2 = document.getElementById("secNewPass2").value;
  if (p1.length < 4) return toast("New password must be at least 4 characters", true);
  if (p1 !== p2) return toast("New passwords do not match", true);
  const res = await api("/api/security/password", { method:"POST", headers:{"Content-Type":"application/json"},
    body: JSON.stringify({ username: u, current_password: cur, new_password: p1 }) });
  if (!res.ok) return toast(res.error || "Password update failed", true);
  toast("Credentials updated! Re-authenticate in your browser."); setTimeout(() => location.reload(), 1200);
}

function downloadConfig(includeSecrets) { window.location.href = "/api/config/download?secrets=" + (includeSecrets ? "1" : "0"); toast("Downloading configuration JSON..."); }

async function restoreConfig() {
  const file = document.getElementById("cfgFile").files[0];
  if (!file) return toast("Choose a .json backup file first", true);
  const res = await api("/api/config/restore", { method:"POST", headers:{"Content-Type":"application/json"}, body: await file.text() });
  if (!res.ok) return toast(res.error || "Restore failed", true);
  toast("Configuration restored!"); setTimeout(loadStatus, 1500);
}

async function rebootDev() { if (!confirm("Reboot the display?")) return; await fetch("/api/reboot", { method:"POST" }); toast("Rebooting..."); }

try { applyContrast(localStorage.getItem("ha_display_hc") || 0); } catch (e) {}
loadStatus();
</script>
</body>
</html>
)rawliteral";

void WebConfigServer::begin(AppConfig *cfg, HAClient *ha, UniversalMeshNode *mesh, OtaManager *ota, const WebCallbacks &cb) {
    _cfg = cfg;
    _ha = ha;
    _mesh = mesh;
    _ota = ota;
    _cb = cb;

    _server.on("/", HTTP_GET, [this]() { handleRoot(); });
    _server.on("/api/status", HTTP_GET, [this]() { handleStatus(); });
    _server.on("/api/wifi/scan", HTTP_GET, [this]() { handleWifiScan(); });
    _server.on("/api/wifi", HTTP_POST, [this]() { handleSaveWifi(); });
    _server.on("/api/device", HTTP_POST, [this]() { handleSaveDevice(); });
    _server.on("/api/alarm", HTTP_POST, [this]() { handleSaveAlarm(); });
    _server.on("/api/alarm/open", HTTP_POST, [this]() { handleAlarmOpen(); });
    _server.on("/api/alarm/test", HTTP_POST, [this]() { handleAlarmTest(); });
    _server.on("/api/connection", HTTP_POST, [this]() { handleSaveConnection(); });
    _server.on("/api/ha/resync", HTTP_POST, [this]() { handleForceResync(); });
    _server.on("/api/mesh", HTTP_POST, [this]() { handleSaveMesh(); });
    _server.on("/api/mesh/send", HTTP_POST, [this]() { handleMeshSend(); });
    _server.on("/api/mesh/scan", HTTP_POST, [this]() { handleMeshScan(); });
    _server.on("/api/pages", HTTP_POST, [this]() { handleSavePages(); });
    _server.on("/api/autofill", HTTP_POST, [this]() { handleAutoFill(); });
    _server.on("/api/tap", HTTP_POST, [this]() { handleTap(); });
    _server.on("/api/voice/test", HTTP_POST, [this]() { handleVoiceTest(); });
    _server.on("/api/ota/settings", HTTP_POST, [this]() { handleSaveOtaSettings(); });
    _server.on("/api/ota/check", HTTP_POST, [this]() { handleOtaCheck(); });
    _server.on("/api/ota/trigger", HTTP_POST, [this]() { handleOtaTrigger(); });
    _server.on("/api/ota/upload", HTTP_POST,
               [this]() { handleOtaUploadDone(); },
               [this]() { handleOtaUploadChunk(); });
    _server.on("/api/security/password", HTTP_POST, [this]() { handleChangePassword(); });
    _server.on("/api/config/download", HTTP_GET, [this]() { handleConfigDownload(); });
    _server.on("/api/config/restore", HTTP_POST, [this]() { handleConfigRestore(); });
    _server.on("/api/reboot", HTTP_POST, [this]() { handleReboot(); });
    _server.onNotFound([this]() { handleNotFound(); });

    const char *hdrKeys[] = {"Authorization", "X-OTA-Token"};
    _server.collectHeaders(hdrKeys, 2);

    _server.begin();
    Serial.println("[web] Verdant-Nocturne Console listening on port 80 (HTTP Basic Auth active)");
}

void WebConfigServer::setCaptivePortal(bool enabled, IPAddress apIp) {
    if (enabled && !_dnsRunning) {
        _dns.start(53, "*", apIp);
        _dnsRunning = true;
        Serial.println("[web] Captive portal DNS started");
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

bool WebConfigServer::requireAuth() {
    if (!_cfg) return true;
    const char *u = _cfg->webUser.isEmpty() ? "admin" : _cfg->webUser.c_str();
    const char *p = _cfg->webPass.isEmpty() ? "admin" : _cfg->webPass.c_str();
    if (!_server.authenticate(u, p)) {
        _server.requestAuthentication(BASIC_AUTH, "esp32-ha-display");
        return false;
    }
    return true;
}

bool WebConfigServer::requireAuthOrToken() {
    if (!_cfg) return true;
    const char *u = _cfg->webUser.isEmpty() ? "admin" : _cfg->webUser.c_str();
    const char *p = _cfg->webPass.isEmpty() ? "admin" : _cfg->webPass.c_str();
    if (_server.authenticate(u, p)) return true;

    if (_server.hasHeader("Authorization")) {
        String auth = _server.header("Authorization");
        if (!_cfg->haToken.isEmpty() && auth == ("Bearer " + _cfg->haToken)) {
            return true;
        }
    }
    if (_server.hasHeader("X-OTA-Token")) {
        String tok = _server.header("X-OTA-Token");
        if (tok == _cfg->webPass || (!_cfg->haToken.isEmpty() && tok == _cfg->haToken)) {
            return true;
        }
    }
    _server.requestAuthentication(BASIC_AUTH, "esp32-ha-display");
    return false;
}

void WebConfigServer::sendJson(const JsonDocument &doc, int code) {
    size_t len = measureJson(doc);
    char *buf = (char *)ps_malloc(len + 2);
    if (buf) {
        size_t written = serializeJson(doc, buf, len + 2);
        _server.setContentLength(written);
        _server.send(code, "application/json", "");
        _server.sendContent(buf, written);
        free(buf);
        return;
    }
    String body;
    serializeJson(doc, body);
    _server.send(code, "application/json", body);
}

void WebConfigServer::handleRoot() {
    if (!requireAuth()) return;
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
    if (!requireAuth()) return;
    SpiRamAllocator alloc;
    JsonDocument doc(&alloc);

    bool wifiOk = (WiFi.status() == WL_CONNECTED);
    doc["fw_version"] = FW_VERSION;
    doc["has_audio"] = DisplayHardware::HAS_AUDIO;
    doc["default_password"] = (_cfg->webUser == "admin" && _cfg->webPass == "admin");
    doc["free_heap"] = (uint32_t)ESP.getFreeHeap();
    doc["free_psram"] = (uint32_t)ESP.getFreePsram();
    doc["wifi_connected"] = wifiOk;
    doc["wifi_status"] = _cb.getNetworkStatus ? _cb.getNetworkStatus() : (wifiOk ? WiFi.localIP().toString() : "AP Setup");
    doc["connected"] = _ha->isConnected();
    doc["status_msg"] = _ha->statusMessage();
    doc["has_token"] = !_cfg->haToken.isEmpty();
    doc["current_page"] = _cb.getCurrentPage ? _cb.getCurrentPage() : 0;
    doc["voice_summary"] = _cb.getVoiceSummary ? _cb.getVoiceSummary() : String("Ready");
    doc["assist_summary"] = _ha->assistInfo().summary;

    JsonObject cObj = doc["config"].to<JsonObject>();
    cObj["wifi_ssid"] = _cfg->wifiSsid;
    cObj["ha_url"] = _cfg->haUrl;
    cObj["tz_posix"] = _cfg->tzPosix;
    cObj["brightness"] = _cfg->brightness;
    cObj["ui_lang"] = _cfg->uiLang;
    cObj["dim_timeout"] = _cfg->dimTimeoutSec;
    cObj["sleep_off"] = _cfg->sleepTurnOff;
    cObj["dnd_enabled"] = _cfg->dndEnabled;
    cObj["dnd_schedule"] = _cfg->dndSchedule;
    cObj["dnd_start_h"] = _cfg->dndStartHour;
    cObj["dnd_end_h"] = _cfg->dndEndHour;
    cObj["alarm_home"] = _cfg->alarmHomeEnabled;
    cObj["alarm_idle_sec"] = _cfg->alarmIdleSec;
    cObj["alarm_enabled"] = _cfg->alarmEnabled;
    cObj["alarm_hour"] = _cfg->alarmHour;
    cObj["alarm_min"] = _cfg->alarmMinute;
    cObj["alarm_repeat"] = _cfg->alarmRepeat;
    cObj["alarm_snooze"] = _cfg->alarmSnoozeMin;
    cObj["alarm_night_bri"] = _cfg->alarmNightBri;
    cObj["alarm_color"] = _cfg->alarmColor;
    cObj["alarm_sensor"] = _cfg->alarmSensorEntity;
    cObj["voice_enabled"] = _cfg->voiceEnabled;
    cObj["voice_tts"] = _cfg->voiceTtsEnabled;
    cObj["voice_gain"] = _cfg->voiceMicGain;
    cObj["web_user"] = _cfg->webUser;
    cObj["ota_url"] = _cfg->otaUrl;
    cObj["ota_trigger_entity"] = _cfg->otaTriggerEntity;
    cObj["um_enabled"] = _cfg->umEnabled;
    cObj["um_node_name"] = _cfg->umNodeName;
    cObj["um_channel"] = _cfg->umChannel;
    cObj["um_telemetry_sec"] = _cfg->umTelemetrySec;
    cObj["um_mesh_ch"] = _cfg->umMeshChannel;

    if (_ota) {
        OtaStatusSnapshot os = _ota->getStatus();
        JsonObject oObj = doc["ota"].to<JsonObject>();
        oObj["installed"] = os.installedVersion;
        oObj["latest"] = os.latestVersion;
        oObj["partition"] = os.runningPartition;
        oObj["update_available"] = os.updateAvailable;
        oObj["in_progress"] = os.inProgress;
        oObj["progress"] = os.progressPct;
        oObj["message"] = os.lastMessage;
    }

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
        mObj["um_version"] = ms.umVersion;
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
        eObj["entity_id"] = st.entityId.c_str();
        eObj["name"] = st.friendlyName.isEmpty() ? st.entityId.c_str() : st.friendlyName.c_str();
        eObj["state"] = st.state.c_str();
    }

    sendJson(doc);
}

void WebConfigServer::handleWifiScan() {
    if (!requireAuth()) return;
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
    if (!requireAuth()) return;
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain"))) {
        _server.send(400, "application/json", "{\"error\":\"invalid json\"}");
        return;
    }
    String ssid = doc["wifi_ssid"] | "";
    String pass = doc["wifi_pass"] | "";
    ssid.trim();
    if (!ssid.isEmpty()) {
        if (ssid != _cfg->wifiSsid || !pass.isEmpty()) {
            _cfg->wifiSsid = ssid;
            if (!pass.isEmpty()) _cfg->wifiPass = pass;
        }
    }
    ConfigStore::save(*_cfg);
    _server.send(200, "application/json", "{\"ok\":true}");
    if (_cb.onWifiSaved) _cb.onWifiSaved();
}

void WebConfigServer::handleSaveDevice() {
    if (!requireAuth()) return;
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain"))) {
        _server.send(400, "application/json", "{\"error\":\"invalid json\"}");
        return;
    }
    if (doc["brightness"].is<int>())     _cfg->brightness = (uint8_t)constrain(doc["brightness"].as<int>(), 1, 100);
    if (doc["ui_lang"].is<int>())        _cfg->uiLang = (uint8_t)(doc["ui_lang"].as<int>() == 1 ? 1 : 0);
    if (doc["dim_timeout"].is<int>())    _cfg->dimTimeoutSec = (uint16_t)constrain(doc["dim_timeout"].as<int>(), 0, 86400);
    if (doc["sleep_off"].is<bool>())     _cfg->sleepTurnOff = doc["sleep_off"].as<bool>();
    if (doc["dnd_enabled"].is<bool>())   _cfg->dndEnabled = doc["dnd_enabled"].as<bool>();
    if (doc["dnd_schedule"].is<bool>())  _cfg->dndSchedule = doc["dnd_schedule"].as<bool>();
    if (doc["dnd_start_h"].is<int>())    _cfg->dndStartHour = (uint8_t)constrain(doc["dnd_start_h"].as<int>(), 0, 23);
    if (doc["dnd_end_h"].is<int>())      _cfg->dndEndHour = (uint8_t)constrain(doc["dnd_end_h"].as<int>(), 0, 23);
    if (doc["voice_enabled"].is<bool>()) _cfg->voiceEnabled = doc["voice_enabled"].as<bool>();
    if (doc["voice_tts"].is<bool>())     _cfg->voiceTtsEnabled = doc["voice_tts"].as<bool>();
    if (doc["voice_gain"].is<int>())     _cfg->voiceMicGain = (uint8_t)constrain(doc["voice_gain"].as<int>(), 1, 16);
    String tz = doc["tz_posix"] | "";
    tz.trim();
    if (!tz.isEmpty()) _cfg->tzPosix = tz;

    ConfigStore::save(*_cfg);
    if (_cb.onDeviceSaved) _cb.onDeviceSaved();
    _server.send(200, "application/json", "{\"ok\":true}");
}

void WebConfigServer::handleSaveAlarm() {
    if (!requireAuth()) return;
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain"))) {
        _server.send(400, "application/json", "{\"error\":\"invalid json\"}");
        return;
    }
    if (doc["alarm_home"].is<bool>())      _cfg->alarmHomeEnabled = doc["alarm_home"].as<bool>();
    if (doc["alarm_idle_sec"].is<int>())   _cfg->alarmIdleSec = (uint16_t)constrain(doc["alarm_idle_sec"].as<int>(), 0, 3600);
    if (doc["alarm_enabled"].is<bool>())   _cfg->alarmEnabled = doc["alarm_enabled"].as<bool>();
    if (doc["alarm_hour"].is<int>())       _cfg->alarmHour = (uint8_t)constrain(doc["alarm_hour"].as<int>(), 0, 23);
    if (doc["alarm_min"].is<int>())        _cfg->alarmMinute = (uint8_t)constrain(doc["alarm_min"].as<int>(), 0, 59);
    if (doc["alarm_repeat"].is<int>())     _cfg->alarmRepeat = (uint8_t)constrain(doc["alarm_repeat"].as<int>(), 0, 2);
    if (doc["alarm_snooze"].is<int>())     _cfg->alarmSnoozeMin = (uint8_t)constrain(doc["alarm_snooze"].as<int>(), 1, 30);
    if (doc["alarm_night_bri"].is<int>())  _cfg->alarmNightBri = (uint8_t)constrain(doc["alarm_night_bri"].as<int>(), 1, 25);
    if (doc["alarm_color"].is<int>())      _cfg->alarmColor = (uint8_t)constrain(doc["alarm_color"].as<int>(), 0, 3);
    if (doc["alarm_sensor"].is<const char *>()) {
        String s = doc["alarm_sensor"].as<const char *>();
        s.trim();
        _cfg->alarmSensorEntity = s;
    }

    ConfigStore::save(*_cfg);
    if (_cb.onAlarmSaved) _cb.onAlarmSaved();
    _server.send(200, "application/json", "{\"ok\":true}");
}

void WebConfigServer::handleAlarmOpen() {
    if (!requireAuth()) return;
    _server.send(200, "application/json", "{\"ok\":true}");
    if (_cb.onAlarmOpenClock) _cb.onAlarmOpenClock();
}

void WebConfigServer::handleAlarmTest() {
    if (!requireAuth()) return;
    _server.send(200, "application/json", "{\"ok\":true}");
    if (_cb.onAlarmTestRing) _cb.onAlarmTestRing();
}

void WebConfigServer::handleSaveConnection() {
    if (!requireAuth()) return;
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

void WebConfigServer::handleForceResync() {
    if (!requireAuth()) return;
    _server.send(200, "application/json", "{\"ok\":true}");
    if (_cb.onForceResync) _cb.onForceResync();
}

void WebConfigServer::handleSaveMesh() {
    if (!requireAuth()) return;
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain"))) {
        _server.send(400, "application/json", "{\"error\":\"invalid json\"}");
        return;
    }
    if (doc["um_enabled"].is<bool>())      _cfg->umEnabled = doc["um_enabled"].as<bool>();
    String nm = doc["um_node_name"] | "";
    nm.trim();
    if (!nm.isEmpty())                     _cfg->umNodeName = nm.substring(0, 22);
    if (doc["um_telemetry_sec"].is<int>()) _cfg->umTelemetrySec = (uint16_t)constrain(doc["um_telemetry_sec"].as<int>(), 10, 3600);
    if (doc["um_channel"].is<int>())       _cfg->umChannel = (uint8_t)constrain(doc["um_channel"].as<int>(), 1, 13);
    String mch = doc["um_mesh_ch"] | "";
    mch.trim();
    if (!mch.isEmpty())                    _cfg->umMeshChannel = mch.substring(0, 22);
    String salt = doc["um_salt"] | "";
    if (salt == "-") _cfg->umSalt = "";
    else if (!salt.isEmpty()) _cfg->umSalt = salt.substring(0, 31);
    String nkey = doc["um_net_key"] | "";
    if (nkey == "-") _cfg->umNetworkKey = "";
    else if (!nkey.isEmpty()) _cfg->umNetworkKey = nkey.substring(0, 32);

    ConfigStore::save(*_cfg);
    if (_cb.onMeshSaved) _cb.onMeshSaved();
    _server.send(200, "application/json", "{\"ok\":true}");
}

void WebConfigServer::handleMeshSend() {
    if (!requireAuth()) return;
    bool ok = _cb.onMeshSendNow ? _cb.onMeshSendNow() : false;
    _server.send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
}

void WebConfigServer::handleMeshScan() {
    if (!requireAuth()) return;
    bool ok = _cb.onMeshScanWijks ? _cb.onMeshScanWijks() : false;
    _server.send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
}

void WebConfigServer::handleSavePages() {
    if (!requireAuth()) return;
    SpiRamAllocator alloc;
    JsonDocument doc(&alloc);
    if (deserializeJson(doc, _server.arg("plain"))) {
        _server.send(400, "application/json", "{\"error\":\"invalid json\"}");
        return;
    }
    int pageIndex = doc["current_page"] | 0;
    JsonArray pagesArr = doc["pages"].as<JsonArray>();
    if (!pagesArr.isNull() && pagesArr.size() > 0) {
        _cfg->pages.clear();
        for (JsonObject pObj : pagesArr) {
            PageConfig pc;
            pc.title = ConfigStore::sanitizeAscii(pObj["title"] | "Home", 18);
            if (pc.title.isEmpty()) pc.title = "Home";
            JsonArray tilesArr = pObj["tiles"].as<JsonArray>();
            if (!tilesArr.isNull()) {
                for (JsonObject tObj : tilesArr) {
                    if (pc.tiles.size() >= 8) break;
                    TileConfig tc;
                    tc.entityId = tObj["entity_id"] | "";
                    tc.entityId.trim();
                    tc.label    = tObj["label"] | "";
                    tc.icon     = tObj["icon"]  | "";
                    tc.color    = tObj["color"] | "";
                    tc.cardType = tObj["card_type"] | "auto";
                    pc.tiles.push_back(tc);
                }
            }
            _cfg->pages.push_back(pc);
        }
    }
    ConfigStore::ensureValidPages(*_cfg);
    ConfigStore::save(*_cfg);
    if (_cb.onPagesSaved) _cb.onPagesSaved(pageIndex);
    _server.send(200, "application/json", "{\"ok\":true}");
}

void WebConfigServer::handleAutoFill() {
    if (!requireAuth()) return;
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
    if (!requireAuth()) return;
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

void WebConfigServer::handleVoiceTest() {
    if (!requireAuth()) return;
    _server.send(200, "application/json", "{\"ok\":true}");
    if (_cb.onVoiceTest) _cb.onVoiceTest();
}

void WebConfigServer::handleSaveOtaSettings() {
    if (!requireAuth()) return;
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain"))) {
        _server.send(400, "application/json", "{\"error\":\"invalid json\"}");
        return;
    }
    String u = doc["ota_url"] | "";
    u.trim();
    if (!u.isEmpty()) _cfg->otaUrl = u;
    String ent = doc["ota_trigger_entity"] | "";
    ent.trim();
    _cfg->otaTriggerEntity = ent;
    ConfigStore::save(*_cfg);
    if (_cb.onOtaSettingsSaved) _cb.onOtaSettingsSaved();
    _server.send(200, "application/json", "{\"ok\":true}");
}

void WebConfigServer::handleOtaCheck() {
    if (!requireAuth()) return;
    if (!_ota) {
        _server.send(500, "application/json", "{\"ok\":false,\"message\":\"OTA unavailable\"}");
        return;
    }
    bool ok = _ota->checkForUpdate(_cfg->otaUrl);
    OtaStatusSnapshot os = _ota->getStatus();
    if (_ha && _ha->isConnected()) {
        String ipUrl = (WiFi.status() == WL_CONNECTED) ? ("http://" + WiFi.localIP().toString()) : "";
        _ha->publishFirmwareSensor(os.installedVersion, os.latestVersion, os.updateAvailable,
                                   ipUrl, _cfg->otaUrl, _cfg->otaTriggerEntity);
    }
    JsonDocument doc;
    doc["ok"] = ok;
    doc["installed"] = os.installedVersion;
    doc["latest"] = os.latestVersion;
    doc["update_available"] = os.updateAvailable;
    doc["message"] = os.lastMessage;
    sendJson(doc);
}

void WebConfigServer::handleOtaTrigger() {
    if (!requireAuthOrToken()) return;
    if (!_ota) {
        _server.send(500, "application/json", "{\"ok\":false,\"error\":\"OTA unavailable\"}");
        return;
    }
    String url = _cfg->otaUrl;
    String body = _server.arg("plain");
    if (!body.isEmpty()) {
        JsonDocument doc;
        if (!deserializeJson(doc, body)) {
            String customUrl = doc["url"] | "";
            customUrl.trim();
            if (!customUrl.isEmpty()) url = customUrl;
        }
    }
    if (url.isEmpty()) {
        _server.send(400, "application/json", "{\"ok\":false,\"error\":\"No OTA URL configured\"}");
        return;
    }
    _ota->scheduleHttpOta(url);
    _server.send(200, "application/json", "{\"ok\":true,\"status\":\"OTA update scheduled\"}");
}

void WebConfigServer::handleOtaUploadChunk() {
    HTTPUpload &up = _server.upload();
    if (up.status == UPLOAD_FILE_START) {
        _uploadOk = false;
        _uploadAuthed = _server.authenticate(_cfg->webUser.c_str(), _cfg->webPass.c_str());
        if (!_uploadAuthed || !_ota) return;
        size_t totalHint = _server.hasHeader("Content-Length") ? (size_t)_server.header("Content-Length").toInt() : 0;
        _uploadOk = _ota->beginDirectUpload(totalHint);
    } else if (up.status == UPLOAD_FILE_WRITE) {
        if (_uploadAuthed && _uploadOk && _ota) {
            if (!_ota->writeDirectUpload(up.buf, up.currentSize)) _uploadOk = false;
        }
    } else if (up.status == UPLOAD_FILE_END) {
        if (_uploadAuthed && _uploadOk && _ota) _uploadOk = _ota->endDirectUpload();
    } else if (up.status == UPLOAD_FILE_ABORTED) {
        if (_uploadAuthed && _ota) _ota->abortDirectUpload("client disconnected");
        _uploadOk = false;
    }
}

void WebConfigServer::handleOtaUploadDone() {
    if (!_uploadAuthed) {
        _server.requestAuthentication(BASIC_AUTH, "esp32-ha-display");
        return;
    }
    if (_uploadOk) {
        _server.send(200, "application/json", "{\"ok\":true,\"status\":\"Firmware flashed, rebooting...\"}");
        delay(600);
        ESP.restart();
    } else {
        String err = _ota ? _ota->getStatus().lastMessage : String("Upload failed");
        JsonDocument doc;
        doc["ok"] = false;
        doc["error"] = err;
        sendJson(doc, 400);
    }
}

void WebConfigServer::handleChangePassword() {
    if (!requireAuth()) return;
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain"))) {
        _server.send(400, "application/json", "{\"ok\":false,\"error\":\"Invalid JSON\"}");
        return;
    }
    String cur = doc["current_password"] | "";
    String u   = doc["username"] | _cfg->webUser;
    String np  = doc["new_password"] | "";
    u.trim();

    if (cur != _cfg->webPass) {
        _server.send(403, "application/json", "{\"ok\":false,\"error\":\"Current password is incorrect\"}");
        return;
    }
    if (np.length() < 4 || np.length() > 64) {
        _server.send(400, "application/json", "{\"ok\":false,\"error\":\"Password must be 4-64 characters\"}");
        return;
    }
    if (!u.isEmpty()) _cfg->webUser = u.substring(0, 32);
    _cfg->webPass = np;
    ConfigStore::save(*_cfg);
    if (_cb.onPasswordChanged) _cb.onPasswordChanged();
    _server.send(200, "application/json", "{\"ok\":true}");
}

void WebConfigServer::handleConfigDownload() {
    if (!requireAuth()) return;
    bool incSecrets = (_server.arg("secrets") == "1" || _server.arg("secrets") == "true");

    SpiRamAllocator alloc;
    JsonDocument doc(&alloc);
    doc["backup_version"]   = 1;
    doc["fw_version"]       = FW_VERSION;
    doc["wifi_ssid"]        = _cfg->wifiSsid;
    if (incSecrets) doc["wifi_pass"] = _cfg->wifiPass;
    doc["ha_url"]           = _cfg->haUrl;
    if (incSecrets) doc["ha_token"] = _cfg->haToken;
    doc["tz_posix"]         = _cfg->tzPosix;
    doc["brightness"]       = _cfg->brightness;
    doc["ui_lang"]          = _cfg->uiLang;
    doc["dim_timeout"]      = _cfg->dimTimeoutSec;
    doc["sleep_off"]        = _cfg->sleepTurnOff;
    doc["dnd_enabled"]      = _cfg->dndEnabled;
    doc["dnd_schedule"]     = _cfg->dndSchedule;
    doc["dnd_start_h"]      = _cfg->dndStartHour;
    doc["dnd_end_h"]        = _cfg->dndEndHour;
    doc["alarm_home"]       = _cfg->alarmHomeEnabled;
    doc["alarm_idle_sec"]   = _cfg->alarmIdleSec;
    doc["alarm_enabled"]    = _cfg->alarmEnabled;
    doc["alarm_hour"]       = _cfg->alarmHour;
    doc["alarm_min"]        = _cfg->alarmMinute;
    doc["alarm_repeat"]     = _cfg->alarmRepeat;
    doc["alarm_snooze"]     = _cfg->alarmSnoozeMin;
    doc["alarm_night_bri"]  = _cfg->alarmNightBri;
    doc["alarm_color"]      = _cfg->alarmColor;
    doc["alarm_sensor"]     = _cfg->alarmSensorEntity;
    doc["voice_enabled"]    = _cfg->voiceEnabled;
    doc["voice_tts"]        = _cfg->voiceTtsEnabled;
    doc["voice_gain"]       = _cfg->voiceMicGain;
    doc["web_user"]         = _cfg->webUser;
    if (incSecrets) doc["web_pass"] = _cfg->webPass;
    doc["ota_url"]          = _cfg->otaUrl;
    doc["ota_trigger_entity"] = _cfg->otaTriggerEntity;
    doc["um_enabled"]       = _cfg->umEnabled;
    doc["um_node_name"]     = _cfg->umNodeName;
    doc["um_channel"]       = _cfg->umChannel;
    doc["um_telemetry_sec"] = _cfg->umTelemetrySec;
    doc["um_mesh_ch"]       = _cfg->umMeshChannel;
    if (incSecrets) {
        doc["um_salt"]    = _cfg->umSalt;
        doc["um_net_key"] = _cfg->umNetworkKey;
    }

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

    size_t len = measureJsonPretty(doc);
    char *buf = (char *)ps_malloc(len + 2);
    _server.sendHeader("Content-Disposition", "attachment; filename=\"esp32-ha-display-config.json\"");
    _server.sendHeader("Cache-Control", "no-store");
    if (buf) {
        size_t written = serializeJsonPretty(doc, buf, len + 2);
        _server.setContentLength(written);
        _server.send(200, "application/json", "");
        _server.sendContent(buf, written);
        free(buf);
    } else {
        String out;
        serializeJsonPretty(doc, out);
        _server.send(200, "application/json", out);
    }
}

void WebConfigServer::handleConfigRestore() {
    if (!requireAuth()) return;
    SpiRamAllocator alloc;
    JsonDocument doc(&alloc);
    DeserializationError err = deserializeJson(doc, _server.arg("plain"));
    if (err) {
        _server.send(400, "application/json", "{\"ok\":false,\"error\":\"Invalid JSON backup file\"}");
        return;
    }

    if (doc["wifi_ssid"].is<const char *>())          _cfg->wifiSsid = doc["wifi_ssid"].as<const char *>();
    if (doc["wifi_pass"].is<const char *>() && strlen(doc["wifi_pass"].as<const char *>()) > 0)
        _cfg->wifiPass = doc["wifi_pass"].as<const char *>();
    if (doc["ha_url"].is<const char *>())             _cfg->haUrl = doc["ha_url"].as<const char *>();
    if (doc["ha_token"].is<const char *>() && strlen(doc["ha_token"].as<const char *>()) > 0)
        _cfg->haToken = doc["ha_token"].as<const char *>();
    if (doc["tz_posix"].is<const char *>())           _cfg->tzPosix = doc["tz_posix"].as<const char *>();
    if (doc["brightness"].is<int>())                  _cfg->brightness = (uint8_t)constrain(doc["brightness"].as<int>(), 1, 100);
    if (doc["ui_lang"].is<int>())                     _cfg->uiLang = (uint8_t)(doc["ui_lang"].as<int>() == 1 ? 1 : 0);
    if (doc["dim_timeout"].is<int>())                 _cfg->dimTimeoutSec = (uint16_t)constrain(doc["dim_timeout"].as<int>(), 0, 86400);
    if (doc["sleep_off"].is<bool>())                  _cfg->sleepTurnOff = doc["sleep_off"].as<bool>();
    if (doc["dnd_enabled"].is<bool>())                _cfg->dndEnabled = doc["dnd_enabled"].as<bool>();
    if (doc["dnd_schedule"].is<bool>())               _cfg->dndSchedule = doc["dnd_schedule"].as<bool>();
    if (doc["dnd_start_h"].is<int>())                 _cfg->dndStartHour = (uint8_t)constrain(doc["dnd_start_h"].as<int>(), 0, 23);
    if (doc["dnd_end_h"].is<int>())                   _cfg->dndEndHour = (uint8_t)constrain(doc["dnd_end_h"].as<int>(), 0, 23);
    if (doc["alarm_home"].is<bool>())                 _cfg->alarmHomeEnabled = doc["alarm_home"].as<bool>();
    if (doc["alarm_idle_sec"].is<int>())              _cfg->alarmIdleSec = (uint16_t)constrain(doc["alarm_idle_sec"].as<int>(), 0, 3600);
    if (doc["alarm_enabled"].is<bool>())              _cfg->alarmEnabled = doc["alarm_enabled"].as<bool>();
    if (doc["alarm_hour"].is<int>())                  _cfg->alarmHour = (uint8_t)constrain(doc["alarm_hour"].as<int>(), 0, 23);
    if (doc["alarm_min"].is<int>())                   _cfg->alarmMinute = (uint8_t)constrain(doc["alarm_min"].as<int>(), 0, 59);
    if (doc["alarm_repeat"].is<int>())                _cfg->alarmRepeat = (uint8_t)constrain(doc["alarm_repeat"].as<int>(), 0, 2);
    if (doc["alarm_snooze"].is<int>())                _cfg->alarmSnoozeMin = (uint8_t)constrain(doc["alarm_snooze"].as<int>(), 1, 30);
    if (doc["alarm_night_bri"].is<int>())             _cfg->alarmNightBri = (uint8_t)constrain(doc["alarm_night_bri"].as<int>(), 1, 25);
    if (doc["alarm_color"].is<int>())                 _cfg->alarmColor = (uint8_t)constrain(doc["alarm_color"].as<int>(), 0, 3);
    if (doc["alarm_sensor"].is<const char *>())       _cfg->alarmSensorEntity = doc["alarm_sensor"].as<const char *>();
    if (doc["voice_enabled"].is<bool>())              _cfg->voiceEnabled = doc["voice_enabled"].as<bool>();
    if (doc["voice_tts"].is<bool>())                  _cfg->voiceTtsEnabled = doc["voice_tts"].as<bool>();
    if (doc["voice_gain"].is<int>())                  _cfg->voiceMicGain = (uint8_t)constrain(doc["voice_gain"].as<int>(), 1, 16);
    if (doc["ota_url"].is<const char *>())            _cfg->otaUrl = doc["ota_url"].as<const char *>();
    if (doc["ota_trigger_entity"].is<const char *>()) _cfg->otaTriggerEntity = doc["ota_trigger_entity"].as<const char *>();
    if (doc["um_enabled"].is<bool>())                 _cfg->umEnabled = doc["um_enabled"].as<bool>();
    if (doc["um_node_name"].is<const char *>())       _cfg->umNodeName = doc["um_node_name"].as<const char *>();
    if (doc["um_channel"].is<int>())                  _cfg->umChannel = (uint8_t)constrain(doc["um_channel"].as<int>(), 1, 13);
    if (doc["um_telemetry_sec"].is<int>())            _cfg->umTelemetrySec = (uint16_t)constrain(doc["um_telemetry_sec"].as<int>(), 10, 3600);
    if (doc["um_mesh_ch"].is<const char *>())         _cfg->umMeshChannel = doc["um_mesh_ch"].as<const char *>();
    if (doc["um_salt"].is<const char *>())            _cfg->umSalt = doc["um_salt"].as<const char *>();
    if (doc["um_net_key"].is<const char *>())         _cfg->umNetworkKey = doc["um_net_key"].as<const char *>();
    if (doc["web_user"].is<const char *>() && strlen(doc["web_user"].as<const char *>()) > 0)
        _cfg->webUser = doc["web_user"].as<const char *>();
    if (doc["web_pass"].is<const char *>() && strlen(doc["web_pass"].as<const char *>()) >= 4)
        _cfg->webPass = doc["web_pass"].as<const char *>();

    JsonArray pagesArr = doc["pages"].as<JsonArray>();
    if (!pagesArr.isNull() && pagesArr.size() > 0) {
        _cfg->pages.clear();
        for (JsonObject pObj : pagesArr) {
            PageConfig pc;
            pc.title = ConfigStore::sanitizeAscii(pObj["title"] | "Home", 18);
            if (pc.title.isEmpty()) pc.title = "Home";
            JsonArray tilesArr = pObj["tiles"].as<JsonArray>();
            if (!tilesArr.isNull()) {
                for (JsonObject tObj : tilesArr) {
                    if (pc.tiles.size() >= 8) break;
                    TileConfig tc;
                    tc.entityId = tObj["entity_id"] | "";
                    tc.label    = tObj["label"] | "";
                    tc.icon     = tObj["icon"]  | "";
                    tc.color    = tObj["color"] | "";
                    tc.cardType = tObj["card_type"] | "auto";
                    pc.tiles.push_back(tc);
                }
            }
            _cfg->pages.push_back(pc);
        }
    }

    ConfigStore::ensureValidPages(*_cfg);
    ConfigStore::save(*_cfg);
    _server.send(200, "application/json", "{\"ok\":true}");
    if (_cb.onConfigRestored) _cb.onConfigRestored();
}

void WebConfigServer::handleReboot() {
    if (!requireAuth()) return;
    _server.send(200, "application/json", "{\"ok\":true}");
    delay(250);
    ESP.restart();
}
