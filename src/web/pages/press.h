/*
 * press.h - Hauptseite der Weboberfläche (/ und /presse, ohne externe Dateien)
 *
 * Drei Ansichten, umgeschaltet über den Hash (#setzen, #auswertung, #einstellungen; ein Sprungziel wie
 * #bLadedaten öffnet die Ansicht, in der es liegt):
 *   Setzen        - Setzkurve, Ergebnis der letzten Patrone, Bereitschaft (Tara, Hub, Los), START/STOPP,
 *                   Ladedaten kurz, Patronen-Tabelle und Details der Auswahl
 *   Auswertung    - Sortierung, Verteilung, v0-Korrelation, Serien, Trend, Statistik, Ladedaten, Vergleich, Lose
 *   Schießstand   - nur im Begleiter (body.begleiter, companion/README.md): Patrone für Patrone v0, Flieger,
 *                   Bemerkung, Geschwindigkeit je Klasse, Standdaten und Gruppen (Zusatzdaten "stand")
 *   Einstellungen - Einrichtung (/einrichtung), Setzablauf (mp …), Auswertung, Darstellung, WLAN, Entwicklermodus;
 *                   nur im Entwicklermodus (localStorage "wz_entwickler", Klasse .nurEntw): Simulation,
 *                   Waage & Antrieb (/geraet), Protokoll mit Befehlszeile
 * Erster Start: ist die Einrichtung nicht abgeschlossen (/presse/status: einr ohne Bit 2), leitet die Seite auf
 * /einrichtung um (nicht im Entwicklermodus und nicht nach „Später“ im selben Tab, sessionStorage "wz_einr_spaeter").
 * Begriffe der Oberfläche (Wiederladen): Pressung = Patrone, Sitzung = Los, Werkzeug = Matrize,
 * mittlere Plateaukraft = Halsdruck, Einführspitze = Losbrechkraft. Firmware und Formate bleiben unverändert.
 * Farbschema: localStorage "wz_thema" ("" = System, "hell", "dunkel"), Farben in style.h.
 *
 * Ablauf: Matrize tarieren -> Hub kalibrieren -> Los wählen -> Patrone einsetzen -> START.
 * Jede Patrone erscheint als Kurve Kraft über Weg; alle Patronen des Loses liegen
 * übereinander. Klick auf eine Kurve (oder eine Tabellenzeile) zeigt ihre Kennwerte.
 *
 * Auswertung (im Browser, aus den gespeicherten Kurvenpunkten, Einstellungen im localStorage):
 *   Fügekraft ohne Anschlag, Einführspitze, Plateau-Gerade (Steigung, Achsenabschnitt,
 *   Laufruhe = Streuung um die Gerade, Arbeit im Fenster), größter Kraftabfall (Rissverdacht),
 *   Kraft in Wegfenstern ab Kontakt, Trend über die Pressungen, Export als CSV.
 *   Für das Geschosssetzen (Wiederladen): mittlere Kraft im Plateau, Kompression (Kraftanstieg über die
 *   verlängerte Plateau-Gerade am Ende), Kraftabbau beim Halten, Durchbiegung des Rahmens (Nachgiebigkeit).
 *   Sortierung in Klasse A / B / Ausschuss um den Median oder einen Sollwert, Verteilung, Serien,
 *   robuste Statistik (Median, MAD, ES, Cpk), Vergleich zweier Sitzungen (Welch-t- und F-Test),
 *   Chronograph-Import und Korrelation Kennwert ↔ v0.
 *
 * Zusatzdaten je Sitzung (Ladedaten, Sortierung, nächste Hülsennummer, je Pressung Hülse/v0/CBTO/Flieger/
 * Bemerkung) liegen als JSON auf dem Pico: GET/POST /sitzung/zusatz (src/web/press_web.cpp).
 *   Optional ohne Maschinen-Nachgiebigkeit: Weg − d(F) aus der Steifigkeitsprüfung der Messseite (ngAnwenden).
 *
 * Daten: GET /presse/status (4x pro Sekunde), Kurven binär über /sitzung/index und
 * /sitzung/presse. Das Binärformat (PressKopf, 128 Byte) steht in src/batches.h.
 *
 * Rohdaten: Während einer Pressung holt die Seite alle 100 ms jede neue Probe über
 * GET /presse/roh (Format in src/web/press_web.cpp) und legt sie nach dem Speichern
 * in der IndexedDB ab ("roh": alle Proben, "kurve": Mittel je Motorschritt). Ist eine
 * passende Rohkurve vorhanden (gleiche Probenzahl), wird sie statt der Pico-Kurve
 * (<= 1984 Abschnitte) für Auswahl, Auswertung und Rohdaten-CSV benutzt.
 *
 * Sprache: deutsche Texte stehen hier, /sprache.js (language.h) übersetzt sie ins Englische
 * (statischer Text beim Start, Texte aus dem Skript über T(), Firmware-Texte über TF()).
 */
#pragma once

static const char PRESSE_HTML[] = R"PRESSE(<!doctype html>
<html lang="de"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>OpenSmartPress – Setzen</title>
<link rel="stylesheet" href="/stil.css">
<script>try{const t=localStorage.getItem("wz_thema");if(t==="hell"||t==="dunkel")document.documentElement.dataset.thema=t;}catch(e){}</script>
<script src="/sprache.js"></script>
<style>
/* Ansichten Setzen / Auswertung / Einstellungen (Umschalten über den Hash) */
.seite{display:none}
.seite.aktiv{display:block}
.seitenkopf{display:flex;flex-wrap:wrap;gap:12px 20px;align-items:flex-end;justify-content:space-between}
.seitenkopf h1{font-size:28px;font-weight:700;letter-spacing:-.01em}
.seitenkopf .mono{color:var(--text2)}
/* Setzen: Kurve links, Steuerung rechts, auf einen Bildschirm */
.buehne{display:grid;grid-template-columns:minmax(0,1fr) 380px;gap:20px;height:calc(100vh - 64px - 48px);min-height:560px}
.buehne > *{min-height:0}
.buehne .karte{margin-top:0}
.plotkarte{display:flex;flex-direction:column}
.steuer{display:flex;flex-direction:column;gap:16px;overflow:hidden auto;padding-right:2px}
body.faehrt .buehne{height:calc(100vh - 64px - 140px)}
@media (max-width:1100px){.buehne{grid-template-columns:1fr;height:auto;min-height:0}.plotfl{flex:none!important;height:58vh;min-height:320px}}
.plotfl{position:relative;flex:1 1 0;min-height:0;margin-top:10px}
#plot{position:absolute;inset:0;width:100%;height:100%;cursor:crosshair;display:block}
.plotkopfzeile{display:flex;flex-wrap:wrap;gap:12px 24px;align-items:flex-start}
.plotkopfzeile .live{margin-left:auto;display:flex;gap:28px}
.live .gross{font-size:36px;font-weight:700;line-height:1.1;letter-spacing:-.5px}
.live .gross i{font-size:16px;font-style:normal;color:var(--leise);font-weight:500;margin-left:5px}
.werkzeuge{display:flex;flex-wrap:wrap;gap:8px 14px;align-items:center;margin-top:12px;font-size:13px}
.werkzeuge label{font-size:13px}
.werkzeuge select{min-height:34px}
.legende{font-size:12px;margin-top:8px}
.kurz{position:absolute;top:10px;right:14px;min-width:220px;padding:10px 14px;border:1px solid var(--rand);border-radius:12px;
background:var(--menue);backdrop-filter:blur(6px);font-size:13px;cursor:pointer;user-select:none;box-shadow:var(--schatten)}
.kurz .kk{display:flex;justify-content:space-between;gap:10px;font-weight:650}
.kurz .kk > span{font-weight:500;color:var(--leise)}
.kurz dl{display:grid;grid-template-columns:auto auto;gap:2px 14px;margin:6px 0 0}
.kurz dt{color:var(--leise)}
.kurz dd{margin:0;text-align:right}
.kurz.zu dl{display:none}
/* Ergebnis der letzten Patrone */
.ergebnis{background:var(--ergebnis);border-color:transparent}
.urteil{display:flex;gap:14px;align-items:center}
.urteil .kl{flex:none;min-width:64px;height:64px;padding:0 10px;border-radius:12px;display:flex;align-items:center;justify-content:center;
font-size:30px;font-weight:800;line-height:1}
.urteil .kl:not(.A):not(.B):not(.C){background:var(--karte);color:var(--text2)}
.urteil .ut{font-size:14px;min-width:0;color:var(--text2)}
.urteil .ut b{color:var(--text)}
.urteil .ut .sub{margin:4px 0 0;color:var(--text2)}
/* Bereitschaft und START */
.zust{display:flex;justify-content:space-between;gap:10px;font-size:13px;color:var(--leise);margin-bottom:6px}
.zust b{color:var(--text)}
.pruefliste .schritt{grid-template-columns:28px 1fr;padding:10px 0}
.pruefliste .schritt .nr{width:24px;height:24px;font-size:12px}
.pruefliste .schritt.ok .nr{font-size:0}
.pruefliste .schritt b{font-size:14px}
.pruefliste .schritt .knoepfe{margin-top:6px}
.pruefliste .schritt .knoepfe button{min-height:34px;font-size:13px}
.startblock{display:flex;flex-direction:column;gap:12px;margin-top:12px}
.nhzeile{display:flex;align-items:center;gap:12px;font-size:14px;color:var(--text2)}
.nhzeile label{white-space:nowrap}
.nhzeile input{flex:1 1 auto;min-width:0;font-size:17px;font-weight:600}
button.start{min-height:72px;font-size:20px;letter-spacing:.02em;border-radius:12px}
.startblock .stopp{min-height:48px}
#s4t{font-size:13px;color:var(--leise)}
.ladkurz dl{display:grid;grid-template-columns:auto minmax(0,1fr);gap:6px 14px;margin:0;font-size:14px}
.ladkurz dt{color:var(--leise)}
.ladkurz dd{margin:0;font-family:ui-monospace,"Cascadia Mono",Consolas,monospace;font-size:13px;overflow-wrap:anywhere}
/* Raster unter der Bühne */
.pgrid{display:grid;grid-template-columns:minmax(0,1fr) minmax(320px,440px);gap:0 20px}
.pgrid2{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:0 20px}
@media (max-width:1000px){.pgrid,.pgrid2{grid-template-columns:1fr}}
.details{display:grid;grid-template-columns:auto 1fr;gap:4px 14px;margin:0}
.details dt{color:var(--leise)}
.details dd{margin:0;text-align:right}
.details dd i{color:var(--leise);font-style:normal;font-size:12px;margin-left:6px}
.details .gruppe{grid-column:1/-1;color:var(--text);font-size:12px;font-weight:650;letter-spacing:.08em;text-transform:uppercase;
margin-top:10px;padding-bottom:4px;border-bottom:1px solid var(--rand)}
.details dd input:not([type=checkbox]){width:130px;text-align:right;min-height:34px}
#bPressungen .scroll{max-height:560px}
tr.sel td{background:var(--navAktiv)}
tbody tr{cursor:pointer}
tbody tr:hover td{background:var(--bg2)}
td .chip,td button{min-height:32px;padding:0 10px;font-size:13px}
#trend,#hist,#korr{width:100%;height:240px;display:block}
#trend,#korr{cursor:pointer}
#vgl{width:100%;height:260px;display:block}
.balken{height:8px;border-radius:6px;background:var(--bg2);border:1px solid var(--rand);overflow:hidden;margin-top:8px}
.balken > div{height:100%;background:var(--akzent2)}
.form{display:flex;flex-wrap:wrap;gap:8px;align-items:center;margin-top:10px}
.form input[type=text]{flex:1 1 180px;min-width:0}
.klzahl{margin-top:10px}
.ladgitter{display:grid;grid-template-columns:repeat(auto-fill,minmax(220px,1fr));gap:10px 20px;margin-top:12px}
.ladf{display:flex;flex-direction:column;gap:4px;font-size:13px;color:var(--leise)}
.ladf input,.ladf select{width:100%}
#chText{width:100%;margin-top:10px;font-family:ui-monospace,monospace;font-size:12px}
td.unters{color:var(--warn)}
.achsgitter{display:grid;grid-template-columns:auto 96px 90px 90px 110px;gap:8px;align-items:center;margin-top:14px}
.achsgitter b{font-size:12px;font-weight:600;color:var(--leise)}
.achsgitter>span{color:var(--text2);font-size:14px;white-space:nowrap}
.achsgitter input,.achsgitter select{width:100%;min-width:0}
.achsgitter input:disabled{opacity:.45}
#achsOeffnen.angepasst{border-color:var(--akzent2);color:var(--akzent)}
/* Schießstand: nur im Begleiter (body.begleiter), für das Handy */
body:not(.begleiter) .nurBegl{display:none!important}
.stgrid{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);gap:20px;align-items:start}
@media (max-width:900px){.stgrid{grid-template-columns:minmax(0,1fr)}}
.stgrid .karte{margin-top:0}
.stnr{font-size:22px;font-weight:700;color:var(--text)}
#stKurve{width:100%;height:170px;display:block;margin-top:12px}
.stfelder{display:grid;grid-template-columns:auto minmax(0,1fr);gap:10px 12px;align-items:center;margin-top:14px}
.stfelder input{width:100%;min-height:48px;font-size:18px}
#stV{font-size:28px;font-weight:700;text-align:right}
.stflieger{width:100%;min-height:48px;margin-top:10px}
.stflieger[aria-pressed="true"]{background:var(--klC);color:var(--klCText);border-color:var(--klCRand)}
.stnav{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-top:12px}
.stnav button{min-height:56px;font-size:18px}
#stGrTab input{width:100%;min-width:60px}
#stGrTab td{vertical-align:middle}
/* Einstellungen; Entwicklermodus: .nurEntw nur mit body.entw */
body:not(.entw) .nurEntw{display:none!important}
.pgruppen{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:18px 28px}
.pgr .etikett{margin-bottom:10px}
.pfeld{display:grid;grid-template-columns:minmax(0,1fr) 96px 40px;gap:8px 10px;align-items:center}
.pfeld input[type=number]{width:100%}
.pfeld span{color:var(--leise);font-size:13px;white-space:nowrap}
.verweis{display:flex;flex-wrap:wrap;gap:16px;align-items:center;justify-content:space-between}
.verweis p{margin:4px 0 0;color:var(--text2);max-width:640px}
.sitzkurz{display:flex;flex-direction:column;gap:6px;margin-top:10px}
.sitzkurz button{text-align:left;display:flex;justify-content:space-between;gap:12px;min-height:48px}
.sitzkurz button span{color:var(--leise);font-weight:500}
</style></head><body>
<div class="banner offline" id="offlineBanner" role="alert" hidden>Keine Verbindung zum Pico – Befehle sind gesperrt, die Seite verbindet sich von selbst neu.</div>
<div class="banner sim" id="simBanner" hidden>SIMULATION aktiv – die Kraft wird berechnet, nicht gemessen
  <button class="sendet" id="simAus">Simulation beenden</button></div>
<header class="kopf"><div class="innen">
  <a class="marke" href="#setzen"><svg width="30" height="30" viewBox="0 0 28 28" aria-hidden="true"><path d="M7.6 2.5H20.8L26 7.75V25.5H2V8.07zM8.9 6.85L6.55 9.28V21.7H21.5V9.28L19.1 6.85z" fill="currentColor" fill-rule="evenodd"/><path d="M11.9 6.85h4.3v8.45h-4.3zM8.15 18.7h11.8v3h-11.8z" class="rot"/></svg>
    <span>OpenSmart<em>Press</em></span></a>
  <nav class="haupt" aria-label="Hauptnavigation">
    <a class="nurBegl" href="#stand" data-seite="stand">Schießstand</a>
    <a href="#setzen" data-seite="setzen">Setzen</a>
    <a href="#auswertung" data-seite="auswertung">Auswertung</a>
    <a href="#einstellungen" data-seite="einstellungen">Einstellungen</a>
  </nav>
  <div class="rechts">
    <button class="loswahl" id="losKnopf" title="Los wählen oder neu anlegen"><span>Los</span><b id="losName">–</b></button>
    <div class="status" id="status">verbinde …</div>
    <button class="symbol" id="themaKnopf" title="Hell / dunkel" aria-label="Hell / dunkel umschalten"><svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="4" stroke="currentColor" stroke-width="1.8" fill="none"/><path d="M12 2v2M12 20v2M2 12h2M20 12h2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4" stroke="currentColor" stroke-width="1.8" stroke-linecap="round"/></svg></button>
    <div class="sprachwahl" title="Sprache / Language"><button data-l="de">DE</button><button data-l="en">EN</button></div>
    <a class="chip" href="https://github.com/EggCe/OpenSmartPress/blob/main/help.de.md#pressen" data-href-en="https://github.com/EggCe/OpenSmartPress/blob/main/help.md#pressing" target="_blank" rel="noopener">Hilfe</a>
  </div>
</div></header>
<main id="oben">

<!-- ======================= Setzen ======================= -->
<section class="seite" id="seiteSetzen" data-seite="setzen">
<div class="buehne">
  <div class="karte plotkarte">
    <div class="plotkopfzeile">
      <div><h1 class="titel" style="margin:0">Setzkurve</h1>
        <div class="sub" id="maus">Klick: Patrone auswählen · Mausrad: zoomen (Umschalt: nur Weg) · Ziehen: verschieben · Doppelklick: alles</div></div>
      <div class="live">
        <div><div class="etikett">Kraft</div><div class="gross" id="lvKraft">–</div></div>
        <div><div class="etikett">Position</div><div class="gross"><span id="lvPos">–</span><i>mm</i></div></div>
      </div>
    </div>
    <div class="werkzeuge">
      <label>Weg <select id="xmodus"><option value="kontakt">ab Kontakt</option><option value="ende">ab Matrizen-Endpunkt</option></select></label>
      <label>Einheit <select id="einheit"><option value="N">N</option><option value="kg">kg</option><option value="lbs">lbs</option></select></label>
      <label>Zeigen <select id="zeige"><option value="0">alle</option><option value="10">letzte 10</option>
        <option value="25">letzte 25</option><option value="50">letzte 50</option></select></label>
      <label><input type="checkbox" id="abbr"> Abbrüche</label>
      <label><input type="checkbox" id="nurKontakt" checked> ab Kontakt zoomen</label>
      <button id="achsOeffnen" title="Bereich und Raster der Achsen einstellen (Auto oder fest)">Achsen …</button>
    </div>
    <div class="plotfl" id="plotfl"><canvas id="plot"></canvas>
      <div class="kurz" id="kurz" hidden title="Klick: ein-/ausklappen"></div></div>
    <div class="sub legende"><span class="fl" style="background:var(--akzent)"></span>Patronen ·
      <span class="fl" style="background:var(--hell)"></span>Auswahl mit Plateau-Gerade (Halsdruck-Fenster schattiert), ● Setzkraft max., ▲ Losbrechkraft,
      ✕ größter Kraftabfall · <span class="fl" style="background:rgb(var(--wr))"></span>Rissverdacht / laufende Patrone ·
      <span class="fl" style="background:rgb(var(--fr))"></span>Abbruch</div>
  </div>

  <aside class="steuer">
    <div class="karte ergebnis" id="urteil" hidden title="Ergebnis der letzten Patrone nach den Grenzen unter „Sortierung“">
      <div class="urteil"><div class="kl" id="urtKl">–</div><div class="ut"><div id="urtText"></div><div class="sub" id="urtLos"></div></div></div>
    </div>
    <div class="karte">
      <div class="zust"><span id="lvZust">–</span></div>
      <div class="pruefliste">
        <div class="schritt" id="s1"><div class="nr">1</div><div>
          <b>Matrize tariert</b>
          <div class="sub" id="s1t">–</div>
          <div class="knoepfe"><button data-c="t" title="Mittelt etwa 2 s und setzt den Wert als Nullpunkt – Matrize eingesetzt, keine Patrone">Tara</button></div></div></div>
        <div class="schritt" id="s2"><div class="nr">2</div><div>
          <b>Hub kalibriert</b>
          <div class="sub" id="s2t">–</div>
          <div class="knoepfe"><button class="sendet" id="hubKal" title="Fährt langsam auf die Matrize, merkt sich den Endpunkt (Weg 0) und fährt zurück">Hub kalibrieren</button></div></div></div>
        <div class="schritt" id="s3"><div class="nr">3</div><div>
          <b>Los gewählt</b>
          <div class="sub" id="s3t">–</div>
          <div class="knoepfe"><button id="zuSitzungen">Los wählen …</button></div></div></div>
      </div>
      <div class="startblock" id="s4">
        <div class="nhzeile" title="Wird der nächsten gültigen Patrone zugeordnet und danach hochgezählt (z. B. 07 → 08). Leer = keine Hülsennummern.">
          <label for="naechsteHuelse">Nächste Hülse Nr.</label><input type="text" id="naechsteHuelse" maxlength="12" placeholder="leer = aus"></div>
        <button class="primaer start sendet" id="start" disabled>START</button>
        <div id="s4t">–</div>
        <button class="stopp" data-c="x" title="Taste Esc">STOPP</button>
      </div>
    </div>
    <div class="karte ladkurz">
      <div class="plotkopf"><div class="titel">Ladedaten</div><a href="#bLadedaten">Bearbeiten</a></div>
      <dl id="ladKurz"><dt>–</dt><dd></dd></dl>
    </div>
  </aside>
</div>

<div class="pgrid" id="bPressung">
  <div class="karte" id="bPressungen"><div class="titel">Patronen</div><div class="scroll"><table id="tab"></table></div></div>
  <div class="karte">
    <div class="plotkopf"><div class="titel" id="detTitel">Patrone</div><div class="sub" id="detSub"></div></div>
    <dl class="details" id="details"><dt>Noch keine Patrone ausgewählt.</dt><dd></dd></dl>
  </div>
</div>
</section>

<!-- ======================= Auswertung ======================= -->
<section class="seite" id="seiteAuswertung" data-seite="auswertung">
<div class="seitenkopf">
  <div><div class="sub" id="auswSub"></div><h1 id="auswTitel">Auswertung</h1><div class="mono" id="auswLad"></div></div>
  <div class="knoepfe" style="margin:0"><button id="awCsv">Auswertung als CSV</button></div>
</div>

<div class="pgrid2" id="bSortierung">
  <div class="karte">
    <div class="plotkopf"><div class="titel">Sortierung</div><div class="sub zstand"></div></div>
    <div class="awgitter">
      <label for="soKw">Sortieren nach</label><select id="soKw"></select>
      <label for="soModus">Bezug</label><select id="soModus"><option value="rel">Median des Loses</option><option value="abs">fester Sollwert</option></select>
      <label for="soSoll">Sollwert [<span id="soEinh">N</span>]</label><input type="number" id="soSoll" step="any">
      <label for="soA">Klasse A: Abweichung bis ± [%]</label><input type="number" id="soA" min="0" max="50" step="0.1">
      <label for="soB">Klasse B: Abweichung bis ± [%]</label><input type="number" id="soB" min="0" max="50" step="0.1">
      <label for="soTon">Ton bei Ausschuss oder Abbruch</label><input type="checkbox" id="soTon">
    </div>
    <div class="sub" id="soInfo"></div>
    <div class="klzahl" id="soZahl"></div>
    <div class="sub">Die Grenzen gelten für das ganze Los und werden auf dem Pico gespeichert. Rissverdacht zählt immer als Ausschuss.</div>
  </div>
  <div class="karte">
    <div class="plotkopf"><div class="titel">Verteilung</div><div class="sub" id="histSub"></div></div>
    <canvas id="hist"></canvas>
  </div>
</div>

<div class="pgrid2" id="bSerien">
  <div class="karte">
    <div class="plotkopf"><div class="titel">Lohnt das Sortieren?</div>
      <label>Kennwert <select id="korrWert"></select></label></div>
    <div class="leiste"><label>v0 in <select id="vEinheit"><option value="m/s">m/s</option><option value="fps">fps</option></select></label>
      <button id="chronoOeffnen" title="CSV-Datei eines Chronographen einlesen und die Schüsse den Patronen zuordnen">Chronograph importieren …</button></div>
    <div class="sub" id="korrSub"></div>
    <canvas id="korr"></canvas>
  </div>
  <div class="karte">
    <div class="plotkopf"><div class="titel">Serien</div>
      <label>Patronen je Serie <input type="number" id="serieN" min="2" max="100" step="1" style="width:76px"></label></div>
    <div class="sub">Sortierwert je Serie (z. B. 10 oder 20 Schuss eines Durchgangs), mit v0, sobald Geschwindigkeiten eingetragen sind.</div>
    <div class="scroll" id="serien"></div>
  </div>
</div>

<div class="karte" id="bTrend">
  <div class="plotkopf"><div class="titel">Trend über die Patronen</div>
    <label>Kennwert <select id="trendWert"></select></label></div>
  <div class="sub" id="trendSub">Mittelwert (Linie) und ±3σ (gestrichelt) der gültigen Patronen · Klick: Patrone auswählen</div>
  <canvas id="trend"></canvas>
</div>

<div class="karte" id="bStatistik"><div class="titel">Statistik des Loses</div><div class="sub" id="statSub"></div><div class="scroll" id="stat"></div></div>

<div class="karte" id="bLadedaten">
  <div class="plotkopf"><div class="titel">Ladedaten des Loses</div><div class="sub zstand"></div></div>
  <div class="sub">Gehören zum aktiven Los, werden auf dem Pico gespeichert und stehen im JSON-Export und in „Auswertung als CSV“.</div>
  <div class="sub warn" id="ladWarn"></div>
  <div class="ladgitter" id="ladGitter"></div>
</div>

<div class="karte" id="bVergleich">
  <div class="plotkopf"><div class="titel">Lose vergleichen</div><div class="sub" id="vglSub"></div></div>
  <div class="form"><label>Aktives Los vergleichen mit <select id="vglSitz"></select></label><button id="vglLaden">Laden</button></div>
  <div class="pgrid2" style="margin-top:12px">
    <div><canvas id="vgl"></canvas><div class="sub legende" id="vglLeg"></div></div>
    <div class="scroll" id="vglTab"></div>
  </div>
  <div class="scroll" id="vglLad"></div>
</div>

<div class="karte" id="sitzungen">
  <div class="plotkopf"><div class="titel">Lose</div><div class="sub" id="speicher"></div></div>
  <div class="balken"><div id="speicherBalken" style="width:0"></div></div>
  <div class="form">
    <input type="text" id="neuName" maxlength="47" placeholder="Name des neuen Loses, z. B. .308 Win 175 gr / 2026-11-26">
    <input type="text" id="neuNotiz" maxlength="95" placeholder="Notiz (optional)">
    <button class="primaer sendet" id="neu">Neues Los anlegen</button>
    <button class="sendet" id="schliessen">Aktives Los schließen</button>
    <button class="sendet" id="importieren" title="Ein gesichertes Los (.wza) wieder auf den Pico laden">Los-Archiv importieren …</button>
    <input type="file" id="importDatei" accept=".wza" hidden>
    <button class="sendet" id="zImportieren" title="Notizen, v0 und Bemerkungen vom Schießstand (Datei des Begleiters) in ihr Los übernehmen">Zusatzdaten importieren …</button>
    <input type="file" id="zImportDatei" accept=".json,application/json" hidden>
  </div>
  <div class="sub">Speicher voll? Ein Los mit „Archiv“ verlustfrei auf dem PC sichern, dann löschen – später per Import zurückholen.</div>
  <div class="scroll"><table id="liste"></table></div>
</div>
</section>

<!-- ======================= Schießstand (nur im Begleiter) ======================= -->
<section class="seite nurBegl" id="seiteStand" data-seite="stand">
<div class="stgrid">
  <div class="karte" id="stPatrone">
    <div class="urteil"><div class="kl" id="stKl">–</div>
      <div class="ut"><div class="etikett" id="stPos">–</div><div class="stnr" id="stNr">–</div><div id="stWert"></div></div></div>
    <canvas id="stKurve"></canvas>
    <div class="stfelder">
      <label for="stV" id="stVl">v0</label><input id="stV" data-f="v" inputmode="decimal" autocomplete="off" enterkeyhint="next">
      <label for="stB">Bemerkung</label><input id="stB" data-f="b" maxlength="60" autocomplete="off">
    </div>
    <button class="stflieger" id="stF" aria-pressed="false" title="Schuss lag im Ziel abseits der Gruppe">Flieger</button>
    <div class="stnav"><button id="stZurueck">◀ Zurück</button><button class="primaer" id="stWeiter">Weiter ▶</button></div>
    <div class="leiste" style="margin-top:12px">
      <label>Reihenfolge <select id="stOrdnung"><option value="nr">Patronen-Nr.</option><option value="h">Hülsen-Nr.</option>
        <option value="kl">Klasse (A zuerst)</option></select></label>
      <label><input type="checkbox" id="stOffen"> nur ohne v0</label>
    </div>
  </div>
  <div>
    <div class="karte" id="stSerie">
      <div class="plotkopf"><div class="titel">Geschwindigkeit</div><div class="sub zstand"></div></div>
      <div class="scroll" id="stZahlen"></div>
      <div class="knoepfe"><button id="stChrono" title="CSV-Datei eines Chronographen einlesen und die Schüsse den Patronen zuordnen">Chronograph importieren …</button></div>
    </div>
    <div class="karte" id="stDaten">
      <div class="titel">Schießstand</div>
      <div class="ladgitter">
        <label class="ladf">Datum<input type="date" data-s="datum"></label>
        <label class="ladf">Ort<input type="text" data-s="ort" maxlength="40"></label>
        <label class="ladf">Waffe<input type="text" data-s="waffe" maxlength="40"></label>
        <label class="ladf">Entfernung [m]<input type="number" data-s="dist" min="0" step="1" inputmode="decimal"></label>
        <label class="ladf">Temperatur [°C]<input type="number" data-s="temp" step="0.5" inputmode="decimal"></label>
        <label class="ladf">Luftdruck [hPa]<input type="number" data-s="druck" step="1" inputmode="decimal"></label>
        <label class="ladf">Wind<input type="text" data-s="wind" maxlength="30" placeholder="z. B. 3 m/s von 9 Uhr"></label>
        <label class="ladf">Notiz<input type="text" data-s="notiz" maxlength="120"></label>
      </div>
    </div>
    <div class="karte" id="stGruppen">
      <div class="titel">Gruppen</div>
      <div class="sub">Patronen je Gruppe als Liste, z. B. 1-5 oder 6,7,9. Streukreis = größter Abstand zweier Treffer (Mitte zu Mitte).</div>
      <div class="scroll"><table id="stGrTab"></table></div>
      <div class="knoepfe"><button id="stGrNeu">Gruppe hinzufügen</button></div>
    </div>
  </div>
