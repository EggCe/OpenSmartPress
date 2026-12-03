/*
 * einrichtung.h - Einrichtungs-Assistent der Weboberfläche (/einrichtung, ohne externe Dateien)
 *
 * Führt beim ersten Start (Einstellungen::einrichtung ohne EINR_FERTIG, die Hauptseite leitet hierher um)
 * der Reihe nach durch:
 *   0 Sicherheit       - Hinweise bestätigen (Not-Aus, keine Patrone, Hände weg); nötig für jede Fahrt hier
 *   1 WLAN             - Stand aus /wlan/status, Ändern auf /wlan?von=einrichtung
 *   2 Waage            - Datenrate 2000 SPS (r 2000), Tara (t), Prüfgewicht (k <g>), Nullkontrolle, Speichern (s)
 *   3 Antrieb          - Schritte/mm aus Pulsen je Umdrehung, Steigung, Übersetzung; Hub, Maximalkraft, ENA, ALM (mp …)
 *   4 Antrieb prüfen   - 2 mm aufwärts: Richtung bestätigen (sonst mp dir), 10 mm aufwärts: Weg nachmessen
 *                        (sonst mp spmm korrigieren), dann 'einr antrieb ok' (ohne: Firmware verweigert mot kal/pr)
 *   5 Hub kalibrieren  - mot kal mit Checkliste, Rückstellweg (mp kalrueck)
 *   6 Fertig           - 'einr fertig' + 's'
 * Fahrten gibt es erst nach Schritt 0 und der Checkliste des jeweiligen Schritts; die Firmware prüft unabhängig
 * davon Kalibrierung, Datenrate, Kraftgrenzen und das Prüf-Bit (motor.cpp, presse.cpp).
 *
 * Daten: GET /daten (wie webui.h, 3x pro Sekunde), Befehle per POST /cmd (Kopfzeile X-Waegezelle).
 * Sprache: deutsche Texte hier, /sprache.js übersetzt (T(), TF() für Firmware-Texte).
 */
#pragma once

static const char EINRICHTUNG_HTML[] = R"EINRICHTUNG(<!doctype html>
<html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Wägezelle – Einrichtung</title>
<link rel="stylesheet" href="/stil.css">
<script>try{const t=localStorage.getItem("wz_thema");if(t==="hell"||t==="dunkel")document.documentElement.dataset.thema=t;}catch(e){}</script>
<script src="/sprache.js"></script>
<style>
main{max-width:980px}
.seitenkopf{display:flex;flex-wrap:wrap;gap:12px 20px;align-items:flex-end;justify-content:space-between}
.seitenkopf h1{font-size:28px;font-weight:700;letter-spacing:-.01em}
.fortschritt{display:flex;flex-wrap:wrap;gap:6px;margin-top:18px}
.fortschritt button{display:inline-flex;align-items:center;gap:8px;min-height:40px;padding:0 12px 0 6px;border-radius:999px;font-weight:600;color:var(--text2)}
.fortschritt button .nr{width:28px;height:28px;border-radius:50%;display:grid;place-items:center;font-size:13px;background:var(--bg2);border:1px solid var(--rand2)}
.fortschritt button.ok .nr{background:var(--okBg);border-color:transparent;color:var(--okText)}
.fortschritt button.aktiv{background:var(--navAktiv);border-color:transparent;color:var(--navAktivText)}
.fortschritt button.aktiv .nr{background:var(--aktion);border-color:var(--aktion);color:var(--aktionText)}
.panel h2{font-size:20px;font-weight:700;margin-bottom:6px}
.panel p{margin:8px 0;color:var(--text2);max-width:760px}
.hinweise{margin:10px 0 0;padding-left:22px;color:var(--text2)}
.hinweise li{margin:6px 0}
.hinweise b{color:var(--text)}
.bestaetigen{margin-top:14px;padding:12px 14px;border:1px solid var(--rand2);border-radius:12px;background:var(--bg2);align-items:flex-start}
.bestaetigen input{margin-top:2px;flex:none}
.gefahrkasten{margin-top:14px;padding:12px 14px;border-radius:12px;background:var(--warnBg);color:var(--warnText);font-weight:600}
.livewaage{display:flex;flex-wrap:wrap;gap:10px 28px;align-items:flex-end;padding:14px 16px;margin:14px 0 4px;border-radius:14px;background:var(--bg2);border:1px solid var(--rand)}
.livewaage .wert{font-size:40px}
.livewaage .einh{font-size:18px}
.formgitter{display:grid;grid-template-columns:minmax(0,1fr) 130px 52px;gap:10px 12px;align-items:center;max-width:640px;margin-top:12px}
.formgitter input,.formgitter select{width:100%}
.formgitter span{color:var(--leise);font-size:13px}
.formgitter select{grid-column:2/4}
.ergebnis{margin-top:8px;font-size:14px}
.frage{margin-top:12px;padding:12px 14px;border:1px solid var(--akzent2);border-radius:12px}
.frage b{display:block;margin-bottom:4px}
.unten{display:flex;flex-wrap:wrap;gap:8px;justify-content:space-between;margin-top:22px;padding-top:16px;border-top:1px solid var(--rand)}
.status2{display:grid;grid-template-columns:auto 1fr;gap:4px 14px;margin:8px 0}
.status2 b{font-weight:600}
</style></head><body>
<div class="banner offline" id="offlineBanner" role="alert" hidden>Keine Verbindung zum Pico – Befehle sind gesperrt, die Seite verbindet sich von selbst neu.</div>
<header class="kopf"><div class="innen">
  <a class="marke" href="/"><svg width="30" height="30" viewBox="0 0 28 28" aria-hidden="true"><rect x="1" y="1" width="26" height="26" rx="7" fill="#283A44"/><path d="M11 22V12l3-5 3 5v10z" stroke="#9CC3A4" stroke-width="1.8" stroke-linejoin="round" fill="none"/><path d="M11 16h6" stroke="#E0894A" stroke-width="1.8"/></svg>
    <span>Wägezelle<small>Einrichtung</small></span></a>
  <div class="rechts">
    <div class="status" id="status">verbinde …</div>
    <div class="sprachwahl" title="Sprache / Language"><button data-l="de">DE</button><button data-l="en">EN</button></div>
    <a class="chip" href="https://github.com/EggCe/OpenSmartPress/blob/main/help.de.md#einrichtung" data-href-en="https://github.com/EggCe/OpenSmartPress/blob/main/help.md#setup" target="_blank" rel="noopener">Hilfe</a>
    <a class="knopf" id="spaeter" href="/" title="Assistent schließen; Pressen bleibt gesperrt, bis Waage und Antrieb eingerichtet sind">Später</a>
  </div>
