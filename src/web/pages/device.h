/*
 * device.h - page "Scale & drive" of the web UI (/device, no external files)
 *
 * Live scale with history, measurement settings (rate, smoothing, statistics), noise tests, drive (jogging, stroke
 * calibration, stiffness check) and log with command line. Only in developer mode (localStorage "osp_developer",
 * settings of the main page), otherwise it redirects there. The setup assistant is /setup (setup.h);
 * #assistant redirects to it. Top bar and colour scheme as on the main page (press.h).
 *
 * The browser polls /data 4x per second (JSON: graph points, statistics, configuration, new log lines) and sends
 * commands as POST to /cmd. Counts are converted to grams/uV in the browser with the values from "cfg".
 *
 * Language: the texts here are English, /language.js (language.h) translates them to German
 * (static text at start, texts from the script via T()).
 */
#pragma once

static const char DEVICE_HTML[] = R"DEVICE(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>OpenSmartPress – scale &amp; drive</title>
<link rel="stylesheet" href="/style.css">
<script src="/language.js"></script>
<script>try{const t=localStorage.getItem("osp_theme");if(t==="light"||t==="dark")document.documentElement.dataset.theme=t;}catch(e){}</script>
<script>try{const h=location.hash;if(h==="#assistent"||h==="#kalibrieren"||h==="#assistant")location.replace("/setup");
  else if(localStorage.getItem("osp_developer")!=="1")location.replace("/#cardDeveloper");}catch(e){}</script>
