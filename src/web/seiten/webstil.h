/*
 * webstil.h - gemeinsames Stylesheet der Weboberflaeche (/stil.css)
 *
 * Zwei Farbschemata mit denselben Akzenten (Farn, Salbei, Flamme):
 *   dunkel (Asphalt/Schiefer) und hell (graue Flaechen, weisse Karten).
 * Wahl in localStorage "wz_thema": "" = wie das System, "hell", "dunkel" (data-thema am <html>).
 * Die Seitenskripte lesen einige Variablen fuer die Diagramme (--akzent, --ar, --wr, --fr, --hell,
 * --leise, --gitter, --linie, --ok, --warn, --fehler, --ma, --band, --glow): Namen beibehalten.
 * Benutzt von der Setz-/Auswerteseite (presse.h), Waage & Antrieb (webui.h) und WLAN (wlan_seite.h).
 */
#pragma once

static const char WEBUI_CSS[] = R"WEBSTIL(/* ---------- Farben: dunkel (Standard) ---------- */
:root{color-scheme:dark;
--bg:#1F2227;--bg2:#1A1D21;--feld:#1F2227;--karte:#262C32;--karte2:#262C32;--text:#E9EDEA;--text2:#B6BFBA;--leise:#8E9A94;
--rand:#2F383F;--rand2:#46525B;--akzent:#9CC3A4;--akzent2:#7BA383;--akzentText:#14201A;--glow:rgba(123,163,131,.22);
--band:rgba(123,163,131,.16);--linie:rgba(233,237,234,.42);--ma:#9CC3A4;--gitter:#2F383F;--warn:#E0894A;--fehler:#EE6B5F;--ok:#7BA383;
--ar:156,195,164;--ar2:123,163,131;--wr:224,137,74;--fr:238,107,95;--hover:#B5D6BC;--hell:#F4F7F5;--marke:#E5483F;
--aktion:#B5560F;--aktionHover:#C7651B;--aktionText:#FFFFFF;--stopp:#EE6B5F;--stoppText:#F2938A;
--kopf:#1A1D21;--menue:rgba(26,29,33,.94);--logBg:#181B1F;--logText:#C8D0CC;--scroll:#46525B;
--navAktiv:#283A44;--navAktivText:#E9EDEA;--ergebnis:#283A44;--farn:#4A5E50;
--okBg:#2A3A30;--okText:#B5D6BC;--warnBg:#3A2C20;--warnText:#E0894A;--fehlerBg:#4A2B22;--fehlerText:#F2938A;
--klA:#7BA383;--klAText:#14201A;--klB:#B5560F;--klBText:#FFFFFF;--klC:#4A2B22;--klCText:#F4A099;--klCRand:#8A3A30;
--schatten:0 20px 60px rgba(0,0,0,.45)}
/* ---------- Farben: hell (gewählt oder vom System) ---------- */
:root[data-thema="hell"]{color-scheme:light;
--bg:#F4F5F7;--bg2:#FFFFFF;--feld:#FFFFFF;--karte:#FFFFFF;--karte2:#FFFFFF;--text:#0E1726;--text2:#3D4756;--leise:#5D6776;
--rand:#E2E5EA;--rand2:#CBD0D8;--akzent:#2F5A3A;--akzent2:#3F6B4A;--akzentText:#FFFFFF;--glow:rgba(63,107,74,.15);
--band:rgba(63,107,74,.12);--linie:rgba(14,23,38,.4);--ma:#2F5A3A;--gitter:#E7E9EE;--warn:#9A4A0D;--fehler:#B42318;--ok:#3F6B4A;
--ar:47,90,58;--ar2:63,107,74;--wr:181,86,15;--fr:180,35,24;--hover:#3F6B4A;--hell:#0E1726;--marke:#BB0000;
--aktion:#B5560F;--aktionHover:#A04B0C;--aktionText:#FFFFFF;--stopp:#B42318;--stoppText:#B42318;
--kopf:#FFFFFF;--menue:rgba(255,255,255,.95);--logBg:#F7F8FA;--logText:#1D2B3C;--scroll:#CBD0D8;
--navAktiv:#E3EAEE;--navAktivText:#283A44;--ergebnis:#E7EFEA;--farn:#9DB8A4;
--okBg:#E6F0E8;--okText:#2F5A3A;--warnBg:#FBEBDD;--warnText:#8A3E08;--fehlerBg:#FBE4E1;--fehlerText:#8F1C13;
--klA:#3F6B4A;--klAText:#FFFFFF;--klB:#B5560F;--klBText:#FFFFFF;--klC:#FBE4E1;--klCText:#8F1C13;--klCRand:#F3C5C0;
--schatten:0 20px 60px rgba(14,23,38,.18)}
@media (prefers-color-scheme:light){:root:not([data-thema]),:root[data-thema=""]{color-scheme:light;
--bg:#F4F5F7;--bg2:#FFFFFF;--feld:#FFFFFF;--karte:#FFFFFF;--karte2:#FFFFFF;--text:#0E1726;--text2:#3D4756;--leise:#5D6776;
--rand:#E2E5EA;--rand2:#CBD0D8;--akzent:#2F5A3A;--akzent2:#3F6B4A;--akzentText:#FFFFFF;--glow:rgba(63,107,74,.15);
--band:rgba(63,107,74,.12);--linie:rgba(14,23,38,.4);--ma:#2F5A3A;--gitter:#E7E9EE;--warn:#9A4A0D;--fehler:#B42318;--ok:#3F6B4A;
--ar:47,90,58;--ar2:63,107,74;--wr:181,86,15;--fr:180,35,24;--hover:#3F6B4A;--hell:#0E1726;--marke:#BB0000;
--aktion:#B5560F;--aktionHover:#A04B0C;--aktionText:#FFFFFF;--stopp:#B42318;--stoppText:#B42318;
--kopf:#FFFFFF;--menue:rgba(255,255,255,.95);--logBg:#F7F8FA;--logText:#1D2B3C;--scroll:#CBD0D8;
--navAktiv:#E3EAEE;--navAktivText:#283A44;--ergebnis:#E7EFEA;--farn:#9DB8A4;
--okBg:#E6F0E8;--okText:#2F5A3A;--warnBg:#FBEBDD;--warnText:#8A3E08;--fehlerBg:#FBE4E1;--fehlerText:#8F1C13;
--klA:#3F6B4A;--klAText:#FFFFFF;--klB:#B5560F;--klBText:#FFFFFF;--klC:#FBE4E1;--klCText:#8F1C13;--klCRand:#F3C5C0;
--schatten:0 20px 60px rgba(14,23,38,.18)}}

