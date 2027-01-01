/*
 * press.h - main page of the web UI (/, no external files)
 *
 * Three views, switched via the hash (#seating, #analysis, #settings; any other jump target such as
 * #cardLoadData opens the view that contains it):
 *   Seating   - seating curve, result of the last cartridge, readiness (tare, stroke, batch), START/STOP,
 *               load data summary, cartridge table and details of the selection
 *   Analysis  - sorting, distribution, v0 correlation, strings, trend, statistics, load data, comparison, batches
 *   Range     - only in the companion (body.companion, companion/README.md): v0, flyer and remark cartridge by
 *               cartridge, velocity per class, range data and groups (extra data "stand")
 *   Settings  - setup (/setup), seating procedure (mp ...), analysis, display, WLAN, developer mode;
 *               only in developer mode (localStorage "osp_developer", class .onlyDev): simulation,
 *               scale & drive (/device), log with command line
 * First start: while the setup is not complete (/press/status: setup without bit 2) the page redirects to /setup
 * (not in developer mode and not after "Later" in the same tab, sessionStorage "osp_setup_later").
 * Terms of the UI (reloading): press = cartridge, batch = batch, tool = die, mean plateau force = neck tension,
 * insertion peak = break-loose force. Firmware and formats keep the technical names.
 * Colour scheme: localStorage "osp_theme" ("" = system, "light", "dark"), colours in style.h.
 *
 * Procedure: tare the die -> calibrate the stroke -> select a batch -> insert a cartridge -> START.
 * Every cartridge appears as a curve force over path; all cartridges of the batch lie on top of each other.
 * A click on a curve (or a table row) shows its values.
 *
 * Analysis (in the browser, from the stored curve points, settings in localStorage):
 *   Seating force without die stop, insertion peak, plateau line (slope, intercept, smoothness = spread around
 *   the line, work in the window), largest force drop (crack suspicion), force in path windows from contact,
 *   trend over the presses, export as CSV.
 *   For bullet seating (reloading): mean force in the plateau, compression (force rise above the extended plateau
 *   line at the end), relaxation while holding, deflection of the frame (compliance).
 *   Sorting into class A / B / reject around the median or a target, distribution, strings, robust statistics
 *   (median, MAD, ES, Cpk), comparison of two batches (Welch t and F test), chronograph import and
 *   correlation metric <-> v0.
 *
 * Extra data per batch (load data, sorting, next case number, per press case/v0/CBTO/flyer/remark) are stored as
 * JSON on the Pico: GET/POST /batch/extra (src/web/press_web.cpp). The keys inside are German (stored format).
 *   Optional without machine compliance: path - d(F) from the stiffness check of the scale page (applyCompl).
 *
 * Data: GET /press/status (4x per second), curves in binary form via /batch/index and /batch/press.
 * The binary format (PressHeader, 128 bytes) is in src/batches.h.
 *
 * Raw data: during a press the page fetches every new sample every 100 ms via GET /press/raw (format in
 * src/web/press_web.cpp) and stores them in the IndexedDB after saving ("roh": all samples, "kurve": mean per
 * motor step). If a matching raw curve exists (same sample count), it is used instead of the Pico curve
 * (<= 1984 segments) for the selection, the analysis and the raw data CSV.
 *
 * Language: the texts here are English, /language.js (language.h) translates them to German in the browser
 * (static text at start, texts from the script via T(), firmware texts via TF()).
 */
#pragma once

static const char PRESS_HTML[] = R"PRESS(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>OpenSmartPress – seating</title>
<link rel="stylesheet" href="/style.css">
<script src="/language.js"></script>
<script>try{const t=localStorage.getItem("osp_theme");if(t==="light"||t==="dark")document.documentElement.dataset.theme=t;}catch(e){}</script>
<style>
/* Views Seating / Analysis / Settings (switched via the hash) */
.page{display:none}
.page.active{display:block}
.pagehead{display:flex;flex-wrap:wrap;gap:12px 20px;align-items:flex-end;justify-content:space-between}
.pagehead h1{font-size:28px;font-weight:700;letter-spacing:-.01em}
.pagehead .mono{color:var(--text2)}
/* Seating: curve on the left, controls on the right, fits on one screen */
.stage{display:grid;grid-template-columns:minmax(0,1fr) 380px;gap:20px;height:calc(100vh - 64px - 48px);min-height:560px}
.stage > *{min-height:0}
.stage .card{margin-top:0}
.plotcard{display:flex;flex-direction:column}
.controls{display:flex;flex-direction:column;gap:16px;overflow:hidden auto;padding-right:2px}
body.moving .stage{height:calc(100vh - 64px - 140px)}
@media (max-width:1100px){.stage{grid-template-columns:1fr;height:auto;min-height:0}.plotarea{flex:none!important;height:58vh;min-height:320px}}
.plotarea{position:relative;flex:1 1 0;min-height:0;margin-top:10px}
#plot{position:absolute;inset:0;width:100%;height:100%;cursor:crosshair;display:block}
.plotheadrow{display:flex;flex-wrap:wrap;gap:12px 24px;align-items:flex-start}
.plotheadrow .live{margin-left:auto;display:flex;gap:28px}
.live .big{font-size:36px;font-weight:700;line-height:1.1;letter-spacing:-.5px}
.live .big i{font-size:16px;font-style:normal;color:var(--quiet);font-weight:500;margin-left:5px}
.tools{display:flex;flex-wrap:wrap;gap:8px 14px;align-items:center;margin-top:12px;font-size:13px}
.tools label{font-size:13px}
.tools select{min-height:34px}
.legend{font-size:12px;margin-top:8px}
.brief{position:absolute;top:10px;right:14px;min-width:220px;padding:10px 14px;border:1px solid var(--border);border-radius:12px;
background:var(--menu);backdrop-filter:blur(6px);font-size:13px;cursor:pointer;user-select:none;box-shadow:var(--shadow)}
.brief .briefhead{display:flex;justify-content:space-between;gap:10px;font-weight:650}
.brief .briefhead > span{font-weight:500;color:var(--quiet)}
.brief dl{display:grid;grid-template-columns:auto auto;gap:2px 14px;margin:6px 0 0}
.brief dt{color:var(--quiet)}
.brief dd{margin:0;text-align:right}
.brief.collapsed dl{display:none}
/* Result of the last cartridge */
.result{background:var(--result);border-color:transparent}
.verdict{display:flex;gap:14px;align-items:center}
.verdict .cls{flex:none;min-width:64px;height:64px;padding:0 10px;border-radius:12px;display:flex;align-items:center;justify-content:center;
font-size:30px;font-weight:800;line-height:1}
.verdict .cls:not(.A):not(.B):not(.C){background:var(--card);color:var(--text2)}
.verdict .verdicttext{font-size:14px;min-width:0;color:var(--text2)}
.verdict .verdicttext b{color:var(--text)}
.verdict .verdicttext .sub{margin:4px 0 0;color:var(--text2)}
/* Readiness and START */
.statusrow{display:flex;justify-content:space-between;gap:10px;font-size:13px;color:var(--quiet);margin-bottom:6px}
.statusrow b{color:var(--text)}
.checklist .step{grid-template-columns:28px 1fr;padding:10px 0}
.checklist .step .nr{width:24px;height:24px;font-size:12px}
.checklist .step.ok .nr{font-size:0}
.checklist .step b{font-size:14px}
.checklist .step .buttons{margin-top:6px}
.checklist .step .buttons button{min-height:34px;font-size:13px}
.startblock{display:flex;flex-direction:column;gap:12px;margin-top:12px}
.caserow{display:flex;align-items:center;gap:12px;font-size:14px;color:var(--text2)}
.caserow label{white-space:nowrap}
.caserow input{flex:1 1 auto;min-width:0;font-size:17px;font-weight:600}
button.start{min-height:72px;font-size:20px;letter-spacing:.02em;border-radius:12px}
.startblock .stop{min-height:48px}
#s4t{font-size:13px;color:var(--quiet)}
.loadsummary dl{display:grid;grid-template-columns:auto minmax(0,1fr);gap:6px 14px;margin:0;font-size:14px}
.loadsummary dt{color:var(--quiet)}
.loadsummary dd{margin:0;font-family:ui-monospace,"Cascadia Mono",Consolas,monospace;font-size:13px;overflow-wrap:anywhere}
/* Grid below the stage */
.pgrid{display:grid;grid-template-columns:minmax(0,1fr) minmax(320px,440px);gap:0 20px}
.pgrid2{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:0 20px}
@media (max-width:1000px){.pgrid,.pgrid2{grid-template-columns:1fr}}
.details{display:grid;grid-template-columns:auto 1fr;gap:4px 14px;margin:0}
.details dt{color:var(--quiet)}
.details dd{margin:0;text-align:right}
.details dd i{color:var(--quiet);font-style:normal;font-size:12px;margin-left:6px}
.details .group{grid-column:1/-1;color:var(--text);font-size:12px;font-weight:650;letter-spacing:.08em;text-transform:uppercase;
margin-top:10px;padding-bottom:4px;border-bottom:1px solid var(--border)}
.details dd input:not([type=checkbox]){width:130px;text-align:right;min-height:34px}
#cardPresses .scroll{max-height:560px}
tr.sel td{background:var(--navActive)}
tbody tr{cursor:pointer}
tbody tr:hover td{background:var(--bg2)}
td .chip,td button{min-height:32px;padding:0 10px;font-size:13px}
#trend,#hist,#corr{width:100%;height:240px;display:block}
#trend,#corr{cursor:pointer}
#cmp{width:100%;height:260px;display:block}
.bar{height:8px;border-radius:6px;background:var(--bg2);border:1px solid var(--border);overflow:hidden;margin-top:8px}
.bar > div{height:100%;background:var(--accent2)}
.form{display:flex;flex-wrap:wrap;gap:8px;align-items:center;margin-top:10px}
.form input[type=text]{flex:1 1 180px;min-width:0}
.clscount{margin-top:10px}
.loadgrid{display:grid;grid-template-columns:repeat(auto-fill,minmax(220px,1fr));gap:10px 20px;margin-top:12px}
.loadfield{display:flex;flex-direction:column;gap:4px;font-size:13px;color:var(--quiet)}
.loadfield input,.loadfield select{width:100%}
#chText{width:100%;margin-top:10px;font-family:ui-monospace,monospace;font-size:12px}
td.differs{color:var(--warn)}
.axisgrid{display:grid;grid-template-columns:auto 96px 90px 90px 110px;gap:8px;align-items:center;margin-top:14px}
.axisgrid b{font-size:12px;font-weight:600;color:var(--quiet)}
.axisgrid>span{color:var(--text2);font-size:14px;white-space:nowrap}
.axisgrid input,.axisgrid select{width:100%;min-width:0}
.axisgrid input:disabled{opacity:.45}
#axesOpen.adjusted{border-color:var(--accent2);color:var(--accent)}
/* Range: only in the companion (body.companion), for the phone */
body:not(.companion) .onlyCompanion{display:none!important}
.rggrid{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);gap:20px;align-items:start}
@media (max-width:900px){.rggrid{grid-template-columns:minmax(0,1fr)}}
.rggrid .card{margin-top:0}
.rgnr{font-size:22px;font-weight:700;color:var(--text)}
#rgCurve{width:100%;height:170px;display:block;margin-top:12px}
.rgfields{display:grid;grid-template-columns:auto minmax(0,1fr);gap:10px 12px;align-items:center;margin-top:14px}
.rgfields input{width:100%;min-height:48px;font-size:18px}
#rgV{font-size:28px;font-weight:700;text-align:right}
.rgflyer{width:100%;min-height:48px;margin-top:10px}
.rgflyer[aria-pressed="true"]{background:var(--clsC);color:var(--clsCText);border-color:var(--clsCBorder)}
.rgnav{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-top:12px}
.rgnav button{min-height:56px;font-size:18px}
#rgGroupTable input{width:100%;min-width:60px}
#rgGroupTable td{vertical-align:middle}
/* Settings; developer mode: .onlyDev only with body.dev */
body:not(.dev) .onlyDev{display:none!important}
.pgroups{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:18px 28px}
.pgr .caption{margin-bottom:10px}
.pfield{display:grid;grid-template-columns:minmax(0,1fr) 96px 40px;gap:8px 10px;align-items:center}
.pfield input[type=number],.pfield select{width:100%;min-width:0}
.pfield span{color:var(--quiet);font-size:13px;white-space:nowrap}
.linkcard{display:flex;flex-wrap:wrap;gap:16px;align-items:center;justify-content:space-between}
.linkcard p{margin:4px 0 0;color:var(--text2);max-width:640px}
.batchshort{display:flex;flex-direction:column;gap:6px;margin-top:10px}
.batchshort button{text-align:left;display:flex;justify-content:space-between;gap:12px;min-height:48px}
.batchshort button span{color:var(--quiet);font-weight:500}
</style></head><body>
<div class="banner offline" id="offlineBanner" role="alert" hidden>No connection to the Pico – commands are locked, the page reconnects automatically.</div>
<div class="banner sim" id="simBanner" hidden>SIMULATION active – the force is calculated, not measured
  <button class="sends" id="simOff">End simulation</button></div>
<header class="topbar"><div class="inner">
  <a class="brand" href="#seating"><svg width="30" height="30" viewBox="0 0 28 28" aria-hidden="true"><path d="M7.6 2.5H20.8L26 7.75V25.5H2V8.07zM8.9 6.85L6.55 9.28V21.7H21.5V9.28L19.1 6.85z" fill="currentColor" fill-rule="evenodd"/><path d="M11.9 6.85h4.3v8.45h-4.3zM8.15 18.7h11.8v3h-11.8z" class="red"/></svg>
    <span>OpenSmart<em>Press</em></span></a>
  <nav class="main" aria-label="Main navigation">
    <a class="onlyCompanion" href="#range" data-page="range">Range</a>
    <a href="#seating" data-page="seating">Seating</a>
    <a href="#analysis" data-page="analysis">Analysis</a>
    <a href="#settings" data-page="settings">Settings</a>
  </nav>
  <div class="right">
    <button class="batchpick" id="batchButton" title="Choose or create a batch"><span>Batch</span><b id="batchName">–</b></button>
    <div class="status" id="status">connecting …</div>
    <button class="icon" id="themeButton" title="Light / dark" aria-label="Toggle light / dark"><svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="4" stroke="currentColor" stroke-width="1.8" fill="none"/><path d="M12 2v2M12 20v2M2 12h2M20 12h2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/></svg></button>
    <div class="langpick" title="Language / Sprache"><button data-l="de">DE</button><button data-l="en">EN</button></div>
    <a class="chip" href="https://github.com/EggCe/OpenSmartPress/blob/main/help.md#pressing" data-href-de="https://github.com/EggCe/OpenSmartPress/blob/main/help.de.md#pressen" target="_blank" rel="noopener">Help</a>
  </div>
</div></header>
<main id="top">

<!-- ======================= Seating ======================= -->
<section class="page" id="pageSeating" data-page="seating">
<div class="stage">
  <div class="card plotcard">
    <div class="plotheadrow">
      <div><h1 class="title" style="margin:0">Seating curve</h1>
        <div class="sub" id="mouse">Click: select cartridge · wheel: zoom (Shift: path only) · drag: pan · double-click: all</div></div>
      <div class="live">
        <div><div class="caption">Force</div><div class="big" id="lvForce">–</div></div>
        <div><div class="caption">Position</div><div class="big"><span id="lvPos">–</span><i>mm</i></div></div>
      </div>
    </div>
    <div class="tools">
      <label>Path <select id="xMode"><option value="contact">from contact</option><option value="end">from die end point</option></select></label>
      <label>Unit <select id="unit"><option value="N">N</option><option value="kg">kg</option><option value="lbs">lbs</option></select></label>
      <label>Show <select id="showCount"><option value="0">all</option><option value="10">last 10</option>
        <option value="25">last 25</option><option value="50">last 50</option></select></label>
      <label><input type="checkbox" id="showAborted"> Aborts</label>
      <label><input type="checkbox" id="zoomContact" checked> Zoom from contact</label>
      <button id="axesOpen" title="Set range and grid of the axes (auto or fixed)">Axes …</button>
    </div>
    <div class="plotarea" id="plotfl"><canvas id="plot"></canvas>
      <div class="brief" id="brief" hidden title="Click: collapse/expand"></div></div>
    <div class="sub legend"><span class="swatch" style="background:var(--accent)"></span>Cartridges ·
      <span class="swatch" style="background:var(--bright)"></span>Selection with plateau line (neck tension window shaded), ● max. seating force, ▲ breakaway force, ✕ largest
    force drop · <span class="swatch" style="background:rgb(var(--warnRgb))"></span>Suspected crack / running cartridge ·
      <span class="swatch" style="background:rgb(var(--errorRgb))"></span>Aborted</div>
  </div>

  <aside class="controls">
    <div class="card result" id="verdict" hidden title="Result of the last cartridge according to the limits under “Sorting”">
      <div class="verdict"><div class="cls" id="verdictClass">–</div><div class="verdicttext"><div id="verdictText"></div><div class="sub" id="verdictBatch"></div></div></div>
    </div>
    <div class="card">
      <div class="statusrow"><span id="lvState">–</span></div>
      <div class="checklist">
        <div class="step" id="s1"><div class="nr">1</div><div>
          <b>Die tared</b>
          <div class="sub" id="s1t">–</div>
          <div class="buttons"><button data-c="t" title="Averages about 2 s and sets the value as zero point – die inserted, no cartridge">Tare</button></div></div></div>
        <div class="step" id="s2"><div class="nr">2</div><div>
          <b>Stroke calibrated</b>
          <div class="sub" id="s2t">–</div>
          <div class="buttons"><button class="sends" id="strokeCal" title="Moves slowly onto the die, stores the end point (path 0) and moves back">Calibrate stroke</button></div></div></div>
        <div class="step" id="s3"><div class="nr">3</div><div>
          <b>Batch chosen</b>
          <div class="sub" id="s3t">–</div>
          <div class="buttons"><button id="toBatches">Choose batch …</button></div></div></div>
      </div>
      <div class="startblock" id="s4">
        <div class="caserow" title="Assigned to the next valid cartridge and then counted up (e.g. 07 → 08). Empty = no case numbers.">
          <label for="nextCase">Next case no.</label><input type="text" id="nextCase" maxlength="12" placeholder="empty = off"></div>
        <button class="primary start sends" id="start" disabled>START</button>
        <div id="s4t">–</div>
        <button class="stop" data-c="x" title="Esc key">STOP</button>
      </div>
    </div>
    <div class="card loadsummary">
      <div class="plothead"><div class="title">Load data</div><a href="#cardLoadData">Edit</a></div>
      <dl id="loadSummary"><dt>–</dt><dd></dd></dl>
    </div>
  </aside>
</div>

<div class="pgrid" id="cardPress">
  <div class="card" id="cardPresses"><div class="title">Cartridges</div><div class="scroll"><table id="tab"></table></div></div>
  <div class="card">
    <div class="plothead"><div class="title" id="detTitle">Round</div><div class="sub" id="detSub"></div></div>
    <dl class="details" id="details"><dt>No cartridge selected yet.</dt><dd></dd></dl>
  </div>
</div>
</section>

<!-- ======================= Analysis ======================= -->
<section class="page" id="pageAnalysis" data-page="analysis">
<div class="pagehead">
  <div><div class="sub" id="analysisSub"></div><h1 id="analysisTitle">Analysis</h1><div class="mono" id="analysisLoad"></div></div>
  <div class="buttons" style="margin:0"><button id="anCsv">Analysis as CSV</button></div>
</div>

<div class="pgrid2" id="cardSorting">
  <div class="card">
    <div class="plothead"><div class="title">Sorting</div><div class="sub extrastate"></div></div>
    <div class="settinggrid">
      <label for="soMetric">Sort by</label><select id="soMetric"></select>
      <label for="soMode">Reference</label><select id="soMode"><option value="rel">Median of the batch</option><option value="abs">fixed target value</option></select>
      <label for="soTarget">Target value [<span id="soUnit">N</span>]</label><input type="number" id="soTarget" step="any">
      <label for="soA">Class A: deviation up to ± [%]</label><input type="number" id="soA" min="0" max="50" step="0.1">
      <label for="soB">Class B: deviation up to ± [%]</label><input type="number" id="soB" min="0" max="50" step="0.1">
      <label for="soBeep">Sound on reject or abort</label><input type="checkbox" id="soBeep">
    </div>
    <div class="sub" id="soInfo"></div>
    <div class="clscount" id="soCounts"></div>
    <div class="sub">The limits apply to the whole batch and are stored on the Pico. A suspected crack always counts as reject.</div>
  </div>
  <div class="card">
    <div class="plothead"><div class="title">Distribution</div><div class="sub" id="histSub"></div></div>
    <canvas id="hist"></canvas>
  </div>
</div>

<div class="pgrid2" id="cardStrings">
  <div class="card">
    <div class="plothead"><div class="title">Is sorting worth it?</div>
      <label>Indicator <select id="corrMetric"></select></label></div>
    <div class="toolbar"><label>MV in <select id="vUnit"><option value="m/s">m/s</option><option value="fps">fps</option></select></label>
      <button id="chronoOpen" title="Read a chronograph CSV file and assign the shots to the cartridges">Import chronograph …</button></div>
    <div class="sub" id="corrSub"></div>
    <canvas id="corr"></canvas>
  </div>
  <div class="card">
    <div class="plothead"><div class="title">Strings</div>
      <label>Rounds per string <input type="number" id="stringSize" min="2" max="100" step="1" style="width:76px"></label></div>
    <div class="sub">Sorting value per string (e.g. 10 or 20 shots of a relay), with MV once velocities are entered.</div>
    <div class="scroll" id="strings"></div>
  </div>
</div>

<div class="card" id="cardTrend">
  <div class="plothead"><div class="title">Trend over the cartridges</div>
    <label>Indicator <select id="trendMetric"></select></label></div>
  <div class="sub" id="trendSub">Mean (line) and ±3σ (dashed) of the valid cartridges · click: select cartridge</div>
  <canvas id="trend"></canvas>
</div>

<div class="card" id="cardStatistics"><div class="title">Batch statistics</div><div class="sub" id="statSub"></div><div class="scroll" id="stat"></div></div>

<div class="card" id="cardLoadData">
  <div class="plothead"><div class="title">Load data of the batch</div><div class="sub extrastate"></div></div>
  <div class="sub">Belong to the active batch, are stored on the Pico and appear in the JSON export and in “Analysis as CSV”.</div>
  <div class="sub warn" id="loadWarn"></div>
  <div class="loadgrid" id="loadGrid"></div>
</div>

<div class="card" id="cardComparison">
  <div class="plothead"><div class="title">Compare batches</div><div class="sub" id="cmpSub"></div></div>
  <div class="form"><label>Compare active batch with <select id="cmpSelect"></select></label><button id="cmpLoad">Load</button></div>
  <div class="pgrid2" style="margin-top:12px">
    <div><canvas id="cmp"></canvas><div class="sub legend" id="cmpLegend"></div></div>
    <div class="scroll" id="cmpTable"></div>
  </div>
  <div class="scroll" id="cmpLoadData"></div>
</div>

<div class="card" id="batches">
  <div class="plothead"><div class="title">Batches</div><div class="sub" id="storageText"></div></div>
  <div class="bar"><div id="storageBar" style="width:0"></div></div>
  <div class="form">
    <input type="text" id="newName" maxlength="47" placeholder="Name of the new batch, e.g. .308 Win 175 gr / 2026-11-26">
    <input type="text" id="newNote" maxlength="95" placeholder="Note (optional)">
    <button class="primary sends" id="newBatch">Create new batch</button>
    <button class="sends" id="closeBatch">Close active batch</button>
    <button class="sends" id="importBatch" title="Load a saved batch (.wza) back onto the Pico">Import batch archive …</button>
    <input type="file" id="importFile" accept=".wza" hidden>
    <button class="sends" id="extraImport" title="Take notes, MV and remarks from the range (companion file) into their batch">Import additional data …</button>
    <input type="file" id="extraFile" accept=".json,application/json" hidden>
  </div>
  <div class="sub">Storage full? Save a batch losslessly to the PC with “Archive”, then delete it – bring it back later via import.</div>
  <div class="scroll"><table id="batchList"></table></div>
</div>
</section>

<!-- ======================= Range (only in the companion) ======================= -->
<section class="page onlyCompanion" id="pageRange" data-page="range">
<div class="rggrid">
  <div class="card" id="rgCartridge">
    <div class="verdict"><div class="cls" id="rgClass">–</div>
      <div class="verdicttext"><div class="caption" id="rgPosition">–</div><div class="rgnr" id="rgNumber">–</div><div id="rgValue"></div></div></div>
    <canvas id="rgCurve"></canvas>
    <div class="rgfields">
      <label for="rgV" id="rgVLabel">MV</label><input id="rgV" data-f="v" inputmode="decimal" autocomplete="off" enterkeyhint="next">
      <label for="rgRemark">Remark</label><input id="rgRemark" data-f="b" maxlength="60" autocomplete="off">
    </div>
    <button class="rgflyer" id="rgFlyer" aria-pressed="false" title="Shot landed away from the group">Flyer</button>
    <div class="rgnav"><button id="rgPrev">◀ Back</button><button class="primary" id="rgNext">Next ▶</button></div>
    <div class="toolbar" style="margin-top:12px">
      <label>Order <select id="rgOrder"><option value="nr">Cartridge number</option><option value="h">Case number</option>
        <option value="class">Class (A first)</option></select></label>
      <label><input type="checkbox" id="rgPending"> only without MV</label>
    </div>
  </div>
  <div>
    <div class="card" id="rgSpeed">
      <div class="plothead"><div class="title">Speed</div><div class="sub extrastate"></div></div>
      <div class="scroll" id="rgStats"></div>
      <div class="buttons"><button id="rgChrono" title="Read a chronograph CSV file and assign the shots to the cartridges">Import chronograph …</button></div>
    </div>
    <div class="card" id="rgData">
      <div class="title">Range</div>
      <div class="loadgrid">
        <label class="loadfield">Date<input type="date" data-s="datum"></label>
        <label class="loadfield">Place<input type="text" data-s="ort" maxlength="40"></label>
        <label class="loadfield">Rifle<input type="text" data-s="waffe" maxlength="40"></label>
        <label class="loadfield">Distance [m]<input type="number" data-s="dist" min="0" step="1" inputmode="decimal"></label>
        <label class="loadfield">Temperature [°C]<input type="number" data-s="temp" step="0.5" inputmode="decimal"></label>
        <label class="loadfield">Air pressure [hPa]<input type="number" data-s="druck" step="1" inputmode="decimal"></label>
        <label class="loadfield">Wind<input type="text" data-s="wind" maxlength="30" placeholder="e.g. 3 m/s from 9 o'clock"></label>
        <label class="loadfield">Note<input type="text" data-s="notiz" maxlength="120"></label>
      </div>
    </div>
    <div class="card" id="rgGroups">
      <div class="title">Groups</div>
      <div class="sub">Cartridges per group as a list, e.g. 1-5 or 6,7,9. Group size = largest distance between two hits (centre to centre).</div>
      <div class="scroll"><table id="rgGroupTable"></table></div>
      <div class="buttons"><button id="rgGroupNew">Add group</button></div>
    </div>
  </div>
</div>
</section>

<!-- ======================= Settings ======================= -->
<section class="page" id="pageSettings" data-page="settings">
<div class="pagehead"><h1>Settings</h1></div>

<div class="card linkcard" id="cardSetup">
  <div><div class="title" style="margin:0">Setup</div>
    <p>The assistant guides you step by step through WLAN, calibrating the scale, setting up and checking the drive
    and calibrating the stroke – with safety checks before every move.</p><div class="sub" id="setupState"></div></div>
  <div class="buttons" style="margin:0"><a class="button onlyDev" href="/device">Scale &amp; drive</a><a class="button primary" href="/setup">Start setup</a></div>
</div>