</div></header>
<main>
<div class="seitenkopf"><div><div class="sub">Erste Inbetriebnahme</div><h1>Einrichtung</h1></div></div>
<nav class="fortschritt" id="fortschritt" aria-label="Schritte"></nav>

<!-- 0 Sicherheit -->
<section class="karte panel" data-schritt="0" hidden>
  <h2>Sicherheit zuerst</h2>
  <p>Der Assistent bewegt den Antrieb. Ein Nema-23-Motor an einer Spindel drückt ein Vielfaches der 50 kg, für die
    die Wägezelle gebaut ist. Die Firmware hält bei Kontakt und Maximalkraft sofort an – das ersetzt aber keinen Not-Aus.</p>
  <ul class="hinweise">
    <li><b>Not-Aus:</b> Ein fest verdrahteter Not-Aus trennt die Versorgung des Schrittmotortreibers und ist in Reichweite. Der STOPP-Taster und die STOPP-Knöpfe sind kein Not-Aus.</li>
    <li><b>Keine Patrone, keine Hülse</b> in der Presse, solange der Assistent läuft.</li>
    <li><b>Hände und Werkzeug</b> aus dem Bereich unter dem Presskopf, sobald eine Fahrt startet.</li>
    <li>Presse fest aufgestellt, Wägezelle und Matrize montiert, alle Stecker gesteckt.</li>
    <li>Anhalten jederzeit mit <b>STOPP</b> (Leiste unten, Taste Esc oder STOPP-Taster).</li>
  </ul>
  <label class="bestaetigen"><input type="checkbox" id="sicherOk"> <span>Ich habe die Hinweise gelesen, der Not-Aus ist vorhanden und erreichbar.</span></label>
  <div class="unten"><span></span><button class="primaer" data-weiter>Weiter</button></div>
</section>

<!-- 1 WLAN -->
<section class="karte panel" data-schritt="1" hidden>
  <h2>WLAN</h2>
  <p>Diese Seite läuft schon über das WLAN – die Verbindung steht. Gerätename und Netz lassen sich hier prüfen.</p>
  <div class="status2">
    <span>Netz</span><b id="wNetz">–</b>
    <span>Zustand</span><b id="wZustand">–</b>
    <span>Adresse</span><b id="wAdresse">–</b>
  </div>
  <div class="knoepfe"><a class="knopf" href="/wlan?von=einrichtung">WLAN ändern …</a></div>
  <div class="unten"><button data-zurueck>Zurück</button><button class="primaer" data-weiter>Weiter</button></div>
</section>

<!-- 2 Waage -->
<section class="karte panel" data-schritt="2" hidden>
  <h2>Waage kalibrieren</h2>
  <p>Ohne kalibrierte Waage sind die Kraftgrenzen unsicher – der Antrieb fährt erst danach. Am besten 15–30 min nach
    dem Einschalten kalibrieren, dann ist die Elektronik warm.</p>
  <div class="livewaage">
    <div><div class="etikett">Waage live</div><span class="wert" id="gWert">–</span><span class="einh">g</span></div>
    <div class="sub" id="gSub">&nbsp;</div>
  </div>
  <div class="schritt" id="g1"><div class="nr">1</div><div>
    <b>Datenrate 2000 SPS</b>
    <div class="sub" id="g1t">–</div>
    <div class="knoepfe"><button class="sendet" id="gRate">Einstellen</button></div></div></div>
  <div class="schritt" id="g2"><div class="nr">2</div><div>
    <b>Nullpunkt (Tara)</b>
    <div class="sub">Matrize bzw. Halter wie im Betrieb einsetzen, sonst nichts auf der Zelle, nicht berühren. Mittelt etwa 2 s.</div>
    <div class="knoepfe"><button class="sendet" id="gTara">Tara setzen</button></div></div></div>
  <div class="schritt" id="g3"><div class="nr">3</div><div>
    <b>Prüfgewicht auflegen</b>
    <div class="sub">Ein genau bekanntes Gewicht mittig auflegen, möglichst 5 kg oder mehr (z. B. nachgewogene Hantelscheibe). Etwa 10 s warten, bis die Anzeige ruhig ist.</div>
    <div class="leiste" style="margin-top:8px"><label>Gewicht [g] <input type="number" id="gGewicht" min="100" max="50000" step="any" value="5000"></label>
      <button class="primaer sendet" id="gKal">Kalibrieren</button></div>
    <div class="ergebnis" id="g3t"></div></div></div>
  <div class="schritt" id="g4"><div class="nr">4</div><div>
    <b>Kontrolle und Speichern</b>
    <div class="sub">Gewicht abnehmen: die Anzeige muss wieder etwa 0 g zeigen. Dann speichern – Tara und Faktor bleiben über einen Neustart erhalten.</div>
    <div class="ergebnis" id="g4t"></div>
    <div class="knoepfe"><button class="primaer sendet" id="gSpeichern">Stimmt – speichern</button></div></div></div>
  <div class="unten"><button data-zurueck>Zurück</button><button class="primaer" data-weiter>Weiter</button></div>
</section>