</div>
</section>

<!-- ======================= Einstellungen ======================= -->
<section class="seite" id="seiteEinstellungen" data-seite="einstellungen">
<div class="seitenkopf"><h1>Einstellungen</h1></div>

<div class="karte verweis" id="bEinrichtung">
  <div><div class="titel" style="margin:0">Einrichtung</div>
    <p>Der Assistent führt Schritt für Schritt durch WLAN, Waage kalibrieren, Antrieb einstellen und prüfen sowie Hub
      kalibrieren – mit Sicherheitsabfragen vor jeder Fahrt.</p><div class="sub" id="einrStand"></div></div>
  <div class="knoepfe" style="margin:0"><a class="knopf nurEntw" href="/geraet">Waage &amp; Antrieb</a><a class="knopf primaer" href="/einrichtung">Einrichtung starten</a></div>
</div>

<div class="karte" id="bParameter">
  <div class="titel">Setzablauf</div>
  <div class="pgruppen">
    <div class="pgr"><div class="etikett">Weg über dem Endpunkt</div>
      <div class="pfeld">
        <label for="pAnfahrt" title="Ab so vielen mm über dem Endpunkt der Setzmatrize wird mit Setzgeschwindigkeit gefahren – knapp über der Geschossspitze wählen">Setzen ab</label>
        <input type="number" id="pAnfahrt" min="0" max="45" step="0.1"><span>mm</span>
        <label for="pKalRueck" title="Nach dem Hub-Kalibrieren so weit über den Endpunkt zurückfahren – dort liegt dann die Startposition (höchstens der nutzbare Hub). 0 = zurück zur Position vor dem Kalibrieren">Rückstellweg nach Kalibrieren</label>
        <input type="number" id="pKalRueck" min="0" max="45" step="0.5"><span>mm</span>
        <label for="pNachg" title="Der Rahmen federt unter der Setzkraft zurück. Mit diesem Wert fährt der Presskopf um Nachgiebigkeit × (Setzkraft − Kraft beim Kalibrieren) tiefer, damit jede Patrone bis zum Endpunkt der Matrize gesetzt wird; ein Anschlag der Matrize beendet das Setzen. Wert aus der Steifigkeitsprüfung. 0 = aus">Nachgiebigkeitsausgleich</label>
        <input type="number" id="pNachg" min="0" max="50" step="0.001"><span>µm/N</span>
      </div></div>
    <div class="pgr"><div class="etikett">Geschwindigkeit</div>
      <div class="pfeld">
        <label for="pVanfahrt" title="Von der Startposition bis „Setzen ab“">Eilgang zur Patrone</label>
        <input type="number" id="pVanfahrt" min="0.1" max="50" step="0.1"><span>mm/s</span>
        <label for="pVpress" title="Von „Setzen ab“ bis zum kalibrierten Endpunkt (Aufzeichnung)">Setzgeschwindigkeit</label>
        <input type="number" id="pVpress" min="0.01" max="20" step="0.01"><span>mm/s</span>
        <label for="pVrueck" title="Nach dem Setzen zurück zur Startposition">Rückfahrt</label>
        <input type="number" id="pVrueck" min="0.1" max="50" step="0.1"><span>mm/s</span>
      </div></div>
    <div class="pgr"><div class="etikett">Kraft und Zeit</div>
      <div class="pfeld">
        <label for="pKontakt" title="Laständerung, ab der beim Kalibrieren und Setzen ein Kontakt erkannt wird">Kontakt ab</label>
        <input type="number" id="pKontakt" min="0" step="any"><span class="fe">N</span>
        <label for="pFmax" title="Bei dieser Kraft hält der Motor sofort an (Setzen, Kalibrierung, Fahrt). Höchstens Nennlast.">Maximalkraft</label>
        <input type="number" id="pFmax" min="0" step="any"><span class="fe">N</span>
        <label for="pHalt" title="So lange bleibt der Presskopf am Endpunkt stehen (wird mit aufgezeichnet)">Haltezeit</label>
        <input type="number" id="pHalt" min="0" max="60000" step="100"><span>ms</span>
      </div></div>
  </div>
  <div class="knoepfe"><button class="sendet" id="pSetzen" disabled title="Geänderte Werte an den Pico senden (Taste Enter)">Übernehmen</button>
    <button id="pVerwerfen" disabled title="Geänderte Werte zurücksetzen">Verwerfen</button>
    <button class="primaer sendet" id="pSpeichern" title="Geänderte Werte übernehmen und alle Einstellungen dauerhaft speichern (Befehl s)">Im Flash speichern</button></div>
  <div class="sub" id="pInfo">&nbsp;</div>
</div>

<div class="raster2">
<div class="karte" id="bAuswertung">
  <div class="titel">Auswertung</div>
  <div class="awgitter">
    <label>Halsdruck-Fenster von [% der Setztiefe]</label><input type="number" id="awVon" min="0" max="95" step="5">
    <label>Halsdruck-Fenster bis [% der Setztiefe]</label><input type="number" id="awBis" min="5" max="100" step="5">
    <label>Anschlag ausschließen [mm vor Endpunkt]</label><input type="number" id="awEnde" min="0" max="5" step="0.05">
    <label>Wegfenster [mm ab Kontakt, mit ; getrennt]</label><input type="text" id="awFenster" style="width:130px">
    <label>Rissverdacht ab Kraftabfall [%]</label><input type="number" id="awAbfall" min="0.5" max="50" step="0.5">
    <label>… innerhalb von [mm]</label><input type="number" id="awStrecke" min="0.01" max="1" step="0.01">
    <label title="Pulverkompression: die Kraft steigt nach dem Halsdruck-Fenster bis zum Ende um mehr als diesen Anteil über die verlängerte Plateau-Gerade">Kompression ab Anstieg über die Plateau-Gerade [%]</label><input type="number" id="awKomp" min="1" max="100" step="1">
    <label title="Wie weit Rahmen, Matrize und Wägezelle je Newton nachgeben. Messen: ohne Patrone gegen einen starren Block pressen, Nachgiebigkeit = 1000 / Plateau-Steigung [N/mm]. 0 = aus">Nachgiebigkeit Rahmen [µm/N] (0 = aus)</label><input type="number" id="awNachg" min="0" max="50" step="0.001">
    <label for="ngAn" title="Vom Weg die Verformung von Rahmen, Spindel, Matrize und Wägezelle abziehen (Weg minus Durchbiegung bei der gemessenen Kraft) – Kurven und Wege zeigen dann nur die Patrone">Nachgiebigkeit abziehen</label><input type="checkbox" id="ngAn">
  </div>
  <div class="sub" id="ngInfo"></div>
  <div class="knoepfe"><button id="awStandard">Standardwerte</button>
    <button id="ngLaden" title="CSV der Steifigkeitsprüfung (Waage &amp; Antrieb → Steifigkeit prüfen …) laden">Steifigkeits-CSV laden …</button>
    <input type="file" id="ngDatei" accept=".csv,text/csv" hidden></div>
  <div class="sub">Setztiefe = Kontakt bis Endpunkt minus Anschlag. Die Einstellungen gelten für alle Patronen und werden in diesem Browser gespeichert.</div>
</div>

<div>
<div class="karte" id="bDarstellung">
  <div class="titel">Darstellung</div>
  <div class="awgitter">
    <label>Farbschema</label><div class="themawahl" id="themawahl"><button data-t="">System</button><button data-t="hell">Hell</button><button data-t="dunkel">Dunkel</button></div>
    <label>Sprache</label><div class="sprachwahl"><button data-l="de">DE</button><button data-l="en">EN</button></div>
    <label for="einheitE" title="Einheit der Kräfte in Setzkurve, Kennwerten, Trend und CSV-Export">Krafteinheit</label>
    <div><select id="einheitE"><option value="N">N</option><option value="kg">kg</option><option value="lbs">lbs</option></select></div>
  </div>
  <div class="sub">Gilt für diesen Browser.</div>
</div>

<div class="karte nurEntw" id="bSimulation">
  <div class="titel">Simulation</div>
  <div class="leiste">
    <label title="Ohne Motor: die Kraft wird aus der Position berechnet"><input type="checkbox" id="sim"> Simulation ohne Motor</label>
    <button id="simOeffnen" title="Geschwindigkeit, Weg, Kraft, Matrizenabstand der Simulation">Parameter …</button>
  </div>
  <div class="sub">Zum Üben ohne Motor. Gespeicherte Patronen werden als simuliert markiert; nach einem Neustart ist die Simulation aus.</div>
</div>

<div class="karte verweis" id="bWlan">
  <div><div class="titel" style="margin:0">WLAN</div><p>Netz, Passwort und Gerätename.</p></div>
  <a class="knopf" href="/wlan">WLAN einstellen</a>
</div>

<div class="karte" id="bFirmware">
  <div class="titel">Firmware</div>
  <div>Installiert: <b id="fwStand">–</b></div>
  <div class="sub">Neue Versionen gibt es als UF2-Datei unter
    <a href="https://github.com/EggCe/OpenSmartPress/releases" target="_blank" rel="noopener">GitHub-Releases</a>.
    Aufspielen per USB mit gedrückter BOOTSEL-Taste, siehe
    <a href="https://github.com/EggCe/OpenSmartPress/blob/main/help.de.md#firmware-aktualisieren" data-href-en="https://github.com/EggCe/OpenSmartPress/blob/main/help.md#updating-the-firmware" target="_blank" rel="noopener">Hilfe</a>.</div>
</div>

<div class="karte" id="bEntwickler">
  <div class="titel">Entwicklermodus</div>
  <label><input type="checkbox" id="entw"> Entwicklermodus</label>
  <div class="sub">Zeigt zusätzlich Simulation, die Seite Waage &amp; Antrieb (Live-Waage, Rauschtests, Tippbetrieb,
    Steifigkeit) und das Protokoll mit Befehlszeile. Gilt für diesen Browser.</div>
</div>
</div>
</div>

<div class="karte nurEntw" id="bProtokoll">
  <div class="titel">Protokoll</div>
  <pre id="log"></pre>
  <div style="display:flex;gap:8px;margin-top:10px">
    <input type="text" id="befehl" style="flex:1;min-width:0" placeholder="Befehl, z. B. mp · sit · pr">
    <button id="senden">Senden</button>
  </div>
</div>
</section>

<dialog id="simDlg">
  <div class="titel">Simulation</div>
  <div class="sub">Kraftmodell ohne Motor: virtuelle Matrize, je Patrone eine zufällige Spitzenkraft zwischen „von“ und „bis“.
    Die Werte gelten bis zum Neustart des Pico; dieser Browser merkt sie sich und schickt sie beim Einschalten der Simulation wieder.</div>
  <div class="awgitter" style="margin-top:14px">
    <label>Setzgeschwindigkeit [mm/s]</label><input type="number" id="sVpress" min="0.01" max="20" step="0.05">
    <label>Matrizenabstand (Hub bis zur Matrize) [mm]</label><input type="number" id="sWerkzeug" min="1" max="45" step="0.5">
    <label>Setzweg (Geschoss) [mm]</label><input type="number" id="sWeg" min="0.1" max="45" step="0.1">
    <label>Spitzenkraft von [kg]</label><input type="number" id="sFmin" min="0.1" max="50" step="0.5">
    <label>Spitzenkraft bis [kg]</label><input type="number" id="sFmax" min="0.1" max="50" step="0.5">
    <label>Rauschen ± [g]</label><input type="number" id="sRauschen" min="0" max="2000" step="5">
    <label>Rissquote [% der Patronen]</label><input type="number" id="sRiss" min="0" max="100" step="1">
    <label>Losbrechspitze [% der Spitzenkraft]</label><input type="number" id="sSpitze" min="0" max="50" step="1">
  </div>
  <div class="sub" id="simInfo" style="margin-top:10px"></div>
  <div class="knoepfe"><button class="primaer" id="simSetzen">Übernehmen</button>
    <button id="simStandard">Standardwerte</button><button id="simZu">Schließen</button></div>
  <div class="sub">Ein geänderter Matrizenabstand setzt die virtuelle Matrize neu: danach Hub kalibrieren.
    „Setzen ab“ und Haltezeit stehen unter „Setzablauf“.</div>
</dialog>
<dialog id="achsDlg">
  <div class="titel">Achsen</div>
  <div class="sub">Auto passt den Bereich an die gezeigten Kurven an, Fest nutzt „von“ und „bis“. Das Raster ist der
    Abstand der Gitterlinien. Änderungen wirken sofort; dieser Browser merkt sie sich.</div>
  <div class="achsgitter">
    <span></span><b>Bereich</b><b>von</b><b>bis</b><b>Raster</b>
    <span>Weg [mm]</span>
    <select id="axModus"><option value="auto">Auto</option><option value="fest">Fest</option></select>
    <input type="text" inputmode="decimal" id="axVon"><input type="text" inputmode="decimal" id="axBis">
    <select id="axRaster"></select>
    <span>Kraft [<span class="fe">N</span>]</span>
    <select id="ayModus"><option value="auto">Auto</option><option value="fest">Fest</option></select>
    <input type="text" inputmode="decimal" id="ayVon"><input type="text" inputmode="decimal" id="ayBis">
    <select id="ayRaster"></select>
  </div>
  <div class="sub" id="achsInfo">&nbsp;</div>
  <div class="knoepfe"><button id="achsAuto">Alles auf Auto</button>
    <button class="primaer" id="achsZu">Schließen</button></div>
  <div class="sub">Der feste Wegbereich gilt je Wegbezug (ab Kontakt / ab Matrizen-Endpunkt). Mausrad und Ziehen zoomen
    weiterhin, ein Doppelklick kehrt zu diesen Einstellungen zurück.</div>
</dialog>
<dialog id="sitzDlg">
  <div class="titel">Los wählen</div>
  <div class="sub">Jede Patrone wird sofort im aktiven Los gespeichert.</div>
  <div class="form">
    <input type="text" id="dlgName" maxlength="47" placeholder="Name des neuen Loses">
    <input type="text" id="dlgNotiz" maxlength="95" placeholder="Notiz (optional)">
    <button class="primaer sendet" id="dlgNeu">Neu anlegen</button>
  </div>
  <div class="sub" style="margin-top:14px">… oder ein vorhandenes öffnen:</div>
  <div class="sitzkurz" id="dlgListe"></div>
  <div class="knoepfe"><button id="dlgAlle">Alle Lose verwalten</button><button id="dlgZu">Schließen</button></div>
</dialog>
<dialog id="chronoDlg">
  <div class="titel">Chronograph importieren</div>
  <div class="sub">CSV-Datei des Chronographen wählen (z. B. Garmin Xero, LabRadar) oder den Text einfügen. Die Schüsse
    werden der Reihe nach den gültigen Patronen zugeordnet – also in der Reihenfolge schießen, in der gesetzt wurde.
    Eine Zeile ohne Geschwindigkeit überspringt eine Patrone.</div>
  <div class="form"><input type="file" id="chDatei" accept=".csv,.txt,text/csv,text/plain"></div>
  <textarea id="chText" rows="6" placeholder="… oder CSV-Text hier einfügen"></textarea>
  <div class="awgitter" style="margin-top:10px">
    <label for="chSpalte">Spalte mit der Geschwindigkeit</label><select id="chSpalte"></select>
    <label for="chEinheit">Einheit in der Datei</label><select id="chEinheit"><option value="m/s">m/s</option><option value="fps">fps</option></select>
    <label for="chAb">Erster Schuss gehört zu Patrone Nr.</label><input type="number" id="chAb" min="1" step="1">
    <label for="chUeber">Vorhandene Werte überschreiben</label><input type="checkbox" id="chUeber" checked>
  </div>
  <div class="sub" id="chInfo">&nbsp;</div>
  <div class="knoepfe"><button class="primaer" id="chOk" disabled>Übernehmen</button><button id="chZu">Abbrechen</button></div>
</dialog>
<dialog id="umbDlg">
  <div class="titel">Los umbenennen</div>
  <div class="awgitter" style="margin-top:10px">
    <label for="umbName">Name</label><input type="text" id="umbName" maxlength="47">
    <label for="umbNotiz">Notiz</label><input type="text" id="umbNotiz" maxlength="95">
  </div>
  <div class="knoepfe"><button class="primaer sendet" id="umbOk">Speichern</button><button id="umbZu">Abbrechen</button></div>
</dialog>
<dialog id="ziDlg">
  <div class="titel">Zusatzdaten importieren</div>
  <div class="sub" id="ziSub"></div>
  <div class="scroll" id="ziKonflikte"></div>
  <div id="ziWahl" style="margin-top:10px">
    <div class="sub">Bei Konflikten (auf dem Pico und in der Datei verschieden geändert):</div>
    <label><input type="radio" name="ziWahl" id="ziDatei" checked> Werte aus der Datei übernehmen</label><br>
    <label><input type="radio" name="ziWahl" id="ziPico"> Werte des Pico behalten</label>
  </div>
  <div class="knoepfe"><button class="primaer sendet" id="ziOk">Übernehmen</button><button id="ziZu">Abbrechen</button></div>
</dialog>
</main>
<div class="stoppleiste" id="stoppleiste" hidden><span id="stoppText">Antrieb fährt</span>
  <button class="stopp" data-c="x" title="Taste Esc">STOPP</button></div>
<div class="meldungen" id="meldungen" role="status" aria-live="polite"></div>
<script>
"use strict";
const $=id=>document.getElementById(id);
const STUFE=0.02;
const GRUND=["-","Endpunkt erreicht","Kontakt","Maximalkraft","Alarm vom Treiber","STOPP-Taster","Stopp-Befehl","keine Messwerte","kein Kontakt","Sensorfehler","Anschlag der Matrize"];
const STATUS=["abgeschlossen","Abbruch","Kraft im Eilgang"];
const PRESS_GELOESCHT=3;                                      // Grabstein im Index (src/batches.h)   // 0 = ohne Abbruch beendet (keine Gut/Schlecht-Aussage)
let S=null,online=false,ln=null,logRest="",offlineSeit=Date.now();
let sitId=-1,sitN=0,ladeNr=0,holt=false,sitName="";
let pressen=new Map();               // nr -> {k,x,y,a}  (a = Auswertung)
let auswahl=0,versteckt=new Set();
let live={id:-1,n:0,s:0,d:0,y:[],lauf:0};
let ansicht=null,geo=null,tgeo=null,neuZeichnen=true;
let roh={id:-1,n:0,luecke:false,teile:[],fertig:false,ende:false},rohHolt=false;

const fmt=(v,d)=>(v===null||v===undefined||!isFinite(v))?"–":v.toLocaleString(LOC(),{minimumFractionDigits:Math.max(0,d),maximumFractionDigits:Math.max(0,d)});
const zeitText=z=>z?new Date(z*1000).toLocaleString(LOC(),{dateStyle:"short",timeStyle:"medium"}):"–";
// CSV für Excel: Deutsch mit ; und Dezimalkomma, Englisch mit , und Dezimalpunkt
const csvSep=()=>SPR==="en"?",":";";
const csvZ=(v,d)=>isFinite(v)?(s=>SPR==="en"?s:s.replace(".",","))(Number(v).toFixed(Math.max(0,d))):"";
const csvZeile=a=>a.map(v=>{v=String(v);return v.includes(csvSep())||/["\r\n]/.test(v)?'"'+v.replace(/"/g,'""')+'"':v;}).join(csvSep());
const esc=s=>String(s).replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;","\"":"&quot;"}[c]));
const lsLesen=(k,s)=>{try{const v=localStorage.getItem(k);return v===null?s:JSON.parse(v);}catch(e){return s;}};
const lsSchreiben=(k,v)=>{try{localStorage.setItem(k,JSON.stringify(v));}catch(e){}};

// ---------- Krafteinheit: gespeichert und übertragen wird in N ----------
const EINHEITEN={N:{f:1,d:1,n:"N"},kg:{f:1/9.80665,d:2,n:"kg"},lbs:{f:1/4.4482216152605,d:1,n:"lbs"}};
let E=EINHEITEN[lsLesen("wz_einheit2","N")]||EINHEITEN.N;
$("einheit").value=E.n;
const kr=vN=>(vN===null||vN===undefined)?NaN:vN*E.f;                  // N -> Anzeigeeinheit
const fk=(vN,mehr)=>fmt(kr(vN),E.d+(mehr||0))+" "+E.n;                 // formatierte Kraft mit Einheit
$("xmodus").value=lsLesen("wz_xmodus","kontakt");

// ---------- Auswertungs-Einstellungen ----------
const AW_STANDARD={von:20,bis:80,ende:0.2,fenster:"1;2;3;4",abfall:5,strecke:0.05,komp:5,nachg:0};
let AW=Object.assign({},AW_STANDARD,lsLesen("wz_auswertung",{}));
const AWFELD={awVon:"von",awBis:"bis",awEnde:"ende",awFenster:"fenster",awAbfall:"abfall",awStrecke:"strecke",awKomp:"komp",awNachg:"nachg"};
function awZeigen(){for(const [id,k] of Object.entries(AWFELD))$(id).value=AW[k];}
function fensterListe(){
  return String(AW.fenster).split(/[;\s]+/).map(v=>parseFloat(v.replace(",","."))).filter(v=>isFinite(v)&&v>=0).slice(0,8);
}
function awUebernehmen(){
  for(const [id,k] of Object.entries(AWFELD)){
    const el=$(id);
    if(k==="fenster"){AW[k]=el.value;continue;}
    const v=parseFloat(String(el.value).replace(",","."));
    if(isFinite(v))AW[k]=v;
  }
  if(!(AW.bis>AW.von)){AW.von=AW_STANDARD.von;AW.bis=AW_STANDARD.bis;}
  lsSchreiben("wz_auswertung",AW);
  allesAuswerten();
}
for(const id of Object.keys(AWFELD))$(id).onchange=awUebernehmen;
$("awStandard").onclick=()=>{AW=Object.assign({},AW_STANDARD);awZeigen();awUebernehmen();};
awZeigen();

const zahl=s=>parseFloat(String(s).replace(",","."));
const zahlEin=(v,d)=>isFinite(v)?Number(v).toLocaleString(LOC(),{useGrouping:false,maximumFractionDigits:d}):"";   // Wert für ein Eingabefeld
function median(v){const s=Float64Array.from(v).sort(),n=s.length;return n?(n%2?s[(n-1)/2]:(s[n/2-1]+s[n/2])/2):NaN;}
const endlich=v=>v!==undefined&&v!==null&&isFinite(v);
const FPS_PRO_MS=3.280839895;

// ---------- Zusatzdaten der Sitzung (Pico: /s/<id>/zusatz.json, GET/POST /sitzung/zusatz) ----------
// lad: Ladedaten · sort: Sortierung · nh: nächste Hülsennummer · ve: Anzeigeeinheit v0 ·
// p: je Pressungsnummer {h Hülse, v v0 [m/s], c CBTO gemessen [mm], f Flieger, b Bemerkung}
const ZUSATZ_MAX=16000;                                       // Pico: SITZUNG_ZUSATZ_MAX = 16384
const SORT_STANDARD={kw:"pmittel",modus:"rel",soll:null,a:1.5,b:3};
function zusatzLeer(){return {v:1,lad:{},sort:Object.assign({},SORT_STANDARD),nh:"",ve:"m/s",p:{}};}
function zusatzUebernehmen(o){
  const z=zusatzLeer();
  if(o&&typeof o==="object"){
    if(o.lad&&typeof o.lad==="object")z.lad=o.lad;
    if(o.sort&&typeof o.sort==="object")Object.assign(z.sort,o.sort);
    if(typeof o.nh==="string")z.nh=o.nh;
    if(o.ve==="fps")z.ve="fps";
    if(o.p&&typeof o.p==="object")z.p=o.p;
    for(const k of Object.keys(o))if(!(k in z))z[k]=o[k];      // unbekannte Schlüssel (z. B. vom Begleiter) erhalten
  }
  return z;
}
let Z=zusatzLeer(),zSit=0,zTimer=null,zOffen=false;
const zp=nr=>Z.p[nr]||{};
async function zusatzLaden(id){
  if(zOffen&&zSit&&zSit!==id)await zSenden();               // Änderungen der alten Sitzung noch speichern
  zSit=id;Z=zusatzLeer();zOffen=false;clearTimeout(zTimer);
  if(id){
    try{const r=await fetch("/sitzung/zusatz?id="+id,{cache:"no-store"});
      if(r.ok&&zSit===id)Z=zusatzUebernehmen(await r.json());}catch(e){}
  }
  if(zSit!==id)return;
  zStand();ladZeigen();nhZeigen();trendAuswahl();anzeigenAktualisieren();
}
function zSpeichern(){zOffen=true;clearTimeout(zTimer);zTimer=setTimeout(zSenden,700);zStand();}
async function zSenden(){
  clearTimeout(zTimer);
  if(!zSit||!zOffen)return;
  const sit=zSit,text=JSON.stringify(Z),bytes=new TextEncoder().encode(text).length;
  if(bytes>ZUSATZ_MAX){meldung(T("Zusatzdaten zu groß ({0} Byte, höchstens {1}) – Bemerkungen kürzen oder ein neues Los anlegen.",bytes,ZUSATZ_MAX),"fehler");return;}
  if(S&&(S.bes||S.pr.lauf)){zTimer=setTimeout(zSenden,1500);return;}   // der Pico speichert nur im Stillstand
  try{
    const r=await fetch("/sitzung/zusatz?id="+sit,{method:"POST",headers:{"X-Waegezelle":"1","Content-Type":"text/plain;charset=utf-8"},body:text});
    if(zSit!==sit)return;
    if(r.ok){if(JSON.stringify(Z)===text)zOffen=false;else zTimer=setTimeout(zSenden,300);}
    else zTimer=setTimeout(zSenden,r.status===409?1500:5000);
  }catch(e){if(zSit===sit)zTimer=setTimeout(zSenden,3000);}
  zStand();
}
function zStand(){
  const t=!zSit?"":zOffen?T("noch nicht gespeichert …"):window.BEGLEITER?T("im Begleiter gespeichert"):T("auf dem Pico gespeichert");
  document.querySelectorAll(".zstand").forEach(e=>{e.textContent=t;e.classList.toggle("warn",zOffen);});
}
// Ladedaten: [Schlüssel, Beschriftung, Typ, Platzhalter]
function ladFelder(){return [
  ["kaliber",T("Kaliber"),"text",T("z. B. 6.5x47 Lapua")],["geschoss",T("Geschoss"),"text",T("Hersteller, Gewicht, Typ")],
  ["gLos",T("Geschoss-Charge"),"text",""],["huelse",T("Hülse"),"text",T("Hersteller")],["hLos",T("Hülsen-Charge"),"text",""],
  ["brennungen",T("Anzahl Brennungen"),"number",""],["gegluet",T("Geglüht seit dem letzten Schuss"),"janein",""],
  ["buchse",T("Halsbuchse / Expanderdorn"),"text",T("z. B. .289")],["matrize",T("Setzmatrize"),"text",""],
  ["cbto",T("CBTO Soll [mm]"),"text",""],["pulver",T("Pulver"),"text",""],["ladung",T("Ladung"),"text",T("z. B. 38,5 gr")],
  ["zuender",T("Zündhütchen"),"text",""],["kalibriert",T("Hülsen kalibriert am"),"date",""],
  ["los",T("Losgröße [Patronen]"),"number",""],["bem",T("Bemerkung"),"text",""]];}