<style>
.pagehead{display:flex;flex-wrap:wrap;gap:12px 20px;align-items:flex-end;justify-content:space-between}
.pagehead h1{font-size:28px;font-weight:700;letter-spacing:-.01em}
.upper{display:grid;grid-template-columns:minmax(260px,380px) minmax(0,1fr);gap:0 20px}
.lower{display:grid;grid-template-columns:minmax(300px,480px) minmax(0,1fr);gap:0 20px}
@media (max-width:900px){.upper,.lower{grid-template-columns:1fr}}
#plot{width:100%;height:420px;display:block;cursor:ns-resize}
@media (max-width:700px){#plot{height:300px}.value{font-size:42px}}
.yfixed{display:flex;flex-wrap:wrap;gap:8px;align-items:center}
.yfixed button{min-height:34px;padding:0 12px}
.toolbar label{font-size:13px}
</style></head><body>
<div class="banner offline" id="offlineBanner" role="alert" hidden>No connection to the Pico – commands are locked, the page reconnects automatically.</div>
<header class="topbar"><div class="inner">
  <a class="brand" href="/#seating"><svg width="30" height="30" viewBox="0 0 28 28" aria-hidden="true"><path d="M7.6 2.5H20.8L26 7.75V25.5H2V8.07zM8.9 6.85L6.55 9.28V21.7H21.5V9.28L19.1 6.85z" fill="currentColor" fill-rule="evenodd"/><path d="M11.9 6.85h4.3v8.45h-4.3zM8.15 18.7h11.8v3h-11.8z" class="red"/></svg>
    <span>OpenSmart<em>Press</em></span></a>
  <nav class="main" aria-label="Main navigation">
    <a href="/#seating">Seating</a>
    <a href="/#analysis">Analysis</a>
    <a href="/#settings" class="active">Settings</a>
  </nav>
  <div class="right">
    <div class="status" id="status">connecting …</div>
    <button class="icon" id="themeButton" title="Light / dark" aria-label="Toggle light / dark"><svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="4" stroke="currentColor" stroke-width="1.8" fill="none"/><path d="M12 2v2M12 20v2M2 12h2M20 12h2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/></svg></button>
    <div class="langpick" title="Language / Sprache"><button data-l="de">DE</button><button data-l="en">EN</button></div>
    <a class="chip" href="https://github.com/EggCe/OpenSmartPress/blob/main/help.md" data-href-de="https://github.com/EggCe/OpenSmartPress/blob/main/help.de.md" target="_blank" rel="noopener">Help</a>
  </div>
</div></header>
<main>
<div class="pagehead">
  <div><div class="sub"><a href="/#settings">Settings</a> ›</div><h1>Scale &amp; drive</h1></div>
  <div class="buttons" style="margin:0"><a class="button" href="/wifi" title="Set WLAN network and device name">WLAN</a>
    <a class="button primary" href="/setup" title="Step by step: WLAN, scale, set up and check the drive, stroke">Setup</a></div>
</div>

<div class="upper">
  <div class="card">
    <div class="caption">Scale live</div>
    <div><span class="value" id="value">–</span><span class="unit" id="valueUnit">g</span></div>
    <div class="sub" id="valueSub">&nbsp;</div>
    <div class="buttons">
      <button data-c="t" title="Averages for about 2 s and sets the value as zero point – only with an unloaded, steady cell">Tare</button>
      <button data-c="s" title="Save tare, factor, smoothing, data rate and output mode permanently (command s)">Save</button>
      <button data-c="x" title="Cancels tare, calibration or noise test (like STOP)">Cancel job</button>
    </div>
  </div>
  <div class="card">
    <div class="title">Measurement</div>
    <div class="toolbar">
      <label>Data rate <select id="rate"></select></label>
      <label>Display <select id="unit"><option value="grams">Grams</option><option value="µV">µV</option><option value="Counts">Counts</option></select></label>
      <label>Window [s] <input type="number" id="timeWindow" value="10" min="1" max="600" step="1"></label>
      <label>Smoothing <select id="fl"><option value="0">off</option><option value="0.02">0,02 s</option>
        <option value="0.05">0,05 s</option><option value="0.1">0,1 s</option><option value="0.2">0,2 s</option>
        <option value="0.5">0,5 s</option><option value="1">1 s</option><option value="2">2 s</option>
        <option value="5">5 s</option><option value="10">10 s</option><option value="30">30 s</option>
        <option value="60">60 s</option></select></label>
      <label>Statistics [s] <select id="ws"><option>0.5</option><option>1</option><option>2</option><option>5</option><option>10</option><option>30</option><option>60</option></select></label>
    </div>
    <div class="toolbar" style="margin-top:12px">
      <label><input type="checkbox" id="showRaw" checked> Raw signal</label>
      <label><input type="checkbox" id="band" checked> Min/max band</label>
      <label><input type="checkbox" id="pause"> Pause</label>
      <label>Y scale <select id="yMode"><option value="auto">Auto</option><option value="zero">Auto with zero</option>
        <option value="fixed">Fixed</option></select></label>
      <span class="yfixed" id="yFixed" hidden>
        <label>from <input type="number" id="yMin" step="any"></label>
        <label>to <input type="number" id="yMax" step="any"></label>
        <button type="button" id="yAuto">Auto</button>
      </span>
    </div>
    <div class="buttons">
      <button data-c="n" title="Measures about 5 s unsmoothed and writes a noise analysis to the log – do not touch the cell">Noise test</button>
      <button data-c="nv" title="Measures at several data rates in turn (about 25 s) and compares the noise">Noise comparison</button>
      <button data-c="i" title="Write device status to the log">Info</button>
      <button id="csv" title="Download chart data (time, mean, min, max, smoothed)">Save CSV</button>
    </div>
  </div>
</div>

<div class="card">
  <div class="plothead"><div class="title">History · time / weight</div>
    <div class="sub">Mouse wheel: zoom · drag: pan · double-click: auto</div></div>
  <canvas id="plot"></canvas>
</div>

<div class="card" id="driveCard">
  <div class="plothead"><div class="title">Drive · HB808C</div><div class="status" id="motStatus"></div></div>
  <div class="motgrid">
    <div><div class="caption">Position</div><div class="motvalue" id="motPos">–</div><div class="sub" id="motPosSub">&nbsp;</div></div>
    <div><div class="caption">Last stroke calibration</div><div class="motkal" id="motCal">–</div></div>
  </div>
  <div class="buttons">
    <button data-c="mot cal" title="Moves slowly onto the die, stores the end point (path 0) and moves back – without a cartridge">Calibrate stroke</button>
    <button data-c="mot up 5">▲ 5 mm</button>
    <button data-c="mot up 1">▲ 1 mm</button>
    <button data-c="mot down 1">▼ 1 mm</button>
    <button data-c="mot down 0.1">▼ 0.1 mm</button>
    <button id="sfOpen" title="Loads the cell step by step up to the target force and back: stiffness, linearity, hysteresis – without a cartridge">Check stiffness …</button>
    <button class="stop" data-c="x" title="Esc key">STOP</button>
  </div>
  <div class="sub" id="motParam">&nbsp;</div>
</div>

<div class="lower">
  <div class="card"><div class="title">Live statistics</div><div id="stat">waiting for data …</div></div>
  <div class="card">
    <div class="title">Log</div>
    <pre id="log"></pre>
    <div style="display:flex;gap:8px;margin-top:10px">
      <input type="text" id="command" style="flex:1;min-width:0" placeholder="Command, e.g. r 2000 · nv 3 500 1000 2000 · k 5000">
      <button id="send">Send</button>
    </div>
  </div>
</div>

<dialog id="sfDlg" style="width:780px;max-width:calc(100vw - 32px)">
  <div class="title">Check stiffness</div>
  <div class="sub">Die above the cell, <b>no cartridge</b>. The drive moves in steps up to the target force and back; it stands still at every point and the force is
    averaged. During the check the firmware stops every downward move at target force + 10 % (fmax); afterwards
    the old value applies again.</div>
  <div class="toolbar" style="margin-top:12px">
    <label>Target force [kg] <input type="number" id="sfTarget" min="0.5" max="50" step="any" value="20"></label>
    <label>Points <input type="number" id="sfPoints" min="5" max="100" step="1" value="20"></label>
    <label title="Start point above the end point (path 0)">Distance [mm] <input type="number" id="sfDistance" min="0.02" max="2" step="any" value="0.1"></label>
    <label title="Waiting time after every step, then 0.5 s are averaged">Settle [s] <input type="number" id="sfSettle" min="0" max="10" step="any" value="0.5"></label>
  </div>
  <canvas id="sfPlot" style="width:100%;height:260px;display:block;margin-top:12px"></canvas>
  <div class="sub" id="sfProgress">&nbsp;</div>
  <div id="sfResult"></div>
  <div class="buttons">
    <button class="primary" id="sfStart">Start check</button>
    <button class="stop" id="sfStop" title="Esc key">STOP</button>
    <button id="sfCsv" disabled>Save CSV</button>
    <button id="sfAdopt" disabled title="Save the loading curve in this browser (the seating page then subtracts the machine compliance from the path) and save the compliance as seating compensation on the Pico">Use for the seating page</button>
    <button id="sfClose">Close</button>
  </div>
</dialog>
</main>
<div class="stopbar" id="stopBar" hidden><span id="stopText">Drive moving</span>
  <button class="stop" data-c="x" title="Esc key">STOP</button></div>
<div class="notices" id="notices" role="status" aria-live="polite"></div>
<script>
"use strict";

const RATES=[2.5,5,10,15,25,30,50,60,100,500,1000,2000,3750,7500,15000,30000];
const $=id=>document.getElementById(id);
let cfg=null,pn=null,ln=null,P=[],st=null,last=null,online=false,wsSet=false,logRest="",offlineSince=Date.now();

// ---------- Colour scheme: "" = like the system, "light", "dark" (applies to all pages; choice under Settings) ----------
// The charts read the colours again for every frame, a change takes effect at once.
$("themeButton").onclick=()=>{
  const t=document.documentElement.dataset.theme||"",sysDark=!window.matchMedia||window.matchMedia("(prefers-color-scheme: dark)").matches;
  const next=(t||(sysDark?"dark":"light"))==="dark"?"light":"dark";
  document.documentElement.dataset.theme=next;
  try{localStorage.setItem("osp_theme",next);}catch(e){}
};

// ---------- Controls ----------
const selRate=$("rate");
for(const r of RATES){const o=document.createElement("option");o.value=String(r);o.textContent=r+" SPS";selRate.appendChild(o);}
selRate.onchange=()=>command("r "+selRate.value);
$("ws").onchange=()=>command("ws "+$("ws").value);
const selFl=$("fl");
selFl.onchange=()=>command("fl "+selFl.value);
// match the selection to the firmware (also if a command set some other value)
function syncFilter(s){
  if(document.activeElement===selFl)return;
  const v=String(s);
  if(![...selFl.options].some(o=>o.value===v)){
    const o=document.createElement("option");o.value=v;o.textContent=Number(v).toLocaleString(LOC())+" s";selFl.appendChild(o);
  }
  selFl.value=v;
}
document.querySelectorAll("button[data-c]").forEach(b=>b.onclick=()=>command(b.dataset.c));
$("send").onclick=sendInput;
$("command").onkeydown=e=>{if(e.key==="Enter")sendInput();};
$("unit").onchange=()=>{setScale("auto");showValue();};          // fixed values only apply to one unit

// ---------- Y scale ----------
let geo=null;                       // position of the chart when last drawn (for the mouse)
let frozen=null;                    // frozen data during pause
const tidy=v=>Number(Number(v).toPrecision(6));
function saveScale(){
  try{localStorage.setItem("osp_yscale",JSON.stringify({m:$("yMode").value,a:$("yMin").value,b:$("yMax").value}));}catch(e){}
}
function setScale(mode,a,b){
  $("yMode").value=mode;
  if(a!==undefined){$("yMin").value=tidy(a);$("yMax").value=tidy(b);}
  $("yFixed").hidden=mode!=="fixed";
  saveScale();
}
$("yMode").onchange=()=>{
  const m=$("yMode").value;
  // when switching to "Fixed" take over the currently visible range
  if(m==="fixed"&&geo&&!(+$("yMax").value>+$("yMin").value))setScale("fixed",geo.lo,geo.hi);
  else setScale(m);
};
$("yMin").oninput=$("yMax").oninput=saveScale;
$("yAuto").onclick=()=>setScale("auto");
$("pause").onchange=()=>{frozen=$("pause").checked?P.slice():null;};
try{const s=JSON.parse(localStorage.getItem("osp_yscale")||"zero");
  if(s){$("yMin").value=s.a;$("yMax").value=s.b;setScale(s.m);}}catch(e){}

// Mouse in the chart: wheel zooms around the cursor, drag pans, double-click = auto
const cvPlot=$("plot");
function valueAtY(y){return geo.hi-(y-geo.T)/geo.ph*(geo.hi-geo.lo);}
cvPlot.addEventListener("wheel",e=>{
  if(!geo)return;
  e.preventDefault();
  const r=cvPlot.getBoundingClientRect(),v=valueAtY(e.clientY-r.top),k=e.deltaY>0?1.25:0.8;
  setScale("fixed",v-(v-geo.lo)*k,v+(geo.hi-v)*k);
},{passive:false});
let drag=null;
cvPlot.addEventListener("pointerdown",e=>{
  if(!geo||e.pointerType!=="mouse"||e.button!==0)return;   // touch: the page can still be scrolled
  drag={y:e.clientY,lo:geo.lo,hi:geo.hi};cvPlot.setPointerCapture(e.pointerId);
});
cvPlot.addEventListener("pointermove",e=>{
  if(!drag)return;
  const dv=(e.clientY-drag.y)/geo.ph*(drag.hi-drag.lo);
  setScale("fixed",drag.lo+dv,drag.hi+dv);
});
cvPlot.addEventListener("pointerup",()=>{drag=null;});
cvPlot.addEventListener("pointercancel",()=>{drag=null;});
cvPlot.addEventListener("dblclick",()=>setScale("auto"));
function sendInput(){const t=$("command").value.trim();if(t){command(t);$("command").value="";}}
// ---------- Notices: the Pico's replies after a command, errors always (bottom right) ----------
let replyUntil=0;
function notify(text,kind){
  const box=$("notices"),el=document.createElement("div");
  el.className="notice"+(kind?" "+kind:"");el.textContent=text;box.appendChild(el);
  while(box.children.length>4)box.firstChild.remove();
  setTimeout(()=>el.remove(),kind==="error"?9000:kind==="warn"?6000:4000);
}
// The firmware reports in English: the patterns check the original texts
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
    if(!r.ok)notify(T("Command “{0}” rejected (HTTP {1})",c,r.status),"error");
    return r.ok;}
  catch(e){notify(T("Command “{0}” not sent – no connection",c),"error");
    logText(T("# Browser: command '{0}' could not be sent",c)+"\n");return false;}
}

