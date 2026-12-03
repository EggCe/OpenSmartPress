/*
 * webui.h - Seite „Waage & Antrieb“ der Weboberfläche (/geraet, ohne externe Dateien)
 *
 * Live-Waage mit Verlauf, Messeinstellungen (Rate, Glättung, Statistik), Rauschtests, Antrieb (Tippbetrieb,
 * Hub kalibrieren, Steifigkeitsprüfung), Protokoll und der Einrichtungs-Assistent (#assistent):
 * Tara -> Prüfgewicht (k <g>) -> Hub kalibrieren (mot kal) -> Rauschcheck (n) -> Speichern (s).
 * Kopfleiste und Farbschema wie die Hauptseite (presse.h); erreichbar über Einstellungen.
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
<title>Wägezelle – Waage &amp; Antrieb</title>
<link rel="stylesheet" href="/stil.css">
<script>try{const t=localStorage.getItem("wz_thema");if(t==="hell"||t==="dunkel")document.documentElement.dataset.thema=t;}catch(e){}</script>
<script src="/sprache.js"></script>
<style>
.seitenkopf{display:flex;flex-wrap:wrap;gap:12px 20px;align-items:flex-end;justify-content:space-between}
.seitenkopf h1{font-size:28px;font-weight:700;letter-spacing:-.01em}
.oben{display:grid;grid-template-columns:minmax(260px,380px) minmax(0,1fr);gap:0 20px}
.unten{display:grid;grid-template-columns:minmax(300px,480px) minmax(0,1fr);gap:0 20px}
@media (max-width:900px){.oben,.unten{grid-template-columns:1fr}}
#plot{width:100%;height:420px;display:block;cursor:ns-resize}
@media (max-width:700px){#plot{height:300px}.wert{font-size:42px}}
.yfest{display:flex;flex-wrap:wrap;gap:8px;align-items:center}
.yfest button{min-height:34px;padding:0 12px}
.leiste label{font-size:13px}
/* Assistent */
#kalDlg{width:720px}
.aswaage{display:flex;flex-wrap:wrap;gap:12px 24px;align-items:flex-end;justify-content:space-between;padding:14px 16px;margin:14px 0 4px;
border-radius:14px;background:var(--bg2);border:1px solid var(--rand)}
.aswaage .wert{font-size:40px}
.aswaage .einh{font-size:18px}
#kalDlg .schritt:not(.jetzt):not(.ok) .knoepfe{opacity:.75}
#kalDlg .schritt.jetzt b{color:var(--text)}
#kalDlg input[type=number]{width:120px}
</style></head><body>
<div class="banner offline" id="offlineBanner" role="alert" hidden>Keine Verbindung zum Pico – Befehle sind gesperrt, die Seite verbindet sich von selbst neu.</div>
<header class="kopf"><div class="innen">
  <a class="marke" href="/#setzen"><svg width="30" height="30" viewBox="0 0 28 28" aria-hidden="true"><rect x="1" y="1" width="26" height="26" rx="7" fill="#283A44"/><path d="M11 22V12l3-5 3 5v10z" stroke="#9CC3A4" stroke-width="1.8" stroke-linejoin="round" fill="none"/><path d="M11 16h6" stroke="#E0894A" stroke-width="1.8"/></svg>
    <span>Wägezelle<small>OpenSmartPress</small></span></a>
  <nav class="haupt" aria-label="Hauptnavigation">
    <a href="/#setzen">Setzen</a>
    <a href="/#auswertung">Auswertung</a>
    <a href="/#einstellungen" class="aktiv">Einstellungen</a>
  </nav>
  <div class="rechts">
    <div class="status" id="status">verbinde …</div>
    <button class="symbol" id="themaKnopf" title="Hell / dunkel" aria-label="Hell / dunkel umschalten"><svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="4" stroke="currentColor" stroke-width="1.8" fill="none"/><path d="M12 2v2M12 20v2M2 12h2M20 12h2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/></svg></button>
    <div class="sprachwahl" title="Sprache / Language"><button data-l="de">DE</button><button data-l="en">EN</button></div>
    <a class="chip" href="https://github.com/EggCe/OpenSmartPress/blob/main/help.de.md" data-href-en="https://github.com/EggCe/OpenSmartPress/blob/main/help.md" target="_blank" rel="noopener">Hilfe</a>
  </div>
</div></header>
<main>
<div class="seitenkopf">
  <div><div class="sub"><a href="/#einstellungen">Einstellungen</a> ›</div><h1>Waage &amp; Antrieb</h1></div>
  <div class="knoepfe" style="margin:0"><a class="knopf" href="/wlan" title="WLAN-Netz und Gerätename einstellen">WLAN</a>
    <button class="primaer sendet" id="kalOeffnen" title="Tara, Prüfgewicht, Hub-Kalibrierung, Rauschcheck und Speichern der Reihe nach">Assistent starten</button></div>
</div>