function ladAufbauen(){
  $("ladGitter").innerHTML=ladFelder().map(([k,l,t,ph])=>'<div class="ladf"><label for="lad_'+k+'">'+esc(l)+'</label>'+
    (t==="janein"?'<select id="lad_'+k+'"><option value="">–</option><option value="ja">'+T("ja")+'</option><option value="nein">'+T("nein")+'</option></select>':
    '<input id="lad_'+k+'" type="'+(t==="number"?"number":t==="date"?"date":"text")+'"'+(t==="number"?' min="0" step="1"':' maxlength="60"')+
    (ph?' placeholder="'+esc(ph)+'"':'')+'>')+'</div>').join("");
  for(const [k] of ladFelder())$("lad_"+k).onchange=e=>{
    if(!zSit)return;
    const v=e.target.value.trim();
    if(v)Z.lad[k]=v;else delete Z.lad[k];
    zSpeichern();anzeigenAktualisieren();if(S)ablaufZeigen();
  };
  ladZeigen();
}
function ladZeigen(){
  for(const [k] of ladFelder()){const el=$("lad_"+k);if(!el)continue;if(document.activeElement!==el)el.value=Z.lad[k]||"";el.disabled=!zSit;}
  $("ladWarn").textContent=zSit?"":T("Kein Los aktiv – Ladedaten gehören zu einem Los.");
}
// Nächste Hülsennummer: wird der nächsten gültigen Pressung zugeordnet und hochgezählt
function huelseWeiter(h){const m=/^(.*?)(\d+)(\D*)$/.exec(h);return m?m[1]+String(+m[2]+1).padStart(m[2].length,"0")+m[3]:h;}
function nhZeigen(){const el=$("naechsteHuelse");if(document.activeElement!==el)el.value=Z.nh||"";el.disabled=!zSit;}
$("naechsteHuelse").onchange=()=>{if(!zSit)return;Z.nh=$("naechsteHuelse").value.trim();zSpeichern();};
// Ton bei Ausschuss (AudioContext erst nach einer Bedienung erlaubt)
let audio=null;
document.addEventListener("pointerdown",()=>{try{audio=audio||new (window.AudioContext||window.webkitAudioContext)();audio.resume();}catch(e){}},{once:true});
function ton(){
  if(!lsLesen("wz_ton",true)||!audio)return;
  try{const t0=audio.currentTime;
    for(let i=0;i<3;i++){const o=audio.createOscillator(),g=audio.createGain(),t=t0+i*0.22;
      o.frequency.value=880;o.connect(g);g.connect(audio.destination);
      g.gain.setValueAtTime(0.25,t);g.gain.setValueAtTime(0,t+0.14);o.start(t);o.stop(t+0.15);}
  }catch(e){}
}
// ---------- Nachgiebigkeit der Maschine (aus der Steifigkeitsprüfung der Messseite) ----------
// Gespeichert (localStorage wz_nachgiebigkeit): {an, zeit, quelle, punkte:[[Weg mm, Kraft g], …]} – nur der Belastungsast.
// Daraus wird die Durchbiegung d(F) [mm] über der Kraft [N] gebildet (d(0) = 0, monoton, über die gemessene Höchstkraft
// hinaus mit der Steigung des oberen Drittels verlängert). Korrigierter Weg = Weg − d(Kraft): übrig bleibt das Werkstück.
// Die Kennwerte des Pico (Arbeit, Export /sitzung/export) bleiben unkorrigiert.
let NG=lsLesen("wz_nachgiebigkeit",null),NGT=null;
function ngTabelle(){
  NGT=null;
  if(!NG||!Array.isArray(NG.punkte))return;
  const pk=NG.punkte.filter(q=>isFinite(q[0])&&isFinite(q[1])).map(q=>[q[0],q[1]*0.00980665]);   // g -> N
  if(pk.length<3)return;
  const fmax=Math.max(...pk.map(q=>q[1])),grenze=Math.max(0.005*fmax,0.2);
  let i0=pk.findIndex(q=>q[1]>grenze);                   // erster Punkt mit Kraft: davor liegt der Kontakt
  if(i0<0)return;
  const x0=i0>0?pk[i0-1][0]:pk[0][0]-pk[0][1]/Math.max(pk[1][1]-pk[0][1],1e-9)*(pk[1][0]-pk[0][0]);
  const F=[0],d=[0];
  for(let i=i0;i<pk.length;i++){
    if(!(pk[i][1]>F[F.length-1]))continue;               // Kraft streng steigend
    F.push(pk[i][1]);d.push(Math.max(d[d.length-1],pk[i][0]-x0));
  }
  if(F.length<3)return;
  // Verlängerung: Ausgleichsgerade d(F) im oberen Drittel der Kraft
  let n=0,sx=0,sy=0,sxx=0,sxy=0;
  for(let i=0;i<F.length;i++)if(F[i]>=F[F.length-1]*2/3){n++;sx+=F[i];sy+=d[i];sxx+=F[i]*F[i];sxy+=F[i]*d[i];}
  const den=n*sxx-sx*sx;
  let m=n>=2&&den>0?(n*sxy-sx*sy)/den:(d[d.length-1]-d[d.length-2])/(F[F.length-1]-F[F.length-2]);
  if(!(m>=0))m=0;
  NGT={F:Float64Array.from(F),d:Float64Array.from(d),m,fmax:F[F.length-1]};
}
const ngAktiv=()=>!!(NG&&NG.an&&NGT);
// Durchbiegung [mm] bei Kraft fN [N]
function ngD(fN){
  if(!NGT||!(fN>0))return 0;
  const F=NGT.F,d=NGT.d,n=F.length;
  if(fN>=F[n-1])return d[n-1]+(fN-F[n-1])*NGT.m;
  let lo=0,hi=n-1;
  while(hi-lo>1){const c=(lo+hi)>>1;if(F[c]<=fN)lo=c;else hi=c;}
  return d[lo]+(d[hi]-d[lo])*(fN-F[lo])/(F[hi]-F[lo]);
}
// korrigierte Wege einer Kurve; bleibt nicht fallend (am Anschlag wird die Kurve senkrecht statt rückwärts zu laufen)
function ngX(x,y){
  const o=new Float32Array(x.length);
  let f=0,mx=-Infinity;
  for(let i=0;i<x.length;i++){if(isFinite(y[i]))f=y[i];mx=Math.max(mx,x[i]-ngD(f));o[i]=mx;}
  return o;
}
// Korrektur auf eine Pressung anwenden (Originale in k0, xo, rxo)
function ngAnwenden(p){
  if(!p.k0)p.k0=p.k;
  const k0=p.k0;
  if(!ngAktiv()||!p.xo){p.k=k0;if(p.xo)p.x=p.xo;if(p.rxo)p.rx=p.rxo;return;}
  p.x=ngX(p.xo,p.y);
  if(p.rxo)p.rx=ngX(p.rxo,p.ry);
  const X=p.rxo||p.xo,Y=p.ry||p.y;
  const k=Object.assign({},k0);
  if(k0.kontakt&&isFinite(k0.kontaktMm))k.kontaktMm=k0.kontaktMm-ngD(interp(X,Y,k0.kontaktMm));
  k.endMm=k0.endMm-ngD(isFinite(k0.fendN)?k0.fendN:interp(X,Y,k0.endMm));
  k.fmaxMm=k0.fmaxMm-ngD(k0.fmaxN);
  if(k0.kontakt)k.tiefeMm=k.endMm-k.kontaktMm;
  p.k=k;
}
// laufende Pressung: Wege aus Start und Abschnittsbreite, geglättet und ggf. korrigiert
function liveKurve(){
  const x=Float32Array.from(live.y,(_,i)=>live.s+i*live.d),y=gleit(x,live.y,GLAETT_MM);
  return {x:ngAktiv()?ngX(x,y):x,y};
}
function ngZeigen(){
  $("ngAn").checked=!!(NG&&NG.an);$("ngAn").disabled=!NGT;
  let h;
  if(!NGT)h=T("Keine Steifigkeitsmessung in diesem Browser – unter Waage & Antrieb „Steifigkeit prüfen …“ ausführen und „Für die Setzseite übernehmen“ wählen, oder die CSV hier laden.");
  else{
    const dz=NGT.fmax;
    h=T("Steifigkeitsmessung {0}: bis {1}, Durchbiegung {2} mm bei der Höchstkraft (≈ {3} {4}/mm), darüber verlängert.",
      NG.zeit?new Date(NG.zeit).toLocaleString(LOC(),{dateStyle:"short",timeStyle:"short"}):(NG.quelle||"–"),
      fk(dz),fmt(ngD(dz),3),fmt(kr(dz)/Math.max(ngD(dz),1e-9),E.d),E.n);
    if(ngAktiv())h+=" <b>"+T("Wege und Kurven ohne Maschinen-Nachgiebigkeit; die Arbeit des Pico bleibt unkorrigiert.")+"</b>";
  }
  $("ngInfo").innerHTML=h;
}
function ngUebernehmen(){
  ngTabelle();
  for(const p of pressen.values())ngAnwenden(p);
  ngZeigen();allesAuswerten();
}
$("ngAn").onchange=()=>{if(!NG)return;NG.an=$("ngAn").checked;lsSchreiben("wz_nachgiebigkeit",NG);ngUebernehmen();};
$("ngLaden").onclick=()=>$("ngDatei").click();
$("ngDatei").onchange=async()=>{
  const d=$("ngDatei").files[0];$("ngDatei").value="";
  if(!d)return;
  // Format der Messseite: phase,weg_mm,kraft_g,streuung_g
  const zeilen=(await d.text()).split(/\r?\n/),punkte=[];
  for(const z of zeilen){const t=z.split(",");if(t[0]==="belasten"&&t.length>=3){const x=parseFloat(t[1]),f=parseFloat(t[2]);if(isFinite(x)&&isFinite(f))punkte.push([x,f]);}}
  if(punkte.length<3){meldung(T("Keine Belastungspunkte in {0} – erwartet wird die CSV der Steifigkeitsprüfung.",d.name),"fehler");return;}
  NG={an:true,zeit:d.lastModified||0,quelle:d.name,punkte};
  lsSchreiben("wz_nachgiebigkeit",NG);
  ngUebernehmen();
  if(!NGT)meldung(T("Aus {0} lässt sich keine Durchbiegung bilden (Kraft steigt nicht an).",d.name),"fehler");
};
// von der Messseite (gleicher Browser) übernommen, während diese Seite offen ist
window.addEventListener("storage",e=>{if(e.key==="wz_nachgiebigkeit"){NG=lsLesen("wz_nachgiebigkeit",null);ngUebernehmen();}});
ngTabelle();ngZeigen();

// Uhr des Pico stellen (hat keine eigene)
fetch("/zeit",{method:"POST",headers:{"X-Waegezelle":"1"},body:new URLSearchParams({t:Math.floor(Date.now()/1000),tz:-new Date().getTimezoneOffset()})}).catch(()=>{});

// ---------- Rückmeldung: Antworten des Pico nach einem Befehl, Fehler immer (unten rechts) ----------
let rmBis=0;
function meldung(text,art){
  const box=$("meldungen"),el=document.createElement("div");
  el.className="meldung"+(art?" "+art:"");el.textContent=text;box.appendChild(el);
  while(box.children.length>4)box.firstChild.remove();
  setTimeout(()=>el.remove(),art==="fehler"?9000:art==="warn"?6000:4000);
}
const RM_FEHLER=/ERROR|ALARM|sensor fault|invalid|unknown/i;
const RM_WARN=/aborted|refused|\b(not|no|first)\b|Note:|warn|Drive (still )?moving/i;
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
async function aktion(o){
  rmBis=Date.now()+3500;
  try{const r=await fetch("/sitzung",{method:"POST",headers:{"X-Waegezelle":"1"},body:new URLSearchParams(o)});const j=await r.json();listeLaden();
    if(j.ok!==1)meldung(T("Los: Aktion nicht ausgeführt – Grund im Protokoll"),"warn");
    return j.ok===1;}
  catch(e){meldung(T("Los: keine Verbindung zum Pico"),"fehler");return false;}
}
document.querySelectorAll("button[data-c]").forEach(b=>b.onclick=()=>befehl(b.dataset.c));
$("start").onclick=()=>befehl("press");
$("hubKal").onclick=()=>{
  if(confirm(T("Hub kalibrieren: Der Antrieb fährt nach unten bis auf die Matrize. Matrize eingesetzt, keine Patrone, Hände aus dem Pressbereich?")))befehl("mot cal");
};
document.addEventListener("keydown",e=>{if(e.key==="Escape")befehl("x");});
// Während der Antrieb fährt vor dem Neuladen/Wegnavigieren nachfragen: die Rohdaten der Pressung im Browser blieben unvollständig
window.addEventListener("beforeunload",e=>{if((online&&S&&(S.bes||S.pr.lauf))||zOffen){e.preventDefault();e.returnValue="";}});
$("senden").onclick=senden;
$("befehl").onkeydown=e=>{if(e.key==="Enter")senden();};
function senden(){const t=$("befehl").value.trim();if(t){befehl(t);$("befehl").value="";}}
$("zuSitzungen").onclick=sitzDialog;
$("zeige").onchange=$("abbr").onchange=$("nurKontakt").onchange=()=>{ansicht=null;neuZeichnen=true;};
$("xmodus").onchange=()=>{lsSchreiben("wz_xmodus",$("xmodus").value);ansicht=null;neuZeichnen=true;if(typeof achsenSpeichern==="function")achsenSpeichern();};
// Zwei Auswahlfelder (Werkzeugleiste der Setzkurve und Einstellungen → Darstellung), beide zeigen denselben Wert
$("einheitE").value=E.n;
$("einheitE").onchange=()=>{$("einheit").value=$("einheitE").value;$("einheit").onchange();};
$("einheit").onchange=()=>{
  E=EINHEITEN[$("einheit").value]||EINHEITEN.N;
  $("einheitE").value=E.n;
  lsSchreiben("wz_einheit2",$("einheit").value);
  achsenEinheit();
  ansicht=null;
  anzeigenAktualisieren();listeLaden();ngZeigen();if(S){ablaufZeigen();statusZeigen();parameterZeigen(true);}
};
$("trendWert").onchange=()=>{lsSchreiben("wz_trend",$("trendWert").value);neuZeichnen=true;};

// ---------- Binärdaten (PressKopf, siehe src/batches.h) ----------
function kopf(dv,o){
  const f=a=>dv.getFloat32(o+a,true),u=a=>dv.getUint32(o+a,true);
  return {punkte:dv.getUint16(o+6,true),nr:u(8),zeit:u(12),grund:dv.getUint8(o+16),status:dv.getUint8(o+17),
    kontakt:dv.getUint8(o+18),sim:dv.getUint8(o+19),s:f(20),d:f(24),kontaktMm:f(28),endMm:f(32),tiefeMm:f(36),fmaxN:f(40),fmaxMm:f(44),
    fendN:f(48),fhaltN:f(52),fmittelN:f(56),fsigmaN:f(60),fminN:f(64),fspanneN:f(68),arbeitJ:f(72),presszeitS:f(76),
    zykluszeitS:f(80),proben:u(84),verloren:u(88),sps:f(104),vPress:f(116),anfahrt:f(120),haltMs:u(124)};
}
// Eine Pressung holen: Objekt, null (gelöscht) oder false (Fehler)
async function kurveHolen(id,nr){
  const r=await fetch("/sitzung/presse?id="+id+"&nr="+nr,{cache:"no-store"});
  if(r.status===404)return null;                             // inzwischen gelöscht: überspringen
  if(!r.ok)return false;
  const b=await r.arrayBuffer();
  if(b.byteLength<128)return false;
  const dv=new DataView(b),k=kopf(dv,0),n=Math.min(k.punkte,(b.byteLength-128)>>2);
  const x=new Float32Array(n),y=new Float32Array(n);
  for(let i=0;i<n;i++){const v=dv.getInt16(128+i*4,true);x[i]=k.s+i*k.d;y[i]=v===-32768?NaN:v*STUFE;}
  const p={k,k0:k,xo:x,x,y:gleit(x,y,GLAETT_MM),a:{}};
  ngAnwenden(p);auswerten(p);
  return p;
}
async function kurveLaden(id,nr,token){
  const p=await kurveHolen(id,nr);
  if(p===null)return null;
  if(!p||token!==ladeNr)return false;
  pressen.set(nr,p);
  spaeterAktualisieren();
  dbHolen("kurve",rohSchluessel(id,nr)).then(m=>{if(token===ladeNr&&pressen.get(nr)===p)rohAnwenden(p,m);});
  return true;
}
async function sitzungLaden(id){
  const token=++ladeNr;
  sitId=id;sitN=0;pressen=new Map();auswahl=0;versteckt=new Set();ansicht=null;
  zusatzLaden(id);
  anzeigenAktualisieren();
  if(!id)return;
  holt=true;
  try{
    const r=await fetch("/sitzung/index?id="+id,{cache:"no-store"});
    const b=await r.arrayBuffer();
    if(token!==ladeNr)return;
    const dv=new DataView(b),n=Math.floor(b.byteLength/128);
    for(let i=0;i<n;i++){const k=kopf(dv,i*128);if(k.status!==PRESS_GELOESCHT)pressen.set(k.nr,{k,x:null,y:null,a:{}});}
    sitN=n;auswahl=Math.max(0,...pressen.keys());anzeigenAktualisieren();
    for(const nr of [...pressen.keys()].reverse()){        // neueste zuerst
      if(token!==ladeNr)return;
      await kurveLaden(id,nr,token);
    }
  }catch(e){}
  finally{if(token===ladeNr)holt=false;}
}
async function neuePressen(n){
  if(holt)return;
  holt=true;
  const token=ladeNr,neu=[];
  try{
    for(let nr=sitN+1;nr<=n;nr++){
      const ok=await kurveLaden(sitId,nr,token);
      if(ok===false)break;                                   // später erneut versuchen
      sitN=nr;if(ok){auswahl=nr;neu.push(nr);}               // null: gelöscht, Nummer überspringen
    }
    // nächste Hülsennummer den neuen gültigen Pressungen zuordnen
    let geaendert=false;
    for(const nr of neu){
      const p=pressen.get(nr);
      if(Z.nh&&zSit===sitId&&p&&p.k.status===0&&!zp(nr).h){Z.p[nr]=Object.assign({},Z.p[nr],{h:Z.nh});Z.nh=huelseWeiter(Z.nh);geaendert=true;}
    }
    if(geaendert){zSpeichern();nhZeigen();}
    anzeigenAktualisieren();listeLaden();
    if(neu.length){const p=pressen.get(neu[neu.length-1]);if(p&&(p.k.status||klasse(p)==="C"))ton();}
  }catch(e){}
  finally{holt=false;}
}

// ---------- Rohdaten im Browser (IndexedDB): jede Probe, Kurve mit einem Punkt je Motorschritt ----------
const ROH_MAGIC=0x31484F52;                                  // "ROH1"
const dbBereit=new Promise(res=>{try{const r=indexedDB.open("opensmartpress",1);
  r.onupgradeneeded=()=>{r.result.createObjectStore("roh");r.result.createObjectStore("kurve");};
  r.onsuccess=()=>res(r.result);r.onerror=()=>res(null);}catch(e){res(null);}});
async function dbHolen(store,key){
  const db=await dbBereit;if(!db)return null;
  return new Promise(res=>{try{const q=db.transaction(store).objectStore(store).get(key);
    q.onsuccess=()=>res(q.result||null);q.onerror=()=>res(null);}catch(e){res(null);}});
}
async function dbAblegen(eintraege){
  const db=await dbBereit;if(!db)return false;
  return new Promise(res=>{try{const tx=db.transaction(["roh","kurve"],"readwrite");
    for(const [st,k,v] of eintraege)tx.objectStore(st).put(v,k);
    tx.oncomplete=()=>res(true);tx.onerror=tx.onabort=()=>res(false);}catch(e){res(false);}});
}
async function dbLoeschen(eintraege){
  const db=await dbBereit;if(!db)return false;
  return new Promise(res=>{try{const tx=db.transaction(["roh","kurve"],"readwrite");
    for(const [st,k] of eintraege)tx.objectStore(st).delete(k);
    tx.oncomplete=()=>res(true);tx.onerror=tx.onabort=()=>res(false);}catch(e){res(false);}});
}
const rohSchluessel=(sit,nr)=>sit+"/"+nr;
// RohProbe (8 Byte): t4 u16 (4 µs, läuft über) | last i24 (Counts über Tara) | pos 23 Bit (Schritte ab start) + Bit 23 Halten
function rohDekodieren(r){
  const dv=new DataView(r.daten),n=r.n,t=new Float64Array(n),schritt=new Int32Array(n),F=new Float32Array(n),halt=new Uint8Array(n);
  const nProCount=0.00980665/r.fa;
  let prev=(r.t0>>>2)&0xFFFF,tu=0;
  for(let i=0;i<n;i++){
    const o=i*8,t4=dv.getUint16(o,true);
    tu+=((t4-prev)&0xFFFF)*4;prev=t4;t[i]=tu*1e-6;
    let l=dv.getUint8(o+2)|dv.getUint8(o+3)<<8|dv.getUint8(o+4)<<16;if(l&0x800000)l-=0x1000000;
    const w=dv.getUint8(o+5)|dv.getUint8(o+6)<<8|dv.getUint8(o+7)<<16;
    let p=w&0x7FFFFF;if(p&0x400000)p-=0x800000;
    halt[i]=w>>>23;schritt[i]=r.startSchritt+p;F[i]=l*nProCount;
  }
  return {t,schritt,F,halt};
}
// Kurve: Mittel der Kraft je Motorschritt (nur Drücken) - feiner geht es nicht, der Pico kennt nur Schritte
function schrittKurve(r){
  const d=rohDekodieren(r),xs=[],ys=[];
  let akt=NaN,sum=0,k=0;
  for(let i=0;i<r.n;i++){
    if(d.halt[i])continue;
    if(d.schritt[i]!==akt){if(k){xs.push(akt/r.spmm);ys.push(sum/k);}akt=d.schritt[i];sum=0;k=0;}
    sum+=d.F[i];k++;
  }
  if(k){xs.push(akt/r.spmm);ys.push(sum/k);}
  return {x:Float32Array.from(xs),y:Float32Array.from(ys)};
}
// Rohkurve übernehmen, wenn sie zu dieser Pressung gehört (gleiche Probenzahl, Zeit passt)
function rohAnwenden(p,m){
  if(!m||m.n!==p.k.proben||m.x.length<2||(p.k.zeit&&m.zeit&&Math.abs(m.zeit-p.k.zeit)>600))return false;
  p.rxo=p.rx=m.x;p.ry=gleit(m.x,m.y,GLAETT_MM);p.rds=1/m.spmm;
  ngAnwenden(p);auswerten(p);spaeterAktualisieren();
  return true;
}
async function rohAblegen(sit,nr){
  const key=rohSchluessel(sit,nr),p=sitId===sit?pressen.get(nr):null;
  const alt=await dbHolen("kurve",key);
  if(alt&&alt.n===roh.n){if(p)rohAnwenden(p,alt);return;}   // schon gespeichert (z. B. Seite neu geladen)
  const daten=new Uint8Array(roh.n*8);
  let o=0;for(const t of roh.teile){daten.set(t,o);o+=t.length;}
  const zeit=p&&p.k.zeit?p.k.zeit:Math.floor(Date.now()/1000);
  const r={sit,nr,n:roh.n,zeit,t0:roh.t0,startSchritt:roh.start,spmm:roh.spmm,fa:roh.fa,sps:roh.sps,daten:daten.buffer};
  const kv=schrittKurve(r);
  const m={sit,nr,n:r.n,zeit,sps:r.sps,spmm:r.spmm,x:kv.x,y:kv.y};
  roh.teile=[];
  if(!await dbAblegen([["roh",key,r],["kurve",key,m]]))logText(T("# Browser: Rohdaten konnten nicht gespeichert werden (IndexedDB)")+"\n");
  const q=sitId===sit?pressen.get(nr):null;                  // Kopf evtl. erst jetzt geladen
  if(q)rohAnwenden(q,m);
}
// Proben der laufenden bzw. letzten Pressung abholen (während der Pressung alle 100 ms)
async function rohHolen(){
  if(rohHolt)return;
  rohHolt=true;
  try{
    for(;;){
      const r=await fetch("/presse/roh?id="+roh.id+"&ab="+roh.n,{cache:"no-store"});
      if(!r.ok)break;
      const b=await r.arrayBuffer();
      if(b.byteLength<48)break;
      const dv=new DataView(b);
      if(dv.getUint32(0,true)!==ROH_MAGIC)break;
      const id=dv.getUint32(4,true),ab=dv.getUint32(8,true),n=dv.getUint32(12,true),ges=dv.getUint32(16,true);
      if(id!==roh.id)roh={id,n:0,luecke:false,teile:[],fertig:false,ende:false};
      if(ab!==roh.n){roh.luecke=true;roh.teile=[];}             // Proben dazwischen überschrieben
      Object.assign(roh,{t0:dv.getUint32(20,true),start:dv.getInt32(24,true),spmm:dv.getFloat32(28,true),
        fa:dv.getFloat32(32,true),sps:dv.getFloat32(44,true)});
      if(n&&!roh.luecke)roh.teile.push(new Uint8Array(b.slice(48,48+n*8)));
      roh.n=ab+n;
      if(roh.n<ges)continue;                                    // Rest sofort holen
      const lauf=dv.getUint8(38),nr=dv.getUint32(40,true),sit=dv.getUint16(36,true);
      if(!lauf){
        if(nr&&!roh.luecke&&!roh.fertig){roh.fertig=true;await rohAblegen(sit,nr);}
        roh.teile=[];roh.ende=true;
        break;
      }
      await new Promise(res=>setTimeout(res,100));
    }
  }catch(e){}
  finally{rohHolt=false;}
}
function herunterladen(text,name){
  const blob=new Blob(["﻿"+text],{type:"text/csv;charset=utf-8"});
  const link=document.createElement("a");
  link.href=URL.createObjectURL(blob);link.download=name;
  document.body.appendChild(link);link.click();link.remove();
  setTimeout(()=>URL.revokeObjectURL(link.href),5000);
}
async function rohCsv(p){
  const r=await dbHolen("roh",rohSchluessel(sitId,p.k.nr));
  if(!r){logText(T("# Browser: keine Rohdaten für Patrone {0} gefunden",p.k.nr)+"\n");return;}
  const d=rohDekodieren(r),z=csvZ,sp=csvSep(),halten=T("Halten"),druecken=T("Drücken");
  const zeilen=[csvZeile([T("Los"),sitId,sitName]),csvZeile([T("Patrone"),p.k.nr]),csvZeile([T("Datenrate [SPS]"),z(r.sps,0)]),
    csvZeile([T("Schritte/mm"),z(r.spmm,3)]),"",csvZeile([T("Zeit [s]"),T("Weg [mm]"),T("Kraft [{0}]",E.n),T("Phase")])];
  for(let i=0;i<r.n;i++)zeilen.push(z(d.t[i],6)+sp+z(d.schritt[i]/r.spmm,5)+sp+z(d.F[i]*E.f,E.d+2)+sp+(d.halt[i]?halten:druecken));
  herunterladen(zeilen.join("\r\n"),T("los")+"_"+String(sitId).padStart(4,"0")+"_"+T("patrone")+"_"+String(p.k.nr).padStart(4,"0")+"_"+T("roh")+".csv");
}

// ---------- Auswertung einer Pressung (Kräfte in N, Wege in mm ab Kontakt) ----------
function interp(s,f,x){
  if(!s.length||x<s[0]||x>s[s.length-1])return NaN;
  let lo=0,hi=s.length-1;
  while(hi-lo>1){const m=(lo+hi)>>1;if(s[m]<=x)lo=m;else hi=m;}
  return s[hi]===s[lo]?f[lo]:f[lo]+(f[hi]-f[lo])*(x-s[lo])/(s[hi]-s[lo]);
}
// gleitendes Mittel über eine Wegbreite b (s aufsteigend); ungültige Werte (NaN) zählen nicht und bleiben NaN
function gleit(s,f,b){
  const n=s.length,o=new Float32Array(n);
  let lo=0,hi=0,sum=0,k=0;
  for(let i=0;i<n;i++){
    while(hi<n&&s[hi]<=s[i]+b/2){if(isFinite(f[hi])){sum+=f[hi];k++;}hi++;}
    while(s[lo]<s[i]-b/2){if(isFinite(f[lo])){sum-=f[lo];k--;}lo++;}
    o[i]=isFinite(f[i])&&k?sum/k:NaN;
  }
  return o;
}
// Glättung aller Kurven auf der Pressseite (Anzeige und Auswertung): genau eine Periode der Kraftwelligkeit
// des Antriebs (40 Schritte bei 800 Schritten/mm = 1/100 Umdrehung der 5-mm-Spindel), die sich so herausmittelt.
// Die Kennwerte des Pico (Fmax, Fmittel, ...) bleiben ungeglättet.
const GLAETT_MM=0.05;
function auswerten(p){
  const k=p.k,a={};
  p.a=a;
  const X=p.rx||p.x,Y=p.ry||p.y;                         // Rohkurve (je Motorschritt), sonst Pico-Kurve
  if(!X||!k.kontakt||!isFinite(k.kontaktMm)||!isFinite(k.endMm))return;
  const s=[],fr=[];
  for(let i=0;i<X.length;i++){
    if(!isFinite(Y[i]))continue;
    const w=X[i]-k.kontaktMm;
    if(w>=0){s.push(w);fr.push(Y[i]);}
  }
  if(s.length<5)return;
  // beide Kurven sind schon über GLAETT_MM geglättet: Kennwerte bleiben vergleichbar,
  // mit Rohkurve werden die Wege (Fügekraft, Spitze, Abfall) genauer
  const f=fr;
  const L=(k.endMm-AW.ende)-k.kontaktMm;                 // Fügetiefe (ohne Anschlag)
  a.L=L;
  if(!(L>0))return;
  const ds=p.rx?p.rds:Math.max(k.d,1e-4);
  // Spitze und Abfall: die Glättung über GLAETT_MM reicht (früher 5 Pico-Abschnitte = 0,031 mm)
  const g=f;
  // Fügekraft: Maximum bis vor den Anschlag
  let fm=-Infinity,sm=NaN;
  for(let i=0;i<s.length&&s[i]<=L;i++)if(f[i]>fm){fm=f[i];sm=s[i];}
  if(isFinite(fm)){a.fuegeN=fm;a.fuegeMm=sm;}
  // Einführspitze: erstes lokales Maximum in den ersten 40 % mit Rückgang um >= 1 % (mind. 0,3 N) danach
  const w=Math.max(2,Math.round(0.03/ds));
  for(let i=w;i<s.length&&s[i]<=0.4*L;i++){
    let istMax=true;
    for(let j=i-w;j<=Math.min(s.length-1,i+w);j++)if(g[j]>g[i]){istMax=false;break;}
    if(!istMax)continue;
    let tief=g[i];
    for(let j=i;j<=Math.min(s.length-1,i+3*w);j++)tief=Math.min(tief,g[j]);
    if(g[i]-tief>=Math.max(0.01*g[i],0.3)){a.spitzeN=g[i];a.spitzeMm=s[i];break;}
  }
  // Plateau-Gerade: lineare Regression im Fenster von..bis % der Fügetiefe
  const p0=L*AW.von/100,p1=L*AW.bis/100;
  let n=0,sx=0,sy=0,sxx=0,sxy=0,arb=0,sPrev=NaN,fPrev=NaN;
  for(let i=0;i<s.length;i++){
    if(s[i]<p0||s[i]>p1)continue;
    n++;sx+=s[i];sy+=f[i];sxx+=s[i]*s[i];sxy+=s[i]*f[i];
    if(isFinite(sPrev))arb+=(f[i]+fPrev)/2*(s[i]-sPrev);
    sPrev=s[i];fPrev=f[i];
  }
  if(n>=5){
    const den=n*sxx-sx*sx;
    if(den>0){
      const m=(n*sxy-sx*sy)/den,c=(sy-m*sx)/n;
      let q=0;
      for(let i=0;i<s.length;i++){if(s[i]<p0||s[i]>p1)continue;const r=f[i]-(m*s[i]+c);q+=r*r;}
      a.steigung=m;a.achse=c;a.laufruhe=Math.sqrt(q/(n-2));a.p0=p0;a.p1=p1;
    }
    a.parbeit=arb/1000;                                  // N·mm -> J
    a.pmittel=sy/n;                                      // mittlere Kraft im Plateaufenster
  }
  // Kompression (z. B. gepresstes Pulver): vom Ende der Fügetiefe rückwärts, solange die Kraft deutlich über der
  // verlängerten Plateau-Gerade liegt; mindestens 0,05 mm lang, sonst keine Kompression (0)
  a.kompN=NaN;a.kompMm=NaN;a.komp=false;
  if(isFinite(a.steigung)){
    let j=-1;
    for(let i=0;i<s.length&&s[i]<=L;i++)j=i;
    const gerade=i=>a.achse+a.steigung*s[i];
    const ueber=i=>f[i]-gerade(i)>Math.max(AW.komp/100*Math.abs(gerade(i)),3*a.laufruhe,0.3);
    let i=j;
    while(i>=0&&s[i]>p1&&ueber(i))i--;
    if(j>=0&&i<j&&s[j]-s[i+1]>=0.05){a.komp=true;a.kompMm=s[i+1];a.kompN=f[j]-gerade(j);}
    else a.kompN=0;
  }
  // Größter Kraftabfall im Fügebereich (ab Plateaubeginn bis vor den Anschlag)
  let best=0;
  for(let i=0;i<s.length&&s[i]<=L;i++){
    if(s[i]<p0||!(g[i]>=0.1*(a.fuegeN||0)))continue;
    let mn=g[i];
    for(let j=i+1;j<s.length&&s[j]-s[i]<=AW.strecke;j++)mn=Math.min(mn,g[j]);
    const drop=g[i]-mn;
    if(drop>best){best=drop;a.abfallN=drop;a.abfallPct=100*drop/g[i];a.abfallMm=s[i];}
  }
  if(!(best>0)){a.abfallN=0;a.abfallPct=0;}
  a.riss=a.abfallPct>=AW.abfall;
  // Kraft in den Wegfenstern
  a.fenster=fensterListe().map(x=>x<=L+AW.ende?interp(s,f,x):NaN);
}
function allesAuswerten(){
  for(const p of pressen.values())if(p.x)auswerten(p);
  trendAuswahl();
  anzeigenAktualisieren();
}