// ---------- Log ----------
const logEl=$("log");
function logText(t){
  if(!t)return;
  const atBottom=logEl.scrollTop+logEl.clientHeight>=logEl.scrollHeight-4;
  logEl.textContent+=t;
  if(logEl.textContent.length>60000)logEl.textContent=logEl.textContent.slice(-40000);
  if(atBottom)logEl.scrollTop=logEl.scrollHeight;
}
function takeLog(next){
  const s=logRest+next, k=s.lastIndexOf("\n");
  if(k<0){logRest=s;return;}
  logRest=s.slice(k+1);
  const lines=s.slice(0,k+1).split("\n");
  showReplies(lines);
  logText(lines.filter(z=>!z.startsWith("#CFG")).join("\n"));
}

// ---------- Conversion ----------
function convertValue(c){
  const e=$("unit").value;
  if(e==="grams")return (c-cfg.tare)/cfg.factor;
  if(e==="µV")return c*cfg.uv;
  return c;
}
function unitShort(){return {"grams":"g","µV":"µV","Counts":"Counts"}[$("unit").value];}
const fmt=(v,d)=>Number(v).toLocaleString(LOC(),{minimumFractionDigits:d,maximumFractionDigits:d,useGrouping:false});
const whole=v=>Math.round(v).toLocaleString(LOC());
const rateTxt=r=>fmt(r,r<100&&r%1?1:0);   // data rate: 2.6 / 10 / 2083

// ---------- Polling ----------
async function poll(){
  let more=false;
  try{
    const q=new URLSearchParams();
    if(pn!==null)q.set("p",pn);
    if(ln!==null)q.set("l",ln);
    const ac=new AbortController(),timer=setTimeout(()=>ac.abort(),2500);   // do not wait forever if the Pico hangs
    try{
      const r=await fetch("/data?"+q,{cache:"no-store",signal:ac.signal});
      const d=await r.json();
      online=true;offlineSince=0;process(d);more=!!d.more;
    }finally{clearTimeout(timer);}
  }catch(e){online=false;if(!offlineSince)offlineSince=Date.now();showStatus();}
  setTimeout(poll,more?0:250);
}
// connection and STOP bar
function showBanners(){
  const off=!!offlineSince&&Date.now()-offlineSince>1200;
  $("offlineBanner").hidden=!off;document.body.classList.toggle("offline",off);
  const m=last&&last.mot,moving=!off&&!!m&&!!m.running;
  $("stopBar").hidden=!moving;document.body.classList.toggle("moving",moving);
  if(moving)$("stopText").textContent=TF(m.state)+(m.ok?" · "+fmt(m.pos/m.spmm,2)+" mm":"");
}
setInterval(showBanners,500);
let dataNr=0;                                                 // counts the /data replies (stiffness check)
function process(d){
  if(pn!==null&&d.pn<pn){P=[];logText(T("# Browser: Pico was restarted")+"\n");}
  cfg=d.cfg;last=d;dataNr++;
  for(const p of d.p)P.push(p);
  pn=d.pn;
  takeLog(d.log);ln=d.ln;logLoaded=true;
  if(d.st&&(!st||d.st.id!==st.id)){st=d.st;showStats();}
  if(P.length){
    const tmin=P[P.length-1][0]-600000;let i=0;
    while(i<P.length&&P[i][0]<tmin)i++;
    if(i)P.splice(0,i);
  }
  // selection by rate name (value at 7.68 MHz), label with the actual rate of the crystal
  const rk=cfg.rate_name?cfg.rate/cfg.rate_name:1;
  if(selRate.dataset.k!==String(rk)){selRate.dataset.k=String(rk);for(const o of selRate.options)o.textContent=rateTxt(Number(o.value)*rk)+" SPS";}
  if(document.activeElement!==selRate)selRate.value=String(cfg.rate_name||cfg.rate);
  syncFilter(cfg.filter);
  if(!wsSet){$("ws").value=String(d.ws);wsSet=true;}
  showValue();showStatus();showDrive();sfShow();showBanners();
}

const toGrams=c=>(c-cfg.tare)/cfg.factor;

