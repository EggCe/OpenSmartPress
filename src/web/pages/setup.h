/*
 * setup.h - setup assistant of the web UI (/setup, no external files)
 *
 * Guides through the first start (Settings::setupFlags without SETUP_DONE, the main page redirects here):
 *   0 safety           - confirm the notes (emergency stop, no cartridge, hands off); needed for every move here
 *   1 WLAN             - state from /wifi/status, change on /wifi?from=setup
 *   2 scale            - data rate 2000 SPS (r 2000), tare (t), test weight (k <g>), zero check, save (s)
 *   3 drive            - steps/mm from pulses per turn, lead, ratio; stroke, max. force, ENA, ALM (mp ...)
 *   4 check the drive  - 2 mm up: confirm the direction (otherwise mp dir), 10 mm up: measure the travel
 *                        (otherwise correct mp spmm), then 'setup drive ok' (without it the firmware refuses mot cal/press)
 *   5 calibrate stroke - mot cal with a checklist, return distance (mp calreturn)
 *   6 done             - 'setup done' + 's'
 * Moves are only possible after step 0 and the checklist of the step; independently of that the firmware checks
 * calibration, data rate, force limits and the check bit (motor.cpp, press.cpp).
 *
 * Data: GET /data (as in device.h, 3x per second), commands via POST /cmd (header X-OpenSmartPress).
 * Language: English texts here, /language.js translates (T(), TF() for firmware texts).
 */
#pragma once

static const char SETUP_HTML[] = R"SETUP(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>OpenSmartPress – Setup</title>
<link rel="stylesheet" href="/style.css">
<script src="/language.js"></script>
<script>try{const t=localStorage.getItem("osp_theme");if(t==="light"||t==="dark")document.documentElement.dataset.theme=t;}catch(e){}</script>
<style>
main{max-width:980px}
.pagehead{display:flex;flex-wrap:wrap;gap:12px 20px;align-items:flex-end;justify-content:space-between}
.pagehead h1{font-size:28px;font-weight:700;letter-spacing:-.01em}
.progress{display:flex;flex-wrap:wrap;gap:6px;margin-top:18px}
.progress button{display:inline-flex;align-items:center;gap:8px;min-height:40px;padding:0 12px 0 6px;border-radius:999px;font-weight:600;color:var(--text2)}
.progress button .nr{width:28px;height:28px;border-radius:50%;display:grid;place-items:center;font-size:13px;background:var(--bg2);border:1px solid var(--border2)}
.progress button.ok .nr{background:var(--okBg);border-color:transparent;color:var(--okText)}
.progress button.active{background:var(--navActive);border-color:transparent;color:var(--navActiveText)}
.progress button.active .nr{background:var(--action);border-color:var(--action);color:var(--actionText)}
.panel h2{font-size:20px;font-weight:700;margin-bottom:6px}
.panel p{margin:8px 0;color:var(--text2);max-width:760px}
.hints{margin:10px 0 0;padding-left:22px;color:var(--text2)}
.hints li{margin:6px 0}
.hints b{color:var(--text)}
.confirm{margin-top:14px;padding:12px 14px;border:1px solid var(--border2);border-radius:12px;background:var(--bg2);align-items:flex-start}
.confirm input{margin-top:2px;flex:none}
.dangerbox{margin-top:14px;padding:12px 14px;border-radius:12px;background:var(--warnBg);color:var(--warnText);font-weight:600}
.livescale{display:flex;flex-wrap:wrap;gap:10px 28px;align-items:flex-end;padding:14px 16px;margin:14px 0 4px;border-radius:14px;background:var(--bg2);border:1px solid var(--border)}
.livescale .value{font-size:40px}
.livescale .unit{font-size:18px}
.formgrid{display:grid;grid-template-columns:minmax(0,1fr) 130px 52px;gap:10px 12px;align-items:center;max-width:640px;margin-top:12px}
.formgrid input,.formgrid select{width:100%}
.formgrid span{color:var(--quiet);font-size:13px}
.formgrid select{grid-column:2/4}
.result{margin-top:8px;font-size:14px}
.question{margin-top:12px;padding:12px 14px;border:1px solid var(--accent2);border-radius:12px}
.question b{display:block;margin-bottom:4px}
.lower{display:flex;flex-wrap:wrap;gap:8px;justify-content:space-between;margin-top:22px;padding-top:16px;border-top:1px solid var(--border)}
.status2{display:grid;grid-template-columns:auto 1fr;gap:4px 14px;margin:8px 0}
.status2 b{font-weight:600}
</style></head><body>
<div class="banner offline" id="offlineBanner" role="alert" hidden>No connection to the Pico – commands are locked, the page reconnects automatically.</div>
<header class="topbar"><div class="inner">
  <a class="brand" href="/"><svg width="30" height="30" viewBox="0 0 28 28" aria-hidden="true"><path d="M7.6 2.5H20.8L26 7.75V25.5H2V8.07zM8.9 6.85L6.55 9.28V21.7H21.5V9.28L19.1 6.85z" fill="currentColor" fill-rule="evenodd"/><path d="M11.9 6.85h4.3v8.45h-4.3zM8.15 18.7h11.8v3h-11.8z" class="red"/></svg>
    <span>OpenSmart<em>Press</em><small>Setup</small></span></a>
  <div class="right">
    <div class="status" id="status">connecting …</div>
    <div class="langpick" title="Language / Sprache"><button data-l="de">DE</button><button data-l="en">EN</button></div>
    <a class="chip" href="https://github.com/EggCe/OpenSmartPress/blob/main/help.md#setup" data-href-de="https://github.com/EggCe/OpenSmartPress/blob/main/help.de.md#einrichtung" target="_blank" rel="noopener">Help</a>
    <a class="button" id="later" href="/" title="Close the assistant; pressing stays locked until scale and drive are set up">Later</a>
  </div>