// ---------- Kennwerte (Getter liefern N, mm, J, s oder %) ----------
// Typ "F" = Kraft, "F/mm" = Kraft je mm (beide in der gewählten Einheit); d = Stellen (bei F zusätzlich zu E.d)
function kennListe(){
  const l=[
    ["pmittel",T("Halsdruck Ø (Plateau)"),"F",0,p=>p.a.pmittel],
    ["fuege",T("Setzkraft max. (ohne Anschlag)"),"F",0,p=>p.a.fuegeN],
    ["spitze",T("Losbrechkraft"),"F",0,p=>p.a.spitzeN],
    ["steigung",T("Plateau-Steigung"),"F/mm",0,p=>p.a.steigung],
    ["achse",T("Plateau-Achsenabschnitt"),"F",0,p=>p.a.achse],
    ["laufruhe",T("Laufruhe (σ um die Gerade)"),"F",1,p=>p.a.laufruhe],
    ["abfall",T("Größter Kraftabfall"),"%",1,p=>p.a.abfallPct],
    ["parbeit",T("Arbeit im Plateaufenster"),"J",3,p=>p.a.parbeit],
    ["komp",T("Pulverkompression"),"F",0,p=>p.a.kompN],
    ["kompMm",T("Beginn der Kompression"),"mm",3,p=>p.a.kompMm]];
  fensterListe().forEach((x,i)=>l.push(["f"+i,T("Kraft bei {0} mm",fmt(x,2)),"F",0,p=>p.a.fenster?p.a.fenster[i]:NaN]));
  l.push(["fend",T("Endkraft (am Anschlag)"),"F",0,p=>p.k.fendN],
    ["relax",T("Kraftabbau beim Halten"),"%",1,p=>p.k.haltMs&&p.k.fendN>0?100*(p.k.fendN-p.k.fhaltN)/p.k.fendN:NaN],
    ["kontakt",T("Kontaktposition"),"mm",3,p=>p.k.kontaktMm],
    ["tiefe",T("Setztiefe"),"mm",3,p=>p.k.tiefeMm]);
  if(AW.nachg>0)l.push(["biegung",T("Durchbiegung am Ende"),"mm",3,p=>AW.nachg*p.k.fendN/1000],
    ["tiefeKorr",T("Setztiefe korrigiert"),"mm",3,p=>p.k.tiefeMm-AW.nachg*p.k.fendN/1000]);
  const ve=Z.ve;
  l.push(["arbeit",T("Setzarbeit gesamt"),"J",3,p=>p.k.arbeitJ],
    ["zeit",T("Setzzeit"),"s",2,p=>p.k.presszeitS],
    ["v0",T("Mündungsgeschwindigkeit v0"),ve,1,p=>{const v=zp(p.k.nr).v;return endlich(v)?(ve==="fps"?v*FPS_PRO_MS:v):NaN;}],
    ["cbto",T("CBTO gemessen"),"mm",3,p=>zp(p.k.nr).c]);
  return l;
}
// Erklärungen der Kennwerte (title, erscheint beim Darüberfahren)
const TIPP={
  pmittel:"Mittelwert der Kraft im Halsdruck-Fenster – das beste Maß für den Halsdruck (Kraft im Hals ohne Losbrechen und Kompression)",
  fuege:"Höchste Kraft ab Kontakt bis vor den Anschlag – die eigentliche Einpresskraft",
  spitze:"Erstes deutliches Kraftmaximum, wenn das Geschoss im Hals losbricht (in den ersten 40 % der Setztiefe) – steigt, wenn kalibrierte Hülsen lange liegen",
  komp:"Kraft am Ende der Setztiefe über der verlängerten Plateau-Geraden – gepresstes Pulver; 0 = keine Kompression erkannt",
  kompMm:"Weg ab Kontakt, ab dem die Kraft über die verlängerte Plateau-Gerade steigt",
  relax:"Wie viel Kraft während der Haltezeit nachlässt (Endkraft zu Kraft nach Haltezeit)",
  biegung:"Nachgiebigkeit × Endkraft: so viel weniger tief ist die Matrize tatsächlich gefahren",
  tiefeKorr:"Setztiefe minus Durchbiegung am Ende",
  v0:"Mündungsgeschwindigkeit, eingetragen oder aus dem Chronograph-Import",
  cbto:"Nach dem Setzen gemessene Länge Hülsenboden bis Ogive (eingetragen)",
  steigung:"Steigung der Ausgleichsgeraden im Plateaufenster: wie stark die Kraft mit dem Weg zunimmt",
  achse:"Kraft der Plateau-Geraden beim Kontakt (Weg 0)",
  laufruhe:"Streuung der Kraft um die Plateau-Gerade – klein = gleichmäßiges Setzen, groß = Ruckeln oder Fressen",
  abfall:"Größter Kraftrückgang innerhalb der eingestellten Strecke – ab dem eingestellten Prozentwert Rissverdacht",
  parbeit:"Fläche unter der Kurve im Plateaufenster",
  fend:"Kraft am Ende des Pressens (am Anschlag)",
  kontakt:"Weg, bei dem die Patrone berührt wurde (0 = Matrizen-Endpunkt)",
  tiefe:"Weg vom Kontakt bis zum Ende des Pressens",
  arbeit:"Fläche unter der ganzen Kurve ab Kontakt",
  zeit:"Dauer des Pressens ohne Eilgang und Rückfahrt",
  fx:"Kraft genau bei diesem Weg ab Kontakt",
  status:"abgeschlossen = ohne Abbruch beendet. Sagt nichts über die Qualität des Teils."};
const tt=id=>{const s=TIPP[id]||(/^f\d/.test(id)?TIPP.fx:"");return s?' title="'+esc(T(s))+'"':'';};
const istF=t=>t==="F"||t==="F/mm";
const kwert=(p,m)=>{const v=m[4](p);return (v===undefined||v===null)?NaN:(istF(m[2])?v*E.f:v);};
const kstellen=m=>istF(m[2])?E.d+m[3]:m[3];
const keinheit=t=>t==="F"?E.n:t==="F/mm"?E.n+"/mm":t;
function kennStat(){
  const ok=[...pressen.values()].filter(p=>p.k.status===0&&p.x);
  const r={};
  for(const m of kennListe()){
    const v=ok.map(p=>kwert(p,m)).filter(x=>isFinite(x));
    if(!v.length)continue;
    const n=v.length,mw=v.reduce((a,b)=>a+b,0)/n,s=n>1?Math.sqrt(v.reduce((a,b)=>a+(b-mw)*(b-mw),0)/(n-1)):NaN;
    const med=median(v);
    r[m[0]]={n,m:mw,s,min:Math.min(...v),max:Math.max(...v),med,mad:median(v.map(x=>Math.abs(x-med)))};
  }
  return {r,n:ok.length,riss:ok.filter(p=>p.a.riss).length};
}
// Mittel, SD, ES einer Werteliste (NaN zählen nicht)
function kurzStat(a){
  a=a.filter(x=>isFinite(x));
  const n=a.length;if(!n)return null;
  const mw=a.reduce((s,x)=>s+x,0)/n;
  return {n,mw,s:n>1?Math.sqrt(a.reduce((s,x)=>s+(x-mw)*(x-mw),0)/(n-1)):NaN,es:Math.max(...a)-Math.min(...a)};
}

// ---------- Sortierung: Klasse A / B / Ausschuss (C) je gültiger Pressung ----------
// Grenzen in der Einheit des Getters (Kräfte in N); Bezug = Median der gültigen Pressungen oder fester Sollwert
let SI=null;
const sortListe=()=>kennListe().filter(m=>m[0]!=="v0"&&m[0]!=="cbto");
function sortKw(){const l=sortListe();return l.find(m=>m[0]===Z.sort.kw)||l[0];}
function sortBerechnen(){
  const m=sortKw(),so=Z.sort;
  const v=[...pressen.values()].filter(p=>p.k.status===0&&p.x).map(p=>m[4](p)).filter(endlich);
  const ref=so.modus==="abs"?(Number.isFinite(so.soll)?so.soll:NaN):(v.length>=3?median(v):NaN);
  const a=Math.abs(+so.a)||0,b=Math.max(Math.abs(+so.b)||0,a);
  SI={m,ref,a,b,n:v.length,ok:isFinite(ref)&&ref!==0&&b>0};
  if(SI.ok){const w=Math.abs(ref);SI.aLo=ref-w*a/100;SI.aHi=ref+w*a/100;SI.bLo=ref-w*b/100;SI.bHi=ref+w*b/100;}
  return SI;
}
function klasseVon(v){if(!SI||!SI.ok||!endlich(v))return "";return v>=SI.aLo&&v<=SI.aHi?"A":v>=SI.bLo&&v<=SI.bHi?"B":"C";}
function klasse(p){
  if(!SI||!SI.ok||!p.x||p.k.status)return "";
  if(p.a.riss)return "C";
  return klasseVon(SI.m[4](p));
}
const klName=k=>k==="C"?T("Ausschuss"):k||"–";
const klChip=k=>k?'<span class="kls '+k+'">'+klName(k)+'</span>':'–';
function klZaehlen(){const c={A:0,B:0,C:0};for(const p of pressen.values()){const k=klasse(p);if(k)c[k]++;}return c;}
function sortZeigen(){
  const so=Z.sort,l=sortListe(),sel=$("soKw"),m=sortKw(),f=istF(m[2])?E.f:1,ae=document.activeElement;
  sel.innerHTML=l.map(x=>'<option value="'+x[0]+'">'+esc(x[1])+'</option>').join("");
  sel.value=m[0];
  $("soModus").value=so.modus==="abs"?"abs":"rel";
  $("soEinh").textContent=keinheit(m[2]);
  if(ae!==$("soSoll"))$("soSoll").value=Number.isFinite(so.soll)?+(so.soll*f).toFixed(kstellen(m)+1):"";
  if(ae!==$("soA"))$("soA").value=so.a;
  if(ae!==$("soB"))$("soB").value=so.b;
  $("soTon").checked=!!lsLesen("wz_ton",true);
  for(const id of ["soKw","soModus","soA","soB"])$(id).disabled=!zSit;
  $("soSoll").disabled=!zSit||so.modus!=="abs";
  const si=SI,d=kstellen(m),u=keinheit(m[2]),fv=v=>fmt(v*f,d);
  $("soInfo").innerHTML=!zSit?T("Kein Los aktiv."):!si.ok?(so.modus==="abs"?T("Sollwert eingeben."):T("Bezug Median: ab 3 gültigen Patronen.")):
    T("Bezug {0} {1}",fv(si.ref),u)+(so.modus==="rel"?" ("+T("Median aus {0} Patronen",si.n)+")":"")+'<br>'+
    klChip("A")+' '+fv(si.aLo)+" … "+fv(si.aHi)+" · "+klChip("B")+' '+fv(si.bLo)+" … "+fv(si.bHi)+" "+u+" · "+T("außerhalb: Ausschuss");
  const c=klZaehlen();
  $("soZahl").innerHTML=si.ok?klChip("A")+' '+c.A+' · '+klChip("B")+' '+c.B+' · '+klChip("C")+' '+c.C:"";
}
$("soKw").onchange=()=>{Z.sort.kw=$("soKw").value;Z.sort.soll=null;if(Z.sort.modus==="abs")Z.sort.modus="rel";zSpeichern();anzeigenAktualisieren();};
$("soModus").onchange=()=>{Z.sort.modus=$("soModus").value;if(Z.sort.modus==="abs"&&!Number.isFinite(Z.sort.soll)&&SI&&isFinite(SI.ref))Z.sort.soll=SI.ref;zSpeichern();anzeigenAktualisieren();};
$("soSoll").onchange=()=>{const m=sortKw(),v=zahl($("soSoll").value);Z.sort.soll=isFinite(v)?v/(istF(m[2])?E.f:1):null;zSpeichern();anzeigenAktualisieren();};
$("soA").onchange=$("soB").onchange=()=>{
  const a=zahl($("soA").value),b=zahl($("soB").value);
  if(isFinite(a)&&a>=0)Z.sort.a=a;
  if(isFinite(b)&&b>=0)Z.sort.b=b;
  zSpeichern();anzeigenAktualisieren();
};
$("soTon").onchange=()=>lsSchreiben("wz_ton",$("soTon").checked);
// Ergebnis der neuesten Pressung groß im Ablauf
function urteilZeigen(){
  const el=$("urteil"),nr=Math.max(0,...pressen.keys()),p=pressen.get(nr);
  if(!p||!p.x){el.hidden=true;return;}
  const k=klasse(p),m=SI.m;
  $("urtKl").className="kl "+(p.k.status?"C":k);
  $("urtKl").textContent=p.k.status?"!":k==="C"?"✕":k||"–";
  let t='<b>'+T("Patrone {0}",nr)+'</b>';
  if(zp(nr).h)t+=' · '+T("Hülse {0}",esc(zp(nr).h));
  if(p.k.status)t+=' · <span class="warn">'+T(STATUS[p.k.status]||"?")+'</span>';
  else{
    const v=m[4](p);
    if(endlich(v)){t+='<br>'+esc(m[1])+' <b>'+fmt(istF(m[2])?v*E.f:v,kstellen(m))+'</b> '+keinheit(m[2]);
      if(SI.ok)t+=' ('+(v>=SI.ref?"+":"")+fmt(100*(v-SI.ref)/Math.abs(SI.ref),1)+' %)';}
    if(p.a.riss)t+=' · <span class="warn">⚠ '+T("Rissverdacht")+'</span>';
    if(p.a.komp)t+=' · '+T("Kompression");
  }
  $("urtText").innerHTML=t;
  const gueltig=[...pressen.values()].filter(q=>q.k.status===0).length,los=+Z.lad.los,c=klZaehlen();
  $("urtLos").innerHTML=(los>0?T("Los: {0} von {1}",gueltig,los):T("{0} gültige Patronen",gueltig))+
    (SI.ok?' · A '+c.A+' · B '+c.B+' · '+T("Ausschuss")+' '+c.C:'');
  el.hidden=false;
}

let aktTimer=null;
function spaeterAktualisieren(){clearTimeout(aktTimer);aktTimer=setTimeout(anzeigenAktualisieren,150);}
function anzeigenAktualisieren(){
  clearTimeout(aktTimer);sortBerechnen();
  for(const f of [tabelle,statistik,details,sortZeigen,urteilZeigen,serienZeigen,korrZeigen,vergleichZeigen,ladKurzZeigen,standZeigen])
    try{f();}catch(e){console.error(e);}                    // ein Fehler in einem Teil darf die anderen nicht blockieren
  neuZeichnen=true;
}

// ---------- Status ----------
async function abfragen(){
  try{
    const q=new URLSearchParams({ab:live.n,id:live.id});
    if(ln!==null)q.set("l",ln);
    const ac=new AbortController(),zl=setTimeout(()=>ac.abort(),2500);   // hängt der Pico, nicht ewig warten
    try{
      const r=await fetch("/presse/status?"+q,{cache:"no-store",signal:ac.signal});
      const d=await r.json();
      online=true;offlineSeit=0;
      verarbeiten(d);
    }finally{clearTimeout(zl);}
  }catch(e){online=false;if(!offlineSeit)offlineSeit=Date.now();statusZeigen();}
  setTimeout(abfragen,250);
}
// Verbindung, STOPP-Leiste, Simulationshinweis
function leistenZeigen(){
  const off=!!offlineSeit&&Date.now()-offlineSeit>1200;
  $("offlineBanner").hidden=!off;document.body.classList.toggle("offline",off);
  const faehrt=!off&&!!S&&!!(S.bes||S.pr.lauf);
  $("stoppleiste").hidden=!faehrt;document.body.classList.toggle("faehrt",faehrt);
  if(faehrt)$("stoppText").textContent=TF(S.zust)+(S.pos!==null?" · "+fmt(S.pos,2)+" mm":"")+" · "+fk(S.kraft);
  $("simBanner").hidden=off||!S||!S.sim;
}
setInterval(leistenZeigen,500);
let einrGeprueft=false;
function verarbeiten(d){
  S=d;
  // Erster Start: zum Einrichtungs-Assistenten (einmal je Seitenaufruf geprüft)
  if(!einrGeprueft){einrGeprueft=true;
    let spaeter=false;try{spaeter=sessionStorage.getItem("wz_einr_spaeter")==="1";}catch(e){}
    if(!((d.einr||0)&2)&&!entwickler()&&!spaeter&&!d.bes){location.href="/einrichtung";return;}}
  const p=d.pr;
  if(p.id!==live.id||p.ab===0){live={id:p.id,n:0,s:p.s,d:p.d,y:[],lauf:p.lauf};}
  live.lauf=p.lauf;live.s=p.s;live.d=p.d;
  if(p.ab===live.n){for(const v of p.p)live.y.push(v===null?NaN:v*STUFE);live.n=live.y.length;}
  if(p.lauf||p.p.length)neuZeichnen=true;
  if(d.roh&&(d.roh.id!==roh.id||d.roh.n>roh.n||p.lauf||!roh.ende))rohHolen();
  const id=d.sit?d.sit.id:0;
  sitName=d.sit?d.sit.name:"";
  if(id!==sitId){sitzungLaden(id);listeLaden();}
  else if(d.sit&&d.sit.n>sitN&&!holt)neuePressen(d.sit.n);
  if(d.log)logAufnehmen(d.log);
  ln=d.ln;logGeladen=true;
  ablaufZeigen();statusZeigen();parameterZeigen();leistenZeigen();
}
function statusZeigen(){
  const el=$("status");
  $("losName").textContent=sitName||T("kein Los");
  if(!online||!S){el.innerHTML='<span class="chip fehler"><span class="punkt aus"></span>'+T("keine Verbindung")+'</span>';
    $("lvKraft").textContent="–";$("lvZust").textContent=T("keine Verbindung");$("lvPos").textContent="–";return;}
  $("lvKraft").innerHTML=fmt(kr(S.kraft),E.d+1)+'<i>'+E.n+'</i>';
  $("lvZust").innerHTML=(S.alarm?'<span class="warn">ALARM</span> · ':'')+(S.sim?'<span class="warn">'+T("Simulation")+'</span> · ':'')+'<b>'+esc(TF(S.zust))+'</b>';
  $("lvPos").textContent=S.pos!==null?fmt(S.pos,3):"–";
  el.innerHTML='<span class="chip '+(S.ok?'gut':'fehler')+'"><span class="punkt'+(S.ok?'':' aus')+'"></span>'+fmt(S.rate,0)+' SPS</span>'+
    (S.alarm?'<span class="chip fehler">ALARM</span>':'')+(S.sim?'<span class="chip warn">'+T("Simulation")+'</span>':'');
}
function schritt(n,ok,text){$("s"+n).classList.toggle("ok",ok);$("s"+n+"t").innerHTML=text;}
function ablaufZeigen(){
  const d=S;
  const nahNull=Math.abs(d.kraft)<Math.max(0.5,d.par.kontakt*0.5);
  if(document.activeElement!==$("sim"))$("sim").checked=!!d.sim;
  schritt(1,d.ok&&(d.kal||d.sim)&&nahNull,!d.ok?'<span class="warn">'+T("ADC misst nicht")+'</span>':
    !d.kal&&!d.sim?T('<span class="warn">Waage nicht kalibriert</span> – <a href="/einrichtung">Einrichtung starten</a>'):
    T("Kraft jetzt: <b>{0}</b>",fk(d.kraft,1))+(nahNull?T(" – tariert"):T(" – mit Matrize „Tara“ drücken")));
  schritt(2,!!d.end.akt,d.end.akt?T("Kontakt {0} mm unter Start, Endpunkt +{1} mm bei {2}",fmt(d.end.tiefe,3),fmt(d.end.ende,4),
    fk(d.end.kraft)):!(d.einr&1)&&!d.sim?T('<span class="warn">Antrieb nicht geprüft</span> – <a href="/einrichtung">Einrichtung starten</a>'):
    T("nach jedem Einschalten nötig – Matrize eingesetzt, keine Patrone"));
  if(d.fw)$("fwStand").textContent=d.fw+" ("+d.fwd+")";
  $("einrStand").innerHTML=d.einr&2?T("Abgeschlossen. Erneut durchlaufen, wenn Wägezelle, Antrieb oder Mechanik geändert wurden."):
    '<span class="warn">'+T("Noch nicht abgeschlossen – Setzen bleibt gesperrt, bis Waage und Antrieb eingerichtet sind.")+'</span>';
  const lad=zSit===sitId?[Z.lad.kaliber,Z.lad.geschoss].filter(Boolean).join(", "):"";
  schritt(3,!!d.sit,d.sit?'<b>'+esc(d.sit.name)+'</b> · '+T("{0} Patronen",d.sit.n)+(lad?'<br>'+esc(lad):''):T("kein Los aktiv"));
  $("start").disabled=!d.bereit;
  $("start").textContent=d.pr.lauf?T("Patrone wird gesetzt …"):Z.nh&&zSit===sitId?T("START · Hülse {0}",Z.nh):"START";
  $("s4t").innerHTML=d.pr.lauf?'<b>'+esc(TF(d.zust))+'</b> …':d.bereit?T("bereit – START drücken (Knopf oder Taster)"):
    '<span class="warn">'+esc(TF(d.grund))+'</span>';
}
// Ladedaten kurz (Setzen) und Kopf der Auswertung
function ladKurzZeigen(){
  const L=zSit&&zSit===sitId?Z.lad:{},z=[];
  const zeile=(t,...w)=>{const v=w.filter(Boolean).join(" · ");if(v)z.push('<dt>'+esc(t)+'</dt><dd>'+esc(v)+'</dd>');};
  zeile(T("Kaliber"),L.kaliber);zeile(T("Geschoss"),L.geschoss,L.gLos&&T("Charge {0}",L.gLos));
  zeile(T("Hülse"),L.huelse,L.hLos&&T("Charge {0}",L.hLos),L.brennungen&&T("{0}× gebrannt",L.brennungen),L.gegluet==="ja"&&T("geglüht"));
  zeile(T("Pulver"),L.pulver,L.ladung);zeile(T("Zündhütchen"),L.zuender);zeile(T("Halsbuchse"),L.buchse);
  zeile(T("CBTO Soll"),L.cbto&&L.cbto+" mm");
  $("ladKurz").innerHTML=z.join("")||'<dt>'+(zSit?T("noch keine Ladedaten"):T("kein Los aktiv"))+'</dt><dd></dd>';
  const gueltig=[...pressen.values()].filter(q=>q.k.status===0).length;
  $("auswTitel").textContent=sitName||T("Auswertung");
  $("auswSub").textContent=zSit?T("{0} gültige Patronen",gueltig)+(+L.los>0?" · "+T("Losgröße {0}",L.los):""):T("kein Los aktiv");
  $("auswLad").textContent=[L.kaliber,L.geschoss,[L.pulver,L.ladung].filter(Boolean).join(" "),L.zuender,L.cbto&&"CBTO "+L.cbto].filter(Boolean).join(" · ");
}

// ---------- Tabelle, Statistik, Details ----------
function statistik(){
  const {r,n,riss}=kennStat();
  let cpk='';
  if(SI&&SI.ok){                                            // Prozessfähigkeit gegen die Grenzen von Klasse B
    const x=r[SI.m[0]],f=istF(SI.m[2])?E.f:1;
    if(x&&x.n>=5&&x.s>0)cpk=' · <span title="'+esc(T("Prozessfähigkeit: Abstand des Mittelwerts zur näheren Grenze von Klasse B in 3 SD. Ab 1,33 fällt kaum eine Patrone aus Klasse B."))+'">Cpk '+
      esc(SI.m[1])+' = <b>'+fmt(Math.min(SI.bHi*f-x.m,x.m-SI.bLo*f)/(3*x.s),2)+'</b></span>';
  }
  $("statSub").innerHTML=T("{0} gültige Patronen (ohne Abbrüche)",n)+(riss?' · <span class="warn">'+T("{0} mit Rissverdacht",riss)+'</span>':'')+cpk;
  if(!n){$("stat").innerHTML="";return;}
  const th=(t,tip)=>'<th title="'+esc(tip)+'">'+t+'</th>';
  let h='<table><tr><th>'+T("Kennwert")+'</th><th>n</th><th>'+T("Mittel")+'</th><th>Median</th>'+th("SD",T("Standardabweichung (σ)"))+th("SD %",T("Standardabweichung in % des Mittelwerts"))+
    th("MAD",T("Mittlere absolute Abweichung vom Median – unempfindlich gegen einzelne Ausreißer"))+'<th>Min</th><th>Max</th>'+th("ES",T("Extreme Spread: Max − Min (Spannweite)"))+'</tr>';
  for(const m of kennListe()){
    const x=r[m[0]];if(!x)continue;
    const d=kstellen(m);
    h+='<tr><td'+tt(m[0])+'>'+m[1]+' ['+keinheit(m[2])+']</td><td>'+x.n+'</td><td><b>'+fmt(x.m,d)+'</b></td><td>'+fmt(x.med,d)+'</td><td>'+fmt(x.s,d+1)+'</td><td>'+
      (x.m!==0&&m[2]!=="%"?fmt(100*x.s/Math.abs(x.m),2):"–")+'</td><td>'+fmt(x.mad,d+1)+'</td><td>'+fmt(x.min,d)+'</td><td>'+fmt(x.max,d)+'</td><td>'+fmt(x.max-x.min,d)+'</td></tr>';
  }
  $("stat").innerHTML=h+'</table>';
}
function tabelle(){
  const F=E.n;
  // Kennwert der Sortierung als eigene Spalte, wenn er nicht ohnehin gezeigt wird
  const sm=SI.m,smZeigen=!["fuege","spitze","steigung","laufruhe","abfall","fend"].includes(sm[0]);
  const mitV=[...pressen.keys()].some(nr=>endlich(zp(nr).v)),vm=mitV?kennListe().find(x=>x[0]==="v0"):null;
  let h='<thead><tr><th></th><th>'+T("Nr")+'</th><th>'+T("Zeit")+'</th><th>'+T("Hülse")+'</th><th>'+T("Klasse")+'</th>'+
    (smZeigen?'<th'+tt(sm[0])+'>'+esc(sm[1])+' '+keinheit(sm[2])+'</th>':'')+
    '<th'+tt("fuege")+'>'+T("Setzkraft max.")+' '+F+'</th><th'+tt("spitze")+'>'+T("Losbrech")+' '+F+'</th><th'+tt("steigung")+'>'+T("Steigung")+' '+F+'/mm</th>'+
    '<th'+tt("laufruhe")+'>'+T("Laufruhe")+' '+F+'</th><th'+tt("abfall")+'>'+T("Abfall")+' %</th><th'+tt("fend")+'>'+T("Fend")+' '+F+'</th>'+
    (mitV?'<th'+tt("v0")+'>v0 '+Z.ve+'</th>':'')+'<th'+tt("status")+'>Status</th></tr></thead><tbody>';
  for(const p of [...pressen.values()].sort((a,b)=>b.k.nr-a.k.nr)){
    const k=p.k,a=p.a,z=zp(k.nr);
    const st=T(STATUS[k.status]||"?")+(k.sim?' (Sim.)':'');
    h+='<tr data-nr="'+k.nr+'"'+(k.nr===auswahl?' class="sel"':'')+'><td><input type="checkbox" title="'+T("Kurve anzeigen")+'"'+
      (versteckt.has(k.nr)?'':' checked')+'></td><td>'+k.nr+(p.rx?' <span class="ok" title="'+T("Rohdaten (jeder Messwert) in diesem Browser")+'">R</span>':'')+'</td><td>'+(k.zeit?new Date(k.zeit*1000).toLocaleTimeString(LOC()):"–")+
      '</td><td>'+esc(z.h||"–")+(z.f?' <span class="warn" title="'+esc(T("Flieger"))+'">✱</span>':'')+'</td><td>'+klChip(klasse(p))+'</td>'+
      (smZeigen?'<td><b>'+fmt(kwert(p,sm),kstellen(sm))+'</b></td>':'')+
      '<td><b>'+fmt(kr(a.fuegeN),E.d)+'</b></td><td>'+fmt(kr(a.spitzeN),E.d)+'</td><td>'+fmt(kr(a.steigung),E.d)+
      '</td><td>'+fmt(kr(a.laufruhe),E.d+1)+'</td><td'+(a.riss?' class="warn"':'')+'>'+fmt(a.abfallPct,1)+(a.riss?' ⚠':'')+
      '</td><td>'+fmt(kr(k.fendN),E.d)+'</td>'+(mitV?'<td>'+fmt(kwert(p,vm),1)+'</td>':'')+'<td'+(k.status?' class="warn"':'')+'>'+st+'</td></tr>';
  }
  $("tab").innerHTML=h+'</tbody>';
  $("tab").querySelectorAll("tbody tr").forEach(tr=>{
    const nr=+tr.dataset.nr;
    tr.querySelector("input").onclick=e=>{e.stopPropagation();if(e.target.checked)versteckt.delete(nr);else versteckt.add(nr);neuZeichnen=true;};
    tr.onclick=()=>waehlen(nr);
  });
}
function waehlen(nr){auswahl=nr;detailsSpaeter=false;if($("details").contains(document.activeElement))document.activeElement.blur();details();tabelle();
  try{standZeigen();}catch(e){console.error(e);}neuZeichnen=true;}