// ---------- Drive ----------
document.addEventListener("keydown",e=>{if(e.key==="Escape")command("x");});   // Esc = STOP
function showDrive(){
  const m=last&&last.mot;if(!m)return;
  const z=TF(m.state);
  let h='<span class="chip"><span class="dot'+(m.alm?" aus":"")+'"></span>'+z+"</span>";
  if(m.alm)h+='<span class="chip warn"><span class="warn">'+T("Driver ALARM")+'</span></span>';
  if(!m.ok)h+='<span class="chip warn"><span class="warn">'+T("not set up")+'</span></span>';
  if(m.ena_mode&&!m.ena)h+='<span class="chip warn"><span class="warn">'+T("motor current off")+'</span></span>';
  h+='<span class="chip">'+T("Applied load")+' <b>'+fmt(m.load/1000,2)+"</b>kg</span>";
  $("motStatus").innerHTML=h;
  if(m.ok){
    $("motPos").textContent=fmt(m.pos/m.spmm,3)+" mm";
    $("motPosSub").textContent=T("{0} steps",m.pos)+" · "+(m.ref?T("from die end point"):T("relative, not calibrated yet"))+
      (m.stop&&m.stop!=="-"?" · "+T("last stop:")+" "+TF(m.stop):"");
  }else{
    $("motPos").textContent="–";
    $("motPosSub").textContent=T("Set steps per mm first: mp spmm <value>");
  }
  $("motCal").innerHTML=m.cal?
    T("Contact {0} mm below start",fmt(m.cal_depth/m.spmm,3))+"<br>"+T("End point <b>+{0} steps</b> at <b>{1} kg</b>",m.cal_end,fmt(m.cal_force/1000,2))+
    " ("+(m.cal_reason===2?T("max. force reached"):T("overtravel reached"))+")":T("none yet");
  $("motParam").textContent=T("Search {0} mm/s · contact at {1} g load change · overtravel {2} steps · max. {3} kg · stroke {4} mm",
    m.v_search,m.contact_g,m.over,fmt(m.fmax/1000,1),m.stroke);
  document.querySelectorAll('#antriebKarte button[data-c^="mot"]').forEach(b=>{b.disabled=!!m.running||!m.ok;});
}

