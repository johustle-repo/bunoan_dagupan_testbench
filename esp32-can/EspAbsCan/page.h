// Web dashboard of the ABS CAN Tester, served at http://192.168.4.1/
// Phone-first: three tabs (Diagnose, History, Help), big buttons, plain words.
#pragma once

const char PAGE[] PROGMEM = R"PAGE(<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0f172a">
<title>ABS CAN Tester</title>
<style>
:root{--bg:#f1f5f9;--card:#fff;--ink:#0f172a;--mute:#64748b;--line:#e2e8f0;--soft:#f8fafc;
--acc:#2563eb;--acc2:#1d4ed8;--ok:#16a34a;--okb:#dcfce7;--warn:#d97706;--warnb:#fef3c7;--bad:#dc2626;--badb:#fee2e2;--info:#0284c7;--infob:#e0f2fe;
--r:14px;--sh:0 1px 2px rgba(15,23,42,.06),0 4px 14px rgba(15,23,42,.06)}
@media (prefers-color-scheme:dark){:root{--bg:#0b1120;--card:#131c2e;--ink:#e2e8f0;--mute:#94a3b8;--line:#243047;--soft:#0f1729;
--okb:#052e1a;--warnb:#3a2a06;--badb:#3b0d0d;--infob:#082f49;--sh:none}}
*{box-sizing:border-box}html,body{margin:0}
body{font:15px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;background:var(--bg);color:var(--ink);padding-bottom:84px}
header{position:sticky;top:0;z-index:5;background:#0f172a;color:#fff;padding:10px 14px 0}
.top{display:flex;align-items:center;gap:10px;max-width:760px;margin:0 auto}
.logo{width:34px;height:34px;flex:none}
h1{font-size:17px;margin:0;line-height:1.1}h1 small{display:block;font-weight:400;font-size:12px;color:#94a3b8}
.pills{display:flex;gap:6px;flex-wrap:wrap;max-width:760px;margin:8px auto 0;padding-bottom:10px}
.pill{display:inline-flex;align-items:center;gap:6px;font-size:12px;padding:3px 9px;border-radius:99px;background:#1e293b;color:#cbd5e1;white-space:nowrap}
.dot{width:8px;height:8px;border-radius:50%;background:#64748b}.dot.ok{background:#22c55e}.dot.warn{background:#f59e0b}.dot.bad{background:#ef4444}
.dot.busy{background:#38bdf8;animation:pulse 1s infinite}@keyframes pulse{50%{opacity:.3}}
main{max-width:760px;margin:0 auto;padding:12px}
.card{background:var(--card);border:1px solid var(--line);border-radius:var(--r);box-shadow:var(--sh);padding:14px;margin-bottom:12px}
.card h2{font-size:13px;letter-spacing:.06em;text-transform:uppercase;color:var(--mute);margin:0 0 10px;display:flex;align-items:center;gap:8px}
.num{display:inline-grid;place-items:center;width:20px;height:20px;border-radius:50%;background:var(--acc);color:#fff;font-size:11px;letter-spacing:0}
label.f{display:block;font-size:13px;color:var(--mute);margin:0 0 4px}
select,input{width:100%;font:inherit;color:var(--ink);background:var(--soft);border:1px solid var(--line);border-radius:10px;padding:11px 12px;min-height:46px}
select:focus,input:focus{outline:2px solid var(--acc);outline-offset:1px}
.row{display:grid;grid-template-columns:1fr 1fr;gap:10px}.row3{display:grid;grid-template-columns:2fr 1fr;gap:10px}
.row>*,.row3>*,.actions>*{min-width:0}main,.card{min-width:0;overflow-wrap:anywhere}
.sp{height:10px}
button{font:inherit;font-weight:600;border:0;border-radius:12px;padding:12px 16px;min-height:48px;cursor:pointer;display:inline-flex;align-items:center;justify-content:center;gap:8px;transition:transform .05s,filter .15s}
button:active{transform:scale(.98)}button:disabled{opacity:.45;cursor:not-allowed}
.b-pri{background:var(--acc);color:#fff}.b-pri:hover:not(:disabled){filter:brightness(1.08)}
.b-sec{background:var(--soft);color:var(--ink);border:1px solid var(--line)}
.b-bad{background:transparent;color:var(--bad);border:1.5px solid var(--bad)}
.b-badf{background:var(--bad);color:#fff}
.wide{width:100%}
.actions{display:grid;grid-template-columns:1.4fr 1fr;gap:10px}
.actions button{min-height:58px;font-size:16px}
.spin{width:16px;height:16px;border:2.5px solid currentColor;border-right-color:transparent;border-radius:50%;animation:rot .7s linear infinite;display:none}
.busy .spin{display:inline-block}@keyframes rot{to{transform:rotate(360deg)}}
.mods{display:grid;gap:8px;margin-top:10px}
.mod{display:flex;align-items:center;gap:10px;border:1.5px solid var(--line);border-radius:12px;padding:10px 12px;cursor:pointer;background:var(--soft)}
.mod.sel{border-color:var(--acc);background:color-mix(in srgb,var(--acc) 9%,var(--card))}
.mod b{display:block}.mod span{font-size:12px;color:var(--mute)}
.radio{width:18px;height:18px;border-radius:50%;border:2px solid var(--mute);flex:none}.mod.sel .radio{border:6px solid var(--acc)}
.hint{font-size:13px;color:var(--mute);margin:8px 0 0}
.banner{display:none;align-items:flex-start;gap:10px;border-radius:12px;padding:11px 13px;margin-bottom:12px;font-size:14px;border:1px solid transparent}
.banner.show{display:flex}.banner i{font-style:normal;font-size:18px;line-height:1.1}
.banner.l0{background:var(--infob);border-color:var(--info)}.banner.l1{background:var(--okb);border-color:var(--ok)}
.banner.l2{background:var(--warnb);border-color:var(--warn)}.banner.l3{background:var(--badb);border-color:var(--bad)}
.banner .x{margin-left:auto;background:none;border:0;min-height:0;padding:0 4px;color:var(--mute);font-size:18px}
.summary{display:flex;align-items:center;gap:14px}
.big{width:56px;height:56px;border-radius:16px;display:grid;place-items:center;font-size:28px;font-weight:800;flex:none}
.big.ok{background:var(--okb);color:var(--ok)}.big.warn{background:var(--warnb);color:var(--warn)}.big.none{background:var(--soft);color:var(--mute)}
.summary h3{margin:0;font-size:19px}.summary p{margin:2px 0 0;color:var(--mute);font-size:13px}
.dtc{border:1px solid var(--line);border-left:5px solid var(--warn);border-radius:12px;padding:11px 12px;margin-top:10px;background:var(--soft)}
.dtc.act{border-left-color:var(--bad)}
.dtc .hd{display:flex;align-items:baseline;gap:8px;flex-wrap:wrap}
.code{font:700 20px/1 ui-monospace,SFMono-Regular,Consolas,monospace;letter-spacing:.02em}
.ftb{font:600 12px ui-monospace,Consolas,monospace;color:var(--mute)}
.desc{margin:5px 0 6px;font-size:14px}
.tags{display:flex;gap:6px;flex-wrap:wrap}
.tag{font-size:11.5px;font-weight:600;padding:2px 8px;border-radius:99px;background:var(--line);color:var(--ink)}
.tag.bad{background:var(--badb);color:var(--bad)}.tag.warn{background:var(--warnb);color:var(--warn)}.tag.info{background:var(--infob);color:var(--info)}.tag.ok{background:var(--okb);color:var(--ok)}
.steps{display:flex;gap:4px;margin:0 0 12px;font-size:12px;color:var(--mute);overflow-x:auto}
.steps span{flex:1;min-width:max-content;text-align:center;padding:6px 8px;border-radius:99px;background:var(--card);border:1px solid var(--line)}
.steps span.on{background:var(--acc);border-color:var(--acc);color:#fff}.steps span.done{color:var(--ok);border-color:var(--ok)}
details{margin-top:4px}summary{cursor:pointer;color:var(--mute);font-size:13px;padding:4px 0}
.log{font:12px/1.5 ui-monospace,Consolas,monospace;max-height:240px;overflow:auto;margin-top:6px}
.log div{padding:2px 0;border-bottom:1px dashed var(--line)}.log .l1{color:var(--ok)}.log .l2{color:var(--warn)}.log .l3{color:var(--bad)}
nav{position:fixed;bottom:0;left:0;right:0;z-index:6;background:var(--card);border-top:1px solid var(--line);display:flex;justify-content:center;padding:6px 6px calc(6px + env(safe-area-inset-bottom))}
nav button{flex:1;max-width:200px;flex-direction:column;gap:2px;background:none;color:var(--mute);font-size:12px;min-height:54px;padding:4px}
nav button svg{width:22px;height:22px}nav button.on{color:var(--acc)}
.tab{display:none}.tab.on{display:block}
.he{border-top:1px solid var(--line);padding:11px 0}.he:first-child{border-top:0;padding-top:0}
.he .t{display:flex;gap:8px;align-items:center;flex-wrap:wrap}.he .when{font-size:12px;color:var(--mute);margin-left:auto}
.he .codes{display:flex;gap:6px;flex-wrap:wrap;margin-top:6px}
.chip{font:600 12.5px ui-monospace,Consolas,monospace;padding:3px 8px;border-radius:8px;background:var(--warnb);color:var(--warn)}
.empty{text-align:center;color:var(--mute);padding:22px 8px}
table{width:100%;border-collapse:collapse;font-size:13.5px}td{padding:6px 4px;border-bottom:1px solid var(--line);vertical-align:top}td:first-child{color:var(--mute);width:42%}
ol{padding-left:20px;margin:0}ol li{margin:4px 0}
.modal{position:fixed;inset:0;background:rgba(2,6,23,.55);display:none;align-items:flex-end;justify-content:center;z-index:20;padding:12px}
.modal.show{display:flex}@media (min-width:560px){.modal{align-items:center}}
.sheet{background:var(--card);border-radius:18px;padding:18px;max-width:420px;width:100%}
.sheet h3{margin:0 0 6px}.sheet p{margin:0 0 14px;color:var(--mute);font-size:14px}
.sheet .row button{width:100%}
.mute{color:var(--mute)}.mono{font-family:ui-monospace,Consolas,monospace}
</style></head><body>
<header>
 <div class="top">
  <svg class="logo" viewBox="0 0 40 40"><circle cx="20" cy="20" r="18" fill="none" stroke="#f59e0b" stroke-width="3"/><circle cx="20" cy="20" r="11.5" fill="none" stroke="#f59e0b" stroke-width="2"/><path d="M5 9a20 20 0 0 0 0 22M35 9a20 20 0 0 1 0 22" fill="none" stroke="#f59e0b" stroke-width="2.4" stroke-linecap="round"/><text x="20" y="24" text-anchor="middle" font-family="system-ui" font-weight="800" font-size="10" fill="#f59e0b">ABS</text></svg>
  <h1>ABS CAN Tester<small>Read &amp; clear ABS fault codes</small></h1>
 </div>
 <div class="pills">
  <span class="pill"><i class="dot" id="pNano"></i><span id="tNano">Tester</span></span>
  <span class="pill"><i class="dot" id="pBus"></i><span id="tBus">CAN bus</span></span>
  <span class="pill"><i class="dot" id="pMod"></i><span id="tMod">ABS module</span></span>
 </div>
</header>

<main>
<section class="tab on" id="tab-diag">
 <div class="steps" id="steps"><span>1 Find module</span><span>2 Read codes</span><span>3 Repair</span><span>4 Clear &amp; re-check</span></div>
 <div class="banner" id="banner"><i id="bIcon"></i><div id="bText"></div><button class="x" onclick="hideBanner()" aria-label="Close">&times;</button></div>

 <div class="card">
  <h2><span class="num">1</span>Vehicle &amp; ABS module</h2>
  <div class="row3">
   <div><label class="f" for="brand">Vehicle make</label>
    <select id="brand"></select></div>
   <div><label class="f" for="baud">CAN speed</label>
    <select id="baud"><option value="AUTO">Auto</option><option>500</option><option>250</option><option>125</option><option>1000</option></select></div>
  </div>
  <div id="customBox" style="display:none">
   <div class="sp"></div>
   <div class="row">
    <div><label class="f" for="cReq">Request ID (hex)</label><input id="cReq" class="mono" placeholder="7B0" maxlength="8" autocapitalize="characters"></div>
    <div><label class="f" for="cResp">Answer ID (hex)</label><input id="cResp" class="mono" placeholder="7B8" maxlength="8" autocapitalize="characters"></div>
   </div>
   <p class="hint">3 digits = 11-bit ID, 8 digits = 29-bit ID. Uses the CAN speed above (Auto = 500 kbps).</p>
  </div>
  <div class="sp"></div>
  <button class="b-sec wide" id="bFind" onclick="find()"><i class="spin"></i><span>Find ABS module</span></button>
  <div class="mods" id="mods"></div>
  <p class="hint" id="findHint">Ignition ON, engine OFF. Plug the tester into the OBD port (CAN-H pin 6, CAN-L pin 14).</p>
  <div class="sp"></div>
  <label class="f" for="note">Vehicle / customer note <span class="mute">(optional, saved in history)</span></label>
  <input id="note" placeholder="e.g. Vios ABC-1234, Juan" maxlength="40">
 </div>

 <div class="card">
  <h2><span class="num">2</span>Fault codes</h2>
  <div class="actions">
   <button class="b-pri" id="bRead" onclick="readCodes()"><i class="spin"></i><span>Read codes</span></button>
   <button class="b-bad" id="bClear" onclick="askClear()"><i class="spin"></i><span>Clear codes</span></button>
  </div>
  <div class="sp"></div>
  <div id="result"><div class="summary"><div class="big none">?</div><div><h3>Not read yet</h3><p>Find the ABS module, then press Read codes.</p></div></div></div>
  <div id="dtcs"></div>
 </div>

 <div class="card">
  <details><summary>Activity log</summary><div class="log" id="log"></div></details>
 </div>
</section>

<section class="tab" id="tab-hist">
 <div class="card">
  <h2>Reading history</h2>
  <input id="hSearch" placeholder="Search code or note..." oninput="renderHist()">
  <div class="sp"></div>
  <div class="row"><button class="b-sec" onclick="exportCsv()">Export CSV</button><button class="b-bad" onclick="askDelHist()">Delete all</button></div>
 </div>
 <div class="card" id="hist"><div class="empty">No history yet.</div></div>
</section>

<section class="tab" id="tab-help">
 <div class="card">
  <h2>How to use</h2>
  <ol>
   <li>Turn the ignition <b>ON</b> with the engine <b>OFF</b>, vehicle stopped.</li>
   <li>Pick the vehicle make (or <i>All makes</i>) and press <b>Find ABS module</b>.</li>
   <li>Press <b>Read codes</b>. Each code shows what it usually means and its state.</li>
   <li>Repair the fault (sensor, wiring, connector...).</li>
   <li>Press <b>Clear codes</b>. The tester reads again: a code that comes back is still failing.</li>
  </ol>
  <div class="sp"></div>
  <table>
   <tr><td><span class="tag bad">Active now</span></td><td>Failing at this moment. It will come back after clearing until repaired.</td></tr>
   <tr><td><span class="tag warn">Stored</span></td><td>Confirmed fault saved in memory.</td></tr>
   <tr><td><span class="tag info">Pending</span></td><td>Seen once, not confirmed yet.</td></tr>
   <tr><td><span class="tag bad">Lamp on</span></td><td>The module turns the ABS warning lamp on for it.</td></tr>
  </table>
  <p class="hint">Code meanings are the usual ones for that make. Always confirm with the service manual for the exact model.</p>
 </div>
 <div class="card">
  <h2>Wiring</h2>
  <table>
   <tr><td>OBD pin 6 / 14</td><td>MCP2515 CAN-H / CAN-L</td></tr>
   <tr><td>OBD pin 4/5, 16</td><td>GND, +12 V (through a 5 V regulator)</td></tr>
   <tr><td>MCP2515 CS, SI, SO, SCK, INT</td><td>Nano D10, D11, D12, D13, D2</td></tr>
   <tr><td>Nano D9 &rarr; ESP32 GPIO16</td><td>10k in series, 20k to GND</td></tr>
   <tr><td>ESP32 GPIO17 &rarr; Nano D8</td><td>direct</td></tr>
   <tr><td>GND</td><td>shared by Nano, ESP32, MCP2515</td></tr>
  </table>
 </div>
 <div class="card">
  <h2>Live status</h2>
  <table id="diagTbl"></table>
 </div>
</section>
</main>

<nav>
 <button class="on" data-t="diag" onclick="tab('diag')"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="12" cy="12" r="9"/><circle cx="12" cy="12" r="4"/></svg>Diagnose</button>
 <button data-t="hist" onclick="tab('hist')"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M3 12a9 9 0 1 0 3-6.7L3 8"/><path d="M3 3v5h5M12 7v5l3 2"/></svg>History</button>
 <button data-t="help" onclick="tab('help')"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="12" cy="12" r="9"/><path d="M9.5 9a2.5 2.5 0 1 1 3.5 2.3c-.7.3-1 .9-1 1.7M12 17h.01"/></svg>Help</button>
</nav>

<div class="modal" id="modal"><div class="sheet"><h3 id="mTitle"></h3><p id="mText"></p>
 <div class="row"><button class="b-sec" onclick="closeModal()">Cancel</button><button class="b-badf" id="mOk">OK</button></div></div></div>

<script>
const BRANDS=[["All makes (search all)",0],["Toyota / Lexus / Subaru",1],["Honda / Acura",2],["Nissan / Infiniti",3],["Hyundai / Kia",4],["Ford / Mazda",5],["VW / Audi / Skoda / Seat",6],["Custom IDs (advanced)","C"]];
const BNAME=["","Toyota / Lexus / Subaru","Honda / Acura","Nissan / Infiniti","Hyundai / Kia","Ford / Mazda","VW / Audi / Skoda / Seat"];
const KNOWN={"7B0/7B8":1,"18DA28F1/18DAF128":2,"740/760":3,"7D1/7D9":4,"760/768":5,"713/77D":6};
// Usual meanings. G = any make; 1 Toyota, 4 Hyundai/Kia, 5 Ford, 3 Nissan.
const DB={G:{C0031:"Left front wheel speed sensor circuit",C0034:"Right front wheel speed sensor circuit",C0037:"Left rear wheel speed sensor circuit",C003A:"Right rear wheel speed sensor circuit",
C0035:"Left front wheel speed sensor circuit",C0040:"Right front wheel speed sensor circuit",C0045:"Left rear wheel speed sensor circuit",C0050:"Right rear wheel speed sensor circuit",
C0110:"ABS pump motor circuit",C0121:"ABS valve relay circuit",C0161:"ABS / traction brake switch circuit",C0265:"ABS module relay circuit",C0550:"ABS module internal fault",
U0001:"High-speed CAN bus fault",U0073:"CAN bus off (module could not talk on the bus)",U0100:"Lost communication with the engine ECU",U0101:"Lost communication with the transmission ECU",
U0121:"Lost communication with the ABS module",U0126:"Lost communication with the steering angle sensor",U0140:"Lost communication with the body control module",U0155:"Lost communication with the instrument cluster",U0415:"Invalid data received from the ABS module"},
1:{C0200:"Right front wheel speed sensor signal",C0205:"Left front wheel speed sensor signal",C0210:"Right rear wheel speed sensor signal",C0215:"Left rear wheel speed sensor signal",
C0226:"ABS solenoid circuit (front right)",C0236:"ABS solenoid circuit (front left)",C0246:"ABS solenoid circuit (rear right)",C0256:"ABS solenoid circuit (rear left)",
C0273:"ABS motor relay circuit open",C0278:"ABS solenoid relay circuit open",C1201:"Engine control system malfunction (check engine codes)",C1203:"ECM communication circuit",C1241:"Low battery / power supply voltage",C1249:"Stop light switch circuit open"},
3:{C1101:"Rear right wheel speed sensor",C1102:"Rear left wheel speed sensor",C1103:"Front right wheel speed sensor",C1104:"Front left wheel speed sensor",C1109:"Power supply / ground (battery voltage)",C1111:"ABS pump motor",C1114:"ABS motor relay"},
4:{C1200:"Front left wheel speed sensor open / short",C1203:"Front right wheel speed sensor open / short",C1206:"Rear left wheel speed sensor open / short",C1209:"Rear right wheel speed sensor open / short"},
5:{C1095:"ABS pump motor circuit",C1145:"Right front wheel speed sensor input circuit",C1155:"Left front wheel speed sensor input circuit",C1165:"Right rear wheel speed sensor input circuit",C1175:"Left rear wheel speed sensor input circuit",C1185:"ABS power relay output circuit",
C1233:"Left front wheel speed input signal missing",C1234:"Right front wheel speed input signal missing",C1235:"Right rear wheel speed input signal missing",C1236:"Left rear wheel speed input signal missing"}};
const FTB={"00":"","01":"general electrical failure","02":"general signal failure","04":"system internal failure","07":"mechanical failure","08":"bus signal / message failure","09":"component failure",
"11":"short to ground","12":"short to battery","13":"open circuit","14":"short to ground or open","15":"short to battery or open","16":"voltage too low","17":"voltage too high","1C":"voltage out of range","1F":"intermittent circuit",
"21":"signal too small","22":"signal too large","23":"signal stuck low","24":"signal stuck high","27":"signal changes too fast","28":"signal offset out of range","29":"signal invalid","2F":"erratic signal",
"31":"no signal","36":"frequency too low","37":"frequency too high","38":"wrong frequency","41":"checksum failure","42":"memory failure","44":"data memory failure","45":"program memory failure","46":"calibration memory failure",
"47":"watchdog / safety failure","49":"internal electronic failure","4B":"over temperature","54":"missing calibration","55":"not configured","62":"signal compare failure","64":"signal not plausible",
"71":"actuator stuck","72":"actuator stuck open","73":"actuator stuck closed","81":"invalid data received","82":"message counter wrong","83":"message checksum wrong","86":"signal invalid","87":"missing message","88":"bus off","92":"performance / wrong operation","94":"unexpected operation","96":"component internal failure","98":"component over temperature"};
const $=id=>document.getElementById(id);
let S=null,lastBanner=-1,lastDtcKey="",histData=null,histSeqSeen=-1,op=null,opSeen=false,firstState=true,curTab="diag";

function esc(s){return String(s).replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]))}
function brandOf(m){return KNOWN[m]||0}
function meaning(code,b){return (b&&DB[b]&&DB[b][code])||DB.G[code]||(code[0]=="C"?"Chassis / brake system fault":code[0]=="U"?"Network / communication fault":code[0]=="B"?"Body system fault":"Powertrain fault")+(DB.G[code]||(b&&DB[b]&&DB[b][code])?"":" (see service manual)")}
function statusTags(p,st){if(p=="T"||!st)return [["Stored","warn"]];const v=parseInt(st,16),t=[];
 if(p=="U"){if(v&1)t.push(["Active now","bad"]);else if(v&2)t.push(["Failed this trip","bad"]);if(v&8)t.push(["Stored","warn"]);if(v&4)t.push(["Pending","info"]);if(v&128)t.push(["Lamp on","bad"]);if(!(v&9))t.push(["Not active now","ok"]);}
 else{const s=(v>>5)&3;t.push(s==3?["Active now","bad"]:s==2?["Pending","info"]:["Stored, not active now","warn"]);if(v&128)t.push(["Lamp on","bad"]);}
 return t}
function isActive(p,st){if(!st)return false;const v=parseInt(st,16);return p=="U"?(v&3)!=0:((v>>5)&3)==3}
function ago(ms){const s=Math.round(ms/1000);return s<5?"just now":s<60?s+" s ago":s<3600?Math.round(s/60)+" min ago":Math.round(s/3600)+" h ago"}
async function api(u,o){try{const r=await fetch(u,o);return await r.json()}catch(e){return null}}
async function cmd(q){const r=await api("/api/cmd?q="+encodeURIComponent(q));if(!r||!r.ok)showBanner(3,"Could not send the command ("+(r&&r.err||"no connection to the tester")+").");return r&&r.ok}

function fillBrands(){$("brand").innerHTML=BRANDS.map(b=>`<option value="${b[1]}">${b[0]}</option>`).join("");
 $("brand").value=localStorage.absBrand||"0";$("baud").value=localStorage.absBaud||"AUTO";$("cReq").value=localStorage.absReq||"";$("cResp").value=localStorage.absResp||"";brandChanged()}
function brandChanged(){const c=$("brand").value=="C";localStorage.absBrand=$("brand").value;$("customBox").style.display=c?"":"none";$("bFind").querySelector("span").textContent=c?"Use these IDs":"Find ABS module"}
$("brand").onchange=brandChanged;
$("baud").onchange=()=>{localStorage.absBaud=$("baud").value;cmd("BAUD,"+$("baud").value)};
let noteT;$("note").oninput=()=>{clearTimeout(noteT);noteT=setTimeout(()=>api("/api/note?v="+encodeURIComponent($("note").value)),600)};

function startOp(name){op=name;opSeen=false;render()}
async function find(){
 if($("brand").value=="C"){const q=$("cReq").value.trim().toUpperCase(),r=$("cResp").value.trim().toUpperCase();
  if(!/^[0-9A-F]{1,3}$|^[0-9A-F]{8}$/.test(q)||!/^[0-9A-F]{1,3}$|^[0-9A-F]{8}$/.test(r)||(q.length>3)!=(r.length>3)){showBanner(3,"Enter both IDs in hex: 3 digits (e.g. 7B0) or 8 digits (e.g. 18DA28F1), same length.");return}
  localStorage.absReq=q;localStorage.absResp=r;if(await cmd("TGT,"+q+","+r))showBanner(1,"Using module "+q+" → "+r+". Press Read codes.");return}
 startOp("find");if(!await cmd("FIND,"+$("brand").value))op=null}
async function readCodes(){startOp("read");if(!await cmd("READ"))op=null}
function askClear(){modal("Clear ABS codes?","This erases the stored fault codes in the ABS module and turns the lamp off if the fault is gone. Repair the fault first. The tester reads again right after.","Clear codes",async()=>{startOp("clear");if(!await cmd("CLEAR"))op=null})}
function pickMod(i){const m=S.mods[i];cmd("TGT,"+m.q+","+m.r)}

function showBanner(l,t){$("banner").className="banner show l"+l;$("bIcon").textContent=["ℹ️","✅","⚠️","❌"][l]||"";$("bText").textContent=t}
function hideBanner(){$("banner").className="banner"}
function modal(t,x,ok,fn){$("mTitle").textContent=t;$("mText").textContent=x;$("mOk").textContent=ok;$("mOk").onclick=()=>{closeModal();fn()};$("modal").classList.add("show")}
function closeModal(){$("modal").classList.remove("show")}
$("modal").onclick=e=>{if(e.target.id=="modal")closeModal()};

function setBtn(id,busy,dis,label){const b=$(id);b.classList.toggle("busy",busy);b.disabled=dis;if(label)b.querySelector("span").textContent=label}
function pill(id,tid,cls,txt){$(id).className="dot "+cls;$(tid).textContent=txt}

function render(){if(!S)return;
 const online=S.nano,hasMod=S.req!="-",busy=S.busy;
 if(op&&busy)opSeen=true;
 if(op&&opSeen&&!busy)op=null;
 pill("pNano","tNano",online?"ok":"bad",online?"Tester online":"Tester offline");
 pill("pBus","tBus",!online?"":S.finding?"busy":S.bus>0||S.txOk>0?"ok":S.bus==0?"warn":"",S.finding?"Searching...":(S.bus>0?S.bus:S.kbps)+" kbps"+(S.bus==0?" (silent)":""));
 const mb=brandOf(S.req+"/"+S.resp);
 pill("pMod","tMod",hasMod?(S.phase=="BUSY"?"busy":"ok"):"",hasMod?"ABS "+S.req+(mb?" · "+BNAME[mb].split(" /")[0]:""):"No module");
 const isC=$("brand").value=="C";
 setBtn("bFind",op=="find"||S.finding,!online||busy,isC?"Use these IDs":(op=="find"||S.finding)?"Searching...":"Find ABS module");
 setBtn("bRead",op=="read",!online||busy||!hasMod,op=="read"?"Reading...":"Read codes");
 setBtn("bClear",op=="clear",!online||busy||!hasMod,op=="clear"?"Clearing...":"Clear codes");
 // Steps.
 const st=$("steps").children,read=!!S.dtc;
 [hasMod,read,read&&S.dtc.c.length==0,false].forEach((d,i)=>{st[i].className=d?"done":""});
 const cur=!hasMod?0:!read?1:S.dtc.c.length?2:3;st[cur].className="on";
 // Modules.
 $("mods").innerHTML=S.mods.map((m,i)=>{const sel=m.q==S.req&&m.r==S.resp;return `<div class="mod${sel?" sel":""}" onclick="pickMod(${i})"><i class="radio"></i><div><b>${esc(BNAME[m.b]||"ABS module")}</b><span class="mono">${m.q} → ${m.r} · ${m.k} kbps</span></div></div>`}).join("");
 $("findHint").style.display=S.mods.length?"none":"";
 if(document.activeElement!=$("note")&&firstState)$("note").value=S.note;
 // Banner (only new ones after the page loaded).
 if(lastBanner<0)lastBanner=S.banner.s;else if(S.banner.s!=lastBanner){lastBanner=S.banner.s;showBanner(S.banner.l,S.banner.t)}
 if(!online&&!firstState)showBanner(3,"The tester (Nano) is not talking to the ESP32. Check the D9 → GPIO16 wire and GND, or reset the Nano.");
 renderDtc(mb);
 $("log").innerHTML=S.log.map(e=>`<div class="l${e.l}"><span class="mute">${ago(e.a)}</span> ${esc(e.m)}</div>`).join("");
 const P={U:"UDS (ISO 14229)",K:"KWP2000 on CAN",T:"KWP2000 (service 13)","?":"not known yet"};
 const rows=[["Tester (Nano) link",online?"online":"offline"],["Link lines / bad",S.linkLines+" / "+S.linkBad],["Tester state",S.phase],["CAN speed",S.kbps+" kbps"],
  ["ABS module",hasMod?S.req+" → "+S.resp:"none"],["Protocol",P[S.proto]||S.proto],["Frames received",S.rx],["Sent OK / failed",S.txOk+" / "+S.txFail],["CAN errors TX / RX",S.tec+" / "+S.rec],["Clock from phone",S.clock?"yes":"no"]];
 $("diagTbl").innerHTML=rows.map(r=>`<tr><td>${r[0]}</td><td>${esc(r[1])}</td></tr>`).join("");
 if(S.histSeq!=histSeqSeen&&curTab=="hist")loadHist();
 firstState=false}

function renderDtc(mb){const d=S.dtc;
 const key=d?d.seq+"|"+d.m+"|"+mb:"none";
 if(d){const t=$("readAgo");if(t)t.textContent=ago(d.a)}
 if(key==lastDtcKey)return;lastDtcKey=key;
 if(!d){$("result").innerHTML=`<div class="summary"><div class="big none">?</div><div><h3>Not read yet</h3><p>Find the ABS module, then press Read codes.</p></div></div>`;$("dtcs").innerHTML="";return}
 const n=d.c.length,b=brandOf(d.m);
 $("result").innerHTML=`<div class="summary"><div class="big ${n?"warn":"ok"}">${n?n:"✓"}</div><div><h3>${n?n+" fault code"+(n>1?"s":""):"No fault codes"}</h3><p>Module ${esc(d.m.replace("/"," → "))} · read <span id="readAgo">${ago(d.a)}</span>${d.trunc?" · list was too long, some codes not shown":""}</p></div></div>`;
 $("dtcs").innerHTML=d.c.map(c=>{const [code,ftb,st]=c,act=isActive(d.p,st),fm=ftb&&FTB[ftb.toUpperCase()];
  return `<div class="dtc${act?" act":""}"><div class="hd"><span class="code">${esc(code)}</span>${ftb?`<span class="ftb">-${esc(ftb)}</span>`:""}</div>
  <div class="desc">${esc(meaning(code,b))}${fm?` — <b>${esc(fm)}</b>`:""}</div>
  <div class="tags">${statusTags(d.p,st).map(t=>`<span class="tag ${t[1]}">${t[0]}</span>`).join("")}</div></div>`}).join("")
  +(n&&n==d.c.filter(c=>!isActive(d.p,c[2])).length&&d.p!="T"?`<p class="hint">None of these is failing right now. After the repair, Clear codes should remove them.</p>`:"")
  +(n&&d.c.some(c=>isActive(d.p,c[2]))?`<p class="hint">Codes marked <b>Active now</b> will come back after clearing until the fault is repaired.</p>`:"")}

// History.
async function loadHist(){const h=await api("/api/history");if(!h)return;histData=h;histSeqSeen=S?S.histSeq:h.seq;renderHist()}
function when(e){if(e.e)return new Date(e.e*1000).toLocaleString([], {dateStyle:"medium",timeStyle:"short"});
 return "Power-on #"+e.b+", +"+(e.s<60?e.s+" s":Math.round(e.s/60)+" min")}
function parseCodes(c){return c?c.split(",").map(x=>x.split(".")):[]}
function renderHist(){if(!histData)return;const q=$("hSearch").value.trim().toUpperCase();
 const L=histData.h.filter(e=>!q||(e.n.toUpperCase().includes(q)||e.c.toUpperCase().includes(q)||e.m.includes(q)));
 if(!L.length){$("hist").innerHTML=`<div class="empty">${histData.h.length?"Nothing matches.":"No history yet. Every read and clear is saved here."}</div>`;return}
 $("hist").innerHTML=L.map(e=>{const b=brandOf(e.m),codes=parseCodes(e.c);
  const badge=e.k=="C"?`<span class="tag info">Cleared</span>`:e.cnt?`<span class="tag warn">${e.cnt} code${e.cnt>1?"s":""}</span>`:`<span class="tag ok">No codes</span>`;
  return `<div class="he"><div class="t">${badge}<b>${esc(e.n||(b?BNAME[b]:"Vehicle"))}</b><span class="when">${esc(when(e))}</span></div>
  <div class="hint" style="margin-top:3px">ABS ${esc(e.m.replace("/"," → "))}${e.n&&b?" · "+BNAME[b]:""}</div>
  ${codes.length?`<div class="codes">${codes.map(c=>`<span class="chip" title="${esc(meaning(c[0],b))}">${esc(c[0])}${c[1]?"-"+esc(c[1]):""}</span>`).join("")}${e.cnt>codes.length?`<span class="hint">+${e.cnt-codes.length} more</span>`:""}</div>`:""}</div>`}).join("")}
function exportCsv(){if(!histData||!histData.h.length){showBanner(0,"No history to export.");return}
 const rows=[["When","Action","Note","Module","Code","Fault type","Status","Meaning"]];
 histData.h.forEach(e=>{const b=brandOf(e.m),c=parseCodes(e.c),w=when(e),a=e.k=="C"?"Clear":"Read";
  if(!c.length)rows.push([w,a,e.n,e.m,e.k=="C"?"":"none","","",""]);else c.forEach(x=>rows.push([w,a,e.n,e.m,x[0],x[1]?(FTB[x[1]]||x[1]):"",x[2]||"",meaning(x[0],b)]))});
 const csv=rows.map(r=>r.map(v=>'"'+String(v).replace(/"/g,'""')+'"').join(",")).join("\r\n");
 const a=document.createElement("a");a.href=URL.createObjectURL(new Blob([csv],{type:"text/csv"}));a.download="abs-history.csv";a.click()}
function askDelHist(){modal("Delete all history?","Every saved read and clear on this tester will be removed. This cannot be undone.","Delete",async()=>{await api("/api/history/clear",{method:"POST"});loadHist()})}

function tab(t){curTab=t;document.querySelectorAll(".tab").forEach(e=>e.classList.toggle("on",e.id=="tab-"+t));
 document.querySelectorAll("nav button").forEach(b=>b.classList.toggle("on",b.dataset.t==t));if(t=="hist")loadHist();scrollTo(0,0)}

let failCount=0;
async function poll(){const s=await api("/api/state");
 if(s){S=s;failCount=0;render()}else if(++failCount==3){pill("pNano","tNano","bad","No Wi-Fi link");showBanner(3,"Lost the connection to the tester. Is the phone still on the ABS-CAN-Tester Wi-Fi?")}
 setTimeout(poll,S&&S.busy?400:900)}
fillBrands();
if(location.hash=="#history")tab("hist");else if(location.hash=="#help")tab("help");
api("/api/time?t="+Math.floor(Date.now()/1000));
poll();
</script></body></html>
)PAGE";
