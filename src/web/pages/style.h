/*
 * style.h - shared stylesheet of the web UI (/style.css)
 *
 * Two colour schemes with the same accents (fern, sage, flame):
 *   dark (asphalt/slate) and light (grey areas, white cards).
 * Choice in localStorage "osp_theme": "" = like the system, "light", "dark" (data-theme on <html>).
 * The page scripts read some variables for the charts (--accent, --accentRgb, --warnRgb, --errorRgb, --bright,
 * --quiet, --grid, --line, --ok, --warn, --error, --mean, --band, --glow): keep these names.
 * Used by the main page (press.h), scale & drive (device.h), the setup assistant (setup.h) and WLAN (wifi.h).
 */
#pragma once

static const char STYLE_CSS[] = R"STYLE(/* ---------- Colours: dark (default) ---------- */
:root{color-scheme:dark;
--bg:#1F2227;--bg2:#1A1D21;--field:#1F2227;--card:#262C32;--card2:#262C32;--text:#E9EDEA;--text2:#B6BFBA;--quiet:#8E9A94;
--border:#2F383F;--border2:#46525B;--accent:#9CC3A4;--accent2:#7BA383;--accentText:#14201A;--glow:rgba(123,163,131,.22);
--band:rgba(123,163,131,.16);--line:rgba(233,237,234,.42);--mean:#9CC3A4;--grid:#2F383F;--warn:#E0894A;--error:#EE6B5F;--ok:#7BA383;
--accentRgb:156,195,164;--accent2Rgb:123,163,131;--warnRgb:224,137,74;--errorRgb:238,107,95;--hover:#B5D6BC;--bright:#F4F7F5;--brand:#E5483F;
--action:#B5560F;--actionHover:#C7651B;--actionText:#FFFFFF;--stop:#EE6B5F;--stopText:#F2938A;
--topbar:#1A1D21;--menu:rgba(26,29,33,.94);--logBg:#181B1F;--logText:#C8D0CC;--scroll:#46525B;
--navActive:#283A44;--navActiveText:#E9EDEA;--result:#283A44;--fern:#4A5E50;
--okBg:#2A3A30;--okText:#B5D6BC;--warnBg:#3A2C20;--warnText:#E0894A;--errorBg:#4A2B22;--errorText:#F2938A;
--clsA:#7BA383;--clsAText:#14201A;--clsB:#B5560F;--clsBText:#FFFFFF;--clsC:#4A2B22;--clsCText:#F4A099;--clsCBorder:#8A3A30;
--shadow:0 20px 60px rgba(0,0,0,.45)}
/* ---------- Colours: light (chosen or from the system) ---------- */
:root[data-theme="light"]{color-scheme:light;
--bg:#F4F5F7;--bg2:#FFFFFF;--field:#FFFFFF;--card:#FFFFFF;--card2:#FFFFFF;--text:#0E1726;--text2:#3D4756;--quiet:#5D6776;
--border:#E2E5EA;--border2:#CBD0D8;--accent:#2F5A3A;--accent2:#3F6B4A;--accentText:#FFFFFF;--glow:rgba(63,107,74,.15);
--band:rgba(63,107,74,.12);--line:rgba(14,23,38,.4);--mean:#2F5A3A;--grid:#E7E9EE;--warn:#9A4A0D;--error:#B42318;--ok:#3F6B4A;
--accentRgb:47,90,58;--accent2Rgb:63,107,74;--warnRgb:181,86,15;--errorRgb:180,35,24;--hover:#3F6B4A;--bright:#0E1726;--brand:#BB0000;
--action:#B5560F;--actionHover:#A04B0C;--actionText:#FFFFFF;--stop:#B42318;--stopText:#B42318;
--topbar:#FFFFFF;--menu:rgba(255,255,255,.95);--logBg:#F7F8FA;--logText:#1D2B3C;--scroll:#CBD0D8;
--navActive:#E3EAEE;--navActiveText:#283A44;--result:#E7EFEA;--fern:#9DB8A4;
--okBg:#E6F0E8;--okText:#2F5A3A;--warnBg:#FBEBDD;--warnText:#8A3E08;--errorBg:#FBE4E1;--errorText:#8F1C13;
--clsA:#3F6B4A;--clsAText:#FFFFFF;--clsB:#B5560F;--clsBText:#FFFFFF;--clsC:#FBE4E1;--clsCText:#8F1C13;--clsCBorder:#F3C5C0;
--shadow:0 20px 60px rgba(14,23,38,.18)}
@media (prefers-color-scheme:light){:root:not([data-theme]),:root[data-theme=""]{color-scheme:light;
--bg:#F4F5F7;--bg2:#FFFFFF;--field:#FFFFFF;--card:#FFFFFF;--card2:#FFFFFF;--text:#0E1726;--text2:#3D4756;--quiet:#5D6776;
--border:#E2E5EA;--border2:#CBD0D8;--accent:#2F5A3A;--accent2:#3F6B4A;--accentText:#FFFFFF;--glow:rgba(63,107,74,.15);
--band:rgba(63,107,74,.12);--line:rgba(14,23,38,.4);--mean:#2F5A3A;--grid:#E7E9EE;--warn:#9A4A0D;--error:#B42318;--ok:#3F6B4A;
--accentRgb:47,90,58;--accent2Rgb:63,107,74;--warnRgb:181,86,15;--errorRgb:180,35,24;--hover:#3F6B4A;--bright:#0E1726;--brand:#BB0000;
--action:#B5560F;--actionHover:#A04B0C;--actionText:#FFFFFF;--stop:#B42318;--stopText:#B42318;
--topbar:#FFFFFF;--menu:rgba(255,255,255,.95);--logBg:#F7F8FA;--logText:#1D2B3C;--scroll:#CBD0D8;
--navActive:#E3EAEE;--navActiveText:#283A44;--result:#E7EFEA;--fern:#9DB8A4;
--okBg:#E6F0E8;--okText:#2F5A3A;--warnBg:#FBEBDD;--warnText:#8A3E08;--errorBg:#FBE4E1;--errorText:#8F1C13;
--clsA:#3F6B4A;--clsAText:#FFFFFF;--clsB:#B5560F;--clsBText:#FFFFFF;--clsC:#FBE4E1;--clsCText:#8F1C13;--clsCBorder:#F3C5C0;
--shadow:0 20px 60px rgba(14,23,38,.18)}}

