/*
 * wifi.h - page /wifi: set up the WLAN (find a network, credentials, hotspot)
 *
 * Reachable in the configured network (Settings > WLAN or Scale & drive) and as the only page via the open setup
 * hotspot (first step of the first start-up; then it continues on /setup, ?from=setup leads back there).
 * Polls /wifi/status, scans via POST /wifi a=scan and /wifi/networks, saves via POST /wifi a=save (see wifi_web.cpp).
 * Language: English texts here, /language.js translates (T(), TF() for error texts of the firmware).
 */
#pragma once

static const char WIFI_HTML[] = R"WIFI(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>WLAN setup</title>
<link rel="stylesheet" href="/style.css">
<script src="/language.js"></script>
<script>try{const t=localStorage.getItem("osp_theme");if(t==="light"||t==="dark")document.documentElement.dataset.theme=t;}catch(e){}</script>
<style>
.networks{display:flex;flex-direction:column;gap:6px;margin:10px 0}
.networks button{display:flex;justify-content:space-between;gap:12px;text-align:left}
.networks button span:last-child{opacity:.7;white-space:nowrap}
.wlform{display:grid;gap:10px;max-width:420px}
.wlform label{display:flex;flex-direction:column;align-items:stretch;gap:4px}
.wlform input[type=text],.wlform input[type=password]{width:100%;box-sizing:border-box}
.wlstat{display:grid;grid-template-columns:auto 1fr;gap:4px 14px;margin:6px 0}
.wlstat b{font-weight:600}
.pagehead h1{font-size:28px;font-weight:700}
.wlform label.row{flex-direction:row}
</style></head><body>
<header class="topbar"><div class="inner">
  <a class="brand" href="/"><svg width="30" height="30" viewBox="0 0 28 28" aria-hidden="true"><path d="M7.6 2.5H20.8L26 7.75V25.5H2V8.07zM8.9 6.85L6.55 9.28V21.7H21.5V9.28L19.1 6.85z" fill="currentColor" fill-rule="evenodd"/><path d="M11.9 6.85h4.3v8.45h-4.3zM8.15 18.7h11.8v3h-11.8z" class="red"/></svg>
    <span>OpenSmart<em>Press</em><small>WLAN setup</small></span></a>
  <div class="right">
    <div class="langpick" title="Language / Sprache"><button data-l="de">DE</button><button data-l="en">EN</button></div>
    <a class="button" id="back" href="/#settings" hidden>Back to the scale</a>
  </div>
</div></header>
<main>
<div class="pagehead"><h1>WLAN</h1></div>

<div class="card">
  <div class="title">Connection</div>
  <div class="wlstat">
    <span>Network</span><b id="sNetwork">–</b>
    <span>State</span><b id="sState">–</b>
    <span>Address</span><b id="sAddress">–</b>
    <span>Hotspot</span><b id="sHotspot">–</b>
  </div>
  <div class="buttons">
    <button id="hsOpen" hidden>Open hotspot</button>
    <button id="hsClose" hidden>Close hotspot now</button>
  </div>
</div>

<div class="card" id="nextStep" hidden>
  <div class="title">Next step</div>
  <div id="nextText"></div>
  <div class="buttons" id="nextButton" hidden><a class="button primary" href="/setup">Continue to setup</a></div>
</div>

<div class="card">
  <div class="title">Choose network</div>
  <div class="sub">2.4 GHz networks only. After saving, the scale connects to the network. If that works, the hotspot closes after 60 s – then reconnect your phone to your own WLAN and open the address below.</div>
  <div class="buttons"><button id="scan">Search networks</button></div>
  <div class="networks" id="networks"></div>
  <form class="wlform" id="form" autocomplete="off">
    <label>Network name (SSID) <input type="text" id="ssid" maxlength="32" required></label>
    <label>Password <input type="password" id="pw" maxlength="63" placeholder="leave empty = keep current one"></label>
    <label class="row"><span><input type="checkbox" id="pwShow"> Show password</span></label>
    <label>Device name <input type="text" id="name" maxlength="22" pattern="[a-zA-Z0-9\-]*" title="a–z, 0–9 and -; the scale is then reachable at http://name.local"></label>
    <div class="buttons"><button class="primary" type="submit" id="save">Save and connect</button></div>
  </form>
</div>

<div class="card">
  <div class="title">Delete credentials</div>
  <div class="sub">Deletes network and password and opens the setup hotspot.</div>
  <div class="buttons"><button class="stop" id="forget">Delete credentials</button></div>
</div>
</main>
<script>
"use strict";
const $=id=>document.getElementById(id);
let st=null,savedAt=0,failures=0;
const ERRORS=["","Network not found","Wrong password","Connection failed"];