// ---------- Stiffness check (dialog): load step by step up to the target force and back ----------
// Runs entirely in the browser with 'mot s <n>' and 'mp fmax'; position in steps from /data (mot.pos),
// force = mean of the graph points (Pico timestamps) after the settling time.
const sf={running:false,aborted:false,loaded:false,fmaxOld:null,points:[],result:null,text:"",target:20000};
const STOP_TARGET="target reached",STOP_MAX_FORCE="maximum force reached";   // stop reasons of the firmware (stopText() in Drive.cpp)
const sleep=ms=>new Promise(r=>setTimeout(r,ms));
function sfError(text){const e=new Error(text);e.sf=true;return e;}
// next /data reply; abortable: STOP and a lost connection end the wait
async function sfNextData(abortable=true){
  const n=dataNr,t0=Date.now();
  while(dataNr===n){
    if(abortable&&sf.aborted)throw sfError(T("Aborted."));
    if(Date.now()-t0>5000)throw sfError(T("No connection to the Pico."));
    await sleep(40);
  }
  if(abortable&&sf.aborted)throw sfError(T("Aborted."));
  return last;
}
async function sfUntil(cond,ms,text,abortable=true){
  const t0=Date.now();
  for(;;){const d=await sfNextData(abortable);if(cond(d))return d;if(Date.now()-t0>ms)throw sfError(text);}
}
async function sfCommand(c){if(!await command(c))throw sfError(T("Command “{0}” not sent",c));}
// relative move (+ = down); returns the stop reason
async function sfMove(n,abortable=true){
  if(!n)return STOP_TARGET;
  const p0=last.mot.pos,t0=Date.now();
  await sfCommand("mot s "+n);
  const d=await sfUntil(d=>{
    if(!d.mot.running&&d.mot.pos===p0&&Date.now()-t0>3000)throw sfError(T("Move did not start – check the message in the log."));
    return !d.mot.running&&d.mot.pos!==p0;
  },60000,T("Move takes too long."),abortable);
  return d.mot.stop;
}
// force in g (mean, spread) over 0.5 s after the settling time
async function sfForce(){
  const settle=Math.max(0,+$("sfSettle").value||0)*1000,d=await sfNextData();
  const tA=d.t+settle,tB=tA+500;
  await sfUntil(()=>P.length&&P[P.length-1][0]>=tB,settle+5000,T("No samples."));
  const w=P.filter(p=>p[0]>=tA&&p[0]<=tB).map(p=>toGrams(p[1]));
  if(w.length<3)throw sfError(T("No samples."));
  const mean=w.reduce((a,b)=>a+b,0)/w.length;
  return {mean,s:Math.sqrt(w.reduce((a,b)=>a+(b-mean)*(b-mean),0)/(w.length-1))};
}
function sfText(t){sf.text=t;sfShow();}
async function sfPoint(phase,f0){
  const k=await sfForce(),m=last.mot,p={ph:phase,x:m.pos/m.spmm,load:k.mean-f0,s:k.s};
  sf.points.push(p);sfDraw();
  return p.load;
}
async function sfRun(){
  const m=last&&last.mot,fieldNum=id=>parseFloat(String($(id).value).replace(",","."));
  const target=fieldNum("sfTarget")*1000,count=Math.round(fieldNum("sfPoints")),distance=fieldNum("sfDistance");
  if(!(target>=500&&target<=cfg.rated)){$("sfTarget").focus();return;}
  if(!(count>=5&&count<=100)){$("sfPoints").focus();return;}
  if(!(distance>=0.02&&distance<=2)){$("sfDistance").focus();return;}
  if(!m.ref&&!confirm(T("The stroke is not calibrated yet. Calibrate now? Die above the cell, no cartridge.")))return;
  Object.assign(sf,{running:true,aborted:false,loaded:false,fmaxOld:null,points:[],result:null,target});
  sfShowResult();sfDraw();
  try{
    if(!last.mot.ref){
      sfText(T("Calibrating stroke …"));
      await sfCommand("mot cal");
      await sfUntil(d=>d.mot.running,3000,T("Stroke calibration did not start – check the message in the log."));
      await sfUntil(d=>!d.mot.running,180000,T("Stroke calibration takes too long."));
      if(!last.mot.ref)throw sfError(T("Stroke calibration failed – check the log."));
    }
    const spmm=last.mot.spmm,startPos=last.mot.pos,limit=Math.min(Math.round(target*1.1),cfg.rated);
    sf.fmaxOld=last.mot.fmax;
    await sfCommand("mp fmax "+limit);
    await sfUntil(d=>Math.abs(d.mot.fmax-limit)<1,3000,T("fmax was not applied."));
    const zeroPos=-Math.round(distance*spmm);
    sfText(T("Moving to {0} mm above the die end point …",fmt(distance,2)));
    let g=await sfMove(zeroPos-last.mot.pos);
    if(g!==STOP_TARGET)throw sfError(T("Approach stopped: {0}",TF(g)));
    sfText(T("Measuring zero force …"));
    const k0=await sfForce(),f0=k0.mean;
    sf.points.push({ph:"zero",x:last.mot.pos/spmm,load:0,s:k0.s});
    sf.loaded=true;
    // Loading: fine steps until contact, then step size from the measured slope
    const minS=Math.max(1,Math.round(0.005*spmm)),maxS=Math.max(minS,Math.round(0.1*spmm)),maxDepth=Math.round(3*spmm);
    const contact=last.mot.contact_g,list=[];
    let stepSize=minS,load=0,loadOld=0,posOld=last.mot.pos;
    for(;;){
      const pos=last.mot.pos;
      if(pos+stepSize>maxDepth)throw sfError(T("Target force not reached 3 mm below the die end point (last {0} kg).",fmt(load/1000,2)));
      g=await sfMove(stepSize);
      list.push(last.mot.pos-pos);
      load=await sfPoint("loading",f0);
      sfText(T("Loading: {0} kg of {1} kg",fmt(load/1000,2),fmt(target/1000,2)));
      if(g===STOP_MAX_FORCE||load>=target)break;
      if(g!==STOP_TARGET)throw sfError(T("Move stopped: {0}",TF(g)));
      const p=last.mot.pos;
      if(load>contact&&loadOld>contact&&p>posOld){
        const k=(load-loadOld)/(p-posOld);                         // g per step
        if(k>0){const rest=target-load;
          stepSize=Math.max(minS,Math.min(maxS,Math.round(Math.min(target/count,rest*1.02)/k),Math.ceil(rest/k)+1));}
      }
      loadOld=load;posOld=p;
    }
    // Unloading with the same steps; once the cell is free, the rest in one move
    for(let i=list.length-1;i>=0;i--){
      g=await sfMove(-list[i]);
      if(g!==STOP_TARGET)throw sfError(T("Return stopped: {0}",TF(g)));
      const load2=await sfPoint("unloading",f0);
      sfText(T("Unloading: {0} kg",fmt(load2/1000,2)));
      if(load2<contact)break;
    }
    if(last.mot.pos!==zeroPos){await sfMove(zeroPos-last.mot.pos);await sfPoint("unloading",f0);}
    sf.loaded=false;
    sfText(T("Back to the start position …"));
    await sfMove(startPos-last.mot.pos);
    sf.result=sfEvaluate();
    if(sf.result)await sfSaveOnPico();
    sfText(T("Check finished."));
  }catch(e){
    sfText(T("Aborted: {0}",e.sf?e.message:String(e)));
    await sfCleanUp();
  }finally{
    await sfRestoreFmax();
    sf.running=false;sfShowResult();sfDraw();sfShow();
  }
}
// after an abort: stop and unload (without the abort check, otherwise the wait ends at once)
async function sfCleanUp(){
  try{
    await command("x");
    await sfUntil(d=>!d.mot.running,3000,"",false);
    if(sf.loaded){
      const mm=Math.min(+$("sfDistance").value+0.5,last.mot.stroke);
      await sfMove(-Math.round(mm*last.mot.spmm),false);
      sf.loaded=false;
    }
  }catch(e){notify(T("Unloading not confirmed – check the drive and unload with “Up 1 mm”!"),"error");}
}
async function sfRestoreFmax(){
  if(sf.fmaxOld===null)return;
  try{
    await sfUntil(d=>!d.mot.running,5000,"",false);
    if(!await command("mp fmax "+Math.round(sf.fmaxOld)))throw 0;
    await sfUntil(d=>Math.abs(d.mot.fmax-sf.fmaxOld)<1,3000,"",false);
    sf.fmaxOld=null;
  }catch(e){notify(T("fmax could not be restored: mp fmax {0}",Math.round(sf.fmaxOld)),"error");}
}
// Store result and points on the Pico (/steif.json, POST /stiffness): read by the MCP interface
// for AI agents (measurement_diagnosis). Units g and mm; layout in the README (stiffness check).
async function sfSaveOnPico(){
  const e=sf.result,r=(v,d)=>Number.isFinite(v)?+v.toFixed(d):null,fieldNum=id=>parseFloat(String($(id).value).replace(",","."));
  const data={v:2,time:Math.round(Date.now()/1000),
    settings:{target_g:sf.target,points:Math.round(fieldNum("sfPoints")),distance_mm:fieldNum("sfDistance"),settle_s:fieldNum("sfSettle"),
      spmm:last.mot.spmm,factor:cfg.factor,sps:cfg.rate},
    result:{k_g_mm:r(e.k,3),peak_g:r(e.peak,2),x_peak_mm:r(e.xPeak,5),r2:r(e.r2,6),lin_percent:r(e.lin,3),
      hyst_percent:r(e.hyst,3),zero_g:r(e.zero,2),n:e.n,x0_mm:r(e.x0,5),xa_mm:r(e.xa,5),xb_mm:r(e.xb,5)},
    columns:["phase","path_mm","force_g","spread_g"],
    points:sf.points.map(p=>[p.ph,r(p.x,5),r(p.load,2),r(p.s,2)])};
  try{
    const res=await fetch("/stiffness",{method:"POST",headers:{"X-OpenSmartPress":"1","Content-Type":"text/plain;charset=utf-8"},
      body:JSON.stringify(data)});
    if(!res.ok)throw 0;
    notify(T("Result saved on the Pico – AI agents can retrieve it via MCP."));
  }catch(err){notify(T("Could not save the result on the Pico (check the log)."),"error");}
}
// Evaluation: line from 20 % of the peak force, linearity, hysteresis, zero return
function sfEvaluate(){
  const loadPoints=sf.points.filter(p=>p.ph==="loading"),unloadPoints=sf.points.filter(p=>p.ph==="unloading");
  if(loadPoints.length<3)return null;
  const peak=Math.max(...loadPoints.map(p=>p.load)),xPeak=loadPoints.find(p=>p.load===peak).x;
  let sel=loadPoints.filter(p=>p.load>=0.2*peak);if(sel.length<3)sel=loadPoints.slice(-3);
  const n=sel.length,mx=sel.reduce((a,p)=>a+p.x,0)/n,my=sel.reduce((a,p)=>a+p.load,0)/n;
  let sxy=0,sxx=0,syy=0;for(const p of sel){sxy+=(p.x-mx)*(p.load-my);sxx+=(p.x-mx)**2;syy+=(p.load-my)**2;}
  const k=sxx>0?sxy/sxx:0,b=my-k*mx;
  let sr=0,rmax=0;for(const p of sel){const r=p.load-(k*p.x+b);sr+=r*r;rmax=Math.max(rmax,Math.abs(r));}
  const bs=loadPoints.slice().sort((a,c)=>a.x-c.x),interpAt=x=>{
    for(let i=1;i<bs.length;i++)if(x<=bs[i].x){const a=bs[i-1],c=bs[i];return a.load+(c.load-a.load)*(x-a.x)/((c.x-a.x)||1);}
    return bs[bs.length-1].load;};
  let hyst=0;for(const p of unloadPoints)if(p.x>=bs[0].x&&p.x<=bs[bs.length-1].x)hyst=Math.max(hyst,Math.abs(interpAt(p.x)-p.load));
  return {peak,xPeak,k,b,r2:syy>0?1-sr/syy:1,lin:rmax/peak*100,hyst:hyst/peak*100,
    zero:unloadPoints.length?unloadPoints[unloadPoints.length-1].load:NaN,n,x0:k?-b/k:NaN,xa:sel[0].x,xb:sel[n-1].x};
}
function sfShowResult(){
  const e=sf.result;$("sfCsv").disabled=!sf.points.length||sf.running;$("sfAdopt").disabled=!e||sf.running;
  if(!e){$("sfResult").innerHTML="";return;}
  const z=(a,b)=>"<tr><td>"+a+"</td><td>"+b+"</td></tr>";
  $("sfResult").innerHTML="<table>"+
    z(T("Stiffness"),"<b>"+fmt(e.k/1000,2)+" kg/mm</b> "+T("(line from 20 % of the peak force, {0} points, R² = {1})",e.n,fmt(e.r2,5)))+
    z(T("Peak force"),fmt(e.peak/1000,3)+" kg"+(e.peak<0.98*sf.target?' <span class="warn">'+T("target not reached")+"</span>":"")+
      " · "+T("at {0} mm",fmt(e.xPeak,4)))+
    z(T("Line zero point"),fmt(e.x0,4)+" mm")+
    z(T("Linearity"),fmt(e.lin,2)+" % "+T("of the peak force (largest deviation from the line)"))+
    z(T("Hysteresis"),fmt(e.hyst,2)+" % "+T("of the peak force (loading vs. unloading)"))+
    z(T("Zero return"),fmt(e.zero,1)+" g "+T("after unloading"))+"</table>";
}
function sfShow(){
  if(!$("sfDlg").open||!last)return;
  const m=last.mot;
  let reason="";
  if(!sf.running){
    if(!m.ok)reason=T("Drive not set up (mp spmm).");
    else if(!cfg.cal)reason=T("Calibrate the scale first – otherwise force and cut-off limit are wrong.");
    else if(cfg.rate<500)reason=T("Data rate below 500 SPS – set 2000 SPS first.");
    else if(m.running)reason=T("Drive is moving.");
    else if(last.job)reason=T("A job is running.");
  }
  $("sfStart").disabled=sf.running||!!reason||!online;
  for(const id of ["sfTarget","sfPoints","sfDistance","sfSettle","sfClose"])$(id).disabled=sf.running;
  $("sfCsv").disabled=!sf.points.length||sf.running;$("sfAdopt").disabled=!sf.result||sf.running;
  const live=m.ok?T("Position {0} mm · force {1} kg",fmt(m.pos/m.spmm,3),fmt(toGrams(last.w)/1000,2)):"";
  $("sfProgress").innerHTML=(reason?'<span class="warn">'+reason+"</span> · ":sf.text?sf.text+" · ":"")+live;
}
function sfDraw(){
  const cv=$("sfPlot");if(!$("sfDlg").open)return;
  const dpr=window.devicePixelRatio||1,W=cv.clientWidth,H=cv.clientHeight;
  if(cv.width!==Math.round(W*dpr)||cv.height!==Math.round(H*dpr)){cv.width=Math.round(W*dpr);cv.height=Math.round(H*dpr);}
  const ctx=cv.getContext("2d");ctx.setTransform(dpr,0,0,dpr,0,0);ctx.clearRect(0,0,W,H);
  const css=getComputedStyle(document.documentElement),colorOf=n=>css.getPropertyValue(n).trim();
  ctx.font="12px system-ui,sans-serif";ctx.fillStyle=colorOf("--quiet");
  const pk=sf.points;
  if(pk.length<2){ctx.fillText(T("The force-path curve appears during the check."),20,30);return;}
  let x0=Math.min(...pk.map(p=>p.x)),x1=Math.max(...pk.map(p=>p.x)),y1=Math.max(sf.target,...pk.map(p=>p.load))/1000*1.05,y0=0;
  y0=Math.min(0,...pk.map(p=>p.load/1000));if(!(x1>x0))x1=x0+0.01;
  const xs=niceStep(x1-x0,6),ys=niceStep(y1-y0,5),xd=Math.max(0,-Math.floor(Math.log10(xs)+1e-9)),yd=Math.max(0,-Math.floor(Math.log10(ys)+1e-9));
  const L=44,R=12,O=14,U=30,pw=W-L-R,ph=H-O-U,X=x=>L+(x-x0)/(x1-x0)*pw,Y=y=>O+(y1-y)/(y1-y0)*ph;
  ctx.strokeStyle=colorOf("--grid");ctx.lineWidth=1;ctx.textAlign="right";ctx.textBaseline="middle";
  for(let v=Math.ceil(y0/ys)*ys;v<=y1;v+=ys){const y=Math.round(Y(v))+.5;ctx.beginPath();ctx.moveTo(L,y);ctx.lineTo(L+pw,y);ctx.stroke();ctx.fillText(fmt(v,yd),L-6,y);}
  ctx.textAlign="center";ctx.textBaseline="top";
  for(let v=Math.ceil(x0/xs)*xs;v<=x1+1e-12;v+=xs){const x=Math.round(X(v))+.5;ctx.beginPath();ctx.moveTo(x,O);ctx.lineTo(x,O+ph);ctx.stroke();ctx.fillText(fmt(v,xd),x,O+ph+5);}
  ctx.fillText(T("Path from die end point [mm]"),L+pw/2,O+ph+17);
  ctx.textAlign="left";ctx.textBaseline="alphabetic";ctx.fillText("kg",4,12);
  const series=(phase,color)=>{const d=pk.filter(p=>p.ph===phase||(phase==="loading"&&p.ph==="zero"));if(!d.length)return;
    ctx.strokeStyle=ctx.fillStyle=color;ctx.lineWidth=1.8;ctx.beginPath();
    d.forEach((p,i)=>i?ctx.lineTo(X(p.x),Y(p.load/1000)):ctx.moveTo(X(p.x),Y(p.load/1000)));ctx.stroke();
    for(const p of d){ctx.beginPath();ctx.arc(X(p.x),Y(p.load/1000),2.6,0,7);ctx.fill();}};
  series("loading",colorOf("--mean"));series("unloading",colorOf("--warn"));
  const e=sf.result;
  if(e&&e.k>0){ctx.strokeStyle=colorOf("--line");ctx.setLineDash([5,4]);ctx.lineWidth=1;ctx.beginPath();
    ctx.moveTo(X(e.xa),Y((e.k*e.xa+e.b)/1000));ctx.lineTo(X(e.xb),Y((e.k*e.xb+e.b)/1000));ctx.stroke();ctx.setLineDash([]);}
  ctx.textAlign="right";ctx.fillStyle=colorOf("--mean");ctx.fillText(T("Loading"),L+pw-6,O+14);
  ctx.fillStyle=colorOf("--warn");ctx.fillText(T("Unloading"),L+pw-6,O+30);
}
$("sfOpen").onclick=()=>{$("sfDlg").showModal();sfShow();sfShowResult();sfDraw();};
$("sfStart").onclick=()=>{if(!sf.running)sfRun();};
$("sfStop").onclick=()=>{sf.aborted=true;command("x");};
$("sfClose").onclick=()=>$("sfDlg").close();
$("sfDlg").addEventListener("cancel",e=>{if(sf.running){e.preventDefault();sf.aborted=true;}});   // Esc: STOP, the dialog stays open
$("sfCsv").onclick=()=>{
  let s="phase,path_mm,force_g,spread_g\n";
  for(const p of sf.points)s+=p.ph+","+p.x.toFixed(5)+","+p.load.toFixed(2)+","+p.s.toFixed(2)+"\n";
  const a=document.createElement("a");
  a.href=URL.createObjectURL(new Blob([s],{type:"text/csv"}));
  a.download="stiffness_"+new Date().toISOString().replace(/[:.]/g,"-")+".csv";
  document.body.appendChild(a);a.click();a.remove();
  setTimeout(()=>URL.revokeObjectURL(a.href),2000);
};
// Loading branch for the compliance correction of the press page (localStorage osp_compliance, format see press.h)
// Also store the compliance (1 / slope of the line) on the Pico as compensation while seating ('mp compl', 's')
$("sfAdopt").onclick=async()=>{
  const points=sf.points.filter(p=>p.ph==="loading").map(p=>[+p.x.toFixed(5),+p.load.toFixed(2)]);
  if(points.length<3)return;
  try{localStorage.setItem("osp_compliance",JSON.stringify({on:true,time:Date.now(),source:"",points}));
    notify(T("Applied – the seating page now subtracts the compliance from the path (can be switched off under Settings › Evaluation)."));}
  catch(e){notify(T("Cannot save in the browser."),"error");}
  const k=sf.result?sf.result.k*0.00980665:0,n=k>0?1000/k:0;   // N/mm -> µm/N
  if(!(n>0&&n<=50)){notify(T("Compliance outside 0–50 µm/N – seating compensation not set."),"error");return;}
  if(await command("mp compl "+n.toFixed(3))&&await command("s"))
    notify(T("Seating compliance compensation: {0} µm/N saved on the Pico.",n.toLocaleString(LOC(),{maximumFractionDigits:3})));
};
window.addEventListener("resize",sfDraw);