let detailsSpaeter=false;                                    // neu aufbauen, sobald kein Eingabefeld der Details mehr den Fokus hat
$("details").addEventListener("focusout",()=>setTimeout(()=>{
  if(detailsSpaeter&&!$("details").contains(document.activeElement)){detailsSpaeter=false;details();}},0));
// Angaben zur Patrone (Hülse, v0, CBTO, Flieger, Bemerkung) in den Zusatzdaten ablegen
function patroneSetzen(nr,el){
  if(!zSit){meldung(T("Kein Los aktiv."),"warn");return;}
  const f=el.dataset.f,o=Object.assign({},Z.p[nr]);
  if(f==="f"){if(el.checked)o.f=1;else delete o.f;}
  else if(f==="v"||f==="c"){
    const v=zahl(el.value);
    if(isFinite(v)&&v>0)o[f]=f==="v"?Math.round((Z.ve==="fps"?v/FPS_PRO_MS:v)*100)/100:Math.round(v*10000)/10000;
    else delete o[f];
  }else{const v=el.value.trim();if(v)o[f]=v;else delete o[f];}
  if(Object.keys(o).length)Z.p[nr]=o;else delete Z.p[nr];
  zSpeichern();anzeigenAktualisieren();
}
function details(){
  const ae=document.activeElement;
  if(ae&&ae.tagName==="INPUT"&&$("details").contains(ae)){detailsSpaeter=true;return;}
  const p=pressen.get(auswahl);
  if(!p){$("detTitel").textContent=T("Patrone");$("detSub").textContent="";
    $("details").innerHTML="<dt>"+T("Noch keine Patrone ausgewählt.")+"</dt><dd></dd>";kurzwerte();return;}
  const k=p.k,a=p.a,{r}=kennStat(),liste=kennListe();
  $("detTitel").textContent=T("Patrone {0}",k.nr);
  $("detSub").innerHTML=zeitText(k.zeit)+' · <span class="'+(k.status?'warn':'ok')+'">'+T(STATUS[k.status]||"?")+'</span>'+
    (k.sim?' · <span class="warn">'+T("Simulation")+'</span>':'')+(a.riss?' · <span class="warn">⚠ '+T("Rissverdacht")+'</span>':'');
  // Zeile für einen Kennwert aus der Liste, mit Abweichung zum Sitzungsmittel
  const zeile=(id,zusatz)=>{
    const m=liste.find(x=>x[0]===id);if(!m)return'';
    const v=kwert(p,m),d=kstellen(m),x=r[id];
    let abw='';
    if(x&&x.n>=2&&isFinite(v)&&!k.status){const dv=v-x.m;
      abw='<i>'+(dv>=0?"+":"")+fmt(dv,d)+(x.m&&m[2]!=="%"?' ('+(dv>=0?"+":"")+fmt(100*dv/Math.abs(x.m),1)+' %)':'')+' '+T("zum Mittel")+'</i>';}
    return '<dt'+tt(id)+'>'+m[1]+'</dt><dd><b>'+fmt(v,d)+'</b> '+keinheit(m[2])+(zusatz||'')+abw+'</dd>';
  };
  const bei=mm=>isFinite(mm)?' <i>'+T("bei {0} mm",fmt(mm,3))+'</i>':'';
  const gr=t=>'<div class="gruppe">'+T(t)+'</div>';
  const dt=t=>'<dt>'+T(t)+'</dt>';
  const z=zp(k.nr),ve=Z.ve,ein=(id,f,wert,extra)=>'<input id="'+id+'" data-f="'+f+'" value="'+esc(wert)+'"'+(extra||'')+'>';
  let h=gr("Patrone")+dt("Klasse")+'<dd>'+klChip(klasse(p))+'</dd>'+
    '<dt><label for="dH">'+T("Hülse Nr.")+'</label></dt><dd>'+ein("dH","h",z.h||"",' maxlength="12"')+'</dd>'+
    '<dt'+tt("v0")+'><label for="dV">'+T("v0 [{0}]",ve)+'</label></dt><dd>'+ein("dV","v",endlich(z.v)?zahlEin(ve==="fps"?z.v*FPS_PRO_MS:z.v,1):"",' inputmode="decimal"')+'</dd>'+
    '<dt'+tt("cbto")+'><label for="dC">'+T("CBTO gemessen [mm]")+'</label></dt><dd>'+ein("dC","c",endlich(z.c)?zahlEin(z.c,4):"",' inputmode="decimal"')+'</dd>'+
    '<dt><label for="dF">'+T("Flieger (im Ziel abseits)")+'</label></dt><dd><input type="checkbox" id="dF" data-f="f"'+(z.f?' checked':'')+'></dd>'+
    '<dt><label for="dB">'+T("Bemerkung")+'</label></dt><dd>'+ein("dB","b",z.b||"",' maxlength="60"')+'</dd>';
  h+=gr("Setzen")+zeile("pmittel")+zeile("fuege",bei(a.fuegeMm))+zeile("spitze",bei(a.spitzeMm))+
    zeile("steigung")+zeile("achse")+zeile("laufruhe")+zeile("parbeit")+
    (isFinite(a.p0)?dt("Halsdruck-Fenster")+'<dd>'+T("{0} – {1} mm ab Kontakt",fmt(a.p0,3),fmt(a.p1,3))+'</dd>':'')+
    zeile("abfall",(isFinite(a.abfallN)&&a.abfallN>0?' <i>('+fk(a.abfallN)+bei(a.abfallMm).replace(' <i>',' ').replace('</i>','')+')</i>':''))+
    zeile("komp",a.komp?' <i>'+T("ab {0} mm",fmt(a.kompMm,3))+'</i>':'');
  const fl=fensterListe();
  if(fl.length){h+=gr("Wegfenster ab Kontakt");fl.forEach((_,i)=>{h+=zeile("f"+i);});}
  h+=gr("Setzvorgang")+zeile("kontakt")+zeile("tiefe")+zeile("fend")+
    dt("Höchstkraft gesamt (inkl. Anschlag)")+'<dd>'+fk(k.fmaxN)+bei(k.fmaxMm-(k.kontakt?k.kontaktMm:0))+'</dd>'+
    (k.haltMs?dt("Kraft nach Haltezeit")+'<dd>'+fk(k.fhaltN)+'</dd>'+zeile("relax"):'')+
    (AW.nachg>0?zeile("biegung")+zeile("tiefeKorr"):'')+
    zeile("arbeit")+zeile("zeit")+dt("Zykluszeit")+'<dd>'+fmt(k.zykluszeitS,1)+' s</dd>'+
    dt("Ende durch")+'<dd>'+T(GRUND[k.grund]||"?")+'</dd>'+
    dt("Proben")+'<dd>'+T("{0} bei {1} SPS",k.proben,fmt(k.sps,0))+(k.verloren?' <span class="warn">('+T("{0} verloren",k.verloren)+')</span>':'')+'</dd>'+
    dt("Kurve")+'<dd>'+(p.rx?T("Rohdaten: {0} Punkte, 1 Schritt = {1} µm",p.rx.length,fmt(p.rds*1000,1))+' <button id="rohCsv">'+T("Rohdaten CSV")+'</button>':
      T("Pico: {0} Punkte à {1} µm",p.x?p.x.length:0,fmt(k.d*1000,0)))+'</dd>'+
    dt("Einstellungen")+'<dd>'+T("{0} mm/s, Haltezeit {1} ms",fmt(k.vPress,2),k.haltMs)+'</dd>'+
    '<dt class="einr">'+T("Verwaltung")+'</dt><dd class="einr"><button class="sendet" id="presseLoeschen" title="'+
      T("Patrone aus dem Los löschen: fehlt danach in Diagramm, Statistik und Export")+'">'+T("Patrone löschen")+'</button></dd>';
  $("details").innerHTML=h;
  $("details").querySelectorAll("[data-f]").forEach(el=>{
    el.onchange=()=>patroneSetzen(k.nr,el);
    if(el.type!=="checkbox")el.onkeydown=e=>{if(e.key==="Enter")el.blur();};
    el.disabled=!zSit;
  });
  if($("rohCsv"))$("rohCsv").onclick=()=>rohCsv(p);
  $("presseLoeschen").onclick=()=>presseLoeschen(p);
  kurzwerte();
}
// Einzelne Pressung löschen (Pico: Grabstein im Index, Kurve entfernt; Browser: Rohdaten entfernen)
async function presseLoeschen(p){
  const nr=p.k.nr,sit=sitId;
  if(S&&(S.bes||S.pr.lauf)){meldung(T("Antrieb fährt – erst im Stillstand löschen."),"warn");return;}
  if(!confirm(T("Patrone {0} endgültig löschen?",nr)+"\n"+
    T("Sie fehlt danach in Diagramm, Statistik und Export. Die Nummer wird nicht neu vergeben.")))return;
  if(!await aktion({a:"presse_loeschen",id:sit,nr}))return;
  if(sitId!==sit)return;
  pressen.delete(nr);versteckt.delete(nr);
  dbLoeschen([["roh",rohSchluessel(sit,nr)],["kurve",rohSchluessel(sit,nr)]]);
  if(auswahl===nr){const rest=[...pressen.keys()].filter(n=>n<nr);auswahl=rest.length?Math.max(...rest):Math.max(0,...pressen.keys());}
  ansicht=null;
  allesAuswerten();
  meldung(T("Patrone {0} gelöscht.",nr),"");
}
// Grundwerte der ausgewählten Kurve oben rechts im Diagramm
function kurzwerte(){
  const el=$("kurz"),p=pressen.get(auswahl);
  if(!p){el.hidden=true;return;}
  const k=p.k,a=p.a,liste=kennListe();
  const z=id=>{const m=liste.find(x=>x[0]===id);return m?'<dt'+tt(id)+'>'+m[1].replace(/ \(.*\)$| gesamt$/,"")+'</dt><dd><b>'+fmt(kwert(p,m),kstellen(m))+'</b> '+keinheit(m[2])+'</dd>':'';};
  const st=k.status?'<span class="warn">'+T(STATUS[k.status]||"?")+'</span>':a.riss?'<span class="warn">⚠ '+T("Rissverdacht")+'</span>':'<span class="ok">'+T("abgeschlossen")+'</span>';
  const kl=klasse(p);
  el.innerHTML='<div class="kk">'+T("Patrone {0}",k.nr)+'<span>'+(kl?klChip(kl)+' ':'')+st+(k.sim?' · Sim.':'')+'</span></div>'+
    '<dl>'+z("pmittel")+z("fuege")+z("spitze")+'<dt>'+T("Höchstkraft")+'</dt><dd><b>'+fmt(kr(k.fmaxN),E.d)+'</b> '+E.n+'</dd>'+
    z("fend")+z("tiefe")+z("arbeit")+z("abfall")+'</dl>';
  el.hidden=false;
}
$("kurz").classList.toggle("zu",!!lsLesen("wz_kurzZu",false));
$("kurz").onclick=()=>{const zu=!$("kurz").classList.contains("zu");$("kurz").classList.toggle("zu",zu);lsSchreiben("wz_kurzZu",zu);};

// ---------- Diagramm Kraft über Weg ----------
const cv=$("plot"),ctx=cv.getContext("2d");
const abKontakt=()=>$("xmodus").value==="kontakt";
function versatz(p){return abKontakt()?(p.k.kontakt&&isFinite(p.k.kontaktMm)?p.k.kontaktMm:NaN):0;}
function liveVersatz(){
  if(!abKontakt())return 0;
  const grenze=S?S.par.kontakt:1,lk=ngAktiv()?liveKurve().x:null;
  for(let i=0;i<live.y.length;i++)if(live.y[i]>=grenze)return lk?lk[i]:live.s+i*live.d;
  return NaN;
}
function aktuelleKurven(){
  let ks=[...pressen.values()].filter(p=>p.x&&!versteckt.has(p.k.nr)&&($("abbr").checked||p.k.status===0)&&isFinite(versatz(p)));
  ks.sort((a,b)=>a.k.nr-b.k.nr);
  const z=+$("zeige").value;
  if(z>0)ks=ks.slice(-z);
  const a=pressen.get(auswahl);
  if(a&&a.x&&isFinite(versatz(a))&&!ks.includes(a))ks.push(a);
  return ks;
}
function schrittweite(span,n){const r=span/n,p=Math.pow(10,Math.floor(Math.log10(r))),m=r/p;return (m<1.5?1:m<3.5?2:m<7.5?5:10)*p;}
function bereich(ks){
  let x0=Infinity,x1=-Infinity,y0=0,y1=-Infinity;
  const nk=$("nurKontakt").checked;
  const mit=(x,y,off,kx)=>{for(let i=0;i<x.length;i++){if(!isFinite(y[i]))continue;const xv=x[i]-off;
    if(nk&&isFinite(kx)&&xv<kx-0.3)continue;
    if(xv<x0)x0=xv;if(xv>x1)x1=xv;const v=y[i]*E.f;if(v>y1)y1=v;if(v<y0)y0=v;}};
  for(const p of ks){const off=versatz(p);mit(p.x,p.y,off,p.k.kontakt?p.k.kontaktMm-off:NaN);}
  const lv=liveVersatz();
  if(live.lauf&&live.y.length&&isFinite(lv)){const l=liveKurve();mit(l.x,l.y,lv,NaN);}
  if(!isFinite(x0)){x0=-1;x1=0.2;y1=10;}
  if(x1-x0<0.01){x0-=0.05;x1+=0.05;}
  if(!(y1>y0))y1=y0+10;
  const px=(x1-x0)*0.03;
  return achsenAnwenden({x0:x0-px,x1:x1+px,y0:y0,y1:y1+(y1-y0)*0.08});
}
// Beschriftung an jeder k-ten Gitterlinie: kleinstes k, bei dem die Zahlen mind. minPx auseinanderliegen und
// der Beschriftungsabstand s*k eine runde Zahl (1, 2 oder 5 mal 10^n) ist
function beschriftungsTeiler(s,pxJeSchritt,minPx){
  const rund=v=>{const p=Math.pow(10,Math.floor(Math.log10(v)+1e-9)),m=v/p;return [1,2,5,10].some(q=>Math.abs(m-q)<1e-6);};
  for(let k=1;k<=100000;k++)if(k*pxJeSchritt>=minPx&&rund(s*k))return k;
  return Math.max(1,Math.ceil(minPx/pxJeSchritt));
}
// Nachkommastellen, die ein Beschriftungsabstand braucht (0,25 -> 2, 2,5 -> 1, 5 -> 0)
function stellen(s){for(let d=0;d<4;d++){const v=s*Math.pow(10,d);if(Math.abs(v-Math.round(v))<1e-6)return d;}return 4;}
// rx/ry: festes Raster (Abstand der Gitterlinien), 0 = automatisch
function achsen(c,g,xEinheit,yEinheit,xStellen,rx,ry){
  const st=getComputedStyle(document.documentElement),{L,T,pw,ph,x0,x1,y0,y1}=g;
  const X=v=>L+(v-x0)/(x1-x0)*pw,Y=v=>T+ph-(v-y0)/(y1-y0)*ph;
  c.font="12px system-ui,sans-serif";c.fillStyle=st.getPropertyValue("--leise");c.strokeStyle=st.getPropertyValue("--gitter");c.lineWidth=1;
  let sx=rx>0?rx:schrittweite(x1-x0,8),sy=ry>0?ry:schrittweite(y1-y0,5);
  while((x1-x0)/sx>Math.max(2,pw/4))sx*=10;                          // höchstens eine Gitterlinie je 4 px
  while((y1-y0)/sy>Math.max(2,ph/4))sy*=10;
  // Beschriftung nur an jeder kx-ten (ky-ten) Linie, damit sich die Zahlen nicht überlappen
  const kx=beschriftungsTeiler(sx,sx/(x1-x0)*pw,56),ky=beschriftungsTeiler(sy,sy/(y1-y0)*ph,22);
  const linie=(haupt,f)=>{c.globalAlpha=haupt?1:0.45;c.beginPath();f();c.stroke();c.globalAlpha=1;};
  c.textAlign="center";c.textBaseline="top";
  for(let i=Math.ceil(x0/sx-1e-9);i*sx<=x1+1e-9;i++){
    const v=i*sx+0,x=X(v),haupt=i%kx===0;   // +0: keine -0
    linie(haupt,()=>{c.moveTo(x,T);c.lineTo(x,T+ph);});
    if(haupt)c.fillText(fmt(v,xStellen!==undefined?xStellen:stellen(sx*kx)),x,T+ph+5);}
  c.textAlign="right";c.textBaseline="middle";
  for(let i=Math.ceil(y0/sy-1e-9);i*sy<=y1+1e-9;i++){
    const v=i*sy+0,y=Y(v),haupt=i%ky===0;
    linie(haupt,()=>{c.moveTo(L,y);c.lineTo(L+pw,y);});
    if(haupt)c.fillText(fmt(v,stellen(sy*ky)),L-6,y);}
  c.textAlign="center";c.textBaseline="bottom";c.fillText(xEinheit,L+pw/2,c.canvas.clientHeight-1);
  c.save();c.translate(13,T+ph/2);c.rotate(-Math.PI/2);c.textBaseline="top";c.fillText(yEinheit,0,0);c.restore();
  return {X,Y,st,sx,sy};
}
function leinwand(c){
  const el=c.canvas,dpr=window.devicePixelRatio||1,w=el.clientWidth,h=el.clientHeight;
  if(el.width!==Math.round(w*dpr)||el.height!==Math.round(h*dpr)){el.width=Math.round(w*dpr);el.height=Math.round(h*dpr);}
  c.setTransform(dpr,0,0,dpr,0,0);c.clearRect(0,0,w,h);
  return {w,h};
}
let rasterIst={x:0,y:0};                                     // zuletzt gezeichnetes Raster (Achsen-Dialog)
function zeichnen(){
  requestAnimationFrame(zeichnen);
  if(!neuZeichnen)return;
  neuZeichnen=false;
  zeichnenJetzt();
}
// Diagramme in einer ausgeblendeten Ansicht (Breite 0) nicht zeichnen
const sichtbar=c=>c.clientWidth>40&&c.clientHeight>40;
function zeichnenJetzt(){
  for(const [f,c] of [[trendZeichnen,"trend"],[histZeichnen,"hist"],[korrZeichnen,"korr"],[vglZeichnen,"vgl"]])
    if(sichtbar($(c)))try{f();}catch(e){console.error(e);}   // ein Fehler dort darf das Kraft-Weg-Diagramm nicht blockieren
  if(!sichtbar(cv))return;
  const {w,h}=leinwand(ctx);
  const L=62,R=14,T0=12,B=38,pw=w-L-R,ph=h-T0-B;
  const ks=aktuelleKurven();
  const b=ansicht||bereich(ks);
  geo={L,T:T0,pw,ph,...b};
  const {X,Y,st,sx,sy}=achsen(ctx,geo,abKontakt()?T("Weg ab Kontakt [mm]"):T("Weg [mm]  (0 = Matrizen-Endpunkt, + = tiefer)"),T("Kraft [{0}]",E.n),
    undefined,achsX().raster||0,ACHS.y.e===E.n?ACHS.y.raster||0:0);
  rasterIst={x:sx,y:sy};

  ctx.save();ctx.beginPath();ctx.rect(L,T0,pw,ph);ctx.clip();
  const a=pressen.get(auswahl);
  // Plateaufenster der Auswahl schattieren
  if(a&&a.x&&isFinite(a.a.p0)){
    const off=versatz(a)-(a.k.kontaktMm||0);           // Weg ab Kontakt -> Anzeige
    ctx.fillStyle="rgba("+st.getPropertyValue("--ar")+",.07)";
    ctx.fillRect(X(a.a.p0-off),T0,X(a.a.p1-off)-X(a.a.p0-off),ph);
  }
  if(b.x0<0&&b.x1>0){ctx.setLineDash([5,5]);ctx.strokeStyle=st.getPropertyValue("--linie");ctx.beginPath();ctx.moveTo(X(0),T0);ctx.lineTo(X(0),T0+ph);ctx.stroke();ctx.setLineDash([]);}
  const linie=(x,y,off,farbe,breite,strich)=>{
    ctx.strokeStyle=farbe;ctx.lineWidth=breite;ctx.setLineDash(strich?[6,4]:[]);ctx.beginPath();let auf=false;
    for(let i=0;i<y.length;i++){if(!isFinite(y[i]))continue;const px=X(x[i]-off),py=Y(y[i]*E.f);if(auf)ctx.lineTo(px,py);else{ctx.moveTo(px,py);auf=true;}}
    ctx.stroke();ctx.setLineDash([]);};
  const neueste=Math.max(0,...ks.map(p=>p.k.nr));
  const ar=st.getPropertyValue("--ar"),wr=st.getPropertyValue("--wr"),fr=st.getPropertyValue("--fr"),hell=st.getPropertyValue("--hell");
  for(const p of ks){
    if(p.k.nr===auswahl)continue;
    const farbe="rgba("+(p.k.status?fr+",.55":p.a.riss?wr+",.8":p.k.nr===neueste?ar+",.85":ar+",.28")+")";
    linie(p.x,p.y,versatz(p),farbe,p.k.nr===neueste?1.6:1.1,!!p.k.status);
  }
  if(a&&a.x&&isFinite(versatz(a))){
    const off=versatz(a),ok=a.k.kontaktMm||0,sx=v=>X(v+ok-off);   // sx: Weg ab Kontakt -> Pixel
    const ax=a.rx||a.x,ay=a.ry||a.y;                                  // Auswahl in voller Auflösung
    linie(ax,ay,off,hell,2.4,false);
    const aa=a.a;
    if(isFinite(aa.steigung)){                                       // Plateau-Gerade
      ctx.strokeStyle=st.getPropertyValue("--akzent");ctx.lineWidth=1.5;ctx.setLineDash([4,3]);ctx.beginPath();
      ctx.moveTo(sx(aa.p0),Y((aa.achse+aa.steigung*aa.p0)*E.f));ctx.lineTo(sx(aa.p1),Y((aa.achse+aa.steigung*aa.p1)*E.f));
      ctx.stroke();ctx.setLineDash([]);
    }
    ctx.fillStyle=hell;
    if(isFinite(aa.fuegeN)){ctx.beginPath();ctx.arc(sx(aa.fuegeMm),Y(aa.fuegeN*E.f),4.5,0,7);ctx.fill();}
    if(isFinite(aa.spitzeN)){const px=sx(aa.spitzeMm),py=Y(aa.spitzeN*E.f);
      ctx.beginPath();ctx.moveTo(px,py-9);ctx.lineTo(px-5,py-2);ctx.lineTo(px+5,py-2);ctx.closePath();ctx.fill();}
    if(aa.abfallN>0&&isFinite(aa.abfallMm)){                         // ✕ am Beginn des größten Kraftabfalls
      let fy=NaN;
      for(let i=0;i<ax.length;i++)if(isFinite(ay[i])&&ax[i]-ok>=aa.abfallMm){fy=ay[i];break;}
      if(isFinite(fy)){const px=sx(aa.abfallMm),qy=Y(fy*E.f);
        ctx.strokeStyle=aa.riss?st.getPropertyValue("--fehler"):hell;ctx.lineWidth=2;
        ctx.beginPath();ctx.moveTo(px-5,qy-5);ctx.lineTo(px+5,qy+5);ctx.moveTo(px+5,qy-5);ctx.lineTo(px-5,qy+5);ctx.stroke();}
    }
  }
  const lv=liveVersatz();
  if(live.lauf&&live.y.length&&isFinite(lv)){const l=liveKurve();linie(l.x,l.y,lv,st.getPropertyValue("--warn"),2.2,false);}
  ctx.restore();
}
function mausWerte(e,g,el){const r=el.getBoundingClientRect();const mx=e.clientX-r.left,my=e.clientY-r.top;
  return {mx,my,x:g.x0+(mx-g.L)/g.pw*(g.x1-g.x0),y:g.y1-(my-g.T)/g.ph*(g.y1-g.y0)};}
let zieh=null;
cv.addEventListener("wheel",e=>{
  if(!geo)return;e.preventDefault();
  const m=mausWerte(e,geo,cv),k=e.deltaY>0?1.25:0.8,b=geo;
  ansicht={x0:m.x-(m.x-b.x0)*k,x1:m.x+(b.x1-m.x)*k,y0:e.shiftKey?b.y0:m.y-(m.y-b.y0)*k,y1:e.shiftKey?b.y1:m.y+(b.y1-m.y)*k};
  neuZeichnen=true;
},{passive:false});
cv.addEventListener("pointerdown",e=>{if(!geo||e.button!==0)return;zieh={cx:e.clientX,cy:e.clientY,b:{x0:geo.x0,x1:geo.x1,y0:geo.y0,y1:geo.y1},weg:0};cv.setPointerCapture(e.pointerId);});
cv.addEventListener("pointermove",e=>{
  if(geo){const m=mausWerte(e,geo,cv);$("maus").textContent=T("Weg {0} mm · Kraft {1}",fmt(m.x,3),fmt(m.y,E.d)+" "+E.n);}
  if(!zieh)return;
  const dx=e.clientX-zieh.cx,dy=e.clientY-zieh.cy;zieh.weg=Math.max(zieh.weg,Math.abs(dx)+Math.abs(dy));
  if(zieh.weg<4)return;
  const b=zieh.b,fx=(b.x1-b.x0)/geo.pw,fy=(b.y1-b.y0)/geo.ph;
  ansicht={x0:b.x0-dx*fx,x1:b.x1-dx*fx,y0:b.y0+dy*fy,y1:b.y1+dy*fy};neuZeichnen=true;
});
cv.addEventListener("pointerup",e=>{
  const z=zieh;zieh=null;
  if(!z||z.weg>=4||!geo)return;
  // Klick: nächstgelegene Kurve wählen
  const m=mausWerte(e,geo,cv),X=v=>geo.L+(v-geo.x0)/(geo.x1-geo.x0)*geo.pw,Y=v=>geo.T+geo.ph-(v-geo.y0)/(geo.y1-geo.y0)*geo.ph;
  let best=0,bd=16;
  for(const p of aktuelleKurven()){
    const off=versatz(p);
    for(let i=0;i<p.x.length;i++){if(!isFinite(p.y[i]))continue;const px=X(p.x[i]-off);if(Math.abs(px-m.mx)>bd)continue;
      const d=Math.hypot(px-m.mx,Y(p.y[i]*E.f)-m.my);if(d<bd){bd=d;best=p.k.nr;}}
  }
  if(best)waehlen(best);
});
cv.addEventListener("pointercancel",()=>{zieh=null;});
cv.addEventListener("dblclick",()=>{ansicht=null;neuZeichnen=true;});
window.addEventListener("resize",()=>{neuZeichnen=true;});
if(window.ResizeObserver)new ResizeObserver(()=>{neuZeichnen=true;}).observe($("plotfl"));

