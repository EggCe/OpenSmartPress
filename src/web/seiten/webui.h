/*
 * webui.h - Weboberfläche für Waegezelle_Test (eine Seite, ohne externe Dateien)
 *
 * Der Browser fragt 4x pro Sekunde /daten ab (JSON: Graphpunkte, Statistik,
 * Konfiguration, neue Log-Zeilen) und schickt Befehle per POST an /cmd.
 * Die Umrechnung Counts -> Gramm/µV passiert im Browser mit den Werten aus "cfg".
 *
 * Sprache: deutsche Texte stehen hier, /sprache.js (sprache.h) übersetzt sie ins Englische
 * (statischer Text beim Start, Texte aus dem Skript über T()).
 */
#pragma once

static const char WEBUI_HTML[] = R"WEBUI(<!doctype html>
<html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Wägezelle</title>
<link rel="stylesheet" href="/stil.css">
<script>try{document.documentElement.dataset.thema=localStorage.getItem("wz_thema")||"";
document.documentElement.dataset.modus=JSON.parse(localStorage.getItem("wz_modus")||'"bedienen"');}catch(e){document.documentElement.dataset.modus="bedienen";}</script>
<script src="/sprache.js"></script></head><body>
<div class="banner offline" id="offlineBanner" role="alert" hidden>Keine Verbindung zum Pico – Befehle sind gesperrt, die Seite verbindet sich von selbst neu.</div>
<main>
<header>
  <div class="marke">
    <div class="logo"><svg width="20" height="20" viewBox="0 0 20 20" fill="none" stroke="currentColor" stroke-width="2.2"
      stroke-linecap="round" stroke-linejoin="round"><polyline points="1,11 5,11 7.5,4 11,16 13.5,8 15.5,11 19,11"/></svg></div>
    <h1>EcklC <em>OpenSmartPress</em> <span>Wägezelle · ADS1256</span></h1>
  </div>
  <div class="kopfrechts">
    <div class="modus" title="Bedienen: nur was für die Produktion nötig ist · Einrichten: alle Einstellungen, Diagnose, Protokoll"><button data-m="bedienen">Bedienen</button><button data-m="einrichten">Einrichten</button></div>
    <div class="sprachwahl" title="Sprache / Language"><button data-l="de">DE</button><button data-l="en">EN</button></div>
    <div class="themen" title="Farbschema"><button data-t="" title="Grün / Schwarz"></button><button data-t="rot" title="Rot / Schwarz"></button><button data-t="hell" title="Blau / Hell"></button></div>
    <div class="status" id="status">verbinde …</div>
    <a class="chip" href="/presse">Pressen</a>
    <a class="chip einr" href="/wlan" title="WLAN-Netz und Gerätename einstellen">WLAN</a>
    <a class="chip" href="https://github.com/EggCe/OpenSmartPress/blob/main/help.md" data-href-en="https://github.com/EggCe/OpenSmartPress/blob/main/help.en.md" target="_blank" rel="noopener">Hilfe</a>
  </div>
</header>

<div class="oben">
  <div class="karte glow">
    <div class="titel">Gewicht</div>
    <div><span class="wert" id="wert">–</span><span class="einh" id="wertEinh">g</span></div>
    <div class="sub" id="wertSub">&nbsp;</div>
  </div>
  <div class="karte">
    <div class="titel">Steuerung</div>
    <div class="leiste">
      <label class="einr">Datenrate <select id="rate"></select></label>
      <label>Anzeige <select id="einheit"><option value="Gramm">Gramm</option><option value="µV">µV</option><option value="Counts">Counts</option></select></label>
      <label>Fenster [s] <input type="number" id="fenster" value="10" min="1" max="600" step="1"></label>
      <label class="einr">Glättung <select id="fl"><option value="0">aus</option><option value="0.02">0,02 s</option>
        <option value="0.05">0,05 s</option><option value="0.1">0,1 s</option><option value="0.2">0,2 s</option>
        <option value="0.5">0,5 s</option><option value="1">1 s</option><option value="2">2 s</option>
        <option value="5">5 s</option><option value="10">10 s</option><option value="30">30 s</option>
        <option value="60">60 s</option></select></label>
      <label class="einr"><input type="checkbox" id="roh" checked> Rohsignal</label>
      <label class="einr">Statistik [s] <select id="ws"><option>0.5</option><option>1</option><option>2</option><option>5</option><option>10</option><option>30</option><option>60</option></select></label>
      <label class="einr"><input type="checkbox" id="band" checked> Min/Max-Band</label>
      <label><input type="checkbox" id="pause"> Pause</label>
      <label>Y-Skala <select id="ymodus"><option value="auto">Auto</option><option value="null">Auto mit Null</option>
        <option value="fest">Fest</option></select></label>
      <span class="yfest" id="yfest" hidden>
        <label>von <input type="number" id="ymin" step="any"></label>
        <label>bis <input type="number" id="ymax" step="any"></label>
        <button type="button" id="yauto">Auto</button>
      </span>
    </div>
    <div class="knoepfe">
      <button class="primaer" data-c="t" title="Mittelt etwa 2 s und setzt den Wert als Nullpunkt – nur bei entlasteter, ruhiger Zelle">Tara</button>
      <button class="einr sendet" id="kalOeffnen" title="Faktor mit einem bekannten Gewicht bestimmen">Waage kalibrieren …</button>
      <button class="einr" data-c="s" title="Tara, Faktor, Glättung, Datenrate und Ausgabemodus dauerhaft speichern (Befehl s)">Speichern</button>
      <button class="einr" data-c="n" title="Misst etwa 5 s ungeglättet und schreibt eine Rauschanalyse ins Protokoll – Zelle nicht berühren">Rauschtest</button>
      <button class="einr" data-c="nv" title="Misst nacheinander bei mehreren Datenraten (etwa 25 s) und vergleicht das Rauschen">Rauschvergleich</button>
      <button class="einr" data-c="i" title="Gerätestatus ins Protokoll schreiben">Info</button>
      <button data-c="x" title="Bricht Tara, Kalibrierung oder Rauschtest ab (wie STOPP)">Auftrag abbrechen</button>
      <button id="csv" title="Diagrammdaten herunterladen (Zeit, Mittel, Min, Max, geglättet)">CSV speichern</button>
    </div>
  </div>