// ---------- Displays ----------
function showStatus(){
  const s=$("status");
  if(!online||!last){s.innerHTML='<span class="chip warn"><span class="dot aus"></span>'+T("no connection to the Pico")+'</span>';return;}
  const d=last;
  const zustand=d.ok?(d.cont?'<span class="dot"></span>'+T("measuring"):'<span class="dot aus"></span>'+T("ADC stopped"))
                     :'<span class="dot aus"></span>'+T("ADC not initialised");
  let h='<span class="chip">'+zustand+'</span>'+
        '<span class="chip"><b>'+rateTxt(cfg.rate)+'</b>SPS</span>'+
        '<span class="chip">WLAN <b>'+d.rssi+'</b>dBm</span>'+
        '<span class="chip">'+T("lost")+' <b>'+d.lost+'</b></span>';
  if(d.job)h+='<span class="chip warn"><span class="warn">'+T("job running")+'</span></span>';
  s.innerHTML=h;
}
function showValue(){
  if(!cfg||!last)return;
  const e=$("unit").value,v=convertValue(last.w);
  const decY=e==="grams"?1:e==="µV"?3:0;
  $("value").textContent=fmt(v,decY);
  $("valueUnit").textContent=unitShort();
  let sub=e==="grams"?"= "+fmt(v/1000,3)+" kg":"";
  if(!cfg.cal)sub+=' <span class="warn">('+T("factor uncalibrated")+')</span>';
  sub+=" · "+(cfg.filter>0?T("smoothed over {0} s",fmt(cfg.filter_actual,3)):T("unsmoothed"));
  $("valueSub").innerHTML=sub;
}
function showStats(){
  if(!st||!cfg)return;
  const uv=cfg.uv,fa=Math.abs(cfg.factor)||1,g=c=>(c-cfg.tare)/cfg.factor;
  let h="<b>"+T("Statistics over {0} values ({1} s, unfiltered)",whole(st.n),fmt(st.n/cfg.rate,2))+"</b>"+
    "<table><tr><th></th><th>Counts</th><th>µV</th><th>g</th></tr>"+
    "<tr><td>"+T("Mean value")+"</td><td>"+fmt(st.mean,1)+"</td><td>"+fmt(st.mean*uv,3)+"</td><td>"+fmt(g(st.mean),3)+"</td></tr>"+
    "<tr><td>"+T("Std. dev. σ")+"</td><td>"+fmt(st.sigma,3)+"</td><td>"+fmt(st.sigma*uv,4)+"</td><td>"+fmt(st.sigma/fa,4)+"</td></tr>"+
    "<tr><td>"+T("Peak-to-peak")+"</td><td>"+fmt(st.pp,0)+"</td><td>"+fmt(st.pp*uv,3)+"</td><td>"+fmt(st.pp/fa,3)+"</td></tr>";
  if(st.s10>0)h+="<tr><td>σ @10 SPS</td><td>"+fmt(st.s10,3)+"</td><td>"+fmt(st.s10*uv,4)+"</td><td>"+fmt(st.s10/fa,4)+"</td></tr>";
  if(cfg.filter>0&&st.sg>0)h+="<tr><td>"+T("σ smoothed")+"</td><td>"+fmt(st.sg,3)+"</td><td>"+fmt(st.sg*uv,4)+"</td><td><b>"+fmt(st.sg/fa,4)+"</b></td></tr>";
  h+="</table>";
  const enob=st.sigma>0?Math.log2(16777216/st.sigma):24,nfb=st.sigma>0?Math.log2(16777216/(6.6*st.sigma)):24;
  h+='<div style="margin-top:6px">'+T("<b>Effective resolution:</b> {0} bit · <b>noise-free:</b> {1} bit",fmt(enob,2),fmt(nfb,2))+"</div>";
  if(st.sigma>0){const parts=cfg.rated*fa/st.sigma;
    h+="<div>"+T("<b>Relative to rated load:</b> {0} divisions = {1} bit",whole(parts),fmt(Math.log2(parts),2))+"</div>";}
  if(st.s10>0){const t10=cfg.rated*fa/st.s10;
    h+="<div>"+T("<b>After averaging to 10 SPS:</b> {0} divisions = {1} bit",whole(t10),fmt(Math.log2(t10),2))+"</div>";}
  h+='<div class="sub" style="margin-top:4px">'+T("Measured rate {0} SPS · lost {1}",fmt(st.ri,2),st.lost)+
    (st.clip?' · <span class="warn">'+T("CLIPPED")+'</span>':"")+(cfg.cal?"":' · <span class="warn">'+T("g uncalibrated")+'</span>')+"</div>";
  $("stat").innerHTML=h;
}

