/*
 * weiche.js - Begleiter: beantwortet die Anfragen der Pressseite (presse.h) ohne Pico
 *
 * Die Pressseite läuft im Begleiter unverändert; dieses Skript wird vor ihr geladen und ersetzt fetch() für die
 * Pico-Routen. Die Lose liegen in der IndexedDB "wz_begleiter" (Speicher "lose", je Los das Archiv .wza unverändert
 * plus Zusatzdaten). Beantwortet werden:
 *   GET  /presse/status              fester Zustand: kein Antrieb, Einrichtung fertig, sit = geöffnetes Los
 *   GET  /sitzungen                  Lose auf dem Handy (id = Nummer im Begleiter)
 *   GET  /sitzung/index?id=          index.bin aus dem Archiv
 *   GET  /sitzung/presse?id=&nr=     pNNNN.bin aus dem Archiv (404 = gelöscht)
 *   GET  /sitzung/zusatz?id=         Zusatzdaten (Stand im Begleiter)
 *   POST /sitzung/zusatz?id=         Zusatzdaten speichern (höchstens 16 KB wie auf dem Pico)
 *   POST /sitzung                    a=wahl|zu|aendern|loeschen; presse_loeschen und neu werden abgelehnt
 *   POST /cmd, /zeit                 ohne Wirkung
 * Alles andere unter "/" bekommt 404. Aufbau des Archivs: README (Los-Archiv) und src/archiv.h; Format der
 * Zusatzdaten-Datei für den Rückweg: begleiter/README.md.
 *
 * Liegt auf dem Gerät noch kein Los und wurde das Beispiel noch nie geladen (localStorage wz_beg_beispiel), wird
 * beispiel.wza (aus tests/ppc2785.wza) als Vorgabe-Los geöffnet; nach dem Löschen kommt es nicht wieder.
 *
 * Wird ein Los erneut geöffnet (gleiche Erstellzeit und gleicher Name), ersetzt das neue Archiv das alte; im
 * Begleiter geänderte Zusatzdaten werden mit zZusammenfuehren() der Pressseite auf den neuen Stand übertragen.
 */