</div></header>
<main>
<div class="pagehead"><div><div class="sub">First start-up</div><h1>Setup</h1></div></div>
<nav class="progress" id="progress" aria-label="Steps"></nav>

<!-- 0 safety -->
<section class="card panel" data-step="0" hidden>
  <h2>Safety first</h2>
  <p>The assistant moves the drive. A Nema 23 motor on a spindle pushes many times the 50 kg the load cell is
    built for. The firmware stops immediately on contact and at the maximum force – but that does not replace an
    emergency stop.</p>
  <ul class="hints">
    <li><b>Emergency stop:</b> A hard-wired emergency stop disconnects the supply of the stepper driver and is within reach. The STOP push-button and the STOP buttons are not an emergency stop.</li>
    <li><b>No cartridge, no case</b> in the press while the assistant is running.</li>
    <li><b>Hands and tools</b> out of the area below the ram as soon as a move starts.</li>
    <li>Press set up firmly, load cell and die mounted, all connectors plugged in.</li>
    <li>Stop at any time with <b>STOP</b> (bar at the bottom, Esc key or STOP push-button).</li>
  </ul>
  <label class="confirm"><input type="checkbox" id="safetyOk"> <span>I have read the notes, the emergency stop is installed and within reach.</span></label>
  <div class="lower"><span></span><button class="primary" data-next>Next</button></div>
</section>

<!-- 1 WLAN -->
<section class="card panel" data-step="1" hidden>
  <h2>WLAN</h2>
  <p>This page already runs over the WLAN – the connection works. Device name and network can be checked here.</p>
  <div class="status2">
    <span>Network</span><b id="wNetwork">–</b>
    <span>State</span><b id="wState">–</b>
    <span>Address</span><b id="wAddress">–</b>
  </div>
  <div class="buttons"><a class="button" href="/wifi?from=setup">Change WLAN …</a></div>
  <div class="lower"><button data-back>Back</button><button class="primary" data-next>Next</button></div>
</section>

<!-- 2 scale -->
<section class="card panel" data-step="2" hidden>
  <h2>Calibrate scale</h2>
  <p>Without a calibrated scale the force limits are unreliable – the drive only moves after calibration. Best
    calibrate 15–30 min after switching on, when the electronics are warm.</p>
  <div class="livescale">
    <div><div class="caption">Scale live</div><span class="value" id="gValue">–</span><span class="unit">g</span></div>
    <div class="sub" id="gSub">&nbsp;</div>
  </div>
  <div class="step" id="g1"><div class="nr">1</div><div>
    <b>Data rate 2000 SPS</b>
    <div class="sub" id="g1t">–</div>
    <div class="buttons"><button class="sends" id="gRate">Set</button></div></div></div>
  <div class="step" id="g2"><div class="nr">2</div><div>
    <b>Zero point (tare)</b>
    <div class="sub">Insert the die or holder as in operation, nothing else on the cell, do not touch. Averages about 2 s.</div>
    <div class="buttons"><button class="sends" id="gTare">Set tare</button></div></div></div>
  <div class="step" id="g3"><div class="nr">3</div><div>
    <b>Place the test weight</b>
    <div class="sub">Place an exactly known weight in the centre, preferably 5 kg or more (e.g. a re-weighed weight plate). Wait about 10 s until the reading is steady.</div>
    <div class="toolbar" style="margin-top:8px"><label>Weight [g] <input type="number" id="gWeight" min="100" max="50000" step="any" value="5000"></label>
      <button class="primary sends" id="gCal">Calibrate</button></div>
    <div class="result" id="g3t"></div></div></div>
  <div class="step" id="g4"><div class="nr">4</div><div>
    <b>Check and save</b>
    <div class="sub">Remove the weight: the reading must return to about 0 g. Then save – tare and factor survive a restart.</div>
    <div class="result" id="g4t"></div>
    <div class="buttons"><button class="primary sends" id="gSave">Correct – save</button></div></div></div>
  <div class="lower"><button data-back>Back</button><button class="primary" data-next>Next</button></div>
</section>