// ---------- Farbschema: "" = wie das System, "hell", "dunkel" (gilt für alle Seiten, im Browser gespeichert) ----------
const dunkelSystem=window.matchMedia?window.matchMedia("(prefers-color-scheme: dark)"):null;
function themaIst(){const t=document.documentElement.dataset.thema||"";return t||(dunkelSystem&&!dunkelSystem.matches?"hell":"dunkel");}
function themaSetzen(t){
  if(t)document.documentElement.dataset.thema=t;else delete document.documentElement.dataset.thema;
  try{localStorage.setItem("wz_thema",t);}catch(e){}
  document.querySelectorAll(".themawahl button").forEach(b=>b.classList.toggle("aktiv",b.dataset.t===t));
  neuZeichnen=true;
}
document.querySelectorAll(".themawahl button").forEach(b=>b.onclick=()=>themaSetzen(b.dataset.t));
$("themaKnopf").onclick=()=>themaSetzen(themaIst()==="dunkel"?"hell":"dunkel");
if(dunkelSystem&&dunkelSystem.addEventListener)dunkelSystem.addEventListener("change",()=>{neuZeichnen=true;});
themaSetzen(document.documentElement.dataset.thema||"");

// ---------- Entwicklermodus: Simulation, Waage & Antrieb, Protokoll (gilt für alle Seiten, im Browser gespeichert) ----------
function entwickler(){try{return localStorage.getItem("wz_entwickler")==="1";}catch(e){return false;}}
function entwSetzen(an){
  try{if(an)localStorage.setItem("wz_entwickler","1");else localStorage.removeItem("wz_entwickler");}catch(e){}
  document.body.classList.toggle("entw",an);$("entw").checked=an;
}
$("entw").onchange=e=>entwSetzen(e.target.checked);
entwSetzen(entwickler());

// ---------- Ansichten Setzen / Auswertung / Einstellungen (Hash; Sprungziele in einer Ansicht öffnen diese) ----------
const SEITEN=["stand","setzen","auswertung","einstellungen"];
const START=document.body.classList.contains("begleiter")?"stand":"setzen";   // Startansicht: im Begleiter der Schießstand
function seiteZeigen(name){
  if(name==="stand"&&START!=="stand")name="setzen";           // Schießstand gibt es nur im Begleiter
  document.querySelectorAll("section.seite").forEach(s=>s.classList.toggle("aktiv",s.dataset.seite===name));
  document.querySelectorAll("nav.haupt a").forEach(a=>a.classList.toggle("aktiv",a.dataset.seite===name));
  neuZeichnen=true;
  if(name==="stand")setTimeout(()=>{try{standZeigen();}catch(e){console.error(e);}},0);
}
function hashAnwenden(){
  const h=decodeURIComponent(location.hash.slice(1));
  if(!h||SEITEN.includes(h)){seiteZeigen(h||START);if(h)window.scrollTo(0,0);return;}
  const el=document.getElementById(h),s=el&&el.closest("section.seite");
  seiteZeigen(s?s.dataset.seite:START);
  if(el)setTimeout(()=>el.scrollIntoView({behavior:"smooth",block:"start"}),0);
}
window.addEventListener("hashchange",hashAnwenden);
hashAnwenden();
$("losKnopf").onclick=()=>sitzDialog();

// ---------- Trend über die Pressungen ----------
const tcv=$("trend"),tctx=tcv.getContext("2d");
function trendAuswahl(){
  const sel=$("trendWert"),alt=sel.value||lsLesen("wz_trend","fuege");
  sel.innerHTML=kennListe().map(m=>'<option value="'+m[0]+'">'+esc(m[1])+'</option>').join("");
  sel.value=[...sel.options].some(o=>o.value===alt)?alt:"fuege";
}
function trendPunkte(){
  const m=kennListe().find(x=>x[0]===$("trendWert").value);
  if(!m)return {m:null,pk:[]};
  const pk=[...pressen.values()].filter(p=>p.k.status===0&&p.x).map(p=>({nr:p.k.nr,v:kwert(p,m),riss:p.a.riss,kl:klasse(p)}))
    .filter(q=>isFinite(q.v)).sort((a,b)=>a.nr-b.nr);
  return {m,pk};
}
function trendZeichnen(){
  const {w,h}=leinwand(tctx);
  const {m,pk}=trendPunkte();
  tgeo=null;
  if(!m||!pk.length){tctx.fillStyle=getComputedStyle(document.documentElement).getPropertyValue("--leise");tctx.font="13px system-ui,sans-serif";tctx.fillText(T("noch keine ausgewerteten Patronen"),70,40);return;}
  const n=pk.length,mw=pk.reduce((a,q)=>a+q.v,0)/n,s=n>1?Math.sqrt(pk.reduce((a,q)=>a+(q.v-mw)*(q.v-mw),0)/(n-1)):0;
  let y0=Math.min(...pk.map(q=>q.v)),y1=Math.max(...pk.map(q=>q.v));
  if(n>=3){y0=Math.min(y0,mw-3*s);y1=Math.max(y1,mw+3*s);}
  const sk=SI&&SI.ok&&SI.m[0]===m[0],sf=istF(m[2])?E.f:1;   // Kennwert der Sortierung: Klassengrenzen zeigen
  if(sk){y0=Math.min(y0,SI.bLo*sf);y1=Math.max(y1,SI.bHi*sf);}
  if(!(y1>y0)){y0-=1;y1+=1;}
  const pad=(y1-y0)*0.08;
  const L=62,R=14,T0=10,B=34;
  tgeo={L,T:T0,pw:w-L-R,ph:h-T0-B,x0:pk[0].nr-0.5,x1:pk[n-1].nr+0.5,y0:y0-pad,y1:y1+pad,pk};
  const {X,Y,st}=achsen(tctx,tgeo,T("Patrone Nr."),m[1]+" ["+keinheit(m[2])+"]",0);
  tctx.save();tctx.beginPath();tctx.rect(L,T0,tgeo.pw,tgeo.ph);tctx.clip();
  const hl=(v,strich)=>{tctx.strokeStyle=st.getPropertyValue("--akzent");tctx.lineWidth=1;tctx.setLineDash(strich?[5,4]:[]);
    tctx.beginPath();tctx.moveTo(L,Y(v));tctx.lineTo(L+tgeo.pw,Y(v));tctx.stroke();tctx.setLineDash([]);};
  hl(mw,false);
  if(n>=3&&s>0){hl(mw+3*s,true);hl(mw-3*s,true);}
  if(sk){
    const gl=(v,farbe)=>{tctx.strokeStyle=farbe;tctx.lineWidth=1.2;tctx.setLineDash([2,3]);tctx.beginPath();tctx.moveTo(L,Y(v*sf));tctx.lineTo(L+tgeo.pw,Y(v*sf));tctx.stroke();tctx.setLineDash([]);};
    gl(SI.aLo,st.getPropertyValue("--ok"));gl(SI.aHi,st.getPropertyValue("--ok"));
    gl(SI.bLo,st.getPropertyValue("--warn"));gl(SI.bHi,st.getPropertyValue("--warn"));
  }
  tctx.strokeStyle="rgba("+st.getPropertyValue("--ar")+",.35)";tctx.lineWidth=1;tctx.beginPath();
  pk.forEach((q,i)=>{const x=X(q.nr),y=Y(q.v);if(i)tctx.lineTo(x,y);else tctx.moveTo(x,y);});tctx.stroke();
  const KF={A:"--ok",B:"--warn",C:"--fehler"};
  for(const q of pk){
    const aus=n>=3&&s>0&&Math.abs(q.v-mw)>3*s;
    tctx.fillStyle=q.nr===auswahl?st.getPropertyValue("--hell"):sk&&q.kl?st.getPropertyValue(KF[q.kl]):(q.riss||aus)?st.getPropertyValue("--warn"):st.getPropertyValue("--akzent");
    tctx.beginPath();tctx.arc(X(q.nr),Y(q.v),q.nr===auswahl?5:3.2,0,7);tctx.fill();
  }
  tctx.restore();
  const d=kstellen(m);
  $("trendSub").textContent=T("Mittel")+" "+fmt(mw,d)+" · σ "+fmt(s,d+1)+" "+keinheit(m[2])+" · n = "+n+
    " · "+(sk?T("gestrichelt: ±3σ, gepunktet: Grenzen Klasse A und B, Farbe = Klasse · Klick: Patrone auswählen"):
    T("gestrichelt: ±3σ, orange: außerhalb ±3σ oder Rissverdacht · Klick: Patrone auswählen"));
}
tcv.addEventListener("click",e=>{
  if(!tgeo)return;
  const m=mausWerte(e,tgeo,tcv);
  let best=0,bd=Infinity;
  for(const q of tgeo.pk){const d=Math.abs(q.nr-m.x);if(d<bd){bd=d;best=q.nr;}}
  if(best&&bd<Math.max(1,(tgeo.x1-tgeo.x0)/40))waehlen(best);
});

// ---------- Verteilung des Kennwerts der Sortierung (Histogramm mit Klassengrenzen) ----------
const hctx=$("hist").getContext("2d");
const KLFARBE={A:"--ok",B:"--warn",C:"--fehler","":"--akzent"};
function leerText(c,t){c.fillStyle=getComputedStyle(document.documentElement).getPropertyValue("--leise");c.font="13px system-ui,sans-serif";c.fillText(t,70,40);}
function histZeichnen(){
  const {w,h}=leinwand(hctx);
  if(!SI)sortBerechnen();
  const m=SI.m,f=istF(m[2])?E.f:1,d=kstellen(m),u=keinheit(m[2]);
  const v=[...pressen.values()].filter(p=>p.k.status===0&&p.x).map(p=>m[4](p)).filter(endlich).map(x=>x*f);
  if(v.length<2){leerText(hctx,T("noch keine ausgewerteten Patronen"));$("histSub").textContent="";return;}
  let x0=Math.min(...v),x1=Math.max(...v);
  if(SI.ok){x0=Math.min(x0,SI.bLo*f);x1=Math.max(x1,SI.bHi*f);}
  if(!(x1>x0)){x0-=1;x1+=1;}
  const nb=Math.max(6,Math.min(30,Math.round(1.5*Math.sqrt(v.length))+3)),bw=(x1-x0)/nb,zahlen=new Array(nb).fill(0);
  for(const x of v)zahlen[Math.min(nb-1,Math.floor((x-x0)/bw))]++;
  const ymax=Math.max(...zahlen),st=getComputedStyle(document.documentElement);
  const L=46,R=14,T0=10,B=34,g={L,T:T0,pw:w-L-R,ph:h-T0-B,x0:x0-bw/2,x1:x1+bw/2,y0:0,y1:ymax*1.15+0.5};
  const {X,Y}=achsen(hctx,g,m[1]+" ["+u+"]",T("Anzahl"),undefined,0,ymax<=12?1:0);
  hctx.save();hctx.beginPath();hctx.rect(L,T0,g.pw,g.ph);hctx.clip();
  for(let i=0;i<nb;i++){
    if(!zahlen[i])continue;
    const a=x0+i*bw;
    hctx.fillStyle=st.getPropertyValue(KLFARBE[klasseVon((a+bw/2)/f)]);hctx.globalAlpha=0.75;
    hctx.fillRect(X(a)+1,Y(zahlen[i]),Math.max(1,X(a+bw)-X(a)-2),Y(0)-Y(zahlen[i]));
  }
  hctx.globalAlpha=1;
  const vl=(x,farbe,strich)=>{hctx.strokeStyle=farbe;hctx.lineWidth=1.4;hctx.setLineDash(strich);hctx.beginPath();hctx.moveTo(X(x),T0);hctx.lineTo(X(x),T0+g.ph);hctx.stroke();hctx.setLineDash([]);};
  if(SI.ok){
    vl(SI.ref*f,st.getPropertyValue("--akzent"),[]);
    for(const [x,c] of [[SI.aLo,"--ok"],[SI.aHi,"--ok"],[SI.bLo,"--warn"],[SI.bHi,"--warn"]])vl(x*f,st.getPropertyValue(c),[4,3]);
  }
  hctx.restore();
  const s=kurzStat(v);
  $("histSub").textContent="n = "+s.n+" · "+T("Mittel")+" "+fmt(s.mw,d)+" · Median "+fmt(median(v),d)+" · SD "+fmt(s.s,d+1)+" · ES "+fmt(s.es,d)+" "+u;
}

// ---------- Serien: Kennwert der Sortierung (und v0) je N gültige Pressungen ----------
$("serieN").onchange=()=>{const n=Math.round(zahl($("serieN").value));if(n>=2&&n<=100){lsSchreiben("wz_serie",n);serienZeigen();}};
function serienZeigen(){
  const N=Math.max(2,Math.min(100,Math.round(+lsLesen("wz_serie",10))||10));
  if(document.activeElement!==$("serieN"))$("serieN").value=N;
  const ok=[...pressen.values()].filter(p=>p.k.status===0&&p.x).sort((a,b)=>a.k.nr-b.k.nr);
  if(ok.length<2){$("serien").innerHTML='<div class="sub">'+T("noch keine ausgewerteten Patronen")+'</div>';return;}
  const m=SI.m,d=kstellen(m),vm=kennListe().find(x=>x[0]==="v0"),mitV=ok.some(p=>isFinite(kwert(p,vm)));
  let h='<table><thead><tr><th>'+T("Serie")+'</th><th>'+T("Patronen")+'</th><th>n</th><th'+tt(m[0])+'>'+esc(m[1])+' ['+keinheit(m[2])+']</th><th>SD</th><th>ES</th>'+
    (mitV?'<th>v0 ['+Z.ve+']</th><th>SD v0</th><th>ES v0</th>':'')+'<th>A / B / '+T("Ausschuss")+'</th></tr></thead><tbody>';
  for(let i=0;i<ok.length;i+=N){
    const g=ok.slice(i,i+N),a=kurzStat(g.map(p=>kwert(p,m))),v=mitV?kurzStat(g.map(p=>kwert(p,vm))):null,c={A:0,B:0,C:0};
    for(const p of g){const k=klasse(p);if(k)c[k]++;}
    h+='<tr><td>'+(i/N+1)+'</td><td>'+g[0].k.nr+' – '+g[g.length-1].k.nr+'</td><td>'+g.length+'</td><td><b>'+(a?fmt(a.mw,d):"–")+'</b></td><td>'+
      (a?fmt(a.s,d+1):"–")+'</td><td>'+(a?fmt(a.es,d):"–")+'</td>'+
      (mitV?'<td>'+(v?fmt(v.mw,1):"–")+'</td><td>'+(v?fmt(v.s,1):"–")+'</td><td>'+(v?fmt(v.es,1):"–")+'</td>':'')+
      '<td>'+(SI.ok?c.A+' / '+c.B+' / '+c.C:"–")+'</td></tr>';
  }
  $("serien").innerHTML=h+'</tbody></table>';
}