/* ---------- Grundlagen ---------- */
*{box-sizing:border-box}
html{background:var(--bg)}
body{margin:0;min-height:100vh;color:var(--text);background:var(--bg);
font:15px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,"Helvetica Neue",sans-serif;font-variant-numeric:tabular-nums}
main{max-width:1440px;margin:0 auto;padding:24px 32px 48px}
@media (max-width:700px){main{padding:16px 14px 40px}}
a{color:var(--akzent);text-decoration:none}
a:hover{text-decoration:underline}
[hidden]{display:none!important}
:focus-visible{outline:3px solid var(--akzent2);outline-offset:2px}
h1,h2,h3{margin:0}
.sub{color:var(--leise);font-size:13px;margin-top:4px}
.warn{color:var(--warn)}.ok{color:var(--ok)}.fehler{color:var(--fehler)}
code,.mono{font-family:ui-monospace,"Cascadia Mono",Consolas,monospace;font-size:13px}
::-webkit-scrollbar{width:10px;height:10px}
::-webkit-scrollbar-thumb{background:var(--scroll);border-radius:10px}
::-webkit-scrollbar-track{background:transparent}

/* ---------- Kopfleiste mit Navigation ---------- */
.kopf{position:sticky;top:0;z-index:30;background:var(--kopf);border-bottom:1px solid var(--rand)}
.kopf .innen{max-width:1440px;margin:0 auto;padding:0 32px;min-height:64px;display:flex;flex-wrap:wrap;align-items:center;gap:8px 20px}
@media (max-width:700px){.kopf .innen{padding:8px 14px}}
.marke{display:flex;align-items:center;gap:10px;font-weight:650;font-size:16px;color:var(--text);white-space:nowrap}
.marke:hover{text-decoration:none}
.marke svg{flex:none}
.marke .rot{fill:var(--marke)}
.marke em{font-style:normal;color:var(--marke)}
.marke small{display:block;font-size:11px;font-weight:500;color:var(--leise);line-height:1.1}
nav.haupt{display:flex;gap:4px;flex-wrap:wrap}
nav.haupt a{min-height:40px;display:inline-flex;align-items:center;padding:0 14px;border-radius:8px;color:var(--text2);font-weight:500}
nav.haupt a:hover{background:var(--bg2);text-decoration:none}
nav.haupt a.aktiv{background:var(--navAktiv);color:var(--navAktivText);font-weight:650}
.kopf .rechts{margin-left:auto;display:flex;flex-wrap:wrap;align-items:center;gap:8px}
.loswahl{display:inline-flex;align-items:center;gap:10px;min-height:40px;padding:0 12px;border:1px solid var(--rand);border-radius:10px;
background:var(--karte);color:var(--text);font-weight:600;max-width:340px}
.loswahl span{font-size:12px;color:var(--leise);font-weight:500}
.loswahl b{overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-weight:600}
.symbol{width:40px;height:40px;padding:0;display:inline-flex;align-items:center;justify-content:center;border-radius:10px}
.symbol svg{width:20px;height:20px}