// ---------- Time / weight chart ----------
function niceStep(span,n){
  const raw=span/n,p=Math.pow(10,Math.floor(Math.log10(raw))),q=raw/p;
  return (q<1.5?1:q<3?2:q<7?5:10)*p;
}
let lastFrame=0;
function draw(ts){
  requestAnimationFrame(draw);
  if(ts-lastFrame<50)return;              // at most 20 frames/s
  lastFrame=ts;
  if(!cfg)return;
  const D=frozen||P;                         // frozen data during pause (zooming still works)
  const cv=$("plot"),dpr=window.devicePixelRatio||1,W=cv.clientWidth,H=cv.clientHeight;
  if(cv.width!==Math.round(W*dpr)||cv.height!==Math.round(H*dpr)){cv.width=Math.round(W*dpr);cv.height=Math.round(H*dpr);}
  const ctx=cv.getContext("2d");
  ctx.setTransform(dpr,0,0,dpr,0,0);ctx.clearRect(0,0,W,H);
  const css=getComputedStyle(document.documentElement),colorOf=n=>css.getPropertyValue(n).trim();
  ctx.font="12px system-ui,sans-serif";ctx.fillStyle=colorOf("--quiet");
  if(!D.length){geo=null;ctx.fillText(T("waiting for readings …"),20,30);return;}

  const fs=Math.max(1,+$("timeWindow").value||10),tEnde=D[D.length-1][0],tStart=tEnde-fs*1000;
  let i0=D.length-1;while(i0>0&&D[i0-1][0]>=tStart)i0--;
  const n=D.length-i0,band=$("band").checked,raw=$("showRaw").checked,smooth=cfg.filter>0;
  const t=new Float64Array(n),ym=new Float64Array(n),ylo=new Float64Array(n),yhi=new Float64Array(n),yg=new Float64Array(n);
  let lo=Infinity,hi=-Infinity;
  const take=v=>{if(v<lo)lo=v;if(v>hi)hi=v;};
  for(let k=0;k<n;k++){
    const p=D[i0+k];t[k]=(p[0]-tEnde)/1000;ym[k]=convertValue(p[1]);
    const a=convertValue(p[2]),b=convertValue(p[3]);ylo[k]=Math.min(a,b);yhi[k]=Math.max(a,b);
    yg[k]=p.length>4?convertValue(p[4]):NaN;       // smoothed value from the firmware
    if(band){take(ylo[k]);take(yhi[k]);}
    if(raw||!smooth)take(ym[k]);
    if(smooth&&isFinite(yg[k]))take(yg[k]);
  }
  const datLo=lo,datHi=hi;                    // actual value range (for the "outside" hint)
  const ymod=$("yMode").value;
  if(ymod==="zero"){lo=Math.min(lo,0);hi=Math.max(hi,0);}
  if(!(hi>lo)){const m=isFinite(lo)?lo:0;lo=m-1;hi=m+1;}
  const pad=(hi-lo)*0.06;lo-=pad;hi+=pad;
  if(ymod==="fixed"){
    const a=parseFloat($("yMin").value),b=parseFloat($("yMax").value);
    if(isFinite(a)&&isFinite(b)&&b>a){lo=a;hi=b;}
  }

  // axes and grid
  const ys=niceStep(hi-lo,6),decY=Math.max(0,-Math.floor(Math.log10(ys)+1e-9));
  const yt=[];for(let v=Math.ceil(lo/ys)*ys;v<=hi;v+=ys)yt.push(v);
  let lw=0;for(const v of yt)lw=Math.max(lw,ctx.measureText(fmt(v,decY)).width);
  const L=lw+14,R=12,T0=18,B=26,pw=W-L-R,ph=H-T0-B;
  geo={L,T:T0,pw,ph,lo,hi};
  const X=tipAttr=>L+(tipAttr+fs)/fs*pw,Y=v=>T0+(hi-v)/(hi-lo)*ph;
  ctx.strokeStyle=colorOf("--grid");ctx.lineWidth=1;ctx.textAlign="right";ctx.textBaseline="middle";
  for(const v of yt){const y=Math.round(Y(v))+.5;ctx.beginPath();ctx.moveTo(L,y);ctx.lineTo(L+pw,y);ctx.stroke();ctx.fillText(fmt(v,decY),L-6,y);}
  const xs=niceStep(fs,8),decX=Math.max(0,-Math.floor(Math.log10(xs)+1e-9));
  ctx.textAlign="center";ctx.textBaseline="top";
  for(let v=-Math.floor(fs/xs)*xs;v<=1e-9;v+=xs){const x=Math.round(X(v))+.5;
    ctx.beginPath();ctx.moveTo(x,T0);ctx.lineTo(x,T0+ph);ctx.stroke();ctx.fillText(fmt(v,decX)+" s",x,T0+ph+6);}
  ctx.textAlign="left";ctx.textBaseline="alphabetic";ctx.fillText(unitShort(),4,12);

  ctx.save();ctx.beginPath();ctx.rect(L,T0,pw,ph);ctx.clip();
  // do not connect gaps (lost data, pause)
  const interval=1000*cfg.graph_n/cfg.rate,gap=Math.max(5*interval,200)/1000;
  const runs=[];let s0=0;
  for(let k=1;k<=n;k++){if(k===n||t[k]-t[k-1]>gap){runs.push([s0,k]);s0=k;}}
  if(band){ctx.fillStyle=colorOf("--band");
    for(const [a,b] of runs){ctx.beginPath();ctx.moveTo(X(t[a]),Y(yhi[a]));
      for(let k=a+1;k<b;k++)ctx.lineTo(X(t[k]),Y(yhi[k]));
      for(let k=b-1;k>=a;k--)ctx.lineTo(X(t[k]),Y(ylo[k]));ctx.closePath();ctx.fill();}}
  function line(y,color,lineWidth){ctx.strokeStyle=color;ctx.lineWidth=lineWidth;ctx.beginPath();
    for(const [a,b] of runs){let next=true;for(let k=a;k<b;k++){if(!isFinite(y[k])){next=true;continue;}
      if(next){ctx.moveTo(X(t[k]),Y(y[k]));next=false;}else ctx.lineTo(X(t[k]),Y(y[k]));}}ctx.stroke();}
  if(raw||!smooth)line(ym,smooth?colorOf("--line"):colorOf("--mean"),smooth?1.25:1.6);
  if(smooth){                                  // smoothed line with neon glow
    ctx.shadowColor=colorOf("--glow");ctx.shadowBlur=10;
    line(yg,colorOf("--mean"),2.2);
    ctx.shadowBlur=0;
  }
  ctx.restore();
  // hint if values lie outside a fixed scale
  ctx.fillStyle=colorOf("--warn");ctx.textAlign="right";
  if(datHi>hi){ctx.textBaseline="top";ctx.fillText(T("▲ values above"),L+pw-6,T0+4);}
  if(datLo<lo){ctx.textBaseline="bottom";ctx.fillText(T("▼ values below"),L+pw-6,T0+ph-4);}
}