<div class="card" id="cardProcedure">
  <div class="title">Seating sequence</div>
  <div class="pgroups">
    <div class="pgr"><div class="caption">Path above the end point</div>
      <div class="pfield">
        <label for="pApproach" title="From this many mm above the end point of the seating die the drive moves at seating speed – choose just above the bullet tip">Seat from</label>
        <input type="number" id="pApproach" min="0" max="45" step="0.1"><span>mm</span>
        <label for="pCalReturn" title="After stroke calibration move back this far above the end point – that becomes the start position (at most the usable stroke). 0 = back to the position before calibrating">Retract after calibration</label>
        <input type="number" id="pCalReturn" min="0" max="45" step="0.5"><span>mm</span>
        <label for="pCompl" title="The frame springs back under the seating force. With this value the press head travels deeper by compliance × (seating force − force during calibration), so every cartridge is seated down to the die end point; a die stop ends seating. Value from the stiffness test. 0 = off">Compliance compensation</label>
        <input type="number" id="pCompl" min="0" max="50" step="0.001"><span>µm/N</span>
        <label for="pDieStop" title="For dies whose cap ends the seating mechanically: press until the die stop is detected instead of stopping at the calculated end point (up to 0.5 mm further). Without a detected stop the cartridge is marked “Not seated”. Needs the compliance compensation">Seat until the die stop</label>
        <select id="pDieStop"><option value="0">Off</option><option value="1">On</option></select><span></span>
        <label for="pStopForce" title="Only with “Seat until the die stop”: after the stop is detected the force rises by this much more, so that the cap really sits on the die. Max. force still stops the move">Press on at the stop</label>
        <input type="number" id="pStopForce" min="0" step="any"><span class="forceunit">N</span>
      </div></div>
    <div class="pgr"><div class="caption">Speed</div>
      <div class="pfield">
        <label for="pVapproach" title="From the start position to “Seat from”">Rapid to the cartridge</label>
        <input type="number" id="pVapproach" min="0.1" max="50" step="0.1"><span>mm/s</span>
        <label for="pVpress" title="From “Seat from” to the calibrated end point (recorded)">Seating speed</label>
        <input type="number" id="pVpress" min="0.01" max="20" step="0.01"><span>mm/s</span>
        <label for="pVreturn" title="Back to the start position after seating">Return</label>
        <input type="number" id="pVreturn" min="0.1" max="50" step="0.1"><span>mm/s</span>
      </div></div>
    <div class="pgr"><div class="caption">Force and time</div>
      <div class="pfield">
        <label for="pContact" title="Load change from which a contact is detected when calibrating and seating">Contact at</label>
        <input type="number" id="pContact" min="0" step="any"><span class="forceunit">N</span>
        <label for="pFmax" title="The motor stops immediately at this force (seating, calibration, moves). At most the rated load.">Max. force</label>
        <input type="number" id="pFmax" min="0" step="any"><span class="forceunit">N</span>
        <label for="pHold" title="The press head stays this long at the end point (also recorded)">Hold time</label>
        <input type="number" id="pHold" min="0" max="60000" step="100"><span>ms</span>
      </div></div>
  </div>
  <div class="buttons"><button class="sends" id="pApply" disabled title="Send changed values to the Pico (Enter key)">Apply</button>
    <button id="pDiscard" disabled title="Reset changed values">Discard</button>
    <button class="primary sends" id="pSave" title="Apply changed values and save all settings permanently (command s)">Save to flash</button></div>
  <div class="sub" id="pInfo">&nbsp;</div>
</div>

<div class="grid2">
<div class="card" id="cardAnalysis">
  <div class="title">Analysis</div>
  <div class="settinggrid">
    <label>Neck tension window from [% of seating depth]</label><input type="number" id="anFrom" min="0" max="95" step="5">
    <label>Neck tension window to [% of seating depth]</label><input type="number" id="anTo" min="5" max="100" step="5">
    <label>Exclude end stop [mm before end point]</label><input type="number" id="anEnd" min="0" max="5" step="0.05">
    <label>Path windows [mm from contact, separated by ;]</label><input type="text" id="anWindows" style="width:130px">
    <label>Suspected crack from force drop [%]</label><input type="number" id="anDrop" min="0.5" max="50" step="0.5">
    <label>… within [mm]</label><input type="number" id="anDropWindow" min="0.01" max="1" step="0.01">
    <label title="Powder compression: after the neck tension window the force rises by more than this share above the extended plateau line up to the end">Compression from rise above the plateau line [%]</label><input type="number" id="anCompression" min="1" max="100" step="1">
    <label title="How far frame, die and load cell yield per newton. To measure: press against a rigid block without a cartridge, compliance = 1000 / plateau slope [N/mm]. 0 = off">Frame compliance [µm/N] (0 = off)</label><input type="number" id="anCompliance" min="0" max="50" step="0.001">
    <label for="complOn" title="Subtract the deformation of frame, spindle, die and load cell from the path (path minus deflection at the measured force) – curves and paths then show only the cartridge">Subtract compliance</label><input type="checkbox" id="complOn">
  </div>
  <div class="sub" id="complInfo"></div>
  <div class="buttons"><button id="anDefaults">Defaults</button>
    <button id="complLoad" title="Load the stiffness test CSV (Scale &amp; drive → Test stiffness …)">Load stiffness CSV …</button>
    <input type="file" id="complFile" accept=".csv,text/csv" hidden></div>
  <div class="sub">Seating depth = contact to end point minus end stop. The settings apply to all cartridges and are stored in this browser.</div>
</div>

<div>
<div class="card" id="cardDisplay">
  <div class="title">Appearance</div>
  <div class="settinggrid">
    <label>Colour scheme</label><div class="themepick" id="themeChoice"><button data-t="">System</button><button data-t="light">Light</button><button data-t="dark">Dark</button></div>
    <label>Language</label><div class="langpick"><button data-l="de">DE</button><button data-l="en">EN</button></div>
    <label for="unitSetting" title="Unit of the forces in the seating curve, statistics, trend and CSV export">Force unit</label>
    <div><select id="unitSetting"><option value="N">N</option><option value="kg">kg</option><option value="lbs">lbs</option></select></div>
  </div>
  <div class="sub">Applies to this browser.</div>
</div>

<div class="card onlyDev" id="cardSimulation">
  <div class="title">Simulation</div>
  <div class="toolbar">
    <label title="Without motor: the force is calculated from the position"><input type="checkbox" id="sim"> Simulation without motor</label>
    <button id="simOpen" title="Speed, path, force, die distance of the simulation">Parameters …</button>
  </div>
  <div class="sub">For practising without a motor. Saved cartridges are marked as simulated; after a restart the simulation is off.</div>
</div>

<div class="card linkcard" id="cardWifi">
  <div><div class="title" style="margin:0">WLAN</div><p>Network, password and device name.</p></div>
  <a class="button" href="/wifi">Set up Wi-Fi</a>
</div>

<div class="card" id="cardFirmware">
  <div class="title">Firmware</div>
  <div>Installed: <b id="fwVersion">–</b></div>
  <div class="sub">New versions are available as a UF2 file under
    <a href="https://github.com/EggCe/OpenSmartPress/releases" target="_blank" rel="noopener">GitHub releases</a>. Flash via USB with the BOOTSEL button held, see
    <a href="https://github.com/EggCe/OpenSmartPress/blob/main/help.md#updating-the-firmware" data-href-de="https://github.com/EggCe/OpenSmartPress/blob/main/help.de.md#firmware-aktualisieren" target="_blank" rel="noopener">Help</a>.</div>
</div>

<div class="card" id="cardDeveloper">
  <div class="title">Developer mode</div>
  <label><input type="checkbox" id="devMode"> Developer mode</label>
  <div class="sub">Additionally shows simulation, the Scale &amp; drive page (live scale, noise tests, jog mode, stiffness) and
    the log with command line. Applies to this browser.</div>
</div>
</div>
</div>

<div class="card onlyDev" id="cardLog">
  <div class="title">Log</div>
  <pre id="log"></pre>
  <div style="display:flex;gap:8px;margin-top:10px">
    <input type="text" id="command" style="flex:1;min-width:0" placeholder="Command, e.g. mp · sit · pr">
    <button id="send">Send</button>
  </div>
</div>
</section>

<dialog id="simDlg">
  <div class="title">Simulation</div>
  <div class="sub">Force model without a motor: virtual die, a random peak force between “from” and “to” per cartridge. The
    values apply until the Pico restarts; this browser remembers them and sends them again when the simulation is
    switched on.</div>
  <div class="settinggrid" style="margin-top:14px">
    <label>Seating speed [mm/s]</label><input type="number" id="sVpress" min="0.01" max="20" step="0.05">
    <label>Die distance (stroke to the die) [mm]</label><input type="number" id="sTool" min="1" max="45" step="0.5">
    <label>Seating path (bullet) [mm]</label><input type="number" id="sPath" min="0.1" max="45" step="0.1">
    <label>Peak force from [kg]</label><input type="number" id="sFmin" min="0.1" max="50" step="0.5">
    <label>Peak force to [kg]</label><input type="number" id="sFmax" min="0.1" max="50" step="0.5">
    <label>Noise ± [g]</label><input type="number" id="sNoise" min="0" max="2000" step="5">
    <label>Crack rate [% of cartridges]</label><input type="number" id="sCrack" min="0" max="100" step="1">
    <label>Breakaway peak [% of peak force]</label><input type="number" id="sPeak" min="0" max="50" step="1">
  </div>
  <div class="sub" id="simInfo" style="margin-top:10px"></div>
  <div class="buttons"><button class="primary" id="simApply">Apply</button>
    <button id="simDefaults">Defaults</button><button id="simClose">Close</button></div>
  <div class="sub">A changed die distance resets the virtual die: calibrate the stroke afterwards. “Seat from” and hold time are
    under “Seating sequence”.</div>
</dialog>
<dialog id="axesDlg">
  <div class="title">Axes</div>
  <div class="sub">Auto fits the range to the curves shown, Fixed uses “from” and “to”. The grid is the spacing of the grid
    lines. Changes apply immediately; this browser remembers them.</div>
  <div class="axisgrid">
    <span></span><b>Axis range</b><b>from</b><b>to</b><b>Grid</b>
    <span>Path [mm]</span>
    <select id="axMode"><option value="auto">Auto</option><option value="fixed">Fixed</option></select>
    <input type="text" inputmode="decimal" id="axFrom"><input type="text" inputmode="decimal" id="axTo">
    <select id="axGrid"></select>
    <span>Force [<span class="forceunit">N</span>]</span>
    <select id="ayMode"><option value="auto">Auto</option><option value="fixed">Fixed</option></select>
    <input type="text" inputmode="decimal" id="ayFrom"><input type="text" inputmode="decimal" id="ayTo">
    <select id="ayGrid"></select>
  </div>
  <div class="sub" id="axesInfo">&nbsp;</div>
  <div class="buttons"><button id="axesAuto">All to auto</button>
    <button class="primary" id="axesClose">Close</button></div>
  <div class="sub">The fixed path range applies per path reference (from contact / from die end point). Wheel and drag still
    zoom, a double-click returns to these settings.</div>
</dialog>
<dialog id="batchDlg">
  <div class="title">Choose batch</div>
  <div class="sub">Every cartridge is saved immediately in the active batch.</div>
  <div class="form">
    <input type="text" id="dlgName" maxlength="47" placeholder="Name of the new batch">
    <input type="text" id="dlgNote" maxlength="95" placeholder="Note (optional)">
    <button class="primary sends" id="dlgNew">Create</button>
  </div>
  <div class="sub" style="margin-top:14px">… or open an existing one:</div>
  <div class="batchshort" id="dlgList"></div>
  <div class="buttons"><button id="dlgAll">Manage all batches</button><button id="dlgClose">Close</button></div>
</dialog>
<dialog id="chronoDlg">
  <div class="title">Import chronograph</div>
  <div class="sub">Choose the chronograph CSV file (e.g. Garmin Xero, LabRadar) or paste the text. The shots are assigned in
    order to the valid cartridges – so shoot in the order they were seated. A line without velocity skips a
    cartridge.</div>
  <div class="form"><input type="file" id="chFile" accept=".csv,.txt,text/csv,text/plain"></div>
  <textarea id="chText" rows="6" placeholder="… or paste CSV text here"></textarea>
  <div class="settinggrid" style="margin-top:10px">
    <label for="chColumn">Column with the velocity</label><select id="chColumn"></select>
    <label for="chUnit">Unit in the file</label><select id="chUnit"><option value="m/s">m/s</option><option value="fps">fps</option></select>
    <label for="chFrom">First shot belongs to cartridge no.</label><input type="number" id="chFrom" min="1" step="1">
    <label for="chOverwrite">Overwrite existing values</label><input type="checkbox" id="chOverwrite" checked>
  </div>
  <div class="sub" id="chInfo">&nbsp;</div>
  <div class="buttons"><button class="primary" id="chOk" disabled>Apply</button><button id="chClose">Cancel</button></div>
</dialog>
<dialog id="renameDlg">
  <div class="title">Rename batch</div>
  <div class="settinggrid" style="margin-top:10px">
    <label for="renameName">Name</label><input type="text" id="renameName" maxlength="47">
    <label for="renameNote">Note</label><input type="text" id="renameNote" maxlength="95">
  </div>
  <div class="buttons"><button class="primary sends" id="renameOk">Save</button><button id="renameClose">Cancel</button></div>
</dialog>
<dialog id="ziDlg">
  <div class="title">Import additional data</div>
  <div class="sub" id="ziSub"></div>
  <div class="scroll" id="ziConflicts"></div>
  <div id="ziChoice" style="margin-top:10px">
    <div class="sub">On conflicts (changed differently on the Pico and in the file):</div>
    <label><input type="radio" name="ziChoice" id="ziFile" checked> Use the values from the file</label><br>
    <label><input type="radio" name="ziChoice" id="ziPico"> Keep the Pico's values</label>
  </div>
  <div class="buttons"><button class="primary sends" id="ziOk">Apply</button><button id="ziClose">Cancel</button></div>
</dialog>
</main>
<div class="stopbar" id="stopBar" hidden><span id="stopText">Drive moving</span>
  <button class="stop" data-c="x" title="Esc key">STOP</button></div>
<div class="notices" id="notices" role="status" aria-live="polite"></div>
<script>
"use strict";
const $=id=>document.getElementById(id);
const FORCE_STEP=0.02;
const REASONS=["-","End point reached","Contact","Max. force","Alarm from driver","STOP push-button","Stop command","no readings","no contact","Sensor fault","Die stop reached"];
const STATUS=["completed","Aborted","Force during rapid traverse","Deleted","Not seated"];   // index = PressStatus (src/batches.h)
const PRESS_DELETED=3;                                        // tombstone in the index (src/batches.h)   // 0 = finished without abort (says nothing about good/bad)
let S=null,online=false,ln=null,logRest="",offlineSince=Date.now();
let batchId=-1,batchCount=0,loadToken=0,fetching=false,batchName="";
let presses=new Map();               // nr -> {k,x,y,a}  (a = analysis)
let selected=0,hiddenPresses=new Set();
let live={id:-1,n:0,s:0,d:0,y:[],running:0};
let view=null,geo=null,trendGeo=null,redraw=true;
let raw={id:-1,n:0,gap:false,parts:[],finished:false,end:false},rawFetching=false;

const fmt=(v,d)=>(v===null||v===undefined||!isFinite(v))?"–":v.toLocaleString(LOC(),{minimumFractionDigits:Math.max(0,d),maximumFractionDigits:Math.max(0,d)});
const timeText=z=>z?new Date(z*1000).toLocaleString(LOC(),{dateStyle:"short",timeStyle:"medium"}):"–";
// CSV for Excel: German with ; and decimal comma, English with , and decimal point
const csvSep=()=>LANG==="en"?",":";";
const csvNum=(v,d)=>isFinite(v)?(s=>LANG==="en"?s:s.replace(".",","))(Number(v).toFixed(Math.max(0,d))):"";
const csvRow=a=>a.map(v=>{v=String(v);return v.includes(csvSep())||/["\r\n]/.test(v)?'"'+v.replace(/"/g,'""')+'"':v;}).join(csvSep());
const esc=s=>String(s).replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;","\"":"&quot;"}[c]));
const lsRead=(k,s)=>{try{const v=localStorage.getItem(k);return v===null?s:JSON.parse(v);}catch(e){return s;}};
const lsWrite=(k,v)=>{try{localStorage.setItem(k,JSON.stringify(v));}catch(e){}};

// ---------- Force unit: stored and transferred in N ----------
const UNITS={N:{f:1,d:1,n:"N"},kg:{f:1/9.80665,d:2,n:"kg"},lbs:{f:1/4.4482216152605,d:1,n:"lbs"}};
let E=UNITS[lsRead("osp_unit","N")]||UNITS.N;
$("unit").value=E.n;
const toUnit=vN=>(vN===null||vN===undefined)?NaN:vN*E.f;              // N -> display unit
const forceText=(vN,more)=>fmt(toUnit(vN),E.d+(more||0))+" "+E.n;      // formatted force with unit
$("xMode").value=lsRead("osp_xmode","contact");

// ---------- Analysis settings ----------
const ANALYSIS_DEFAULTS={from:20,to:80,end:0.2,windows:"1;2;3;4",drop:5,dropWindow:0.05,compression:5,compliance:0};
let ANALYSIS=Object.assign({},ANALYSIS_DEFAULTS,lsRead("osp_analysis",{}));
const ANALYSIS_FIELDS={anFrom:"from",anTo:"to",anEnd:"end",anWindows:"windows",anDrop:"drop",anDropWindow:"dropWindow",anCompression:"compression",anCompliance:"compliance"};
function showAnalysisSettings(){for(const [id,k] of Object.entries(ANALYSIS_FIELDS))$(id).value=ANALYSIS[k];}
function windowList(){
  return String(ANALYSIS.windows).split(/[;\s]+/).map(v=>parseFloat(v.replace(",","."))).filter(v=>isFinite(v)&&v>=0).slice(0,8);
}
function applyAnalysisSettings(){
  for(const [id,k] of Object.entries(ANALYSIS_FIELDS)){
    const el=$(id);
    if(k==="windows"){ANALYSIS[k]=el.value;continue;}
    const v=parseFloat(String(el.value).replace(",","."));
    if(isFinite(v))ANALYSIS[k]=v;
  }
  if(!(ANALYSIS.to>ANALYSIS.from)){ANALYSIS.from=ANALYSIS_DEFAULTS.from;ANALYSIS.to=ANALYSIS_DEFAULTS.to;}
  lsWrite("osp_analysis",ANALYSIS);
  analyseAll();
}
for(const id of Object.keys(ANALYSIS_FIELDS))$(id).onchange=applyAnalysisSettings;
$("anDefaults").onclick=()=>{ANALYSIS=Object.assign({},ANALYSIS_DEFAULTS);showAnalysisSettings();applyAnalysisSettings();};
showAnalysisSettings();

const toNum=s=>parseFloat(String(s).replace(",","."));
const inputNum=(v,d)=>isFinite(v)?Number(v).toLocaleString(LOC(),{useGrouping:false,maximumFractionDigits:d}):"";   // value for an input field
function median(v){const s=Float64Array.from(v).sort(),n=s.length;return n?(n%2?s[(n-1)/2]:(s[n/2-1]+s[n/2])/2):NaN;}
const finite=v=>v!==undefined&&v!==null&&isFinite(v);
const FPS_PER_MS=3.280839895;

// ---------- Extra data of the batch (Pico: /s/<id>/zusatz.json, GET/POST /batch/extra) ----------
// Stored format with German keys: lad: load data · sort: sorting · nh: next case number · ve: display unit of v0 ·
// p: per press number {h case, v v0 [m/s], c measured CBTO [mm], f flyer, b remark}
const EXTRA_MAX=16000;                                        // Pico: BATCH_EXTRA_MAX = 16384
const SORT_DEFAULTS={kw:"pmittel",modus:"rel",soll:null,a:1.5,b:3};
function emptyExtra(){return {v:1,lad:{},sort:Object.assign({},SORT_DEFAULTS),nh:"",ve:"m/s",p:{}};}
function adoptExtra(o){
  const z=emptyExtra();
  if(o&&typeof o==="object"){
    if(o.lad&&typeof o.lad==="object")z.lad=o.lad;
    if(o.sort&&typeof o.sort==="object")Object.assign(z.sort,o.sort);
    if(typeof o.nh==="string")z.nh=o.nh;
    if(o.ve==="fps")z.ve="fps";
    if(o.p&&typeof o.p==="object")z.p=o.p;
    for(const k of Object.keys(o))if(!(k in z))z[k]=o[k];      // keep unknown keys (e.g. from the companion)
  }
  return z;
}
let Z=emptyExtra(),extraBatch=0,extraTimer=null,extraDirty=false;
const pressExtra=nr=>Z.p[nr]||{};
async function loadExtra(id){
  if(extraDirty&&extraBatch&&extraBatch!==id)await sendExtra();   // still save changes of the previous batch
  extraBatch=id;Z=emptyExtra();extraDirty=false;clearTimeout(extraTimer);
  if(id){
    try{const r=await fetch("/batch/extra?id="+id,{cache:"no-store"});
      if(r.ok&&extraBatch===id)Z=adoptExtra(await r.json());}catch(e){}
  }
  if(extraBatch!==id)return;
  showExtraState();showLoadData();showNextCase();fillTrendSelect();refreshViews();
}
function saveExtra(){extraDirty=true;clearTimeout(extraTimer);extraTimer=setTimeout(sendExtra,700);showExtraState();}
async function sendExtra(){
  clearTimeout(extraTimer);
  if(!extraBatch||!extraDirty)return;
  const batch=extraBatch,text=JSON.stringify(Z),bytes=new TextEncoder().encode(text).length;
  if(bytes>EXTRA_MAX){notify(T("Additional data too large ({0} bytes, at most {1}) – shorten remarks or create a new batch.",bytes,EXTRA_MAX),"error");return;}
  if(S&&(S.busy||S.press.running)){extraTimer=setTimeout(sendExtra,1500);return;}   // the Pico only saves at standstill
  try{
    const r=await fetch("/batch/extra?id="+batch,{method:"POST",headers:{"X-OpenSmartPress":"1","Content-Type":"text/plain;charset=utf-8"},body:text});
    if(extraBatch!==batch)return;
    if(r.ok){if(JSON.stringify(Z)===text)extraDirty=false;else extraTimer=setTimeout(sendExtra,300);}
    else extraTimer=setTimeout(sendExtra,r.status===409?1500:5000);
  }catch(e){if(extraBatch===batch)extraTimer=setTimeout(sendExtra,3000);}
  showExtraState();
}
function showExtraState(){
  const t=!extraBatch?"":extraDirty?T("not saved yet …"):window.COMPANION?T("saved in the companion"):T("saved on the Pico");
  document.querySelectorAll(".extrastate").forEach(e=>{e.textContent=t;e.classList.toggle("warn",extraDirty);});
}
// Load data: [key, label, type, placeholder]
function loadFields(){return [
  ["kaliber",T("Cartridge"),"text",T("e.g. 6.5x47 Lapua")],["geschoss",T("Bullet"),"text",T("make, weight, type")],
  ["gLos",T("Bullet lot"),"text",""],["huelse",T("Case"),"text",T("make")],["hLos",T("Case lot"),"text",""],
  ["brennungen",T("Number of firings"),"number",""],["gegluet",T("Annealed since last firing"),"yesno",""],
  ["buchse",T("Neck bushing / expander mandrel"),"text",T("e.g. .289")],["matrize",T("Seating die"),"text",""],
  ["cbto",T("CBTO target [mm]"),"text",""],["pulver",T("Powder"),"text",""],["ladung",T("Charge"),"text",T("e.g. 38.5 gr")],
  ["zuender",T("Primer"),"text",""],["kalibriert",T("Cases sized on"),"date",""],
  ["los",T("Lot size [rounds]"),"number",""],["bem",T("Remark"),"text",""]];}