<div class="oben">
  <div class="karte">
    <div class="etikett">Waage live</div>
    <div><span class="wert" id="wert">–</span><span class="einh" id="wertEinh">g</span></div>
    <div class="sub" id="wertSub">&nbsp;</div>
    <div class="knoepfe">
      <button data-c="t" title="Mittelt etwa 2 s und setzt den Wert als Nullpunkt – nur bei entlasteter, ruhiger Zelle">Tara</button>
      <button data-c="s" title="Tara, Faktor, Glättung, Datenrate und Ausgabemodus dauerhaft speichern (Befehl s)">Speichern</button>
      <button data-c="x" title="Bricht Tara, Kalibrierung oder Rauschtest ab (wie STOPP)">Auftrag abbrechen</button>
    </div>
  </div>
  <div class="karte">
    <div class="titel">Messung</div>
    <div class="leiste">
      <label>Datenrate <select id="rate"></select></label>
      <label>Anzeige <select id="einheit"><option value="Gramm">Gramm</option><option value="µV">µV</option><option value="Counts">Counts</option></select></label>
      <label>Fenster [s] <input type="number" id="fenster" value="10" min="1" max="600" step="1"></label>
      <label>Glättung <select id="fl"><option value="0">aus</option><option value="0.02">0,02 s</option>
        <option value="0.05">0,05 s</option><option value="0.1">0,1 s</option><option value="0.2">0,2 s</option>
        <option value="0.5">0,5 s</option><option value="1">1 s</option><option value="2">2 s</option>
        <option value="5">5 s</option><option value="10">10 s</option><option value="30">30 s</option>
        <option value="60">60 s</option></select></label>
      <label>Statistik [s] <select id="ws"><option>0.5</option><option>1</option><option>2</option><option>5</option><option>10</option><option>30</option><option>60</option></select></label>
    </div>
    <div class="leiste" style="margin-top:12px">
      <label><input type="checkbox" id="roh" checked> Rohsignal</label>
      <label><input type="checkbox" id="band" checked> Min/Max-Band</label>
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
      <button data-c="n" title="Misst etwa 5 s ungeglättet und schreibt eine Rauschanalyse ins Protokoll – Zelle nicht berühren">Rauschtest</button>
      <button data-c="nv" title="Misst nacheinander bei mehreren Datenraten (etwa 25 s) und vergleicht das Rauschen">Rauschvergleich</button>
      <button data-c="i" title="Gerätestatus ins Protokoll schreiben">Info</button>
      <button id="csv" title="Diagrammdaten herunterladen (Zeit, Mittel, Min, Max, geglättet)">CSV speichern</button>
    </div>
  </div>
</div>

<div class="karte">
  <div class="plotkopf"><div class="titel">Verlauf · Zeit / Gewicht</div>
    <div class="sub">Mausrad: zoomen · Ziehen: verschieben · Doppelklick: Auto</div></div>
  <canvas id="plot"></canvas>
</div>

<div class="karte" id="antriebKarte">
  <div class="plotkopf"><div class="titel">Antrieb · HB808C</div><div class="status" id="motStatus"></div></div>
  <div class="motraster">
    <div><div class="etikett">Position</div><div class="motwert" id="motPos">–</div><div class="sub" id="motPosSub">&nbsp;</div></div>
    <div><div class="etikett">Letzte Hub-Kalibrierung</div><div class="motkal" id="motKal">–</div></div>
  </div>
  <div class="knoepfe">
    <button data-c="mot kal" title="Fährt langsam auf die Matrize, merkt sich den Endpunkt (Weg 0) und fährt zurück – ohne Patrone">Hub kalibrieren</button>
    <button data-c="mot auf 5">▲ 5 mm</button>
    <button data-c="mot auf 1">▲ 1 mm</button>
    <button data-c="mot ab 1">▼ 1 mm</button>
    <button data-c="mot ab 0.1">▼ 0,1 mm</button>
    <button id="sfOeffnen" title="Belastet die Zelle schrittweise bis zur Zielkraft und zurück: Steifigkeit, Linearität, Hysterese – ohne Patrone">Steifigkeit prüfen …</button>
    <button class="stopp" data-c="x" title="Taste Esc">STOPP</button>
  </div>
  <div class="sub" id="motParam">&nbsp;</div>
</div>

<div class="unten">
  <div class="karte"><div class="titel">Live-Statistik</div><div id="stat">warte auf Daten …</div></div>
  <div class="karte">
    <div class="titel">Protokoll</div>
    <pre id="log"></pre>
    <div style="display:flex;gap:8px;margin-top:10px">
      <input type="text" id="befehl" style="flex:1;min-width:0" placeholder="Befehl, z. B. r 2000 · nv 3 500 1000 2000 · k 5000">
      <button id="senden">Senden</button>
    </div>
  </div>
</div>

<dialog id="kalDlg">
  <div class="titel">Waage &amp; Hub einrichten</div>
  <div class="sub">Der Reihe nach durchgehen; jeder Schritt lässt sich überspringen. Nach jedem Einschalten reichen meist Tara und Hub.
    Für das Prüfgewicht vorher 15–30 min warmlaufen lassen, Datenrate 2000 SPS.</div>
  <div class="aswaage">
    <div><div class="etikett">Waage live</div><span class="wert" id="asWert">–</span><span class="einh">g</span></div>
    <div class="sub" id="kalLauf">&nbsp;</div>
  </div>
  <div class="schritt" id="k1"><div class="nr">1</div><div>
    <b>Matrize einsetzen und tarieren</b>
    <div class="sub">Keine Patrone, nichts berühren. Mittelt etwa 2 s.</div>
    <div class="knoepfe"><button class="sendet" id="kalTara">Tara setzen</button></div></div></div>
  <div class="schritt" id="k2"><div class="nr">2</div><div>
    <b>Prüfgewicht auflegen (optional)</b>
    <div class="sub">Mittig, möglichst 5 kg oder mehr (10 % der Nennlast). Etwa 10 s warten, bis die Anzeige ruhig ist.</div>
    <div class="sub" id="kalErg">–</div>
    <div class="knoepfe"><label>Gewicht [g] <input type="number" id="kalG" min="1" max="50000" step="any" value="5000"></label>
      <button class="sendet" id="kalStart">Kalibrieren</button></div></div></div>
  <div class="schritt" id="k3"><div class="nr">3</div><div>
    <b>Hub kalibrieren</b>
    <div class="sub">Prüfgewicht abnehmen, Matrize eingesetzt, keine Patrone. Der Antrieb fährt langsam auf die Matrize und zurück.</div>
    <div class="sub" id="asHub">–</div>
    <div class="knoepfe"><button class="sendet" id="asHubStart">Hub kalibrieren</button><button class="stopp" data-c="x">STOPP</button></div></div></div>
  <div class="schritt" id="k4"><div class="nr">4</div><div>
    <b>Rauschcheck (optional)</b>
    <div class="sub">Misst etwa 5 s ungeglättet – Zelle nicht berühren. Ergebnis im Protokoll und in der Live-Statistik.</div>
    <div class="sub" id="asRausch">–</div>
    <div class="knoepfe"><button class="sendet" id="asRauschStart">Rauschcheck</button></div></div></div>
  <div class="schritt" id="k5"><div class="nr">5</div><div>
    <b>Im Flash speichern</b>
    <div class="sub">Tara, Faktor und Einstellungen überstehen danach einen Neustart. Der Hub muss nach jedem Einschalten neu kalibriert werden.</div>
    <div class="knoepfe"><button class="primaer sendet" id="kalSpeichern">Speichern</button></div></div></div>
  <div class="knoepfe"><a class="knopf" href="/#setzen">Zum Setzen</a><button id="kalZu">Schließen</button></div>