<!-- 3 set up the drive -->
<section class="card panel" data-step="3" hidden>
  <h2>Set up the drive</h2>
  <p>The values are on the DIP switches of the HB808C driver and on the spindle. Steps per mm are measured in the
    next step – a wrong value would otherwise make the drive move further than displayed.</p>
  <div class="formgrid">
    <label for="aPpr" title="Set on the HB808C with SW1–4 (control board: 4000)">Pulses per motor revolution</label><input type="number" id="aPpr" min="200" max="25600" step="1"><span></span>
    <label for="aLead" title="Travel per spindle revolution, e.g. SFU1605 = 5 mm">Spindle pitch</label><input type="number" id="aLead" min="0.5" max="40" step="any"><span>mm</span>
    <label for="aRatio" title="Motor revolutions per spindle revolution (belt/gear); directly coupled = 1">Gear ratio</label><input type="number" id="aRatio" min="0.1" max="100" step="any"><span>: 1</span>
    <label>= steps per mm</label><b id="aSpmm">–</b><span></span>
    <label for="aStroke" title="Longest move of the stroke calibration: a little more than the distance from the ram (top) to the die, at most 45 mm">Usable stroke</label><input type="number" id="aStroke" min="1" max="45" step="0.5"><span>mm</span>
    <label for="aFmax" title="At this force the motor stops immediately. 20–30 kg is usually enough for bullets; lower protects parts in case of faults.">Max. force</label><input type="number" id="aFmax" min="1" max="50" step="0.5"><span>kg</span>
    <label for="aEna" title="ENA disables the driver; a normally closed contact of the emergency stop contactor between ENA− and GND keeps it off even if the contactor welds (README, Drive)">ENA (driver enable)</label>
    <select id="aEna"><option value="1">connected (recommended)</option><option value="0">not wired</option><option value="2">connected, inverted</option></select>
    <label for="aAlm" title="Alarm output of the driver (following error, overcurrent) – stops every move">ALM (driver alarm)</label>
    <select id="aAlm"><option value="0">not used</option><option value="1">Alarm on LOW</option><option value="2">Alarm on HIGH</option></select>
  </div>
  <div class="sub" id="aInfo">&nbsp;</div>
  <div class="buttons"><button class="primary sends" id="aApply">Apply and save</button></div>
  <div class="lower"><button data-back>Back</button><button class="primary" data-next>Next</button></div>
</section>

<!-- 4 check the drive -->
<section class="card panel" data-step="4" hidden>
  <h2>Check drive: direction and travel</h2>
  <p>Two short moves upwards. Only then does the firmware allow the stroke calibration and seating – a wrong
    direction would otherwise drive into the upper stop without force monitoring.</p>
  <div class="dangerbox" id="pBlocked" hidden></div>
  <label class="confirm"><input type="checkbox" id="pSafe"> <span>The ram is at least 15 mm below the upper stop and above the die. No cartridge, hands out of the press area, emergency stop within reach.</span></label>
  <div class="step" id="p1"><div class="nr">1</div><div>
    <b>Direction</b>
    <div class="sub">Moves 2 mm up. Watch which way the ram moves.</div>
    <div class="buttons"><button class="sends" id="pDirection">▲ Move up 2 mm</button></div>
    <div class="question" id="pQuestion" hidden><b>Which way did the ram move?</b>
      <div class="buttons" style="margin-top:6px"><button id="pUp">Up</button><button id="pDown">Down</button><button id="pNone">Not at all</button></div></div>
    <div class="result" id="p1t"></div></div></div>
  <div class="step" id="p2"><div class="nr">2</div><div>
    <b>Path</b>
    <div class="sub">Measure the distance from the ram to a fixed point (caliper, ruler), move up 10 mm, measure again.</div>
    <div class="buttons"><button class="sends" id="pTravel">▲ Move up 10 mm</button>
      <label>measured [mm] <input type="number" id="pMeasured" min="1" max="50" step="0.05" value="10"></label>
      <button id="pTravelOk">Apply</button></div>
    <div class="result" id="p2t"></div></div></div>
  <div class="step" id="p3"><div class="nr">3</div><div>
    <b>Confirm</b>
    <div class="sub">Direction and travel are correct. If steps/mm or the direction are changed later, the check is needed again.</div>
    <div class="buttons"><button class="primary sends" id="pConfirm">Drive checked</button></div>
    <div class="result" id="p3t"></div></div></div>
  <div class="toolbar" id="pJog" style="margin-top:14px"><span class="sub">Jog:</span>
    <button class="sends" data-jog="mot up 5">▲ 5 mm</button><button class="sends" data-jog="mot up 1">▲ 1 mm</button>
    <button class="sends" data-jog="mot down 1">▼ 1 mm</button><button class="sends" data-jog="mot down 5">▼ 5 mm</button>
    <button class="stop" data-c="x">STOP</button></div>
  <div class="lower"><button data-back>Back</button><button class="primary" data-next>Next</button></div>
</section>

<!-- 5 calibrate the stroke -->
<section class="card panel" data-step="5" hidden>
  <h2>Calibrate stroke</h2>
  <p id="hText"></p>
  <div class="dangerbox" id="hBlocked" hidden></div>
  <div class="formgrid">
    <label for="hReturn" title="After calibrating, stop this far above the die – that is the start position of every cartridge. 0 = back to the position before calibrating">Then stop above the die at</label>
    <input type="number" id="hReturn" min="0" max="45" step="0.5"><span>mm</span>
  </div>
  <label class="confirm"><input type="checkbox" id="hSafe"> <span>Die inserted, no cartridge and no case, nothing in the press area. The ram is above the die.</span></label>
  <div class="livescale">
    <div><div class="caption">Position</div><span class="value" id="hPos">–</span><span class="unit">mm</span></div>
    <div><div class="caption">Force</div><span class="value" id="hForce">–</span><span class="unit">kg</span></div>
    <div class="sub" id="hState">&nbsp;</div>
  </div>
  <div class="buttons"><button class="primary sends" id="hStart">Calibrate stroke</button><button class="stop" data-c="x">STOP</button></div>
  <div class="result" id="hResult"></div>
  <div class="toolbar" style="margin-top:14px"><span class="sub">Jog:</span>
    <button class="sends" data-jog="mot up 5">▲ 5 mm</button><button class="sends" data-jog="mot up 1">▲ 1 mm</button>
    <button class="sends" data-jog="mot down 1">▼ 1 mm</button><button class="sends" data-jog="mot down 5">▼ 5 mm</button></div>
  <div class="lower"><button data-back>Back</button><button class="primary" data-next>Next</button></div>
