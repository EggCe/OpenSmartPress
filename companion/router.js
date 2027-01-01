/*
 * router.js - companion: answers the requests of the press page (press.h) without a Pico
 *
 * The press page runs unchanged in the companion; this script is loaded before it and replaces fetch() for the
 * Pico routes. The batches are kept in the IndexedDB "wz_begleiter" (store "lose": per batch the unchanged .wza
 * archive plus extra data; the names stay as they are because they are a stored format). Answered are:
 *   GET  /press/status             fixed state: no drive, setup done, batch = opened batch
 *   GET  /batches                  batches on the phone (id = number in the companion)
 *   GET  /batch/index?id=          index.bin from the archive
 *   GET  /batch/press?id=&nr=      pNNNN.bin from the archive (404 = deleted)
 *   GET  /batch/extra?id=          extra data (state in the companion)
 *   POST /batch/extra?id=          save extra data (at most 16 KB as on the Pico)
 *   POST /batch                    a=select|close|edit|delete; delete_press and new are rejected
 *   POST /cmd, /time               no effect
 * Everything else below "/" gets a 404. Layout of the archive: README (batch archive) and src/archive.h; format of the
 * extra data file for the way back: companion/README.md.
 *
 * If there is no batch on the device yet and the example was never loaded (localStorage osp_cmp_example),
 * example.wza (from tests/ppc2785.wza) is opened as the default batch; once deleted it does not come back.
 *
 * If a batch is opened again (same creation time and same name), the new archive replaces the old one; extra data
 * changed in the companion are carried over to the new state with mergeExtra() of the press page.
 */