function buildLoadForm(){
  $("loadGrid").innerHTML=loadFields().map(([k,l,t,ph])=>'<div class="loadfield"><label for="load_'+k+'">'+esc(l)+'</label>'+
    (t==="yesno"?'<select id="load_'+k+'"><option value="">–</option><option value="ja">'+T("yes")+'</option><option value="nein">'+T("no")+'</option></select>':
    '<input id="load_'+k+'" type="'+(t==="number"?"number":t==="date"?"date":"text")+'"'+(t==="number"?' min="0" step="1"':' maxlength="60"')+
    (ph?' placeholder="'+esc(ph)+'"':'')+'>')+'</div>').join("");
  for(const [k] of loadFields())$("load_"+k).onchange=e=>{
    if(!extraBatch)return;
    const v=e.target.value.trim();
    if(v)Z.lad[k]=v;else delete Z.lad[k];
    saveExtra();refreshViews();if(S)showProcedure();
  };
  showLoadData();
}
function showLoadData(){
  for(const [k] of loadFields()){const el=$("load_"+k);if(!el)continue;if(document.activeElement!==el)el.value=Z.lad[k]||"";el.disabled=!extraBatch;}
  $("loadWarn").textContent=extraBatch?"":T("No active batch – load data belong to a batch.");
}
// Next case number: assigned to the next valid press and counted up
function nextCaseNumber(h){const m=/^(.*?)(\d+)(\D*)$/.exec(h);return m?m[1]+String(+m[2]+1).padStart(m[2].length,"0")+m[3]:h;}
function showNextCase(){const el=$("nextCase");if(document.activeElement!==el)el.value=Z.nh||"";el.disabled=!extraBatch;}
$("nextCase").onchange=()=>{if(!extraBatch)return;Z.nh=$("nextCase").value.trim();saveExtra();};
// Beep on reject (AudioContext is only allowed after a user action)
let audio=null;
document.addEventListener("pointerdown",()=>{try{audio=audio||new (window.AudioContext||window.webkitAudioContext)();audio.resume();}catch(e){}},{once:true});
function beep(){
  if(!lsRead("osp_beep",true)||!audio)return;
  try{const t0=audio.currentTime;
    for(let i=0;i<3;i++){const o=audio.createOscillator(),g=audio.createGain(),t=t0+i*0.22;
      o.frequency.value=880;o.connect(g);g.connect(audio.destination);
      g.gain.setValueAtTime(0.25,t);g.gain.setValueAtTime(0,t+0.14);o.start(t);o.stop(t+0.15);}
  }catch(e){}
}
// ---------- Machine compliance (from the stiffness check of the scale page) ----------
// Stored (localStorage osp_compliance): {on, time, source, points:[[path mm, force g], …]} – loading branch only.
// From it the deflection d(F) [mm] over the force [N] is built (d(0) = 0, monotonic, extended beyond the highest
// measured force with the slope of the upper third). Corrected path = path − d(force): what remains is the workpiece.
// The Pico's own values (work, export /batch/export) stay uncorrected.
let COMPL=lsRead("osp_compliance",null),complCurve=null;
function buildComplCurve(){
  complCurve=null;
  if(!COMPL||!Array.isArray(COMPL.points))return;
  const pk=COMPL.points.filter(q=>isFinite(q[0])&&isFinite(q[1])).map(q=>[q[0],q[1]*0.00980665]);   // g -> N
  if(pk.length<3)return;
  const fmax=Math.max(...pk.map(q=>q[1])),limit=Math.max(0.005*fmax,0.2);
  let i0=pk.findIndex(q=>q[1]>limit);                    // first point with force: the contact lies before it
  if(i0<0)return;
  const x0=i0>0?pk[i0-1][0]:pk[0][0]-pk[0][1]/Math.max(pk[1][1]-pk[0][1],1e-9)*(pk[1][0]-pk[0][0]);
  const F=[0],d=[0];
  for(let i=i0;i<pk.length;i++){
    if(!(pk[i][1]>F[F.length-1]))continue;               // force strictly increasing
    F.push(pk[i][1]);d.push(Math.max(d[d.length-1],pk[i][0]-x0));
  }
  if(F.length<3)return;
  // extension: best-fit line d(F) in the upper third of the force
  let n=0,sx=0,sy=0,sxx=0,sxy=0;
  for(let i=0;i<F.length;i++)if(F[i]>=F[F.length-1]*2/3){n++;sx+=F[i];sy+=d[i];sxx+=F[i]*F[i];sxy+=F[i]*d[i];}
  const den=n*sxx-sx*sx;
  let m=n>=2&&den>0?(n*sxy-sx*sy)/den:(d[d.length-1]-d[d.length-2])/(F[F.length-1]-F[F.length-2]);
  if(!(m>=0))m=0;
  complCurve={F:Float64Array.from(F),d:Float64Array.from(d),m,fmax:F[F.length-1]};
}
const complActive=()=>!!(COMPL&&COMPL.on&&complCurve);
// deflection [mm] at force fN [N]
function deflection(fN){
  if(!complCurve||!(fN>0))return 0;
  const F=complCurve.F,d=complCurve.d,n=F.length;
  if(fN>=F[n-1])return d[n-1]+(fN-F[n-1])*complCurve.m;
  let lo=0,hi=n-1;
  while(hi-lo>1){const c=(lo+hi)>>1;if(F[c]<=fN)lo=c;else hi=c;}
  return d[lo]+(d[hi]-d[lo])*(fN-F[lo])/(F[hi]-F[lo]);
}
// corrected paths of a curve; stays non-decreasing (at the die stop the curve becomes vertical instead of running back)
function correctedPath(x,y){
  const o=new Float32Array(x.length);
  let f=0,mx=-Infinity;
  for(let i=0;i<x.length;i++){if(isFinite(y[i]))f=y[i];mx=Math.max(mx,x[i]-deflection(f));o[i]=mx;}
  return o;
}
// apply the correction to a press (originals in k0, xo, rxo)
function applyCompl(p){
  if(!p.k0)p.k0=p.k;
  const k0=p.k0;
  if(!complActive()||!p.xo){p.k=k0;if(p.xo)p.x=p.xo;if(p.rxo)p.rx=p.rxo;return;}
  p.x=correctedPath(p.xo,p.y);
  if(p.rxo)p.rx=correctedPath(p.rxo,p.ry);
  const X=p.rxo||p.xo,Y=p.ry||p.y;
  const k=Object.assign({},k0);
  if(k0.contact&&isFinite(k0.contactMm))k.contactMm=k0.contactMm-deflection(interp(X,Y,k0.contactMm));
  k.endMm=k0.endMm-deflection(isFinite(k0.fendN)?k0.fendN:interp(X,Y,k0.endMm));
  k.fmaxMm=k0.fmaxMm-deflection(k0.fmaxN);
  if(k0.contact)k.depthMm=k.endMm-k.contactMm;
  p.k=k;
}
// running press: paths from start and segment width, smoothed and corrected if enabled
function liveCurve(){
  const x=Float32Array.from(live.y,(_,i)=>live.s+i*live.d),y=movingMean(x,live.y,SMOOTH_MM);
  return {x:complActive()?correctedPath(x,y):x,y};
}
function showCompl(){
  $("complOn").checked=!!(COMPL&&COMPL.on);$("complOn").disabled=!complCurve;
  let h;
  if(!complCurve)h=T("No stiffness measurement in this browser – run “Test stiffness …” under Scale & drive and choose “Use for the seating page”, or load the CSV here.");
  else{
    const dz=complCurve.fmax;
    h=T("Stiffness measurement {0}: up to {1}, deflection {2} mm at the peak force (≈ {3} {4}/mm), extrapolated beyond.",
      COMPL.time?new Date(COMPL.time).toLocaleString(LOC(),{dateStyle:"short",timeStyle:"short"}):(COMPL.source||"–"),
      forceText(dz),fmt(deflection(dz),3),fmt(toUnit(dz)/Math.max(deflection(dz),1e-9),E.d),E.n);
    if(complActive())h+=" <b>"+T("Paths and curves without machine compliance; the Pico's work value stays uncorrected.")+"</b>";
  }
  $("complInfo").innerHTML=h;
}
function adoptCompl(){
  buildComplCurve();
  for(const p of presses.values())applyCompl(p);
  showCompl();analyseAll();
}
$("complOn").onchange=()=>{if(!COMPL)return;COMPL.on=$("complOn").checked;lsWrite("osp_compliance",COMPL);adoptCompl();};
$("complLoad").onclick=()=>$("complFile").click();
$("complFile").onchange=async()=>{
  const d=$("complFile").files[0];$("complFile").value="";
  if(!d)return;
  // format of the scale page: phase,path_mm,force_g,spread_g (older files: German names)
  const lines=(await d.text()).split(/\r?\n/),points=[];
  for(const z of lines){const t=z.split(",");if((t[0]==="loading"||t[0]==="belasten")&&t.length>=3){const x=parseFloat(t[1]),f=parseFloat(t[2]);if(isFinite(x)&&isFinite(f))points.push([x,f]);}}
  if(points.length<3){notify(T("No loading points in {0} – expected the CSV of the stiffness check.",d.name),"error");return;}
  COMPL={on:true,time:d.lastModified||0,source:d.name,points};
  lsWrite("osp_compliance",COMPL);
  adoptCompl();
  if(!complCurve)notify(T("Cannot build a deflection curve from {0} (force does not rise).",d.name),"error");
};
// taken over from the scale page (same browser) while this page is open
window.addEventListener("storage",e=>{if(e.key==="osp_compliance"){COMPL=lsRead("osp_compliance",null);adoptCompl();}});
buildComplCurve();showCompl();

// set the Pico's clock (it has none of its own)
fetch("/time",{method:"POST",headers:{"X-OpenSmartPress":"1"},body:new URLSearchParams({t:Math.floor(Date.now()/1000),tz:-new Date().getTimezoneOffset()})}).catch(()=>{});