</div>

<div class="karte glow">
  <div class="plotkopf"><div class="titel">Verlauf · Zeit / Gewicht</div>
    <div class="sub">Mausrad: zoomen · Ziehen: verschieben · Doppelklick: Auto</div></div>
  <canvas id="plot"></canvas>
</div>

<div class="karte" id="antriebKarte">
  <div class="plotkopf"><div class="titel">Antrieb · HB808C</div><div class="status" id="motStatus"></div></div>
  <div class="motraster">
    <div><div class="sub">Position</div><div class="motwert" id="motPos">–</div><div class="sub" id="motPosSub">&nbsp;</div></div>
    <div><div class="sub">Letzte Hub-Kalibrierung</div><div class="motkal" id="motKal">–</div></div>
  </div>
  <div class="knoepfe">
    <button class="primaer" data-c="mot kal" title="Fährt langsam auf das Werkzeug, merkt sich den Werkzeug-Endpunkt (Weg 0) und fährt zurück – ohne Werkstück">Hub kalibrieren</button>
    <button class="einr" data-c="mot auf 5">Auf 5 mm</button>
    <button class="einr" data-c="mot auf 1">Auf 1 mm</button>
    <button class="einr" data-c="mot ab 1">Ab 1 mm</button>
    <button class="einr" data-c="mot ab 0.1">Ab 0,1 mm</button>
    <button class="stopp" data-c="x" title="Taste Esc">STOPP</button>
  </div>
  <div class="sub einr" id="motParam">&nbsp;</div>
</div>

<div class="unten einr">
  <div class="karte"><div class="titel">Live-Statistik</div><div id="stat">warte auf Daten …</div></div>
  <div class="karte">
    <div class="titel">Protokoll</div>
    <pre id="log"></pre>
    <div style="display:flex;gap:6px;margin-top:8px">
      <input type="text" id="befehl" style="flex:1;min-width:0" placeholder="Befehl, z. B. r 2000 · nv 3 500 1000 2000 · k 5000">
      <button id="senden">Senden</button>
    </div>
  </div>
</div>
<dialog id="kalDlg">
  <div class="titel">Waage kalibrieren</div>
  <div class="sub">Bestimmt den Faktor Counts → Gramm mit einem bekannten Gewicht. Vorher 15–30 min warmlaufen lassen,
    Datenrate 2000 SPS.</div>
  <div class="schritt" id="k1"><div class="nr">1</div><div>
    <b>Waage entlasten und tarieren</b>
    <div class="sub">Alles abnehmen und warten, bis die Anzeige ruhig ist.</div>
    <div class="knoepfe"><button class="sendet" id="kalTara">Tara</button></div></div></div>
  <div class="schritt" id="k2"><div class="nr">2</div><div>
    <b>Bekanntes Gewicht auflegen</b>
    <div class="sub">Mittig, möglichst 5 kg oder mehr (kleine Gewichte vergrößern jeden Fehler). Etwa 10 s warten.</div>
    <div class="knoepfe"><label>Gewicht [g] <input type="number" id="kalG" min="1" max="50000" step="any" value="5000"></label>
      <button class="primaer sendet" id="kalStart">Kalibrieren</button></div></div></div>
  <div class="schritt" id="k3"><div class="nr">3</div><div>
    <b>Ergebnis prüfen und speichern</b>
    <div class="sub" id="kalErg">–</div>
    <div class="knoepfe"><button class="sendet" id="kalSpeichern">Speichern</button></div></div></div>
  <div class="sub" id="kalLauf">&nbsp;</div>
  <div class="knoepfe"><button id="kalZu">Schließen</button></div>
</dialog>
</main>
<div class="stoppleiste" id="stoppleiste" hidden><span id="stoppText">Antrieb fährt</span>
  <button class="stopp" data-c="x" title="Taste Esc">STOPP</button></div>
<div class="meldungen" id="meldungen" role="status" aria-live="polite"></div>
<script>
"use strict";