// ---------- Korrelation Kennwert ↔ Mündungsgeschwindigkeit ----------
const kctx=$("korr").getContext("2d");
let kgeo=null;
$("korrWert").onchange=()=>{lsSchreiben("wz_korr",$("korrWert").value);neuZeichnen=true;};
$("vEinheit").onchange=()=>{if(!zSit)return;Z.ve=$("vEinheit").value==="fps"?"fps":"m/s";zSpeichern();trendAuswahl();anzeigenAktualisieren();};
function korrZeigen(){
  const sel=$("korrWert"),l=sortListe(),alt=lsLesen("wz_korr","")||Z.sort.kw;
  sel.innerHTML=l.map(m=>'<option value="'+m[0]+'">'+esc(m[1])+'</option>').join("");
  sel.value=l.some(m=>m[0]===alt)?alt:sortKw()[0];
  $("vEinheit").value=Z.ve;$("vEinheit").disabled=!zSit;$("chronoOeffnen").disabled=!zSit;
}
function korrDaten(){
  const l=kennListe(),m=l.find(x=>x[0]===$("korrWert").value)||sortKw(),vm=l.find(x=>x[0]==="v0");
  const alle=[...pressen.values()].filter(p=>p.k.status===0&&p.x);
  const pk=alle.map(p=>({nr:p.k.nr,x:kwert(p,m),y:kwert(p,vm),kl:klasse(p),fl:!!zp(p.k.nr).f})).filter(q=>isFinite(q.x)&&isFinite(q.y));
  return {m,vm,pk,alle};
}
function korrZeichnen(){
  leinwand(kctx);kgeo=null;
  if(!SI)sortBerechnen();
  const w=kctx.canvas.clientWidth,h=kctx.canvas.clientHeight;
  const {m,vm,pk,alle}=korrDaten(),st=getComputedStyle(document.documentElement);
  // SD der Geschwindigkeit: alle, nur Klasse A, ohne Ausschuss
  const vs=sel=>kurzStat(alle.filter(sel).map(p=>kwert(p,vm)));
  const va=vs(()=>true),vA=vs(p=>klasse(p)==="A"),vAB=vs(p=>{const k=klasse(p);return k==="A"||k==="B";});
  const sdText=va&&va.n>=2?T("SD v0: alle {0} (n {1})",fmt(va.s,1),va.n)+(SI.ok&&vA&&vA.n>=2?" · "+T("Klasse A {0} (n {1})",fmt(vA.s,1),vA.n):"")+
    (SI.ok&&vAB&&vAB.n>=2?" · "+T("A+B {0} (n {1})",fmt(vAB.s,1),vAB.n):"")+" "+Z.ve:"";
  if(pk.length<3){
    leerText(kctx,T("Mindestens 3 Patronen mit v0 nötig"));
    $("korrSub").textContent=T("Geschwindigkeiten mit „Chronograph importieren …“ übernehmen oder in den Details der Patrone eintragen.")+(sdText?" "+sdText:"");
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
  const {X,Y}=achsen(kctx,kgeo,m[1]+" ["+keinheit(m[2])+"]","v0 ["+Z.ve+"]");
  kctx.save();kctx.beginPath();kctx.rect(L,T0,kgeo.pw,kgeo.ph);kctx.clip();
  if(isFinite(b)){kctx.strokeStyle=st.getPropertyValue("--akzent");kctx.lineWidth=1.3;kctx.setLineDash([5,4]);kctx.beginPath();
    kctx.moveTo(X(kgeo.x0),Y(my+b*(kgeo.x0-mx)));kctx.lineTo(X(kgeo.x1),Y(my+b*(kgeo.x1-mx)));kctx.stroke();kctx.setLineDash([]);}
  for(const q of pk){
    kctx.fillStyle=q.nr===auswahl?st.getPropertyValue("--hell"):st.getPropertyValue(KLFARBE[q.kl]);
    kctx.beginPath();kctx.arc(X(q.x),Y(q.y),q.nr===auswahl?5.5:3.6,0,7);kctx.fill();
    if(q.fl){kctx.strokeStyle=st.getPropertyValue("--fehler");kctx.lineWidth=1.6;kctx.beginPath();kctx.arc(X(q.x),Y(q.y),7,0,7);kctx.stroke();}
  }
  kctx.restore();
  $("korrSub").textContent="n = "+n+" · r = "+fmt(r,2)+" · R² = "+fmt(r*r,2)+" · "+
    T("Steigung {0} {1} je {2}",fmt(b,istF(m[2])?2:3),Z.ve,keinheit(m[2]))+(sdText?" · "+sdText:"")+" · "+T("Ring: Flieger · Klick: Patrone auswählen");
}
$("korr").addEventListener("click",e=>{
  if(!kgeo)return;
  const r=$("korr").getBoundingClientRect(),mx=e.clientX-r.left,my=e.clientY-r.top;
  const X=v=>kgeo.L+(v-kgeo.x0)/(kgeo.x1-kgeo.x0)*kgeo.pw,Y=v=>kgeo.T+kgeo.ph-(v-kgeo.y0)/(kgeo.y1-kgeo.y0)*kgeo.ph;
  let best=0,bd=14;
  for(const q of kgeo.pk){const d=Math.hypot(X(q.x)-mx,Y(q.y)-my);if(d<bd){bd=d;best=q.nr;}}
  if(best)waehlen(best);
});

// ---------- Chronograph-Import (CSV: Garmin Xero, LabRadar, eigene Listen) ----------
let CH=null;
function chronoLesen(text){
  const zeilen=text.split(/\r?\n/).map(z=>z.trim()).filter(z=>z);
  if(!zeilen.length)return null;
  let sep=",",best=-1;                                       // Trennzeichen: in den meisten Zeilen vorhanden
  for(const c of [";","\t",","]){const n=zeilen.filter(z=>z.includes(c)).length;if(n>best){best=n;sep=c;}}
  const teilen=z=>{const o=[];let akt="",q=false;
    for(const ch of z){if(ch==='"'){q=!q;continue;}if(ch===sep&&!q){o.push(akt.trim());akt="";}else akt+=ch;}
    o.push(akt.trim());return o;};
  const zeilenT=zeilen.map(teilen);
  // Dezimalzeichen der Datei: aus eindeutigen Zahlen ("1.014,3", "0,8" bzw. "1,014.3", "0.8") abgezählt;
  // ohne Hinweis bei ; oder Tab das Komma, bei , der Punkt. Garmin Xero (deutsch) schreibt , als Trennzeichen
  // und "1.014,3" in Anführungszeichen.
  const roh=s=>String(s===undefined?"":s).replace(/[\s'’]/g,"");
  let de=0,en=0;
  for(const r of zeilenT)for(const x of r){
    const s=roh(x);
    if(/^[-+]?\d{1,3}(\.\d{3})+,\d+$/.test(s)||/^[-+]?\d+,(\d{1,2}|\d{4,})$/.test(s))de++;
    else if(/^[-+]?\d{1,3}(,\d{3})+\.\d+$/.test(s)||/^[-+]?\d+\.(\d{1,2}|\d{4,})$/.test(s))en++;
  }
  const komma=de>en||(de===en&&sep!==",");                   // true: Komma ist das Dezimalzeichen
  const num=s=>{
    s=roh(s);
    s=komma?s.replace(/\./g,"").replace(",","."):s.replace(/,/g,"");   // Tausendertrennzeichen weg
    return /^[-+]?\d+(\.\d+)?$/.test(s)?parseFloat(s):NaN;
  };
  // Schusszeilen: erstes Feld ist die Schussnummer; sonst alle Zeilen mit mindestens einer Zahl
  let daten=zeilenT.filter(r=>r.length>1&&/^\d+$/.test(r[0]));
  if(daten.length<2)daten=zeilenT.filter(r=>r.some(x=>isFinite(num(x))));
  if(!daten.length)return null;
  const i0=zeilenT.indexOf(daten[0]);
  let kopfz=[];
  for(let i=i0-1;i>=0;i--)if(zeilenT[i].some(x=>/[A-Za-z]/.test(x))){kopfz=zeilenT[i];break;}
  const breite=Math.max(...daten.map(r=>r.length)),spalten=[];
  for(let c=0;c<breite;c++){
    const v=daten.map(r=>num(r[c])).filter(x=>isFinite(x));
    if(v.length<Math.max(1,daten.length*0.6))continue;
    const mw=v.reduce((a,b)=>a+b,0)/v.length;
    spalten.push({c,name:kopfz[c]||T("Spalte {0}",c+1),mw,plausibel:mw>=150&&mw<=5000});
  }
  return spalten.length?{daten,spalten,num}:null;
}
function chronoAnalysieren(){
  CH=chronoLesen($("chText").value);
  const sel=$("chSpalte");
  if(!CH){sel.innerHTML="";chronoInfo();return;}
  sel.innerHTML=CH.spalten.map(s=>'<option value="'+s.c+'">'+esc(s.name)+' ('+T("Mittel {0}",fmt(s.mw,1))+')</option>').join("");
  const v=CH.spalten.find(s=>s.plausibel&&/speed|veloc|geschw|tempo|v0|vel|fps|mps|m\/s/i.test(s.name))||CH.spalten.find(s=>s.plausibel&&s.c>0)||CH.spalten[0];
  sel.value=String(v.c);
  chronoEinheitRaten();
  const ohne=[...pressen.values()].filter(p=>p.k.status===0&&!endlich(zp(p.k.nr).v)).map(p=>p.k.nr);
  const gueltig=[...pressen.values()].filter(p=>p.k.status===0).map(p=>p.k.nr);
  $("chAb").value=ohne.length?Math.min(...ohne):gueltig.length?Math.min(...gueltig):1;
  chronoInfo();
}
function chronoEinheitRaten(){
  if(!CH)return;
  const s=CH.spalten.find(x=>x.c===+$("chSpalte").value);if(!s)return;
  $("chEinheit").value=/fps|ft\/s|ft\b/i.test(s.name)?"fps":/m\/s|mps/i.test(s.name)?"m/s":s.mw>1300?"fps":"m/s";
}
function chronoZuordnung(){
  if(!CH)return null;
  const c=+$("chSpalte").value,fps=$("chEinheit").value==="fps",ab=Math.round(zahl($("chAb").value))||1;
  const werte=CH.daten.map(r=>{const x=CH.num(r[c]);return isFinite(x)&&x>0?(fps?x/FPS_PRO_MS:x):NaN;});
  const ziel=[...pressen.values()].filter(p=>p.k.status===0&&p.k.nr>=ab).map(p=>p.k.nr).sort((a,b)=>a-b);
  return {werte,ziel,n:Math.min(werte.length,ziel.length)};
}
function chronoInfo(){
  const z=chronoZuordnung();
  $("chOk").disabled=!z||!z.n||!zSit;
  if(!z){$("chInfo").textContent=$("chText").value.trim()?T("Keine Spalte mit Zahlen gefunden."):" ";return;}
  const gut=z.werte.filter(x=>isFinite(x)),s=kurzStat(gut.map(x=>Z.ve==="fps"?x*FPS_PRO_MS:x));
  let t=T("{0} Schüsse gefunden",z.werte.length)+(s?" ("+T("Mittel")+" "+fmt(s.mw,1)+" · SD "+fmt(s.s,1)+" · ES "+fmt(s.es,1)+" "+Z.ve+")":"");
  t+=z.n?" → "+T("Patronen {0} bis {1}",z.ziel[0],z.ziel[z.n-1]):"";
  if(z.werte.length>z.ziel.length)t+=" · "+T("{0} Schüsse mehr als gültige Patronen ab dieser Nummer – der Rest bleibt unberücksichtigt.",z.werte.length-z.ziel.length);
  $("chInfo").textContent=t;
}
$("chronoOeffnen").onclick=()=>{$("chDatei").value="";chronoAnalysieren();$("chronoDlg").showModal();};
$("chDatei").onchange=()=>{const f=$("chDatei").files[0];if(!f)return;const r=new FileReader();r.onload=()=>{$("chText").value=String(r.result);chronoAnalysieren();};r.readAsText(f);};
$("chText").oninput=chronoAnalysieren;
$("chSpalte").onchange=()=>{chronoEinheitRaten();chronoInfo();};
$("chEinheit").onchange=$("chAb").oninput=chronoInfo;
$("chZu").onclick=()=>$("chronoDlg").close();
$("chOk").onclick=()=>{
  const z=chronoZuordnung();if(!z||!z.n||!zSit)return;
  const ueber=$("chUeber").checked;
  if(!Object.values(Z.p).some(o=>endlich(o.v)))Z.ve=$("chEinheit").value==="fps"?"fps":"m/s";   // erste Werte: Einheit der Datei anzeigen
  let n=0;
  for(let i=0;i<z.n;i++){
    const nr=z.ziel[i],v=z.werte[i];
    if(!isFinite(v)||(!ueber&&endlich(zp(nr).v)))continue;
    Z.p[nr]=Object.assign({},Z.p[nr],{v:Math.round(v*100)/100});n++;
  }
  zSpeichern();trendAuswahl();anzeigenAktualisieren();
  $("chronoDlg").close();
  meldung(T("{0} Geschwindigkeiten übernommen.",n),"");
};

// ---------- Schießstand (nur im Begleiter): Patrone für Patrone v0, Flieger, Bemerkung; Standdaten, Gruppen ----------
// Zusatzdaten "stand": {datum, ort, waffe, dist [m], temp [°C], druck [hPa], wind, notiz,
//                       gruppen: [{n: Patronen-Nummern "1-5,7", g: Streukreis [mm], b: Bemerkung}]}
// Die aktuelle Patrone ist die Auswahl der Seite (auswahl); Eingaben gehen über patroneSetzen() wie in den Details.
var stLos=-1;                                                 // Los, für das die erste Patrone schon gewählt wurde
function stFelder(){return [["datum",T("Datum")],["ort",T("Ort")],["waffe",T("Waffe")],["dist",T("Entfernung [m]")],
  ["temp",T("Temperatur [°C]")],["druck",T("Luftdruck [hPa]")],["wind",T("Wind")],["notiz",T("Notiz")]];}
// Funktionen statt const: seiteZeigen() kann sie beim Start aufrufen, bevor dieser Teil des Skripts gelaufen ist
var ST_ZAHL=new Set(["dist","temp","druck"]);
function stD(){return Z.stand&&typeof Z.stand==="object"&&!Array.isArray(Z.stand)?Z.stand:{};}
function stAktiv(){return $("seiteStand").classList.contains("aktiv");}
function vAnzeige(v){return Z.ve==="fps"?v*FPS_PRO_MS:v;}
function stFolge(){
  const o=$("stOrdnung").value,KO={A:0,B:1,C:2},ko=p=>{const k=klasse(p);return k in KO?KO[k]:3;};
  let l=[...pressen.values()].filter(p=>p.k.status===0);
  if($("stOffen").checked)l=l.filter(p=>!endlich(zp(p.k.nr).v)||p.k.nr===auswahl);
  return l.sort((a,b)=>{
    if(o==="h"){const x=zp(a.k.nr).h||"",y=zp(b.k.nr).h||"";
      if(x!==y)return !x?1:!y?-1:x.localeCompare(y,undefined,{numeric:true});}
    else if(o==="kl"&&ko(a)!==ko(b))return ko(a)-ko(b);
    return a.k.nr-b.k.nr;});
}
function stAktuell(){const p=pressen.get(auswahl);return p&&p.k.status===0?p:null;}
function stGehe(schritt){
  const l=stFolge();if(!l.length)return;
  const i=l.findIndex(p=>p.k.nr===auswahl),j=i<0?0:i+schritt;
  if(j<0||j>=l.length){meldung(j<0?T("Das ist die erste Patrone."):T("Das ist die letzte Patrone."),"");return;}
  waehlen(l[j].k.nr);
}
function standZeigen(){
  if(!document.body.classList.contains("begleiter"))return;
  const l=stFolge();
  if(stLos!==sitId&&l.length&&stAktiv()){                     // neues Los: bei der ersten Patrone ohne v0 beginnen
    stLos=sitId;const p=l.find(q=>!endlich(zp(q.k.nr).v))||l[0];
    if(p.k.nr!==auswahl){waehlen(p.k.nr);return;}
  }
  const p=stAktuell(),i=p?l.indexOf(p):-1,z=p?zp(p.k.nr):{},ae=document.activeElement;
  $("stPos").textContent=!l.length?T("keine Patronen"):i>=0?T("Patrone {0} von {1}",i+1,l.length):T("{0} Patronen",l.length);
  $("stNr").textContent=p?T("Nr. {0}",p.k.nr)+(z.h?" · "+T("Hülse {0}",z.h):""):"–";
  const kl=p?klasse(p):"";
  $("stKl").className="kl "+kl;$("stKl").textContent=kl==="C"?"✕":kl||"–";
  let w="";
  if(p&&SI&&SI.m){const m=SI.m,v=m[4](p);
    if(endlich(v)){w=esc(m[1])+' <b>'+fmt(istF(m[2])?v*E.f:v,kstellen(m))+'</b> '+keinheit(m[2]);
      if(SI.ok)w+=' ('+(v>=SI.ref?"+":"")+fmt(100*(v-SI.ref)/Math.abs(SI.ref),1)+' %)';}}
  $("stWert").innerHTML=w;
  $("stVl").textContent=T("v0 [{0}]",Z.ve);
  if(ae!==$("stV"))$("stV").value=endlich(z.v)?zahlEin(vAnzeige(z.v),1):"";
  if(ae!==$("stB"))$("stB").value=z.b||"";
  for(const id of ["stV","stB","stF"])$(id).disabled=!p||!zSit;
  $("stF").setAttribute("aria-pressed",z.f?"true":"false");$("stF").textContent=z.f?T("Flieger ✓"):T("Flieger");
  $("stZurueck").disabled=i<=0;$("stWeiter").disabled=i<0||i>=l.length-1;
  $("stChrono").disabled=!zSit;
  stZahlenZeigen();stDatenZeigen();stGruppenZeigen();
  if(stAktiv())stKurveZeichnen(p);
}
// Geschwindigkeit je Klasse: lohnt sich das Sortieren? (n, Mittel, SD, ES in der Anzeigeeinheit)
function stZahlenZeigen(){
  const gueltig=[...pressen.values()].filter(q=>q.k.status===0);
  const zeile=(name,l)=>{const s=kurzStat(l.map(q=>zp(q.k.nr).v).filter(endlich).map(vAnzeige));
    return s?'<tr><td>'+name+'</td><td>'+s.n+'</td><td><b>'+fmt(s.mw,1)+'</b></td><td>'+fmt(s.s,1)+'</td><td>'+fmt(s.es,1)+'</td></tr>':'';};
  let h=zeile(T("alle"),gueltig);
  for(const k of ["A","B","C"])h+=zeile(klChip(k),gueltig.filter(q=>klasse(q)===k));
  const fl=gueltig.filter(q=>zp(q.k.nr).f).length,offen=gueltig.filter(q=>!endlich(zp(q.k.nr).v)).length;
  $("stZahlen").innerHTML=(h?'<table><thead><tr><th>'+T("Klasse")+'</th><th>n</th><th>'+T("Mittel")+' '+Z.ve+'</th><th>SD</th><th>ES</th></tr></thead><tbody>'+h+'</tbody></table>':
    '<div class="sub">'+T("Noch keine Geschwindigkeiten eingetragen.")+'</div>')+
    '<div class="sub">'+T("{0} ohne v0",offen)+(fl?' · '+T("{0} Flieger",fl):'')+'</div>';
}
function stSetzen(st){
  if(!zSit){meldung(T("Kein Los aktiv."),"warn");return;}
  if(Object.keys(st).length)Z.stand=st;else delete Z.stand;
  zSpeichern();standZeigen();
}
function stDatenZeigen(){
  const d=stD();
  $("stDaten").querySelectorAll("[data-s]").forEach(el=>{
    if(document.activeElement!==el){const v=d[el.dataset.s];el.value=v===undefined||v===null?"":ST_ZAHL.has(el.dataset.s)?zahlEin(v,2):v;}
    el.disabled=!zSit;});
}
$("stDaten").querySelectorAll("[data-s]").forEach(el=>el.onchange=()=>{
  const st=Object.assign({},stD()),k=el.dataset.s,v=ST_ZAHL.has(k)?zahl(el.value):el.value.trim();
  if(ST_ZAHL.has(k)?isFinite(v):v)st[k]=v;else delete st[k];
  stSetzen(st);
});
// Gruppen: Nummernliste "1-5, 7" -> [1,2,3,4,5,7]
function stNummern(t){
  const s=new Set();
  for(const teil of String(t||"").split(/[,;\s]+/)){
    const m=/^(\d+)(?:-(\d+))?$/.exec(teil);if(!m)continue;
    const a=+m[1],b=m[2]?+m[2]:a;
    for(let i=Math.min(a,b);i<=Math.max(a,b)&&s.size<1000;i++)s.add(i);
  }
  return [...s];
}
function stGruppenZeigen(){
  const tab=$("stGrTab");if(tab.contains(document.activeElement))return;
  const d=stD(),gr=Array.isArray(d.gruppen)?d.gruppen:[],moa=+d.dist>0?+d.dist*0.29089:0;   // 1 MOA = 0,29089 mm je m
  $("stGrNeu").disabled=!zSit;
  if(!gr.length){tab.innerHTML="";return;}
  let h='<thead><tr><th>'+T("Patronen")+'</th><th>'+T("Streukreis [mm]")+'</th><th>'+T("Bemerkung")+'</th><th>'+T("Auswertung")+'</th><th></th></tr></thead><tbody>';
  gr.forEach((g,i)=>{
    const nrs=stNummern(g.n).filter(nr=>pressen.has(nr)),s=kurzStat(nrs.map(nr=>zp(nr).v).filter(endlich).map(vAnzeige));
    const kl=klZaehlenVon(nrs),mm=+g.g;
    const aus=[T("{0} Patronen",nrs.length)];
    if(mm>0&&moa)aus.push(fmt(mm/moa,2)+" MOA");
    if(s)aus.push("v0 "+fmt(s.mw,1)+" · SD "+fmt(s.s,1)+" · ES "+fmt(s.es,1)+" "+Z.ve);
    if(kl)aus.push(kl);
    h+='<tr><td><input data-i="'+i+'" data-g="n" value="'+esc(g.n||"")+'" placeholder="1-5"></td>'+
      '<td><input data-i="'+i+'" data-g="g" inputmode="decimal" value="'+(mm>0?zahlEin(mm,1):"")+'"></td>'+
      '<td><input data-i="'+i+'" data-g="b" maxlength="60" value="'+esc(g.b||"")+'"></td>'+
      '<td class="sub">'+aus.join(" · ")+'</td><td><button data-i="'+i+'" data-weg="1" title="'+T("Gruppe entfernen")+'">✕</button></td></tr>';
  });
  tab.innerHTML=h+'</tbody>';
  tab.querySelectorAll("input,button").forEach(el=>el.disabled=!zSit);
}
function klZaehlenVon(nrs){
  const c={A:0,B:0,C:0};for(const nr of nrs){const p=pressen.get(nr),k=p?klasse(p):"";if(k)c[k]++;}
  return ["A","B","C"].filter(k=>c[k]).map(k=>c[k]+"× "+klName(k)).join(", ");
}
function stGruppeAendern(f){
  const st=Object.assign({},stD()),gr=(Array.isArray(st.gruppen)?st.gruppen:[]).map(x=>Object.assign({},x));
  f(gr);
  if(gr.length)st.gruppen=gr;else delete st.gruppen;
  stSetzen(st);
}
$("stGrTab").addEventListener("change",e=>{
  const el=e.target,i=+el.dataset.i,f=el.dataset.g;if(!f)return;
  stGruppeAendern(gr=>{const o=gr[i]||{},v=f==="g"?zahl(el.value):el.value.trim();
    if(f==="g"?isFinite(v)&&v>0:v)o[f]=f==="g"?Math.round(v*10)/10:v;else delete o[f];gr[i]=o;});
  el.blur();
});
$("stGrTab").addEventListener("click",e=>{const b=e.target.closest("button[data-weg]");if(b)stGruppeAendern(gr=>gr.splice(+b.dataset.i,1));});
$("stGrNeu").onclick=()=>stGruppeAendern(gr=>{                // nächste Gruppe schließt an die letzte an (gleiche Größe)
  const l=gr.length?stNummern(gr[gr.length-1].n):[],n=l.length||5,a=l.length?Math.max(...l)+1:1;
  gr.push({n:a+"-"+(a+n-1)});});
// Kurve der aktuellen Patrone über den anderen gültigen Patronen (Weg ab Kontakt)
function stKurveZeichnen(p){
  const cv=$("stKurve"),ctx=cv.getContext("2d"),dpr=window.devicePixelRatio||1,W=cv.clientWidth,H=cv.clientHeight;
  if(!W||!H)return;
  cv.width=Math.round(W*dpr);cv.height=Math.round(H*dpr);ctx.setTransform(dpr,0,0,dpr,0,0);ctx.clearRect(0,0,W,H);
  const st=getComputedStyle(document.documentElement),farbe=n=>st.getPropertyValue(n).trim();
  const l=[...pressen.values()].filter(q=>q.k.status===0&&q.x),ab=q=>q.k.kontakt?q.k.kontaktMm:0;
  if(!l.length)return;
  let x1=0,y1=0;
  for(const q of l){const o=ab(q);for(let i=0;i<q.x.length;i++)if(isFinite(q.y[i])){x1=Math.max(x1,q.x[i]-o);y1=Math.max(y1,q.y[i]);}}
  const x0=-0.2;if(!(x1>x0)||!(y1>0))return;
  const px=x=>6+(x-x0)/(x1-x0)*(W-12),py=y=>H-6-y/y1*(H-12);
  const linie=(q,f,b)=>{ctx.strokeStyle=f;ctx.lineWidth=b;ctx.beginPath();let an=false;const o=ab(q);
    for(let i=0;i<q.x.length;i++){if(!isFinite(q.y[i])||q.x[i]-o<x0){an=false;continue;}
      if(an)ctx.lineTo(px(q.x[i]-o),py(q.y[i]));else{ctx.moveTo(px(q.x[i]-o),py(q.y[i]));an=true;}}
    ctx.stroke();};
  ctx.globalAlpha=0.35;for(const q of l)if(q!==p)linie(q,farbe("--akzent"),1);
  ctx.globalAlpha=1;if(p&&p.x)linie(p,farbe("--hell"),2.5);
}
$("stWeiter").onclick=()=>stGehe(1);
$("stZurueck").onclick=()=>stGehe(-1);
$("stOrdnung").value=lsLesen("wz_st_ordnung","nr");
$("stOrdnung").onchange=()=>{lsSchreiben("wz_st_ordnung",$("stOrdnung").value);standZeigen();};
$("stOffen").onchange=standZeigen;
$("stV").onchange=$("stB").onchange=e=>{const p=stAktuell();if(p)patroneSetzen(p.k.nr,e.target);};
// Enter im v0-Feld: speichern und zur nächsten Patrone, das Feld bleibt für die nächste Eingabe
$("stV").onkeydown=e=>{
  if(e.key!=="Enter")return;
  e.preventDefault();
  const p=stAktuell();if(p)patroneSetzen(p.k.nr,$("stV"));
  $("stV").blur();stGehe(1);$("stV").focus();$("stV").select();
};
$("stB").onkeydown=e=>{if(e.key==="Enter")$("stB").blur();};
$("stF").onclick=()=>{const p=stAktuell();if(p)patroneSetzen(p.k.nr,{dataset:{f:"f"},checked:!zp(p.k.nr).f});};
$("stChrono").onclick=()=>$("chronoOeffnen").click();
window.addEventListener("resize",()=>{if(stAktiv())stKurveZeichnen(stAktuell());});

// ---------- Vergleich zweier Sitzungen ----------
// Kennwerte der Vergleichssitzung mit deren Zusatzdaten (v0) berechnen: Z kurz austauschen
let V={id:0,name:"",pressen:new Map(),z:null,token:0,laed:false,ges:0},vglKurven=null;
function mitZusatz(z,f){const alt=Z;Z=z||zusatzLeer();try{return f();}finally{Z=alt;}}
function vglAuswahl(){
  const sel=$("vglSitz"),alt=sel.value||String(V.id||"");
  sel.innerHTML='<option value="">–</option>'+sitzListe.filter(s=>s.id!==sitId).slice().reverse()
    .map(s=>'<option value="'+s.id+'">'+s.id+' · '+esc(s.name)+' ('+s.n+')</option>').join("");
  if([...sel.options].some(o=>o.value===alt))sel.value=alt;
}
$("vglLaden").onclick=()=>vergleichLaden(+$("vglSitz").value||0);
async function vergleichLaden(id){
  const token=V.token+1;
  V={id,name:(sitzListe.find(s=>s.id===id)||{}).name||"",pressen:new Map(),z:null,token,laed:!!id,ges:0};
  vergleichZeigen();
  if(!id)return;
  try{
    const zr=await fetch("/sitzung/zusatz?id="+id,{cache:"no-store"});
    if(zr.ok)V.z=zusatzUebernehmen(await zr.json());
    const r=await fetch("/sitzung/index?id="+id,{cache:"no-store"}),b=await r.arrayBuffer();
    if(token!==V.token)return;
    const dv=new DataView(b),nrs=[];
    for(let i=0;i<Math.floor(b.byteLength/128);i++){const k=kopf(dv,i*128);if(k.status===0)nrs.push(k.nr);}
    V.ges=nrs.length;
    for(const nr of nrs){
      const p=await kurveHolen(id,nr);
      if(token!==V.token)return;
      if(!p)continue;
      const m=await dbHolen("kurve",rohSchluessel(id,nr));   // Rohkurve aus diesem Browser, falls vorhanden
      if(m&&m.n===p.k.proben&&m.x.length>=2){p.rxo=p.rx=m.x;p.ry=gleit(m.x,m.y,GLAETT_MM);p.rds=1/m.spmm;ngAnwenden(p);auswerten(p);}
      V.pressen.set(nr,p);
      if(V.pressen.size%10===0)vergleichZeigen();
    }
  }catch(e){}
  if(token===V.token){V.laed=false;vergleichZeigen();}
}
// regularisierte unvollständige Betafunktion I_x(a,b) (Kettenbruch nach Numerical Recipes)
function betai(a,b,x){
  if(x<=0)return 0;if(x>=1)return 1;
  const lg=z=>{const c=[76.18009172947146,-86.50532032941677,24.01409824083091,-1.231739572450155,0.1208650973866179e-2,-0.5395239384953e-5];
    let y=z,t=z+5.5,s=1.000000000190015;t-=(z+0.5)*Math.log(t);for(const ci of c)s+=ci/++y;return -t+Math.log(2.5066282746310005*s/z);};
  const bt=Math.exp(lg(a+b)-lg(a)-lg(b)+a*Math.log(x)+b*Math.log(1-x));
  const kb=(a,b,x)=>{
    const klein=v=>Math.abs(v)<1e-30?1e-30:v;
    let c=1,d=1/klein(1-(a+b)*x/(a+1)),h=d;
    for(let m=1;m<=300;m++){
      let aa=m*(b-m)*x/((a-1+2*m)*(a+2*m));d=1/klein(1+aa*d);c=klein(1+aa/c);h*=d*c;
      aa=-(a+m)*(a+b+m)*x/((a+2*m)*(a+1+2*m));d=1/klein(1+aa*d);c=klein(1+aa/c);const del=d*c;h*=del;
      if(Math.abs(del-1)<3e-7)break;
    }
    return h;};
  return x<(a+1)/(a+b+2)?bt*kb(a,b,x)/a:1-bt*kb(b,a,1-x)/b;
}
// zweiseitige p-Werte: Welch-t-Test (Mittelwerte) und F-Test (Streuungen); a, b aus kurzStat
function pWelch(a,b){
  if(!a||!b||a.n<2||b.n<2||!(a.s>0||b.s>0))return NaN;
  const va=a.s*a.s/a.n,vb=b.s*b.s/b.n,t=(a.mw-b.mw)/Math.sqrt(va+vb),df=(va+vb)**2/(va*va/(a.n-1)+vb*vb/(b.n-1));
  return betai(df/2,0.5,df/(df+t*t));
}
function pF(a,b){
  if(!a||!b||a.n<2||b.n<2||!(a.s>0&&b.s>0))return NaN;
  let F=a.s*a.s/(b.s*b.s),d1=a.n-1,d2=b.n-1;
  if(F<1){F=1/F;[d1,d2]=[d2,d1];}
  return Math.min(1,2*betai(d2/2,d1/2,d2/(d2+d1*F)));
}
// mittlere Kurve (Kraft in N über dem Weg ab Kontakt) und SD je Wegpunkt
function mittelKurve(liste){
  const kurven=[];
  for(const p of liste){
    const X=p.rx||p.x,Y=p.ry||p.y,k=p.k;
    if(!X||!k.kontakt||!isFinite(k.kontaktMm))continue;
    const s=[],f=[];
    for(let i=0;i<X.length;i++)if(isFinite(Y[i])&&X[i]>=k.kontaktMm){s.push(X[i]-k.kontaktMm);f.push(Y[i]);}
    if(s.length>=5)kurven.push({s,f});
  }
  if(kurven.length<1)return null;
  const ende=median(kurven.map(c=>c.s[c.s.length-1])),N=300,gs=[],gm=[],gsd=[];
  for(let i=0;i<=N;i++){
    const x=ende*i/N,v=kurven.map(c=>interp(c.s,c.f,x)).filter(isFinite);
    if(v.length<Math.max(1,kurven.length/2))continue;
    const st=kurzStat(v);gs.push(x);gm.push(st.mw);gsd.push(isFinite(st.s)?st.s:0);
  }
  return {s:gs,m:gm,sd:gsd,n:kurven.length};
}
function vergleichZeigen(){
  vglAuswahl();
  const gueltig=l=>[...l.values()].filter(p=>p.k.status===0&&p.x);
  const A=gueltig(pressen),B=gueltig(V.pressen);
  $("vglSub").textContent=!V.id?T("Zweites Los wählen und laden, z. B. geglüht gegen nicht geglüht oder zwei Halsbuchsen."):
    V.laed?T("lade Los {0}: {1} von {2} Patronen …",V.id,V.pressen.size,V.ges):
    T("Aktiv: {0} ({1} gültige) · Vergleich: {2} {3} ({4} gültige)",sitName||"–",A.length,V.id,V.name,B.length);
  if(!V.id){$("vglTab").innerHTML="";$("vglLad").innerHTML="";$("vglLeg").textContent="";vglKurven=null;return;}
  vglKurven={a:mittelKurve(A),b:mittelKurve(B)};
  const liste=kennListe(),p2=v=>isFinite(v)?(v<0.001?"< "+fmt(0.001,3):fmt(v,3)):"–";
  let h='<table><thead><tr><th>'+T("Kennwert")+'</th><th>'+T("Aktives Los")+'</th><th>'+T("Vergleich")+'</th><th>Δ '+T("Mittel")+'</th>'+
    '<th title="'+esc(T("Welch-t-Test: Wahrscheinlichkeit, dass ein so großer Unterschied der Mittelwerte nur Zufall ist. Unter 0,05 = deutlicher Unterschied."))+'">p '+T("Mittel")+'</th>'+
    '<th title="'+esc(T("SD des aktiven Loses geteilt durch SD des Vergleichs; unter 1 = aktives Los gleichmäßiger"))+'">'+T("SD-Verhältnis")+'</th>'+
    '<th title="'+esc(T("F-Test: Wahrscheinlichkeit, dass der Unterschied der Streuungen nur Zufall ist"))+'">p SD</th></tr></thead><tbody>';
  for(const m of liste){
    const a=kurzStat(A.map(p=>kwert(p,m))),b=mitZusatz(V.z,()=>kurzStat(B.map(p=>kwert(p,m))));
    if(!a&&!b)continue;
    const d=kstellen(m),zelle=x=>x?fmt(x.mw,d)+' ± '+fmt(x.s,d+1)+' <i>(ES '+fmt(x.es,d)+', n '+x.n+')</i>':'–';
    const dm=a&&b?a.mw-b.mw:NaN,pm=pWelch(a,b),ps=pF(a,b);
    h+='<tr><td'+tt(m[0])+'>'+m[1]+' ['+keinheit(m[2])+']</td><td>'+zelle(a)+'</td><td>'+zelle(b)+'</td><td>'+(isFinite(dm)?(dm>=0?"+":"")+fmt(dm,d)+
      (b&&b.mw?' <i>('+(dm>=0?"+":"")+fmt(100*dm/Math.abs(b.mw),1)+' %)</i>':''):"–")+'</td><td'+(pm<0.05?' class="unters"':'')+'>'+p2(pm)+'</td><td>'+
      (a&&b&&b.s>0?fmt(a.s/b.s,2):"–")+'</td><td'+(ps<0.05?' class="unters"':'')+'>'+p2(ps)+'</td></tr>';
  }
  $("vglTab").innerHTML=h+'</tbody></table>';
  // Ladedaten nebeneinander, Unterschiede markiert
  const la=Z.lad,lb=(V.z||zusatzLeer()).lad,zeilen=ladFelder().filter(([k])=>la[k]||lb[k]);
  $("vglLad").innerHTML=zeilen.length?'<table><thead><tr><th>'+T("Ladedaten")+'</th><th>'+T("Aktives Los")+'</th><th>'+T("Vergleich")+'</th></tr></thead><tbody>'+
    zeilen.map(([k,l])=>{const x=la[k]||"",y=lb[k]||"",u=x!==y;return '<tr><td>'+esc(l)+'</td><td'+(u?' class="unters"':'')+'>'+esc(x||"–")+'</td><td'+(u?' class="unters"':'')+'>'+esc(y||"–")+'</td></tr>';}).join("")+
    '</tbody></table>':'';
  $("vglLeg").innerHTML='<span class="fl" style="background:var(--akzent)"></span>'+T("Aktives Los")+' · <span class="fl" style="background:var(--warn)"></span>'+
    T("Vergleich")+' · '+T("Mittelwert der gültigen Patronen, Band ±1 SD");
  neuZeichnen=true;
}
const vctx=$("vgl").getContext("2d");
function vglZeichnen(){
  leinwand(vctx);
  const w=vctx.canvas.clientWidth,h=vctx.canvas.clientHeight;
  if(!vglKurven||(!vglKurven.a&&!vglKurven.b)){if(V.id)leerText(vctx,T("noch keine ausgewerteten Patronen"));return;}
  const ks=[vglKurven.a,vglKurven.b].filter(Boolean);
  let x1=0,y1=1;
  for(const c of ks){x1=Math.max(x1,c.s[c.s.length-1]||0);for(let i=0;i<c.m.length;i++)y1=Math.max(y1,(c.m[i]+c.sd[i])*E.f);}
  const L=62,R=14,T0=10,B=34,g={L,T:T0,pw:w-L-R,ph:h-T0-B,x0:0,x1:Math.max(x1,0.01)*1.02,y0:0,y1:y1*1.08};
  const {X,Y,st}=achsen(vctx,g,T("Weg ab Kontakt [mm]"),T("Kraft [{0}]",E.n));
  vctx.save();vctx.beginPath();vctx.rect(L,T0,g.pw,g.ph);vctx.clip();
  for(const [c,rgb,farbe] of [[vglKurven.b,"--wr","--warn"],[vglKurven.a,"--ar","--akzent"]]){
    if(!c||!c.s.length)continue;
    vctx.fillStyle="rgba("+st.getPropertyValue(rgb)+",.15)";vctx.beginPath();
    c.s.forEach((x,i)=>{const y=Y((c.m[i]+c.sd[i])*E.f);if(i)vctx.lineTo(X(x),y);else vctx.moveTo(X(x),y);});
    for(let i=c.s.length-1;i>=0;i--)vctx.lineTo(X(c.s[i]),Y((c.m[i]-c.sd[i])*E.f));
    vctx.closePath();vctx.fill();
    vctx.strokeStyle=st.getPropertyValue(farbe);vctx.lineWidth=2;vctx.beginPath();
    c.s.forEach((x,i)=>{const y=Y(c.m[i]*E.f);if(i)vctx.lineTo(X(x),y);else vctx.moveTo(X(x),y);});vctx.stroke();
  }
  vctx.restore();
}

// ---------- Auswertung als CSV (Excel: Deutsch ; und Dezimalkomma, Englisch , und Dezimalpunkt) ----------
$("awCsv").onclick=()=>{
  const z=csvZ,ja=T("ja");
  const liste=kennListe(),{r}=kennStat();
  const zeilen=[];
  zeilen.push(csvZeile([T("Auswertung Los"),sitId,sitName]));
  zeilen.push(csvZeile([T("Erstellt"),new Date().toLocaleString(LOC())]));
  zeilen.push(csvZeile([T("Krafteinheit"),E.n]));
  zeilen.push(csvZeile([T("Halsdruck-Fenster [% der Setztiefe]"),AW.von+" - "+AW.bis]));
  zeilen.push(csvZeile([T("Anschlag ausgeschlossen [mm]"),z(AW.ende,2)]));
  zeilen.push(csvZeile([T("Rissverdacht ab Kraftabfall [%]"),z(AW.abfall,1),T("innerhalb [mm]"),z(AW.strecke,3)]));
  zeilen.push(csvZeile([T("Kompression ab Anstieg über die Plateau-Gerade [%]"),z(AW.komp,1)]));
  if(AW.nachg>0)zeilen.push(csvZeile([T("Nachgiebigkeit Rahmen [µm/N]"),z(AW.nachg,3)]));
  if(SI.ok){const f=istF(SI.m[2])?E.f:1,d=kstellen(SI.m)+1;
    zeilen.push(csvZeile([T("Sortierung"),SI.m[1]+" ["+keinheit(SI.m[2])+"]",T("Bezug"),z(SI.ref*f,d),"A",z(SI.aLo*f,d),z(SI.aHi*f,d),"B",z(SI.bLo*f,d),z(SI.bHi*f,d)]));}
  for(const [k,l] of ladFelder())if(Z.lad[k])zeilen.push(csvZeile([l,Z.lad[k]]));
  const sd=stD();                                             // Schießstand (Begleiter)
  for(const [k,l] of stFelder())if(sd[k]!==undefined&&sd[k]!=="")zeilen.push(csvZeile([T("Schießstand")+": "+l,ST_ZAHL.has(k)?z(sd[k],1):sd[k]]));
  if(Array.isArray(sd.gruppen))sd.gruppen.forEach((g,i)=>zeilen.push(csvZeile([T("Gruppe {0}",i+1),g.n||"",+g.g>0?z(+g.g,1)+" mm":"",g.b||""])));
  zeilen.push(csvZeile([T("Nachgiebigkeit abgezogen"),ngAktiv()?T("ja")+" ("+(NG.quelle||new Date(NG.zeit).toLocaleString(LOC()))+", "+
    T("{0} mm bei {1}",z(ngD(NGT.fmax),3),fk(NGT.fmax))+")":T("nein")]));
  zeilen.push("");
  zeilen.push(csvZeile([T("Nr"),T("Zeit"),"Status",T("Simulation"),T("Rissverdacht"),T("Klasse"),T("Hülse"),T("Flieger"),T("Bemerkung"),
    T("Weg Setzkraft max. [mm]"),T("Weg Losbrechkraft [mm]"),T("Weg Kraftabfall [mm]")].concat(liste.map(m=>m[1]+" ["+keinheit(m[2])+"]"))));
  for(const p of [...pressen.values()].sort((a,b)=>a.k.nr-b.k.nr)){
    const k=p.k,a=p.a,zz=zp(k.nr);
    zeilen.push(csvZeile([k.nr,k.zeit?new Date(k.zeit*1000).toLocaleString(LOC()):"",T(STATUS[k.status]||"?"),k.sim?ja:"",a.riss?ja:"",
      klasse(p)?klName(klasse(p)):"",zz.h||"",zz.f?ja:"",zz.b||"",
      z(a.fuegeMm,3),z(a.spitzeMm,3),z(a.abfallMm,3)].concat(liste.map(m=>z(kwert(p,m),kstellen(m)+1)))));
  }
  zeilen.push("");
  zeilen.push(csvZeile([T("Statistik (gültige Patronen)"),"n",T("Mittel"),"Median","SD","SD %","MAD","Min","Max","ES"]));
  for(const m of liste){const x=r[m[0]];if(!x)continue;const d=kstellen(m)+1;
    zeilen.push(csvZeile([m[1]+" ["+keinheit(m[2])+"]",x.n,z(x.m,d),z(x.med,d),z(x.s,d+1),x.m&&m[2]!=="%"?z(100*x.s/Math.abs(x.m),2):"",z(x.mad,d+1),z(x.min,d),z(x.max,d),z(x.max-x.min,d)]));}
  herunterladen(zeilen.join("\r\n"),T("los")+"_"+String(sitId).padStart(4,"0")+"_"+T("auswertung")+".csv");
};

// ---------- Sitzungen ----------
let sitzListe=[],sitzAktiv=0;
async function listeLaden(){
  try{
    const d=await (await fetch("/sitzungen",{cache:"no-store"})).json();
    sitzListe=d.liste;sitzAktiv=d.aktiv;
    $("speicher").textContent=T("Speicher: {0} von {1} KB belegt",fmt(d.sp.b/1024,0),fmt(d.sp.g/1024,0));
    $("speicherBalken").style.width=(d.sp.g?Math.min(100,100*d.sp.b/d.sp.g):0)+"%";
    let h='<thead><tr><th>'+T("Nr")+'</th><th>Name</th><th>'+T("Erstellt")+'</th><th>'+T("Patronen")+'</th><th>'+T("Notiz")+'</th><th></th></tr></thead><tbody>';
    for(const s of d.liste.slice().reverse()){
      const akt=s.id===d.aktiv;
      h+='<tr'+(akt?' class="sel"':'')+'><td>'+s.id+'</td><td>'+(akt?'<b>'+esc(s.name)+'</b> ('+T("aktiv")+')':esc(s.name))+'</td><td>'+esc(s.erst)+
        '</td><td>'+s.n+'</td><td>'+esc(s.notiz)+'</td><td style="white-space:nowrap">'+
        (akt?'':'<button class="sendet" data-a="wahl" data-id="'+s.id+'">'+T("Öffnen")+'</button> ')+
        '<a class="chip" href="/sitzung/export?id='+s.id+'&f=csv&e='+$("einheit").value+'" download>CSV</a> '+
        '<a class="chip" href="/sitzung/export?id='+s.id+'&f=json" download>JSON</a> '+
        '<a class="chip" href="/sitzung/archiv?id='+s.id+'" download title="'+T("Los verlustfrei sichern (.wza) – später wieder importierbar")+'">'+T("Archiv")+'</a> '+
        '<button class="einr sendet" data-a="aendern" data-id="'+s.id+'" data-name="'+esc(s.name)+'" data-notiz="'+esc(s.notiz)+'">'+T("Umbenennen")+'</button> '+
        '<button class="einr sendet" data-a="loeschen" data-id="'+s.id+'" data-name="'+esc(s.name)+'" data-n="'+s.n+'">'+T("Löschen")+'</button></td></tr>';
    }
    $("liste").innerHTML=h+'</tbody>';
    vglAuswahl();
    $("liste").querySelectorAll("button[data-a]").forEach(b=>b.onclick=async e=>{
      e.stopPropagation();
      const a=b.dataset.a,id=b.dataset.id;
      if(a==="wahl")aktion({a,id});
      else if(a==="loeschen"){if(confirm(T("Los {0} „{1}“ mit {2} Patronen endgültig löschen?",id,b.dataset.name,b.dataset.n)+"\n"+T("Vorher als Archiv sichern!")))aktion({a,id});}
      else if(a==="aendern"){$("umbName").value=b.dataset.name;$("umbNotiz").value=b.dataset.notiz;$("umbDlg").dataset.id=id;
        $("umbDlg").showModal();$("umbName").focus();}
    });
  }catch(e){}
}
// Los-Archiv (.wza) importieren: Datei unverändert als Rumpf an den Pico, der schreibt sie stückweise in den Flash
$("importieren").onclick=()=>$("importDatei").click();
$("importDatei").onchange=async()=>{
  const d=$("importDatei").files[0];$("importDatei").value="";
  if(!d)return;
  if(S&&(S.bes||S.pr.lauf)){meldung(T("Antrieb fährt – erst im Stillstand importieren."),"warn");return;}
  meldung(T("Importiere „{0}“ ({1} KB) …",d.name,fmt(d.size/1024,0)),"");
  rmBis=Date.now()+3500;
  try{const r=await fetch("/sitzung/import",{method:"POST",headers:{"X-Waegezelle":"1","Content-Type":"application/octet-stream"},body:d});
    const j=await r.json().catch(()=>({}));
    if(j.ok===1)meldung(T("Los {0} importiert.",j.id),"");
    else meldung(T("Import fehlgeschlagen – Grund im Protokoll"),"fehler");}
  catch(e){meldung(T("Import: keine Verbindung zum Pico"),"fehler");}
  listeLaden();
};
// ---------- Zusatzdaten vom Schießstand zurückspielen (Datei des Begleiters, Aufbau: companion/README.de.md) ----------
// {typ:"waegezelle-zusatz",v:1,los:{id,erstellt,name,n},basis:{…},zusatz:{…}}: basis = Zusatzdaten beim Mitnehmen
// (aus dem Los-Archiv), zusatz = Stand danach. Dreiwege-Abgleich je Feld gegen den Pico: was nur im Begleiter geändert
// wurde, wird übernommen; auf beiden Seiten verschieden geändert = Konflikt.
const Z_VERBOTEN=new Set(["__proto__","constructor","prototype"]);
function zBlaetter(o,pfad,aus){                               // Map JSON(Pfad) -> JSON(Wert); Felder sind Blätter
  if(o&&typeof o==="object"&&!Array.isArray(o)){
    for(const k of Object.keys(o))if(!Z_VERBOTEN.has(k))zBlaetter(o[k],pfad.concat(k),aus);}
  else if(pfad.length&&o!==undefined)aus.set(JSON.stringify(pfad),JSON.stringify(o));
  return aus;
}
function zZusammenfuehren(basis,neu,pico,dateiGewinnt){
  const B=zBlaetter(basis,[],new Map()),N=zBlaetter(neu,[],new Map()),P=zBlaetter(pico,[],new Map());
  const erg=new Map(P),konflikte=[];let n=0;
  for(const k of new Set([...B.keys(),...N.keys(),...P.keys()])){
    const b=B.get(k),nv=N.get(k),p=P.get(k);
    if(nv===b||nv===p)continue;                               // im Begleiter nicht geändert oder schon gleich
    if(p!==b){konflikte.push({pfad:JSON.parse(k),datei:nv,pico:p});if(!dateiGewinnt)continue;}
    else n++;
    if(nv===undefined)erg.delete(k);else erg.set(k,nv);
  }
  const z={};
  for(const [k,v] of erg){
    const pf=JSON.parse(k);let o=z;
    for(let i=0;i<pf.length-1;i++){if(!o[pf[i]]||typeof o[pf[i]]!=="object")o[pf[i]]={};o=o[pf[i]];}
    o[pf[pf.length-1]]=JSON.parse(v);
  }
  return {z,n,konflikte};
}
// Los der Datei auf dem Pico: Erstellzeit (bleibt beim Archiv-Import, die Nummer nicht), ohne Uhr Nummer + Name
function zLosFinden(los){
  if(!los||typeof los!=="object")return null;
  const name=String(los.name||"");
  if(los.erstellt>0){const l=sitzListe.filter(s=>s.et===los.erstellt);return l.find(s=>s.name===name)||(l.length===1?l[0]:null);}
  return sitzListe.find(s=>s.id===los.id&&s.name===name)||null;
}
function zPfadText(pf){
  const F={h:T("Hülse"),v:"v0 [m/s]",c:"CBTO [mm]",f:T("Flieger"),b:T("Bemerkung")};
  if(pf[0]==="p"&&pf.length===3)return T("Patrone {0}",pf[1])+" · "+(F[pf[2]]||pf[2]);
  if(pf[0]==="lad"){const l=ladFelder().find(([k])=>k===pf[1]);return T("Ladedaten")+" · "+(l?l[1]:pf.slice(1).join(" · "));}
  if(pf[0]==="sort")return T("Sortierung")+" · "+pf.slice(1).join(" · ");
  return pf.join(" · ");
}
const zWertText=v=>v===undefined?"–":(x=>typeof x==="string"?x:JSON.stringify(x))(JSON.parse(v));
async function zPicoLesen(id){
  if(id===zSit&&zOffen)await zSenden();                       // eigene, noch nicht gesendete Änderungen zuerst
  const r=await fetch("/sitzung/zusatz?id="+id,{cache:"no-store"});
  if(!r.ok)throw new Error(r.status);
  return await r.json();
}
let ZI=null;                                                  // geladene Datei + Ziel-Los
$("zImportieren").onclick=()=>$("zImportDatei").click();
$("zImportDatei").onchange=async()=>{
  const d=$("zImportDatei").files[0];$("zImportDatei").value="";
  if(!d)return;
  let f=null;try{f=JSON.parse(await d.text());}catch(e){}
  const obj=o=>o&&typeof o==="object"&&!Array.isArray(o);
  if(!obj(f)||f.typ!=="waegezelle-zusatz"||f.v!==1||!obj(f.basis)||!obj(f.zusatz)){
    meldung(T("„{0}“ ist keine Zusatzdaten-Datei des Begleiters.",d.name),"fehler");return;}
  await listeLaden();
  const s=zLosFinden(f.los);
  if(!s){meldung(T("Das Los „{0}“ dieser Datei gibt es auf dem Pico nicht (mehr).",String((f.los&&f.los.name)||"?")),"fehler");return;}
  let pico;
  try{pico=await zPicoLesen(s.id);}catch(e){meldung(T("Zusatzdaten: keine Verbindung zum Pico"),"fehler");return;}
  const v=zZusammenfuehren(f.basis,f.zusatz,pico,false);
  ZI={f,s};
  $("ziSub").textContent=T("Los {0} „{1}“: {2} Änderungen aus der Datei, {3} Konflikte.",s.id,s.name,v.n,v.konflikte.length);
  $("ziKonflikte").innerHTML=v.konflikte.length?'<table><thead><tr><th>'+T("Feld")+'</th><th>Pico</th><th>'+T("Datei")+'</th></tr></thead><tbody>'+
    v.konflikte.map(k=>'<tr><td>'+esc(zPfadText(k.pfad))+'</td><td>'+esc(zWertText(k.pico))+'</td><td>'+esc(zWertText(k.datei))+'</td></tr>').join("")+
    '</tbody></table>':"";
  $("ziWahl").hidden=!v.konflikte.length;$("ziDatei").checked=true;
  $("ziOk").disabled=!v.n&&!v.konflikte.length;
  $("ziDlg").showModal();
};
$("ziZu").onclick=()=>$("ziDlg").close();
$("ziOk").onclick=async()=>{
  if(!ZI)return;
  const {f,s}=ZI;
  if(S&&(S.bes||S.pr.lauf)){meldung(T("Antrieb fährt – erst im Stillstand importieren."),"warn");return;}
  let pico;
  try{pico=await zPicoLesen(s.id);}catch(e){meldung(T("Zusatzdaten: keine Verbindung zum Pico"),"fehler");return;}
  const z=zusatzUebernehmen(zZusammenfuehren(f.basis,f.zusatz,pico,$("ziDatei").checked).z);
  const text=JSON.stringify(z),bytes=new TextEncoder().encode(text).length;
  if(bytes>ZUSATZ_MAX){meldung(T("Zusatzdaten zu groß ({0} Byte, höchstens {1}) – Bemerkungen kürzen oder ein neues Los anlegen.",bytes,ZUSATZ_MAX),"fehler");return;}
  try{
    const r=await fetch("/sitzung/zusatz?id="+s.id,{method:"POST",headers:{"X-Waegezelle":"1","Content-Type":"text/plain;charset=utf-8"},body:text});
    if(!r.ok){meldung(T("Zusatzdaten nicht gespeichert (HTTP {0})",r.status),"fehler");return;}
  }catch(e){meldung(T("Zusatzdaten: keine Verbindung zum Pico"),"fehler");return;}
  $("ziDlg").close();ZI=null;
  meldung(T("Zusatzdaten in Los {0} übernommen.",s.id),"");
  if(s.id===zSit)zusatzLaden(s.id);
};
// Umbenennen
$("umbZu").onclick=()=>$("umbDlg").close();
$("umbOk").onclick=async()=>{
  const name=$("umbName").value.trim();
  if(!name){$("umbName").focus();return;}
  if(await aktion({a:"aendern",id:$("umbDlg").dataset.id,name,notiz:$("umbNotiz").value.trim()}))$("umbDlg").close();
};
// Schritt 3: Sitzung wählen oder anlegen, ohne die Seite zu verlassen
function sitzDialog(){
  const heute=new Date().toLocaleDateString("sv-SE");                 // JJJJ-MM-TT
  if(!$("dlgName").value)$("dlgName").value=heute;
  const l=sitzListe.slice(-6).reverse();
  $("dlgListe").innerHTML=l.length?l.map(s=>'<button class="sendet" data-id="'+s.id+'"'+(s.id===sitzAktiv?' disabled':'')+'>'+esc(s.name)+
    '<span>'+(s.id===sitzAktiv?T("aktiv")+' · ':'')+T("{0} Patronen",s.n)+' · '+esc(s.erst)+'</span></button>').join(""):'<div class="sub">'+T("noch keine Lose")+'</div>';
  $("dlgListe").querySelectorAll("button").forEach(b=>b.onclick=async()=>{if(await aktion({a:"wahl",id:b.dataset.id}))$("sitzDlg").close();});
  $("sitzDlg").showModal();$("dlgName").select();
}
$("dlgNeu").onclick=async()=>{
  const name=$("dlgName").value.trim();
  if(!name){$("dlgName").focus();return;}
  if(await aktion({a:"neu",name,notiz:$("dlgNotiz").value.trim()})){$("dlgName").value="";$("dlgNotiz").value="";$("sitzDlg").close();}
};
$("dlgName").onkeydown=e=>{if(e.key==="Enter")$("dlgNeu").click();};
$("dlgZu").onclick=()=>$("sitzDlg").close();
$("dlgAlle").onclick=()=>{$("sitzDlg").close();location.hash="#sitzungen";hashAnwenden();};
$("neu").onclick=async()=>{
  const name=$("neuName").value.trim();
  if(!name){$("neuName").focus();return;}
  if(await aktion({a:"neu",name,notiz:$("neuNotiz").value.trim()})){$("neuName").value="";$("neuNotiz").value="";}
};
$("schliessen").onclick=()=>aktion({a:"zu"});

// ---------- Simulationsfenster: Parameter des Kraftmodells (Pico: nur RAM, Browser merkt sie sich) ----------
// [Feld, Name in S.simp und localStorage, Pico-Einheit je Anzeigeeinheit, Stellen, Parameter des Befehls sim]
const SIMFELD=[["sWerkzeug","werkzeug",1,1,"tool"],["sWeg","weg",1,2,"path"],["sFmin","fmin",1000,1,"fmin"],["sFmax","fmax",1000,1,"fmax"],
  ["sRauschen","rauschen",1,0,"noise"],["sRiss","riss",1,1,"crack"],["sSpitze","spitze",1,0,"peak"]];
const SIM_STANDARD={werkzeug:15,weg:3,fmin:25000,fmax:35000,rauschen:30,riss:8.3,spitze:12};
async function simSenden(w){                                  // nur geänderte Werte schicken (Pico-Einheiten)
  const ist=S&&S.simp?S.simp:{};
  for(const [,k,,,cmd] of SIMFELD){
    if(!isFinite(w[k]))continue;
    if(isFinite(ist[k])&&Math.abs(ist[k]-w[k])<1e-3)continue;
    await befehl("sim "+cmd+" "+w[k]);
  }
}
function simWerte(){                                          // Werte aus dem Fenster (Pico-Einheiten)
  const w={};
  for(const [id,k,f] of SIMFELD){const v=parseFloat(String($(id).value).replace(",","."));if(isFinite(v))w[k]=Math.round(v*f*1000)/1000;}
  return w;
}
function simFuellen(w){
  for(const [id,k,f,d] of SIMFELD)if(isFinite(w[k]))$(id).value=+(w[k]/f).toFixed(d);
  if(S)$("sVpress").value=S.par.vpress;
  simInfo();
}
function simInfo(){
  if(!S){$("simInfo").textContent="";return;}
  const w=simWerte(),v=parseFloat(String($("sVpress").value).replace(",","."))||S.par.vpress,an=S.par.anfahrt;
  const dauer=(an+0.05)/v,proben=dauer*S.rate;
  let t=T("Setzweg {0} mm („Setzen ab“, max. {1} mm) → ca. {2} s und {3} Messwerte bei {4} SPS.",
    fmt(an,2),fmt(S.simp?S.simp.wegmax:5,1),fmt(dauer,1),fmt(proben,0),fmt(S.rate,0));
  if(w.weg>an*0.98)t+=" "+T("Hinweis: Setzweg größer als „Setzen ab“ – er wird auf {0} mm gekürzt.",fmt(an*0.98,2));
  if(w.fmax>S.par.fmax/0.00980665)t+=" "+T("Hinweis: Spitzenkraft über der Maximalkraft – das Setzen endet früh.");
  $("simInfo").textContent=t;
}
// ---------- Achsen des Kraft-Weg-Diagramms ----------
// je Achse: fest (sonst Auto), von, bis, raster (0 = Auto). Weg je Wegbezug (xk/xe) in mm,
// Kraft in der Einheit e (beim Einheitenwechsel umgerechnet, das Raster springt auf Auto).
const RASTER_X=[0.001,0.002,0.005,0.01,0.02,0.05,0.1,0.2,0.5,1,2];
const RASTER_Y=[0.01,0.02,0.05,0.1,0.2,0.5,1,2,5,10,20,50,100,200,500];
let ACHS=Object.assign({xk:{},xe:{},y:{}},lsLesen("wz_achsen",{}));
const achsX=()=>ACHS[abKontakt()?"xk":"xe"];
const achsOk=a=>a.fest&&isFinite(a.von)&&isFinite(a.bis)&&a.bis>a.von;
function achsenAnwenden(r){
  const ax=achsX(),ay=ACHS.y;
  if(achsOk(ax)){r.x0=ax.von;r.x1=ax.bis;}
  if(achsOk(ay)&&ay.e===E.n){r.y0=ay.von;r.y1=ay.bis;}
  return r;
}
function achsenSpeichern(){
  lsSchreiben("wz_achsen",ACHS);
  const ax=achsX(),ay=ACHS.y;
  $("achsOeffnen").classList.toggle("angepasst",!!(ax.fest||ax.raster||ay.fest||(ay.e===E.n&&ay.raster)));
  ansicht=null;neuZeichnen=false;
  try{zeichnenJetzt();}catch(e){neuZeichnen=true;console.error(e);}   // sofort, nicht erst im nächsten Frame
  if($("achsDlg").open)achsInfo();
}
function achsenEinheit(){
  const a=ACHS.y;
  if(a.e&&a.e!==E.n&&EINHEITEN[a.e]){
    const f=E.f/EINHEITEN[a.e].f,r=v=>isFinite(v)?+(v*f).toPrecision(4):v;
    a.von=r(a.von);a.bis=r(a.bis);a.raster=0;
  }
  a.e=E.n;
  achsenSpeichern();
}
const zahlText=v=>v.toLocaleString(LOC(),{maximumFractionDigits:3});
function rasterFuellen(el,werte,einheit,wert){
  el.innerHTML='<option value="0">'+T("Auto")+'</option>'+werte.map(v=>'<option value="'+v+'">'+zahlText(v)+' '+einheit+'</option>').join("");
  el.value=werte.includes(wert)?String(wert):"0";
}
// Dialog aus ACHS füllen; im Auto-Modus zeigen von/bis den aktuell sichtbaren Bereich
function achsDlgFuellen(){
  const ax=achsX(),ay=ACHS.y,g=geo||{x0:0,x1:1,y0:0,y1:10},r=v=>+v.toPrecision(4);
  document.querySelectorAll(".fe").forEach(e=>{e.textContent=E.n;});
  for(const [p,a,v0,v1,werte,einh] of [["ax",ax,g.x0,g.x1,RASTER_X,"mm"],["ay",ay,g.y0,g.y1,RASTER_Y,E.n]]){
    $(p+"Modus").value=a.fest?"fest":"auto";
    const zt=v=>v.toLocaleString(LOC(),{useGrouping:false,maximumFractionDigits:4});   // Komma bzw. Punkt je nach Sprache
    $(p+"Von").value=zt(a.fest&&isFinite(a.von)?a.von:r(v0));
    $(p+"Bis").value=zt(a.fest&&isFinite(a.bis)?a.bis:r(v1));
    $(p+"Von").disabled=$(p+"Bis").disabled=!a.fest;
    rasterFuellen($(p+"Raster"),werte,einh,a.raster||0);
  }
  achsInfo();
}
function achsInfo(){
  const h=[],g=geo;
  for(const [p,a,n] of [["ax",achsX(),T("Weg")],["ay",ACHS.y,T("Kraft")]]){
    const falsch=a.fest&&!achsOk(a);
    $(p+"Von").classList.toggle("ungueltig",falsch);$(p+"Bis").classList.toggle("ungueltig",falsch);
    if(falsch)h.push('<span class="warn">'+T("{0}: „bis“ muss größer als „von“ sein (Zahl mit Komma oder Punkt) – bis dahin gilt Auto.",n)+'</span>');
  }
  const grob=(soll,ist)=>soll>0&&ist>soll*1.0001;
  const ax=achsX(),ry=ACHS.y.e===E.n?ACHS.y.raster||0:0;
  if(grob(ax.raster,rasterIst.x))h.push('<span class="warn">'+T("Wegraster {0} mm ist für die Diagrammbreite zu fein – gezeichnet wird {1} mm.",zahlText(ax.raster),zahlText(rasterIst.x))+'</span>');
  if(grob(ry,rasterIst.y))h.push('<span class="warn">'+T("Kraftraster {0} {1} ist für die Diagrammhöhe zu fein – gezeichnet wird {2} {1}.",zahlText(ry),E.n,zahlText(rasterIst.y))+'</span>');
  if(g)h.push(T("Gezeichnet: Weg {0} … {1} mm, Raster {2} mm · Kraft {3} … {4} {5}, Raster {6} {5}",
    fmt(g.x0,3),fmt(g.x1,3),zahlText(rasterIst.x),fmt(g.y0,1),fmt(g.y1,1),E.n,zahlText(rasterIst.y)));
  $("achsInfo").innerHTML=h.join("<br>")||"&nbsp;";
}
function achsAus(p,a){
  const zahl=id=>parseFloat(String($(id).value).replace(",","."));
  a.fest=$(p+"Modus").value==="fest";
  $(p+"Von").disabled=$(p+"Bis").disabled=!a.fest;
  if(a.fest){a.von=zahl(p+"Von");a.bis=zahl(p+"Bis");}
  a.raster=+$(p+"Raster").value||0;
}
$("achsDlg").addEventListener("input",()=>{achsAus("ax",achsX());achsAus("ay",ACHS.y);ACHS.y.e=E.n;achsInfo();achsenSpeichern();});
$("achsDlg").addEventListener("change",()=>{achsAus("ax",achsX());achsAus("ay",ACHS.y);ACHS.y.e=E.n;achsInfo();achsenSpeichern();});
$("achsOeffnen").onclick=()=>{zeichnenJetzt();achsDlgFuellen();$("achsDlg").showModal();};
$("achsZu").onclick=()=>$("achsDlg").close();
$("achsAuto").onclick=()=>{ACHS={xk:{},xe:{},y:{e:E.n}};achsenSpeichern();achsDlgFuellen();};
achsenEinheit();

$("simOeffnen").onclick=()=>{
  // laufende Simulation: Werte vom Pico (die gelten); sonst die im Browser gemerkten
  const ls=lsLesen("wz_sim",null);
  simFuellen(Object.assign({},SIM_STANDARD,S&&S.simp?S.simp:{},S&&S.sim?{}:(ls||{})));
  $("simDlg").showModal();
};
$("simDlg").addEventListener("input",simInfo);
$("simStandard").onclick=()=>simFuellen(SIM_STANDARD);
$("simZu").onclick=()=>$("simDlg").close();
$("simSetzen").onclick=async()=>{
  const w=simWerte();
  lsSchreiben("wz_sim",w);
  await simSenden(w);
  const v=parseFloat(String($("sVpress").value).replace(",","."));
  if(isFinite(v)&&S&&Math.abs(v-S.par.vpress)>1e-4)await befehl("mp vpress "+v);
  $("simDlg").close();
};
$("simAus").onclick=()=>befehl("sim off");
$("sim").onchange=async e=>{
  if(e.target.checked){const ls=lsLesen("wz_sim",null);if(ls)await simSenden(ls);befehl("sim on");}
  else befehl("sim off");
};

// ---------- Parameter ----------
// [Feld, mp-Name, Wert aus S.par, Anzeige -> Pico-Einheit]; Kräfte: Anzeige in der gewählten Einheit, Pico in Gramm
const G_PRO_N=1/0.00980665;
const PFELD=[["pAnfahrt","approach",p=>p.anfahrt,v=>v],["pKalRueck","calreturn",p=>p.kalrueck,v=>v],
  ["pNachg","compl",p=>p.nachg,v=>v],
  ["pVanfahrt","vapproach",p=>p.vanfahrt,v=>v],["pVpress","vpress",p=>p.vpress,v=>v],["pVrueck","vreturn",p=>p.vrueck,v=>v],
  ["pKontakt","contact",p=>+kr(p.kontakt).toFixed(E.d+1),v=>Math.round(v/E.f*G_PRO_N)],
  ["pFmax","fmax",p=>+kr(p.fmax).toFixed(E.d),v=>Math.round(v/E.f*G_PRO_N)],
  ["pHalt","hold",p=>p.halt,v=>v]];
// Eingabe lesen: Zahl oder NaN (leer, außerhalb min/max)
function pWert(el){
  const v=parseFloat(String(el.value).replace(",","."));
  if(!isFinite(v))return NaN;
  if(el.min!==""&&v<+el.min)return NaN;
  if(el.max!==""&&v>+el.max)return NaN;
  return v;
}
// Wert, der nach „Übernehmen“ gilt (geändertes Feld, sonst Pico)
function pKuenftig(id){const el=$(id),f=PFELD.find(x=>x[0]===id);return el.classList.contains("geaendert")?pWert(el):f[2](S.par);}
function parameterZeigen(neuEinheit){
  if(!S)return;
  const p=S.par;
  document.querySelectorAll(".fe").forEach(e=>{e.textContent=E.n;});
  for(const [id,,wert] of PFELD){
    const el=$(id);
    if(neuEinheit)el.classList.remove("geaendert");
    if(document.activeElement!==el&&!el.classList.contains("geaendert")){const w=wert(p);el.value=w===undefined||!isFinite(w)?"":w;}
    el.classList.toggle("ungueltig",el.classList.contains("geaendert")&&!isFinite(pWert(el)));
  }
  const offen=PFELD.filter(([id])=>$(id).classList.contains("geaendert")).length;
  const falsch=PFELD.some(([id])=>$(id).classList.contains("ungueltig"));
  $("pSetzen").disabled=!offen||falsch;
  $("pVerwerfen").disabled=!offen;
  const h=[];
  if(falsch)h.push('<span class="fehler">'+T("Rot markierte Werte liegen außerhalb des erlaubten Bereichs.")+'</span>');
  else if(offen)h.push('<span class="warn">'+T("{0} geänderte Werte (markiert) – mit „Übernehmen“ senden.",offen)+'</span>');
  const kr2=pKuenftig("pKalRueck"),an=pKuenftig("pAnfahrt");
  if(kr2>0&&an>0&&kr2<an)h.push('<span class="warn">'+T("Rückstellweg liegt unter „Setzen ab“: das Setzen beginnt dann ohne Anfahrt.")+'</span>');
  h.push(T("Übernommene Werte gelten bis zum Neustart; dauerhaft mit „Im Flash speichern“."));
  $("pInfo").innerHTML=h.join(" ");
}
async function pUebernehmen(){
  for(const [id,name,,umr] of PFELD){                       // nur geänderte, gültige Werte schicken
    const el=$(id);if(!el.classList.contains("geaendert"))continue;
    const v=pWert(el);
    if(!isFinite(v))continue;
    el.classList.remove("geaendert");
    await befehl("mp "+name+" "+umr(v));
  }
  parameterZeigen();
}
function pVerwerfen(){for(const [id] of PFELD)$(id).classList.remove("geaendert","ungueltig");parameterZeigen();}
for(const [id] of PFELD){
  const el=$(id);
  el.oninput=()=>{el.classList.add("geaendert");parameterZeigen();};
  el.onkeydown=e=>{if(e.key==="Enter"&&!$("pSetzen").disabled){e.preventDefault();pUebernehmen();}};   // Esc bleibt STOPP
}
$("pSetzen").onclick=pUebernehmen;
$("pVerwerfen").onclick=pVerwerfen;
$("pSpeichern").onclick=async()=>{
  if(PFELD.some(([id])=>$(id).classList.contains("ungueltig"))){parameterZeigen();return;}
  await pUebernehmen();
  befehl("s");
};

// ---------- Protokoll ----------
const logEl=$("log");
function logText(t){
  if(!t)return;
  const unten=logEl.scrollTop+logEl.clientHeight>=logEl.scrollHeight-4;
  logEl.textContent+=t;
  if(logEl.textContent.length>60000)logEl.textContent=logEl.textContent.slice(-40000);
  if(unten)logEl.scrollTop=logEl.scrollHeight;
}
function logAufnehmen(neu){
  const t=logRest+neu,i=t.lastIndexOf("\n");
  if(i<0){logRest=t;return;}
  logRest=t.slice(i+1);
  const zeilen=t.slice(0,i+1).split("\n");
  rueckmeldung(zeilen);
  logText(zeilen.filter(z=>!z.startsWith("#CFG")).join("\n"));
}

// ---------- Sprache: statische Texte übersetzen, beim Umschalten alles neu aufbauen ----------
spracheStart(()=>{
  ladAufbauen();zStand();trendAuswahl();anzeigenAktualisieren();listeLaden();ngZeigen();
  if(S){ablaufZeigen();parameterZeigen();leistenZeigen();}
  statusZeigen();
});

ladAufbauen();nhZeigen();
trendAuswahl();
listeLaden();
abfragen();
requestAnimationFrame(zeichnen);
</script>
</body></html>
)PRESSE";