/* ---------- Basics ---------- */
*{box-sizing:border-box}
html{background:var(--bg)}
body{margin:0;min-height:100vh;color:var(--text);background:var(--bg);
font:15px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,"Helvetica Neue",sans-serif;font-variant-numeric:tabular-nums}
main{max-width:1440px;margin:0 auto;padding:24px 32px 48px}
@media (max-width:700px){main{padding:16px 14px 40px}}
a{color:var(--accent);text-decoration:none}
a:hover{text-decoration:underline}
[hidden]{display:none!important}
:focus-visible{outline:3px solid var(--accent2);outline-offset:2px}
h1,h2,h3{margin:0}
.sub{color:var(--quiet);font-size:13px;margin-top:4px}
.warn{color:var(--warn)}.ok{color:var(--ok)}.error{color:var(--error)}
code,.mono{font-family:ui-monospace,"Cascadia Mono",Consolas,monospace;font-size:13px}
::-webkit-scrollbar{width:10px;height:10px}
::-webkit-scrollbar-thumb{background:var(--scroll);border-radius:10px}
::-webkit-scrollbar-track{background:transparent}

/* ---------- Top bar with navigation ---------- */
.topbar{position:sticky;top:0;z-index:30;background:var(--topbar);border-bottom:1px solid var(--border)}
.topbar .inner{max-width:1440px;margin:0 auto;padding:0 32px;min-height:64px;display:flex;flex-wrap:wrap;align-items:center;gap:8px 20px}
@media (max-width:700px){.topbar .inner{padding:8px 14px}}
.brand{display:flex;align-items:center;gap:10px;font-weight:650;font-size:16px;color:var(--text);white-space:nowrap}
.brand:hover{text-decoration:none}
.brand svg{flex:none}
.brand .red{fill:var(--brand)}
.brand em{font-style:normal;color:var(--brand)}
.brand small{display:block;font-size:11px;font-weight:500;color:var(--quiet);line-height:1.1}
nav.main{display:flex;gap:4px;flex-wrap:wrap}
nav.main a{min-height:40px;display:inline-flex;align-items:center;padding:0 14px;border-radius:8px;color:var(--text2);font-weight:500}
nav.main a:hover{background:var(--bg2);text-decoration:none}
nav.main a.active{background:var(--navActive);color:var(--navActiveText);font-weight:650}
.topbar .right{margin-left:auto;display:flex;flex-wrap:wrap;align-items:center;gap:8px}
.batchpick{display:inline-flex;align-items:center;gap:10px;min-height:40px;padding:0 12px;border:1px solid var(--border);border-radius:10px;
background:var(--card);color:var(--text);font-weight:600;max-width:340px}
.batchpick span{font-size:12px;color:var(--quiet);font-weight:500}
.batchpick b{overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-weight:600}
.icon{width:40px;height:40px;padding:0;display:inline-flex;align-items:center;justify-content:center;border-radius:10px}
.icon svg{width:20px;height:20px}