async function post(data){
  try{
    const r=await fetch("/wifi",{method:"POST",headers:{"X-OpenSmartPress":"1"},body:new URLSearchParams(data)});
    const t=await r.text();
    if(!r.ok){alert(TF(t));return false;}
    return true;
  }catch(e){alert(T("No connection to the Pico"));return false;}
}

function render(){
  if(!st)return;
  $("sNetwork").textContent=st.has_credentials?st.ssid:T("none set");
  let z;
  if(st.connected)z=T("connected ({0} dBm)",st.rssi);
  else if(!st.has_credentials)z=T("no credentials");
  else if(st.error)z=T(ERRORS[st.error]||ERRORS[3]);
  else z=T("connecting …");
  $("sState").textContent=z;
  $("sState").className=st.connected?"ok":(st.error?"warn":"");
  const a=$("sAddress");a.textContent="";
  if(st.connected){
    for(const u of ["http://"+st.name+".local","http://"+st.ip]){
      const l=document.createElement("a");l.href=u;l.textContent=u;a.append(l," ");
    }
  }else a.textContent="http://"+st.name+".local";
  $("sHotspot").textContent=st.hotspot?(st.closes_in?T("open ({0}), closes in {1} s",st.hs_ssid,st.closes_in):T("open ({0})",st.hs_ssid)):T("closed");
  $("hsOpen").hidden=st.hotspot;$("hsClose").hidden=!st.hotspot;
  $("back").hidden=!!st.via_hotspot;
  // After connecting: from the hotspot back to the own network, otherwise straight on to the setup
  $("nextStep").hidden=!st.connected;
  $("nextButton").hidden=!!st.via_hotspot;
  $("nextText").textContent=st.via_hotspot?T("Connected to {0}. Now connect your phone or PC to this network again and open http://{1}.local/einrichtung – setup continues there (scale, drive).",st.ssid,st.name):
    T("Connected. Continue with scale and drive.");
  if(!$("ssid").value&&st.has_credentials&&document.activeElement!==$("ssid"))$("ssid").value=st.ssid;
  if(!$("name").value&&document.activeElement!==$("name"))$("name").value=st.name;
}

async function poll(){
  try{
    const r=await fetch("/wifi/status",{cache:"no-store"});
    st=await r.json();failures=0;render();
  }catch(e){
    failures++;
    if(savedAt&&failures>2){
      $("sState").textContent=T("Hotspot connection lost. If the connection worked, the scale is reachable in the chosen network at http://{0}.local.",st?st.name:"opensmartpress");
    }
  }
  setTimeout(poll,1500);
}

async function scan(){
  const b=$("scan");b.disabled=true;b.textContent=T("searching …");
  if(await post({a:"scan"})){
    for(let i=0;i<40;i++){
      await new Promise(res=>setTimeout(res,500));
      try{
        const j=await (await fetch("/wifi/networks",{cache:"no-store"})).json();
        if(j.scanning)continue;
        const box=$("networks");box.textContent="";
        j.n.sort((x,y)=>y[1]-x[1]);
        if(!j.n.length)box.textContent=T("No networks found.");
        for(const [ssid,rssi,isOpen] of j.n){
          const k=document.createElement("button");k.type="button";
          const s1=document.createElement("span");s1.textContent=ssid;
          const s2=document.createElement("span");s2.textContent=(isOpen?T("open"):"🔒")+" "+rssi+" dBm";
          k.append(s1,s2);
          k.onclick=()=>{$("ssid").value=ssid;$("pw").value="";$("pw").focus();};
          box.append(k);
        }
        break;
      }catch(e){}
    }
  }
  b.disabled=false;b.textContent=T("Search networks");
}

$("scan").onclick=scan;
$("pwShow").onchange=e=>{$("pw").type=e.target.checked?"text":"password";};
$("hsOpen").onclick=()=>post({a:"hotspot_on"});
$("hsClose").onclick=()=>{if(st&&!st.connected&&!confirm(T("The scale is not connected to any network. Close the hotspot anyway?")))return;post({a:"hotspot_off"});};
$("forget").onclick=()=>{if(confirm(T("Really delete network and password?")))post({a:"forget"});};
$("form").onsubmit=async e=>{
  e.preventDefault();
  const d={a:"save",ssid:$("ssid").value,name:$("name").value.trim().toLowerCase()};
  const pw=$("pw").value;
  if(pw||!st||d.ssid!==st.ssid)d.pw=pw;
  if(pw&&pw.length<8){alert(T("The password must have at least 8 characters."));return;}
  if(await post(d)){savedAt=Date.now();$("pw").value="";$("sState").textContent=T("connecting …");}
};
if(new URLSearchParams(location.search).get("from")==="setup"){
  const z=$("back");z.href="/setup#s1";z.textContent="Back to setup";
}
startLanguage(render);
poll();
</script>
</body></html>)WIFI";