</dialog>
<dialog id="sfDlg" style="width:780px;max-width:calc(100vw - 32px)">
  <div class="titel">Steifigkeit prüfen</div>
  <div class="sub">Matrize über der Zelle, <b>keine Patrone</b>. Der Antrieb fährt in Schritten bis zur Zielkraft
    und zurück, an jedem Punkt steht er und die Kraft wird gemittelt. Während der Prüfung stoppt die Firmware jede
    Abwärtsfahrt bei Zielkraft + 10 % (fmax), danach gilt wieder der alte Wert.</div>
  <div class="leiste" style="margin-top:12px">
    <label>Zielkraft [kg] <input type="number" id="sfZiel" min="0.5" max="50" step="any" value="20"></label>
    <label>Punkte <input type="number" id="sfPunkte" min="5" max="100" step="1" value="20"></label>
    <label title="Startpunkt über dem Endpunkt (Weg 0)">Abstand [mm] <input type="number" id="sfAbstand" min="0.02" max="2" step="any" value="0.1"></label>
    <label title="Wartezeit nach jedem Schritt, danach wird 0,5 s gemittelt">Beruhigen [s] <input type="number" id="sfRuhe" min="0" max="10" step="any" value="0.5"></label>
  </div>
  <canvas id="sfPlot" style="width:100%;height:260px;display:block;margin-top:12px"></canvas>
  <div class="sub" id="sfLauf">&nbsp;</div>
  <div id="sfErg"></div>
  <div class="knoepfe">
    <button class="primaer" id="sfStart">Prüfung starten</button>
    <button class="stopp" id="sfStopp" title="Taste Esc">STOPP</button>
    <button id="sfCsv" disabled>CSV speichern</button>
    <button id="sfUebernehmen" disabled title="Belastungskurve in diesem Browser speichern: die Setzseite zieht damit die Nachgiebigkeit der Maschine vom Weg ab">Für die Setzseite übernehmen</button>
    <button id="sfZu">Schließen</button>
  </div>
</dialog>
</main>
<div class="stoppleiste" id="stoppleiste" hidden><span id="stoppText">Antrieb fährt</span>
  <button class="stopp" data-c="x" title="Taste Esc">STOPP</button></div>
<div class="meldungen" id="meldungen" role="status" aria-live="polite"></div>
<script>
"use strict";

const RATEN=[2.5,5,10,15,25,30,50,60,100,500,1000,2000,3750,7500,15000,30000];
const $=id=>document.getElementById(id);
let cfg=null,pn=null,ln=null,P=[],st=null,letzt=null,online=false,wsGesetzt=false,logRest="",offlineSeit=Date.now();

// ---------- Farbschema: "" = wie das System, "hell", "dunkel" (gilt für alle Seiten; Auswahl unter Einstellungen) ----------
// Die Diagramme lesen die Farben bei jedem Bild neu, ein Wechsel wirkt sofort.
$("themaKnopf").onclick=()=>{
  const t=document.documentElement.dataset.thema||"",sysDunkel=!window.matchMedia||window.matchMedia("(prefers-color-scheme: dark)").matches;
  const neu=(t||(sysDunkel?"dunkel":"hell"))==="dunkel"?"hell":"dunkel";
  document.documentElement.dataset.thema=neu;
  try{localStorage.setItem("wz_thema",neu);}catch(e){}
};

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
    if(!r.ok)meldung(T("Befehl „{0}“ abgelehnt (HTTP {1})",c,r.status),"fehler");
    return r.ok;}
  catch(e){meldung(T("Befehl „{0}“ nicht gesendet – keine Verbindung",c),"fehler");
    logText(T("# Browser: Befehl '{0}' konnte nicht gesendet werden",c)+"\n");return false;}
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
const rateTxt=r=>f(r,r<100&&r%1?1:0);   // Datenrate: 2,6 / 10 / 2083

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
let datenNr=0;                                                // zählt die /daten-Antworten (Steifigkeitsprüfung)
function verarbeiten(d){
  if(pn!==null&&d.pn<pn){P=[];logText(T("# Browser: Pico wurde neu gestartet")+"\n");}
  cfg=d.cfg;letzt=d;datenNr++;
  for(const p of d.p)P.push(p);
  pn=d.pn;
  logAufnehmen(d.log);ln=d.ln;logGeladen=true;
  if(d.st&&(!st||d.st.id!==st.id)){st=d.st;statZeigen();}
  if(P.length){
    const tmin=P[P.length-1][0]-600000;let i=0;
    while(i<P.length&&P[i][0]<tmin)i++;
    if(i)P.splice(0,i);
  }
  // Auswahl nach Stufe (Name bei 7,68 MHz), Beschriftung mit der tatsächlichen Rate des Quarzes
  const rk=cfg.stufe?cfg.rate/cfg.stufe:1;
  if(selRate.dataset.k!==String(rk)){selRate.dataset.k=String(rk);for(const o of selRate.options)o.textContent=rateTxt(Number(o.value)*rk)+" SPS";}
  if(document.activeElement!==selRate)selRate.value=String(cfg.stufe||cfg.rate);
  flAngleichen(cfg.filter);
  if(!wsGesetzt){$("ws").value=String(d.ws);wsGesetzt=true;}
  wertZeigen();statusZeigen();motZeigen();kalZeigen();sfZeigen();leistenZeigen();
}