/* ---------- Status chips ---------- */
.status{font-size:13px;color:var(--quiet);display:flex;flex-wrap:wrap;gap:6px;align-items:center}
.status b{color:var(--text)}
.chip{display:inline-flex;align-items:center;gap:7px;padding:5px 11px;border-radius:999px;border:1px solid var(--border);
background:transparent;color:var(--text2);font-size:13px;white-space:nowrap}
.chip.good{background:var(--okBg);border-color:transparent;color:var(--okText);font-weight:600}
.chip.warn{background:var(--warnBg);border-color:transparent;color:var(--warnText);font-weight:600}
.chip.error{background:var(--errorBg);border-color:transparent;color:var(--errorText);font-weight:600}
a.chip{color:var(--text);font-weight:600}
a.chip:hover{border-color:var(--border2);text-decoration:none}
.dot{width:8px;height:8px;border-radius:50%;background:var(--ok);flex:none}
.dot.aus{background:var(--error)}

/* ---------- Cards ---------- */
.card{scroll-margin-top:84px;position:relative;background:var(--card);border:1px solid var(--border);border-radius:16px;padding:20px 24px;margin-top:20px;min-width:0}
@media (max-width:700px){.card{padding:16px}}
.title{display:block;font-size:16px;font-weight:650;color:var(--text);margin-bottom:12px}
.plothead{display:flex;flex-wrap:wrap;gap:4px 16px;align-items:baseline;justify-content:space-between}
.plothead .title{margin-bottom:8px}
.plothead .sub{margin:0 0 8px;font-size:13px}
.caption{font-size:12px;color:var(--quiet);text-transform:uppercase;letter-spacing:.08em}
.grid2{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:0 20px}
.grid3{display:grid;grid-template-columns:repeat(auto-fit,minmax(320px,1fr));gap:0 20px}
@media (max-width:900px){.grid2{grid-template-columns:1fr}}

