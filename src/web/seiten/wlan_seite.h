/*
 * wlan_seite.h - Seite /wlan: WLAN einrichten (Netz suchen, Zugangsdaten, Hotspot)
 *
 * Erreichbar im eingestellten Netz (Einstellungen › WLAN bzw. Waage & Antrieb) und als einzige Seite über den
 * offenen Einrichtungs-Hotspot (erster Schritt der Inbetriebnahme; danach geht es auf /einrichtung weiter,
 * ?von=einrichtung führt dorthin zurück). Fragt /wlan/status ab, sucht über POST /wlan a=suchen und
 * /wlan/netze, speichert über POST /wlan a=speichern (siehe wlan_web.cpp).
 * Sprache: deutsche Texte hier, /sprache.js übersetzt (T(), TF() für Firmware-Fehlertexte).
 */
#pragma once

static const char WLAN_HTML[] = R"WLANSEITE(<!doctype html>
<html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>WLAN-Einrichtung</title>
<link rel="stylesheet" href="/stil.css">
<script>try{const t=localStorage.getItem("wz_thema");if(t==="hell"||t==="dunkel")document.documentElement.dataset.thema=t;}catch(e){}</script>
<script src="/sprache.js"></script>
<style>
.netze{display:flex;flex-direction:column;gap:6px;margin:10px 0}
.netze button{display:flex;justify-content:space-between;gap:12px;text-align:left}
.netze button span:last-child{opacity:.7;white-space:nowrap}
.wlform{display:grid;gap:10px;max-width:420px}
.wlform label{display:flex;flex-direction:column;align-items:stretch;gap:4px}
.wlform input[type=text],.wlform input[type=password]{width:100%;box-sizing:border-box}
.wlstat{display:grid;grid-template-columns:auto 1fr;gap:4px 14px;margin:6px 0}
.wlstat b{font-weight:600}
.seitenkopf h1{font-size:28px;font-weight:700}
.wlform label.zeile{flex-direction:row}
</style></head><body>
<header class="kopf"><div class="innen">
  <a class="marke" href="/"><svg width="30" height="30" viewBox="0 0 28 28" aria-hidden="true"><path d="M7.6 2.5H20.8L26 7.75V25.5H2V8.07zM8.9 6.85L6.55 9.28V21.7H21.5V9.28L19.1 6.85z" fill="currentColor" fill-rule="evenodd"/><path d="M11.9 6.85h4.3v8.45h-4.3zM8.15 18.7h11.8v3h-11.8z" class="rot"/></svg>
    <span>OpenSmart<em>Press</em><small>WLAN-Einrichtung</small></span></a>
  <div class="rechts">
    <div class="sprachwahl" title="Sprache / Language"><button data-l="de">DE</button><button data-l="en">EN</button></div>
    <a class="knopf" id="zurueck" href="/#einstellungen" hidden>Zurück zur Waage</a>
  </div>
</div></header>
<main>
<div class="seitenkopf"><h1>WLAN</h1></div>

<div class="karte">
  <div class="titel">Verbindung</div>
  <div class="wlstat">
    <span>Netz</span><b id="sNetz">–</b>
    <span>Zustand</span><b id="sZustand">–</b>
    <span>Adresse</span><b id="sAdresse">–</b>
    <span>Hotspot</span><b id="sHotspot">–</b>
  </div>
  <div class="knoepfe">
    <button id="hsAn" hidden>Hotspot öffnen</button>
    <button id="hsAus" hidden>Hotspot jetzt schließen</button>
  </div>
</div>

<div class="karte" id="weiter" hidden>
  <div class="titel">Nächster Schritt</div>
  <div id="weiterText"></div>
  <div class="knoepfe" id="weiterKnopf" hidden><a class="knopf primaer" href="/einrichtung">Weiter zur Einrichtung</a></div>
</div>

<div class="karte">
  <div class="titel">Netz wählen</div>
  <div class="sub">Nur 2,4-GHz-Netze. Nach dem Speichern verbindet sich die Waage mit dem Netz. Klappt das, schließt der Hotspot nach 60 s – danach das Handy wieder mit dem eigenen WLAN verbinden und die Adresse unten aufrufen.</div>
  <div class="knoepfe"><button id="suchen">Netze suchen</button></div>
  <div class="netze" id="netze"></div>
  <form class="wlform" id="form" autocomplete="off">
    <label>Netzname (SSID) <input type="text" id="ssid" maxlength="32" required></label>
    <label>Passwort <input type="password" id="pw" maxlength="63" placeholder="leer lassen = bisheriges behalten"></label>
    <label class="zeile"><span><input type="checkbox" id="pwZeigen"> Passwort anzeigen</span></label>
    <label>Gerätename <input type="text" id="name" maxlength="22" pattern="[a-zA-Z0-9\-]*" title="a–z, 0–9 und -; die Waage ist dann unter http://name.local erreichbar"></label>
    <div class="knoepfe"><button class="primaer" type="submit" id="speichern">Speichern und verbinden</button></div>
  </form>
</div>

<div class="karte">
  <div class="titel">Zugangsdaten löschen</div>
  <div class="sub">Löscht Netz und Passwort und öffnet den Einrichtungs-Hotspot.</div>
  <div class="knoepfe"><button class="stopp" id="vergessen">Zugangsdaten löschen</button></div>
</div>
</main>
<script>
"use strict";
const $=id=>document.getElementById(id);
let st=null,gespeichertUm=0,ausfall=0;
const FEHLER=["","Netz nicht gefunden","Passwort falsch","Verbindung fehlgeschlagen"];