(()=>{
"use strict";
const EXTRA_MAX_BYTES=16384;                                  // Pico: BATCH_EXTRA_MAX
const BATCHES=new Map();                                       // lid -> {r: record, files: Map name -> Uint8Array}
let active=0,quota=0;
try{active=+localStorage.getItem("osp_cmp_active")||0;}catch(e){}
const tx=(s,...a)=>typeof T==="function"?T(s,...a):s.replace(/\{(\d)\}/g,(m,i)=>String(a[i]));
const originalFetch=window.fetch.bind(window);
const tell=(t,kind)=>typeof notify==="function"?notify(t,kind):alert(t);

// ---------- IndexedDB ----------
const dbOpen=new Promise((ok,fail)=>{
  const r=indexedDB.open("wz_begleiter",1);
  r.onupgradeneeded=()=>r.result.createObjectStore("lose",{keyPath:"lid"});
  r.onsuccess=()=>ok(r.result);r.onerror=()=>fail(r.error);
});
function dbJob(kind,f){
  return dbOpen.then(db=>new Promise((ok,fail)=>{
    const t=db.transaction("lose",kind),q=f(t.objectStore("lose"));
    t.oncomplete=()=>ok(q&&q.result);t.onerror=t.onabort=()=>fail(t.error);
  }));
}
const dbWrite=r=>dbJob("readwrite",s=>s.put(r));
const dbDelete=lid=>dbJob("readwrite",s=>s.delete(lid));
const ready=dbJob("readonly",s=>s.getAll()).then(all=>{
  for(const r of all||[]){try{BATCHES.set(r.lid,{r,files:readArchive(r.wza).files});}catch(e){console.error(e);}}
  if(!BATCHES.has(active))active=0;
}).catch(e=>console.error(e)).then(loadExample).then(()=>{
  if(navigator.storage&&navigator.storage.estimate)navigator.storage.estimate().then(e=>{quota=e.quota||0;}).catch(()=>{});
  showBar();
});

// ---------- Batch archive (.wza) ----------
const CRC=(()=>{const t=new Uint32Array(256);for(let n=0;n<256;n++){let c=n;for(let k=0;k<8;k++)c=c&1?0xEDB88320^(c>>>1):c>>>1;t[n]=c>>>0;}return t;})();
function crc32(u){let c=0xFFFFFFFF;for(let i=0;i<u.length;i++)c=CRC[(c^u[i])&255]^(c>>>8);return (c^0xFFFFFFFF)>>>0;}
function readArchive(buf){
  const u=new Uint8Array(buf),dv=new DataView(buf),corrupt=()=>new Error(tx("Archive incomplete or damaged."));
  if(u.length<16||dv.getUint32(0,true)!==0x31415A57)throw new Error(tx("Not a batch archive (.wza)."));
  if(dv.getUint16(4,true)!==1)throw new Error(tx("Unknown archive version – update the companion."));
  const count=dv.getUint16(6,true),files=new Map();let o=16;
  for(let i=0;i<count;i++){
    if(o+20>u.length)throw corrupt();
    let e=o;while(e<o+16&&u[e])e++;
    const name=String.fromCharCode(...u.subarray(o,e)),g=dv.getUint32(o+16,true);
    if(!/^[a-z0-9_][a-z0-9._]{0,14}$/.test(name))throw corrupt();
    o+=20;
    if(o+g+4>u.length)throw corrupt();
    const content=u.subarray(o,o+g);
    if(crc32(content)!==dv.getUint32(o+g,true))throw new Error(tx("Checksum wrong – file damaged."));
    files.set(name,content);o+=g+4;
  }
  if(o!==u.length)throw corrupt();
  const m=files.get("meta.bin");
  if(!m||m.length<156||!files.has("index.bin"))throw corrupt();
  const md=new DataView(m.buffer,m.byteOffset,m.length);
  if(md.getUint32(0,true)!==0x31544953)throw corrupt();      // "SIT1" (BatchMeta)
  const text=(a,b)=>{const s=m.subarray(a,b),n=s.indexOf(0);return new TextDecoder().decode(n<0?s:s.subarray(0,n));};
  return {id:md.getUint16(6,true)||dv.getUint16(12,true),et:md.getUint32(8,true),name:text(12,60),note:text(60,156),files};
}
const textOf=u=>u?new TextDecoder().decode(u):"";
function extraText(files){                                    // zusatz.json of the archive, "{}" without the file
  try{const o=JSON.parse(textOf(files.get("zusatz.json"))||"{}");return JSON.stringify(o&&typeof o==="object"?o:{});}
  catch(e){return "{}";}
}
const entries=L=>Math.floor(L.files.get("index.bin").length/128);       // including deleted ones (like /batches of the Pico)
const presentCount=L=>{const u=L.files.get("index.bin");let n=0;for(let o=0;o+128<=u.length;o+=128)if(u[o+17]!==3)n++;return n;};

// Default batch: open example.wza once while the device is empty
async function loadExample(){
  try{
    if(BATCHES.size||localStorage.getItem("osp_cmp_example"))return;
    const r=await originalFetch("example.wza");
    if(!r.ok)return;
    await takeBatch(await r.arrayBuffer());
    localStorage.setItem("osp_cmp_example","1");
  }catch(e){console.warn(e);}
}

// Take over an archive: new batch or replacement for the same one (creation time + name, without a clock number + name)
async function openBatch(buf){
  await ready;
  return takeBatch(buf);
}
async function takeBatch(buf){
  const a=readArchive(buf);
  const old=[...BATCHES.values()].find(L=>L.r.qname===a.name&&(a.et>0?L.r.et===a.et:L.r.et===0&&L.r.qid===a.id));
  const base=extraText(a.files);
  let extra=base,lid;
  if(old){
    lid=old.r.lid;
    if(old.r.zusatz!==old.r.basis&&typeof mergeExtra==="function"){        // changed in the companion: carry over
      const r=mergeExtra(JSON.parse(old.r.basis),JSON.parse(old.r.zusatz),JSON.parse(base),true);
      extra=JSON.stringify(typeof adoptExtra==="function"?adoptExtra(r.z):r.z);
    }
  }else lid=BATCHES.has(a.id)?Math.max(...BATCHES.keys())+1:a.id;
  const r={lid,qid:a.id,et:a.et,qname:a.name,name:old?old.r.name:a.name,notiz:old?old.r.notiz:a.note,   // stored format: German keys
    wza:buf,basis:base,zusatz:extra,geladen:Math.floor(Date.now()/1000)};
  await dbWrite(r);
  BATCHES.set(lid,{r,files:a.files});
  setActive(lid);
  if(navigator.storage&&navigator.storage.persist)navigator.storage.persist().catch(()=>{});
  return {lid,replaced:!!old,name:a.name};
}
function setActive(lid){
  active=BATCHES.has(lid)?lid:0;
  try{localStorage.setItem("osp_cmp_active",String(active));}catch(e){}
  showBar();
}

// ---------- Answers to the Pico routes ----------
const json=(o,status)=>new Response(JSON.stringify(o),{status:status||200,headers:{"Content-Type":"application/json"}});
const binary=u=>new Response(u.slice(),{headers:{"Content-Type":"application/octet-stream"}});
const empty=s=>new Response("",{status:s||404});
const createdText=et=>{if(!et)return "-";const d=new Date(et*1000),z=n=>String(n).padStart(2,"0");
  return d.getFullYear()+"-"+z(d.getMonth()+1)+"-"+z(d.getDate())+" "+z(d.getHours())+":"+z(d.getMinutes());};
function status(){
  const L=BATCHES.get(active);
  return {t:0,ready:0,reason:"",state:"ready",busy:0,alarm:0,fw:"",fwd:"",ok:1,rate:0,cal:1,job:0,ref:0,sim:0,setup:3,
    pos:null,force:0,load:0,end:{cur:0,depth:null,end:null,force:null},
    par:{approach:5,vpress:1,vapproach:5,vreturn:5,calreturn:0,hold:0,compliance:0,diestop:0,stopforce:0,fmax:500,contact:2,vjog:5,spmm:0},
    simp:{tool:0,path:0,fmin:0,fmax:0,noise:0,crack:0,peak:0,pathmax:45},
    batch:L?{id:L.r.lid,name:L.r.name,n:entries(L)}:null,storage:storageInfo(),raw:null,
    press:{running:0,id:0,s:0,d:0,from:0,p:[]},ln:0};
}
function storageInfo(){let b=0;for(const L of BATCHES.values())b+=L.r.wza.byteLength+L.r.zusatz.length;return {b,g:quota||Math.max(b,50e6)};}
function batchList(){
  return {active,storage:storageInfo(),list:[...BATCHES.values()].sort((x,y)=>x.r.lid-y.r.lid).map(L=>
    ({id:L.r.lid,name:L.r.name,n:entries(L),created:createdText(L.r.et),et:L.r.et,note:L.r.notiz}))};
}
async function writeExtra(L,text){
  let o;try{o=JSON.parse(text);}catch(e){return empty(400);}
  if(!o||typeof o!=="object"||Array.isArray(o)||new TextEncoder().encode(text).length>EXTRA_MAX_BYTES)return empty(400);
  L.r.zusatz=text;await dbWrite(L.r);
  return json({ok:1});
}
async function batchAction(p){
  const a=p.get("a"),L=BATCHES.get(+p.get("id"));
  if(a==="select"&&L){setActive(L.r.lid);return json({ok:1});}
  if(a==="close"){setActive(0);return json({ok:1});}
  if(a==="edit"&&L){
    L.r.name=(p.get("name")||L.r.name).slice(0,47);L.r.notiz=(p.get("note")||"").slice(0,95);
    await dbWrite(L.r);showBar();return json({ok:1});
  }
  if(a==="delete"&&L){
    if(L.r.zusatz!==L.r.basis&&!confirm(tx("Additional data of this batch changed in the companion has not been exported yet. Delete anyway?")))
      return json({ok:0});
    await dbDelete(L.r.lid);BATCHES.delete(L.r.lid);
    if(active===L.r.lid)setActive(0);
    return json({ok:1});
  }
  tell(tx("Not possible in the companion – cartridges and batches are created and deleted on the Pico."),"warn");
  return json({ok:0});
}
function bodyText(init){
  const b=init&&init.body;
  return b===undefined||b===null?"":typeof b==="string"?b:b instanceof URLSearchParams?b.toString():String(b);
}
async function answer(path,q,method,init){
  await ready;
  const L=BATCHES.get(+q.get("id"));
  if(method==="GET"){
    if(path==="/press/status")return json(status());
    if(path==="/batches")return json(batchList());
    if(path==="/batch/index")return L?binary(L.files.get("index.bin")):empty();
    if(path==="/batch/press"){
      const d=L&&L.files.get("p"+String(+q.get("nr")).padStart(4,"0")+".bin");
      return d?binary(d):empty();
    }
    if(path==="/batch/extra")return L?new Response(L.r.zusatz,{headers:{"Content-Type":"application/json"}}):empty();
    return empty();
  }
  if(path==="/batch/extra")return L?writeExtra(L,bodyText(init)):empty();
  if(path==="/batch")return batchAction(new URLSearchParams(bodyText(init)));
  if(path==="/cmd"||path==="/time")return new Response("",{status:200});
  return empty();
}
window.fetch=(input,init)=>{
  if(typeof input==="string"&&input.startsWith("/")){
    const u=new URL(input,"http://pico");
    return answer(u.pathname,u.searchParams,((init&&init.method)||"GET").toUpperCase(),init);
  }
  return originalFetch(input,init);
};

// ---------- Links of the press page to the Pico ----------
document.addEventListener("click",e=>{
  const a=e.target.closest&&e.target.closest("a[href^='/']");
  if(!a)return;
  e.preventDefault();
  const u=new URL(a.getAttribute("href"),"http://pico"),L=BATCHES.get(+u.searchParams.get("id"));
  if(u.pathname==="/batch/archive"&&L)offerFile(new Blob([L.r.wza],{type:"application/octet-stream"}),"batch_"+String(L.r.qid).padStart(4,"0")+".wza",false);
},true);

// ---------- Share or download files ----------
async function offerFile(blob,name,share){
  const f=new File([blob],name,{type:blob.type});
  if(share&&navigator.canShare&&navigator.canShare({files:[f]})){
    try{await navigator.share({files:[f],title:name});return;}
    catch(e){if(e&&e.name==="AbortError")return;}
  }
  const a=document.createElement("a");
  a.href=URL.createObjectURL(f);a.download=name;
  document.body.appendChild(a);a.click();a.remove();
  setTimeout(()=>URL.revokeObjectURL(a.href),10000);
}
async function exportExtra(){
  await ready;
  const L=BATCHES.get(active);
  if(!L){tell(tx("No batch open."),"warn");return;}
  if(typeof sendExtra==="function"&&typeof extraDirty!=="undefined"&&extraDirty)await sendExtra();   // open inputs first
  const f={type:"opensmartpress-extra",v:2,batch:{id:L.r.qid,created:L.r.et,name:L.r.qname,n:entries(L)},
    exported:Math.floor(Date.now()/1000),base:JSON.parse(L.r.basis),extra:JSON.parse(L.r.zusatz)};
  await offerFile(new Blob([JSON.stringify(f,null,1)],{type:"application/json"}),
    "batch_"+String(L.r.qid).padStart(4,"0")+"_extra.json",true);
}

// ---------- Companion bar (HTML from companion/toolbar.html) ----------
const $b=id=>document.getElementById(id);
function showBar(){
  if(!$b("cmpBar"))return;
  const L=BATCHES.get(active);
  $b("cmpBatch").textContent=L?tx("Batch “{0}” · {1} cartridges",L.r.name,presentCount(L)):tx("no batch open");
  $b("cmpExport").disabled=!L;
  $b("cmpEmpty").hidden=BATCHES.size>0;
}
let installOffer=null;
window.addEventListener("beforeinstallprompt",e=>{e.preventDefault();installOffer=e;if($b("cmpInstall"))$b("cmpInstall").hidden=false;});
document.addEventListener("DOMContentLoaded",()=>{
  if(!$b("cmpBar"))return;
  $b("cmpOpen").onclick=()=>$b("cmpFile").click();
  $b("cmpFile").onchange=async()=>{
    const d=$b("cmpFile").files[0];$b("cmpFile").value="";
    if(!d)return;
    try{
      const r=await openBatch(await d.arrayBuffer());
      tell(r.replaced?tx("Batch “{0}” updated – additional data from the companion carried over.",r.name):tx("Batch “{0}” opened.",r.name),"");
    }catch(e){tell(tx("„{0}“: {1}",d.name,e.message||String(e)),"error");}
  };
  $b("cmpExport").onclick=exportExtra;
  $b("cmpInstall").onclick=async()=>{if(!installOffer)return;installOffer.prompt();await installOffer.userChoice.catch(()=>{});installOffer=null;$b("cmpInstall").hidden=true;};
  const ios=/iPad|iPhone|iPod/.test(navigator.userAgent)||(navigator.platform==="MacIntel"&&navigator.maxTouchPoints>1);
  const installed=navigator.standalone===true||matchMedia("(display-mode: standalone)").matches;
  $b("cmpHint").hidden=!(ios&&!installed);
  showBar();
  if("serviceWorker" in navigator&&window.isSecureContext)navigator.serviceWorker.register("sw.js").catch(e=>console.warn(e));
});

window.COMPANION={openBatch,exportExtra,readArchive};          // for tests
})();