/* ---------- Status-Chips ---------- */
.status{font-size:13px;color:var(--leise);display:flex;flex-wrap:wrap;gap:6px;align-items:center}
.status b{color:var(--text)}
.chip{display:inline-flex;align-items:center;gap:7px;padding:5px 11px;border-radius:999px;border:1px solid var(--rand);
background:transparent;color:var(--text2);font-size:13px;white-space:nowrap}
.chip.gut{background:var(--okBg);border-color:transparent;color:var(--okText);font-weight:600}
.chip.warn{background:var(--warnBg);border-color:transparent;color:var(--warnText);font-weight:600}
.chip.fehler{background:var(--fehlerBg);border-color:transparent;color:var(--fehlerText);font-weight:600}
a.chip{color:var(--text);font-weight:600}
a.chip:hover{border-color:var(--rand2);text-decoration:none}
.punkt{width:8px;height:8px;border-radius:50%;background:var(--ok);flex:none}
.punkt.aus{background:var(--fehler)}

/* ---------- Karten ---------- */
.karte{scroll-margin-top:84px;position:relative;background:var(--karte);border:1px solid var(--rand);border-radius:16px;padding:20px 24px;margin-top:20px;min-width:0}
@media (max-width:700px){.karte{padding:16px}}
.titel{display:block;font-size:16px;font-weight:650;color:var(--text);margin-bottom:12px}
.plotkopf{display:flex;flex-wrap:wrap;gap:4px 16px;align-items:baseline;justify-content:space-between}
.plotkopf .titel{margin-bottom:8px}
.plotkopf .sub{margin:0 0 8px;font-size:13px}
.etikett{font-size:12px;color:var(--leise);text-transform:uppercase;letter-spacing:.08em}
.raster2{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:0 20px}
.raster3{display:grid;grid-template-columns:repeat(auto-fit,minmax(320px,1fr));gap:0 20px}
@media (max-width:900px){.raster2{grid-template-columns:1fr}}