// ---------- Farbschema (gilt für beide Seiten, im Browser gespeichert) ----------
function themaSetzen(t){
  document.documentElement.dataset.thema=t;
  try{localStorage.setItem("wz_thema",t);}catch(e){}
  document.querySelectorAll(".themen button").forEach(b=>b.classList.toggle("aktiv",b.dataset.t===t));
}
document.querySelectorAll(".themen button").forEach(b=>b.onclick=()=>themaSetzen(b.dataset.t));
themaSetzen(document.documentElement.dataset.thema||"");
const RATEN=[2.5,5,10,15,25,30,50,60,100,500,1000,2000,3750,7500,15000,30000];
const $=id=>document.getElementById(id);
let cfg=null,pn=null,ln=null,P=[],st=null,letzt=null,online=false,wsGesetzt=false,logRest="",offlineSeit=Date.now();

// ---------- Modus Bedienen / Einrichten (gilt für beide Seiten, im Browser gespeichert) ----------
function modusSetzen(m){
  document.documentElement.dataset.modus=m;
  try{localStorage.setItem("wz_modus",JSON.stringify(m));}catch(e){}
  document.querySelectorAll(".modus button").forEach(b=>b.classList.toggle("aktiv",b.dataset.m===m));
}
document.querySelectorAll(".modus button").forEach(b=>b.onclick=()=>modusSetzen(b.dataset.m));
modusSetzen(document.documentElement.dataset.modus==="einrichten"?"einrichten":"bedienen");

// ---------- Bedienelemente ----------
const selRate=$("rate");
for(const r of RATEN){const o=document.createElement("option");o.value=String(r);o.textContent=r+" SPS";selRate.appendChild(o);}
selRate.onchange=()=>befehl("r "+selRate.value);
$("ws").onchange=()=>befehl("ws "+$("ws").value);
const selFl=$("fl");
selFl.onchange=()=>befehl("fl "+selFl.value);
// Auswahl an die Firmware angleichen (auch wenn per Befehl ein freier Wert gesetzt wurde)
function flAngleichen(s){
  if(document.activeElement===selFl)return;
  const v=String(s);
  if(![...selFl.options].some(o=>o.value===v)){
    const o=document.createElement("option");o.value=v;o.textContent=Number(v).toLocaleString(LOC())+" s";selFl.appendChild(o);
  }
  selFl.value=v;
}
document.querySelectorAll("button[data-c]").forEach(b=>b.onclick=()=>befehl(b.dataset.c));
$("senden").onclick=senden;
$("befehl").onkeydown=e=>{if(e.key==="Enter")senden();};
$("einheit").onchange=()=>{skalaSetzen("auto");wertZeigen();};   // feste Werte gelten nur für eine Einheit

// ---------- Y-Skala ----------
let geo=null;                       // Lage des Diagramms beim letzten Zeichnen (für die Maus)
let Pfest=null;                     // eingefrorene Daten während Pause
const zahl=v=>Number(Number(v).toPrecision(6));
function skalaSpeichern(){
  try{localStorage.setItem("wz_yskala",JSON.stringify({m:$("ymodus").value,a:$("ymin").value,b:$("ymax").value}));}catch(e){}
}
function skalaSetzen(modus,a,b){
  $("ymodus").value=modus;
  if(a!==undefined){$("ymin").value=zahl(a);$("ymax").value=zahl(b);}
  $("yfest").hidden=modus!=="fest";
  skalaSpeichern();
}
$("ymodus").onchange=()=>{
  const m=$("ymodus").value;
  // beim Umschalten auf "Fest" den gerade sichtbaren Bereich übernehmen
  if(m==="fest"&&geo&&!(+$("ymax").value>+$("ymin").value))skalaSetzen("fest",geo.lo,geo.hi);
  else skalaSetzen(m);
};
$("ymin").oninput=$("ymax").oninput=skalaSpeichern;
$("yauto").onclick=()=>skalaSetzen("auto");
$("pause").onchange=()=>{Pfest=$("pause").checked?P.slice():null;};
try{const s=JSON.parse(localStorage.getItem("wz_yskala")||"null");
  if(s){$("ymin").value=s.a;$("ymax").value=s.b;skalaSetzen(s.m);}}catch(e){}