(()=>{
"use strict";
const ZUSATZ_MAX_B=16384;                                     // Pico: SITZUNG_ZUSATZ_MAX
const LOSE=new Map();                                          // lid -> {r: Datensatz, dateien: Map Name -> Uint8Array}
let aktiv=0,quote=0;
try{aktiv=+localStorage.getItem("wz_beg_aktiv")||0;}catch(e){}
const tx=(s,...a)=>typeof T==="function"?T(s,...a):s.replace(/\{(\d)\}/g,(m,i)=>String(a[i]));
const fetchOriginal=window.fetch.bind(window);
const melden=(t,art)=>typeof meldung==="function"?meldung(t,art):alert(t);

// ---------- IndexedDB ----------
const dbOffen=new Promise((ok,fehler)=>{
  const r=indexedDB.open("wz_begleiter",1);
  r.onupgradeneeded=()=>r.result.createObjectStore("lose",{keyPath:"lid"});
  r.onsuccess=()=>ok(r.result);r.onerror=()=>fehler(r.error);
});
function dbAuftrag(art,f){
  return dbOffen.then(db=>new Promise((ok,fehler)=>{
    const t=db.transaction("lose",art),q=f(t.objectStore("lose"));
    t.oncomplete=()=>ok(q&&q.result);t.onerror=t.onabort=()=>fehler(t.error);
  }));
}
const dbSchreiben=r=>dbAuftrag("readwrite",s=>s.put(r));
const dbLoeschen=lid=>dbAuftrag("readwrite",s=>s.delete(lid));
const bereit=dbAuftrag("readonly",s=>s.getAll()).then(alle=>{
  for(const r of alle||[]){try{LOSE.set(r.lid,{r,dateien:wzaLesen(r.wza).dateien});}catch(e){console.error(e);}}
  if(!LOSE.has(aktiv))aktiv=0;
}).catch(e=>console.error(e)).then(beispielLaden).then(()=>{
  if(navigator.storage&&navigator.storage.estimate)navigator.storage.estimate().then(e=>{quote=e.quota||0;}).catch(()=>{});
  leisteZeigen();
});

// ---------- Los-Archiv (.wza) ----------
const CRC=(()=>{const t=new Uint32Array(256);for(let n=0;n<256;n++){let c=n;for(let k=0;k<8;k++)c=c&1?0xEDB88320^(c>>>1):c>>>1;t[n]=c>>>0;}return t;})();
function crc32(u){let c=0xFFFFFFFF;for(let i=0;i<u.length;i++)c=CRC[(c^u[i])&255]^(c>>>8);return (c^0xFFFFFFFF)>>>0;}
function wzaLesen(buf){
  const u=new Uint8Array(buf),dv=new DataView(buf),kaputt=()=>new Error(tx("Archiv unvollständig oder beschädigt."));
  if(u.length<16||dv.getUint32(0,true)!==0x31415A57)throw new Error(tx("Keine Los-Archivdatei (.wza)."));
  if(dv.getUint16(4,true)!==1)throw new Error(tx("Archivversion unbekannt – Begleiter aktualisieren."));
  const anzahl=dv.getUint16(6,true),dateien=new Map();let o=16;
  for(let i=0;i<anzahl;i++){
    if(o+20>u.length)throw kaputt();
    let e=o;while(e<o+16&&u[e])e++;
    const name=String.fromCharCode(...u.subarray(o,e)),g=dv.getUint32(o+16,true);
    if(!/^[a-z0-9_][a-z0-9._]{0,14}$/.test(name))throw kaputt();
    o+=20;
    if(o+g+4>u.length)throw kaputt();
    const inhalt=u.subarray(o,o+g);
    if(crc32(inhalt)!==dv.getUint32(o+g,true))throw new Error(tx("Prüfsumme falsch – Datei beschädigt."));
    dateien.set(name,inhalt);o+=g+4;
  }
  if(o!==u.length)throw kaputt();
  const m=dateien.get("meta.bin");
  if(!m||m.length<156||!dateien.has("index.bin"))throw kaputt();
  const md=new DataView(m.buffer,m.byteOffset,m.length);
  if(md.getUint32(0,true)!==0x31544953)throw kaputt();       // "SIT1" (SitzungMeta)
  const text=(a,b)=>{const s=m.subarray(a,b),n=s.indexOf(0);return new TextDecoder().decode(n<0?s:s.subarray(0,n));};
  return {id:md.getUint16(6,true)||dv.getUint16(12,true),et:md.getUint32(8,true),name:text(12,60),notiz:text(60,156),dateien};
}
const textAus=u=>u?new TextDecoder().decode(u):"";
function zusatzText(dateien){                                 // zusatz.json des Archivs, "{}" ohne Datei
  try{const o=JSON.parse(textAus(dateien.get("zusatz.json"))||"{}");return JSON.stringify(o&&typeof o==="object"?o:{});}
  catch(e){return "{}";}
}
const eintraege=L=>Math.floor(L.dateien.get("index.bin").length/128);   // mit gelöschten (wie /sitzungen des Pico)
const vorhanden=L=>{const u=L.dateien.get("index.bin");let n=0;for(let o=0;o+128<=u.length;o+=128)if(u[o+17]!==3)n++;return n;};

// Vorgabe-Los: einmalig beispiel.wza öffnen, solange das Gerät leer ist
async function beispielLaden(){
  try{
    if(LOSE.size||localStorage.getItem("wz_beg_beispiel"))return;
    const r=await fetchOriginal("beispiel.wza");
    if(!r.ok)return;
    await losUebernehmen(await r.arrayBuffer());
    localStorage.setItem("wz_beg_beispiel","1");
  }catch(e){console.warn(e);}
}

// Archiv übernehmen: neues Los oder Ersatz für dasselbe Los (Erstellzeit + Name, ohne Uhr Nummer + Name)
async function losOeffnen(buf){
  await bereit;
  return losUebernehmen(buf);
}
async function losUebernehmen(buf){
  const a=wzaLesen(buf);
  const alt=[...LOSE.values()].find(L=>L.r.qname===a.name&&(a.et>0?L.r.et===a.et:L.r.et===0&&L.r.qid===a.id));
  const basis=zusatzText(a.dateien);
  let zusatz=basis,lid;
  if(alt){
    lid=alt.r.lid;
    if(alt.r.zusatz!==alt.r.basis&&typeof zZusammenfuehren==="function"){  // im Begleiter geändert: übertragen
      const r=zZusammenfuehren(JSON.parse(alt.r.basis),JSON.parse(alt.r.zusatz),JSON.parse(basis),true);
      zusatz=JSON.stringify(typeof zusatzUebernehmen==="function"?zusatzUebernehmen(r.z):r.z);
    }
  }else lid=LOSE.has(a.id)?Math.max(...LOSE.keys())+1:a.id;
  const r={lid,qid:a.id,et:a.et,qname:a.name,name:alt?alt.r.name:a.name,notiz:alt?alt.r.notiz:a.notiz,
    wza:buf,basis,zusatz,geladen:Math.floor(Date.now()/1000)};
  await dbSchreiben(r);
  LOSE.set(lid,{r,dateien:a.dateien});
  aktivSetzen(lid);
  if(navigator.storage&&navigator.storage.persist)navigator.storage.persist().catch(()=>{});
  return {lid,ersetzt:!!alt,name:a.name};
}
function aktivSetzen(lid){
  aktiv=LOSE.has(lid)?lid:0;
  try{localStorage.setItem("wz_beg_aktiv",String(aktiv));}catch(e){}
  leisteZeigen();
}

// ---------- Antworten auf die Pico-Routen ----------
const json=(o,status)=>new Response(JSON.stringify(o),{status:status||200,headers:{"Content-Type":"application/json"}});
const binaer=u=>new Response(u.slice(),{headers:{"Content-Type":"application/octet-stream"}});
const nichts=s=>new Response("",{status:s||404});
const erstText=et=>{if(!et)return "-";const d=new Date(et*1000),z=n=>String(n).padStart(2,"0");
  return d.getFullYear()+"-"+z(d.getMonth()+1)+"-"+z(d.getDate())+" "+z(d.getHours())+":"+z(d.getMinutes());};
function status(){
  const L=LOSE.get(aktiv);
  return {t:0,bereit:0,grund:"",zust:"BEREIT",bes:0,alarm:0,fw:"",fwd:"",ok:1,rate:0,kal:1,auftrag:0,ref:0,sim:0,einr:3,
    pos:null,kraft:0,last:0,end:{akt:0,tiefe:null,ende:null,kraft:null},
    par:{anfahrt:5,vpress:1,vanfahrt:5,vrueck:5,kalrueck:0,halt:0,nachg:0,fmax:500,kontakt:2,vfahrt:5,spmm:0},
    simp:{werkzeug:0,weg:0,fmin:0,fmax:0,rauschen:0,riss:0,spitze:0,wegmax:45},
    sit:L?{id:L.r.lid,name:L.r.name,n:eintraege(L)}:null,sp:speicher(),roh:null,
    pr:{lauf:0,id:0,s:0,d:0,ab:0,p:[]},ln:0};
}
function speicher(){let b=0;for(const L of LOSE.values())b+=L.r.wza.byteLength+L.r.zusatz.length;return {b,g:quote||Math.max(b,50e6)};}
function liste(){
  return {aktiv,sp:speicher(),liste:[...LOSE.values()].sort((x,y)=>x.r.lid-y.r.lid).map(L=>
    ({id:L.r.lid,name:L.r.name,n:eintraege(L),erst:erstText(L.r.et),et:L.r.et,notiz:L.r.notiz}))};
}
async function zusatzSchreiben(L,text){
  let o;try{o=JSON.parse(text);}catch(e){return nichts(400);}
  if(!o||typeof o!=="object"||Array.isArray(o)||new TextEncoder().encode(text).length>ZUSATZ_MAX_B)return nichts(400);
  L.r.zusatz=text;await dbSchreiben(L.r);
  return json({ok:1});
}
async function sitzungAktion(p){
  const a=p.get("a"),L=LOSE.get(+p.get("id"));
  if(a==="wahl"&&L){aktivSetzen(L.r.lid);return json({ok:1});}
  if(a==="zu"){aktivSetzen(0);return json({ok:1});}
  if(a==="aendern"&&L){
    L.r.name=(p.get("name")||L.r.name).slice(0,47);L.r.notiz=(p.get("notiz")||"").slice(0,95);
    await dbSchreiben(L.r);leisteZeigen();return json({ok:1});
  }
  if(a==="loeschen"&&L){
    if(L.r.zusatz!==L.r.basis&&!confirm(tx("Im Begleiter geänderte Zusatzdaten dieses Loses wurden noch nicht exportiert. Trotzdem löschen?")))
      return json({ok:0});
    await dbLoeschen(L.r.lid);LOSE.delete(L.r.lid);
    if(aktiv===L.r.lid)aktivSetzen(0);
    return json({ok:1});
  }
  melden(tx("Im Begleiter nicht möglich – Patronen und Lose werden auf dem Pico angelegt und gelöscht."),"warn");
  return json({ok:0});
}
function koerper(init){
  const b=init&&init.body;
  return b===undefined||b===null?"":typeof b==="string"?b:b instanceof URLSearchParams?b.toString():String(b);
}
async function antwort(pfad,q,methode,init){
  await bereit;
  const L=LOSE.get(+q.get("id"));
  if(methode==="GET"){
    if(pfad==="/presse/status")return json(status());
    if(pfad==="/sitzungen")return json(liste());
    if(pfad==="/sitzung/index")return L?binaer(L.dateien.get("index.bin")):nichts();
    if(pfad==="/sitzung/presse"){
      const d=L&&L.dateien.get("p"+String(+q.get("nr")).padStart(4,"0")+".bin");
      return d?binaer(d):nichts();
    }
    if(pfad==="/sitzung/zusatz")return L?new Response(L.r.zusatz,{headers:{"Content-Type":"application/json"}}):nichts();
    return nichts();
  }
  if(pfad==="/sitzung/zusatz")return L?zusatzSchreiben(L,koerper(init)):nichts();
  if(pfad==="/sitzung")return sitzungAktion(new URLSearchParams(koerper(init)));
  if(pfad==="/cmd"||pfad==="/zeit")return new Response("",{status:200});
  return nichts();
}
window.fetch=(eingabe,init)=>{
  if(typeof eingabe==="string"&&eingabe.startsWith("/")){
    const u=new URL(eingabe,"http://pico");
    return antwort(u.pathname,u.searchParams,((init&&init.method)||"GET").toUpperCase(),init);
  }
  return fetchOriginal(eingabe,init);
};

// ---------- Links der Pressseite auf den Pico ----------
document.addEventListener("click",e=>{
  const a=e.target.closest&&e.target.closest("a[href^='/']");
  if(!a)return;
  e.preventDefault();
  const u=new URL(a.getAttribute("href"),"http://pico"),L=LOSE.get(+u.searchParams.get("id"));
  if(u.pathname==="/sitzung/archiv"&&L)dateiAnbieten(new Blob([L.r.wza],{type:"application/octet-stream"}),"los_"+String(L.r.qid).padStart(4,"0")+".wza",false);
},true);

// ---------- Dateien teilen bzw. herunterladen ----------
async function dateiAnbieten(blob,name,teilen){
  const f=new File([blob],name,{type:blob.type});
  if(teilen&&navigator.canShare&&navigator.canShare({files:[f]})){
    try{await navigator.share({files:[f],title:name});return;}
    catch(e){if(e&&e.name==="AbortError")return;}
  }
  const a=document.createElement("a");
  a.href=URL.createObjectURL(f);a.download=name;
  document.body.appendChild(a);a.click();a.remove();
  setTimeout(()=>URL.revokeObjectURL(a.href),10000);
}
async function zusatzExportieren(){
  await bereit;
  const L=LOSE.get(aktiv);
  if(!L){melden(tx("Kein Los geöffnet."),"warn");return;}
  if(typeof zSenden==="function"&&typeof zOffen!=="undefined"&&zOffen)await zSenden();   // offene Eingaben zuerst
  const f={typ:"waegezelle-zusatz",v:1,los:{id:L.r.qid,erstellt:L.r.et,name:L.r.qname,n:eintraege(L)},
    exportiert:Math.floor(Date.now()/1000),basis:JSON.parse(L.r.basis),zusatz:JSON.parse(L.r.zusatz)};
  await dateiAnbieten(new Blob([JSON.stringify(f,null,1)],{type:"application/json"}),
    "los_"+String(L.r.qid).padStart(4,"0")+"_zusatz.json",true);
}

// ---------- Leiste des Begleiters (HTML aus begleiter/leiste.html) ----------
const $b=id=>document.getElementById(id);
function leisteZeigen(){
  if(!$b("begLeiste"))return;
  const L=LOSE.get(aktiv);
  $b("begLos").textContent=L?tx("Los „{0}“ · {1} Patronen",L.r.name,vorhanden(L)):tx("kein Los geöffnet");
  $b("begExport").disabled=!L;
  $b("begLeer").hidden=LOSE.size>0;
}
let installAngebot=null;
window.addEventListener("beforeinstallprompt",e=>{e.preventDefault();installAngebot=e;if($b("begInstall"))$b("begInstall").hidden=false;});
document.addEventListener("DOMContentLoaded",()=>{
  if(!$b("begLeiste"))return;
  $b("begOeffnen").onclick=()=>$b("begDatei").click();
  $b("begDatei").onchange=async()=>{
    const d=$b("begDatei").files[0];$b("begDatei").value="";
    if(!d)return;
    try{
      const r=await losOeffnen(await d.arrayBuffer());
      melden(r.ersetzt?tx("Los „{0}“ aktualisiert – Zusatzdaten aus dem Begleiter übernommen.",r.name):tx("Los „{0}“ geöffnet.",r.name),"");
    }catch(e){melden(tx("„{0}“: {1}",d.name,e.message||String(e)),"fehler");}
  };
  $b("begExport").onclick=zusatzExportieren;
  $b("begInstall").onclick=async()=>{if(!installAngebot)return;installAngebot.prompt();await installAngebot.userChoice.catch(()=>{});installAngebot=null;$b("begInstall").hidden=true;};
  const ios=/iPad|iPhone|iPod/.test(navigator.userAgent)||(navigator.platform==="MacIntel"&&navigator.maxTouchPoints>1);
  const installiert=navigator.standalone===true||matchMedia("(display-mode: standalone)").matches;
  $b("begHinweis").hidden=!(ios&&!installiert);
  leisteZeigen();
  if("serviceWorker" in navigator&&window.isSecureContext)navigator.serviceWorker.register("sw.js").catch(e=>console.warn(e));
});

window.BEGLEITER={losOeffnen,zusatzExportieren,wzaLesen};      // für Tests
})();