<!-- 3 Antrieb einstellen -->
<section class="karte panel" data-schritt="3" hidden>
  <h2>Antrieb einstellen</h2>
  <p>Die Werte stehen auf den DIP-Schaltern des Treibers HB808C und auf der Spindel. Schritte pro mm werden im nächsten
    Schritt nachgemessen – ein falscher Wert lässt den Antrieb sonst weiter fahren als angezeigt.</p>
  <div class="formgitter">
    <label for="aPpr" title="Am HB808C mit SW1–4 eingestellt (Steuerplatine: 4000)">Pulse pro Motorumdrehung</label><input type="number" id="aPpr" min="200" max="25600" step="1"><span></span>
    <label for="aSteig" title="Weg je Spindelumdrehung, z. B. SFU1605 = 5 mm">Spindelsteigung</label><input type="number" id="aSteig" min="0.5" max="40" step="any"><span>mm</span>
    <label for="aUeb" title="Motorumdrehungen je Spindelumdrehung (Riemen/Getriebe); direkt gekuppelt = 1">Übersetzung</label><input type="number" id="aUeb" min="0.1" max="100" step="any"><span>: 1</span>
    <label>= Schritte pro mm</label><b id="aSpmm">–</b><span></span>
    <label for="aHub" title="Weiteste Fahrt bei der Hub-Kalibrierung: etwas mehr als der Abstand vom Presskopf (oben) bis zur Matrize, höchstens 45 mm">Nutzbarer Hub</label><input type="number" id="aHub" min="1" max="45" step="0.5"><span>mm</span>
    <label for="aFmax" title="Bei dieser Kraft hält der Motor sofort an. Für Geschosse reichen meist 20–30 kg; kleiner schont Teile bei Fehlern.">Maximalkraft</label><input type="number" id="aFmax" min="1" max="50" step="0.5"><span>kg</span>
    <label for="aEna" title="ENA schaltet den Treiber ab; ein Öffner des Not-Aus-Schützes zwischen ENA− und GND hält ihn auch bei verschweißtem Schütz aus (README, Antrieb)">ENA (Treiber-Freigabe)</label>
    <select id="aEna"><option value="1">angeschlossen (empfohlen)</option><option value="0">nicht angeschlossen</option><option value="2">angeschlossen, invertiert</option></select>
    <label for="aAlm" title="Alarmausgang des Treibers (Schleppfehler, Überstrom) – stoppt jede Fahrt">ALM (Treiber-Alarm)</label>
    <select id="aAlm"><option value="0">nicht ausgewertet</option><option value="1">Alarm bei LOW</option><option value="2">Alarm bei HIGH</option></select>
  </div>
  <div class="sub" id="aInfo">&nbsp;</div>
  <div class="knoepfe"><button class="primaer sendet" id="aSetzen">Übernehmen und speichern</button></div>
  <div class="unten"><button data-zurueck>Zurück</button><button class="primaer" data-weiter>Weiter</button></div>
</section>

<!-- 4 Antrieb prüfen -->
<section class="karte panel" data-schritt="4" hidden>
  <h2>Antrieb prüfen: Richtung und Weg</h2>
  <p>Zwei kurze Fahrten nach oben. Erst danach erlaubt die Firmware die Hub-Kalibrierung und das Setzen – eine falsche
    Richtung würde sonst ohne Kraftüberwachung gegen den oberen Anschlag fahren.</p>
  <div class="gefahrkasten" id="pSperre" hidden></div>
  <label class="bestaetigen"><input type="checkbox" id="pSicher"> <span>Presskopf steht mindestens 15 mm unter dem oberen Anschlag und über der Matrize. Keine Patrone, Hände aus dem Pressbereich, Not-Aus in Reichweite.</span></label>
  <div class="schritt" id="p1"><div class="nr">1</div><div>
    <b>Richtung</b>
    <div class="sub">Fährt 2 mm nach oben. Beobachten, in welche Richtung sich der Presskopf bewegt.</div>
    <div class="knoepfe"><button class="sendet" id="pRichtung">▲ 2 mm nach oben fahren</button></div>
    <div class="frage" id="pFrage" hidden><b>In welche Richtung hat sich der Presskopf bewegt?</b>
      <div class="knoepfe" style="margin-top:6px"><button id="pOben">Nach oben</button><button id="pUnten">Nach unten</button><button id="pNicht">Gar nicht</button></div></div>
    <div class="ergebnis" id="p1t"></div></div></div>
  <div class="schritt" id="p2"><div class="nr">2</div><div>
    <b>Weg</b>
    <div class="sub">Abstand vom Presskopf zu einem festen Punkt messen (Messschieber, Lineal), 10 mm nach oben fahren, wieder messen.</div>
    <div class="knoepfe"><button class="sendet" id="pWeg">▲ 10 mm nach oben fahren</button>
      <label>gemessen [mm] <input type="number" id="pGemessen" min="1" max="50" step="0.05" value="10"></label>
      <button id="pWegOk">Übernehmen</button></div>
    <div class="ergebnis" id="p2t"></div></div></div>
  <div class="schritt" id="p3"><div class="nr">3</div><div>
    <b>Bestätigen</b>
    <div class="sub">Richtung und Weg stimmen. Wird Schritte/mm oder die Richtung später geändert, ist die Prüfung neu nötig.</div>
    <div class="knoepfe"><button class="primaer sendet" id="pBestaetigen">Antrieb geprüft</button></div>
    <div class="ergebnis" id="p3t"></div></div></div>
  <div class="leiste" id="pTipp" style="margin-top:14px"><span class="sub">Tippbetrieb:</span>
    <button class="sendet" data-tipp="mot auf 5">▲ 5 mm</button><button class="sendet" data-tipp="mot auf 1">▲ 1 mm</button>
    <button class="sendet" data-tipp="mot ab 1">▼ 1 mm</button><button class="sendet" data-tipp="mot ab 5">▼ 5 mm</button>
    <button class="stopp" data-c="x">STOPP</button></div>
  <div class="unten"><button data-zurueck>Zurück</button><button class="primaer" data-weiter>Weiter</button></div>
</section>