/* ---------- Controls ---------- */
label{color:var(--text2);font-size:14px;display:flex;gap:8px;align-items:center}
select,input[type=number],input[type=text],input[type=date],input[type=password],textarea{background:var(--field);color:var(--text);
border:1px solid var(--border2);border-radius:10px;padding:0 10px;min-height:40px;font:inherit;outline:none}
textarea{padding:8px 10px}
select:focus,input:focus,textarea:focus{border-color:var(--accent2);box-shadow:0 0 0 3px var(--glow)}
input[type=number]{width:96px;text-align:right}
input[type=checkbox]{accent-color:var(--accent2);width:18px;height:18px;margin:0}
input.changed,select.changed{border:2px solid var(--warn)}
input.invalid{border:2px solid var(--error);box-shadow:0 0 0 3px rgba(var(--errorRgb),.18)}
button{background:transparent;color:var(--text);border:1px solid var(--border2);border-radius:10px;min-height:40px;padding:0 16px;
font:inherit;font-weight:600;cursor:pointer;transition:background .15s,border-color .15s}
button:hover{background:var(--bg2);border-color:var(--quiet)}
button:active{transform:translateY(1px)}
button:disabled{opacity:.45;cursor:not-allowed}
button.primary{background:var(--action);border-color:var(--action);color:var(--actionText);font-weight:700}
button.primary:hover{background:var(--actionHover);border-color:var(--actionHover)}
button.quiet{border-color:transparent;color:var(--text2)}
button.stop{background:transparent;border:2px solid var(--stop);color:var(--stopText);font-weight:750;letter-spacing:.03em}
button.stop:hover{background:var(--errorBg)}
button.danger{background:var(--error);border-color:var(--error);color:#fff}
a.button{display:inline-flex;align-items:center;min-height:40px;padding:0 16px;border-radius:10px;border:1px solid var(--border2);color:var(--text);font-weight:600}
a.button:hover{background:var(--bg2);text-decoration:none}
a.button.primary{background:var(--action);border-color:var(--action);color:var(--actionText);font-weight:700}
.toolbar{display:flex;flex-wrap:wrap;gap:10px 16px;align-items:center}
.buttons{display:flex;flex-wrap:wrap;gap:8px;margin-top:16px}
.segment,.mode,.langpick,.themepick{display:inline-flex;gap:2px;border:1px solid var(--border);border-radius:10px;padding:3px;background:var(--bg2)}
.segment button,.langpick button,.themepick button{border:0;min-height:32px;padding:0 12px;font-size:13px;background:transparent;color:var(--text2);border-radius:7px}
.segment button.active,.langpick button.active,.themepick button.active{background:var(--navActive);color:var(--navActiveText)}
.settinggrid{display:grid;grid-template-columns:minmax(0,1fr) auto;gap:10px 16px;align-items:center}
.settinggrid label{display:block}

/* ---------- Tables ---------- */
table{border-collapse:collapse;font-variant-numeric:tabular-nums;width:100%;margin-top:8px;font-size:14px}
td,th{padding:8px 10px;text-align:right;border-bottom:1px solid var(--border)}
th{color:var(--quiet);font-weight:600;font-size:12px;text-transform:uppercase;letter-spacing:.05em;white-space:nowrap}
td:first-child,th:first-child{text-align:left}
td b{color:var(--text)}
.scroll{max-height:380px;overflow:auto}

/* ---------- Log ---------- */
#log{height:280px;overflow:auto;white-space:pre-wrap;font:12px/1.45 ui-monospace,"Cascadia Mono",Consolas,monospace;
color:var(--logText);background:var(--logBg);border:1px solid var(--border);border-radius:12px;padding:10px 12px;margin:0}

/* ---------- Values ---------- */
.value{font-size:52px;font-weight:700;letter-spacing:-1px;line-height:1.05}
.unit{font-size:22px;font-weight:500;color:var(--quiet);margin-left:8px}
.motgrid{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:12px}
.motvalue{font-size:30px;font-weight:700;letter-spacing:-.5px}
.motkal{font-size:14px;line-height:1.5;margin-top:4px}
.motkal b{color:var(--text)}
.swatch{display:inline-block;width:16px;height:3px;border-radius:2px;vertical-align:middle;margin:0 4px 0 2px}