// ---------- CSV of the graph data (machine-readable: comma, decimal point) ----------
$("csv").onclick=()=>{
  if(!P.length||!cfg)return;
  let s=T("# Load cell chart data (mean/min/max per point), rate={0} SPS, unit={1}",cfg.rate,unitShort())+"\n";
  s+="# tara="+cfg.tare+" faktor="+cfg.factor+" uv_count="+cfg.uv+" glaettung_s="+cfg.filter+"\n"+T("t_ms,mean,min,max,smoothed")+"\n";
  for(const p of P)s+=p[0]+","+convertValue(p[1])+","+convertValue(p[2])+","+convertValue(p[3])+","+(p.length>4?convertValue(p[4]):"")+"\n";
  const a=document.createElement("a");
  a.href=URL.createObjectURL(new Blob([s],{type:"text/csv"}));
  a.download="opensmartpress_"+new Date().toISOString().replace(/[:.]/g,"-")+".csv";
  document.body.appendChild(a);a.click();a.remove();
  setTimeout(()=>URL.revokeObjectURL(a.href),2000);
};

// ---------- Language: translate static texts, redraw everything on a switch ----------
const filterTexts=()=>[...selFl.options].forEach(o=>{if(o.value!=="0")o.textContent=Number(o.value).toLocaleString(LOC())+" s";});
startLanguage(()=>{
  filterTexts();showStats();
  if(last){showValue();showStatus();showDrive();sfShow();sfShowResult();sfDraw();showBanners();}
  else showStatus();
});
filterTexts();

poll();
requestAnimationFrame(draw);
</script>
</body></html>
)DEVICE";