<!-- 5 Hub kalibrieren -->
<section class="karte panel" data-schritt="5" hidden>
  <h2>Hub kalibrieren</h2>
  <p id="hText"></p>
  <div class="gefahrkasten" id="hSperre" hidden></div>
  <div class="formgitter">
    <label for="hRueck" title="Nach dem Kalibrieren so weit über der Matrize stehen bleiben – das ist die Startposition jeder Patrone. 0 = zurück zur Position vor dem Kalibrieren">Danach stehen bleiben über der Matrize</label>
    <input type="number" id="hRueck" min="0" max="45" step="0.5"><span>mm</span>
  </div>
  <label class="bestaetigen"><input type="checkbox" id="hSicher"> <span>Matrize eingesetzt, keine Patrone und keine Hülse, nichts im Pressbereich. Der Presskopf steht über der Matrize.</span></label>
  <div class="livewaage">
    <div><div class="etikett">Position</div><span class="wert" id="hPos">–</span><span class="einh">mm</span></div>
    <div><div class="etikett">Kraft</div><span class="wert" id="hKraft">–</span><span class="einh">kg</span></div>
    <div class="sub" id="hZust">&nbsp;</div>
  </div>
  <div class="knoepfe"><button class="primaer sendet" id="hStart">Hub kalibrieren</button><button class="stopp" data-c="x">STOPP</button></div>
  <div class="ergebnis" id="hErg"></div>
  <div class="leiste" style="margin-top:14px"><span class="sub">Tippbetrieb:</span>
    <button class="sendet" data-tipp="mot auf 5">▲ 5 mm</button><button class="sendet" data-tipp="mot auf 1">▲ 1 mm</button>
    <button class="sendet" data-tipp="mot ab 1">▼ 1 mm</button><button class="sendet" data-tipp="mot ab 5">▼ 5 mm</button></div>
  <div class="unten"><button data-zurueck>Zurück</button><button class="primaer" data-weiter>Weiter</button></div>
</section>

<!-- 6 Fertig -->
<section class="karte panel" data-schritt="6" hidden>
  <h2>Fertig</h2>
  <div id="fListe"></div>
  <div class="knoepfe"><button class="primaer sendet" id="fAbschliessen">Einrichtung abschließen</button></div>
  <div class="ergebnis" id="fErg"></div>
  <p><b>Nach jedem Einschalten</b> (Seite Setzen): mit eingesetzter Matrize <b>Tara</b>, dann <b>Hub kalibrieren</b> –
    die Position des Antriebs ist nach dem Ausschalten unbekannt. Wege und Geschwindigkeiten des Setzens stehen unter
    Einstellungen › Setzablauf.</p>
  <div class="unten"><button data-zurueck>Zurück</button><a class="knopf primaer" href="/#setzen">Zum Setzen</a></div>
</section>
</main>
<div class="stoppleiste" id="stoppleiste" hidden><span id="stoppText">Antrieb fährt</span>
  <button class="stopp" data-c="x" title="Taste Esc">STOPP</button></div>
<div class="meldungen" id="meldungen" role="status" aria-live="polite"></div>
<script>
"use strict";
const $=id=>document.getElementById(id);
const SCHRITTE=["Sicherheit","WLAN","Waage","Antrieb","Antrieb prüfen","Hub","Fertig"];
const ERREGUNG_V=5;                                           // Brückenspeisung (konfig.h ERREGUNG_V)
const EINR_GEPRUEFT=1,EINR_FERTIG=2;                          // Bits wie EINR_* in einstellungen.h
let D=null,pn=null,ln=null,logRest="",logGeladen=false,offlineSeit=Date.now(),datenNr=0,wl=null;
let aktiv=0,beschaeftigt=false;
const lokal={taraOk:false,kalOk:false,gespeichert:false,richtungOk:false,wegGefahren:false,wegOk:false,frage:false,hubVersucht:false};
const f=(v,d)=>isFinite(v)?Number(v).toLocaleString(LOC(),{minimumFractionDigits:d,maximumFractionDigits:d}):"–";
const zahl=id=>parseFloat(String($(id).value).replace(",","."));
const schlaf=ms=>new Promise(r=>setTimeout(r,ms));
const ssLesen=k=>{try{return sessionStorage.getItem(k);}catch(e){return null;}};
const ssSchreiben=(k,v)=>{try{sessionStorage.setItem(k,v);}catch(e){}};
let sicherOk=ssLesen("wz_einr_sicher")==="1";
$("sicherOk").checked=sicherOk;