/* ---------- Dialogs and steps ---------- */
dialog{background:var(--card);color:var(--text);border:1px solid var(--border);border-radius:20px;padding:24px 28px;
max-width:min(600px,calc(100vw - 32px));box-shadow:var(--shadow)}
dialog::backdrop{background:rgba(10,12,14,.65)}
dialog .title{font-size:20px;font-weight:700}
.step{display:grid;grid-template-columns:32px 1fr;gap:4px 12px;padding:12px 0;border-bottom:1px solid var(--border)}
.step:last-of-type{border-bottom:0}
.step .nr{width:28px;height:28px;border-radius:50%;display:grid;place-items:center;font-weight:700;font-size:13px;
background:var(--bg2);border:1px solid var(--border2);color:var(--text2)}
.step.ok{color:inherit}
.step.ok .nr{background:var(--okBg);border-color:transparent;color:var(--okText);font-size:0}
.step.ok .nr::after{content:"✓";font-size:14px}
.step.now .nr{background:var(--action);border-color:var(--action);color:var(--actionText)}
.step b{font-size:15px}
.step .sub{margin:2px 0 0}
.step .buttons{margin-top:8px}

/* ---------- Banners ---------- */
.banner{position:sticky;top:0;z-index:40;display:flex;flex-wrap:wrap;gap:6px 14px;align-items:center;justify-content:center;
padding:10px 16px;font-weight:650;text-align:center}
.banner.offline{background:var(--error);color:#fff}
.banner.sim{background:var(--warnBg);color:var(--warnText);border-bottom:2px solid var(--warn)}
.banner button{min-height:32px;padding:0 12px;font-size:13px}
body.offline [data-c]:not(.stop),body.offline .sends{opacity:.4;pointer-events:none}

/* STOP bar while the drive moves */
.stopbar{position:fixed;left:50%;bottom:16px;transform:translateX(-50%);z-index:50;display:flex;align-items:center;gap:14px;
padding:8px 8px 8px 20px;border:1px solid var(--stop);border-radius:16px;background:var(--menu);backdrop-filter:blur(8px);
box-shadow:var(--shadow);max-width:calc(100vw - 32px)}
.stopbar span{font-weight:650;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;min-width:0}
.stopbar button.stop{font-size:18px;min-height:52px;padding:0 30px;flex:none;background:var(--card)}
body.moving main{padding-bottom:110px}

/* Notices at the bottom right */
.notices{position:fixed;right:16px;bottom:16px;z-index:45;display:flex;flex-direction:column;gap:6px;align-items:flex-end;
max-width:min(460px,calc(100vw - 32px));pointer-events:none}
body.moving .notices{bottom:96px}
.notice{pointer-events:auto;padding:10px 14px;border:1px solid var(--border);border-radius:12px;background:var(--card);color:var(--text);
box-shadow:var(--shadow);font-size:13px;white-space:pre-wrap;animation:slidein .15s ease-out}
.notice.warn{background:var(--warnBg);color:var(--warnText);border-color:transparent}
.notice.error{background:var(--errorBg);color:var(--errorText);border-color:transparent}
@keyframes slidein{from{opacity:0;transform:translateY(6px)}}

/* Classes A / B / reject */
.clschip{display:inline-block;min-width:22px;padding:2px 8px;border-radius:6px;font-weight:700;text-align:center;font-size:12px}
.clschip.A,.cls.A{background:var(--clsA);color:var(--clsAText)}
.clschip.B,.cls.B{background:var(--clsB);color:var(--clsBText)}
.clschip.C,.cls.C{background:var(--clsC);color:var(--clsCText);box-shadow:inset 0 0 0 1px var(--clsCBorder)}

/* Terms with an explanation (title) */
dt[title],th[title],td[title],label[title]{text-decoration:underline dotted var(--border2);text-underline-offset:3px;cursor:help}

/* Touch (tablet at the loading bench): larger controls */
@media (pointer:coarse){
  button,a.button,select,input[type=number],input[type=text],input[type=date]{min-height:48px}
  td button,td .chip{min-height:40px}
  input[type=checkbox]{width:24px;height:24px}
  nav.main a{min-height:48px}
  .segment button,.langpick button,.themepick button{min-height:40px}
}
)STYLE";