// ---------- Notices: the Pico's replies after a command, errors always (bottom right) ----------
let replyUntil=0;
function notify(text,kind){
  const box=$("notices"),el=document.createElement("div");
  el.className="notice"+(kind?" "+kind:"");el.textContent=text;box.appendChild(el);
  while(box.children.length>4)box.firstChild.remove();
  setTimeout(()=>el.remove(),kind==="error"?9000:kind==="warn"?6000:4000);
}
const MSG_ERROR=/ERROR|ALARM|sensor fault|invalid|unknown/i;
const MSG_WARN=/aborted|refused|\b(not|no|first)\b|Note:|warn|Drive (still )?moving/i;
let logLoaded=false;                                          // first reply = old history: no notices
function showReplies(lines){
  if(!logLoaded)return;
  const now=Date.now(),l=[];
  for(const z of lines){
    if(!z.startsWith("#")||z.startsWith("#CFG"))continue;
    const t=z.replace(/^#\s*/,"").trim();
    if(!t||/^[-=]{3}/.test(t))continue;
    const kind=MSG_ERROR.test(t)?"error":MSG_WARN.test(t)?"warn":"";
    if(now<replyUntil||kind==="error")l.push([t,kind]);
  }
  const shown=l.length>3?l.slice(0,2):l;
  for(const [t,kind] of shown)notify(t,kind);
  if(l.length>3)notify(T("… {0} more lines in the log",l.length-2),"");
}
async function command(c){
  replyUntil=Date.now()+3500;
  try{const r=await fetch("/cmd",{method:"POST",headers:{"X-OpenSmartPress":"1"},body:new URLSearchParams({c})});
    if(!r.ok)notify(T("Command “{0}” rejected (HTTP {1})",c,r.status),"error");}
  catch(e){notify(T("Command “{0}” not sent – no connection",c),"error");
    logText(T("# Browser: command '{0}' could not be sent",c)+"\n");}
}
async function batchAction(o){
  replyUntil=Date.now()+3500;
  try{const r=await fetch("/batch",{method:"POST",headers:{"X-OpenSmartPress":"1"},body:new URLSearchParams(o)});const j=await r.json();loadBatchList();
    if(j.ok!==1)notify(T("Batch: action not carried out – reason in the log"),"warn");
    return j.ok===1;}
  catch(e){notify(T("Batch: no connection to the Pico"),"error");return false;}
}
document.querySelectorAll("button[data-c]").forEach(b=>b.onclick=()=>command(b.dataset.c));
$("start").onclick=()=>command("press");
$("strokeCal").onclick=()=>{
  if(confirm(T("Calibrate stroke: the drive moves down onto the die. Die inserted, no cartridge, hands out of the press area?")))command("mot cal");
};
document.addEventListener("keydown",e=>{if(e.key==="Escape")command("x");});
// While the drive moves, ask before reloading/leaving: the raw data of the press in the browser would stay incomplete
window.addEventListener("beforeunload",e=>{if((online&&S&&(S.busy||S.press.running))||extraDirty){e.preventDefault();e.returnValue="";}});
$("send").onclick=sendInput;
$("command").onkeydown=e=>{if(e.key==="Enter")sendInput();};
function sendInput(){const t=$("command").value.trim();if(t){command(t);$("command").value="";}}
$("toBatches").onclick=batchDialog;
$("showCount").onchange=$("showAborted").onchange=$("zoomContact").onchange=()=>{view=null;redraw=true;};
$("xMode").onchange=()=>{lsWrite("osp_xmode",$("xMode").value);view=null;redraw=true;if(typeof saveAxes==="function")saveAxes();};
// Two select fields (toolbar of the seating curve and Settings → Display), both show the same value
$("unitSetting").value=E.n;
$("unitSetting").onchange=()=>{$("unit").value=$("unitSetting").value;$("unit").onchange();};
$("unit").onchange=()=>{
  E=UNITS[$("unit").value]||UNITS.N;
  $("unitSetting").value=E.n;
  lsWrite("osp_unit",$("unit").value);
  convertAxes();
  view=null;
  refreshViews();loadBatchList();showCompl();if(S){showProcedure();showStatus();showParams(true);}
};
$("trendMetric").onchange=()=>{lsWrite("osp_trend",$("trendMetric").value);redraw=true;};

// ---------- Binary data (PressHeader, see src/batches.h) ----------
function readHeader(dv,o){
  const f=a=>dv.getFloat32(o+a,true),u=a=>dv.getUint32(o+a,true);
  return {points:dv.getUint16(o+6,true),nr:u(8),time:u(12),reason:dv.getUint8(o+16),status:dv.getUint8(o+17),
    contact:dv.getUint8(o+18),sim:dv.getUint8(o+19),s:f(20),d:f(24),contactMm:f(28),endMm:f(32),depthMm:f(36),fmaxN:f(40),fmaxMm:f(44),
    fendN:f(48),fholdN:f(52),fmeanN:f(56),fsigmaN:f(60),fminN:f(64),frangeN:f(68),workJ:f(72),pressTimeS:f(76),
    cycleTimeS:f(80),samples:u(84),lost:u(88),sps:f(104),vPress:f(116),approach:f(120),holdMs:u(124)};
}
// Fetch one press: object, null (deleted) or false (error)
async function fetchCurve(id,nr){
  const r=await fetch("/batch/press?id="+id+"&nr="+nr,{cache:"no-store"});
  if(r.status===404)return null;                             // deleted in the meantime: skip
  if(!r.ok)return false;
  const b=await r.arrayBuffer();
  if(b.byteLength<128)return false;
  const dv=new DataView(b),k=readHeader(dv,0),n=Math.min(k.points,(b.byteLength-128)>>2);
  const x=new Float32Array(n),y=new Float32Array(n);
  for(let i=0;i<n;i++){const v=dv.getInt16(128+i*4,true);x[i]=k.s+i*k.d;y[i]=v===-32768?NaN:v*FORCE_STEP;}
  const p={k,k0:k,xo:x,x,y:movingMean(x,y,SMOOTH_MM),a:{}};
  applyCompl(p);analyse(p);
  return p;
}
async function loadCurve(id,nr,token){
  const p=await fetchCurve(id,nr);
  if(p===null)return null;
  if(!p||token!==loadToken)return false;
  presses.set(nr,p);
  refreshLater();
  dbGet("kurve",rawKey(id,nr)).then(m=>{if(token===loadToken&&presses.get(nr)===p)applyRaw(p,m);});
  return true;
}
async function loadBatch(id){
  const token=++loadToken;
  batchId=id;batchCount=0;presses=new Map();selected=0;hiddenPresses=new Set();view=null;
  loadExtra(id);
  refreshViews();
  if(!id)return;
  fetching=true;
  try{
    const r=await fetch("/batch/index?id="+id,{cache:"no-store"});
    const b=await r.arrayBuffer();
    if(token!==loadToken)return;
    const dv=new DataView(b),n=Math.floor(b.byteLength/128);
    for(let i=0;i<n;i++){const k=readHeader(dv,i*128);if(k.status!==PRESS_DELETED)presses.set(k.nr,{k,x:null,y:null,a:{}});}
    batchCount=n;selected=Math.max(0,...presses.keys());refreshViews();
    for(const nr of [...presses.keys()].reverse()){        // newest first
      if(token!==loadToken)return;
      await loadCurve(id,nr,token);
    }
  }catch(e){}
  finally{if(token===loadToken)fetching=false;}
}
async function loadNewPresses(n){
  if(fetching)return;
  fetching=true;
  const token=loadToken,fresh=[];
  try{
    for(let nr=batchCount+1;nr<=n;nr++){
      const ok=await loadCurve(batchId,nr,token);
      if(ok===false)break;                                   // try again later
      batchCount=nr;if(ok){selected=nr;fresh.push(nr);}      // null: deleted, skip the number
    }
    // assign the next case number to the new valid presses
    let changed=false;
    for(const nr of fresh){
      const p=presses.get(nr);
      if(Z.nh&&extraBatch===batchId&&p&&p.k.status===0&&!pressExtra(nr).h){Z.p[nr]=Object.assign({},Z.p[nr],{h:Z.nh});Z.nh=nextCaseNumber(Z.nh);changed=true;}
    }
    if(changed){saveExtra();showNextCase();}
    refreshViews();loadBatchList();
    if(fresh.length){const p=presses.get(fresh[fresh.length-1]);if(p&&(p.k.status||classOf(p)==="C"))beep();}
  }catch(e){}
  finally{fetching=false;}
}

// ---------- Raw data in the browser (IndexedDB): every sample, curve with one point per motor step ----------
const RAW_MAGIC=0x31484F52;                                  // "ROH1"
const dbReady=new Promise(res=>{try{const r=indexedDB.open("opensmartpress",1);
  r.onupgradeneeded=()=>{r.result.createObjectStore("roh");r.result.createObjectStore("kurve");};
  r.onsuccess=()=>res(r.result);r.onerror=()=>res(null);}catch(e){res(null);}});
async function dbGet(store,key){
  const db=await dbReady;if(!db)return null;
  return new Promise(res=>{try{const q=db.transaction(store).objectStore(store).get(key);
    q.onsuccess=()=>res(q.result||null);q.onerror=()=>res(null);}catch(e){res(null);}});
}
async function dbPut(entries){
  const db=await dbReady;if(!db)return false;
  return new Promise(res=>{try{const tx=db.transaction(["roh","kurve"],"readwrite");
    for(const [st,k,v] of entries)tx.objectStore(st).put(v,k);
    tx.oncomplete=()=>res(true);tx.onerror=tx.onabort=()=>res(false);}catch(e){res(false);}});
}
async function dbDelete(entries){
  const db=await dbReady;if(!db)return false;
  return new Promise(res=>{try{const tx=db.transaction(["roh","kurve"],"readwrite");
    for(const [st,k] of entries)tx.objectStore(st).delete(k);
    tx.oncomplete=()=>res(true);tx.onerror=tx.onabort=()=>res(false);}catch(e){res(false);}});
}
const rawKey=(batch,nr)=>batch+"/"+nr;
// RawSample (8 bytes): t4 u16 (4 µs, wraps) | load i24 (counts above tare) | pos 23 bits (steps from start) + bit 23 hold
function decodeRaw(r){
  const dv=new DataView(r.daten),n=r.n,t=new Float64Array(n),step=new Int32Array(n),F=new Float32Array(n),hold=new Uint8Array(n);
  const nPerCount=0.00980665/r.fa;
  let prev=(r.t0>>>2)&0xFFFF,tu=0;
  for(let i=0;i<n;i++){
    const o=i*8,t4=dv.getUint16(o,true);
    tu+=((t4-prev)&0xFFFF)*4;prev=t4;t[i]=tu*1e-6;
    let l=dv.getUint8(o+2)|dv.getUint8(o+3)<<8|dv.getUint8(o+4)<<16;if(l&0x800000)l-=0x1000000;
    const w=dv.getUint8(o+5)|dv.getUint8(o+6)<<8|dv.getUint8(o+7)<<16;
    let p=w&0x7FFFFF;if(p&0x400000)p-=0x800000;
    hold[i]=w>>>23;step[i]=r.startSchritt+p;F[i]=l*nPerCount;
  }
  return {t,step,F,hold};
}
// Curve: mean force per motor step (pressing only) - no finer resolution exists, the Pico only knows steps
function stepCurve(r){
  const d=decodeRaw(r),xs=[],ys=[];
  let cur=NaN,sum=0,k=0;
  for(let i=0;i<r.n;i++){
    if(d.hold[i])continue;
    if(d.step[i]!==cur){if(k){xs.push(cur/r.spmm);ys.push(sum/k);}cur=d.step[i];sum=0;k=0;}
    sum+=d.F[i];k++;
  }
  if(k){xs.push(cur/r.spmm);ys.push(sum/k);}
  return {x:Float32Array.from(xs),y:Float32Array.from(ys)};
}
// Use the raw curve if it belongs to this press (same sample count, matching time)
function applyRaw(p,m){
  if(!m||m.n!==p.k.samples||m.x.length<2||(p.k.time&&m.zeit&&Math.abs(m.zeit-p.k.time)>600))return false;
  p.rxo=p.rx=m.x;p.ry=movingMean(m.x,m.y,SMOOTH_MM);p.rds=1/m.spmm;
  applyCompl(p);analyse(p);refreshLater();
  return true;
}
async function storeRaw(batch,nr){
  const key=rawKey(batch,nr),p=batchId===batch?presses.get(nr):null;
  const old=await dbGet("kurve",key);
  if(old&&old.n===raw.n){if(p)applyRaw(p,old);return;}      // already stored (e.g. page reloaded)
  const data=new Uint8Array(raw.n*8);
  let o=0;for(const t of raw.parts){data.set(t,o);o+=t.length;}
  const time=p&&p.k.time?p.k.time:Math.floor(Date.now()/1000);
  const r={sit:batch,nr,n:raw.n,zeit:time,t0:raw.t0,startSchritt:raw.start,spmm:raw.spmm,fa:raw.fa,sps:raw.sps,daten:data.buffer};
  const kv=stepCurve(r);
  const m={sit:batch,nr,n:r.n,zeit:time,sps:r.sps,spmm:r.spmm,x:kv.x,y:kv.y};
  raw.parts=[];
  if(!await dbPut([["roh",key,r],["kurve",key,m]]))logText(T("# Browser: raw data could not be saved (IndexedDB)")+"\n");
  const q=batchId===batch?presses.get(nr):null;              // header may only have been loaded now
  if(q)applyRaw(q,m);
}
// Fetch the samples of the running or last press (every 100 ms during the press)
async function fetchRaw(){
  if(rawFetching)return;
  rawFetching=true;
  try{
    for(;;){
      const r=await fetch("/press/raw?id="+raw.id+"&from="+raw.n,{cache:"no-store"});
      if(!r.ok)break;
      const b=await r.arrayBuffer();
      if(b.byteLength<48)break;
      const dv=new DataView(b);
      if(dv.getUint32(0,true)!==RAW_MAGIC)break;
      const id=dv.getUint32(4,true),from=dv.getUint32(8,true),n=dv.getUint32(12,true),total=dv.getUint32(16,true);
      if(id!==raw.id)raw={id,n:0,gap:false,parts:[],finished:false,end:false};
      if(from!==raw.n){raw.gap=true;raw.parts=[];}              // samples in between were overwritten
      Object.assign(raw,{t0:dv.getUint32(20,true),start:dv.getInt32(24,true),spmm:dv.getFloat32(28,true),
        fa:dv.getFloat32(32,true),sps:dv.getFloat32(44,true)});
      if(n&&!raw.gap)raw.parts.push(new Uint8Array(b.slice(48,48+n*8)));
      raw.n=from+n;
      if(raw.n<total)continue;                                  // fetch the rest at once
      const running=dv.getUint8(38),nr=dv.getUint32(40,true),batch=dv.getUint16(36,true);
      if(!running){
        if(nr&&!raw.gap&&!raw.finished){raw.finished=true;await storeRaw(batch,nr);}
        raw.parts=[];raw.end=true;
        break;
      }
      await new Promise(res=>setTimeout(res,100));
    }
  }catch(e){}
  finally{rawFetching=false;}
}
function download(text,name){
  const blob=new Blob(["﻿"+text],{type:"text/csv;charset=utf-8"});
  const link=document.createElement("a");
  link.href=URL.createObjectURL(blob);link.download=name;
  document.body.appendChild(link);link.click();link.remove();
  setTimeout(()=>URL.revokeObjectURL(link.href),5000);
}
async function rawCsv(p){
  const r=await dbGet("roh",rawKey(batchId,p.k.nr));
  if(!r){logText(T("# Browser: no raw data found for cartridge {0}",p.k.nr)+"\n");return;}
  const d=decodeRaw(r),z=csvNum,storage=csvSep(),holdLabel=T("Hold"),pressLabel=T("Pressing");
  const lines=[csvRow([T("Batch"),batchId,batchName]),csvRow([T("Round"),p.k.nr]),csvRow([T("Data rate [SPS]"),z(r.sps,0)]),
    csvRow([T("Steps/mm"),z(r.spmm,3)]),"",csvRow([T("Time [s]"),T("Path [mm]"),T("Force [{0}]",E.n),T("Phase")])];
  for(let i=0;i<r.n;i++)lines.push(z(d.t[i],6)+storage+z(d.step[i]/r.spmm,5)+storage+z(d.F[i]*E.f,E.d+2)+storage+(d.hold[i]?holdLabel:pressLabel));
  download(lines.join("\r\n"),T("batch")+"_"+String(batchId).padStart(4,"0")+"_"+T("cartridge")+"_"+String(p.k.nr).padStart(4,"0")+"_"+T("raw")+".csv");
}

// ---------- Analysis of one press (forces in N, paths in mm from contact) ----------
function interp(s,f,x){
  if(!s.length||x<s[0]||x>s[s.length-1])return NaN;
  let lo=0,hi=s.length-1;
  while(hi-lo>1){const m=(lo+hi)>>1;if(s[m]<=x)lo=m;else hi=m;}
  return s[hi]===s[lo]?f[lo]:f[lo]+(f[hi]-f[lo])*(x-s[lo])/(s[hi]-s[lo]);
}
// moving mean over a path width b (s ascending); invalid values (NaN) do not count and stay NaN
function movingMean(s,f,b){
  const n=s.length,o=new Float32Array(n);
  let lo=0,hi=0,sum=0,k=0;
  for(let i=0;i<n;i++){
    while(hi<n&&s[hi]<=s[i]+b/2){if(isFinite(f[hi])){sum+=f[hi];k++;}hi++;}
    while(s[lo]<s[i]-b/2){if(isFinite(f[lo])){sum-=f[lo];k--;}lo++;}
    o[i]=isFinite(f[i])&&k?sum/k:NaN;
  }
  return o;
}
// Smoothing of all curves on the press page (display and analysis): exactly one period of the drive's force ripple
// (40 steps at 800 steps/mm = 1/100 turn of the 5 mm screw), which averages out this way.
// The Pico's own values (Fmax, Fmean, ...) stay unsmoothed.
const SMOOTH_MM=0.05;
// Length [mm] of the steep rise at the end of a press that ended on the die stop (or at the max. force), else 0:
// backwards from the end as long as the force rises by more than 200 N/mm over 0.03 mm
function stopRise(s,f,k){
  if(k.reason!==10&&k.reason!==3)return 0;
  let i=s.length-1,j=i;
  const last=s[i];
  while(j>0){
    while(j>0&&s[i]-s[j]<0.03)j--;
    if(!(f[i]-f[j]>200*(s[i]-s[j])))break;
    i--;
  }
  return i===s.length-1?0:last-s[j]+0.01;
}
function analyse(p){
  const k=p.k,a={};
  p.a=a;
  const X=p.rx||p.x,Y=p.ry||p.y;                         // raw curve (per motor step), else the Pico curve
  if(!X||!k.contact||!isFinite(k.contactMm)||!isFinite(k.endMm))return;
  const s=[],fr=[];
  for(let i=0;i<X.length;i++){
    if(!isFinite(Y[i]))continue;
    const w=X[i]-k.contactMm;
    if(w>=0){s.push(w);fr.push(Y[i]);}
  }
  if(s.length<5)return;
  // both curves are already smoothed over SMOOTH_MM: the values stay comparable,
  // with the raw curve the paths (seating force, peak, drop) become more precise
  const f=fr;
  const end=Math.max(ANALYSIS.end,stopRise(s,f,k));       // pressing on at the stop: the rise may be longer than the setting
  const L=(k.endMm-end)-k.contactMm;                     // seating depth (without die stop)
  a.L=L;
  if(!(L>0))return;
  const ds=p.rx?p.rds:Math.max(k.d,1e-4);
  // Peak and drop: smoothing over SMOOTH_MM is enough (formerly 5 Pico segments = 0.031 mm)
  const g=f;
  // seating force: maximum before the die stop
  let fm=-Infinity,sm=NaN;
  for(let i=0;i<s.length&&s[i]<=L;i++)if(f[i]>fm){fm=f[i];sm=s[i];}
  if(isFinite(fm)){a.seatN=fm;a.seatMm=sm;}
  // Insertion peak: first local maximum in the first 40 % followed by a drop of >= 1 % (at least 0.3 N)
  const w=Math.max(2,Math.round(0.03/ds));
  for(let i=w;i<s.length&&s[i]<=0.4*L;i++){
    let isMax=true;
    for(let j=i-w;j<=Math.min(s.length-1,i+w);j++)if(g[j]>g[i]){isMax=false;break;}
    if(!isMax)continue;
    let low=g[i];
    for(let j=i;j<=Math.min(s.length-1,i+3*w);j++)low=Math.min(low,g[j]);
    if(g[i]-low>=Math.max(0.01*g[i],0.3)){a.peakN=g[i];a.peakMm=s[i];break;}
  }
  // Plateau line: linear regression in the window from..to % of the seating depth
  const p0=L*ANALYSIS.from/100,p1=L*ANALYSIS.to/100;
  let n=0,sx=0,sy=0,sxx=0,sxy=0,work=0,sPrev=NaN,fPrev=NaN;
  for(let i=0;i<s.length;i++){
    if(s[i]<p0||s[i]>p1)continue;
    n++;sx+=s[i];sy+=f[i];sxx+=s[i]*s[i];sxy+=s[i]*f[i];
    if(isFinite(sPrev))work+=(f[i]+fPrev)/2*(s[i]-sPrev);
    sPrev=s[i];fPrev=f[i];
  }
  if(n>=5){
    const den=n*sxx-sx*sx;
    if(den>0){
      const m=(n*sxy-sx*sy)/den,c=(sy-m*sx)/n;
      let q=0;
      for(let i=0;i<s.length;i++){if(s[i]<p0||s[i]>p1)continue;const r=f[i]-(m*s[i]+c);q+=r*r;}
      a.slope=m;a.intercept=c;a.smoothness=Math.sqrt(q/(n-2));a.p0=p0;a.p1=p1;
    }
    a.plateauWork=work/1000;                             // N·mm -> J
    a.plateauMean=sy/n;                                  // mean force in the plateau window
  }
  // Compression (e.g. compressed powder): from the end of the seating depth backwards while the force is clearly above
  // the extended plateau line; at least 0.05 mm long, otherwise no compression (0)
  a.compressionN=NaN;a.compressionMm=NaN;a.compression=false;
  if(isFinite(a.slope)){
    let j=-1;
    for(let i=0;i<s.length&&s[i]<=L;i++)j=i;
    const lineAt=i=>a.intercept+a.slope*s[i];
    const above=i=>f[i]-lineAt(i)>Math.max(ANALYSIS.compression/100*Math.abs(lineAt(i)),3*a.smoothness,0.3);
    let i=j;
    while(i>=0&&s[i]>p1&&above(i))i--;
    if(j>=0&&i<j&&s[j]-s[i+1]>=0.05){a.compression=true;a.compressionMm=s[i+1];a.compressionN=f[j]-lineAt(j);}
    else a.compressionN=0;
  }
  // Largest force drop in the seating range (from the start of the plateau to before the die stop)
  let best=0;
  for(let i=0;i<s.length&&s[i]<=L;i++){
    if(s[i]<p0||!(g[i]>=0.1*(a.seatN||0)))continue;
    let mn=g[i];
    for(let j=i+1;j<s.length&&s[j]-s[i]<=ANALYSIS.dropWindow;j++)mn=Math.min(mn,g[j]);
    const drop=g[i]-mn;
    if(drop>best){best=drop;a.dropN=drop;a.dropPct=100*drop/g[i];a.dropMm=s[i];}
  }
  if(!(best>0)){a.dropN=0;a.dropPct=0;}
  a.crack=a.dropPct>=ANALYSIS.drop;
  // force in the path windows
  a.windows=windowList().map(x=>x<=L+end?interp(s,f,x):NaN);
}
function analyseAll(){
  for(const p of presses.values())if(p.x)analyse(p);
  fillTrendSelect();
  refreshViews();
}

// ---------- Metrics (getters return N, mm, J, s or %) ----------
// type "F" = force, "F/mm" = force per mm (both in the selected unit); d = decimals (for F in addition to E.d)
function metrics(){
  const l=[
    ["pmittel",T("Neck tension avg. (plateau)"),"F",0,p=>p.a.plateauMean],
    ["fuege",T("Max. seating force (without end stop)"),"F",0,p=>p.a.seatN],
    ["spitze",T("Breakaway force"),"F",0,p=>p.a.peakN],
    ["steigung",T("Plateau slope"),"F/mm",0,p=>p.a.slope],
    ["achse",T("Plateau intercept"),"F",0,p=>p.a.intercept],
    ["laufruhe",T("Smoothness (σ around the line)"),"F",1,p=>p.a.smoothness],
    ["abfall",T("Largest force drop"),"%",1,p=>p.a.dropPct],
    ["parbeit",T("Work in plateau window"),"J",3,p=>p.a.plateauWork],
    ["komp",T("Powder compression"),"F",0,p=>p.a.compressionN],
    ["kompMm",T("Compression onset"),"mm",3,p=>p.a.compressionMm]];
  windowList().forEach((x,i)=>l.push(["f"+i,T("Force at {0} mm",fmt(x,2)),"F",0,p=>p.a.windows?p.a.windows[i]:NaN]));
  l.push(["fend",T("Final force (at end stop)"),"F",0,p=>p.k.fendN],
    ["relax",T("Force relaxation during hold"),"%",1,p=>p.k.holdMs&&p.k.fendN>0?100*(p.k.fendN-p.k.fholdN)/p.k.fendN:NaN],
    ["kontakt",T("Contact position"),"mm",3,p=>p.k.contactMm],
    ["tiefe",T("Seating depth"),"mm",3,p=>p.k.depthMm]);
  if(ANALYSIS.compliance>0)l.push(["biegung",T("Deflection at end"),"mm",3,p=>ANALYSIS.compliance*p.k.fendN/1000],
    ["tiefeKorr",T("Seating depth corrected"),"mm",3,p=>p.k.depthMm-ANALYSIS.compliance*p.k.fendN/1000]);
  const ve=Z.ve;
  l.push(["arbeit",T("Total seating work"),"J",3,p=>p.k.workJ],
    ["zeit",T("Seating time"),"s",2,p=>p.k.pressTimeS],
    ["v0",T("Muzzle velocity MV"),ve,1,p=>{const v=pressExtra(p.k.nr).v;return finite(v)?(ve==="fps"?v*FPS_PER_MS:v):NaN;}],
    ["cbto",T("CBTO measured"),"mm",3,p=>pressExtra(p.k.nr).c]);
  return l;
}
// Explanations of the metrics (title, appears on hover)
const TIPS={
  pmittel:"Mean force in the neck tension window – the best measure of neck tension (force in the neck without breakaway and compression)",
  fuege:"Highest force from contact up to the end stop – the actual press-in force",
  spitze:"First clear force maximum when the bullet breaks loose in the neck (in the first 40 % of the seating depth) – rises when sized cases sit for a long time",
  komp:"Force at the end of the seating depth above the extended plateau line – compressed powder; 0 = no compression detected",
  kompMm:"Path from contact at which the force rises above the extended plateau line",
  relax:"How much force is lost during the hold time (end force vs. force after hold)",
  biegung:"Compliance × end force: the die actually travelled this much less deep",
  tiefeKorr:"Seating depth minus deflection at the end",
  v0:"Muzzle velocity, entered or from the chronograph import",
  cbto:"Case base to ogive length measured after seating (entered)",
  steigung:"Slope of the fitted line in the plateau window: how much the force rises with the path",
  achse:"Force of the plateau line at contact (path 0)",
  laufruhe:"Scatter of the force around the plateau line – small = smooth seating, large = stick-slip or galling",
  abfall:"Largest force decrease within the set distance – suspected crack from the set percentage",
  parbeit:"Area under the curve in the plateau window",
  fend:"Force at the end of pressing (at the end stop)",
  kontakt:"Path at which the cartridge was touched (0 = die end point)",
  tiefe:"Path from contact to the end of pressing",
  arbeit:"Area under the whole curve from contact",
  zeit:"Duration of pressing without rapid traverse and return",
  fx:"Force exactly at this path from contact",
  status:"completed = finished without abort. Says nothing about the quality of the part."};
const tipAttr=id=>{const s=TIPS[id]||(/^f\d/.test(id)?TIPS.fx:"");return s?' title="'+esc(T(s))+'"':'';};
const isForce=t=>t==="F"||t==="F/mm";
const metricValue=(p,m)=>{const v=m[4](p);return (v===undefined||v===null)?NaN:(isForce(m[2])?v*E.f:v);};
const metricDecimals=m=>isForce(m[2])?E.d+m[3]:m[3];
const metricUnit=t=>t==="F"?E.n:t==="F/mm"?E.n+"/mm":t;
function metricStats(){
  const ok=[...presses.values()].filter(p=>p.k.status===0&&p.x);
  const r={};
  for(const m of metrics()){
    const v=ok.map(p=>metricValue(p,m)).filter(x=>isFinite(x));
    if(!v.length)continue;
    const n=v.length,mean=v.reduce((a,b)=>a+b,0)/n,s=n>1?Math.sqrt(v.reduce((a,b)=>a+(b-mean)*(b-mean),0)/(n-1)):NaN;
    const med=median(v);
    r[m[0]]={n,m:mean,s,min:Math.min(...v),max:Math.max(...v),med,mad:median(v.map(x=>Math.abs(x-med)))};
  }
  return {r,n:ok.length,crack:ok.filter(p=>p.a.crack).length};
}
// mean, SD, ES of a list of values (NaN do not count)
function shortStats(a){
  a=a.filter(x=>isFinite(x));
  const n=a.length;if(!n)return null;
  const mean=a.reduce((s,x)=>s+x,0)/n;
  return {n,mean,s:n>1?Math.sqrt(a.reduce((s,x)=>s+(x-mean)*(x-mean),0)/(n-1)):NaN,es:Math.max(...a)-Math.min(...a)};
}

// ---------- Sorting: class A / B / reject (C) per valid press ----------
// Limits in the unit of the getter (forces in N); reference = median of the valid presses or a fixed target
let SORT=null;
const sortMetrics=()=>metrics().filter(m=>m[0]!=="v0"&&m[0]!=="cbto");
function sortMetric(){const l=sortMetrics();return l.find(m=>m[0]===Z.sort.kw)||l[0];}
function computeSort(){
  const m=sortMetric(),so=Z.sort;
  const v=[...presses.values()].filter(p=>p.k.status===0&&p.x).map(p=>m[4](p)).filter(finite);
  const ref=so.modus==="abs"?(Number.isFinite(so.soll)?so.soll:NaN):(v.length>=3?median(v):NaN);
  const a=Math.abs(+so.a)||0,b=Math.max(Math.abs(+so.b)||0,a);
  SORT={m,ref,a,b,n:v.length,ok:isFinite(ref)&&ref!==0&&b>0};
  if(SORT.ok){const w=Math.abs(ref);SORT.aLo=ref-w*a/100;SORT.aHi=ref+w*a/100;SORT.bLo=ref-w*b/100;SORT.bHi=ref+w*b/100;}
  return SORT;
}
function classFor(v){if(!SORT||!SORT.ok||!finite(v))return "";return v>=SORT.aLo&&v<=SORT.aHi?"A":v>=SORT.bLo&&v<=SORT.bHi?"B":"C";}
function classOf(p){
  if(!SORT||!SORT.ok||!p.x||p.k.status)return "";
  if(p.a.crack)return "C";
  return classFor(SORT.m[4](p));
}
const classLabel=k=>k==="C"?T("Reject"):k||"–";
const classChip=k=>k?'<span class="clschip '+k+'">'+classLabel(k)+'</span>':'–';
function countClasses(){const c={A:0,B:0,C:0};for(const p of presses.values()){const k=classOf(p);if(k)c[k]++;}return c;}
function showSort(){
  const so=Z.sort,l=sortMetrics(),sel=$("soMetric"),m=sortMetric(),f=isForce(m[2])?E.f:1,ae=document.activeElement;
  sel.innerHTML=l.map(x=>'<option value="'+x[0]+'">'+esc(x[1])+'</option>').join("");
  sel.value=m[0];
  $("soMode").value=so.modus==="abs"?"abs":"rel";
  $("soUnit").textContent=metricUnit(m[2]);
  if(ae!==$("soTarget"))$("soTarget").value=Number.isFinite(so.soll)?+(so.soll*f).toFixed(metricDecimals(m)+1):"";
  if(ae!==$("soA"))$("soA").value=so.a;
  if(ae!==$("soB"))$("soB").value=so.b;
  $("soBeep").checked=!!lsRead("osp_beep",true);
  for(const id of ["soMetric","soMode","soA","soB"])$(id).disabled=!extraBatch;
  $("soTarget").disabled=!extraBatch||so.modus!=="abs";
  const si=SORT,d=metricDecimals(m),u=metricUnit(m[2]),fv=v=>fmt(v*f,d);
  $("soInfo").innerHTML=!extraBatch?T("No active batch."):!si.ok?(so.modus==="abs"?T("Enter a target value."):T("Median reference: from 3 valid cartridges.")):
    T("Reference {0} {1}",fv(si.ref),u)+(so.modus==="rel"?" ("+T("median of {0} cartridges",si.n)+")":"")+'<br>'+
    classChip("A")+' '+fv(si.aLo)+" … "+fv(si.aHi)+" · "+classChip("B")+' '+fv(si.bLo)+" … "+fv(si.bHi)+" "+u+" · "+T("outside: reject");
  const c=countClasses();
  $("soCounts").innerHTML=si.ok?classChip("A")+' '+c.A+' · '+classChip("B")+' '+c.B+' · '+classChip("C")+' '+c.C:"";
}
$("soMetric").onchange=()=>{Z.sort.kw=$("soMetric").value;Z.sort.soll=null;if(Z.sort.modus==="abs")Z.sort.modus="rel";saveExtra();refreshViews();};
$("soMode").onchange=()=>{Z.sort.modus=$("soMode").value;if(Z.sort.modus==="abs"&&!Number.isFinite(Z.sort.soll)&&SORT&&isFinite(SORT.ref))Z.sort.soll=SORT.ref;saveExtra();refreshViews();};
$("soTarget").onchange=()=>{const m=sortMetric(),v=toNum($("soTarget").value);Z.sort.soll=isFinite(v)?v/(isForce(m[2])?E.f:1):null;saveExtra();refreshViews();};
$("soA").onchange=$("soB").onchange=()=>{
  const a=toNum($("soA").value),b=toNum($("soB").value);
  if(isFinite(a)&&a>=0)Z.sort.a=a;
  if(isFinite(b)&&b>=0)Z.sort.b=b;
  saveExtra();refreshViews();
};
$("soBeep").onchange=()=>lsWrite("osp_beep",$("soBeep").checked);
// Result of the newest press, large in the procedure card
function showVerdict(){
  const el=$("verdict"),nr=Math.max(0,...presses.keys()),p=presses.get(nr);
  if(!p||!p.x){el.hidden=true;return;}
  const k=classOf(p),m=SORT.m;
  $("verdictClass").className="cls "+(p.k.status?"C":k);
  $("verdictClass").textContent=p.k.status?"!":k==="C"?"✕":k||"–";
  let t='<b>'+T("Cartridge {0}",nr)+'</b>';
  if(pressExtra(nr).h)t+=' · '+T("case {0}",esc(pressExtra(nr).h));
  if(p.k.status)t+=' · <span class="warn">'+T(STATUS[p.k.status]||"?")+'</span>';
  else{
    const v=m[4](p);
    if(finite(v)){t+='<br>'+esc(m[1])+' <b>'+fmt(isForce(m[2])?v*E.f:v,metricDecimals(m))+'</b> '+metricUnit(m[2]);
      if(SORT.ok)t+=' ('+(v>=SORT.ref?"+":"")+fmt(100*(v-SORT.ref)/Math.abs(SORT.ref),1)+' %)';}
    if(p.a.crack)t+=' · <span class="warn">⚠ '+T("Suspected crack")+'</span>';
    if(p.a.compression)t+=' · '+T("compression");
  }
  $("verdictText").innerHTML=t;
  const valid=[...presses.values()].filter(q=>q.k.status===0).length,batch=+Z.lad.los,c=countClasses();
  $("verdictBatch").innerHTML=(batch>0?T("Lot: {0} of {1}",valid,batch):T("{0} valid cartridges",valid))+
    (SORT.ok?' · A '+c.A+' · B '+c.B+' · '+T("Reject")+' '+c.C:'');
  el.hidden=false;
}

let refreshTimer=null;
function refreshLater(){clearTimeout(refreshTimer);refreshTimer=setTimeout(refreshViews,150);}
function refreshViews(){
  clearTimeout(refreshTimer);computeSort();
  for(const f of [showTable,showStatistics,details,showSort,showVerdict,showStrings,showCorrelation,showComparison,showLoadSummary,showRange])
    try{f();}catch(e){console.error(e);}                    // an error in one part must not block the others
  redraw=true;
}

// ---------- Status ----------
async function poll(){
  try{
    const q=new URLSearchParams({from:live.n,id:live.id});
    if(ln!==null)q.set("l",ln);
    const ac=new AbortController(),timer=setTimeout(()=>ac.abort(),2500);   // do not wait forever if the Pico hangs
    try{
      const r=await fetch("/press/status?"+q,{cache:"no-store",signal:ac.signal});
      const d=await r.json();
      online=true;offlineSince=0;
      process(d);
    }finally{clearTimeout(timer);}
  }catch(e){online=false;if(!offlineSince)offlineSince=Date.now();showStatus();}
  setTimeout(poll,250);
}
// connection, STOP bar, simulation banner
function showBanners(){
  const off=!!offlineSince&&Date.now()-offlineSince>1200;
  $("offlineBanner").hidden=!off;document.body.classList.toggle("offline",off);
  const moving=!off&&!!S&&!!(S.busy||S.press.running);
  $("stopBar").hidden=!moving;document.body.classList.toggle("moving",moving);
  if(moving)$("stopText").textContent=TF(S.state)+(S.pos!==null?" · "+fmt(S.pos,2)+" mm":"")+" · "+forceText(S.force);
  $("simBanner").hidden=off||!S||!S.sim;
}
setInterval(showBanners,500);
let setupChecked=false;
function process(d){
  S=d;
  // First start: go to the setup assistant (checked once per page load)
  if(!setupChecked){setupChecked=true;
    let later=false;try{later=sessionStorage.getItem("osp_setup_later")==="1";}catch(e){}
    if(!((d.setup||0)&2)&&!developer()&&!later&&!d.busy){location.href="/setup";return;}}
  const p=d.press;
  if(p.id!==live.id||p.from===0){live={id:p.id,n:0,s:p.s,d:p.d,y:[],running:p.running};}
  live.running=p.running;live.s=p.s;live.d=p.d;
  if(p.from===live.n){for(const v of p.p)live.y.push(v===null?NaN:v*FORCE_STEP);live.n=live.y.length;}
  if(p.running||p.p.length)redraw=true;
  if(d.raw&&(d.raw.id!==raw.id||d.raw.n>raw.n||p.running||!raw.end))fetchRaw();
  const id=d.batch?d.batch.id:0;
  batchName=d.batch?d.batch.name:"";
  if(id!==batchId){loadBatch(id);loadBatchList();}
  else if(d.batch&&d.batch.n>batchCount&&!fetching)loadNewPresses(d.batch.n);
  if(d.log)takeLog(d.log);
  ln=d.ln;logLoaded=true;
  showProcedure();showStatus();showParams();showBanners();
}
function showStatus(){
  const el=$("status");
  $("batchName").textContent=batchName||T("no batch");
  if(!online||!S){el.innerHTML='<span class="chip error"><span class="dot aus"></span>'+T("no connection")+'</span>';
    $("lvForce").textContent="–";$("lvState").textContent=T("no connection");$("lvPos").textContent="–";return;}
  $("lvForce").innerHTML=fmt(toUnit(S.force),E.d+1)+'<i>'+E.n+'</i>';
  $("lvState").innerHTML=(S.alarm?'<span class="warn">ALARM</span> · ':'')+(S.sim?'<span class="warn">'+T("Simulation")+'</span> · ':'')+'<b>'+esc(TF(S.state))+'</b>';
  $("lvPos").textContent=S.pos!==null?fmt(S.pos,3):"–";
  el.innerHTML='<span class="chip '+(S.ok?'good':'error')+'"><span class="dot'+(S.ok?'':' aus')+'"></span>'+fmt(S.rate,0)+' SPS</span>'+
    (S.alarm?'<span class="chip error">ALARM</span>':'')+(S.sim?'<span class="chip warn">'+T("Simulation")+'</span>':'');
}
function step(n,ok,text){$("s"+n).classList.toggle("ok",ok);$("s"+n+"t").innerHTML=text;}
function showProcedure(){
  const d=S;
  const nearZero=Math.abs(d.force)<Math.max(0.5,d.par.contact*0.5);
  if(document.activeElement!==$("sim"))$("sim").checked=!!d.sim;
  step(1,d.ok&&(d.cal||d.sim)&&nearZero,!d.ok?'<span class="warn">'+T("ADC not measuring")+'</span>':
    !d.cal&&!d.sim?T('<span class="warn">Scale not calibrated</span> – <a href="/setup">start setup</a>'):
    T("Force now: <b>{0}</b>",forceText(d.force,1))+(nearZero?T(" – tared"):T(" – press “Tare” with the die inserted")));
  step(2,!!d.end.cur,d.end.cur?T("Contact {0} mm below start, end point +{1} mm at {2}",fmt(d.end.depth,3),fmt(d.end.end,4),
    forceText(d.end.force)):!(d.setup&1)&&!d.sim?T('<span class="warn">Drive not checked</span> – <a href="/setup">start setup</a>'):
    T("needed after every power-up – die inserted, no cartridge"));
  if(d.fw)$("fwVersion").textContent=d.fw+" ("+d.fwd+")";
  $("setupState").innerHTML=d.setup&2?T("Completed. Run it again after changing the load cell, drive or mechanics."):
    '<span class="warn">'+T("Not completed yet – seating stays locked until scale and drive are set up.")+'</span>';
  const loadText=extraBatch===batchId?[Z.lad.kaliber,Z.lad.geschoss].filter(Boolean).join(", "):"";
  step(3,!!d.batch,d.batch?'<b>'+esc(d.batch.name)+'</b> · '+T("{0} cartridges",d.batch.n)+(loadText?'<br>'+esc(loadText):''):T("no active batch"));
  $("start").disabled=!d.ready;
  $("start").textContent=d.press.running?T("Seating cartridge …"):Z.nh&&extraBatch===batchId?T("START · case {0}",Z.nh):"START";
  $("s4t").innerHTML=d.press.running?'<b>'+esc(TF(d.state))+'</b> …':d.ready?T("ready – press START (button or push-button)"):
    '<span class="warn">'+esc(TF(d.reason))+'</span>';
}
// Load data summary (Seating) and header of the analysis
function showLoadSummary(){
  const L=extraBatch&&extraBatch===batchId?Z.lad:{},z=[];
  const row=(t,...w)=>{const v=w.filter(Boolean).join(" · ");if(v)z.push('<dt>'+esc(t)+'</dt><dd>'+esc(v)+'</dd>');};
  row(T("Cartridge"),L.kaliber);row(T("Bullet"),L.geschoss,L.gLos&&T("Batch {0}",L.gLos));
  row(T("Case"),L.huelse,L.hLos&&T("Batch {0}",L.hLos),L.brennungen&&T("fired {0}×",L.brennungen),L.gegluet==="ja"&&T("annealed"));
  row(T("Powder"),L.pulver,L.ladung);row(T("Primer"),L.zuender);row(T("Neck bushing"),L.buchse);
  row(T("CBTO target"),L.cbto&&L.cbto+" mm");
  $("loadSummary").innerHTML=z.join("")||'<dt>'+(extraBatch?T("no load data yet"):T("no active batch"))+'</dt><dd></dd>';
  const valid=[...presses.values()].filter(q=>q.k.status===0).length;
  $("analysisTitle").textContent=batchName||T("Analysis");
  $("analysisSub").textContent=extraBatch?T("{0} valid cartridges",valid)+(+L.los>0?" · "+T("batch size {0}",L.los):""):T("no active batch");
  $("analysisLoad").textContent=[L.kaliber,L.geschoss,[L.pulver,L.ladung].filter(Boolean).join(" "),L.zuender,L.cbto&&"CBTO "+L.cbto].filter(Boolean).join(" · ");
}

// ---------- Table, statistics, details ----------
function showStatistics(){
  const {r,n,crack}=metricStats();
  let cpk='';
  if(SORT&&SORT.ok){                                        // process capability against the limits of class B
    const x=r[SORT.m[0]],f=isForce(SORT.m[2])?E.f:1;
    if(x&&x.n>=5&&x.s>0)cpk=' · <span title="'+esc(T("Process capability: distance of the mean to the nearer class B limit in units of 3 SD. From 1.33 hardly any round falls outside class B."))+'">Cpk '+
      esc(SORT.m[1])+' = <b>'+fmt(Math.min(SORT.bHi*f-x.m,x.m-SORT.bLo*f)/(3*x.s),2)+'</b></span>';
  }
  $("statSub").innerHTML=T("{0} valid cartridges (without aborts)",n)+(crack?' · <span class="warn">'+T("{0} with suspected crack",crack)+'</span>':'')+cpk;
  if(!n){$("stat").innerHTML="";return;}
  const th=(t,tip)=>'<th title="'+esc(tip)+'">'+t+'</th>';
  let h='<table><tr><th>'+T("Indicator")+'</th><th>n</th><th>'+T("Mean")+'</th><th>Median</th>'+th("SD",T("Standard deviation (σ)"))+th("SD %",T("Standard deviation in % of the mean"))+
    th("MAD",T("Median absolute deviation – insensitive to single outliers"))+'<th>Min</th><th>Max</th>'+th("ES",T("Extreme spread: max − min"))+'</tr>';
  for(const m of metrics()){
    const x=r[m[0]];if(!x)continue;
    const d=metricDecimals(m);
    h+='<tr><td'+tipAttr(m[0])+'>'+m[1]+' ['+metricUnit(m[2])+']</td><td>'+x.n+'</td><td><b>'+fmt(x.m,d)+'</b></td><td>'+fmt(x.med,d)+'</td><td>'+fmt(x.s,d+1)+'</td><td>'+
      (x.m!==0&&m[2]!=="%"?fmt(100*x.s/Math.abs(x.m),2):"–")+'</td><td>'+fmt(x.mad,d+1)+'</td><td>'+fmt(x.min,d)+'</td><td>'+fmt(x.max,d)+'</td><td>'+fmt(x.max-x.min,d)+'</td></tr>';
  }
  $("stat").innerHTML=h+'</table>';
}
function showTable(){
  const F=E.n;
  // sorting metric as its own column unless it is shown anyway
  const sm=SORT.m,showSortColumn=!["fuege","spitze","steigung","laufruhe","abfall","fend"].includes(sm[0]);
  const hasV=[...presses.keys()].some(nr=>finite(pressExtra(nr).v)),vm=hasV?metrics().find(x=>x[0]==="v0"):null;
  let h='<thead><tr><th></th><th>'+T("No.")+'</th><th>'+T("Time")+'</th><th>'+T("Case")+'</th><th>'+T("Class")+'</th>'+
    (showSortColumn?'<th'+tipAttr(sm[0])+'>'+esc(sm[1])+' '+metricUnit(sm[2])+'</th>':'')+
    '<th'+tipAttr("fuege")+'>'+T("Max. seating force")+' '+F+'</th><th'+tipAttr("spitze")+'>'+T("Breakaway")+' '+F+'</th><th'+tipAttr("steigung")+'>'+T("Slope")+' '+F+'/mm</th>'+
    '<th'+tipAttr("laufruhe")+'>'+T("Smoothness")+' '+F+'</th><th'+tipAttr("abfall")+'>'+T("Drop")+' %</th><th'+tipAttr("fend")+'>'+T("F end")+' '+F+'</th>'+
    (hasV?'<th'+tipAttr("v0")+'>v0 '+Z.ve+'</th>':'')+'<th'+tipAttr("status")+'>Status</th></tr></thead><tbody>';
  for(const p of [...presses.values()].sort((a,b)=>b.k.nr-a.k.nr)){
    const k=p.k,a=p.a,z=pressExtra(k.nr);
    const st=T(STATUS[k.status]||"?")+(k.sim?' (Sim.)':'');
    h+='<tr data-nr="'+k.nr+'"'+(k.nr===selected?' class="sel"':'')+'><td><input type="checkbox" title="'+T("Show curve")+'"'+
      (hiddenPresses.has(k.nr)?'':' checked')+'></td><td>'+k.nr+(p.rx?' <span class="ok" title="'+T("Raw data (every reading) in this browser")+'">R</span>':'')+'</td><td>'+(k.time?new Date(k.time*1000).toLocaleTimeString(LOC()):"–")+
      '</td><td>'+esc(z.h||"–")+(z.f?' <span class="warn" title="'+esc(T("Flyer"))+'">✱</span>':'')+'</td><td>'+classChip(classOf(p))+'</td>'+
      (showSortColumn?'<td><b>'+fmt(metricValue(p,sm),metricDecimals(sm))+'</b></td>':'')+
      '<td><b>'+fmt(toUnit(a.seatN),E.d)+'</b></td><td>'+fmt(toUnit(a.peakN),E.d)+'</td><td>'+fmt(toUnit(a.slope),E.d)+
      '</td><td>'+fmt(toUnit(a.smoothness),E.d+1)+'</td><td'+(a.crack?' class="warn"':'')+'>'+fmt(a.dropPct,1)+(a.crack?' ⚠':'')+
      '</td><td>'+fmt(toUnit(k.fendN),E.d)+'</td>'+(hasV?'<td>'+fmt(metricValue(p,vm),1)+'</td>':'')+'<td'+(k.status?' class="warn"':'')+'>'+st+'</td></tr>';
  }
  $("tab").innerHTML=h+'</tbody>';
  $("tab").querySelectorAll("tbody tr").forEach(tr=>{
    const nr=+tr.dataset.nr;
    tr.querySelector("input").onclick=e=>{e.stopPropagation();if(e.target.checked)hiddenPresses.delete(nr);else hiddenPresses.add(nr);redraw=true;};
    tr.onclick=()=>selectPress(nr);
  });
}
function selectPress(nr){selected=nr;detailsLater=false;if($("details").contains(document.activeElement))document.activeElement.blur();details();showTable();
  try{showRange();}catch(e){console.error(e);}redraw=true;}
let detailsLater=false;                                      // rebuild as soon as no input field of the details has the focus any more
$("details").addEventListener("focusout",()=>setTimeout(()=>{
  if(detailsLater&&!$("details").contains(document.activeElement)){detailsLater=false;details();}},0));
// store the cartridge data (case, v0, CBTO, flyer, remark) in the extra data
function setPressExtra(nr,el){
  if(!extraBatch){notify(T("No active batch."),"warn");return;}
  const f=el.dataset.f,o=Object.assign({},Z.p[nr]);
  if(f==="f"){if(el.checked)o.f=1;else delete o.f;}
  else if(f==="v"||f==="c"){
    const v=toNum(el.value);
    if(isFinite(v)&&v>0)o[f]=f==="v"?Math.round((Z.ve==="fps"?v/FPS_PER_MS:v)*100)/100:Math.round(v*10000)/10000;
    else delete o[f];
  }else{const v=el.value.trim();if(v)o[f]=v;else delete o[f];}
  if(Object.keys(o).length)Z.p[nr]=o;else delete Z.p[nr];
  saveExtra();refreshViews();
}
function details(){
  const ae=document.activeElement;
  if(ae&&ae.tagName==="INPUT"&&$("details").contains(ae)){detailsLater=true;return;}
  const p=presses.get(selected);
  if(!p){$("detTitle").textContent=T("Round");$("detSub").textContent="";
    $("details").innerHTML="<dt>"+T("No cartridge selected yet.")+"</dt><dd></dd>";showBrief();return;}
  const k=p.k,a=p.a,{r}=metricStats(),list=metrics();
  $("detTitle").textContent=T("Cartridge {0}",k.nr);
  $("detSub").innerHTML=timeText(k.time)+' · <span class="'+(k.status?'warn':'ok')+'">'+T(STATUS[k.status]||"?")+'</span>'+
    (k.sim?' · <span class="warn">'+T("Simulation")+'</span>':'')+(a.crack?' · <span class="warn">⚠ '+T("Suspected crack")+'</span>':'');
  // row for one metric of the list, with its deviation from the batch mean
  const row=(id,extra)=>{
    const m=list.find(x=>x[0]===id);if(!m)return'';
    const v=metricValue(p,m),d=metricDecimals(m),x=r[id];
    let deviation='';
    if(x&&x.n>=2&&isFinite(v)&&!k.status){const dv=v-x.m;
      deviation='<i>'+(dv>=0?"+":"")+fmt(dv,d)+(x.m&&m[2]!=="%"?' ('+(dv>=0?"+":"")+fmt(100*dv/Math.abs(x.m),1)+' %)':'')+' '+T("vs. mean")+'</i>';}
    return '<dt'+tipAttr(id)+'>'+m[1]+'</dt><dd><b>'+fmt(v,d)+'</b> '+metricUnit(m[2])+(extra||'')+deviation+'</dd>';
  };
  const at=mm=>isFinite(mm)?' <i>'+T("at {0} mm",fmt(mm,3))+'</i>':'';
  const gr=t=>'<div class="group">'+T(t)+'</div>';
  const dt=t=>'<dt>'+T(t)+'</dt>';
  const z=pressExtra(k.nr),ve=Z.ve,field=(id,f,value,extra)=>'<input id="'+id+'" data-f="'+f+'" value="'+esc(value)+'"'+(extra||'')+'>';
  let h=gr("Round")+dt("Class")+'<dd>'+classChip(classOf(p))+'</dd>'+
    '<dt><label for="dH">'+T("Case no.")+'</label></dt><dd>'+field("dH","h",z.h||"",' maxlength="12"')+'</dd>'+
    '<dt'+tipAttr("v0")+'><label for="dV">'+T("MV [{0}]",ve)+'</label></dt><dd>'+field("dV","v",finite(z.v)?inputNum(ve==="fps"?z.v*FPS_PER_MS:z.v,1):"",' inputmode="decimal"')+'</dd>'+
    '<dt'+tipAttr("cbto")+'><label for="dC">'+T("CBTO measured [mm]")+'</label></dt><dd>'+field("dC","c",finite(z.c)?inputNum(z.c,4):"",' inputmode="decimal"')+'</dd>'+
    '<dt><label for="dF">'+T("Flyer (off the group on target)")+'</label></dt><dd><input type="checkbox" id="dF" data-f="f"'+(z.f?' checked':'')+'></dd>'+
    '<dt><label for="dB">'+T("Remark")+'</label></dt><dd>'+field("dB","b",z.b||"",' maxlength="60"')+'</dd>';
  h+=gr("Seating")+row("pmittel")+row("fuege",at(a.seatMm))+row("spitze",at(a.peakMm))+
    row("steigung")+row("achse")+row("laufruhe")+row("parbeit")+
    (isFinite(a.p0)?dt("Neck tension window")+'<dd>'+T("{0} – {1} mm from contact",fmt(a.p0,3),fmt(a.p1,3))+'</dd>':'')+
    row("abfall",(isFinite(a.dropN)&&a.dropN>0?' <i>('+forceText(a.dropN)+at(a.dropMm).replace(' <i>',' ').replace('</i>','')+')</i>':''))+
    row("komp",a.compression?' <i>'+T("from {0} mm",fmt(a.compressionMm,3))+'</i>':'');
  const fl=windowList();
  if(fl.length){h+=gr("Path windows from contact");fl.forEach((_,i)=>{h+=row("f"+i);});}
  h+=gr("Seating operation")+row("kontakt")+row("tiefe")+row("fend")+
    dt("Max. force overall (incl. end stop)")+'<dd>'+forceText(k.fmaxN)+at(k.fmaxMm-(k.contact?k.contactMm:0))+'</dd>'+
    (k.holdMs?dt("Force after hold time")+'<dd>'+forceText(k.fholdN)+'</dd>'+row("relax"):'')+
    (ANALYSIS.compliance>0?row("biegung")+row("tiefeKorr"):'')+
    row("arbeit")+row("zeit")+dt("Cycle time")+'<dd>'+fmt(k.cycleTimeS,1)+' s</dd>'+
    dt("Ended by")+'<dd>'+T(REASONS[k.reason]||"?")+'</dd>'+
    dt("Samples")+'<dd>'+T("{0} at {1} SPS",k.samples,fmt(k.sps,0))+(k.lost?' <span class="warn">('+T("{0} lost",k.lost)+')</span>':'')+'</dd>'+
    dt("Curve")+'<dd>'+(p.rx?T("Raw data: {0} points, 1 step = {1} µm",p.rx.length,fmt(p.rds*1000,1))+' <button id="rawCsv">'+T("Raw data CSV")+'</button>':
      T("Pico: {0} points of {1} µm",p.x?p.x.length:0,fmt(k.d*1000,0)))+'</dd>'+
    dt("Settings")+'<dd>'+T("{0} mm/s, hold time {1} ms",fmt(k.vPress,2),k.holdMs)+'</dd>'+
    '<dt class="manage">'+T("Management")+'</dt><dd class="manage"><button class="sends" id="deletePress" title="'+
      T("Delete the cartridge from the batch: it is then missing from chart, statistics and export")+'">'+T("Delete cartridge")+'</button></dd>';
  $("details").innerHTML=h;
  $("details").querySelectorAll("[data-f]").forEach(el=>{
    el.onchange=()=>setPressExtra(k.nr,el);
    if(el.type!=="checkbox")el.onkeydown=e=>{if(e.key==="Enter")el.blur();};
    el.disabled=!extraBatch;
  });
  if($("rawCsv"))$("rawCsv").onclick=()=>rawCsv(p);
  $("deletePress").onclick=()=>deletePress(p);
  showBrief();
}
// Delete a single press (Pico: tombstone in the index, curve removed; browser: remove the raw data)
async function deletePress(p){
  const nr=p.k.nr,batch=batchId;
  if(S&&(S.busy||S.press.running)){notify(T("Drive is moving – delete only at standstill."),"warn");return;}
  if(!confirm(T("Delete cartridge {0} permanently?",nr)+"\n"+
    T("It then no longer appears in chart, statistics and export. The number is not reused.")))return;
  if(!await batchAction({a:"delete_press",id:batch,nr}))return;
  if(batchId!==batch)return;
  presses.delete(nr);hiddenPresses.delete(nr);
  dbDelete([["roh",rawKey(batch,nr)],["kurve",rawKey(batch,nr)]]);
  if(selected===nr){const rest=[...presses.keys()].filter(n=>n<nr);selected=rest.length?Math.max(...rest):Math.max(0,...presses.keys());}
  view=null;
  analyseAll();
  notify(T("Cartridge {0} deleted.",nr),"");
}
// basic values of the selected curve at the top right of the chart
function showBrief(){
  const el=$("brief"),p=presses.get(selected);
  if(!p){el.hidden=true;return;}
  const k=p.k,a=p.a,list=metrics();
  const z=id=>{const m=list.find(x=>x[0]===id);return m?'<dt'+tipAttr(id)+'>'+m[1].replace(/ \(.*\)$| gesamt$/,"")+'</dt><dd><b>'+fmt(metricValue(p,m),metricDecimals(m))+'</b> '+metricUnit(m[2])+'</dd>':'';};
  const st=k.status?'<span class="warn">'+T(STATUS[k.status]||"?")+'</span>':a.crack?'<span class="warn">⚠ '+T("Suspected crack")+'</span>':'<span class="ok">'+T("completed")+'</span>';
  const cls=classOf(p);
  el.innerHTML='<div class="briefhead">'+T("Cartridge {0}",k.nr)+'<span>'+(cls?classChip(cls)+' ':'')+st+(k.sim?' · Sim.':'')+'</span></div>'+
    '<dl>'+z("pmittel")+z("fuege")+z("spitze")+'<dt>'+T("Highest force")+'</dt><dd><b>'+fmt(toUnit(k.fmaxN),E.d)+'</b> '+E.n+'</dd>'+
    z("fend")+z("tiefe")+z("arbeit")+z("abfall")+'</dl>';
  el.hidden=false;
}
$("brief").classList.toggle("collapsed",!!lsRead("osp_brief_collapsed",false));
$("brief").onclick=()=>{const zu=!$("brief").classList.contains("collapsed");$("brief").classList.toggle("collapsed",zu);lsWrite("osp_brief_collapsed",zu);};

// ---------- Force over path chart ----------
const cv=$("plot"),ctx=cv.getContext("2d");
const fromContact=()=>$("xMode").value==="contact";
function offset(p){return fromContact()?(p.k.contact&&isFinite(p.k.contactMm)?p.k.contactMm:NaN):0;}
function liveOffset(){
  if(!fromContact())return 0;
  const limit=S?S.par.contact:1,lk=complActive()?liveCurve().x:null;
  for(let i=0;i<live.y.length;i++)if(live.y[i]>=limit)return lk?lk[i]:live.s+i*live.d;
  return NaN;
}
function visibleCurves(){
  let ks=[...presses.values()].filter(p=>p.x&&!hiddenPresses.has(p.k.nr)&&($("showAborted").checked||p.k.status===0)&&isFinite(offset(p)));
  ks.sort((a,b)=>a.k.nr-b.k.nr);
  const z=+$("showCount").value;
  if(z>0)ks=ks.slice(-z);
  const a=presses.get(selected);
  if(a&&a.x&&isFinite(offset(a))&&!ks.includes(a))ks.push(a);
  return ks;
}
function niceStep(span,n){const r=span/n,p=Math.pow(10,Math.floor(Math.log10(r))),m=r/p;return (m<1.5?1:m<3.5?2:m<7.5?5:10)*p;}
function dataRange(ks){
  let x0=Infinity,x1=-Infinity,y0=0,y1=-Infinity;
  const nk=$("zoomContact").checked;
  const include=(x,y,off,kx)=>{for(let i=0;i<x.length;i++){if(!isFinite(y[i]))continue;const xv=x[i]-off;
    if(nk&&isFinite(kx)&&xv<kx-0.3)continue;
    if(xv<x0)x0=xv;if(xv>x1)x1=xv;const v=y[i]*E.f;if(v>y1)y1=v;if(v<y0)y0=v;}};
  for(const p of ks){const off=offset(p);include(p.x,p.y,off,p.k.contact?p.k.contactMm-off:NaN);}
  const lv=liveOffset();
  if(live.running&&live.y.length&&isFinite(lv)){const l=liveCurve();include(l.x,l.y,lv,NaN);}
  if(!isFinite(x0)){x0=-1;x1=0.2;y1=10;}
  if(x1-x0<0.01){x0-=0.05;x1+=0.05;}
  if(!(y1>y0))y1=y0+10;
  const px=(x1-x0)*0.03;
  return applyAxes({x0:x0-px,x1:x1+px,y0:y0,y1:y1+(y1-y0)*0.08});
}
// Label every k-th grid line: smallest k that keeps the numbers at least minPx apart and
// makes the label distance s*k a round number (1, 2 or 5 times 10^n)
function labelDivisor(s,pxPerStep,minPx){
  const isRound=v=>{const p=Math.pow(10,Math.floor(Math.log10(v)+1e-9)),m=v/p;return [1,2,5,10].some(q=>Math.abs(m-q)<1e-6);};
  for(let k=1;k<=100000;k++)if(k*pxPerStep>=minPx&&isRound(s*k))return k;
  return Math.max(1,Math.ceil(minPx/pxPerStep));
}
// decimals needed for a label distance (0.25 -> 2, 2.5 -> 1, 5 -> 0)
function decimals(s){for(let d=0;d<4;d++){const v=s*Math.pow(10,d);if(Math.abs(v-Math.round(v))<1e-6)return d;}return 4;}
// rx/ry: fixed grid (distance of the grid lines), 0 = automatic
function axes(c,g,xLabel,yLabel,xDecimals,rx,ry){
  const st=getComputedStyle(document.documentElement),{L,T,pw,ph,x0,x1,y0,y1}=g;
  const X=v=>L+(v-x0)/(x1-x0)*pw,Y=v=>T+ph-(v-y0)/(y1-y0)*ph;
  c.font="12px system-ui,sans-serif";c.fillStyle=st.getPropertyValue("--quiet");c.strokeStyle=st.getPropertyValue("--grid");c.lineWidth=1;
  let sx=rx>0?rx:niceStep(x1-x0,8),sy=ry>0?ry:niceStep(y1-y0,5);
  while((x1-x0)/sx>Math.max(2,pw/4))sx*=10;                          // at most one grid line per 4 px
  while((y1-y0)/sy>Math.max(2,ph/4))sy*=10;
  // label only every kx-th (ky-th) line so that the numbers do not overlap
  const kx=labelDivisor(sx,sx/(x1-x0)*pw,56),ky=labelDivisor(sy,sy/(y1-y0)*ph,22);
  const line=(major,f)=>{c.globalAlpha=major?1:0.45;c.beginPath();f();c.stroke();c.globalAlpha=1;};
  c.textAlign="center";c.textBaseline="top";
  for(let i=Math.ceil(x0/sx-1e-9);i*sx<=x1+1e-9;i++){
    const v=i*sx+0,x=X(v),major=i%kx===0;   // +0: no -0
    line(major,()=>{c.moveTo(x,T);c.lineTo(x,T+ph);});
    if(major)c.fillText(fmt(v,xDecimals!==undefined?xDecimals:decimals(sx*kx)),x,T+ph+5);}
  c.textAlign="right";c.textBaseline="middle";
  for(let i=Math.ceil(y0/sy-1e-9);i*sy<=y1+1e-9;i++){
    const v=i*sy+0,y=Y(v),major=i%ky===0;
    line(major,()=>{c.moveTo(L,y);c.lineTo(L+pw,y);});
    if(major)c.fillText(fmt(v,decimals(sy*ky)),L-6,y);}
  c.textAlign="center";c.textBaseline="bottom";c.fillText(xLabel,L+pw/2,c.canvas.clientHeight-1);
  c.save();c.translate(13,T+ph/2);c.rotate(-Math.PI/2);c.textBaseline="top";c.fillText(yLabel,0,0);c.restore();
  return {X,Y,st,sx,sy};
}
function prepareCanvas(c){
  const el=c.canvas,dpr=window.devicePixelRatio||1,w=el.clientWidth,h=el.clientHeight;
  if(el.width!==Math.round(w*dpr)||el.height!==Math.round(h*dpr)){el.width=Math.round(w*dpr);el.height=Math.round(h*dpr);}
  c.setTransform(dpr,0,0,dpr,0,0);c.clearRect(0,0,w,h);
  return {w,h};
}
let gridDrawn={x:0,y:0};                                     // last drawn grid (axes dialog)
function draw(){
  requestAnimationFrame(draw);
  if(!redraw)return;
  redraw=false;
  drawNow();
}
// do not draw charts in a hidden view (width 0)
const isVisible=c=>c.clientWidth>40&&c.clientHeight>40;
function drawNow(){
  for(const [f,c] of [[drawTrend,"trend"],[drawHistogram,"hist"],[drawCorrelation,"corr"],[drawComparison,"cmp"]])
    if(isVisible($(c)))try{f();}catch(e){console.error(e);}   // an error there must not block the force-path chart
  if(!isVisible(cv))return;
  const {w,h}=prepareCanvas(ctx);
  const L=62,R=14,T0=12,B=38,pw=w-L-R,ph=h-T0-B;
  const ks=visibleCurves();
  const b=view||dataRange(ks);
  geo={L,T:T0,pw,ph,...b};
  const {X,Y,st,sx,sy}=axes(ctx,geo,fromContact()?T("Path from contact [mm]"):T("Path [mm]  (0 = die end point, + = deeper)"),T("Force [{0}]",E.n),
    undefined,axisX().grid||0,AXES.y.e===E.n?AXES.y.grid||0:0);
  gridDrawn={x:sx,y:sy};

  ctx.save();ctx.beginPath();ctx.rect(L,T0,pw,ph);ctx.clip();
  const a=presses.get(selected);
  // shade the plateau window of the selection
  if(a&&a.x&&isFinite(a.a.p0)){
    const off=offset(a)-(a.k.contactMm||0);            // path from contact -> display
    ctx.fillStyle="rgba("+st.getPropertyValue("--accentRgb")+",.07)";
    ctx.fillRect(X(a.a.p0-off),T0,X(a.a.p1-off)-X(a.a.p0-off),ph);
  }
  if(b.x0<0&&b.x1>0){ctx.setLineDash([5,5]);ctx.strokeStyle=st.getPropertyValue("--line");ctx.beginPath();ctx.moveTo(X(0),T0);ctx.lineTo(X(0),T0+ph);ctx.stroke();ctx.setLineDash([]);}
  const line=(x,y,off,color,lineWidth,dash)=>{
    ctx.strokeStyle=color;ctx.lineWidth=lineWidth;ctx.setLineDash(dash?[6,4]:[]);ctx.beginPath();let started=false;
    for(let i=0;i<y.length;i++){if(!isFinite(y[i]))continue;const px=X(x[i]-off),py=Y(y[i]*E.f);if(started)ctx.lineTo(px,py);else{ctx.moveTo(px,py);started=true;}}
    ctx.stroke();ctx.setLineDash([]);};
  const newest=Math.max(0,...ks.map(p=>p.k.nr));
  const ar=st.getPropertyValue("--accentRgb"),wr=st.getPropertyValue("--warnRgb"),fr=st.getPropertyValue("--errorRgb"),bright=st.getPropertyValue("--bright");
  for(const p of ks){
    if(p.k.nr===selected)continue;
    const color="rgba("+(p.k.status?fr+",.55":p.a.crack?wr+",.8":p.k.nr===newest?ar+",.85":ar+",.28")+")";
    line(p.x,p.y,offset(p),color,p.k.nr===newest?1.6:1.1,!!p.k.status);
  }
  if(a&&a.x&&isFinite(offset(a))){
    const off=offset(a),ok=a.k.contactMm||0,sx=v=>X(v+ok-off);    // sx: path from contact -> pixels
    const ax=a.rx||a.x,ay=a.ry||a.y;                                  // selection in full resolution
    line(ax,ay,off,bright,2.4,false);
    const aa=a.a;
    if(isFinite(aa.slope)){                                          // plateau line
      ctx.strokeStyle=st.getPropertyValue("--accent");ctx.lineWidth=1.5;ctx.setLineDash([4,3]);ctx.beginPath();
      ctx.moveTo(sx(aa.p0),Y((aa.intercept+aa.slope*aa.p0)*E.f));ctx.lineTo(sx(aa.p1),Y((aa.intercept+aa.slope*aa.p1)*E.f));
      ctx.stroke();ctx.setLineDash([]);
    }
    ctx.fillStyle=bright;
    if(isFinite(aa.seatN)){ctx.beginPath();ctx.arc(sx(aa.seatMm),Y(aa.seatN*E.f),4.5,0,7);ctx.fill();}
    if(isFinite(aa.peakN)){const px=sx(aa.peakMm),py=Y(aa.peakN*E.f);
      ctx.beginPath();ctx.moveTo(px,py-9);ctx.lineTo(px-5,py-2);ctx.lineTo(px+5,py-2);ctx.closePath();ctx.fill();}
    if(aa.dropN>0&&isFinite(aa.dropMm)){                             // ✕ at the start of the largest force drop
      let fy=NaN;
      for(let i=0;i<ax.length;i++)if(isFinite(ay[i])&&ax[i]-ok>=aa.dropMm){fy=ay[i];break;}
      if(isFinite(fy)){const px=sx(aa.dropMm),qy=Y(fy*E.f);
        ctx.strokeStyle=aa.crack?st.getPropertyValue("--error"):bright;ctx.lineWidth=2;
        ctx.beginPath();ctx.moveTo(px-5,qy-5);ctx.lineTo(px+5,qy+5);ctx.moveTo(px+5,qy-5);ctx.lineTo(px-5,qy+5);ctx.stroke();}
    }
  }
  const lv=liveOffset();
  if(live.running&&live.y.length&&isFinite(lv)){const l=liveCurve();line(l.x,l.y,lv,st.getPropertyValue("--warn"),2.2,false);}
  ctx.restore();
}
function mouseValues(e,g,el){const r=el.getBoundingClientRect();const mx=e.clientX-r.left,my=e.clientY-r.top;
  return {mx,my,x:g.x0+(mx-g.L)/g.pw*(g.x1-g.x0),y:g.y1-(my-g.T)/g.ph*(g.y1-g.y0)};}
let drag=null;
cv.addEventListener("wheel",e=>{
  if(!geo)return;e.preventDefault();
  const m=mouseValues(e,geo,cv),k=e.deltaY>0?1.25:0.8,b=geo;
  view={x0:m.x-(m.x-b.x0)*k,x1:m.x+(b.x1-m.x)*k,y0:e.shiftKey?b.y0:m.y-(m.y-b.y0)*k,y1:e.shiftKey?b.y1:m.y+(b.y1-m.y)*k};
  redraw=true;
},{passive:false});
cv.addEventListener("pointerdown",e=>{if(!geo||e.button!==0)return;drag={cx:e.clientX,cy:e.clientY,b:{x0:geo.x0,x1:geo.x1,y0:geo.y0,y1:geo.y1},path:0};cv.setPointerCapture(e.pointerId);});
cv.addEventListener("pointermove",e=>{
  if(geo){const m=mouseValues(e,geo,cv);$("mouse").textContent=T("Path {0} mm · force {1}",fmt(m.x,3),fmt(m.y,E.d)+" "+E.n);}
  if(!drag)return;
  const dx=e.clientX-drag.cx,dy=e.clientY-drag.cy;drag.path=Math.max(drag.path,Math.abs(dx)+Math.abs(dy));
  if(drag.path<4)return;
  const b=drag.b,fx=(b.x1-b.x0)/geo.pw,fy=(b.y1-b.y0)/geo.ph;
  view={x0:b.x0-dx*fx,x1:b.x1-dx*fx,y0:b.y0+dy*fy,y1:b.y1+dy*fy};redraw=true;
});
cv.addEventListener("pointerup",e=>{
  const z=drag;drag=null;
  if(!z||z.path>=4||!geo)return;
  // click: select the nearest curve
  const m=mouseValues(e,geo,cv),X=v=>geo.L+(v-geo.x0)/(geo.x1-geo.x0)*geo.pw,Y=v=>geo.T+geo.ph-(v-geo.y0)/(geo.y1-geo.y0)*geo.ph;
  let best=0,bd=16;
  for(const p of visibleCurves()){
    const off=offset(p);
    for(let i=0;i<p.x.length;i++){if(!isFinite(p.y[i]))continue;const px=X(p.x[i]-off);if(Math.abs(px-m.mx)>bd)continue;
      const d=Math.hypot(px-m.mx,Y(p.y[i]*E.f)-m.my);if(d<bd){bd=d;best=p.k.nr;}}
  }
  if(best)selectPress(best);
});
cv.addEventListener("pointercancel",()=>{drag=null;});
cv.addEventListener("dblclick",()=>{view=null;redraw=true;});
window.addEventListener("resize",()=>{redraw=true;});
if(window.ResizeObserver)new ResizeObserver(()=>{redraw=true;}).observe($("plotfl"));

// ---------- Colour scheme: "" = like the system, "light", "dark" (applies to all pages, stored in the browser) ----------
const darkSystem=window.matchMedia?window.matchMedia("(prefers-color-scheme: dark)"):null;
function currentTheme(){const t=document.documentElement.dataset.theme||"";return t||(darkSystem&&!darkSystem.matches?"light":"dark");}
function setTheme(t){
  if(t)document.documentElement.dataset.theme=t;else delete document.documentElement.dataset.theme;
  try{localStorage.setItem("osp_theme",t);}catch(e){}
  document.querySelectorAll(".themepick button").forEach(b=>b.classList.toggle("active",b.dataset.t===t));
  redraw=true;
}
document.querySelectorAll(".themepick button").forEach(b=>b.onclick=()=>setTheme(b.dataset.t));
$("themeButton").onclick=()=>setTheme(currentTheme()==="dark"?"light":"dark");
if(darkSystem&&darkSystem.addEventListener)darkSystem.addEventListener("change",()=>{redraw=true;});
setTheme(document.documentElement.dataset.theme||"");

// ---------- Developer mode: simulation, scale & drive, log (applies to all pages, stored in the browser) ----------
function developer(){try{return localStorage.getItem("osp_developer")==="1";}catch(e){return false;}}
function setDeveloper(on){
  try{if(on)localStorage.setItem("osp_developer","1");else localStorage.removeItem("osp_developer");}catch(e){}
  document.body.classList.toggle("dev",on);$("devMode").checked=on;
}
$("devMode").onchange=e=>setDeveloper(e.target.checked);
setDeveloper(developer());

// ---------- Views Seating / Analysis / Settings (hash; jump targets inside a view open that view) ----------
const PAGES=["range","seating","analysis","settings"];
const START_PAGE=document.body.classList.contains("companion")?"range":"seating";   // start view: the range in the companion
function showPage(name){
  if(name==="range"&&START_PAGE!=="range")name="seating";     // the range view only exists in the companion
  document.querySelectorAll("section.page").forEach(s=>s.classList.toggle("active",s.dataset.page===name));
  document.querySelectorAll("nav.main a").forEach(a=>a.classList.toggle("active",a.dataset.page===name));
  redraw=true;
  if(name==="range")setTimeout(()=>{try{showRange();}catch(e){console.error(e);}},0);
}
const OLD_HASH={setzen:"seating",auswertung:"analysis",einstellungen:"settings",stand:"range",sitzungen:"batches"};   // old bookmarks
function applyHash(){
  let h=decodeURIComponent(location.hash.slice(1));
  h=OLD_HASH[h]||h;
  if(!h||PAGES.includes(h)){showPage(h||START_PAGE);if(h)window.scrollTo(0,0);return;}
  const el=document.getElementById(h),s=el&&el.closest("section.page");
  showPage(s?s.dataset.page:START_PAGE);
  if(el)setTimeout(()=>el.scrollIntoView({behavior:"smooth",block:"start"}),0);
}
window.addEventListener("hashchange",applyHash);
applyHash();
$("batchButton").onclick=()=>batchDialog();

// ---------- Trend over the presses ----------
const tcv=$("trend"),tctx=tcv.getContext("2d");
function fillTrendSelect(){
  const sel=$("trendMetric"),old=sel.value||lsRead("osp_trend","fuege");
  sel.innerHTML=metrics().map(m=>'<option value="'+m[0]+'">'+esc(m[1])+'</option>').join("");
  sel.value=[...sel.options].some(o=>o.value===old)?old:"fuege";
}
function trendPoints(){
  const m=metrics().find(x=>x[0]===$("trendMetric").value);
  if(!m)return {m:null,pk:[]};
  const pk=[...presses.values()].filter(p=>p.k.status===0&&p.x).map(p=>({nr:p.k.nr,v:metricValue(p,m),crack:p.a.crack,cls:classOf(p)}))
    .filter(q=>isFinite(q.v)).sort((a,b)=>a.nr-b.nr);
  return {m,pk};
}
function drawTrend(){
  const {w,h}=prepareCanvas(tctx);
  const {m,pk}=trendPoints();
  trendGeo=null;
  if(!m||!pk.length){tctx.fillStyle=getComputedStyle(document.documentElement).getPropertyValue("--quiet");tctx.font="13px system-ui,sans-serif";tctx.fillText(T("no evaluated cartridges yet"),70,40);return;}
  const n=pk.length,mean=pk.reduce((a,q)=>a+q.v,0)/n,s=n>1?Math.sqrt(pk.reduce((a,q)=>a+(q.v-mean)*(q.v-mean),0)/(n-1)):0;
  let y0=Math.min(...pk.map(q=>q.v)),y1=Math.max(...pk.map(q=>q.v));
  if(n>=3){y0=Math.min(y0,mean-3*s);y1=Math.max(y1,mean+3*s);}
  const sk=SORT&&SORT.ok&&SORT.m[0]===m[0],sf=isForce(m[2])?E.f:1;   // sorting metric: show the class limits
  if(sk){y0=Math.min(y0,SORT.bLo*sf);y1=Math.max(y1,SORT.bHi*sf);}
  if(!(y1>y0)){y0-=1;y1+=1;}
  const pad=(y1-y0)*0.08;
  const L=62,R=14,T0=10,B=34;
  trendGeo={L,T:T0,pw:w-L-R,ph:h-T0-B,x0:pk[0].nr-0.5,x1:pk[n-1].nr+0.5,y0:y0-pad,y1:y1+pad,pk};
  const {X,Y,st}=axes(tctx,trendGeo,T("Cartridge no."),m[1]+" ["+metricUnit(m[2])+"]",0);
  tctx.save();tctx.beginPath();tctx.rect(L,T0,trendGeo.pw,trendGeo.ph);tctx.clip();
  const hl=(v,dash)=>{tctx.strokeStyle=st.getPropertyValue("--accent");tctx.lineWidth=1;tctx.setLineDash(dash?[5,4]:[]);
    tctx.beginPath();tctx.moveTo(L,Y(v));tctx.lineTo(L+trendGeo.pw,Y(v));tctx.stroke();tctx.setLineDash([]);};
  hl(mean,false);
  if(n>=3&&s>0){hl(mean+3*s,true);hl(mean-3*s,true);}
  if(sk){
    const graph=(v,color)=>{tctx.strokeStyle=color;tctx.lineWidth=1.2;tctx.setLineDash([2,3]);tctx.beginPath();tctx.moveTo(L,Y(v*sf));tctx.lineTo(L+trendGeo.pw,Y(v*sf));tctx.stroke();tctx.setLineDash([]);};
    graph(SORT.aLo,st.getPropertyValue("--ok"));graph(SORT.aHi,st.getPropertyValue("--ok"));
    graph(SORT.bLo,st.getPropertyValue("--warn"));graph(SORT.bHi,st.getPropertyValue("--warn"));
  }
  tctx.strokeStyle="rgba("+st.getPropertyValue("--accentRgb")+",.35)";tctx.lineWidth=1;tctx.beginPath();
  pk.forEach((q,i)=>{const x=X(q.nr),y=Y(q.v);if(i)tctx.lineTo(x,y);else tctx.moveTo(x,y);});tctx.stroke();
  const CLASS_VAR={A:"--ok",B:"--warn",C:"--error"};
  for(const q of pk){
    const out=n>=3&&s>0&&Math.abs(q.v-mean)>3*s;
    tctx.fillStyle=q.nr===selected?st.getPropertyValue("--bright"):sk&&q.cls?st.getPropertyValue(CLASS_VAR[q.cls]):(q.crack||out)?st.getPropertyValue("--warn"):st.getPropertyValue("--accent");
    tctx.beginPath();tctx.arc(X(q.nr),Y(q.v),q.nr===selected?5:3.2,0,7);tctx.fill();
  }
  tctx.restore();
  const d=metricDecimals(m);
  $("trendSub").textContent=T("Mean")+" "+fmt(mean,d)+" · σ "+fmt(s,d+1)+" "+metricUnit(m[2])+" · n = "+n+
    " · "+(sk?T("dashed: ±3σ, dotted: limits of class A and B, colour = class · click: select cartridge"):
    T("dashed: ±3σ, orange: outside ±3σ or suspected crack · click: select cartridge"));
}
tcv.addEventListener("click",e=>{
  if(!trendGeo)return;
  const m=mouseValues(e,trendGeo,tcv);
  let best=0,bd=Infinity;
  for(const q of trendGeo.pk){const d=Math.abs(q.nr-m.x);if(d<bd){bd=d;best=q.nr;}}
  if(best&&bd<Math.max(1,(trendGeo.x1-trendGeo.x0)/40))selectPress(best);
});

// ---------- Distribution of the sorting metric (histogram with class limits) ----------
const hctx=$("hist").getContext("2d");
const CLASS_COLOR={A:"--ok",B:"--warn",C:"--error","":"--accent"};
function emptyText(c,t){c.fillStyle=getComputedStyle(document.documentElement).getPropertyValue("--quiet");c.font="13px system-ui,sans-serif";c.fillText(t,70,40);}
function drawHistogram(){
  const {w,h}=prepareCanvas(hctx);
  if(!SORT)computeSort();
  const m=SORT.m,f=isForce(m[2])?E.f:1,d=metricDecimals(m),u=metricUnit(m[2]);
  const v=[...presses.values()].filter(p=>p.k.status===0&&p.x).map(p=>m[4](p)).filter(finite).map(x=>x*f);
  if(v.length<2){emptyText(hctx,T("no evaluated cartridges yet"));$("histSub").textContent="";return;}
  let x0=Math.min(...v),x1=Math.max(...v);
  if(SORT.ok){x0=Math.min(x0,SORT.bLo*f);x1=Math.max(x1,SORT.bHi*f);}
  if(!(x1>x0)){x0-=1;x1+=1;}
  const nb=Math.max(6,Math.min(30,Math.round(1.5*Math.sqrt(v.length))+3)),bw=(x1-x0)/nb,counts=new Array(nb).fill(0);
  for(const x of v)counts[Math.min(nb-1,Math.floor((x-x0)/bw))]++;
  const ymax=Math.max(...counts),st=getComputedStyle(document.documentElement);
  const L=46,R=14,T0=10,B=34,g={L,T:T0,pw:w-L-R,ph:h-T0-B,x0:x0-bw/2,x1:x1+bw/2,y0:0,y1:ymax*1.15+0.5};
  const {X,Y}=axes(hctx,g,m[1]+" ["+u+"]",T("Count"),undefined,0,ymax<=12?1:0);
  hctx.save();hctx.beginPath();hctx.rect(L,T0,g.pw,g.ph);hctx.clip();
  for(let i=0;i<nb;i++){
    if(!counts[i])continue;
    const a=x0+i*bw;
    hctx.fillStyle=st.getPropertyValue(CLASS_COLOR[classFor((a+bw/2)/f)]);hctx.globalAlpha=0.75;
    hctx.fillRect(X(a)+1,Y(counts[i]),Math.max(1,X(a+bw)-X(a)-2),Y(0)-Y(counts[i]));
  }
  hctx.globalAlpha=1;
  const vl=(x,color,dash)=>{hctx.strokeStyle=color;hctx.lineWidth=1.4;hctx.setLineDash(dash);hctx.beginPath();hctx.moveTo(X(x),T0);hctx.lineTo(X(x),T0+g.ph);hctx.stroke();hctx.setLineDash([]);};
  if(SORT.ok){
    vl(SORT.ref*f,st.getPropertyValue("--accent"),[]);
    for(const [x,c] of [[SORT.aLo,"--ok"],[SORT.aHi,"--ok"],[SORT.bLo,"--warn"],[SORT.bHi,"--warn"]])vl(x*f,st.getPropertyValue(c),[4,3]);
  }
  hctx.restore();
  const s=shortStats(v);
  $("histSub").textContent="n = "+s.n+" · "+T("Mean")+" "+fmt(s.mean,d)+" · Median "+fmt(median(v),d)+" · SD "+fmt(s.s,d+1)+" · ES "+fmt(s.es,d)+" "+u;
}

// ---------- Strings: sorting metric (and v0) per N valid presses ----------
$("stringSize").onchange=()=>{const n=Math.round(toNum($("stringSize").value));if(n>=2&&n<=100){lsWrite("osp_string",n);showStrings();}};
function showStrings(){
  const N=Math.max(2,Math.min(100,Math.round(+lsRead("osp_string",10))||10));
  if(document.activeElement!==$("stringSize"))$("stringSize").value=N;
  const ok=[...presses.values()].filter(p=>p.k.status===0&&p.x).sort((a,b)=>a.k.nr-b.k.nr);
  if(ok.length<2){$("strings").innerHTML='<div class="sub">'+T("no evaluated cartridges yet")+'</div>';return;}
  const m=SORT.m,d=metricDecimals(m),vm=metrics().find(x=>x[0]==="v0"),hasV=ok.some(p=>isFinite(metricValue(p,vm)));
  let h='<table><thead><tr><th>'+T("String")+'</th><th>'+T("Cartridges")+'</th><th>n</th><th'+tipAttr(m[0])+'>'+esc(m[1])+' ['+metricUnit(m[2])+']</th><th>SD</th><th>ES</th>'+
    (hasV?'<th>v0 ['+Z.ve+']</th><th>SD v0</th><th>ES v0</th>':'')+'<th>A / B / '+T("Reject")+'</th></tr></thead><tbody>';
  for(let i=0;i<ok.length;i+=N){
    const g=ok.slice(i,i+N),a=shortStats(g.map(p=>metricValue(p,m))),v=hasV?shortStats(g.map(p=>metricValue(p,vm))):null,c={A:0,B:0,C:0};
    for(const p of g){const k=classOf(p);if(k)c[k]++;}
    h+='<tr><td>'+(i/N+1)+'</td><td>'+g[0].k.nr+' – '+g[g.length-1].k.nr+'</td><td>'+g.length+'</td><td><b>'+(a?fmt(a.mean,d):"–")+'</b></td><td>'+
      (a?fmt(a.s,d+1):"–")+'</td><td>'+(a?fmt(a.es,d):"–")+'</td>'+
      (hasV?'<td>'+(v?fmt(v.mean,1):"–")+'</td><td>'+(v?fmt(v.s,1):"–")+'</td><td>'+(v?fmt(v.es,1):"–")+'</td>':'')+
      '<td>'+(SORT.ok?c.A+' / '+c.B+' / '+c.C:"–")+'</td></tr>';
  }
  $("strings").innerHTML=h+'</tbody></table>';
}

// ---------- Correlation metric ↔ muzzle velocity ----------
const kctx=$("corr").getContext("2d");
let kgeo=null;
$("corrMetric").onchange=()=>{lsWrite("osp_correlation",$("corrMetric").value);redraw=true;};
$("vUnit").onchange=()=>{if(!extraBatch)return;Z.ve=$("vUnit").value==="fps"?"fps":"m/s";saveExtra();fillTrendSelect();refreshViews();};
function showCorrelation(){
  const sel=$("corrMetric"),l=sortMetrics(),old=lsRead("osp_correlation","")||Z.sort.kw;
  sel.innerHTML=l.map(m=>'<option value="'+m[0]+'">'+esc(m[1])+'</option>').join("");
  sel.value=l.some(m=>m[0]===old)?old:sortMetric()[0];
  $("vUnit").value=Z.ve;$("vUnit").disabled=!extraBatch;$("chronoOpen").disabled=!extraBatch;
}
function correlationData(){
  const l=metrics(),m=l.find(x=>x[0]===$("corrMetric").value)||sortMetric(),vm=l.find(x=>x[0]==="v0");
  const all=[...presses.values()].filter(p=>p.k.status===0&&p.x);
  const pk=all.map(p=>({nr:p.k.nr,x:metricValue(p,m),y:metricValue(p,vm),cls:classOf(p),fl:!!pressExtra(p.k.nr).f})).filter(q=>isFinite(q.x)&&isFinite(q.y));
  return {m,vm,pk,all};
}
function drawCorrelation(){
  prepareCanvas(kctx);kgeo=null;
  if(!SORT)computeSort();
  const w=kctx.canvas.clientWidth,h=kctx.canvas.clientHeight;
  const {m,vm,pk,all}=correlationData(),st=getComputedStyle(document.documentElement);
  // SD of the velocity: all, class A only, without rejects
  const vs=sel=>shortStats(all.filter(sel).map(p=>metricValue(p,vm)));
  const va=vs(()=>true),vA=vs(p=>classOf(p)==="A"),vAB=vs(p=>{const k=classOf(p);return k==="A"||k==="B";});
  const sdText=va&&va.n>=2?T("SD MV: all {0} (n {1})",fmt(va.s,1),va.n)+(SORT.ok&&vA&&vA.n>=2?" · "+T("class A {0} (n {1})",fmt(vA.s,1),vA.n):"")+
    (SORT.ok&&vAB&&vAB.n>=2?" · "+T("A+B {0} (n {1})",fmt(vAB.s,1),vAB.n):"")+" "+Z.ve:"";
  if(pk.length<3){
    emptyText(kctx,T("At least 3 cartridges with MV needed"));
    $("corrSub").textContent=T("Import velocities with “Import chronograph …” or enter them in the cartridge details.")+(sdText?" "+sdText:"");
    return;
  }
  const n=pk.length,mx=pk.reduce((s,q)=>s+q.x,0)/n,my=pk.reduce((s,q)=>s+q.y,0)/n;
  let sxx=0,sxy=0,syy=0;
  for(const q of pk){sxx+=(q.x-mx)**2;sxy+=(q.x-mx)*(q.y-my);syy+=(q.y-my)**2;}
  const b=sxx>0?sxy/sxx:NaN,r=sxx>0&&syy>0?sxy/Math.sqrt(sxx*syy):NaN;
  let x0=Math.min(...pk.map(q=>q.x)),x1=Math.max(...pk.map(q=>q.x)),y0=Math.min(...pk.map(q=>q.y)),y1=Math.max(...pk.map(q=>q.y));
  if(!(x1>x0)){x0-=1;x1+=1;}if(!(y1>y0)){y0-=1;y1+=1;}
  const px=(x1-x0)*0.08,py=(y1-y0)*0.1,L=62,R=14,T0=10,B=34;
  kgeo={L,T:T0,pw:w-L-R,ph:h-T0-B,x0:x0-px,x1:x1+px,y0:y0-py,y1:y1+py,pk};
  const {X,Y}=axes(kctx,kgeo,m[1]+" ["+metricUnit(m[2])+"]","v0 ["+Z.ve+"]");
  kctx.save();kctx.beginPath();kctx.rect(L,T0,kgeo.pw,kgeo.ph);kctx.clip();
  if(isFinite(b)){kctx.strokeStyle=st.getPropertyValue("--accent");kctx.lineWidth=1.3;kctx.setLineDash([5,4]);kctx.beginPath();
    kctx.moveTo(X(kgeo.x0),Y(my+b*(kgeo.x0-mx)));kctx.lineTo(X(kgeo.x1),Y(my+b*(kgeo.x1-mx)));kctx.stroke();kctx.setLineDash([]);}
  for(const q of pk){
    kctx.fillStyle=q.nr===selected?st.getPropertyValue("--bright"):st.getPropertyValue(CLASS_COLOR[q.cls]);
    kctx.beginPath();kctx.arc(X(q.x),Y(q.y),q.nr===selected?5.5:3.6,0,7);kctx.fill();
    if(q.fl){kctx.strokeStyle=st.getPropertyValue("--error");kctx.lineWidth=1.6;kctx.beginPath();kctx.arc(X(q.x),Y(q.y),7,0,7);kctx.stroke();}
  }
  kctx.restore();
  $("corrSub").textContent="n = "+n+" · r = "+fmt(r,2)+" · R² = "+fmt(r*r,2)+" · "+
    T("slope {0} {1} per {2}",fmt(b,isForce(m[2])?2:3),Z.ve,metricUnit(m[2]))+(sdText?" · "+sdText:"")+" · "+T("Ring: flyer · click: select cartridge");
}
$("corr").addEventListener("click",e=>{
  if(!kgeo)return;
  const r=$("corr").getBoundingClientRect(),mx=e.clientX-r.left,my=e.clientY-r.top;
  const X=v=>kgeo.L+(v-kgeo.x0)/(kgeo.x1-kgeo.x0)*kgeo.pw,Y=v=>kgeo.T+kgeo.ph-(v-kgeo.y0)/(kgeo.y1-kgeo.y0)*kgeo.ph;
  let best=0,bd=14;
  for(const q of kgeo.pk){const d=Math.hypot(X(q.x)-mx,Y(q.y)-my);if(d<bd){bd=d;best=q.nr;}}
  if(best)selectPress(best);
});

// ---------- Chronograph import (CSV: Garmin Xero, LabRadar, own lists) ----------
let chrono=null;
function parseChrono(text){
  const lines=text.split(/\r?\n/).map(z=>z.trim()).filter(z=>z);
  if(!lines.length)return null;
  let sep=",",best=-1;                                       // separator: present in most lines
  for(const c of [";","\t",","]){const n=lines.filter(z=>z.includes(c)).length;if(n>best){best=n;sep=c;}}
  const splitLine=z=>{const o=[];let cur="",q=false;
    for(const ch of z){if(ch==='"'){q=!q;continue;}if(ch===sep&&!q){o.push(cur.trim());cur="";}else cur+=ch;}
    o.push(cur.trim());return o;};
  const cells=lines.map(splitLine);
  // Decimal separator of the file: counted from unambiguous numbers ("1.014,3", "0,8" or "1,014.3", "0.8");
  // without a hint the comma for ; or tab, the point for ,. Garmin Xero (German) writes , as separator
  // and "1.014,3" in quotes.
  const raw=s=>String(s===undefined?"":s).replace(/[\s'’]/g,"");
  let de=0,en=0;
  for(const r of cells)for(const x of r){
    const s=raw(x);
    if(/^[-+]?\d{1,3}(\.\d{3})+,\d+$/.test(s)||/^[-+]?\d+,(\d{1,2}|\d{4,})$/.test(s))de++;
    else if(/^[-+]?\d{1,3}(,\d{3})+\.\d+$/.test(s)||/^[-+]?\d+\.(\d{1,2}|\d{4,})$/.test(s))en++;
  }
  const decimalComma=de>en||(de===en&&sep!==",");            // true: the comma is the decimal separator
  const num=s=>{
    s=raw(s);
    s=decimalComma?s.replace(/\./g,"").replace(",","."):s.replace(/,/g,"");   // remove thousands separators
    return /^[-+]?\d+(\.\d+)?$/.test(s)?parseFloat(s):NaN;
  };
  // Shot lines: the first field is the shot number; otherwise all lines with at least one number
  let data=cells.filter(r=>r.length>1&&/^\d+$/.test(r[0]));
  if(data.length<2)data=cells.filter(r=>r.some(x=>isFinite(num(x))));
  if(!data.length)return null;
  const i0=cells.indexOf(data[0]);
  let headerCells=[];
  for(let i=i0-1;i>=0;i--)if(cells[i].some(x=>/[A-Za-z]/.test(x))){headerCells=cells[i];break;}
  const lineWidth=Math.max(...data.map(r=>r.length)),columns=[];
  for(let c=0;c<lineWidth;c++){
    const v=data.map(r=>num(r[c])).filter(x=>isFinite(x));
    if(v.length<Math.max(1,data.length*0.6))continue;
    const mean=v.reduce((a,b)=>a+b,0)/v.length;
    columns.push({c,name:headerCells[c]||T("Column {0}",c+1),mean,plausible:mean>=150&&mean<=5000});
  }
  return columns.length?{data,columns,num}:null;
}
function analyseChrono(){
  chrono=parseChrono($("chText").value);
  const sel=$("chColumn");
  if(!chrono){sel.innerHTML="";showChronoInfo();return;}
  sel.innerHTML=chrono.columns.map(s=>'<option value="'+s.c+'">'+esc(s.name)+' ('+T("mean {0}",fmt(s.mean,1))+')</option>').join("");
  const v=chrono.columns.find(s=>s.plausible&&/speed|veloc|geschw|tempo|v0|vel|fps|mps|m\/s/i.test(s.name))||chrono.columns.find(s=>s.plausible&&s.c>0)||chrono.columns[0];
  sel.value=String(v.c);
  guessChronoUnit();
  const without=[...presses.values()].filter(p=>p.k.status===0&&!finite(pressExtra(p.k.nr).v)).map(p=>p.k.nr);
  const valid=[...presses.values()].filter(p=>p.k.status===0).map(p=>p.k.nr);
  $("chFrom").value=without.length?Math.min(...without):valid.length?Math.min(...valid):1;
  showChronoInfo();
}
function guessChronoUnit(){
  if(!chrono)return;
  const s=chrono.columns.find(x=>x.c===+$("chColumn").value);if(!s)return;
  $("chUnit").value=/fps|ft\/s|ft\b/i.test(s.name)?"fps":/m\/s|mps/i.test(s.name)?"m/s":s.mean>1300?"fps":"m/s";
}
function chronoMapping(){
  if(!chrono)return null;
  const c=+$("chColumn").value,fps=$("chUnit").value==="fps",from=Math.round(toNum($("chFrom").value))||1;
  const values=chrono.data.map(r=>{const x=chrono.num(r[c]);return isFinite(x)&&x>0?(fps?x/FPS_PER_MS:x):NaN;});
  const target=[...presses.values()].filter(p=>p.k.status===0&&p.k.nr>=from).map(p=>p.k.nr).sort((a,b)=>a-b);
  return {values,target,n:Math.min(values.length,target.length)};
}
function showChronoInfo(){
  const z=chronoMapping();
  $("chOk").disabled=!z||!z.n||!extraBatch;
  if(!z){$("chInfo").textContent=$("chText").value.trim()?T("No column with numbers found."):" ";return;}
  const good=z.values.filter(x=>isFinite(x)),s=shortStats(good.map(x=>Z.ve==="fps"?x*FPS_PER_MS:x));
  let t=T("{0} shots found",z.values.length)+(s?" ("+T("Mean")+" "+fmt(s.mean,1)+" · SD "+fmt(s.s,1)+" · ES "+fmt(s.es,1)+" "+Z.ve+")":"");
  t+=z.n?" → "+T("Cartridges {0} to {1}",z.target[0],z.target[z.n-1]):"";
  if(z.values.length>z.target.length)t+=" · "+T("{0} more shots than valid cartridges from this number on – the rest is ignored.",z.values.length-z.target.length);
  $("chInfo").textContent=t;
}
$("chronoOpen").onclick=()=>{$("chFile").value="";analyseChrono();$("chronoDlg").showModal();};
$("chFile").onchange=()=>{const f=$("chFile").files[0];if(!f)return;const r=new FileReader();r.onload=()=>{$("chText").value=String(r.result);analyseChrono();};r.readAsText(f);};
$("chText").oninput=analyseChrono;
$("chColumn").onchange=()=>{guessChronoUnit();showChronoInfo();};
$("chUnit").onchange=$("chFrom").oninput=showChronoInfo;
$("chClose").onclick=()=>$("chronoDlg").close();
$("chOk").onclick=()=>{
  const z=chronoMapping();if(!z||!z.n||!extraBatch)return;
  const above=$("chOverwrite").checked;
  if(!Object.values(Z.p).some(o=>finite(o.v)))Z.ve=$("chUnit").value==="fps"?"fps":"m/s";       // first values: show the unit of the file
  let n=0;
  for(let i=0;i<z.n;i++){
    const nr=z.target[i],v=z.values[i];
    if(!isFinite(v)||(!above&&finite(pressExtra(nr).v)))continue;
    Z.p[nr]=Object.assign({},Z.p[nr],{v:Math.round(v*100)/100});n++;
  }
  saveExtra();fillTrendSelect();refreshViews();
  $("chronoDlg").close();
  notify(T("{0} velocities applied.",n),"");
};

// ---------- Range (only in the companion): v0, flyer, remark cartridge by cartridge; range data, groups ----------
// Extra data "stand" (stored format): {datum date, ort place, waffe rifle, dist [m], temp [°C], druck pressure [hPa], wind,
//   notiz note, gruppen groups: [{n: cartridge numbers "1-5,7", g: group size [mm], b: remark}]}
// The current cartridge is the page's selection (selected); inputs go through setPressExtra() as in the details.
var rangeBatch=-1;                                            // batch for which the first cartridge has already been selected
function rangeFields(){return [["datum",T("Date")],["ort",T("Place")],["waffe",T("Rifle")],["dist",T("Distance [m]")],
  ["temp",T("Temperature [°C]")],["druck",T("Air pressure [hPa]")],["wind",T("Wind")],["notiz",T("Note")]];}
// Functions instead of const: showPage() may call them at start before this part of the script has run
var RANGE_NUMERIC=new Set(["dist","temp","druck"]);
function rangeData(){return Z.stand&&typeof Z.stand==="object"&&!Array.isArray(Z.stand)?Z.stand:{};}
function rangeActive(){return $("pageRange").classList.contains("active");}
function shownSpeed(v){return Z.ve==="fps"?v*FPS_PER_MS:v;}
function rangeOrder(){
  const o=$("rgOrder").value,RANK={A:0,B:1,C:2},rank=p=>{const k=classOf(p);return k in RANK?RANK[k]:3;};
  let l=[...presses.values()].filter(p=>p.k.status===0);
  if($("rgPending").checked)l=l.filter(p=>!finite(pressExtra(p.k.nr).v)||p.k.nr===selected);
  return l.sort((a,b)=>{
    if(o==="h"){const x=pressExtra(a.k.nr).h||"",y=pressExtra(b.k.nr).h||"";
      if(x!==y)return !x?1:!y?-1:x.localeCompare(y,undefined,{numeric:true});}
    else if(o==="class"&&rank(a)!==rank(b))return rank(a)-rank(b);
    return a.k.nr-b.k.nr;});
}
function rangeCurrent(){const p=presses.get(selected);return p&&p.k.status===0?p:null;}
function rangeStep(step){
  const l=rangeOrder();if(!l.length)return;
  const i=l.findIndex(p=>p.k.nr===selected),j=i<0?0:i+step;
  if(j<0||j>=l.length){notify(j<0?T("This is the first cartridge."):T("This is the last cartridge."),"");return;}
  selectPress(l[j].k.nr);
}
function showRange(){
  if(!document.body.classList.contains("companion"))return;
  const l=rangeOrder();
  if(rangeBatch!==batchId&&l.length&&rangeActive()){          // new batch: start at the first cartridge without v0
    rangeBatch=batchId;const p=l.find(q=>!finite(pressExtra(q.k.nr).v))||l[0];
    if(p.k.nr!==selected){selectPress(p.k.nr);return;}
  }
  const p=rangeCurrent(),i=p?l.indexOf(p):-1,z=p?pressExtra(p.k.nr):{},ae=document.activeElement;
  $("rgPosition").textContent=!l.length?T("no cartridges"):i>=0?T("Cartridge {0} of {1}",i+1,l.length):T("{0} cartridges",l.length);
  $("rgNumber").textContent=p?T("No. {0}",p.k.nr)+(z.h?" · "+T("case {0}",z.h):""):"–";
  const cls=p?classOf(p):"";
  $("rgClass").className="cls "+cls;$("rgClass").textContent=cls==="C"?"✕":cls||"–";
  let w="";
  if(p&&SORT&&SORT.m){const m=SORT.m,v=m[4](p);
    if(finite(v)){w=esc(m[1])+' <b>'+fmt(isForce(m[2])?v*E.f:v,metricDecimals(m))+'</b> '+metricUnit(m[2]);
      if(SORT.ok)w+=' ('+(v>=SORT.ref?"+":"")+fmt(100*(v-SORT.ref)/Math.abs(SORT.ref),1)+' %)';}}
  $("rgValue").innerHTML=w;
  $("rgVLabel").textContent=T("MV [{0}]",Z.ve);
  if(ae!==$("rgV"))$("rgV").value=finite(z.v)?inputNum(shownSpeed(z.v),1):"";
  if(ae!==$("rgRemark"))$("rgRemark").value=z.b||"";
  for(const id of ["rgV","rgRemark","rgFlyer"])$(id).disabled=!p||!extraBatch;
  $("rgFlyer").setAttribute("aria-pressed",z.f?"true":"false");$("rgFlyer").textContent=z.f?T("Flyer ✓"):T("Flyer");
  $("rgPrev").disabled=i<=0;$("rgNext").disabled=i<0||i>=l.length-1;
  $("rgChrono").disabled=!extraBatch;
  showRangeStats();showRangeData();showRangeGroups();
  if(rangeActive())drawRangeCurve(p);
}
// Velocity per class: is sorting worth it? (n, mean, SD, ES in the display unit)
function showRangeStats(){
  const valid=[...presses.values()].filter(q=>q.k.status===0);
  const row=(name,l)=>{const s=shortStats(l.map(q=>pressExtra(q.k.nr).v).filter(finite).map(shownSpeed));
    return s?'<tr><td>'+name+'</td><td>'+s.n+'</td><td><b>'+fmt(s.mean,1)+'</b></td><td>'+fmt(s.s,1)+'</td><td>'+fmt(s.es,1)+'</td></tr>':'';};
  let h=row(T("all"),valid);
  for(const k of ["A","B","C"])h+=row(classChip(k),valid.filter(q=>classOf(q)===k));
  const fl=valid.filter(q=>pressExtra(q.k.nr).f).length,pending=valid.filter(q=>!finite(pressExtra(q.k.nr).v)).length;
  $("rgStats").innerHTML=(h?'<table><thead><tr><th>'+T("Class")+'</th><th>n</th><th>'+T("Mean")+' '+Z.ve+'</th><th>SD</th><th>ES</th></tr></thead><tbody>'+h+'</tbody></table>':
    '<div class="sub">'+T("No velocities entered yet.")+'</div>')+
    '<div class="sub">'+T("{0} without MV",pending)+(fl?' · '+T("{0} flyers",fl):'')+'</div>';
}
function setRangeData(st){
  if(!extraBatch){notify(T("No active batch."),"warn");return;}
  if(Object.keys(st).length)Z.stand=st;else delete Z.stand;
  saveExtra();showRange();
}
function showRangeData(){
  const d=rangeData();
  $("rgData").querySelectorAll("[data-s]").forEach(el=>{
    if(document.activeElement!==el){const v=d[el.dataset.s];el.value=v===undefined||v===null?"":RANGE_NUMERIC.has(el.dataset.s)?inputNum(v,2):v;}
    el.disabled=!extraBatch;});
}
$("rgData").querySelectorAll("[data-s]").forEach(el=>el.onchange=()=>{
  const st=Object.assign({},rangeData()),k=el.dataset.s,v=RANGE_NUMERIC.has(k)?toNum(el.value):el.value.trim();
  if(RANGE_NUMERIC.has(k)?isFinite(v):v)st[k]=v;else delete st[k];
  setRangeData(st);
});
// Groups: list of numbers "1-5, 7" -> [1,2,3,4,5,7]
function parseNumbers(t){
  const s=new Set();
  for(const part of String(t||"").split(/[,;\s]+/)){
    const m=/^(\d+)(?:-(\d+))?$/.exec(part);if(!m)continue;
    const a=+m[1],b=m[2]?+m[2]:a;
    for(let i=Math.min(a,b);i<=Math.max(a,b)&&s.size<1000;i++)s.add(i);
  }
  return [...s];
}
function showRangeGroups(){
  const tab=$("rgGroupTable");if(tab.contains(document.activeElement))return;
  const d=rangeData(),gr=Array.isArray(d.gruppen)?d.gruppen:[],moa=+d.dist>0?+d.dist*0.29089:0;   // 1 MOA = 0.29089 mm per m
  $("rgGroupNew").disabled=!extraBatch;
  if(!gr.length){tab.innerHTML="";return;}
  let h='<thead><tr><th>'+T("Cartridges")+'</th><th>'+T("Group size [mm]")+'</th><th>'+T("Remark")+'</th><th>'+T("Analysis")+'</th><th></th></tr></thead><tbody>';
  gr.forEach((g,i)=>{
    const nrs=parseNumbers(g.n).filter(nr=>presses.has(nr)),s=shortStats(nrs.map(nr=>pressExtra(nr).v).filter(finite).map(shownSpeed));
    const cls=classSummary(nrs),mm=+g.g;
    const out=[T("{0} cartridges",nrs.length)];
    if(mm>0&&moa)out.push(fmt(mm/moa,2)+" MOA");
    if(s)out.push("v0 "+fmt(s.mean,1)+" · SD "+fmt(s.s,1)+" · ES "+fmt(s.es,1)+" "+Z.ve);
    if(cls)out.push(cls);
    h+='<tr><td><input data-i="'+i+'" data-g="n" value="'+esc(g.n||"")+'" placeholder="1-5"></td>'+
      '<td><input data-i="'+i+'" data-g="g" inputmode="decimal" value="'+(mm>0?inputNum(mm,1):"")+'"></td>'+
      '<td><input data-i="'+i+'" data-g="b" maxlength="60" value="'+esc(g.b||"")+'"></td>'+
      '<td class="sub">'+out.join(" · ")+'</td><td><button data-i="'+i+'" data-remove="1" title="'+T("Remove group")+'">✕</button></td></tr>';
  });
  tab.innerHTML=h+'</tbody>';
  tab.querySelectorAll("input,button").forEach(el=>el.disabled=!extraBatch);
}
function classSummary(nrs){
  const c={A:0,B:0,C:0};for(const nr of nrs){const p=presses.get(nr),k=p?classOf(p):"";if(k)c[k]++;}
  return ["A","B","C"].filter(k=>c[k]).map(k=>c[k]+"× "+classLabel(k)).join(", ");
}
function editGroups(f){
  const st=Object.assign({},rangeData()),gr=(Array.isArray(st.gruppen)?st.gruppen:[]).map(x=>Object.assign({},x));
  f(gr);
  if(gr.length)st.gruppen=gr;else delete st.gruppen;
  setRangeData(st);
}
$("rgGroupTable").addEventListener("change",e=>{
  const el=e.target,i=+el.dataset.i,f=el.dataset.g;if(!f)return;
  editGroups(gr=>{const o=gr[i]||{},v=f==="g"?toNum(el.value):el.value.trim();
    if(f==="g"?isFinite(v)&&v>0:v)o[f]=f==="g"?Math.round(v*10)/10:v;else delete o[f];gr[i]=o;});
  el.blur();
});
$("rgGroupTable").addEventListener("click",e=>{const b=e.target.closest("button[data-remove]");if(b)editGroups(gr=>gr.splice(+b.dataset.i,1));});
$("rgGroupNew").onclick=()=>editGroups(gr=>{                  // the next group continues after the last one (same size)
  const l=gr.length?parseNumbers(gr[gr.length-1].n):[],n=l.length||5,a=l.length?Math.max(...l)+1:1;
  gr.push({n:a+"-"+(a+n-1)});});
// Curve of the current cartridge over the other valid cartridges (path from contact)
function drawRangeCurve(p){
  const cv=$("rgCurve"),ctx=cv.getContext("2d"),dpr=window.devicePixelRatio||1,W=cv.clientWidth,H=cv.clientHeight;
  if(!W||!H)return;
  cv.width=Math.round(W*dpr);cv.height=Math.round(H*dpr);ctx.setTransform(dpr,0,0,dpr,0,0);ctx.clearRect(0,0,W,H);
  const st=getComputedStyle(document.documentElement),color=n=>st.getPropertyValue(n).trim();
  const l=[...presses.values()].filter(q=>q.k.status===0&&q.x),from=q=>q.k.contact?q.k.contactMm:0;
  if(!l.length)return;
  let x1=0,y1=0;
  for(const q of l){const o=from(q);for(let i=0;i<q.x.length;i++)if(isFinite(q.y[i])){x1=Math.max(x1,q.x[i]-o);y1=Math.max(y1,q.y[i]);}}
  const x0=-0.2;if(!(x1>x0)||!(y1>0))return;
  const px=x=>6+(x-x0)/(x1-x0)*(W-12),py=y=>H-6-y/y1*(H-12);
  const line=(q,f,b)=>{ctx.strokeStyle=f;ctx.lineWidth=b;ctx.beginPath();let on=false;const o=from(q);
    for(let i=0;i<q.x.length;i++){if(!isFinite(q.y[i])||q.x[i]-o<x0){on=false;continue;}
      if(on)ctx.lineTo(px(q.x[i]-o),py(q.y[i]));else{ctx.moveTo(px(q.x[i]-o),py(q.y[i]));on=true;}}
    ctx.stroke();};
  ctx.globalAlpha=0.35;for(const q of l)if(q!==p)line(q,color("--accent"),1);
  ctx.globalAlpha=1;if(p&&p.x)line(p,color("--bright"),2.5);
}
$("rgNext").onclick=()=>rangeStep(1);
$("rgPrev").onclick=()=>rangeStep(-1);
$("rgOrder").value=lsRead("osp_range_order","nr");
$("rgOrder").onchange=()=>{lsWrite("osp_range_order",$("rgOrder").value);showRange();};
$("rgPending").onchange=showRange;
$("rgV").onchange=$("rgRemark").onchange=e=>{const p=rangeCurrent();if(p)setPressExtra(p.k.nr,e.target);};
// Enter in the v0 field: save and go to the next cartridge, the field stays ready for the next input
$("rgV").onkeydown=e=>{
  if(e.key!=="Enter")return;
  e.preventDefault();
  const p=rangeCurrent();if(p)setPressExtra(p.k.nr,$("rgV"));
  $("rgV").blur();rangeStep(1);$("rgV").focus();$("rgV").select();
};
$("rgRemark").onkeydown=e=>{if(e.key==="Enter")$("rgRemark").blur();};
$("rgFlyer").onclick=()=>{const p=rangeCurrent();if(p)setPressExtra(p.k.nr,{dataset:{f:"f"},checked:!pressExtra(p.k.nr).f});};
$("rgChrono").onclick=()=>$("chronoOpen").click();
window.addEventListener("resize",()=>{if(rangeActive())drawRangeCurve(rangeCurrent());});

// ---------- Comparison of two batches ----------
// Compute the metrics of the comparison batch with its own extra data (v0): swap Z for a moment
let CMP={id:0,name:"",presses:new Map(),z:null,token:0,loading:false,total:0},compareCurves=null;
function withExtra(z,f){const old=Z;Z=z||emptyExtra();try{return f();}finally{Z=old;}}
function fillCompareSelect(){
  const sel=$("cmpSelect"),old=sel.value||String(CMP.id||"");
  sel.innerHTML='<option value="">–</option>'+batchList.filter(s=>s.id!==batchId).slice().reverse()
    .map(s=>'<option value="'+s.id+'">'+s.id+' · '+esc(s.name)+' ('+s.n+')</option>').join("");
  if([...sel.options].some(o=>o.value===old))sel.value=old;
}
$("cmpLoad").onclick=()=>loadComparison(+$("cmpSelect").value||0);
async function loadComparison(id){
  const token=CMP.token+1;
  CMP={id,name:(batchList.find(s=>s.id===id)||{}).name||"",presses:new Map(),z:null,token,loading:!!id,total:0};
  showComparison();
  if(!id)return;
  try{
    const zr=await fetch("/batch/extra?id="+id,{cache:"no-store"});
    if(zr.ok)CMP.z=adoptExtra(await zr.json());
    const r=await fetch("/batch/index?id="+id,{cache:"no-store"}),b=await r.arrayBuffer();
    if(token!==CMP.token)return;
    const dv=new DataView(b),nrs=[];
    for(let i=0;i<Math.floor(b.byteLength/128);i++){const k=readHeader(dv,i*128);if(k.status===0)nrs.push(k.nr);}
    CMP.total=nrs.length;
    for(const nr of nrs){
      const p=await fetchCurve(id,nr);
      if(token!==CMP.token)return;
      if(!p)continue;
      const m=await dbGet("kurve",rawKey(id,nr));            // raw curve from this browser if available
      if(m&&m.n===p.k.samples&&m.x.length>=2){p.rxo=p.rx=m.x;p.ry=movingMean(m.x,m.y,SMOOTH_MM);p.rds=1/m.spmm;applyCompl(p);analyse(p);}
      CMP.presses.set(nr,p);
      if(CMP.presses.size%10===0)showComparison();
    }
  }catch(e){}
  if(token===CMP.token){CMP.loading=false;showComparison();}
}
// regularised incomplete beta function I_x(a,b) (continued fraction after Numerical Recipes)
function betai(a,b,x){
  if(x<=0)return 0;if(x>=1)return 1;
  const lg=z=>{const c=[76.18009172947146,-86.50532032941677,24.01409824083091,-1.231739572450155,0.1208650973866179e-2,-0.5395239384953e-5];
    let y=z,t=z+5.5,s=1.000000000190015;t-=(z+0.5)*Math.log(t);for(const ci of c)s+=ci/++y;return -t+Math.log(2.5066282746310005*s/z);};
  const bt=Math.exp(lg(a+b)-lg(a)-lg(b)+a*Math.log(x)+b*Math.log(1-x));
  const kb=(a,b,x)=>{
    const notZero=v=>Math.abs(v)<1e-30?1e-30:v;
    let c=1,d=1/notZero(1-(a+b)*x/(a+1)),h=d;
    for(let m=1;m<=300;m++){
      let aa=m*(b-m)*x/((a-1+2*m)*(a+2*m));d=1/notZero(1+aa*d);c=notZero(1+aa/c);h*=d*c;
      aa=-(a+m)*(a+b+m)*x/((a+2*m)*(a+1+2*m));d=1/notZero(1+aa*d);c=notZero(1+aa/c);const del=d*c;h*=del;
      if(Math.abs(del-1)<3e-7)break;
    }
    return h;};
  return x<(a+1)/(a+b+2)?bt*kb(a,b,x)/a:1-bt*kb(b,a,1-x)/b;
}
// two-sided p values: Welch t test (means) and F test (spreads); a, b from shortStats
function pWelch(a,b){
  if(!a||!b||a.n<2||b.n<2||!(a.s>0||b.s>0))return NaN;
  const va=a.s*a.s/a.n,vb=b.s*b.s/b.n,t=(a.mean-b.mean)/Math.sqrt(va+vb),df=(va+vb)**2/(va*va/(a.n-1)+vb*vb/(b.n-1));
  return betai(df/2,0.5,df/(df+t*t));
}
function pF(a,b){
  if(!a||!b||a.n<2||b.n<2||!(a.s>0&&b.s>0))return NaN;
  let F=a.s*a.s/(b.s*b.s),d1=a.n-1,d2=b.n-1;
  if(F<1){F=1/F;[d1,d2]=[d2,d1];}
  return Math.min(1,2*betai(d2/2,d1/2,d2/(d2+d1*F)));
}
// mean curve (force in N over the path from contact) and SD per path point
function meanCurve(list){
  const curves=[];
  for(const p of list){
    const X=p.rx||p.x,Y=p.ry||p.y,k=p.k;
    if(!X||!k.contact||!isFinite(k.contactMm))continue;
    const s=[],f=[];
    for(let i=0;i<X.length;i++)if(isFinite(Y[i])&&X[i]>=k.contactMm){s.push(X[i]-k.contactMm);f.push(Y[i]);}
    if(s.length>=5)curves.push({s,f});
  }
  if(curves.length<1)return null;
  const end=median(curves.map(c=>c.s[c.s.length-1])),N=300,gs=[],gm=[],gsd=[];
  for(let i=0;i<=N;i++){
    const x=end*i/N,v=curves.map(c=>interp(c.s,c.f,x)).filter(isFinite);
    if(v.length<Math.max(1,curves.length/2))continue;
    const st=shortStats(v);gs.push(x);gm.push(st.mean);gsd.push(isFinite(st.s)?st.s:0);
  }
  return {s:gs,m:gm,sd:gsd,n:curves.length};
}
function showComparison(){
  fillCompareSelect();
  const valid=l=>[...l.values()].filter(p=>p.k.status===0&&p.x);
  const A=valid(presses),B=valid(CMP.presses);
  $("cmpSub").textContent=!CMP.id?T("Choose and load a second batch, e.g. annealed vs. not annealed or two neck bushings."):
    CMP.loading?T("loading batch {0}: {1} of {2} cartridges …",CMP.id,CMP.presses.size,CMP.total):
    T("Active: {0} ({1} valid) · comparison: {2} {3} ({4} valid)",batchName||"–",A.length,CMP.id,CMP.name,B.length);
  if(!CMP.id){$("cmpTable").innerHTML="";$("cmpLoadData").innerHTML="";$("cmpLegend").textContent="";compareCurves=null;return;}
  compareCurves={a:meanCurve(A),b:meanCurve(B)};
  const list=metrics(),p2=v=>isFinite(v)?(v<0.001?"< "+fmt(0.001,3):fmt(v,3)):"–";
  let h='<table><thead><tr><th>'+T("Indicator")+'</th><th>'+T("Active batch")+'</th><th>'+T("Comparison")+'</th><th>Δ '+T("Mean")+'</th>'+
    '<th title="'+esc(T("Welch t-test: probability that a difference of the means this large is just chance. Below 0.05 = clear difference."))+'">p '+T("Mean")+'</th>'+
    '<th title="'+esc(T("SD of the active batch divided by SD of the comparison; below 1 = active batch more consistent"))+'">'+T("SD ratio")+'</th>'+
    '<th title="'+esc(T("F-test: probability that the difference in spread is just chance"))+'">p SD</th></tr></thead><tbody>';
  for(const m of list){
    const a=shortStats(A.map(p=>metricValue(p,m))),b=withExtra(CMP.z,()=>shortStats(B.map(p=>metricValue(p,m))));
    if(!a&&!b)continue;
    const d=metricDecimals(m),cell=x=>x?fmt(x.mean,d)+' ± '+fmt(x.s,d+1)+' <i>(ES '+fmt(x.es,d)+', n '+x.n+')</i>':'–';
    const dm=a&&b?a.mean-b.mean:NaN,pm=pWelch(a,b),ps=pF(a,b);
    h+='<tr><td'+tipAttr(m[0])+'>'+m[1]+' ['+metricUnit(m[2])+']</td><td>'+cell(a)+'</td><td>'+cell(b)+'</td><td>'+(isFinite(dm)?(dm>=0?"+":"")+fmt(dm,d)+
      (b&&b.mean?' <i>('+(dm>=0?"+":"")+fmt(100*dm/Math.abs(b.mean),1)+' %)</i>':''):"–")+'</td><td'+(pm<0.05?' class="differs"':'')+'>'+p2(pm)+'</td><td>'+
      (a&&b&&b.s>0?fmt(a.s/b.s,2):"–")+'</td><td'+(ps<0.05?' class="differs"':'')+'>'+p2(ps)+'</td></tr>';
  }
  $("cmpTable").innerHTML=h+'</tbody></table>';
  // load data side by side, differences marked
  const la=Z.lad,lb=(CMP.z||emptyExtra()).lad,lines=loadFields().filter(([k])=>la[k]||lb[k]);
  $("cmpLoadData").innerHTML=lines.length?'<table><thead><tr><th>'+T("Load data")+'</th><th>'+T("Active batch")+'</th><th>'+T("Comparison")+'</th></tr></thead><tbody>'+
    lines.map(([k,l])=>{const x=la[k]||"",y=lb[k]||"",u=x!==y;return '<tr><td>'+esc(l)+'</td><td'+(u?' class="differs"':'')+'>'+esc(x||"–")+'</td><td'+(u?' class="differs"':'')+'>'+esc(y||"–")+'</td></tr>';}).join("")+
    '</tbody></table>':'';
  $("cmpLegend").innerHTML='<span class="swatch" style="background:var(--accent)"></span>'+T("Active batch")+' · <span class="swatch" style="background:var(--warn)"></span>'+
    T("Comparison")+' · '+T("Mean of the valid cartridges, band ±1 SD");
  redraw=true;
}
const vctx=$("cmp").getContext("2d");
function drawComparison(){
  prepareCanvas(vctx);
  const w=vctx.canvas.clientWidth,h=vctx.canvas.clientHeight;
  if(!compareCurves||(!compareCurves.a&&!compareCurves.b)){if(CMP.id)emptyText(vctx,T("no evaluated cartridges yet"));return;}
  const ks=[compareCurves.a,compareCurves.b].filter(Boolean);
  let x1=0,y1=1;
  for(const c of ks){x1=Math.max(x1,c.s[c.s.length-1]||0);for(let i=0;i<c.m.length;i++)y1=Math.max(y1,(c.m[i]+c.sd[i])*E.f);}
  const L=62,R=14,T0=10,B=34,g={L,T:T0,pw:w-L-R,ph:h-T0-B,x0:0,x1:Math.max(x1,0.01)*1.02,y0:0,y1:y1*1.08};
  const {X,Y,st}=axes(vctx,g,T("Path from contact [mm]"),T("Force [{0}]",E.n));
  vctx.save();vctx.beginPath();vctx.rect(L,T0,g.pw,g.ph);vctx.clip();
  for(const [c,rgb,color] of [[compareCurves.b,"--warnRgb","--warn"],[compareCurves.a,"--accentRgb","--accent"]]){
    if(!c||!c.s.length)continue;
    vctx.fillStyle="rgba("+st.getPropertyValue(rgb)+",.15)";vctx.beginPath();
    c.s.forEach((x,i)=>{const y=Y((c.m[i]+c.sd[i])*E.f);if(i)vctx.lineTo(X(x),y);else vctx.moveTo(X(x),y);});
    for(let i=c.s.length-1;i>=0;i--)vctx.lineTo(X(c.s[i]),Y((c.m[i]-c.sd[i])*E.f));
    vctx.closePath();vctx.fill();
    vctx.strokeStyle=st.getPropertyValue(color);vctx.lineWidth=2;vctx.beginPath();
    c.s.forEach((x,i)=>{const y=Y(c.m[i]*E.f);if(i)vctx.lineTo(X(x),y);else vctx.moveTo(X(x),y);});vctx.stroke();
  }
  vctx.restore();
}

// ---------- Analysis as CSV (Excel: German ; and decimal comma, English , and decimal point) ----------
$("anCsv").onclick=()=>{
  const z=csvNum,ja=T("yes");
  const list=metrics(),{r}=metricStats();
  const lines=[];
  lines.push(csvRow([T("Analysis batch"),batchId,batchName]));
  lines.push(csvRow([T("Created"),new Date().toLocaleString(LOC())]));
  lines.push(csvRow([T("Force unit"),E.n]));
  lines.push(csvRow([T("Neck tension window [% of seating depth]"),ANALYSIS.from+" - "+ANALYSIS.to]));
  lines.push(csvRow([T("End stop excluded [mm]"),z(ANALYSIS.end,2)]));
  lines.push(csvRow([T("Suspected crack from force drop [%]"),z(ANALYSIS.drop,1),T("within [mm]"),z(ANALYSIS.dropWindow,3)]));
  lines.push(csvRow([T("Compression from rise above the plateau line [%]"),z(ANALYSIS.compression,1)]));
  if(ANALYSIS.compliance>0)lines.push(csvRow([T("Frame compliance [µm/N]"),z(ANALYSIS.compliance,3)]));
  if(SORT.ok){const f=isForce(SORT.m[2])?E.f:1,d=metricDecimals(SORT.m)+1;
    lines.push(csvRow([T("Sorting"),SORT.m[1]+" ["+metricUnit(SORT.m[2])+"]",T("Reference"),z(SORT.ref*f,d),"A",z(SORT.aLo*f,d),z(SORT.aHi*f,d),"B",z(SORT.bLo*f,d),z(SORT.bHi*f,d)]));}
  for(const [k,l] of loadFields())if(Z.lad[k])lines.push(csvRow([l,Z.lad[k]]));
  const sd=rangeData();                                       // range (companion)
  for(const [k,l] of rangeFields())if(sd[k]!==undefined&&sd[k]!=="")lines.push(csvRow([T("Range")+": "+l,RANGE_NUMERIC.has(k)?z(sd[k],1):sd[k]]));
  if(Array.isArray(sd.gruppen))sd.gruppen.forEach((g,i)=>lines.push(csvRow([T("Group {0}",i+1),g.n||"",+g.g>0?z(+g.g,1)+" mm":"",g.b||""])));
  lines.push(csvRow([T("Compliance subtracted"),complActive()?T("yes")+" ("+(COMPL.source||new Date(COMPL.time).toLocaleString(LOC()))+", "+
    T("{0} mm at {1}",z(deflection(complCurve.fmax),3),forceText(complCurve.fmax))+")":T("no")]));
  lines.push("");
  lines.push(csvRow([T("No."),T("Time"),"Status",T("Simulation"),T("Suspected crack"),T("Class"),T("Case"),T("Flyer"),T("Remark"),
    T("Path max. seating force [mm]"),T("Path breakaway force [mm]"),T("Path of force drop [mm]")].concat(list.map(m=>m[1]+" ["+metricUnit(m[2])+"]"))));
  for(const p of [...presses.values()].sort((a,b)=>a.k.nr-b.k.nr)){
    const k=p.k,a=p.a,zz=pressExtra(k.nr);
    lines.push(csvRow([k.nr,k.time?new Date(k.time*1000).toLocaleString(LOC()):"",T(STATUS[k.status]||"?"),k.sim?ja:"",a.crack?ja:"",
      classOf(p)?classLabel(classOf(p)):"",zz.h||"",zz.f?ja:"",zz.b||"",
      z(a.seatMm,3),z(a.peakMm,3),z(a.dropMm,3)].concat(list.map(m=>z(metricValue(p,m),metricDecimals(m)+1)))));
  }
  lines.push("");
  lines.push(csvRow([T("Statistics (valid cartridges)"),"n",T("Mean"),"Median","SD","SD %","MAD","Min","Max","ES"]));
  for(const m of list){const x=r[m[0]];if(!x)continue;const d=metricDecimals(m)+1;
    lines.push(csvRow([m[1]+" ["+metricUnit(m[2])+"]",x.n,z(x.m,d),z(x.med,d),z(x.s,d+1),x.m&&m[2]!=="%"?z(100*x.s/Math.abs(x.m),2):"",z(x.mad,d+1),z(x.min,d),z(x.max,d),z(x.max-x.min,d)]));}
  download(lines.join("\r\n"),T("batch")+"_"+String(batchId).padStart(4,"0")+"_"+T("analysis")+".csv");
};

// ---------- Batches ----------
let batchList=[],activeBatchId=0;
async function loadBatchList(){
  try{
    const d=await (await fetch("/batches",{cache:"no-store"})).json();
    batchList=d.list;activeBatchId=d.active;
    $("storageText").textContent=T("Storage: {0} of {1} KB used",fmt(d.storage.b/1024,0),fmt(d.storage.g/1024,0));
    $("storageBar").style.width=(d.storage.g?Math.min(100,100*d.storage.b/d.storage.g):0)+"%";
    let h='<thead><tr><th>'+T("No.")+'</th><th>Name</th><th>'+T("Created")+'</th><th>'+T("Cartridges")+'</th><th>'+T("Note")+'</th><th></th></tr></thead><tbody>';
    for(const s of d.list.slice().reverse()){
      const cur=s.id===d.active;
      h+='<tr'+(cur?' class="sel"':'')+'><td>'+s.id+'</td><td>'+(cur?'<b>'+esc(s.name)+'</b> ('+T("active")+')':esc(s.name))+'</td><td>'+esc(s.created)+
        '</td><td>'+s.n+'</td><td>'+esc(s.note)+'</td><td style="white-space:nowrap">'+
        (cur?'':'<button class="sends" data-a="select" data-id="'+s.id+'">'+T("Open")+'</button> ')+
        '<a class="chip" href="/batch/export?id='+s.id+'&f=csv&e='+$("unit").value+'" download>CSV</a> '+
        '<a class="chip" href="/batch/export?id='+s.id+'&f=json" download>JSON</a> '+
        '<a class="chip" href="/batch/archive?id='+s.id+'" download title="'+T("Save batch losslessly (.wza) – can be imported again later")+'">'+T("Archive")+'</a> '+
        '<button class="manage sends" data-a="edit" data-id="'+s.id+'" data-name="'+esc(s.name)+'" data-note="'+esc(s.note)+'">'+T("Rename")+'</button> '+
        '<button class="manage sends" data-a="delete" data-id="'+s.id+'" data-name="'+esc(s.name)+'" data-n="'+s.n+'">'+T("Delete")+'</button></td></tr>';
    }
    $("batchList").innerHTML=h+'</tbody>';
    fillCompareSelect();
    $("batchList").querySelectorAll("button[data-a]").forEach(b=>b.onclick=async e=>{
      e.stopPropagation();
      const a=b.dataset.a,id=b.dataset.id;
      if(a==="select")batchAction({a,id});
      else if(a==="delete"){if(confirm(T("Delete batch {0} “{1}” with {2} cartridges permanently?",id,b.dataset.name,b.dataset.n)+"\n"+T("Save it as an archive first!")))batchAction({a,id});}
      else if(a==="edit"){$("renameName").value=b.dataset.name;$("renameNote").value=b.dataset.note;$("renameDlg").dataset.id=id;
        $("renameDlg").showModal();$("renameName").focus();}
    });
  }catch(e){}
}
// Import a batch archive (.wza): the unchanged file as body to the Pico, which writes it to the flash piece by piece
$("importBatch").onclick=()=>$("importFile").click();
$("importFile").onchange=async()=>{
  const d=$("importFile").files[0];$("importFile").value="";
  if(!d)return;
  if(S&&(S.busy||S.press.running)){notify(T("Drive is moving – import only at standstill."),"warn");return;}
  notify(T("Importing “{0}” ({1} KB) …",d.name,fmt(d.size/1024,0)),"");
  replyUntil=Date.now()+3500;
  try{const r=await fetch("/batch/import",{method:"POST",headers:{"X-OpenSmartPress":"1","Content-Type":"application/octet-stream"},body:d});
    const j=await r.json().catch(()=>({}));
    if(j.ok===1)notify(T("Batch {0} imported.",j.id),"");
    else notify(T("Import failed – reason in the log"),"error");}
  catch(e){notify(T("Import: no connection to the Pico"),"error");}
  loadBatchList();
};
// ---------- Bring back extra data from the range (file of the companion, layout: companion/README.md) ----------
// {type:"opensmartpress-extra",v:2,batch:{id,created,name,n},base:{…},extra:{…}}: base = extra data when taken along
// (from the batch archive), extra = state afterwards. Three-way merge per field against the Pico: what was changed only
// in the companion is taken over; changed differently on both sides = conflict. Files of v1 (German keys) are accepted.
const FORBIDDEN_KEYS=new Set(["__proto__","constructor","prototype"]);
function leaves(o,path,out){                                  // Map JSON(path) -> JSON(value); fields are leaves
  if(o&&typeof o==="object"&&!Array.isArray(o)){
    for(const k of Object.keys(o))if(!FORBIDDEN_KEYS.has(k))leaves(o[k],path.concat(k),out);}
  else if(path.length&&o!==undefined)out.set(JSON.stringify(path),JSON.stringify(o));
  return out;
}
function mergeExtra(base,fresh,pico,fileWins){
  const B=leaves(base,[],new Map()),N=leaves(fresh,[],new Map()),P=leaves(pico,[],new Map());
  const result=new Map(P),conflicts=[];let n=0;
  for(const k of new Set([...B.keys(),...N.keys(),...P.keys()])){
    const b=B.get(k),nv=N.get(k),p=P.get(k);
    if(nv===b||nv===p)continue;                               // not changed in the companion or already the same
    if(p!==b){conflicts.push({path:JSON.parse(k),file:nv,pico:p});if(!fileWins)continue;}
    else n++;
    if(nv===undefined)result.delete(k);else result.set(k,nv);
  }
  const z={};
  for(const [k,v] of result){
    const pf=JSON.parse(k);let o=z;
    for(let i=0;i<pf.length-1;i++){if(!o[pf[i]]||typeof o[pf[i]]!=="object")o[pf[i]]={};o=o[pf[i]];}
    o[pf[pf.length-1]]=JSON.parse(v);
  }
  return {z,n,conflicts};
}
// Batch of the file on the Pico: creation time (survives the archive import, the number does not), without a clock number + name
function findBatchOfFile(batch){
  if(!batch||typeof batch!=="object")return null;
  const name=String(batch.name||"");
  if(batch.created>0){const l=batchList.filter(s=>s.et===batch.created);return l.find(s=>s.name===name)||(l.length===1?l[0]:null);}
  return batchList.find(s=>s.id===batch.id&&s.name===name)||null;
}
function pathText(pf){
  const F={h:T("Case"),v:"v0 [m/s]",c:"CBTO [mm]",f:T("Flyer"),b:T("Remark")};
  if(pf[0]==="p"&&pf.length===3)return T("Cartridge {0}",pf[1])+" · "+(F[pf[2]]||pf[2]);
  if(pf[0]==="lad"){const l=loadFields().find(([k])=>k===pf[1]);return T("Load data")+" · "+(l?l[1]:pf.slice(1).join(" · "));}
  if(pf[0]==="sort")return T("Sorting")+" · "+pf.slice(1).join(" · ");
  return pf.join(" · ");
}
const valueText=v=>v===undefined?"–":(x=>typeof x==="string"?x:JSON.stringify(x))(JSON.parse(v));
async function readPicoExtra(id){
  if(id===extraBatch&&extraDirty)await sendExtra();           // own changes that were not sent yet first
  const r=await fetch("/batch/extra?id="+id,{cache:"no-store"});
  if(!r.ok)throw new Error(r.status);
  return await r.json();
}
function readExtraFile(f){                                    // checked file in the current layout, null if it is something else
  const obj=o=>o&&typeof o==="object"&&!Array.isArray(o);
  if(!obj(f))return null;
  if(f.typ==="waegezelle-zusatz"&&f.v===1){                   // file of an older companion
    const l=obj(f.los)?f.los:{};
    f={type:"opensmartpress-extra",v:2,batch:{id:l.id,created:l.erstellt,name:l.name,n:l.n},base:f.basis,extra:f.zusatz};
  }
  return f.type==="opensmartpress-extra"&&f.v===2&&obj(f.base)&&obj(f.extra)?f:null;
}
let pendingImport=null;                                       // loaded file + target batch
$("extraImport").onclick=()=>$("extraFile").click();
$("extraFile").onchange=async()=>{
  const d=$("extraFile").files[0];$("extraFile").value="";
  if(!d)return;
  let f=null;try{f=JSON.parse(await d.text());}catch(e){}
  f=readExtraFile(f);
  if(!f){
    notify(T("“{0}” is not an additional data file of the companion.",d.name),"error");return;}
  await loadBatchList();
  const s=findBatchOfFile(f.batch);
  if(!s){notify(T("The batch “{0}” of this file does not exist on the Pico (anymore).",String((f.batch&&f.batch.name)||"?")),"error");return;}
  let pico;
  try{pico=await readPicoExtra(s.id);}catch(e){notify(T("Additional data: no connection to the Pico"),"error");return;}
  const v=mergeExtra(f.base,f.extra,pico,false);
  pendingImport={f,s};
  $("ziSub").textContent=T("Batch {0} “{1}”: {2} changes from the file, {3} conflicts.",s.id,s.name,v.n,v.conflicts.length);
  $("ziConflicts").innerHTML=v.conflicts.length?'<table><thead><tr><th>'+T("Field")+'</th><th>Pico</th><th>'+T("File")+'</th></tr></thead><tbody>'+
    v.conflicts.map(k=>'<tr><td>'+esc(pathText(k.path))+'</td><td>'+esc(valueText(k.pico))+'</td><td>'+esc(valueText(k.file))+'</td></tr>').join("")+
    '</tbody></table>':"";
  $("ziChoice").hidden=!v.conflicts.length;$("ziFile").checked=true;
  $("ziOk").disabled=!v.n&&!v.conflicts.length;
  $("ziDlg").showModal();
};
$("ziClose").onclick=()=>$("ziDlg").close();
$("ziOk").onclick=async()=>{
  if(!pendingImport)return;
  const {f,s}=pendingImport;
  if(S&&(S.busy||S.press.running)){notify(T("Drive is moving – import only at standstill."),"warn");return;}
  let pico;
  try{pico=await readPicoExtra(s.id);}catch(e){notify(T("Additional data: no connection to the Pico"),"error");return;}
  const z=adoptExtra(mergeExtra(f.base,f.extra,pico,$("ziFile").checked).z);
  const text=JSON.stringify(z),bytes=new TextEncoder().encode(text).length;
  if(bytes>EXTRA_MAX){notify(T("Additional data too large ({0} bytes, at most {1}) – shorten remarks or create a new batch.",bytes,EXTRA_MAX),"error");return;}
  try{
    const r=await fetch("/batch/extra?id="+s.id,{method:"POST",headers:{"X-OpenSmartPress":"1","Content-Type":"text/plain;charset=utf-8"},body:text});
    if(!r.ok){notify(T("Additional data not saved (HTTP {0})",r.status),"error");return;}
  }catch(e){notify(T("Additional data: no connection to the Pico"),"error");return;}
  $("ziDlg").close();pendingImport=null;
  notify(T("Additional data taken into batch {0}.",s.id),"");
  if(s.id===extraBatch)loadExtra(s.id);
};
// rename
$("renameClose").onclick=()=>$("renameDlg").close();
$("renameOk").onclick=async()=>{
  const name=$("renameName").value.trim();
  if(!name){$("renameName").focus();return;}
  if(await batchAction({a:"edit",id:$("renameDlg").dataset.id,name,note:$("renameNote").value.trim()}))$("renameDlg").close();
};
// Step 3: select or create a batch without leaving the page
function batchDialog(){
  const today=new Date().toLocaleDateString("sv-SE");                 // YYYY-MM-DD
  if(!$("dlgName").value)$("dlgName").value=today;
  const l=batchList.slice(-6).reverse();
  $("dlgList").innerHTML=l.length?l.map(s=>'<button class="sends" data-id="'+s.id+'"'+(s.id===activeBatchId?' disabled':'')+'>'+esc(s.name)+
    '<span>'+(s.id===activeBatchId?T("active")+' · ':'')+T("{0} cartridges",s.n)+' · '+esc(s.created)+'</span></button>').join(""):'<div class="sub">'+T("no batches yet")+'</div>';
  $("dlgList").querySelectorAll("button").forEach(b=>b.onclick=async()=>{if(await batchAction({a:"select",id:b.dataset.id}))$("batchDlg").close();});
  $("batchDlg").showModal();$("dlgName").select();
}
$("dlgNew").onclick=async()=>{
  const name=$("dlgName").value.trim();
  if(!name){$("dlgName").focus();return;}
  if(await batchAction({a:"new",name,note:$("dlgNote").value.trim()})){$("dlgName").value="";$("dlgNote").value="";$("batchDlg").close();}
};
$("dlgName").onkeydown=e=>{if(e.key==="Enter")$("dlgNew").click();};
$("dlgClose").onclick=()=>$("batchDlg").close();
$("dlgAll").onclick=()=>{$("batchDlg").close();location.hash="#batches";applyHash();};
$("newBatch").onclick=async()=>{
  const name=$("newName").value.trim();
  if(!name){$("newName").focus();return;}
  if(await batchAction({a:"new",name,note:$("newNote").value.trim()})){$("newName").value="";$("newNote").value="";}
};
$("closeBatch").onclick=()=>batchAction({a:"close"});

// ---------- Simulation dialog: parameters of the force model (Pico: RAM only, the browser remembers them) ----------
// [field, name in S.simp and localStorage, Pico unit per display unit, decimals, parameter of the sim command]
const SIM_FIELDS=[["sTool","tool",1,1,"tool"],["sPath","path",1,2,"path"],["sFmin","fmin",1000,1,"fmin"],["sFmax","fmax",1000,1,"fmax"],
  ["sNoise","noise",1,0,"noise"],["sCrack","crack",1,1,"crack"],["sPeak","peak",1,0,"peak"]];
const SIM_DEFAULTS={tool:15,path:3,fmin:25000,fmax:35000,noise:30,crack:8.3,peak:12};
async function sendSim(w){                                    // send changed values only (Pico units)
  const actual=S&&S.simp?S.simp:{};
  for(const [,k,,,cmd] of SIM_FIELDS){
    if(!isFinite(w[k]))continue;
    if(isFinite(actual[k])&&Math.abs(actual[k]-w[k])<1e-3)continue;
    await command("sim "+cmd+" "+w[k]);
  }
}
function simValues(){                                         // values from the dialog (Pico units)
  const w={};
  for(const [id,k,f] of SIM_FIELDS){const v=parseFloat(String($(id).value).replace(",","."));if(isFinite(v))w[k]=Math.round(v*f*1000)/1000;}
  return w;
}
function fillSim(w){
  for(const [id,k,f,d] of SIM_FIELDS)if(isFinite(w[k]))$(id).value=+(w[k]/f).toFixed(d);
  if(S)$("sVpress").value=S.par.vpress;
  showSimInfo();
}
function showSimInfo(){
  if(!S){$("simInfo").textContent="";return;}
  const w=simValues(),v=parseFloat(String($("sVpress").value).replace(",","."))||S.par.vpress,on=S.par.approach;
  const duration=(on+0.05)/v,samples=duration*S.rate;
  let t=T("Seating path {0} mm (“Seat from”, max. {1} mm) → approx. {2} s and {3} readings at {4} SPS.",
    fmt(on,2),fmt(S.simp?S.simp.pathmax:5,1),fmt(duration,1),fmt(samples,0),fmt(S.rate,0));
  if(w.path>on*0.98)t+=" "+T("Note: seating path larger than “Seat from” – it is shortened to {0} mm.",fmt(on*0.98,2));
  if(w.fmax>S.par.fmax/0.00980665)t+=" "+T("Note: peak force above the maximum force – seating ends early.");
  $("simInfo").textContent=t;
}
// ---------- Axes of the force-path chart ----------
// per axis: fixed (else auto), from, to, grid (0 = auto). Path per path reference (xk/xe) in mm,
// force in the unit e (converted when the unit changes, the grid goes back to auto).
const GRID_X=[0.001,0.002,0.005,0.01,0.02,0.05,0.1,0.2,0.5,1,2];
const GRID_Y=[0.01,0.02,0.05,0.1,0.2,0.5,1,2,5,10,20,50,100,200,500];
let AXES=Object.assign({xk:{},xe:{},y:{}},lsRead("osp_axes",{}));
const axisX=()=>AXES[fromContact()?"xk":"xe"];
const axisOk=a=>a.fixed&&isFinite(a.from)&&isFinite(a.to)&&a.to>a.from;
function applyAxes(r){
  const ax=axisX(),ay=AXES.y;
  if(axisOk(ax)){r.x0=ax.from;r.x1=ax.to;}
  if(axisOk(ay)&&ay.e===E.n){r.y0=ay.from;r.y1=ay.to;}
  return r;
}
function saveAxes(){
  lsWrite("osp_axes",AXES);
  const ax=axisX(),ay=AXES.y;
  $("axesOpen").classList.toggle("adjusted",!!(ax.fixed||ax.grid||ay.fixed||(ay.e===E.n&&ay.grid)));
  view=null;redraw=false;
  try{drawNow();}catch(e){redraw=true;console.error(e);}              // at once, not only in the next frame
  if($("axesDlg").open)showAxisInfo();
}
function convertAxes(){
  const a=AXES.y;
  if(a.e&&a.e!==E.n&&UNITS[a.e]){
    const f=E.f/UNITS[a.e].f,r=v=>isFinite(v)?+(v*f).toPrecision(4):v;
    a.from=r(a.from);a.to=r(a.to);a.grid=0;
  }
  a.e=E.n;
  saveAxes();
}
const numText=v=>v.toLocaleString(LOC(),{maximumFractionDigits:3});
function fillGrid(el,values,unit,value){
  el.innerHTML='<option value="0">'+T("Auto")+'</option>'+values.map(v=>'<option value="'+v+'">'+numText(v)+' '+unit+'</option>').join("");
  el.value=values.includes(value)?String(value):"0";
}
// fill the dialog from AXES; in auto mode from/to show the currently visible range
function fillAxisDialog(){
  const ax=axisX(),ay=AXES.y,g=geo||{x0:0,x1:1,y0:0,y1:10},r=v=>+v.toPrecision(4);
  document.querySelectorAll(".forceunit").forEach(e=>{e.textContent=E.n;});
  for(const [p,a,v0,v1,values,unitName] of [["ax",ax,g.x0,g.x1,GRID_X,"mm"],["ay",ay,g.y0,g.y1,GRID_Y,E.n]]){
    $(p+"Mode").value=a.fixed?"fixed":"auto";
    const zt=v=>v.toLocaleString(LOC(),{useGrouping:false,maximumFractionDigits:4});   // comma or point depending on the language
    $(p+"From").value=zt(a.fixed&&isFinite(a.from)?a.from:r(v0));
    $(p+"To").value=zt(a.fixed&&isFinite(a.to)?a.to:r(v1));
    $(p+"From").disabled=$(p+"To").disabled=!a.fixed;
    fillGrid($(p+"Grid"),values,unitName,a.grid||0);
  }
  showAxisInfo();
}
function showAxisInfo(){
  const h=[],g=geo;
  for(const [p,a,n] of [["ax",axisX(),T("Path")],["ay",AXES.y,T("Force")]]){
    const wrong=a.fixed&&!axisOk(a);
    $(p+"From").classList.toggle("invalid",wrong);$(p+"To").classList.toggle("invalid",wrong);
    if(wrong)h.push('<span class="warn">'+T("{0}: “to” must be greater than “from” (number with comma or point) – until then Auto applies.",n)+'</span>');
  }
  const coarser=(wanted,actual)=>wanted>0&&actual>wanted*1.0001;
  const ax=axisX(),ry=AXES.y.e===E.n?AXES.y.grid||0:0;
  if(coarser(ax.grid,gridDrawn.x))h.push('<span class="warn">'+T("Path grid {0} mm is too fine for the chart width – drawing {1} mm.",numText(ax.grid),numText(gridDrawn.x))+'</span>');
  if(coarser(ry,gridDrawn.y))h.push('<span class="warn">'+T("Force grid {0} {1} is too fine for the chart height – drawing {2} {1}.",numText(ry),E.n,numText(gridDrawn.y))+'</span>');
  if(g)h.push(T("Drawn: path {0} … {1} mm, grid {2} mm · force {3} … {4} {5}, grid {6} {5}",
    fmt(g.x0,3),fmt(g.x1,3),numText(gridDrawn.x),fmt(g.y0,1),fmt(g.y1,1),E.n,numText(gridDrawn.y)));
  $("axesInfo").innerHTML=h.join("<br>")||"&nbsp;";
}
function readAxis(p,a){
  const toNum=id=>parseFloat(String($(id).value).replace(",","."));
  a.fixed=$(p+"Mode").value==="fixed";
  $(p+"From").disabled=$(p+"To").disabled=!a.fixed;
  if(a.fixed){a.from=toNum(p+"From");a.to=toNum(p+"To");}
  a.grid=+$(p+"Grid").value||0;
}
$("axesDlg").addEventListener("input",()=>{readAxis("ax",axisX());readAxis("ay",AXES.y);AXES.y.e=E.n;showAxisInfo();saveAxes();});
$("axesDlg").addEventListener("change",()=>{readAxis("ax",axisX());readAxis("ay",AXES.y);AXES.y.e=E.n;showAxisInfo();saveAxes();});
$("axesOpen").onclick=()=>{drawNow();fillAxisDialog();$("axesDlg").showModal();};
$("axesClose").onclick=()=>$("axesDlg").close();
$("axesAuto").onclick=()=>{AXES={xk:{},xe:{},y:{e:E.n}};saveAxes();fillAxisDialog();};
convertAxes();

$("simOpen").onclick=()=>{
  // simulation running: values from the Pico (those apply); otherwise the ones remembered in the browser
  const ls=lsRead("osp_sim",null);
  fillSim(Object.assign({},SIM_DEFAULTS,S&&S.simp?S.simp:{},S&&S.sim?{}:(ls||{})));
  $("simDlg").showModal();
};
$("simDlg").addEventListener("input",showSimInfo);
$("simDefaults").onclick=()=>fillSim(SIM_DEFAULTS);
$("simClose").onclick=()=>$("simDlg").close();
$("simApply").onclick=async()=>{
  const w=simValues();
  lsWrite("osp_sim",w);
  await sendSim(w);
  const v=parseFloat(String($("sVpress").value).replace(",","."));
  if(isFinite(v)&&S&&Math.abs(v-S.par.vpress)>1e-4)await command("mp vpress "+v);
  $("simDlg").close();
};
$("simOff").onclick=()=>command("sim off");
$("sim").onchange=async e=>{
  if(e.target.checked){const ls=lsRead("osp_sim",null);if(ls)await sendSim(ls);command("sim on");}
  else command("sim off");
};

// ---------- Parameters ----------
// [field, mp name, value from S.par, display -> Pico unit]; forces: display in the selected unit, Pico in grams
const G_PER_N=1/0.00980665;
const PARAM_FIELDS=[["pApproach","approach",p=>p.approach,v=>v],["pCalReturn","calreturn",p=>p.calreturn,v=>v],
  ["pCompl","compl",p=>p.compliance,v=>v],["pDieStop","diestop",p=>p.diestop,v=>v],
  ["pStopForce","stopforce",p=>+toUnit(p.stopforce).toFixed(E.d),v=>Math.round(v/E.f*G_PER_N)],
  ["pVapproach","vapproach",p=>p.vapproach,v=>v],["pVpress","vpress",p=>p.vpress,v=>v],["pVreturn","vreturn",p=>p.vreturn,v=>v],
  ["pContact","contact",p=>+toUnit(p.contact).toFixed(E.d+1),v=>Math.round(v/E.f*G_PER_N)],
  ["pFmax","fmax",p=>+toUnit(p.fmax).toFixed(E.d),v=>Math.round(v/E.f*G_PER_N)],
  ["pHold","hold",p=>p.hold,v=>v]];
// read an input: number or NaN (empty, outside min/max)
function paramValue(el){
  const v=parseFloat(String(el.value).replace(",","."));
  if(!isFinite(v))return NaN;
  if(el.min!==""&&v<+el.min)return NaN;
  if(el.max!==""&&v>+el.max)return NaN;
  return v;
}
// value that applies after "Apply" (changed field, else Pico)
function paramNext(id){const el=$(id),f=PARAM_FIELDS.find(x=>x[0]===id);return el.classList.contains("changed")?paramValue(el):f[2](S.par);}
function showParams(unitChanged){
  if(!S)return;
  const p=S.par;
  document.querySelectorAll(".forceunit").forEach(e=>{e.textContent=E.n;});
  for(const [id,,value] of PARAM_FIELDS){
    const el=$(id);
    if(unitChanged)el.classList.remove("changed");
    if(document.activeElement!==el&&!el.classList.contains("changed")){const w=value(p);el.value=w===undefined||!isFinite(w)?"":w;}
    el.classList.toggle("invalid",el.classList.contains("changed")&&!isFinite(paramValue(el)));
  }
  const pending=PARAM_FIELDS.filter(([id])=>$(id).classList.contains("changed")).length;
  const wrong=PARAM_FIELDS.some(([id])=>$(id).classList.contains("invalid"));
  $("pApply").disabled=!pending||wrong;
  $("pDiscard").disabled=!pending;
  const h=[];
  if(wrong)h.push('<span class="error">'+T("Values marked red are outside the allowed range.")+'</span>');
  else if(pending)h.push('<span class="warn">'+T("{0} changed values (marked) – send with “Apply”.",pending)+'</span>');
  const kr2=paramNext("pCalReturn"),on=paramNext("pApproach");
  if(kr2>0&&on>0&&kr2<on)h.push('<span class="warn">'+T("Return distance is below “Seat from”: seating then starts without the approach.")+'</span>');
  if(paramNext("pDieStop")===1&&!(paramNext("pCompl")>0))h.push('<span class="warn">'+T("Seating until the die stop needs a compliance compensation above 0.")+'</span>');
  h.push(T("Applied values last until restart; permanently with “Save to flash”."));
  $("pInfo").innerHTML=h.join(" ");
}
async function applyParams(){
  for(const [id,name,,convert] of PARAM_FIELDS){            // send changed, valid values only
    const el=$(id);if(!el.classList.contains("changed"))continue;
    const v=paramValue(el);
    if(!isFinite(v))continue;
    el.classList.remove("changed");
    await command("mp "+name+" "+convert(v));
  }
  showParams();
}
function discardParams(){for(const [id] of PARAM_FIELDS)$(id).classList.remove("changed","invalid");showParams();}
for(const [id] of PARAM_FIELDS){
  const el=$(id);
  el.oninput=()=>{el.classList.add("changed");showParams();};
  el.onkeydown=e=>{if(e.key==="Enter"&&!$("pApply").disabled){e.preventDefault();applyParams();}};     // Esc stays STOP
}
$("pApply").onclick=applyParams;
$("pDiscard").onclick=discardParams;
$("pSave").onclick=async()=>{
  if(PARAM_FIELDS.some(([id])=>$(id).classList.contains("invalid"))){showParams();return;}
  await applyParams();
  command("s");
};

// ---------- Log ----------
const logEl=$("log");
function logText(t){
  if(!t)return;
  const atBottom=logEl.scrollTop+logEl.clientHeight>=logEl.scrollHeight-4;
  logEl.textContent+=t;
  if(logEl.textContent.length>60000)logEl.textContent=logEl.textContent.slice(-40000);
  if(atBottom)logEl.scrollTop=logEl.scrollHeight;
}
function takeLog(fresh){
  const t=logRest+fresh,i=t.lastIndexOf("\n");
  if(i<0){logRest=t;return;}
  logRest=t.slice(i+1);
  const lines=t.slice(0,i+1).split("\n");
  showReplies(lines);
  logText(lines.filter(z=>!z.startsWith("#CFG")).join("\n"));
}

// ---------- Language: translate static texts, rebuild everything on a switch ----------
startLanguage(()=>{
  buildLoadForm();showExtraState();fillTrendSelect();refreshViews();loadBatchList();showCompl();
  if(S){showProcedure();showParams();showBanners();}
  showStatus();
});

buildLoadForm();showNextCase();
fillTrendSelect();
loadBatchList();
poll();
requestAnimationFrame(draw);
</script>
</body></html>
)PRESS";