// Maus im Diagramm: Rad zoomt um den Cursor, Ziehen verschiebt, Doppelklick = Auto
const cvPlot=$("plot");
function wertBeiY(y){return geo.hi-(y-geo.T)/geo.ph*(geo.hi-geo.lo);}
cvPlot.addEventListener("wheel",e=>{
  if(!geo)return;
  e.preventDefault();
  const r=cvPlot.getBoundingClientRect(),v=wertBeiY(e.clientY-r.top),k=e.deltaY>0?1.25:0.8;
  skalaSetzen("fest",v-(v-geo.lo)*k,v+(geo.hi-v)*k);
},{passive:false});
let zieh=null;
cvPlot.addEventListener("pointerdown",e=>{
  if(!geo||e.pointerType!=="mouse"||e.button!==0)return;   // Touch: Seite weiter scrollbar
  zieh={y:e.clientY,lo:geo.lo,hi:geo.hi};cvPlot.setPointerCapture(e.pointerId);
});
cvPlot.addEventListener("pointermove",e=>{
  if(!zieh)return;
  const dv=(e.clientY-zieh.y)/geo.ph*(zieh.hi-zieh.lo);
  skalaSetzen("fest",zieh.lo+dv,zieh.hi+dv);
});
cvPlot.addEventListener("pointerup",()=>{zieh=null;});
cvPlot.addEventListener("pointercancel",()=>{zieh=null;});
cvPlot.addEventListener("dblclick",()=>skalaSetzen("auto"));
function senden(){const t=$("befehl").value.trim();if(t){befehl(t);$("befehl").value="";}}
// ---------- Rückmeldung: Antworten des Pico nach einem Befehl, Fehler immer (unten rechts) ----------
let rmBis=0;
function meldung(text,art){
  const box=$("meldungen"),el=document.createElement("div");
  el.className="meldung"+(art?" "+art:"");el.textContent=text;box.appendChild(el);
  while(box.children.length>4)box.firstChild.remove();
  setTimeout(()=>el.remove(),art==="fehler"?9000:art==="warn"?6000:4000);
}
// Die Firmware meldet auf Deutsch: die Muster prüfen die Originaltexte
const RM_FEHLER=/FEHLER|ALARM|Sensorfehler|Ungueltig|Unbekannt/i;
const RM_WARN=/abgebrochen|abgelehnt|verweigert|nicht |erst |kein|zuerst|Hinweis|Warn|faehrt/i;
let logGeladen=false;                                         // erste Antwort = alter Verlauf: keine Meldungen
function rueckmeldung(zeilen){
  if(!logGeladen)return;
  const jetzt=Date.now(),l=[];
  for(const z of zeilen){
    if(!z.startsWith("#")||z.startsWith("#CFG"))continue;
    const t=z.replace(/^#\s*/,"").trim();
    if(!t||/^[-=]{3}/.test(t))continue;
    const art=RM_FEHLER.test(t)?"fehler":RM_WARN.test(t)?"warn":"";
    if(jetzt<rmBis||art==="fehler")l.push([t,art]);
  }
  const zeig=l.length>3?l.slice(0,2):l;
  for(const [t,art] of zeig)meldung(t,art);
  if(l.length>3)meldung(T("… {0} weitere Zeilen im Protokoll",l.length-2),"");
}
async function befehl(c){
  rmBis=Date.now()+3500;
  try{const r=await fetch("/cmd",{method:"POST",headers:{"X-Waegezelle":"1"},body:new URLSearchParams({c})});
    if(!r.ok)meldung(T("Befehl „{0}“ abgelehnt (HTTP {1})",c,r.status),"fehler");}
  catch(e){meldung(T("Befehl „{0}“ nicht gesendet – keine Verbindung",c),"fehler");
    logText(T("# Browser: Befehl '{0}' konnte nicht gesendet werden",c)+"\n");}
}

// ---------- Log ----------
const logEl=$("log");
function logText(t){
  if(!t)return;
  const unten=logEl.scrollTop+logEl.clientHeight>=logEl.scrollHeight-4;
  logEl.textContent+=t;
  if(logEl.textContent.length>60000)logEl.textContent=logEl.textContent.slice(-40000);
  if(unten)logEl.scrollTop=logEl.scrollHeight;
}
function logAufnehmen(neu){
  const s=logRest+neu, k=s.lastIndexOf("\n");
  if(k<0){logRest=s;return;}
  logRest=s.slice(k+1);
  const zeilen=s.slice(0,k+1).split("\n");
  rueckmeldung(zeilen);
  logText(zeilen.filter(z=>!z.startsWith("#CFG")).join("\n"));
}

// ---------- Umrechnung ----------
function umrechnen(c){
  const e=$("einheit").value;
  if(e==="Gramm")return (c-cfg.tara)/cfg.faktor;
  if(e==="µV")return c*cfg.uv;
  return c;
}
function einheitKurz(){return {"Gramm":"g","µV":"µV","Counts":"Counts"}[$("einheit").value];}
const f=(v,d)=>Number(v).toLocaleString(LOC(),{minimumFractionDigits:d,maximumFractionDigits:d,useGrouping:false});
const de=v=>Math.round(v).toLocaleString(LOC());

// ---------- Abfrage ----------
async function abfragen(){
  let mehr=false;
  try{
    const q=new URLSearchParams();
    if(pn!==null)q.set("p",pn);
    if(ln!==null)q.set("l",ln);
    const ac=new AbortController(),zl=setTimeout(()=>ac.abort(),2500);   // hängt der Pico, nicht ewig warten
    try{
      const r=await fetch("/daten?"+q,{cache:"no-store",signal:ac.signal});
      const d=await r.json();
      online=true;offlineSeit=0;verarbeiten(d);mehr=!!d.mehr;
    }finally{clearTimeout(zl);}
  }catch(e){online=false;if(!offlineSeit)offlineSeit=Date.now();statusZeigen();}
  setTimeout(abfragen,mehr?0:250);
}
// Verbindung und STOPP-Leiste
function leistenZeigen(){
  const off=!!offlineSeit&&Date.now()-offlineSeit>1200;
  $("offlineBanner").hidden=!off;document.body.classList.toggle("offline",off);
  const m=letzt&&letzt.mot,faehrt=!off&&!!m&&!!m.lauf;
  $("stoppleiste").hidden=!faehrt;document.body.classList.toggle("faehrt",faehrt);
  if(faehrt)$("stoppText").textContent=TF(m.z)+(m.ok?" · "+f(m.pos/m.spmm,2)+" mm":"");
}
setInterval(leistenZeigen,500);
function verarbeiten(d){
  if(pn!==null&&d.pn<pn){P=[];logText(T("# Browser: Pico wurde neu gestartet")+"\n");}
  cfg=d.cfg;letzt=d;
  for(const p of d.p)P.push(p);
  pn=d.pn;
  logAufnehmen(d.log);ln=d.ln;logGeladen=true;
  if(d.st&&(!st||d.st.id!==st.id)){st=d.st;statZeigen();}
  if(P.length){
    const tmin=P[P.length-1][0]-600000;let i=0;
    while(i<P.length&&P[i][0]<tmin)i++;
    if(i)P.splice(0,i);
  }
  if(document.activeElement!==selRate)selRate.value=String(cfg.rate);
  flAngleichen(cfg.filter);
  if(!wsGesetzt){$("ws").value=String(d.ws);wsGesetzt=true;}
  wertZeigen();statusZeigen();motZeigen();kalZeigen();leistenZeigen();
}

// ---------- Waage kalibrieren (Dialog): Tara -> k <g> -> s ----------
let kalWarten=null,kalTaraOk=false,kalOk=false;
function kalAuftrag(art,c){kalWarten={art,gesehen:false,t0:Date.now(),faktor:cfg?cfg.faktor:NaN};befehl(c);kalZeigen();}
function kalZeigen(){
  if(!$("kalDlg").open||!letzt)return;
  const w=kalWarten;
  if(w){
    if(letzt.auftrag)w.gesehen=true;
    else if(w.gesehen||Date.now()-w.t0>2500){                // Auftrag beendet (oder nie gestartet)
      if(w.art==="tara")kalTaraOk=w.gesehen;
      if(w.art==="kal")kalOk=w.gesehen&&cfg.faktor!==w.faktor;
      kalWarten=null;
    }
  }
  $("k1").classList.toggle("ok",kalTaraOk);
  $("k2").classList.toggle("ok",kalOk);
  $("kalLauf").textContent=kalWarten?(kalWarten.art==="tara"?T("Tara läuft …"):T("Kalibrierung läuft … Gewicht nicht berühren")):" ";
  $("kalErg").innerHTML=kalOk?T("Neuer Faktor <b>{0}</b> Counts/g · Anzeige jetzt <b>{1} g</b>. Details (Empfindlichkeit, Unsicherheit) im Protokoll.",
    f(cfg.faktor,5),f(umrechnenG(letzt.w),1)):
    (cfg&&cfg.kal?T("Aktueller Faktor {0} Counts/g",f(cfg.faktor,5)):T("Noch nicht kalibriert (Schätzwert)"));
  for(const id of ["kalTara","kalStart","kalSpeichern"])$(id).disabled=!!kalWarten||!!letzt.auftrag;
}
const umrechnenG=c=>(c-cfg.tara)/cfg.faktor;
$("kalOeffnen").onclick=()=>{kalTaraOk=false;kalOk=false;kalWarten=null;$("k3").classList.remove("ok");$("kalDlg").showModal();kalZeigen();};
$("kalTara").onclick=()=>kalAuftrag("tara","t");
$("kalStart").onclick=()=>{
  const g=parseFloat(String($("kalG").value).replace(",","."));
  if(!(g>0)){$("kalG").focus();return;}
  if(!kalTaraOk&&!confirm(T("Ohne Tara im Dialog kalibrieren? Der aktuelle Nullpunkt wird verwendet.")))return;
  kalAuftrag("kal","k "+g);
};
$("kalSpeichern").onclick=()=>{befehl("s");$("k3").classList.add("ok");};
$("kalZu").onclick=()=>$("kalDlg").close();
if(location.hash==="#kalibrieren")setTimeout(()=>$("kalOeffnen").click(),0);   // Link von der Pressseite

// ---------- Antrieb ----------
document.addEventListener("keydown",e=>{if(e.key==="Escape")befehl("x");});   // Esc = STOPP
// Während der Antrieb fährt nicht neu laden oder wegnavigieren (der Pico liefert dann nur eine Warteseite)
window.addEventListener("beforeunload",e=>{if(online&&letzt&&letzt.mot&&letzt.mot.lauf){e.preventDefault();e.returnValue="";}});
function motZeigen(){
  const m=letzt&&letzt.mot;if(!m)return;
  const z=TF(m.z);
  let h='<span class="chip"><span class="punkt'+(m.alm?" aus":"")+'"></span>'+z+"</span>";
  if(m.alm)h+='<span class="chip warn"><span class="warn">'+T("ALARM Treiber")+'</span></span>';
  if(!m.ok)h+='<span class="chip warn"><span class="warn">'+T("nicht eingerichtet")+'</span></span>';
  if(m.enam&&!m.ena)h+='<span class="chip warn"><span class="warn">'+T("Motorstrom aus")+'</span></span>';
  h+='<span class="chip">'+T("Last")+' <b>'+f(m.last/1000,2)+"</b>kg</span>";
  $("motStatus").innerHTML=h;
  if(m.ok){
    $("motPos").textContent=f(m.pos/m.spmm,3)+" mm";
    $("motPosSub").textContent=T("{0} Schritte",m.pos)+" · "+(m.ref?T("ab Werkzeug-Endpunkt"):T("relativ, noch nicht kalibriert"))+
      (m.stopp&&m.stopp!=="-"?" · "+T("letzter Stopp:")+" "+TF(m.stopp):"");
  }else{
    $("motPos").textContent="–";
    $("motPosSub").textContent=T("Zuerst Schritte pro mm einstellen: mp spmm <Wert>");
  }
  $("motKal").innerHTML=m.kal?
    T("Kontakt {0} mm unter dem Start",f(m.kt/m.spmm,3))+"<br>"+T("Endpunkt <b>+{0} Schritte</b> bei <b>{1} kg</b>",m.ke,f(m.kk/1000,2))+
    " ("+(m.kgr===2?T("Maximalkraft erreicht"):T("Überlauf erreicht"))+")":T("noch keine");
  $("motParam").textContent=T("Suche {0} mm/s · Kontakt ab {1} g Laständerung · Überlauf {2} Schritte · max. {3} kg · Hub {4} mm",
    m.vs,m.kg,m.ue,f(m.fmax/1000,1),m.hub);
  document.querySelectorAll('#antriebKarte button[data-c^="mot"]').forEach(b=>{b.disabled=!!m.lauf||!m.ok;});
}

// ---------- Anzeigen ----------
function statusZeigen(){
  const s=$("status");
  if(!online||!letzt){s.innerHTML='<span class="chip warn"><span class="punkt aus"></span>'+T("keine Verbindung zum Pico")+'</span>';return;}
  const d=letzt;
  const zustand=d.ok?(d.kont?'<span class="punkt"></span>'+T("misst"):'<span class="punkt aus"></span>'+T("ADC angehalten"))
                     :'<span class="punkt aus"></span>'+T("ADC nicht initialisiert");
  let h='<span class="chip">'+zustand+'</span>'+
        '<span class="chip"><b>'+cfg.rate+'</b>SPS</span>'+
        '<span class="chip">WLAN <b>'+d.rssi+'</b>dBm</span>'+
        '<span class="chip">'+T("verloren")+' <b>'+d.verl+'</b></span>';
  if(d.auftrag)h+='<span class="chip warn"><span class="warn">'+T("Auftrag läuft")+'</span></span>';
  s.innerHTML=h;
}
function wertZeigen(){
  if(!cfg||!letzt)return;
  const e=$("einheit").value,v=umrechnen(letzt.w);
  const dez=e==="Gramm"?1:e==="µV"?3:0;
  $("wert").textContent=f(v,dez);
  $("wertEinh").textContent=einheitKurz();
  let sub=e==="Gramm"?"= "+f(v/1000,3)+" kg":"";
  if(!cfg.kal)sub+=' <span class="warn">('+T("Faktor unkalibriert")+')</span>';
  sub+=" · "+(cfg.filter>0?T("geglättet über {0} s",f(cfg.filter_ist,3)):T("ungeglättet"));
  $("wertSub").innerHTML=sub;
}
function statZeigen(){
  if(!st||!cfg)return;
  const uv=cfg.uv,fa=Math.abs(cfg.faktor)||1,g=c=>(c-cfg.tara)/cfg.faktor;
  let h="<b>"+T("Statistik über {0} Werte ({1} s, ungefiltert)",de(st.n),f(st.n/cfg.rate,2))+"</b>"+
    "<table><tr><th></th><th>Counts</th><th>µV</th><th>g</th></tr>"+
    "<tr><td>"+T("Mittelwert")+"</td><td>"+f(st.mittel,1)+"</td><td>"+f(st.mittel*uv,3)+"</td><td>"+f(g(st.mittel),3)+"</td></tr>"+
    "<tr><td>"+T("Std.-Abw. σ")+"</td><td>"+f(st.sigma,3)+"</td><td>"+f(st.sigma*uv,4)+"</td><td>"+f(st.sigma/fa,4)+"</td></tr>"+
    "<tr><td>"+T("Spitze-Spitze")+"</td><td>"+f(st.pp,0)+"</td><td>"+f(st.pp*uv,3)+"</td><td>"+f(st.pp/fa,3)+"</td></tr>";
  if(st.s10>0)h+="<tr><td>σ @10 SPS</td><td>"+f(st.s10,3)+"</td><td>"+f(st.s10*uv,4)+"</td><td>"+f(st.s10/fa,4)+"</td></tr>";
  if(cfg.filter>0&&st.sg>0)h+="<tr><td>"+T("σ geglättet")+"</td><td>"+f(st.sg,3)+"</td><td>"+f(st.sg*uv,4)+"</td><td><b>"+f(st.sg/fa,4)+"</b></td></tr>";
  h+="</table>";
  const enob=st.sigma>0?Math.log2(16777216/st.sigma):24,nfb=st.sigma>0?Math.log2(16777216/(6.6*st.sigma)):24;
  h+='<div style="margin-top:6px">'+T("<b>Effektive Auflösung:</b> {0} Bit · <b>rauschfrei:</b> {1} Bit",f(enob,2),f(nfb,2))+"</div>";
  if(st.sigma>0){const teile=cfg.nennlast*fa/st.sigma;
    h+="<div>"+T("<b>Bezogen auf Nennlast:</b> {0} Teile = {1} Bit",de(teile),f(Math.log2(teile),2))+"</div>";}
  if(st.s10>0){const t10=cfg.nennlast*fa/st.s10;
    h+="<div>"+T("<b>Nach Mittelung auf 10 SPS:</b> {0} Teile = {1} Bit",de(t10),f(Math.log2(t10),2))+"</div>";}
  h+='<div class="sub" style="margin-top:4px">'+T("Rate gemessen {0} SPS · verloren {1}",f(st.ri,2),st.verl)+
    (st.clip?' · <span class="warn">'+T("ÜBERSTEUERT")+'</span>':"")+(cfg.kal?"":' · <span class="warn">'+T("g unkalibriert")+'</span>')+"</div>";
  $("stat").innerHTML=h;
}

// ---------- Diagramm Zeit / Gewicht ----------
function schritt(span,n){
  const roh=span/n,p=Math.pow(10,Math.floor(Math.log10(roh))),q=roh/p;
  return (q<1.5?1:q<3?2:q<7?5:10)*p;
}
let letztesBild=0;
function zeichnen(ts){
  requestAnimationFrame(zeichnen);
  if(ts-letztesBild<50)return;            // max. 20 Bilder/s
  letztesBild=ts;
  if(!cfg)return;
  const D=Pfest||P;                          // bei Pause die eingefrorenen Daten (Zoomen bleibt möglich)
  const cv=$("plot"),dpr=window.devicePixelRatio||1,W=cv.clientWidth,H=cv.clientHeight;
  if(cv.width!==Math.round(W*dpr)||cv.height!==Math.round(H*dpr)){cv.width=Math.round(W*dpr);cv.height=Math.round(H*dpr);}
  const ctx=cv.getContext("2d");
  ctx.setTransform(dpr,0,0,dpr,0,0);ctx.clearRect(0,0,W,H);
  const css=getComputedStyle(document.documentElement),farbe=n=>css.getPropertyValue(n).trim();
  ctx.font="12px system-ui,sans-serif";ctx.fillStyle=farbe("--leise");
  if(!D.length){geo=null;ctx.fillText(T("warte auf Messwerte …"),20,30);return;}

  const fs=Math.max(1,+$("fenster").value||10),tEnde=D[D.length-1][0],tStart=tEnde-fs*1000;
  let i0=D.length-1;while(i0>0&&D[i0-1][0]>=tStart)i0--;
  const n=D.length-i0,band=$("band").checked,roh=$("roh").checked,glatt=cfg.filter>0;
  const t=new Float64Array(n),ym=new Float64Array(n),ylo=new Float64Array(n),yhi=new Float64Array(n),yg=new Float64Array(n);
  let lo=Infinity,hi=-Infinity;
  const nimm=v=>{if(v<lo)lo=v;if(v>hi)hi=v;};
  for(let k=0;k<n;k++){
    const p=D[i0+k];t[k]=(p[0]-tEnde)/1000;ym[k]=umrechnen(p[1]);
    const a=umrechnen(p[2]),b=umrechnen(p[3]);ylo[k]=Math.min(a,b);yhi[k]=Math.max(a,b);
    yg[k]=p.length>4?umrechnen(p[4]):NaN;          // geglätteter Wert aus der Firmware
    if(band){nimm(ylo[k]);nimm(yhi[k]);}
    if(roh||!glatt)nimm(ym[k]);
    if(glatt&&isFinite(yg[k]))nimm(yg[k]);
  }
  const datLo=lo,datHi=hi;                    // tatsächlicher Wertebereich (für Hinweis "außerhalb")
  const ymod=$("ymodus").value;
  if(ymod==="null"){lo=Math.min(lo,0);hi=Math.max(hi,0);}
  if(!(hi>lo)){const m=isFinite(lo)?lo:0;lo=m-1;hi=m+1;}
  const pad=(hi-lo)*0.06;lo-=pad;hi+=pad;
  if(ymod==="fest"){
    const a=parseFloat($("ymin").value),b=parseFloat($("ymax").value);
    if(isFinite(a)&&isFinite(b)&&b>a){lo=a;hi=b;}
  }

  // Achsen und Gitter
  const ys=schritt(hi-lo,6),dez=Math.max(0,-Math.floor(Math.log10(ys)+1e-9));
  const yt=[];for(let v=Math.ceil(lo/ys)*ys;v<=hi;v+=ys)yt.push(v);
  let lw=0;for(const v of yt)lw=Math.max(lw,ctx.measureText(f(v,dez)).width);
  const L=lw+14,R=12,T0=18,B=26,pw=W-L-R,ph=H-T0-B;
  geo={L,T:T0,pw,ph,lo,hi};
  const X=tt=>L+(tt+fs)/fs*pw,Y=v=>T0+(hi-v)/(hi-lo)*ph;
  ctx.strokeStyle=farbe("--gitter");ctx.lineWidth=1;ctx.textAlign="right";ctx.textBaseline="middle";
  for(const v of yt){const y=Math.round(Y(v))+.5;ctx.beginPath();ctx.moveTo(L,y);ctx.lineTo(L+pw,y);ctx.stroke();ctx.fillText(f(v,dez),L-6,y);}
  const xs=schritt(fs,8),xdez=Math.max(0,-Math.floor(Math.log10(xs)+1e-9));
  ctx.textAlign="center";ctx.textBaseline="top";
  for(let v=-Math.floor(fs/xs)*xs;v<=1e-9;v+=xs){const x=Math.round(X(v))+.5;
    ctx.beginPath();ctx.moveTo(x,T0);ctx.lineTo(x,T0+ph);ctx.stroke();ctx.fillText(f(v,xdez)+" s",x,T0+ph+6);}
  ctx.textAlign="left";ctx.textBaseline="alphabetic";ctx.fillText(einheitKurz(),4,12);

  ctx.save();ctx.beginPath();ctx.rect(L,T0,pw,ph);ctx.clip();
  // Lücken (verlorene Daten, Pause) nicht verbinden
  const intervall=1000*cfg.gl/cfg.rate,luecke=Math.max(5*intervall,200)/1000;
  const laeufe=[];let s0=0;
  for(let k=1;k<=n;k++){if(k===n||t[k]-t[k-1]>luecke){laeufe.push([s0,k]);s0=k;}}
  if(band){ctx.fillStyle=farbe("--band");
    for(const [a,b] of laeufe){ctx.beginPath();ctx.moveTo(X(t[a]),Y(yhi[a]));
      for(let k=a+1;k<b;k++)ctx.lineTo(X(t[k]),Y(yhi[k]));
      for(let k=b-1;k>=a;k--)ctx.lineTo(X(t[k]),Y(ylo[k]));ctx.closePath();ctx.fill();}}
  function linie(y,farb,breite){ctx.strokeStyle=farb;ctx.lineWidth=breite;ctx.beginPath();
    for(const [a,b] of laeufe){let neu=true;for(let k=a;k<b;k++){if(!isFinite(y[k])){neu=true;continue;}
      if(neu){ctx.moveTo(X(t[k]),Y(y[k]));neu=false;}else ctx.lineTo(X(t[k]),Y(y[k]));}}ctx.stroke();}
  if(roh||!glatt)linie(ym,glatt?farbe("--linie"):farbe("--ma"),glatt?1.25:1.6);
  if(glatt){                                   // geglättete Linie mit Neon-Leuchten
    ctx.shadowColor=farbe("--glow");ctx.shadowBlur=10;
    linie(yg,farbe("--ma"),2.2);
    ctx.shadowBlur=0;
  }
  ctx.restore();
  // Hinweis, wenn Werte außerhalb einer festen Skala liegen
  ctx.fillStyle=farbe("--warn");ctx.textAlign="right";
  if(datHi>hi){ctx.textBaseline="top";ctx.fillText(T("▲ Werte darüber"),L+pw-6,T0+4);}
  if(datLo<lo){ctx.textBaseline="bottom";ctx.fillText(T("▼ Werte darunter"),L+pw-6,T0+ph-4);}
}

// ---------- CSV der Graphdaten (maschinenlesbar: Komma, Dezimalpunkt) ----------
$("csv").onclick=()=>{
  if(!P.length||!cfg)return;
  let s=T("# Waegezelle Graphdaten (Mittel/Min/Max je Punkt), rate={0} SPS, Einheit={1}",cfg.rate,einheitKurz())+"\n";
  s+="# tara="+cfg.tara+" faktor="+cfg.faktor+" uv_count="+cfg.uv+" glaettung_s="+cfg.filter+"\n"+T("t_ms,mittel,min,max,geglaettet")+"\n";
  for(const p of P)s+=p[0]+","+umrechnen(p[1])+","+umrechnen(p[2])+","+umrechnen(p[3])+","+(p.length>4?umrechnen(p[4]):"")+"\n";
  const a=document.createElement("a");
  a.href=URL.createObjectURL(new Blob([s],{type:"text/csv"}));
  a.download="waegezelle_"+new Date().toISOString().replace(/[:.]/g,"-")+".csv";
  document.body.appendChild(a);a.click();a.remove();
  setTimeout(()=>URL.revokeObjectURL(a.href),2000);
};

// ---------- Sprache: statische Texte übersetzen, beim Umschalten alles neu zeichnen ----------
const flTexte=()=>[...selFl.options].forEach(o=>{if(o.value!=="0")o.textContent=Number(o.value).toLocaleString(LOC())+" s";});
spracheStart(()=>{
  flTexte();statZeigen();
  if(letzt){wertZeigen();statusZeigen();motZeigen();kalZeigen();leistenZeigen();}
  else statusZeigen();
});
flTexte();

abfragen();
requestAnimationFrame(zeichnen);
</script>
</body></html>
)WEBUI";