</section>

<!-- 6 done -->
<section class="card panel" data-step="6" hidden>
  <h2>Done</h2>
  <div id="fList"></div>
  <div class="buttons"><button class="primary sends" id="fFinish">Complete setup</button></div>
  <div class="result" id="fResult"></div>
  <p><b>After every power-up</b> (Seating page): with the die inserted, <b>Tare</b>, then <b>Calibrate stroke</b> – the position of the drive is unknown after switching off. Paths and speeds of seating are under Settings ›
    Seating sequence.</p>
  <div class="lower"><button data-back>Back</button><a class="button primary" href="/#seating">Go to seating</a></div>
</section>
</main>
<div class="stopbar" id="stopBar" hidden><span id="stopText">Drive moving</span>
  <button class="stop" data-c="x" title="Esc key">STOP</button></div>
<div class="notices" id="notices" role="status" aria-live="polite"></div>
<script>
"use strict";
const $=id=>document.getElementById(id);
const STEPS=["Safety","WLAN","Scale","Drive","Check drive","Stroke","Done"];
const EXCITATION_V=5;                                         // bridge excitation (config.h EXCITATION_V)
const SETUP_DRIVE_CHECKED=1,SETUP_DONE=2;                     // bits as SETUP_* in settings.h
let D=null,pn=null,ln=null,logRest="",logLoaded=false,offlineSince=Date.now(),dataNr=0,wl=null;
let active=0,busy=false;
const local={tareOk:false,calOk:false,saved:false,directionOk:false,travelled:false,travelOk:false,question:false,strokeTried:false};
const f=(v,d)=>isFinite(v)?Number(v).toLocaleString(LOC(),{minimumFractionDigits:d,maximumFractionDigits:d}):"–";
const fieldNum=id=>parseFloat(String($(id).value).replace(",","."));
const sleep=ms=>new Promise(r=>setTimeout(r,ms));
const ssRead=k=>{try{return sessionStorage.getItem(k);}catch(e){return null;}};
const ssWrite=(k,v)=>{try{sessionStorage.setItem(k,v);}catch(e){}};
let safetyOk=ssRead("osp_setup_safe")==="1";
$("safetyOk").checked=safetyOk;