// ---------- Rückmeldungen (Antworten des Pico nach einem Befehl, Fehler immer) ----------
let rmBis=0;
function meldung(text,art){
  const box=$("meldungen"),el=document.createElement("div");
  el.className="meldung"+(art?" "+art:"");el.textContent=text;box.appendChild(el);
  while(box.children.length>4)box.firstChild.remove();
  setTimeout(()=>el.remove(),art==="fehler"?9000:art==="warn"?7000:4000);
}
const RM_FEHLER=/FEHLER|ALARM|Sensorfehler|Ungueltig|Unbekannt/i;
const RM_WARN=/abgebrochen|abgelehnt|verweigert|nicht |erst |kein|zuerst|Hinweis|Warn|faehrt/i;
function logAufnehmen(neu){
  const s=logRest+neu,k=s.lastIndexOf("\n");
  if(k<0){logRest=s;return;}
  logRest=s.slice(k+1);
  if(!logGeladen)return;                                      // erste Antwort = alter Verlauf
  const jetzt=Date.now(),l=[];
  for(const z of s.slice(0,k).split("\n")){
    if(!z.startsWith("#")||z.startsWith("#CFG"))continue;
    const t=z.replace(/^#\s*/,"").trim();
    if(!t||/^[-=]{3}/.test(t))continue;
    const art=RM_FEHLER.test(t)?"fehler":RM_WARN.test(t)?"warn":"";
    if(jetzt<rmBis||art==="fehler")l.push([t,art]);
  }
  for(const [t,art] of l.slice(0,3))meldung(t,art);
}
async function befehl(c){
  rmBis=Date.now()+3500;
  try{const r=await fetch("/cmd",{method:"POST",headers:{"X-Waegezelle":"1"},body:new URLSearchParams({c})});
    if(!r.ok)meldung(T("Befehl „{0}“ abgelehnt (HTTP {1})",c,r.status),"fehler");
    return r.ok;}
  catch(e){meldung(T("Befehl „{0}“ nicht gesendet – keine Verbindung",c),"fehler");return false;}
}
document.querySelectorAll("button[data-c]").forEach(b=>b.onclick=()=>befehl(b.dataset.c));
document.addEventListener("keydown",e=>{if(e.key==="Escape")befehl("x");});   // Esc = STOPP

// ---------- Abfrage ----------
async function abfragen(){
  let mehr=false;
  try{
    const q=new URLSearchParams();
    if(pn!==null)q.set("p",pn);
    if(ln!==null)q.set("l",ln);
    const ac=new AbortController(),zl=setTimeout(()=>ac.abort(),2500);
    try{
      const d=await (await fetch("/daten?"+q,{cache:"no-store",signal:ac.signal})).json();
      offlineSeit=0;pn=d.pn;logAufnehmen(d.log);ln=d.ln;logGeladen=true;
      D=d;datenNr++;mehr=!!d.mehr;zeigen();
    }finally{clearTimeout(zl);}
  }catch(e){if(!offlineSeit)offlineSeit=Date.now();zeigen();}
  setTimeout(abfragen,mehr?0:300);
}
async function wlanAbfragen(){
  if(aktiv===1||!wl){try{wl=await (await fetch("/wlan/status",{cache:"no-store"})).json();zeigen();}catch(e){}}
  setTimeout(wlanAbfragen,3000);
}
// nächste /daten-Antwort, bis bed(D) gilt
async function warteBis(bed,ms,text){
  const t0=Date.now();
  for(;;){
    const n=datenNr;
    while(datenNr===n){if(Date.now()-t0>ms)throw new Error(text);await schlaf(50);}
    if(bed(D))return D;
  }
}
// Auftrag der Firmware (Tara, Kalibrieren): läuft er an und endet er? (/daten: auftrag)
async function auftrag(c){
  if(!await befehl(c))return false;
  try{await warteBis(d=>!!d.auftrag,2500,"");}catch(e){return false;}   // Grund steht in der Rückmeldung
  await warteBis(d=>!d.auftrag,60000,T("Auftrag dauert zu lange."));
  return true;
}
// Fahrt: startet sie (Position ändert sich oder läuft) und endet sie? Liefert den Stoppgrund.
async function fahren(c,ms){
  const p0=D.mot.pos;
  if(!await befehl(c))throw new Error(T("Befehl nicht gesendet."));
  try{await warteBis(d=>d.mot.lauf||d.mot.pos!==p0,3000,"");}
  catch(e){throw new Error(T("Fahrt nicht gestartet – Meldung unten rechts beachten."));}
  await warteBis(d=>!d.mot.lauf,ms||60000,T("Fahrt dauert zu lange."));
  return D.mot.stopp;
}
// Ablauf mit gesperrten Knöpfen; Fehler als Meldung
async function ablauf(fn){
  if(beschaeftigt)return;
  beschaeftigt=true;zeigen();
  try{await fn();}catch(e){if(e&&e.message)meldung(e.message,"warn");}
  finally{beschaeftigt=false;zeigen();}
}

// ---------- Zustand der Schritte ----------
const gramm=c=>D?(c-D.cfg.tara)/D.cfg.faktor:NaN;
const rateOk=()=>D&&D.cfg.rate>=500;
const offline=()=>!!offlineSeit&&Date.now()-offlineSeit>1200;
function erledigt(i){
  if(!D)return false;
  const m=D.mot,e=D.cfg.einr||0;
  return [sicherOk,!!(wl&&wl.verb)||!offline(),!!D.cfg.kal&&rateOk(),!!m.ok,!!(e&EINR_GEPRUEFT),!!m.akt,!!(e&EINR_FERTIG)][i];
}
function schrittZeigen(i){
  aktiv=Math.max(0,Math.min(SCHRITTE.length-1,i));
  document.querySelectorAll(".panel").forEach(p=>p.hidden=+p.dataset.schritt!==aktiv);
  if(aktiv===3)antriebFormFuellen();
  if(aktiv===5)$("hRueck").value=D?String(D.mot.kr):"";
  if(aktiv===2&&D&&!rateOk()&&!beschaeftigt)ablauf(rateSetzen);   // Waage braucht 2000 SPS: gleich einstellen
  try{history.replaceState(null,"","#s"+aktiv);}catch(e){}
  window.scrollTo(0,0);zeigen();
}
document.querySelectorAll("[data-weiter]").forEach(b=>b.onclick=()=>schrittZeigen(aktiv+1));
document.querySelectorAll("[data-zurueck]").forEach(b=>b.onclick=()=>schrittZeigen(aktiv-1));
$("sicherOk").onchange=e=>{sicherOk=e.target.checked;ssSchreiben("wz_einr_sicher",sicherOk?"1":"0");zeigen();};
$("spaeter").onclick=()=>ssSchreiben("wz_einr_spaeter","1");   // Hauptseite leitet in diesem Tab nicht mehr um

// ---------- 2 Waage ----------
async function rateSetzen(){
  if(!await befehl("r 2000"))return;
  await warteBis(d=>d.cfg.stufe===2000||d.cfg.rate>=500,8000,T("Datenrate wurde nicht übernommen."));
}
$("gRate").onclick=()=>ablauf(rateSetzen);
$("gTara").onclick=()=>ablauf(async()=>{lokal.taraOk=await auftrag("t");lokal.gespeichert=false;});
$("gKal").onclick=()=>ablauf(async()=>{
  const g=zahl("gGewicht");
  if(!(g>=100&&g<=D.cfg.nennlast)){$("gGewicht").focus();throw new Error(T("Gewicht zwischen 100 g und {0} g eingeben.",f(D.cfg.nennlast,0)));}
  if(!lokal.taraOk&&!confirm(T("Tara wurde in diesem Durchgang noch nicht gesetzt. Trotzdem mit dem bisherigen Nullpunkt kalibrieren?")))return;
  const alt=D.cfg.faktor;
  lokal.kalOk=await auftrag("k "+g)&&D.cfg.faktor!==alt;lokal.gespeichert=false;
});
$("gSpeichern").onclick=()=>ablauf(async()=>{if(await befehl("s"))lokal.gespeichert=true;});
function empfindlichkeit(){return Math.abs(D.cfg.faktor)*D.cfg.nennlast*D.cfg.uv/1000/ERREGUNG_V;}   // mV/V
function waageZeigen(){
  const c=D.cfg,g=gramm(D.w);
  $("gWert").textContent=f(g,1);
  $("gSub").textContent=c.kal?T("Faktor {0} Counts/g",f(c.faktor,4)):T("nicht kalibriert – Schätzwert");
  const r1=rateOk();
  $("g1").classList.toggle("ok",r1);
  $("g1t").textContent=T("jetzt {0} SPS",f(c.rate,0))+(r1?"":" – "+T("für den Antrieb mindestens 500 SPS"));
  $("g2").classList.toggle("ok",lokal.taraOk);
  $("g3").classList.toggle("ok",lokal.kalOk||!!c.kal);
  const mvv=empfindlichkeit(),plausibel=mvv>=0.5&&mvv<=4;
  $("g3t").innerHTML=c.kal?T("Faktor <b>{0}</b> Counts/g, Empfindlichkeit <b>{1} mV/V</b>",f(c.faktor,4),f(mvv,3))+
    (plausibel?"":' · <span class="warn">'+T("ungewöhnlich (üblich 1–2 mV/V) – Gewicht und Verdrahtung prüfen")+'</span>')+
    (lokal.kalOk?"":' · '+T("schon kalibriert; neu kalibrieren nur nach Änderungen an Zelle oder Verdrahtung")):"";
  const tol=Math.max(5,0.005*(zahl("gGewicht")||5000)),nullOk=Math.abs(g)<=tol;
  $("g4").classList.toggle("ok",lokal.gespeichert);
  $("g4t").innerHTML=!c.kal?"":nullOk?'<span class="ok">'+T("Nullpunkt stimmt ({0} g)",f(g,1))+'</span>':
    '<span class="warn">'+T("Anzeige {0} g – Gewicht abgenommen? Sonst Tara und Kalibrierung wiederholen.",f(g,1))+'</span>';
  const s=beschaeftigt||!!D.auftrag||!!D.mot.lauf||offline();
  $("gRate").disabled=s||c.stufe===2000;$("gTara").disabled=s;$("gKal").disabled=s||!r1;$("gSpeichern").disabled=s||!c.kal;
}

// ---------- 3 Antrieb einstellen ----------
const AFORM="wz_einr_antrieb";
function antriebFormFuellen(){
  if(!D)return;
  const m=D.mot;
  let w=null;try{w=JSON.parse(localStorage.getItem(AFORM)||"null");}catch(e){}
  if(!w||!m.ok||Math.abs(w.ppr*w.ueb/w.steig-m.spmm)>0.01)w={ppr:m.ok?Math.round(m.spmm*5):4000,steig:5,ueb:1};
  $("aPpr").value=w.ppr;$("aSteig").value=w.steig;$("aUeb").value=w.ueb;
  $("aHub").value=m.hub;$("aFmax").value=Math.round(Math.min(m.fmax,D.cfg.nennlast)/100)/10;
  $("aEna").value=String(m.enam);$("aAlm").value=String(m.alm_m);
  antriebRechnen();
}
function antriebWerte(){
  const ppr=zahl("aPpr"),steig=zahl("aSteig"),ueb=zahl("aUeb");
  return {ppr,steig,ueb,spmm:ppr*ueb/steig,hub:zahl("aHub"),fmax:zahl("aFmax"),ena:+$("aEna").value,alm:+$("aAlm").value};
}
function antriebRechnen(){
  const w=antriebWerte(),ok=w.spmm>0&&isFinite(w.spmm);
  $("aSpmm").textContent=ok?f(w.spmm,3):"–";
  $("aInfo").textContent=ok?T("Höchste Geschwindigkeit {0} mm/s (20 kHz Schrittfrequenz), 1 Schritt = {1} µm",f(20000/w.spmm,1),f(1000/w.spmm,2)):"";
}
["aPpr","aSteig","aUeb"].forEach(id=>$(id).oninput=antriebRechnen);
$("aSetzen").onclick=()=>ablauf(async()=>{
  const w=antriebWerte(),nl=D.cfg.nennlast/1000;
  const fehler=!(w.ppr>=200&&w.ppr<=25600)?"aPpr":!(w.steig>=0.5&&w.steig<=40)?"aSteig":!(w.ueb>=0.1&&w.ueb<=100)?"aUeb":
    !(w.spmm>0&&w.spmm<=100000)?"aPpr":!(w.hub>=1&&w.hub<=45)?"aHub":!(w.fmax>=1&&w.fmax<=nl)?"aFmax":null;
  if(fehler){$(fehler).focus();throw new Error(T("Wert prüfen: {0}",$(fehler).labels[0].textContent));}
  if(w.ena===0&&!confirm(T("Ohne ENA hängt der Not-Aus allein an der Treiberversorgung. Trotzdem ohne ENA fortfahren?")))return;
  const spmm=Math.round(w.spmm*1000)/1000;
  for(const c of ["mp spmm "+spmm,"mp hub "+w.hub,"mp fmax "+Math.round(w.fmax*1000),"mp ena "+w.ena,"mp alm "+w.alm])
    if(!await befehl(c))return;
  await warteBis(d=>Math.abs(d.mot.spmm-spmm)<0.01&&Math.abs(d.mot.hub-w.hub)<0.01&&d.mot.enam===w.ena&&d.mot.alm_m===w.alm,
    3000,T("Werte wurden nicht übernommen – Meldung prüfen."));
  try{localStorage.setItem(AFORM,JSON.stringify({ppr:w.ppr,steig:w.steig,ueb:w.ueb}));}catch(e){}
  await befehl("s");
  meldung(T("Antrieb eingestellt und gespeichert."),"");
});

// ---------- 4 Antrieb prüfen ----------
function fahrSperre(){                                        // Grund, warum hier keine Fahrt möglich ist (oder "")
  if(!D)return T("keine Verbindung");
  if(!sicherOk)return T("Zuerst die Sicherheitshinweise bestätigen (Schritt 1).");
  if(!D.cfg.kal)return T("Zuerst die Waage kalibrieren (Schritt 3) – ohne Kraftüberwachung fährt der Antrieb nicht.");
  if(!rateOk())return T("Datenrate unter 500 SPS – in Schritt 3 einstellen.");
  if(!D.mot.ok)return T("Zuerst den Antrieb einstellen (Schritt 4).");
  if(D.mot.alm)return T("Der Treiber meldet Alarm – Ursache beheben (Verdrahtung, Einstellung ALM).");
  return "";
}
$("pRichtung").onclick=()=>ablauf(async()=>{
  lokal.richtungOk=false;lokal.frage=false;lokal.wegGefahren=false;lokal.wegOk=false;$("p1t").textContent="";
  await fahren("mot auf 2");
  lokal.frage=true;
});
$("pOben").onclick=()=>{lokal.frage=false;lokal.richtungOk=true;$("p1t").innerHTML='<span class="ok">'+T("Richtung stimmt.")+'</span>';zeigen();};
$("pUnten").onclick=()=>ablauf(async()=>{
  lokal.frage=false;
  const neu=D.mot.dir?0:1;
  if(!await befehl("mp dir "+neu))return;
  await warteBis(d=>d.mot.dir===neu,3000,T("Richtung wurde nicht umgestellt."));
  $("p1t").innerHTML='<span class="warn">'+T("Richtung umgestellt – den Test bitte wiederholen.")+'</span>';
});
$("pNicht").onclick=()=>{lokal.frage=false;
  $("p1t").innerHTML='<span class="warn">'+T("Keine Bewegung: Treiberversorgung und Not-Aus prüfen, Motorstecker, Verdrahtung PUL/DIR und die Einstellung ENA (Schritt 4).")+'</span>';zeigen();};
$("pWeg").onclick=()=>ablauf(async()=>{lokal.wegOk=false;await fahren("mot auf 10");lokal.wegGefahren=true;$("pGemessen").value="10";$("pGemessen").focus();});
$("pWegOk").onclick=()=>ablauf(async()=>{
  const g=zahl("pGemessen");
  if(!(g>=1&&g<=50)){$("pGemessen").focus();return;}
  if(Math.abs(g-10)<=0.2){lokal.wegOk=true;$("p2t").innerHTML='<span class="ok">'+T("Weg stimmt ({0} mm).",f(g,2))+'</span>';return;}
  const alt=D.mot.spmm,neu=Math.round(alt*10/g*1000)/1000;
  if(!confirm(T("Gemessen {0} mm statt 10 mm. Schritte pro mm von {1} auf {2} korrigieren und den Test wiederholen?",f(g,2),f(alt,3),f(neu,3))))return;
  if(!await befehl("mp spmm "+neu))return;
  await warteBis(d=>Math.abs(d.mot.spmm-neu)<0.01,3000,T("Schritte pro mm wurden nicht übernommen."));
  try{localStorage.removeItem(AFORM);}catch(e){}
  lokal.wegGefahren=false;
  $("p2t").innerHTML='<span class="warn">'+T("Schritte pro mm korrigiert – bitte erneut 10 mm fahren und messen.")+'</span>';
});
$("pBestaetigen").onclick=()=>ablauf(async()=>{
  if(!await befehl("einr antrieb ok"))return;
  await warteBis(d=>!!(d.cfg.einr&EINR_GEPRUEFT),3000,T("Bestätigung wurde nicht übernommen."));
  await befehl("s");
});
document.querySelectorAll("[data-tipp]").forEach(b=>b.onclick=()=>ablauf(async()=>{await fahren(b.dataset.tipp);}));
function pruefenZeigen(){
  const m=D.mot,sperre=fahrSperre(),geprueft=!!(D.cfg.einr&EINR_GEPRUEFT);
  $("pSperre").hidden=!sperre;$("pSperre").textContent=sperre;
  const frei=!sperre&&$("pSicher").checked&&!beschaeftigt&&!m.lauf&&!D.auftrag&&!offline();
  $("p1").classList.toggle("ok",lokal.richtungOk||geprueft&&!lokal.frage);
  $("p2").classList.toggle("ok",lokal.wegOk||geprueft&&!lokal.wegGefahren);
  $("p3").classList.toggle("ok",geprueft);
  $("pFrage").hidden=!lokal.frage;
  $("pRichtung").disabled=!frei||lokal.frage;
  $("pWeg").disabled=!frei||!lokal.richtungOk;
  $("pWegOk").disabled=!frei||!lokal.wegGefahren;$("pGemessen").disabled=!lokal.wegGefahren;
  $("pBestaetigen").disabled=!frei||!(lokal.richtungOk&&lokal.wegOk)||geprueft;
  $("p3t").innerHTML=geprueft?'<span class="ok">'+T("Antrieb ist geprüft.")+'</span>':"";
  // Tippen erst, wenn die Richtung feststeht (vorher wäre ▼ womöglich ▲)
  $("pTipp").querySelectorAll("[data-tipp]").forEach(b=>b.disabled=!frei||!(lokal.richtungOk||geprueft));
  [$("pOben"),$("pUnten"),$("pNicht")].forEach(b=>b.disabled=beschaeftigt);
}

// ---------- 5 Hub kalibrieren ----------
$("hStart").onclick=()=>ablauf(async()=>{
  const r=zahl("hRueck");
  if(!(r>=0&&r<=45)){$("hRueck").focus();return;}
  if(Math.abs(r-D.mot.kr)>0.004){
    if(!await befehl("mp kalrueck "+r))return;
    await warteBis(d=>Math.abs(d.mot.kr-r)<0.01,3000,T("Rückstellweg wurde nicht übernommen."));
  }
  lokal.hubVersucht=true;
  const g=await fahren("mot kal",240000);
  try{await warteBis(d=>!!d.mot.akt,1500,"");}catch(e){}     // Ergebnis meldet Kern 0 erst nach dem Stillstand
  if(D.mot.akt)await befehl("s");                              // Rückstellweg und Ergebnis speichern
  else meldung(T("Hub-Kalibrierung abgebrochen: {0}",TF(g)),"warn");
});
function hubZeigen(){
  const m=D.mot,sperre=fahrSperre()||(D.cfg.einr&EINR_GEPRUEFT?"":T("Zuerst den Antrieb prüfen (Schritt 5)."));
  $("hText").textContent=T("Der Antrieb fährt langsam ({0} mm/s, höchstens {1} mm) nach unten, bis die Zelle Kraft spürt (Kontakt ab {2} g), drückt {3} Schritte nach (höchstens {4} kg) und fährt zurück. Der Kontaktpunkt wird Weg 0 aller Setzkurven.",
    f(m.vs,2),f(m.hub,1),f(m.kg,0),m.ue,f(m.fmax/1000,1));
  $("hSperre").hidden=!sperre;$("hSperre").textContent=sperre;
  $("hPos").textContent=m.ok?f(m.pos/m.spmm,2):"–";
  $("hKraft").textContent=f(m.last/1000,2);
  $("hZust").textContent=TF(m.z)+(m.stopp&&m.stopp!=="-"?" · "+T("letzter Stopp:")+" "+TF(m.stopp):"");
  const frei=!sperre&&$("hSicher").checked&&!beschaeftigt&&!m.lauf&&!D.auftrag&&!offline();
  $("hStart").disabled=!frei;$("hRueck").disabled=beschaeftigt||!!m.lauf;
  document.querySelectorAll('[data-schritt="5"] [data-tipp]').forEach(b=>b.disabled=!frei);
  let e="";
  if(m.akt)e='<span class="ok">'+T("Kalibriert: Kontakt {0} mm unter dem Start, Endpunkt +{1} Schritte bei {2} kg.",f(m.kt/m.spmm,3),m.ke,f(m.kk/1000,2))+'</span>';
  else if(!lokal.hubVersucht)e="";
  else if(m.stopp==="kein Kontakt im Hub gefunden")e='<span class="warn">'+T("Kein Kontakt innerhalb von {0} mm: Presskopf mit ▼ näher an die Matrize fahren oder den Hub in Schritt 4 vergrößern.",f(m.hub,1))+'</span>';
  else if(m.stopp==="Maximalkraft erreicht")e='<span class="warn">'+T("Maximalkraft vor dem Kontakt: Tara prüfen (Schritt 3), Antrieb mit ▲ entlasten.")+'</span>';
  $("hErg").innerHTML=e;
}

// ---------- 6 Fertig ----------
$("fAbschliessen").onclick=()=>ablauf(async()=>{
  if(!await befehl("einr fertig"))return;
  await warteBis(d=>!!(d.cfg.einr&EINR_FERTIG),3000,T("Noch nicht vollständig – siehe Meldung."));
  await befehl("s");
  ssSchreiben("wz_einr_spaeter","");
});
function fertigZeigen(){
  const z=[];
  for(let i=1;i<6;i++)z.push('<div class="schritt'+(erledigt(i)?" ok":"")+'"><div class="nr">'+(i+1)+'</div><div><b>'+T(SCHRITTE[i])+'</b></div></div>');
  $("fListe").innerHTML=z.join("");
  const fertig=erledigt(6),alle=[2,3,4].every(erledigt)&&D.mot.kal;
  $("fAbschliessen").disabled=beschaeftigt||fertig||!alle||offline();
  $("fErg").innerHTML=fertig?'<span class="ok">'+T("Einrichtung abgeschlossen und gespeichert.")+'</span>':
    alle?"":'<span class="warn">'+T("Es fehlen noch Schritte (oben ohne Haken).")+'</span>';
}

// ---------- Anzeige ----------
function fortschrittZeigen(){
  const el=$("fortschritt");
  if(!el.children.length)SCHRITTE.forEach((n,i)=>{
    const b=document.createElement("button");b.type="button";b.onclick=()=>schrittZeigen(i);
    b.innerHTML='<span class="nr">'+(i+1)+'</span><span></span>';el.appendChild(b);});
  [...el.children].forEach((b,i)=>{b.classList.toggle("aktiv",i===aktiv);b.classList.toggle("ok",erledigt(i));
    b.lastChild.textContent=T(SCHRITTE[i]);b.firstChild.textContent=erledigt(i)?"✓":String(i+1);});
}
function zeigen(){
  const off=offline();
  $("offlineBanner").hidden=!off;document.body.classList.toggle("offline",off);
  $("status").innerHTML=!D||off?'<span class="chip fehler"><span class="punkt aus"></span>'+T("keine Verbindung")+'</span>':
    '<span class="chip gut"><span class="punkt"></span>'+f(D.cfg.rate,0)+' SPS</span>'+(D.mot.alm?'<span class="chip fehler">ALARM</span>':'');
  fortschrittZeigen();
  document.querySelectorAll("[data-weiter]").forEach(b=>b.disabled=!erledigt(aktiv)&&aktiv!==1);
  if(wl){
    $("wNetz").textContent=wl.zug?wl.ssid:T("keins eingestellt");
    $("wZustand").textContent=wl.verb?T("verbunden ({0} dBm)",wl.rssi):T("nicht verbunden");
    $("wAdresse").textContent="http://"+wl.name+".local"+(wl.ip?" · http://"+wl.ip:"");
  }
  if(!D)return;
  const m=D.mot,faehrt=!off&&!!m.lauf;
  $("stoppleiste").hidden=!faehrt;document.body.classList.toggle("faehrt",faehrt);
  if(faehrt)$("stoppText").textContent=TF(m.z)+(m.ok?" · "+f(m.pos/m.spmm,2)+" mm":"")+" · "+f(m.last/1000,2)+" kg";
  if(aktiv===2)waageZeigen();
  if(aktiv===4)pruefenZeigen();
  if(aktiv===5)hubZeigen();
  if(aktiv===6)fertigZeigen();
}
$("pSicher").onchange=zeigen;$("hSicher").onchange=zeigen;

// Start: Schritt aus dem Hash (#s3), sonst der erste nicht erledigte (Sicherheit gilt je Browser-Tab)
(async()=>{
  spracheStart(zeigen);
  abfragen();wlanAbfragen();
  try{await warteBis(()=>true,8000,"");}catch(e){}
  const h=/^#s(\d)$/.exec(location.hash);
  let i=h?+h[1]:0;
  if(!h){i=0;while(i<SCHRITTE.length-1&&erledigt(i))i++;if(i===1)i=2;}
  schrittZeigen(i);
})();
</script>
</body></html>)EINRICHTUNG";