/* ---------- Bedienelemente ---------- */
label{color:var(--text2);font-size:14px;display:flex;gap:8px;align-items:center}
select,input[type=number],input[type=text],input[type=date],input[type=password],textarea{background:var(--feld);color:var(--text);
border:1px solid var(--rand2);border-radius:10px;padding:0 10px;min-height:40px;font:inherit;outline:none}
textarea{padding:8px 10px}
select:focus,input:focus,textarea:focus{border-color:var(--akzent2);box-shadow:0 0 0 3px var(--glow)}
input[type=number]{width:96px;text-align:right}
input[type=checkbox]{accent-color:var(--akzent2);width:18px;height:18px;margin:0}
input.geaendert{border:2px solid var(--warn)}
input.ungueltig{border:2px solid var(--fehler);box-shadow:0 0 0 3px rgba(var(--fr),.18)}
button{background:transparent;color:var(--text);border:1px solid var(--rand2);border-radius:10px;min-height:40px;padding:0 16px;
font:inherit;font-weight:600;cursor:pointer;transition:background .15s,border-color .15s}
button:hover{background:var(--bg2);border-color:var(--leise)}
button:active{transform:translateY(1px)}
button:disabled{opacity:.45;cursor:not-allowed}
button.primaer{background:var(--aktion);border-color:var(--aktion);color:var(--aktionText);font-weight:700}
button.primaer:hover{background:var(--aktionHover);border-color:var(--aktionHover)}
button.leise{border-color:transparent;color:var(--text2)}
button.stopp{background:transparent;border:2px solid var(--stopp);color:var(--stoppText);font-weight:750;letter-spacing:.03em}
button.stopp:hover{background:var(--fehlerBg)}
button.gefahr{background:var(--fehler);border-color:var(--fehler);color:#fff}
a.knopf{display:inline-flex;align-items:center;min-height:40px;padding:0 16px;border-radius:10px;border:1px solid var(--rand2);color:var(--text);font-weight:600}
a.knopf:hover{background:var(--bg2);text-decoration:none}
a.knopf.primaer{background:var(--aktion);border-color:var(--aktion);color:var(--aktionText);font-weight:700}
.leiste{display:flex;flex-wrap:wrap;gap:10px 16px;align-items:center}
.knoepfe{display:flex;flex-wrap:wrap;gap:8px;margin-top:16px}
.segment,.modus,.sprachwahl,.themawahl{display:inline-flex;gap:2px;border:1px solid var(--rand);border-radius:10px;padding:3px;background:var(--bg2)}
.segment button,.sprachwahl button,.themawahl button{border:0;min-height:32px;padding:0 12px;font-size:13px;background:transparent;color:var(--text2);border-radius:7px}
.segment button.aktiv,.sprachwahl button.aktiv,.themawahl button.aktiv{background:var(--navAktiv);color:var(--navAktivText)}
.awgitter{display:grid;grid-template-columns:minmax(0,1fr) auto;gap:10px 16px;align-items:center}
.awgitter label{display:block}

/* ---------- Tabellen ---------- */
table{border-collapse:collapse;font-variant-numeric:tabular-nums;width:100%;margin-top:8px;font-size:14px}
td,th{padding:8px 10px;text-align:right;border-bottom:1px solid var(--rand)}
th{color:var(--leise);font-weight:600;font-size:12px;text-transform:uppercase;letter-spacing:.05em;white-space:nowrap}
td:first-child,th:first-child{text-align:left}
td b{color:var(--text)}
.scroll{max-height:380px;overflow:auto}

/* ---------- Protokoll ---------- */
#log{height:280px;overflow:auto;white-space:pre-wrap;font:12px/1.45 ui-monospace,"Cascadia Mono",Consolas,monospace;
color:var(--logText);background:var(--logBg);border:1px solid var(--rand);border-radius:12px;padding:10px 12px;margin:0}

/* ---------- Werte ---------- */
.wert{font-size:52px;font-weight:700;letter-spacing:-1px;line-height:1.05}
.einh{font-size:22px;font-weight:500;color:var(--leise);margin-left:8px}
.motraster{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:12px}
.motwert{font-size:30px;font-weight:700;letter-spacing:-.5px}
.motkal{font-size:14px;line-height:1.5;margin-top:4px}
.motkal b{color:var(--text)}
.fl{display:inline-block;width:16px;height:3px;border-radius:2px;vertical-align:middle;margin:0 4px 0 2px}