async function senden(daten){
  try{
    const r=await fetch("/wlan",{method:"POST",headers:{"X-Waegezelle":"1"},body:new URLSearchParams(daten)});
    const t=await r.text();
    if(!r.ok){alert(TF(t));return false;}
    return true;
  }catch(e){alert(T("Keine Verbindung zum Pico"));return false;}
}

function zeigen(){
  if(!st)return;
  $("sNetz").textContent=st.zug?st.ssid:T("keins eingestellt");
  let z;
  if(st.verb)z=T("verbunden ({0} dBm)",st.rssi);
  else if(!st.zug)z=T("keine Zugangsdaten");
  else if(st.fehler)z=T(FEHLER[st.fehler]||FEHLER[3]);
  else z=T("verbinde …");
  $("sZustand").textContent=z;
  $("sZustand").className=st.verb?"ok":(st.fehler?"warn":"");
  const a=$("sAdresse");a.textContent="";
  if(st.verb){
    for(const u of ["http://"+st.name+".local","http://"+st.ip]){
      const l=document.createElement("a");l.href=u;l.textContent=u;a.append(l," ");
    }
  }else a.textContent="http://"+st.name+".local";
  $("sHotspot").textContent=st.hs?(st.aus?T("offen ({0}), schließt in {1} s",st.hsssid,st.aus):T("offen ({0})",st.hsssid)):T("geschlossen");
  $("hsAn").hidden=st.hs;$("hsAus").hidden=!st.hs;
  $("zurueck").hidden=!!st.hier;
  // Nach dem Verbinden: über den Hotspot zurück ins eigene Netz, sonst direkt weiter zur Einrichtung
  $("weiter").hidden=!st.verb;
  $("weiterKnopf").hidden=!!st.hier;
  $("weiterText").textContent=st.hier?T("Verbunden mit {0}. Handy bzw. PC jetzt wieder mit diesem Netz verbinden und http://{1}.local/einrichtung öffnen – dort geht die Einrichtung weiter (Waage, Antrieb).",st.ssid,st.name):
    T("Verbunden. Weiter mit Waage und Antrieb.");
  if(!$("ssid").value&&st.zug&&document.activeElement!==$("ssid"))$("ssid").value=st.ssid;
  if(!$("name").value&&document.activeElement!==$("name"))$("name").value=st.name;
}

async function abfragen(){
  try{
    const r=await fetch("/wlan/status",{cache:"no-store"});
    st=await r.json();ausfall=0;zeigen();
  }catch(e){
    ausfall++;
    if(gespeichertUm&&ausfall>2){
      $("sZustand").textContent=T("Hotspot-Verbindung unterbrochen. Hat die Verbindung geklappt, ist die Waage im gewählten Netz unter http://{0}.local erreichbar.",st?st.name:"opensmartpress");
    }
  }
  setTimeout(abfragen,1500);
}

async function suchen(){
  const b=$("suchen");b.disabled=true;b.textContent=T("suche …");
  if(await senden({a:"suchen"})){
    for(let i=0;i<40;i++){
      await new Promise(res=>setTimeout(res,500));
      try{
        const j=await (await fetch("/wlan/netze",{cache:"no-store"})).json();
        if(j.such)continue;
        const box=$("netze");box.textContent="";
        j.n.sort((x,y)=>y[1]-x[1]);
        if(!j.n.length)box.textContent=T("Keine Netze gefunden.");
        for(const [ssid,rssi,offen] of j.n){
          const k=document.createElement("button");k.type="button";
          const s1=document.createElement("span");s1.textContent=ssid;
          const s2=document.createElement("span");s2.textContent=(offen?T("offen"):"🔒")+" "+rssi+" dBm";
          k.append(s1,s2);
          k.onclick=()=>{$("ssid").value=ssid;$("pw").value="";$("pw").focus();};
          box.append(k);
        }
        break;
      }catch(e){}
    }
  }
  b.disabled=false;b.textContent=T("Netze suchen");
}

$("suchen").onclick=suchen;
$("pwZeigen").onchange=e=>{$("pw").type=e.target.checked?"text":"password";};
$("hsAn").onclick=()=>senden({a:"hotspot_an"});
$("hsAus").onclick=()=>{if(st&&!st.verb&&!confirm(T("Die Waage ist mit keinem Netz verbunden. Hotspot trotzdem schließen?")))return;senden({a:"hotspot_aus"});};
$("vergessen").onclick=()=>{if(confirm(T("Netz und Passwort wirklich löschen?")))senden({a:"vergessen"});};
$("form").onsubmit=async e=>{
  e.preventDefault();
  const d={a:"speichern",ssid:$("ssid").value,name:$("name").value.trim().toLowerCase()};
  const pw=$("pw").value;
  if(pw||!st||d.ssid!==st.ssid)d.pw=pw;
  if(pw&&pw.length<8){alert(T("Das Passwort muss mindestens 8 Zeichen haben."));return;}
  if(await senden(d)){gespeichertUm=Date.now();$("pw").value="";$("sZustand").textContent=T("verbinde …");}
};
if(new URLSearchParams(location.search).get("von")==="einrichtung"){
  const z=$("zurueck");z.href="/einrichtung#s1";z.textContent="Zurück zur Einrichtung";
}
spracheStart(zeigen);
abfragen();
</script>
</body></html>)WLANSEITE";