// ---------- Einrichtungs-Assistent (Dialog): Tara -> k <g> -> mot kal -> n -> s ----------
// Tara, Kalibrieren und Rauschcheck sind Aufträge der Firmware (/daten: auftrag), die Hub-Kalibrierung eine Fahrt
// (mot.lauf). Ein Schritt gilt als erledigt, wenn sein Auftrag lief und endete (Kalibrieren: Faktor geändert,
// Hub: Position danach referenziert). Der aktuelle Schritt ist der erste nicht erledigte.
let kalWarten=null;
const asOk={tara:false,kal:false,hub:false,rausch:false,speichern:false};
function kalAuftrag(art,c){
  kalWarten={art,gesehen:false,t0:Date.now(),faktor:cfg?cfg.faktor:NaN,stId:st?st.id:null};
  befehl(c);kalZeigen();
}
function kalZeigen(){
  if(!$("kalDlg").open||!letzt||!cfg)return;
  const w=kalWarten,m=letzt.mot||{};
  if(w){
    const laeuft=w.art==="hub"?!!m.lauf:!!letzt.auftrag;
    if(laeuft)w.gesehen=true;
    else if(w.gesehen||Date.now()-w.t0>(w.art==="hub"?4000:2500)){    // beendet (oder nie gestartet)
      if(w.art==="tara")asOk.tara=w.gesehen;
      if(w.art==="kal")asOk.kal=w.gesehen&&cfg.faktor!==w.faktor;
      if(w.art==="hub")asOk.hub=w.gesehen&&!!m.ref;
      if(w.art==="rausch")asOk.rausch=w.gesehen;
      kalWarten=null;
    }
  }
  if(!asOk.hub&&m.ref&&m.kal&&!(kalWarten&&kalWarten.art==="hub"))asOk.hub=true;   // seit dem Einschalten schon kalibriert
  const reihe=["tara","kal","hub","rausch","speichern"],jetzt=reihe.find(k=>!asOk[k]);
  reihe.forEach((k,i)=>{const el=$("k"+(i+1));el.classList.toggle("ok",asOk[k]);el.classList.toggle("jetzt",k===jetzt);});
  $("asWert").textContent=f(umrechnenG(letzt.w),1);
  const art=kalWarten&&kalWarten.art;
  $("kalLauf").textContent=art==="tara"?T("Tara läuft …"):art==="kal"?T("Kalibrierung läuft … Gewicht nicht berühren"):
    art==="hub"?T("Hub-Kalibrierung läuft …")+(m.ok?" "+f(m.pos/m.spmm,2)+" mm":""):art==="rausch"?T("Rauschcheck läuft … Zelle nicht berühren"):
    (cfg.filter>0?T("geglättet über {0} s",f(cfg.filter_ist,3)):T("ungeglättet"));
  $("kalErg").innerHTML=asOk.kal?T("Neuer Faktor <b>{0}</b> Counts/g · Anzeige jetzt <b>{1} g</b>. Details (Empfindlichkeit, Unsicherheit) im Protokoll.",
    f(cfg.faktor,5),f(umrechnenG(letzt.w),1)):
    (cfg.kal?T("Aktueller Faktor {0} Counts/g",f(cfg.faktor,5)):T("Noch nicht kalibriert (Schätzwert)"));
  $("asHub").innerHTML=!m.ok?'<span class="warn">'+T("Antrieb nicht eingerichtet (mp spmm).")+'</span>':
    m.kal&&m.ref?T("Kontakt {0} mm unter dem Start",f(m.kt/m.spmm,3))+" · "+T("Endpunkt <b>+{0} Schritte</b> bei <b>{1} kg</b>",m.ke,f(m.kk/1000,2)):
    T("seit dem Einschalten noch nicht kalibriert");
  $("asRausch").innerHTML=asOk.rausch&&st&&st.sigma>0?T("σ = <b>{0} g</b> je Messwert",f(st.sigma/(Math.abs(cfg.faktor)||1),3))+
    (cfg.filter>0&&st.sg>0?" · "+T("σ geglättet <b>{0} g</b>",f(st.sg/(Math.abs(cfg.faktor)||1),4)):""):"–";
  const sperre=!!kalWarten||!!letzt.auftrag||!!m.lauf;
  for(const id of ["kalTara","kalStart","asRauschStart","kalSpeichern"])$(id).disabled=sperre;
  $("asHubStart").disabled=sperre||!m.ok;
}
const umrechnenG=c=>(c-cfg.tara)/cfg.faktor;
function assistentOeffnen(){
  for(const k of Object.keys(asOk))asOk[k]=false;
  kalWarten=null;$("kalDlg").showModal();kalZeigen();
}
$("kalOeffnen").onclick=assistentOeffnen;
$("kalTara").onclick=()=>kalAuftrag("tara","t");
$("kalStart").onclick=()=>{
  const g=parseFloat(String($("kalG").value).replace(",","."));
  if(!(g>0)){$("kalG").focus();return;}
  if(!asOk.tara&&!confirm(T("Ohne Tara im Assistenten kalibrieren? Der aktuelle Nullpunkt wird verwendet.")))return;
  kalAuftrag("kal","k "+g);
};
$("asHubStart").onclick=()=>kalAuftrag("hub","mot kal");
$("asRauschStart").onclick=()=>kalAuftrag("rausch","n");
$("kalSpeichern").onclick=()=>{befehl("s");asOk.speichern=true;kalZeigen();};
$("kalZu").onclick=()=>$("kalDlg").close();
// #assistent (Verweis aus Einstellungen/Setzen) und das frühere #kalibrieren öffnen den Assistenten
if(location.hash==="#assistent"||location.hash==="#kalibrieren")setTimeout(assistentOeffnen,0);