/* ---------- Dialoge und Schritte ---------- */
dialog{background:var(--karte);color:var(--text);border:1px solid var(--rand);border-radius:20px;padding:24px 28px;
max-width:min(600px,calc(100vw - 32px));box-shadow:var(--schatten)}
dialog::backdrop{background:rgba(10,12,14,.65)}
dialog .titel{font-size:20px;font-weight:700}
.schritt{display:grid;grid-template-columns:32px 1fr;gap:4px 12px;padding:12px 0;border-bottom:1px solid var(--rand)}
.schritt:last-of-type{border-bottom:0}
.schritt .nr{width:28px;height:28px;border-radius:50%;display:grid;place-items:center;font-weight:700;font-size:13px;
background:var(--bg2);border:1px solid var(--rand2);color:var(--text2)}
.schritt.ok{color:inherit}
.schritt.ok .nr{background:var(--okBg);border-color:transparent;color:var(--okText);font-size:0}
.schritt.ok .nr::after{content:"✓";font-size:14px}
.schritt.jetzt .nr{background:var(--aktion);border-color:var(--aktion);color:var(--aktionText)}
.schritt b{font-size:15px}
.schritt .sub{margin:2px 0 0}
.schritt .knoepfe{margin-top:8px}

/* ---------- Hinweisleisten ---------- */
.banner{position:sticky;top:0;z-index:40;display:flex;flex-wrap:wrap;gap:6px 14px;align-items:center;justify-content:center;
padding:10px 16px;font-weight:650;text-align:center}
.banner.offline{background:var(--fehler);color:#fff}
.banner.sim{background:var(--warnBg);color:var(--warnText);border-bottom:2px solid var(--warn)}
.banner button{min-height:32px;padding:0 12px;font-size:13px}
body.offline [data-c]:not(.stopp),body.offline .sendet{opacity:.4;pointer-events:none}

/* STOPP-Leiste, solange der Antrieb fährt */
.stoppleiste{position:fixed;left:50%;bottom:16px;transform:translateX(-50%);z-index:50;display:flex;align-items:center;gap:14px;
padding:8px 8px 8px 20px;border:1px solid var(--stopp);border-radius:16px;background:var(--menue);backdrop-filter:blur(8px);
box-shadow:var(--schatten);max-width:calc(100vw - 32px)}
.stoppleiste span{font-weight:650;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;min-width:0}
.stoppleiste button.stopp{font-size:18px;min-height:52px;padding:0 30px;flex:none;background:var(--karte)}
body.faehrt main{padding-bottom:110px}

/* Rückmeldungen unten rechts */
.meldungen{position:fixed;right:16px;bottom:16px;z-index:45;display:flex;flex-direction:column;gap:6px;align-items:flex-end;
max-width:min(460px,calc(100vw - 32px));pointer-events:none}
body.faehrt .meldungen{bottom:96px}
.meldung{pointer-events:auto;padding:10px 14px;border:1px solid var(--rand);border-radius:12px;background:var(--karte);color:var(--text);
box-shadow:var(--schatten);font-size:13px;white-space:pre-wrap;animation:rein .15s ease-out}
.meldung.warn{background:var(--warnBg);color:var(--warnText);border-color:transparent}
.meldung.fehler{background:var(--fehlerBg);color:var(--fehlerText);border-color:transparent}
@keyframes rein{from{opacity:0;transform:translateY(6px)}}

/* Klassen A / B / Ausschuss */
.kls{display:inline-block;min-width:22px;padding:2px 8px;border-radius:6px;font-weight:700;text-align:center;font-size:12px}
.kls.A,.kl.A{background:var(--klA);color:var(--klAText)}
.kls.B,.kl.B{background:var(--klB);color:var(--klBText)}
.kls.C,.kl.C{background:var(--klC);color:var(--klCText);box-shadow:inset 0 0 0 1px var(--klCRand)}

/* Begriffe mit Erklärung (title) */
dt[title],th[title],td[title],label[title]{text-decoration:underline dotted var(--rand2);text-underline-offset:3px;cursor:help}

/* Touch (Tablet am Ladetisch): größere Bedienflächen */
@media (pointer:coarse){
  button,a.knopf,select,input[type=number],input[type=text],input[type=date]{min-height:48px}
  td button,td .chip{min-height:40px}
  input[type=checkbox]{width:24px;height:24px}
  nav.haupt a{min-height:48px}
  .segment button,.sprachwahl button,.themawahl button{min-height:40px}
}
)WEBSTIL";