// ---------- Notices (the Pico's replies after a command, errors always) ----------
let replyUntil=0;
function notify(text,kind){
  const box=$("notices"),el=document.createElement("div");
  el.className="notice"+(kind?" "+kind:"");el.textContent=text;box.appendChild(el);
  while(box.children.length>4)box.firstChild.remove();
  setTimeout(()=>el.remove(),kind==="error"?9000:kind==="warn"?7000:4000);
}
const MSG_ERROR=/ERROR|ALARM|sensor fault|invalid|unknown/i;
const MSG_WARN=/aborted|refused|\b(not|no|first)\b|Note:|warn|Drive (still )?moving/i;
function takeLog(next){
  const s=logRest+next,k=s.lastIndexOf("\n");
  if(k<0){logRest=s;return;}
  logRest=s.slice(k+1);
  if(!logLoaded)return;                                       // first reply = old history
  const now=Date.now(),l=[];
  for(const z of s.slice(0,k).split("\n")){
    if(!z.startsWith("#")||z.startsWith("#CFG"))continue;
    const t=z.replace(/^#\s*/,"").trim();
    if(!t||/^[-=]{3}/.test(t))continue;
    const kind=MSG_ERROR.test(t)?"error":MSG_WARN.test(t)?"warn":"";
    if(now<replyUntil||kind==="error")l.push([t,kind]);
  }
  for(const [t,kind] of l.slice(0,3))notify(t,kind);
}
async function command(c){
  replyUntil=Date.now()+3500;
  try{const r=await fetch("/cmd",{method:"POST",headers:{"X-OpenSmartPress":"1"},body:new URLSearchParams({c})});
    if(!r.ok)notify(T("Command “{0}” rejected (HTTP {1})",c,r.status),"error");
    return r.ok;}
  catch(e){notify(T("Command “{0}” not sent – no connection",c),"error");return false;}
}
document.querySelectorAll("button[data-c]").forEach(b=>b.onclick=()=>command(b.dataset.c));
document.addEventListener("keydown",e=>{if(e.key==="Escape")command("x");});   // Esc = STOP

// ---------- Polling ----------
async function poll(){
  let more=false;
  try{
    const q=new URLSearchParams();
    if(pn!==null)q.set("p",pn);
    if(ln!==null)q.set("l",ln);
    const ac=new AbortController(),timer=setTimeout(()=>ac.abort(),2500);
    try{
      const d=await (await fetch("/data?"+q,{cache:"no-store",signal:ac.signal})).json();
      offlineSince=0;pn=d.pn;takeLog(d.log);ln=d.ln;logLoaded=true;
      D=d;dataNr++;more=!!d.more;render();
    }finally{clearTimeout(timer);}
  }catch(e){if(!offlineSince)offlineSince=Date.now();render();}
  setTimeout(poll,more?0:300);
}
async function pollWifi(){
  if(active===1||!wl){try{wl=await (await fetch("/wifi/status",{cache:"no-store"})).json();render();}catch(e){}}
  setTimeout(pollWifi,3000);
}
// next /data reply until cond(D) holds
async function waitFor(cond,ms,text){
  const t0=Date.now();
  for(;;){
    const n=dataNr;
    while(dataNr===n){if(Date.now()-t0>ms)throw new Error(text);await sleep(50);}
    if(cond(D))return D;
  }
}
// Job of the firmware (tare, calibration): does it start and end? (/data: job)
async function runJob(c){
  if(!await command(c))return false;
  try{await waitFor(d=>!!d.job,2500,"");}catch(e){return false;}        // the reason is in the notice
  await waitFor(d=>!d.job,60000,T("Job takes too long."));
  return true;
}
// Move: does it start (position changes or running) and end? Returns the stop reason.
async function move(c,ms){
  const p0=D.mot.pos;
  if(!await command(c))throw new Error(T("Command not sent."));
  try{await waitFor(d=>d.mot.running||d.mot.pos!==p0,3000,"");}
  catch(e){throw new Error(T("Move did not start – see the message at the bottom right."));}
  await waitFor(d=>!d.mot.running,ms||60000,T("Move takes too long."));
  return D.mot.stop;
}
// sequence with locked buttons; errors as a notice
async function runLocked(fn){
  if(busy)return;
  busy=true;render();
  try{await fn();}catch(e){if(e&&e.message)notify(e.message,"warn");}
  finally{busy=false;render();}
}

// ---------- State of the steps ----------
const grams=c=>D?(c-D.cfg.tare)/D.cfg.factor:NaN;
const rateOk=()=>D&&D.cfg.rate>=500;
const offline=()=>!!offlineSince&&Date.now()-offlineSince>1200;
function isDone(i){
  if(!D)return false;
  const m=D.mot,e=D.cfg.setup||0;
  return [safetyOk,!!(wl&&wl.connected)||!offline(),!!D.cfg.cal&&rateOk(),!!m.ok,!!(e&SETUP_DRIVE_CHECKED),!!m.cur,!!(e&SETUP_DONE)][i];
}
function showStep(i){
  active=Math.max(0,Math.min(STEPS.length-1,i));
  document.querySelectorAll(".panel").forEach(p=>p.hidden=+p.dataset.step!==active);
  if(active===3)fillDriveForm();
  if(active===5)$("hReturn").value=D?String(D.mot.cal_return):"";
  if(active===2&&D&&!rateOk()&&!busy)runLocked(setRate);          // the scale needs 2000 SPS: set it right away
  try{history.replaceState(null,"","#s"+active);}catch(e){}
  window.scrollTo(0,0);render();
}
document.querySelectorAll("[data-next]").forEach(b=>b.onclick=()=>showStep(active+1));
document.querySelectorAll("[data-back]").forEach(b=>b.onclick=()=>showStep(active-1));
$("safetyOk").onchange=e=>{safetyOk=e.target.checked;ssWrite("osp_setup_safe",safetyOk?"1":"0");render();};
$("later").onclick=()=>ssWrite("osp_setup_later","1");         // the main page no longer redirects in this tab

// ---------- 2 scale ----------
async function setRate(){
  if(!await command("r 2000"))return;
  await waitFor(d=>d.cfg.rate_name===2000||d.cfg.rate>=500,8000,T("Data rate was not applied."));
}
$("gRate").onclick=()=>runLocked(setRate);
$("gTare").onclick=()=>runLocked(async()=>{local.tareOk=await runJob("t");local.saved=false;});
$("gCal").onclick=()=>runLocked(async()=>{
  const g=fieldNum("gWeight");
  if(!(g>=100&&g<=D.cfg.rated)){$("gWeight").focus();throw new Error(T("Enter a weight between 100 g and {0} g.",f(D.cfg.rated,0)));}
  if(!local.tareOk&&!confirm(T("Tare has not been set in this run yet. Calibrate with the previous zero point anyway?")))return;
  const old=D.cfg.factor;
  local.calOk=await runJob("k "+g)&&D.cfg.factor!==old;local.saved=false;
});
$("gSave").onclick=()=>runLocked(async()=>{if(await command("s"))local.saved=true;});
function sensitivity(){return Math.abs(D.cfg.factor)*D.cfg.rated*D.cfg.uv/1000/EXCITATION_V;}        // mV/V
function showScale(){
  const c=D.cfg,g=grams(D.w);
  $("gValue").textContent=f(g,1);
  $("gSub").textContent=c.cal?T("Factor {0} counts/g",f(c.factor,4)):T("not calibrated – estimate");
  const r1=rateOk();
  $("g1").classList.toggle("ok",r1);
  $("g1t").textContent=T("now {0} SPS",f(c.rate,0))+(r1?"":" – "+T("the drive needs at least 500 SPS"));
  $("g2").classList.toggle("ok",local.tareOk);
  $("g3").classList.toggle("ok",local.calOk||!!c.cal);
  const mvv=sensitivity(),plausible=mvv>=0.5&&mvv<=4;
  $("g3t").innerHTML=c.cal?T("Factor <b>{0}</b> counts/g, sensitivity <b>{1} mV/V</b>",f(c.factor,4),f(mvv,3))+
    (plausible?"":' · <span class="warn">'+T("unusual (typically 1–2 mV/V) – check weight and wiring")+'</span>')+
    (local.calOk?"":' · '+T("already calibrated; recalibrate only after changes to the cell or wiring")):"";
  const tol=Math.max(5,0.005*(fieldNum("gWeight")||5000)),zeroOk=Math.abs(g)<=tol;
  $("g4").classList.toggle("ok",local.saved);
  $("g4t").innerHTML=!c.cal?"":zeroOk?'<span class="ok">'+T("Zero point correct ({0} g)",f(g,1))+'</span>':
    '<span class="warn">'+T("Reading {0} g – weight removed? Otherwise repeat tare and calibration.",f(g,1))+'</span>';
  const s=busy||!!D.job||!!D.mot.running||offline();
  $("gRate").disabled=s||c.rate_name===2000;$("gTare").disabled=s;$("gCal").disabled=s||!r1;$("gSave").disabled=s||!c.cal;
}

// ---------- 3 set up the drive ----------
const AFORM="osp_setup_drive";
function fillDriveForm(){
  if(!D)return;
  const m=D.mot;
  let w=null;try{w=JSON.parse(localStorage.getItem(AFORM)||"zero");}catch(e){}
  if(!w||!m.ok||Math.abs(w.ppr*w.ratio/w.lead-m.spmm)>0.01)w={ppr:m.ok?Math.round(m.spmm*5):4000,lead:5,ratio:1};
  $("aPpr").value=w.ppr;$("aLead").value=w.lead;$("aRatio").value=w.ratio;
  $("aStroke").value=m.stroke;$("aFmax").value=Math.round(Math.min(m.fmax,D.cfg.rated)/100)/10;
  $("aEna").value=String(m.ena_mode);$("aAlm").value=String(m.alm_mode);
  computeDrive();
}
function driveValues(){
  const ppr=fieldNum("aPpr"),lead=fieldNum("aLead"),ratio=fieldNum("aRatio");
  return {ppr,lead,ratio,spmm:ppr*ratio/lead,stroke:fieldNum("aStroke"),fmax:fieldNum("aFmax"),ena:+$("aEna").value,alm:+$("aAlm").value};
}
function computeDrive(){
  const w=driveValues(),ok=w.spmm>0&&isFinite(w.spmm);
  $("aSpmm").textContent=ok?f(w.spmm,3):"–";
  $("aInfo").textContent=ok?T("Highest speed {0} mm/s (20 kHz step frequency), 1 step = {1} µm",f(20000/w.spmm,1),f(1000/w.spmm,2)):"";
}
["aPpr","aLead","aRatio"].forEach(id=>$(id).oninput=computeDrive);
$("aApply").onclick=()=>runLocked(async()=>{
  const w=driveValues(),nl=D.cfg.rated/1000;
  const badField=!(w.ppr>=200&&w.ppr<=25600)?"aPpr":!(w.lead>=0.5&&w.lead<=40)?"aLead":!(w.ratio>=0.1&&w.ratio<=100)?"aRatio":
    !(w.spmm>0&&w.spmm<=100000)?"aPpr":!(w.stroke>=1&&w.stroke<=45)?"aStroke":!(w.fmax>=1&&w.fmax<=nl)?"aFmax":null;
  if(badField){$(badField).focus();throw new Error(T("Check value: {0}",$(badField).labels[0].textContent));}
  if(w.ena===0&&!confirm(T("Without ENA the emergency stop relies on the driver supply alone. Continue without ENA anyway?")))return;
  const spmm=Math.round(w.spmm*1000)/1000;
  for(const c of ["mp spmm "+spmm,"mp stroke "+w.stroke,"mp fmax "+Math.round(w.fmax*1000),"mp ena "+w.ena,"mp alm "+w.alm])
    if(!await command(c))return;
  await waitFor(d=>Math.abs(d.mot.spmm-spmm)<0.01&&Math.abs(d.mot.stroke-w.stroke)<0.01&&d.mot.ena_mode===w.ena&&d.mot.alm_mode===w.alm,
    3000,T("Values were not applied – check the message."));
  try{localStorage.setItem(AFORM,JSON.stringify({ppr:w.ppr,lead:w.lead,ratio:w.ratio}));}catch(e){}
  await command("s");
  notify(T("Drive set up and saved."),"");
});

// ---------- 4 check the drive ----------
function moveBlocked(){                                       // reason why no move is possible here (or "")
  if(!D)return T("no connection");
  if(!safetyOk)return T("First confirm the safety notes (step 1).");
  if(!D.cfg.cal)return T("First calibrate the scale (step 3) – the drive does not move without force monitoring.");
  if(!rateOk())return T("Data rate below 500 SPS – set it in step 3.");
  if(!D.mot.ok)return T("First set up the drive (step 4).");
  if(D.mot.alm)return T("The driver reports an alarm – fix the cause (wiring, ALM setting).");
  return "";
}
$("pDirection").onclick=()=>runLocked(async()=>{
  local.directionOk=false;local.question=false;local.travelled=false;local.travelOk=false;$("p1t").textContent="";
  await move("mot up 2");
  local.question=true;
});
$("pUp").onclick=()=>{local.question=false;local.directionOk=true;$("p1t").innerHTML='<span class="ok">'+T("Direction is correct.")+'</span>';render();};
$("pDown").onclick=()=>runLocked(async()=>{
  local.question=false;
  const next=D.mot.dir?0:1;
  if(!await command("mp dir "+next))return;
  await waitFor(d=>d.mot.dir===next,3000,T("Direction was not changed."));
  $("p1t").innerHTML='<span class="warn">'+T("Direction reversed – please repeat the test.")+'</span>';
});
$("pNone").onclick=()=>{local.question=false;
  $("p1t").innerHTML='<span class="warn">'+T("No movement: check the driver supply and emergency stop, motor connector, PUL/DIR wiring and the ENA setting (step 4).")+'</span>';render();};
$("pTravel").onclick=()=>runLocked(async()=>{local.travelOk=false;await move("mot up 10");local.travelled=true;$("pMeasured").value="10";$("pMeasured").focus();});
$("pTravelOk").onclick=()=>runLocked(async()=>{
  const g=fieldNum("pMeasured");
  if(!(g>=1&&g<=50)){$("pMeasured").focus();return;}
  if(Math.abs(g-10)<=0.2){local.travelOk=true;$("p2t").innerHTML='<span class="ok">'+T("Travel is correct ({0} mm).",f(g,2))+'</span>';return;}
  const old=D.mot.spmm,next=Math.round(old*10/g*1000)/1000;
  if(!confirm(T("Measured {0} mm instead of 10 mm. Correct steps per mm from {1} to {2} and repeat the test?",f(g,2),f(old,3),f(next,3))))return;
  if(!await command("mp spmm "+next))return;
  await waitFor(d=>Math.abs(d.mot.spmm-next)<0.01,3000,T("Steps per mm were not applied."));
  try{localStorage.removeItem(AFORM);}catch(e){}
  local.travelled=false;
  $("p2t").innerHTML='<span class="warn">'+T("Steps per mm corrected – please move 10 mm again and measure.")+'</span>';
});
$("pConfirm").onclick=()=>runLocked(async()=>{
  if(!await command("setup drive ok"))return;
  await waitFor(d=>!!(d.cfg.setup&SETUP_DRIVE_CHECKED),3000,T("Confirmation was not applied."));
  await command("s");
});
document.querySelectorAll("[data-jog]").forEach(b=>b.onclick=()=>runLocked(async()=>{await move(b.dataset.jog);}));
function showDriveCheck(){
  const m=D.mot,blocked=moveBlocked(),checked=!!(D.cfg.setup&SETUP_DRIVE_CHECKED);
  $("pBlocked").hidden=!blocked;$("pBlocked").textContent=blocked;
  const allowed=!blocked&&$("pSafe").checked&&!busy&&!m.running&&!D.job&&!offline();
  $("p1").classList.toggle("ok",local.directionOk||checked&&!local.question);
  $("p2").classList.toggle("ok",local.travelOk||checked&&!local.travelled);
  $("p3").classList.toggle("ok",checked);
  $("pQuestion").hidden=!local.question;
  $("pDirection").disabled=!allowed||local.question;
  $("pTravel").disabled=!allowed||!local.directionOk;
  $("pTravelOk").disabled=!allowed||!local.travelled;$("pMeasured").disabled=!local.travelled;
  $("pConfirm").disabled=!allowed||!(local.directionOk&&local.travelOk)||checked;
  $("p3t").innerHTML=checked?'<span class="ok">'+T("Drive is checked.")+'</span>':"";
  // jogging only once the direction is known (before that ▼ might be ▲)
  $("pJog").querySelectorAll("[data-jog]").forEach(b=>b.disabled=!allowed||!(local.directionOk||checked));
  [$("pUp"),$("pDown"),$("pNone")].forEach(b=>b.disabled=busy);
}

// ---------- 5 calibrate the stroke ----------
$("hStart").onclick=()=>runLocked(async()=>{
  const r=fieldNum("hReturn");
  if(!(r>=0&&r<=45)){$("hReturn").focus();return;}
  if(Math.abs(r-D.mot.cal_return)>0.004){
    if(!await command("mp calreturn "+r))return;
    await waitFor(d=>Math.abs(d.mot.cal_return-r)<0.01,3000,T("Return distance was not applied."));
  }
  local.strokeTried=true;
  const g=await move("mot cal",240000);
  try{await waitFor(d=>!!d.mot.cur,1500,"");}catch(e){}      // core 0 reports the result only after the standstill
  if(D.mot.cur)await command("s");                             // save return distance and result
  else notify(T("Stroke calibration cancelled: {0}",TF(g)),"warn");
});
function showStroke(){
  const m=D.mot,blocked=moveBlocked()||(D.cfg.setup&SETUP_DRIVE_CHECKED?"":T("First check the drive (step 5)."));
  $("hText").textContent=T("The drive moves down slowly ({0} mm/s, at most {1} mm) until the cell senses force (contact from {2} g), pushes {3} steps further (at most {4} kg) and moves back. The contact point becomes path 0 of all seating curves.",
    f(m.v_search,2),f(m.stroke,1),f(m.contact_g,0),m.over,f(m.fmax/1000,1));
  $("hBlocked").hidden=!blocked;$("hBlocked").textContent=blocked;
  $("hPos").textContent=m.ok?f(m.pos/m.spmm,2):"–";
  $("hForce").textContent=f(m.load/1000,2);
  $("hState").textContent=TF(m.state)+(m.stop&&m.stop!=="-"?" · "+T("last stop:")+" "+TF(m.stop):"");
  const allowed=!blocked&&$("hSafe").checked&&!busy&&!m.running&&!D.job&&!offline();
  $("hStart").disabled=!allowed;$("hReturn").disabled=busy||!!m.running;
  document.querySelectorAll('[data-step="5"] [data-jog]').forEach(b=>b.disabled=!allowed);
  let e="";
  if(m.cur)e='<span class="ok">'+T("Calibrated: contact {0} mm below the start, end point +{1} steps at {2} kg.",f(m.cal_depth/m.spmm,3),m.cal_end,f(m.cal_force/1000,2))+'</span>';
  else if(!local.strokeTried)e="";
  else if(m.stop==="no contact found within the stroke")e='<span class="warn">'+T("No contact within {0} mm: move the ram closer to the die with ▼ or increase the stroke in step 4.",f(m.stroke,1))+'</span>';
  else if(m.stop==="maximum force reached")e='<span class="warn">'+T("Maximum force before contact: check the tare (step 3), relieve the drive with ▲.")+'</span>';
  $("hResult").innerHTML=e;
}

// ---------- 6 done ----------
$("fFinish").onclick=()=>runLocked(async()=>{
  if(!await command("setup done"))return;
  await waitFor(d=>!!(d.cfg.setup&SETUP_DONE),3000,T("Not complete yet – see the message."));
  await command("s");
  ssWrite("osp_setup_later","");
});
function showDone(){
  const z=[];
  for(let i=1;i<6;i++)z.push('<div class="step'+(isDone(i)?" ok":"")+'"><div class="nr">'+(i+1)+'</div><div><b>'+T(STEPS[i])+'</b></div></div>');
  $("fList").innerHTML=z.join("");
  const finished=isDone(6),all=[2,3,4].every(isDone)&&D.mot.cal;
  $("fFinish").disabled=busy||finished||!all||offline();
  $("fResult").innerHTML=finished?'<span class="ok">'+T("Setup completed and saved.")+'</span>':
    all?"":'<span class="warn">'+T("Some steps are still missing (no tick above).")+'</span>';
}

// ---------- Display ----------
function showProgress(){
  const el=$("progress");
  if(!el.children.length)STEPS.forEach((n,i)=>{
    const b=document.createElement("button");b.type="button";b.onclick=()=>showStep(i);
    b.innerHTML='<span class="nr">'+(i+1)+'</span><span></span>';el.appendChild(b);});
  [...el.children].forEach((b,i)=>{b.classList.toggle("active",i===active);b.classList.toggle("ok",isDone(i));
    b.lastChild.textContent=T(STEPS[i]);b.firstChild.textContent=isDone(i)?"✓":String(i+1);});
}
function render(){
  const off=offline();
  $("offlineBanner").hidden=!off;document.body.classList.toggle("offline",off);
  $("status").innerHTML=!D||off?'<span class="chip error"><span class="dot aus"></span>'+T("no connection")+'</span>':
    '<span class="chip good"><span class="dot"></span>'+f(D.cfg.rate,0)+' SPS</span>'+(D.mot.alm?'<span class="chip error">ALARM</span>':'');
  showProgress();
  document.querySelectorAll("[data-next]").forEach(b=>b.disabled=!isDone(active)&&active!==1);
  if(wl){
    $("wNetwork").textContent=wl.has_credentials?wl.ssid:T("none set");
    $("wState").textContent=wl.connected?T("connected ({0} dBm)",wl.rssi):T("not connected");
    $("wAddress").textContent="http://"+wl.name+".local"+(wl.ip?" · http://"+wl.ip:"");
  }
  if(!D)return;
  const m=D.mot,moving=!off&&!!m.running;
  $("stopBar").hidden=!moving;document.body.classList.toggle("moving",moving);
  if(moving)$("stopText").textContent=TF(m.state)+(m.ok?" · "+f(m.pos/m.spmm,2)+" mm":"")+" · "+f(m.load/1000,2)+" kg";
  if(active===2)showScale();
  if(active===4)showDriveCheck();
  if(active===5)showStroke();
  if(active===6)showDone();
}
$("pSafe").onchange=render;$("hSafe").onchange=render;

// Start: step from the hash (#s3), else the first one not done (safety applies per browser tab)
(async()=>{
  startLanguage(render);
  poll();pollWifi();
  try{await waitFor(()=>true,8000,"");}catch(e){}
  const h=/^#s(\d)$/.exec(location.hash);
  let i=h?+h[1]:0;
  if(!h){i=0;while(i<STEPS.length-1&&isDone(i))i++;if(i===1)i=2;}
  showStep(i);
})();
</script>
</body></html>)SETUP";