// ---------- Antrieb ----------
document.addEventListener("keydown",e=>{if(e.key==="Escape")befehl("x");});   // Esc = STOPP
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
    $("motPosSub").textContent=T("{0} Schritte",m.pos)+" · "+(m.ref?T("ab Matrizen-Endpunkt"):T("relativ, noch nicht kalibriert"))+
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

// ---------- Steifigkeit prüfen (Dialog): schrittweise belasten bis zur Zielkraft und zurück ----------
// Läuft ganz im Browser mit 'mot s <n>' und 'mp fmax'; Position in Schritten aus /daten (mot.pos),
// Kraft = Mittel der Graphpunkte (Pico-Zeitstempel) nach der Beruhigungszeit.
const sf={lauf:false,abbruch:false,belastet:false,fmaxAlt:null,punkte:[],erg:null,text:"",ziel:20000};
const SF_ZIEL="Ziel erreicht",SF_KRAFT="Maximalkraft erreicht";      // Stoppgründe der Firmware (deutsch)
const sfSchlaf=ms=>new Promise(r=>setTimeout(r,ms));
function sfFehler(text){const e=new Error(text);e.sf=true;return e;}
// nächste /daten-Antwort; mitAbbruch: STOPP und Verbindungsverlust beenden das Warten
async function sfDaten(mitAbbruch=true){
  const n=datenNr,t0=Date.now();
  while(datenNr===n){
    if(mitAbbruch&&sf.abbruch)throw sfFehler(T("Abgebrochen."));
    if(Date.now()-t0>5000)throw sfFehler(T("Keine Verbindung zum Pico."));
    await sfSchlaf(40);
  }
  if(mitAbbruch&&sf.abbruch)throw sfFehler(T("Abgebrochen."));
  return letzt;
}
async function sfBis(bed,ms,text,mitAbbruch=true){
  const t0=Date.now();
  for(;;){const d=await sfDaten(mitAbbruch);if(bed(d))return d;if(Date.now()-t0>ms)throw sfFehler(text);}
}
async function sfBefehl(c){if(!await befehl(c))throw sfFehler(T("Befehl „{0}“ nicht gesendet",c));}
// relative Fahrt (+ = ab); liefert den Stoppgrund
async function sfFahren(n,mitAbbruch=true){
  if(!n)return SF_ZIEL;
  const p0=letzt.mot.pos,t0=Date.now();
  await sfBefehl("mot s "+n);
  const d=await sfBis(d=>{
    if(!d.mot.lauf&&d.mot.pos===p0&&Date.now()-t0>3000)throw sfFehler(T("Fahrt nicht gestartet – Meldung im Protokoll prüfen."));
    return !d.mot.lauf&&d.mot.pos!==p0;
  },60000,T("Fahrt dauert zu lange."),mitAbbruch);
  return d.mot.stopp;
}
// Kraft in g (Mittel, Streuung) über 0,5 s nach der Beruhigungszeit
async function sfKraft(){
  const ruhe=Math.max(0,+$("sfRuhe").value||0)*1000,d=await sfDaten();
  const tA=d.t+ruhe,tB=tA+500;
  await sfBis(()=>P.length&&P[P.length-1][0]>=tB,ruhe+5000,T("Keine Messwerte."));
  const w=P.filter(p=>p[0]>=tA&&p[0]<=tB).map(p=>umrechnenG(p[1]));
  if(w.length<3)throw sfFehler(T("Keine Messwerte."));
  const mw=w.reduce((a,b)=>a+b,0)/w.length;
  return {mw,s:Math.sqrt(w.reduce((a,b)=>a+(b-mw)*(b-mw),0)/(w.length-1))};
}
function sfText(t){sf.text=t;sfZeigen();}
async function sfPunkt(phase,f0){
  const k=await sfKraft(),m=letzt.mot,p={ph:phase,x:m.pos/m.spmm,kr:k.mw-f0,s:k.s};
  sf.punkte.push(p);sfZeichnen();
  return p.kr;
}
async function sfStarten(){
  const m=letzt&&letzt.mot,zahlAus=id=>parseFloat(String($(id).value).replace(",","."));
  const ziel=zahlAus("sfZiel")*1000,anzahl=Math.round(zahlAus("sfPunkte")),abstand=zahlAus("sfAbstand");
  if(!(ziel>=500&&ziel<=cfg.nennlast)){$("sfZiel").focus();return;}
  if(!(anzahl>=5&&anzahl<=100)){$("sfPunkte").focus();return;}
  if(!(abstand>=0.02&&abstand<=2)){$("sfAbstand").focus();return;}
  if(!m.ref&&!confirm(T("Der Hub ist noch nicht kalibriert. Jetzt kalibrieren? Matrize über der Zelle, keine Patrone.")))return;
  Object.assign(sf,{lauf:true,abbruch:false,belastet:false,fmaxAlt:null,punkte:[],erg:null,ziel});
  sfErgZeigen();sfZeichnen();
  try{
    if(!letzt.mot.ref){
      sfText(T("Hub wird kalibriert …"));
      await sfBefehl("mot kal");
      await sfBis(d=>d.mot.lauf,3000,T("Hub-Kalibrierung nicht gestartet – Meldung im Protokoll prüfen."));
      await sfBis(d=>!d.mot.lauf,180000,T("Hub-Kalibrierung dauert zu lange."));
      if(!letzt.mot.ref)throw sfFehler(T("Hub-Kalibrierung fehlgeschlagen – Protokoll prüfen."));
    }
    const spmm=letzt.mot.spmm,startPos=letzt.mot.pos,grenze=Math.min(Math.round(ziel*1.1),cfg.nennlast);
    sf.fmaxAlt=letzt.mot.fmax;
    await sfBefehl("mp fmax "+grenze);
    await sfBis(d=>Math.abs(d.mot.fmax-grenze)<1,3000,T("fmax wurde nicht übernommen."));
    const nullPos=-Math.round(abstand*spmm);
    sfText(T("Fahre auf {0} mm über den Matrizen-Endpunkt …",f(abstand,2)));
    let g=await sfFahren(nullPos-letzt.mot.pos);
    if(g!==SF_ZIEL)throw sfFehler(T("Anfahrt gestoppt: {0}",TF(g)));
    sfText(T("Nullkraft messen …"));
    const k0=await sfKraft(),f0=k0.mw;
    sf.punkte.push({ph:"null",x:letzt.mot.pos/spmm,kr:0,s:k0.s});
    sf.belastet=true;
    // Belasten: feine Schritte bis zum Kontakt, danach Schrittweite aus der gemessenen Steigung
    const minS=Math.max(1,Math.round(0.005*spmm)),maxS=Math.max(minS,Math.round(0.1*spmm)),maxTief=Math.round(3*spmm);
    const kontakt=letzt.mot.kg,liste=[];
    let schr=minS,kr=0,krAlt=0,posAlt=letzt.mot.pos;
    for(;;){
      const pos=letzt.mot.pos;
      if(pos+schr>maxTief)throw sfFehler(T("Zielkraft 3 mm unter dem Matrizen-Endpunkt nicht erreicht (zuletzt {0} kg).",f(kr/1000,2)));
      g=await sfFahren(schr);
      liste.push(letzt.mot.pos-pos);
      kr=await sfPunkt("belasten",f0);
      sfText(T("Belasten: {0} kg von {1} kg",f(kr/1000,2),f(ziel/1000,2)));
      if(g===SF_KRAFT||kr>=ziel)break;
      if(g!==SF_ZIEL)throw sfFehler(T("Fahrt gestoppt: {0}",TF(g)));
      const p=letzt.mot.pos;
      if(kr>kontakt&&krAlt>kontakt&&p>posAlt){
        const k=(kr-krAlt)/(p-posAlt);                             // g pro Schritt
        if(k>0){const rest=ziel-kr;
          schr=Math.max(minS,Math.min(maxS,Math.round(Math.min(ziel/anzahl,rest*1.02)/k),Math.ceil(rest/k)+1));}
      }
      krAlt=kr;posAlt=p;
    }
    // Entlasten mit denselben Schritten; ist die Zelle frei, den Rest in einem Zug
    for(let i=liste.length-1;i>=0;i--){
      g=await sfFahren(-liste[i]);
      if(g!==SF_ZIEL)throw sfFehler(T("Rückfahrt gestoppt: {0}",TF(g)));
      const kr2=await sfPunkt("entlasten",f0);
      sfText(T("Entlasten: {0} kg",f(kr2/1000,2)));
      if(kr2<kontakt)break;
    }
    if(letzt.mot.pos!==nullPos){await sfFahren(nullPos-letzt.mot.pos);await sfPunkt("entlasten",f0);}
    sf.belastet=false;
    sfText(T("Zurück zur Ausgangsposition …"));
    await sfFahren(startPos-letzt.mot.pos);
    sf.erg=sfAuswerten();
    sfText(T("Prüfung beendet."));
  }catch(e){
    sfText(T("Abbruch: {0}",e.sf?e.message:String(e)));
    await sfAufraeumen();
  }finally{
    await sfFmaxZurueck();
    sf.lauf=false;sfErgZeigen();sfZeichnen();sfZeigen();
  }
}
// nach Abbruch: anhalten und entlasten (ohne Abbruchprüfung, sonst endet das Warten sofort)
async function sfAufraeumen(){
  try{
    await befehl("x");
    await sfBis(d=>!d.mot.lauf,3000,"",false);
    if(sf.belastet){
      const mm=Math.min(+$("sfAbstand").value+0.5,letzt.mot.hub);
      await sfFahren(-Math.round(mm*letzt.mot.spmm),false);
      sf.belastet=false;
    }
  }catch(e){meldung(T("Entlasten nicht bestätigt – Antrieb prüfen und mit „Auf 1 mm“ entlasten!"),"fehler");}
}
async function sfFmaxZurueck(){
  if(sf.fmaxAlt===null)return;
  try{
    await sfBis(d=>!d.mot.lauf,5000,"",false);
    if(!await befehl("mp fmax "+Math.round(sf.fmaxAlt)))throw 0;
    await sfBis(d=>Math.abs(d.mot.fmax-sf.fmaxAlt)<1,3000,"",false);
    sf.fmaxAlt=null;
  }catch(e){meldung(T("fmax konnte nicht zurückgesetzt werden: mp fmax {0}",Math.round(sf.fmaxAlt)),"fehler");}
}
// Auswertung: Gerade ab 20 % der Spitzenkraft, Linearität, Hysterese, Nullpunktrückkehr
function sfAuswerten(){
  const be=sf.punkte.filter(p=>p.ph==="belasten"),en=sf.punkte.filter(p=>p.ph==="entlasten");
  if(be.length<3)return null;
  const spitze=Math.max(...be.map(p=>p.kr)),xSp=be.find(p=>p.kr===spitze).x;
  let sel=be.filter(p=>p.kr>=0.2*spitze);if(sel.length<3)sel=be.slice(-3);
  const n=sel.length,mx=sel.reduce((a,p)=>a+p.x,0)/n,my=sel.reduce((a,p)=>a+p.kr,0)/n;
  let sxy=0,sxx=0,syy=0;for(const p of sel){sxy+=(p.x-mx)*(p.kr-my);sxx+=(p.x-mx)**2;syy+=(p.kr-my)**2;}
  const k=sxx>0?sxy/sxx:0,b=my-k*mx;
  let sr=0,rmax=0;for(const p of sel){const r=p.kr-(k*p.x+b);sr+=r*r;rmax=Math.max(rmax,Math.abs(r));}
  const bs=be.slice().sort((a,c)=>a.x-c.x),inter=x=>{
    for(let i=1;i<bs.length;i++)if(x<=bs[i].x){const a=bs[i-1],c=bs[i];return a.kr+(c.kr-a.kr)*(x-a.x)/((c.x-a.x)||1);}
    return bs[bs.length-1].kr;};
  let hyst=0;for(const p of en)if(p.x>=bs[0].x&&p.x<=bs[bs.length-1].x)hyst=Math.max(hyst,Math.abs(inter(p.x)-p.kr));
  return {spitze,xSp,k,b,r2:syy>0?1-sr/syy:1,lin:rmax/spitze*100,hyst:hyst/spitze*100,
    null:en.length?en[en.length-1].kr:NaN,n,x0:k?-b/k:NaN,xa:sel[0].x,xb:sel[n-1].x};
}
function sfErgZeigen(){
  const e=sf.erg;$("sfCsv").disabled=!sf.punkte.length||sf.lauf;$("sfUebernehmen").disabled=!e||sf.lauf;
  if(!e){$("sfErg").innerHTML="";return;}
  const z=(a,b)=>"<tr><td>"+a+"</td><td>"+b+"</td></tr>";
  $("sfErg").innerHTML="<table>"+
    z(T("Steifigkeit"),"<b>"+f(e.k/1000,2)+" kg/mm</b> "+T("(Gerade ab 20 % der Spitzenkraft, {0} Punkte, R² = {1})",e.n,f(e.r2,5)))+
    z(T("Spitzenkraft"),f(e.spitze/1000,3)+" kg"+(e.spitze<0.98*sf.ziel?' <span class="warn">'+T("Ziel nicht erreicht")+"</span>":"")+
      " · "+T("bei {0} mm",f(e.xSp,4)))+
    z(T("Geraden-Nullpunkt"),f(e.x0,4)+" mm")+
    z(T("Linearität"),f(e.lin,2)+" % "+T("der Spitzenkraft (größte Abweichung von der Geraden)"))+
    z(T("Hysterese"),f(e.hyst,2)+" % "+T("der Spitzenkraft (Be- gegen Entlastung)"))+
    z(T("Nullpunktrückkehr"),f(e.null,1)+" g "+T("nach dem Entlasten"))+"</table>";
}
function sfZeigen(){
  if(!$("sfDlg").open||!letzt)return;
  const m=letzt.mot;
  let grund="";
  if(!sf.lauf){
    if(!m.ok)grund=T("Antrieb nicht eingerichtet (mp spmm).");
    else if(!cfg.kal)grund=T("Waage zuerst kalibrieren – sonst stimmen Kraft und Abschaltgrenze nicht.");
    else if(cfg.rate<500)grund=T("Datenrate unter 500 SPS – zuerst 2000 SPS einstellen.");
    else if(m.lauf)grund=T("Antrieb fährt.");
    else if(letzt.auftrag)grund=T("Es läuft ein Auftrag.");
  }
  $("sfStart").disabled=sf.lauf||!!grund||!online;
  for(const id of ["sfZiel","sfPunkte","sfAbstand","sfRuhe","sfZu"])$(id).disabled=sf.lauf;
  $("sfCsv").disabled=!sf.punkte.length||sf.lauf;$("sfUebernehmen").disabled=!sf.erg||sf.lauf;
  const live=m.ok?T("Position {0} mm · Kraft {1} kg",f(m.pos/m.spmm,3),f(umrechnenG(letzt.w)/1000,2)):"";
  $("sfLauf").innerHTML=(grund?'<span class="warn">'+grund+"</span> · ":sf.text?sf.text+" · ":"")+live;
}
function sfZeichnen(){
  const cv=$("sfPlot");if(!$("sfDlg").open)return;
  const dpr=window.devicePixelRatio||1,W=cv.clientWidth,H=cv.clientHeight;
  if(cv.width!==Math.round(W*dpr)||cv.height!==Math.round(H*dpr)){cv.width=Math.round(W*dpr);cv.height=Math.round(H*dpr);}
  const ctx=cv.getContext("2d");ctx.setTransform(dpr,0,0,dpr,0,0);ctx.clearRect(0,0,W,H);
  const css=getComputedStyle(document.documentElement),farbe=n=>css.getPropertyValue(n).trim();
  ctx.font="12px system-ui,sans-serif";ctx.fillStyle=farbe("--leise");
  const pk=sf.punkte;
  if(pk.length<2){ctx.fillText(T("Kraft-Weg-Kurve erscheint während der Prüfung."),20,30);return;}
  let x0=Math.min(...pk.map(p=>p.x)),x1=Math.max(...pk.map(p=>p.x)),y1=Math.max(sf.ziel,...pk.map(p=>p.kr))/1000*1.05,y0=0;
  y0=Math.min(0,...pk.map(p=>p.kr/1000));if(!(x1>x0))x1=x0+0.01;
  const xs=schritt(x1-x0,6),ys=schritt(y1-y0,5),xd=Math.max(0,-Math.floor(Math.log10(xs)+1e-9)),yd=Math.max(0,-Math.floor(Math.log10(ys)+1e-9));
  const L=44,R=12,O=14,U=30,pw=W-L-R,ph=H-O-U,X=x=>L+(x-x0)/(x1-x0)*pw,Y=y=>O+(y1-y)/(y1-y0)*ph;
  ctx.strokeStyle=farbe("--gitter");ctx.lineWidth=1;ctx.textAlign="right";ctx.textBaseline="middle";
  for(let v=Math.ceil(y0/ys)*ys;v<=y1;v+=ys){const y=Math.round(Y(v))+.5;ctx.beginPath();ctx.moveTo(L,y);ctx.lineTo(L+pw,y);ctx.stroke();ctx.fillText(f(v,yd),L-6,y);}
  ctx.textAlign="center";ctx.textBaseline="top";
  for(let v=Math.ceil(x0/xs)*xs;v<=x1+1e-12;v+=xs){const x=Math.round(X(v))+.5;ctx.beginPath();ctx.moveTo(x,O);ctx.lineTo(x,O+ph);ctx.stroke();ctx.fillText(f(v,xd),x,O+ph+5);}
  ctx.fillText(T("Weg ab Matrizen-Endpunkt [mm]"),L+pw/2,O+ph+17);
  ctx.textAlign="left";ctx.textBaseline="alphabetic";ctx.fillText("kg",4,12);
  const reihe=(ph2,farb)=>{const d=pk.filter(p=>p.ph===ph2||(ph2==="belasten"&&p.ph==="null"));if(!d.length)return;
    ctx.strokeStyle=ctx.fillStyle=farb;ctx.lineWidth=1.8;ctx.beginPath();
    d.forEach((p,i)=>i?ctx.lineTo(X(p.x),Y(p.kr/1000)):ctx.moveTo(X(p.x),Y(p.kr/1000)));ctx.stroke();
    for(const p of d){ctx.beginPath();ctx.arc(X(p.x),Y(p.kr/1000),2.6,0,7);ctx.fill();}};
  reihe("belasten",farbe("--ma"));reihe("entlasten",farbe("--warn"));
  const e=sf.erg;
  if(e&&e.k>0){ctx.strokeStyle=farbe("--linie");ctx.setLineDash([5,4]);ctx.lineWidth=1;ctx.beginPath();
    ctx.moveTo(X(e.xa),Y((e.k*e.xa+e.b)/1000));ctx.lineTo(X(e.xb),Y((e.k*e.xb+e.b)/1000));ctx.stroke();ctx.setLineDash([]);}
  ctx.textAlign="right";ctx.fillStyle=farbe("--ma");ctx.fillText(T("Belasten"),L+pw-6,O+14);
  ctx.fillStyle=farbe("--warn");ctx.fillText(T("Entlasten"),L+pw-6,O+30);
}
$("sfOeffnen").onclick=()=>{$("sfDlg").showModal();sfZeigen();sfErgZeigen();sfZeichnen();};
$("sfStart").onclick=()=>{if(!sf.lauf)sfStarten();};
$("sfStopp").onclick=()=>{sf.abbruch=true;befehl("x");};
$("sfZu").onclick=()=>$("sfDlg").close();
$("sfDlg").addEventListener("cancel",e=>{if(sf.lauf){e.preventDefault();sf.abbruch=true;}});   // Esc: STOPP, Dialog bleibt
$("sfCsv").onclick=()=>{
  let s="phase,weg_mm,kraft_g,streuung_g\n";
  for(const p of sf.punkte)s+=p.ph+","+p.x.toFixed(5)+","+p.kr.toFixed(2)+","+p.s.toFixed(2)+"\n";
  const a=document.createElement("a");
  a.href=URL.createObjectURL(new Blob([s],{type:"text/csv"}));
  a.download="steifigkeit_"+new Date().toISOString().replace(/[:.]/g,"-")+".csv";
  document.body.appendChild(a);a.click();a.remove();
  setTimeout(()=>URL.revokeObjectURL(a.href),2000);
};
// Belastungsast für die Nachgiebigkeitskorrektur der Pressseite (localStorage wz_nachgiebigkeit, Format siehe presse.h)
$("sfUebernehmen").onclick=()=>{
  const punkte=sf.punkte.filter(p=>p.ph==="belasten").map(p=>[+p.x.toFixed(5),+p.kr.toFixed(2)]);
  if(punkte.length<3)return;
  try{localStorage.setItem("wz_nachgiebigkeit",JSON.stringify({an:true,zeit:Date.now(),quelle:"",punkte}));
    meldung(T("Übernommen – die Setzseite zieht die Nachgiebigkeit jetzt vom Weg ab (abschaltbar unter Einstellungen › Auswertung)."));}
  catch(e){meldung(T("Speichern im Browser nicht möglich."),"fehler");}
};
window.addEventListener("resize",sfZeichnen);

// ---------- Anzeigen ----------
function statusZeigen(){
  const s=$("status");
  if(!online||!letzt){s.innerHTML='<span class="chip warn"><span class="punkt aus"></span>'+T("keine Verbindung zum Pico")+'</span>';return;}
  const d=letzt;
  const zustand=d.ok?(d.kont?'<span class="punkt"></span>'+T("misst"):'<span class="punkt aus"></span>'+T("ADC angehalten"))
                     :'<span class="punkt aus"></span>'+T("ADC nicht initialisiert");
  let h='<span class="chip">'+zustand+'</span>'+
        '<span class="chip"><b>'+rateTxt(cfg.rate)+'</b>SPS</span>'+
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
  if(letzt){wertZeigen();statusZeigen();motZeigen();kalZeigen();sfZeigen();sfErgZeigen();sfZeichnen();leistenZeigen();}
  else statusZeigen();
});
flTexte();

abfragen();
requestAnimationFrame(zeichnen);
</script>
</body></html>
)WEBUI";
