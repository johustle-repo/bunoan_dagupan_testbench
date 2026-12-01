// Web dashboard of the ABS CAN Tester, served at http://192.168.4.1/
// One screen: it finds the ABS module by itself, then Read codes / Clear codes.
// Make and CAN speed are under "Advanced". A second tab lists the history.
#pragma once

const char PAGE[] PROGMEM = R"PAGE(<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0f172a">
<title>ABS CAN Tester</title>
<style>
:root{--bg:#f1f5f9;--card:#fff;--ink:#0f172a;--mute:#64748b;--line:#e2e8f0;--soft:#f8fafc;--acc:#2563eb;
--ok:#16a34a;--okb:#dcfce7;--warn:#d97706;--warnb:#fef3c7;--bad:#dc2626;--badb:#fee2e2;--info:#0284c7;--infob:#e0f2fe}
@media (prefers-color-scheme:dark){:root{--bg:#0b1120;--card:#131c2e;--ink:#e2e8f0;--mute:#94a3b8;--line:#243047;--soft:#0f1729;
--okb:#052e1a;--warnb:#3a2a06;--badb:#3b0d0d;--infob:#082f49}}
*{box-sizing:border-box}html,body{margin:0}
body{font:16px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;background:var(--bg);color:var(--ink);padding-bottom:80px}
header{background:#0f172a;color:#fff;padding:12px 16px;display:flex;align-items:center;gap:10px}
header svg{width:34px;height:34px;flex:none}
h1{font-size:18px;margin:0;flex:1}
.conn{font-size:12.5px;display:flex;align-items:center;gap:6px;color:#cbd5e1}
.dot{width:9px;height:9px;border-radius:50%;background:#64748b}.dot.ok{background:#22c55e}.dot.bad{background:#ef4444}
main{max-width:560px;margin:0 auto;padding:14px}
.card{background:var(--card);border:1px solid var(--line);border-radius:16px;padding:16px;margin-bottom:14px;overflow-wrap:anywhere}
.state{display:flex;align-items:center;gap:14px}
.ico{width:52px;height:52px;border-radius:50%;display:grid;place-items:center;font-size:26px;font-weight:800;flex:none;background:var(--soft);color:var(--mute)}
.ico.ok{background:var(--okb);color:var(--ok)}.ico.warn{background:var(--warnb);color:var(--warn)}.ico.bad{background:var(--badb);color:var(--bad)}
.ico.busy::after{content:"";width:26px;height:26px;border:3px solid var(--info);border-right-color:transparent;border-radius:50%;animation:rot .8s linear infinite}
@keyframes rot{to{transform:rotate(360deg)}}
.state h2{margin:0;font-size:18px}.state p{margin:2px 0 0;color:var(--mute);font-size:14px}
.msg{display:none;margin-top:12px;padding:10px 12px;border-radius:10px;font-size:14.5px}
.msg.show{display:block}.msg.l0{background:var(--infob)}.msg.l1{background:var(--okb)}.msg.l2{background:var(--warnb)}.msg.l3{background:var(--badb)}
button{font:inherit;font-weight:650;border:0;border-radius:14px;cursor:pointer;min-height:48px;padding:10px 16px}
button:disabled{opacity:.4;cursor:not-allowed}button:active:not(:disabled){transform:scale(.98)}
.big{display:grid;grid-template-columns:1fr 1fr;gap:12px;margin-bottom:14px}
.big button{min-height:76px;font-size:18px}
.read{background:var(--acc);color:#fff}.clear{background:var(--card);color:var(--bad);border:2px solid var(--bad)}
.sec{background:var(--soft);color:var(--ink);border:1px solid var(--line);width:100%;margin-top:12px}
.dtc{border:1px solid var(--line);border-left:5px solid var(--warn);border-radius:12px;padding:11px 12px;margin-top:10px}
.dtc.act{border-left-color:var(--bad)}
.code{font:700 20px ui-monospace,Consolas,monospace}.ftb{font:600 13px ui-monospace,Consolas,monospace;color:var(--mute)}
.desc{margin:4px 0 6px;font-size:14.5px}
.tag{display:inline-block;font-size:12px;font-weight:650;padding:2px 9px;border-radius:99px;margin:0 4px 2px 0}
.tag.bad{background:var(--badb);color:var(--bad)}.tag.warn{background:var(--warnb);color:var(--warn)}.tag.info{background:var(--infob);color:var(--info)}.tag.ok{background:var(--okb);color:var(--ok)}
.hint{font-size:13.5px;color:var(--mute);margin:10px 0 0}
details summary{cursor:pointer;font-weight:650;color:var(--mute)}
label{display:block;font-size:13px;color:var(--mute);margin:12px 0 4px}
select{width:100%;font:inherit;color:var(--ink);background:var(--soft);border:1px solid var(--line);border-radius:10px;padding:10px;min-height:46px}
.he{display:flex;gap:10px;align-items:flex-start;padding:11px 0;border-top:1px solid var(--line)}.he:first-child{border-top:0;padding-top:0}
.he .w{font-size:12.5px;color:var(--mute)}.he .cs{font:600 13px ui-monospace,Consolas,monospace;color:var(--warn);margin-top:2px}
.empty{text-align:center;color:var(--mute);padding:20px 0}
.link{background:none;color:var(--bad);font-weight:600;font-size:14px;min-height:0;padding:8px 0;display:block;margin:4px auto 0}
nav{position:fixed;bottom:0;left:0;right:0;background:var(--card);border-top:1px solid var(--line);display:flex;padding:6px 6px calc(6px + env(safe-area-inset-bottom))}
nav button{flex:1;background:none;color:var(--mute);font-size:15px}nav button.on{color:var(--acc)}
.tab{display:none}.tab.on{display:block}
</style></head><body>
<header>
 <svg viewBox="0 0 40 40"><circle cx="20" cy="20" r="18" fill="none" stroke="#f59e0b" stroke-width="3"/><circle cx="20" cy="20" r="11.5" fill="none" stroke="#f59e0b" stroke-width="2"/><text x="20" y="24" text-anchor="middle" font-family="system-ui" font-weight="800" font-size="10" fill="#f59e0b">ABS</text></svg>
 <h1>ABS CAN Tester</h1>
 <span class="conn"><i class="dot" id="dot"></i><span id="conn">Connecting...</span></span>
</header>

<main>
<section class="tab on" id="tab-diag">
 <div class="card">
  <div class="state"><div class="ico busy" id="ico"></div><div><h2 id="sTitle">Connecting...</h2><p id="sText"></p></div></div>
  <button class="sec" id="bFind" onclick="find()" style="display:none">Search again</button>
  <div class="msg" id="msg"></div>
 </div>

 <div class="big">
  <button class="read" id="bRead" onclick="doRead()">Read codes</button>
  <button class="clear" id="bClear" onclick="doClear()">Clear codes</button>
 </div>

 <div id="result"></div>

 <div class="card">
  <details><summary>Advanced</summary>
   <label for="brand">Vehicle make</label><select id="brand"></select>
   <label for="baud">CAN speed</label>
   <select id="baud"><option value="AUTO">Auto</option><option>500</option><option>250</option><option>125</option><option>1000</option></select>
   <button class="sec" onclick="find()">Search for the ABS module</button>
   <p class="hint">Ignition ON, engine OFF. Plug into the OBD port (CAN-H pin 6, CAN-L pin 14). Pick the make if the search finds nothing.</p>
  </details>
 </div>
</section>

<section class="tab" id="tab-hist">
 <div class="card" id="hist"><div class="empty">Loading...</div></div>
 <button class="link" onclick="delHist()">Delete all history</button>
</section>
</main>

<nav><button class="on" data-t="diag" onclick="tab('diag')">Diagnose</button><button data-t="hist" onclick="tab('hist')">History</button></nav>

<script>
const MAKES=["Any make","Toyota / Lexus / Subaru","Honda / Acura","Nissan / Infiniti","Hyundai / Kia","Ford / Mazda","VW / Audi / Skoda / Seat"];
// Usual meanings. G = any make; 1 Toyota, 3 Nissan, 4 Hyundai/Kia, 5 Ford.
const DB={G:{C0031:"Left front wheel speed sensor",C0034:"Right front wheel speed sensor",C0035:"Left front wheel speed sensor",C0037:"Left rear wheel speed sensor",C003A:"Right rear wheel speed sensor",
C0040:"Right front wheel speed sensor",C0045:"Left rear wheel speed sensor",C0050:"Right rear wheel speed sensor",C0110:"ABS pump motor",C0121:"ABS valve relay",C0161:"Brake switch",C0265:"ABS module relay",C0550:"ABS module internal fault",
U0001:"CAN bus fault",U0073:"CAN bus off",U0100:"No communication with the engine ECU",U0101:"No communication with the transmission ECU",U0126:"No communication with the steering angle sensor",U0140:"No communication with the body module",U0155:"No communication with the instrument cluster"},
1:{C0200:"Right front wheel speed sensor",C0205:"Left front wheel speed sensor",C0210:"Right rear wheel speed sensor",C0215:"Left rear wheel speed sensor",C0226:"ABS solenoid, front right",C0236:"ABS solenoid, front left",
C0246:"ABS solenoid, rear right",C0256:"ABS solenoid, rear left",C0273:"ABS motor relay open",C0278:"ABS solenoid relay open",C1201:"Engine system fault (read engine codes)",C1241:"Low battery voltage",C1249:"Stop light switch open"},
3:{C1101:"Rear right wheel speed sensor",C1102:"Rear left wheel speed sensor",C1103:"Front right wheel speed sensor",C1104:"Front left wheel speed sensor",C1109:"Battery voltage / ground",C1111:"ABS pump motor",C1114:"ABS motor relay"},
4:{C1200:"Front left wheel speed sensor",C1203:"Front right wheel speed sensor",C1206:"Rear left wheel speed sensor",C1209:"Rear right wheel speed sensor"},
5:{C1095:"ABS pump motor",C1145:"Right front wheel speed sensor",C1155:"Left front wheel speed sensor",C1165:"Right rear wheel speed sensor",C1175:"Left rear wheel speed sensor",C1185:"ABS power relay"}};
const FTB={"01":"electrical fault","11":"short to ground","12":"short to battery","13":"open circuit","14":"short to ground or open","15":"short to battery or open","16":"voltage too low","17":"voltage too high",
"1C":"voltage out of range","1F":"intermittent","29":"signal invalid","2F":"erratic signal","31":"no signal","36":"frequency too low","38":"wrong frequency","49":"internal electronic fault","4B":"over temperature",
"54":"not calibrated","55":"not configured","62":"signal mismatch","64":"signal not plausible","71":"actuator stuck","81":"invalid data received","87":"missing message","88":"bus off","92":"performance fault","96":"internal fault"};
const $=id=>document.getElementById(id);
let S=null,lastMsg=-1,lastDtc="",histSeen=-1,autoFind=false,curTab="diag";

function esc(s){return String(s).replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]))}
function meaning(code,b){return (DB[b]&&DB[b][code])||DB.G[code]||({C:"Brake / chassis fault",U:"Communication fault",B:"Body fault",P:"Engine fault"}[code[0]]+" (see service manual)")}
function tags(st){const v=parseInt(st,16),t=[];if(v&1)t.push(["Active now","bad"]);else t.push(["Not active now","ok"]);
 if(v&8)t.push(["Stored","warn"]);if(v&4)t.push(["Pending","info"]);if(v&128)t.push(["Lamp on","bad"]);return t}
async function api(u,o){try{const r=await fetch(u,o);return await r.json()}catch(e){return null}}
async function cmd(q){const r=await api("/api/cmd?q="+q);if(!r||!r.ok)say(3,"Could not reach the tester. Is the phone on the ABS-CAN-Tester Wi-Fi?");return r&&r.ok}
function say(l,t){$("msg").className="msg show l"+l;$("msg").textContent=t}

$("brand").innerHTML=MAKES.map((m,i)=>`<option value="${i}">${m}</option>`).join("");
$("brand").value=localStorage.absMake||"0";$("baud").value=localStorage.absBaud||"AUTO";
$("brand").onchange=()=>{localStorage.absMake=$("brand").value;find()};
$("baud").onchange=async()=>{localStorage.absBaud=$("baud").value;if(await cmd("BAUD,"+$("baud").value))find()};

function find(){$("msg").className="msg";cmd("FIND,"+$("brand").value)}
function doRead(){$("msg").className="msg";cmd("READ")}
function doClear(){if(confirm("Clear the ABS fault codes?\n\nRepair the fault first. The tester reads the codes again right after."))cmd("CLEAR")}

function render(){const on=S.nano,found=S.brand>0||S.module!="";
 $("dot").className="dot "+(on?"ok":"bad");$("conn").textContent=on?"Connected":"Not connected";
 let ico="",title,text="";
 if(!on){ico="bad";title="Tester not connected";text="The Nano is not talking to the ESP32. Check its power and the D9 → GPIO16 wire."}
 else if(!S.can){ico="bad";title="CAN board not found";text="Check the MCP2515 wiring (CS D10, SI D11, SO D12, SCK D13) and its 5 V."}
 else if(S.finding){ico="busy";title="Looking for the ABS module...";text="Ignition ON, engine OFF."}
 else if(found){ico="ok";title="ABS module found";text=(S.brand?MAKES[S.brand]+" · ":"")+S.kbps+" kbps"}
 else if(S.found==0){ico="bad";title="No ABS module found";text="Ignition ON? Plugged in? Try picking the make under Advanced."}
 else{title="Ready";text="Searching starts by itself."}
 $("ico").className="ico "+ico;$("ico").textContent=ico=="ok"?"✓":ico=="bad"?"!":"";
 $("sTitle").textContent=title;$("sText").textContent=text;
 $("bFind").style.display=on&&S.can&&!S.finding&&S.found==0?"":"none";
 $("bRead").disabled=$("bClear").disabled=!on||S.busy||!found;
 $("bRead").textContent=S.busy&&!S.finding&&found?"Working...":"Read codes";
 if(on&&S.can&&!S.busy&&S.found<0&&!autoFind){autoFind=true;find()}
 if(lastMsg<0)lastMsg=S.msg.s;else if(S.msg.s!=lastMsg){lastMsg=S.msg.s;say(S.msg.l,S.msg.t)}
 renderDtc();
 if(S.histSeq!=histSeen&&curTab=="hist")loadHist()}

function renderDtc(){const d=S.dtc,key=d?d.seq+"/"+S.brand:"";if(key==lastDtc)return;lastDtc=key;
 if(!d){$("result").innerHTML="";return}
 const n=d.c.length;
 $("result").innerHTML=`<div class="card"><div class="state"><div class="ico ${n?"warn":"ok"}">${n||"✓"}</div><div><h2>${n?n+" fault code"+(n>1?"s":""):"No fault codes"}</h2>
  <p>${n?"Repair the fault, then press Clear codes.":"The ABS module has no faults stored."}${d.trunc?" Some codes did not fit.":""}</p></div></div>`
  +d.c.map(([code,ftb,st])=>{const f=FTB[ftb];return `<div class="dtc${parseInt(st,16)&1?" act":""}"><span class="code">${esc(code)}</span> <span class="ftb">-${esc(ftb)}</span>
  <div class="desc">${esc(meaning(code,S.brand))}${f?" — <b>"+f+"</b>":""}</div>${tags(st).map(t=>`<span class="tag ${t[1]}">${t[0]}</span>`).join("")}</div>`}).join("")
  +(d.c.some(c=>parseInt(c[2],16)&1)?`<p class="hint"><b>Active now</b> codes come back after clearing until the fault is repaired.</p>`:"")+`</div>`}

async function loadHist(){const h=await api("/api/history");if(!h)return;histSeen=S?S.histSeq:0;
 $("hist").innerHTML=h.length?h.map(e=>{const w=e.e?new Date(e.e*1000).toLocaleString([],{dateStyle:"medium",timeStyle:"short"}):"Power-on #"+e.b;
  const what=e.k=="C"?`<span class="tag info">Cleared</span>`:e.n?`<span class="tag warn">${e.n} code${e.n>1?"s":""}</span>`:`<span class="tag ok">No codes</span>`;
  return `<div class="he"><div style="flex:1">${what} <b>${e.m?MAKES[e.m]:"ABS module"}</b><div class="w">${esc(w)}</div>${e.c?`<div class="cs">${esc(e.c.split(",").join("  "))}</div>`:""}</div></div>`}).join("")
  :`<div class="empty">No history yet. Every read and clear is saved here.</div>`}
async function delHist(){if(confirm("Delete all history? This cannot be undone.")){await api("/api/history/clear",{method:"POST"});loadHist()}}

function tab(t){curTab=t;document.querySelectorAll(".tab").forEach(e=>e.classList.toggle("on",e.id=="tab-"+t));
 document.querySelectorAll("nav button").forEach(b=>b.classList.toggle("on",b.dataset.t==t));if(t=="hist")loadHist()}

let fails=0;
async function poll(){const s=await api("/api/state");
 if(s){S=s;fails=0;render()}else if(++fails==3){$("dot").className="dot bad";$("conn").textContent="No Wi-Fi";say(3,"Lost the connection. Is the phone still on the ABS-CAN-Tester Wi-Fi?")}
 setTimeout(poll,S&&S.busy?400:1000)}
if(location.hash=="#history")tab("hist");
api("/api/time?t="+Math.floor(Date.now()/1000));
poll();
</script></body></html>
)PAGE";
