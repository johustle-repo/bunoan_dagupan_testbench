// Web page of the ESP32 Universal CAN Module (kept in a .h file so the
// Arduino prototype generator does not read its JavaScript as C++).
#pragma once
#include <pgmspace.h>

// Plain ASCII only (HTML entities / \u escapes), so it shows the same
// whatever character set the browser picks.
const char PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Universal CAN Module</title>
<style>
:root{--bg:#0b0e13;--card:#141922;--card2:#1a202b;--line:#262e3b;--text:#e8ecf2;--dim:#8b95a5;--faint:#5c6676;
--ok:#34d399;--warn:#fbbf24;--bad:#f87171;--accent:#60a5fa;--r:14px}
*{box-sizing:border-box}html,body{margin:0}
body{background:radial-gradient(1200px 600px at 20% -10%,#16202f 0,var(--bg) 60%);background-attachment:fixed;color:var(--text);
font:15px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;min-height:100vh}
header{padding:12px 18px;border-bottom:1px solid var(--line);background:rgba(11,14,19,.85);backdrop-filter:blur(8px);position:sticky;top:0;z-index:5}
.row{display:flex;align-items:center;gap:10px;flex-wrap:wrap}
.brand{display:flex;align-items:center;gap:10px;margin-right:auto}
.logo{width:34px;height:34px;border-radius:10px;background:linear-gradient(135deg,#2563eb,#60a5fa);display:grid;place-items:center;font-weight:800;font-size:13px}
h1{font-size:16px;margin:0}.sub{color:var(--dim);font-size:12px}
.chain{display:flex;align-items:center;gap:5px;font-size:12px;color:var(--dim)}
.node{display:flex;align-items:center;gap:6px;padding:3px 9px;border:1px solid var(--line);border-radius:999px;background:var(--card)}
.node i{width:8px;height:8px;border-radius:50%;background:var(--faint)}
.node.on i{background:var(--ok);box-shadow:0 0 8px var(--ok)}.node.off i{background:var(--bad)}.node.mid i{background:var(--warn)}
.wire{width:12px;height:2px;background:var(--line)}
.seg{display:flex;border:1px solid var(--line);border-radius:10px;overflow:hidden}
.seg button{border:0;border-right:1px solid var(--line);border-radius:0;background:var(--card);padding:7px 12px}
.seg button:last-child{border-right:0}.seg button.act{background:#1e3a8a;color:#fff}
button,select,input{font:inherit;color:var(--text);background:var(--card2);border:1px solid var(--line);border-radius:9px;padding:7px 11px}
button{cursor:pointer;font-weight:600}button:hover{border-color:var(--accent)}button:disabled{opacity:.45;cursor:default}
button.pri{background:#1d4ed8;border-color:#2563eb}button.dng{background:#7f1d1d;border-color:#b91c1c}
input{min-width:0}input[type=range]{padding:0;width:100%}input[type=checkbox]{width:auto}
nav{display:flex;gap:4px;margin-top:10px}
nav button{background:transparent;border:0;border-bottom:2px solid transparent;border-radius:0;padding:6px 10px;color:var(--dim)}
nav button.act{color:var(--text);border-bottom-color:var(--accent)}
main{padding:16px 18px;max-width:1200px;margin:auto;display:grid;gap:14px}
.card{background:linear-gradient(180deg,var(--card2),var(--card));border:1px solid var(--line);border-radius:var(--r);padding:14px 16px}
.label{color:var(--dim);font-size:11.5px;font-weight:600;letter-spacing:.06em;text-transform:uppercase;margin-bottom:8px}
.strip{display:flex;flex-wrap:wrap;gap:8px 18px;font-size:13px;color:var(--dim)}.strip b{color:var(--text);font-weight:600}
.tiles{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:10px}
.tile{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:10px 12px}
.tile .v{font-size:26px;font-weight:700;font-variant-numeric:tabular-nums}.tile .u{color:var(--dim);font-size:13px;margin-left:4px}
.tile .n{color:var(--dim);font-size:12px}
.two{display:grid;grid-template-columns:1fr 1fr;gap:14px}@media(max-width:820px){.two{grid-template-columns:minmax(0,1fr)}}
table{width:100%;border-collapse:collapse;font-size:13px}
th{text-align:left;color:var(--dim);font-weight:600;font-size:11.5px;text-transform:uppercase;letter-spacing:.05em;padding:6px 8px;border-bottom:1px solid var(--line)}
td{padding:5px 8px;border-bottom:1px solid #1c2230;font-variant-numeric:tabular-nums}
.mono{font-family:ui-monospace,Consolas,monospace}
.scroll{overflow-x:auto}
.byte{display:inline-block;width:2.2em;text-align:center;border-radius:4px}
.byte.hot{background:rgba(251,191,36,.35);color:#fff}
.codes{display:flex;flex-wrap:wrap;gap:6px}.code{font-family:ui-monospace,Consolas,monospace;padding:3px 8px;border-radius:7px;border:1px solid var(--line);background:var(--card)}
.code.s{border-color:#b91c1c;color:#fecaca}.code.p{border-color:#a16207;color:#fde68a}.code.m{border-color:#7c3aed;color:#ddd6fe}
.ok{color:var(--ok)}.warn{color:var(--warn)}.bad{color:var(--bad)}.dim{color:var(--dim)}
.hint{color:var(--dim);font-size:12.5px;margin-top:8px}
.banner{border:1px solid #a16207;background:rgba(161,98,7,.12);color:#fde68a;border-radius:10px;padding:9px 12px;font-size:13px}
.form{display:flex;flex-wrap:wrap;gap:8px;align-items:center}
.sim{display:grid;grid-template-columns:repeat(auto-fill,minmax(230px,1fr));gap:12px}
.sim .t{display:flex;justify-content:space-between;font-size:13px}.sim .t b{font-variant-numeric:tabular-nums}
.log div{padding:4px 0;border-bottom:1px solid #1c2230;font-size:13px}.log .age{color:var(--faint);display:inline-block;width:64px}
#toast{position:fixed;bottom:16px;left:50%;transform:translateX(-50%);background:#7f1d1d;border:1px solid #b91c1c;padding:8px 14px;border-radius:10px;display:none;z-index:9}
.hide{display:none!important}
</style></head><body>
<header>
 <div class="row">
  <div class="brand"><div class="logo">CAN</div><div><h1>Universal CAN Module</h1><div class="sub">Cars &amp; CAN motorcycles &middot; MCP2515 + Nano + ESP32</div></div></div>
  <div class="chain"><span class="node" id="nEsp"><i></i>ESP32</span><span class="wire"></span><span class="node" id="nNano"><i></i>Nano</span><span class="wire"></span><span class="node" id="nBus"><i></i>Bus</span></div>
 </div>
 <div class="row" style="margin-top:10px">
  <div class="seg" id="modes">
   <button data-m="IDLE">Idle</button><button data-m="SCAN">Scan</button><button data-m="SNIFF">Sniff</button><button data-m="BRIDGE">Bridge</button><button data-m="SIM">Simulator</button><button data-m="SIMABS">ABS sim</button>
  </div>
  <select id="baud" title="Bit rate">
   <option value="AUTO">Auto bit rate</option><option>1000</option><option>500</option><option>250</option><option>200</option><option>125</option>
   <option>100</option><option>80</option><option>50</option><option>40</option><option value="33">33.3</option><option value="31">31.25</option><option>20</option><option>10</option><option>5</option>
  </select>
  <select id="addr" title="OBD addressing"><option value="AUTO">Auto 11/29-bit</option><option value="11">11-bit</option><option value="29">29-bit</option></select>
 </div>
 <nav id="tabs"><button data-v="scan">Scanner</button><button data-v="bus">Bus</button><button data-v="sim">Simulator</button><button data-v="log">Log</button></nav>
</header>
<main>
 <div class="card"><div class="strip" id="strip">Waiting for the ESP32...</div></div>

 <section id="v-scan" class="hide" style="display:grid;gap:14px">
  <div class="card">
   <div class="row"><div><div class="label">OBD-II connection</div><div id="conn" class="dim">Press Scan to connect.</div></div>
    <div class="row" style="margin-left:auto"><button class="pri" id="bRead">Read DTCs</button><button class="dng" id="bClear">Clear DTCs</button><button id="bVin">Read VIN</button></div></div>
  </div>
  <div class="tiles" id="tiles"></div>
  <div class="two">
   <div class="card"><div class="label">Trouble codes</div><div id="dtcs" class="dim">Not read yet. Press Read DTCs.</div></div>
   <div class="card"><div class="label">Vehicle</div><div id="veh" class="dim">-</div></div>
  </div>
  <div class="card"><div class="label">Live data</div><div class="scroll"><table><thead><tr><th>PID</th><th>Name</th><th>Value</th><th>Raw</th><th>ECU</th><th>Age</th></tr></thead><tbody id="live"></tbody></table></div>
   <div class="form" style="margin-top:12px"><span class="dim">Poll PIDs (hex, max 16):</span><input id="pollList" class="mono" style="flex:1;min-width:220px" value="01 0C 0D 05 0F 11 04 0B 10 0E 2F 42 46 5C 1F 33"><button id="bPoll">Apply</button><button id="bPollSup">Use supported</button></div>
   <div class="hint" id="supTxt"></div></div>
 </section>

 <section id="v-bus" class="hide" style="display:grid;gap:14px">
  <div class="card">
   <div class="form">
    <input id="fText" class="mono" placeholder="Show IDs containing..." style="width:180px">
    <button id="bPause">Pause</button><button id="bClrT">Clear table</button><button id="bRec">Record</button><button id="bCsv">Download CSV</button>
    <span class="dim" id="busInfo"></span>
   </div>
   <div class="form" style="margin-top:10px"><span class="dim">Hardware filter:</span><input id="hfId" class="mono" placeholder="ID e.g. 7E8" style="width:120px"><input id="hfMask" class="mono" placeholder="mask e.g. 7F8" style="width:120px"><button id="bHf">Apply</button><button id="bHfOff">Off</button>
    <span class="hint" style="margin:0">3 hex digits = 11-bit, 8 = 29-bit. Mask bit 1 = must match.</span></div>
  </div>
  <div class="card hide" id="bridge">
   <div class="label">Transmit (Bridge mode)</div>
   <div class="banner">Frames you send go onto the vehicle's bus and can make modules do things. On a real vehicle only send frames you understand, engine off and the vehicle parked.</div>
   <div class="form" style="margin-top:10px"><label><input type="checkbox" id="txArm"> I understand</label>
    <input id="txId" class="mono" placeholder="ID 7DF" style="width:110px"><label><input type="checkbox" id="txExt"> 29-bit</label>
    <input id="txData" class="mono" placeholder="data 02 01 0C 00 00 00 00 00" style="flex:1;min-width:220px"><button class="pri" id="bTx">Send once</button></div>
   <div class="label" style="margin-top:14px">Periodic frames</div><div id="slots"></div>
  </div>
  <div class="card"><div class="scroll"><table><thead><tr><th>ID</th><th>Len</th><th>Data</th><th>ASCII</th><th>Count</th><th>Period</th><th>Seen</th></tr></thead><tbody id="sniff"></tbody></table></div>
   <div class="hint">Yellow bytes changed in the last 1.5 s. The Nano keeps up to 32 IDs; use the hardware filter on busy buses. Count and period are approximate on very busy buses.</div></div>
 </section>

 <section id="v-sim" class="hide" style="display:grid;gap:14px">
  <div class="banner">Simulator mode makes this module answer like an engine ECU (0x7E8 / 0x18DAF110). Bench use only. Never connect it to a vehicle in this mode.</div>
  <div class="card"><div class="row"><div class="label" style="margin:0">ECU values</div><div class="row" style="margin-left:auto"><button data-p="idle">Idle</button><button data-p="city">City 50 km/h</button><button data-p="hwy">Highway 110 km/h</button><button data-p="hot">Overheat</button><button class="pri" id="bSimAll">Send all</button></div></div>
   <div class="sim" id="simGrid" style="margin-top:12px"></div></div>
  <div class="card"><div class="label">Stored DTCs</div><div class="form"><input id="simDtc" class="mono" placeholder="P0113 P0300 (empty = none)" style="flex:1;min-width:220px"><button class="pri" id="bSimDtc">Set DTCs</button></div>
   <div class="hint">The MIL turns on while codes are stored. A scan tool's Clear DTC (mode 04) clears them. VIN: UCANSIM2026NANO01.</div></div>
  <div class="card"><div class="label">ABS module simulator (mode ABS sim)</div>
   <div class="hint" style="margin-top:0">Answers the ABS CAN tester on 7B0&rarr;7B8, 18DA28F1&rarr;18DAF128, 740&rarr;760, 7D1&rarr;7D9, 760&rarr;768, 713&rarr;77D. A clear keeps codes whose status has bit 0 (failing now).</div>
   <div class="form" style="margin-top:8px"><input id="absDtc" class="mono" placeholder="C0200-31-AF C1241-16-08 (code-ftb-status, empty = none)" style="flex:1;min-width:220px"><button class="pri" id="bAbsDtc">Set ABS codes</button></div>
   <div class="row" style="margin-top:8px"><button data-a="UDS">UDS</button><button data-a="KWP">KWP2000</button><button data-a="CLROK">Clear OK</button><button data-a="CLRSESS">Clear needs session 03</button><button data-a="CLRDENY">Clear refused (NRC 22)</button></div>
   <div class="hint">Status (hex): AF = failing now + stored + lamp, 08 = stored only, 04 = pending.</div></div>
 </section>

 <section id="v-log" class="hide"><div class="card"><div class="label">Log</div><div class="log" id="log"></div></div></section>
</main>
<div id="toast"></div>
<script>
const $=id=>document.getElementById(id);
const H2=v=>(v&255).toString(16).toUpperCase().padStart(2,'0');
const DEG=String.fromCharCode(176)+'C',DEGS=String.fromCharCode(176);
// name, unit, decimals, formula of the data bytes a,b,c,d
const PIDS={
 '04':['Engine load','%',0,a=>a*100/255],'05':['Coolant temp',DEG,0,a=>a-40],
 '06':['Short fuel trim B1','%',1,a=>(a-128)*100/128],'07':['Long fuel trim B1','%',1,a=>(a-128)*100/128],
 '08':['Short fuel trim B2','%',1,a=>(a-128)*100/128],'09':['Long fuel trim B2','%',1,a=>(a-128)*100/128],
 '0A':['Fuel pressure','kPa',0,a=>3*a],'0B':['Intake MAP','kPa',0,a=>a],'0C':['Engine speed','rpm',0,(a,b)=>(256*a+b)/4],
 '0D':['Vehicle speed','km/h',0,a=>a],'0E':['Timing advance',DEGS,1,a=>a/2-64],'0F':['Intake air temp',DEG,0,a=>a-40],
 '10':['MAF air flow','g/s',2,(a,b)=>(256*a+b)/100],'11':['Throttle position','%',0,a=>a*100/255],
 '1F':['Run time','s',0,(a,b)=>256*a+b],'21':['Distance with MIL on','km',0,(a,b)=>256*a+b],
 '23':['Fuel rail pressure','kPa',0,(a,b)=>10*(256*a+b)],'2C':['Commanded EGR','%',0,a=>a*100/255],
 '2F':['Fuel level','%',0,a=>a*100/255],'30':['Warm-ups since clear','',0,a=>a],'31':['Distance since clear','km',0,(a,b)=>256*a+b],
 '33':['Barometric pressure','kPa',0,a=>a],'3C':['Catalyst temp B1S1',DEG,0,(a,b)=>(256*a+b)/10-40],
 '42':['Module voltage','V',2,(a,b)=>(256*a+b)/1000],'43':['Absolute load','%',0,(a,b)=>(256*a+b)*100/255],
 '44':['Commanded lambda','',3,(a,b)=>(256*a+b)*2/65536],'45':['Relative throttle','%',0,a=>a*100/255],
 '46':['Ambient air temp',DEG,0,a=>a-40],'47':['Throttle B','%',0,a=>a*100/255],'49':['Accelerator pedal D','%',0,a=>a*100/255],
 '4A':['Accelerator pedal E','%',0,a=>a*100/255],'4C':['Commanded throttle','%',0,a=>a*100/255],
 '4D':['Time with MIL on','min',0,(a,b)=>256*a+b],'4E':['Time since clear','min',0,(a,b)=>256*a+b],
 '51':['Fuel type','',0,a=>a],'5A':['Relative pedal','%',0,a=>a*100/255],'5C':['Engine oil temp',DEG,0,a=>a-40],
 '5E':['Fuel rate','L/h',2,(a,b)=>(256*a+b)/20],'A6':['Odometer','km',1,(a,b,c,d)=>(a*16777216+b*65536+c*256+d)/10]
};
const TILES=[['0C','RPM'],['0D','Speed'],['05','Coolant'],['11','Throttle'],['42','Battery'],['04','Load']];
const PHASE={OFF:['MCP2515 not found - check the SPI wiring and 5 V','bad'],LISTEN:['Searching the bit rate (listen-only)...','warn'],
 PROBE:['Looking for an ECU (OBD request)...','warn'],SUPPORT:['Reading supported PIDs...','warn'],RUN:['Running','ok'],
 NOBUS:['Nothing found - retrying','bad'],READY:['Idle (listen-only)','dim']};
let S=null,view='scan',paused=false,rec=false,recRows=[],prevD={},lastLog=-1,simSent=false,toastT;
function toast(t){const e=$('toast');e.textContent=t;e.style.display='block';clearTimeout(toastT);toastT=setTimeout(()=>e.style.display='none',3500)}
async function cmd(q){try{const r=await fetch('/api/cmd?q='+encodeURIComponent(q));if(!r.ok)toast('Rejected: '+q)}catch(e){toast('ESP32 not reachable')}}
function esc(s){return String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
function age(ms){return ms<1000?'now':ms<60000?Math.round(ms/1000)+' s':Math.round(ms/60000)+' min'}
function ago(ms){return ms<1000?'just now':age(ms)+' ago'}
function show(v){view=v;for(const s of ['scan','bus','sim','log'])$('v-'+s).classList.toggle('hide',s!==v);
 document.querySelectorAll('#tabs button').forEach(b=>b.classList.toggle('act',b.dataset.v===v));if(v==='bus')pollSniff()}
document.querySelectorAll('#tabs button').forEach(b=>b.onclick=()=>show(b.dataset.v));
document.querySelectorAll('#modes button').forEach(b=>b.onclick=()=>{const m=b.dataset.m;
 if(m==='BRIDGE'&&!confirm('Bridge mode acknowledges frames on the bus and can transmit. Continue?'))return;
 if((m==='SIM'||m==='SIMABS')&&!confirm('Simulator modes answer as a control module. Only on the bench, never on a vehicle. Continue?'))return;
 cmd('MODE,'+m);if(m==='SCAN')show('scan');else if(m==='SNIFF'||m==='BRIDGE')show('bus');else if(m==='SIM'){show('sim');if(!simSent)sendAllSim()}else if(m==='SIMABS')show('sim')});
$('baud').onchange=()=>cmd('BAUD,'+$('baud').value);
$('addr').onchange=()=>cmd('ADDR,'+$('addr').value);
// ---------------- Scanner
function decode(pid,h){const b=[];for(let i=0;i<h.length;i+=2)b.push(parseInt(h.substr(i,2),16));const d=PIDS[pid];
 if(!d||b.length<d[3].length)return null;return {name:d[0],unit:d[1],v:d[3](...b).toFixed(d[2])}}
function supportedList(p){const out=[];for(let base=0;base<0xE0;base+=0x20){const e=p[H2(base)];if(!e||e.h.length<8)continue;
 const m=parseInt(e.h.substr(0,8),16)>>>0;for(let i=0;i<32;i++)if(m&(2**(31-i))){const id=base+i+1;if(id%0x20)out.push(H2(id))}}return out}
$('bRead').onclick=()=>cmd('READ');
$('bClear').onclick=()=>{if(confirm('Clear all trouble codes and freeze frames? On a real vehicle this also resets the readiness monitors.'))cmd('CLEAR')};
$('bVin').onclick=()=>cmd('VIN');
$('bPoll').onclick=()=>{const l=$('pollList').value.trim().toUpperCase().split(/[\s,]+/).filter(x=>/^[0-9A-F]{1,2}$/.test(x)).slice(0,16).map(x=>x.padStart(2,'0'));
 if(!l.length){toast('Enter PIDs, e.g. 0C 0D 05');return}$('pollList').value=l.join(' ');cmd('POLL,'+l.join(','))};
$('bPollSup').onclick=()=>{if(!S)return;const s=supportedList(S.pids);if(!s.length){toast('No supported-PID list from the ECU yet');return}
 const pick=['01',...s.filter(x=>PIDS[x])].slice(0,16);$('pollList').value=pick.join(' ');$('bPoll').onclick()};
function renderScan(){const p=S.pids,scan=S.mode==='SCAN',run=scan&&S.phase==='RUN';
 ['bRead','bClear','bVin'].forEach(id=>$(id).disabled=!run);
 $('conn').innerHTML=!scan?'Not in Scan mode. Press <b>Scan</b> above.':run?'<span class="ok">Connected</span> &middot; '+S.kbps+' kbps, '+S.addr+'-bit IDs &middot; ECU'+(S.ecus.length>1?'s ':' ')+(S.ecus.join(', ')||'-'):esc(PHASE[S.phase]?PHASE[S.phase][0]:S.phase);
 $('tiles').innerHTML=TILES.map(([pid,n])=>{const e=p[pid],d=e&&decode(pid,e.h);return '<div class="tile"><div class="n">'+n+'</div><span class="v">'+(d?d.v:'-')+'</span><span class="u">'+(d?d.unit:PIDS[pid][1])+'</span></div>'}).join('');
 const rows=Object.keys(p).filter(k=>parseInt(k,16)%0x20).sort().map(k=>{const e=p[k];let name='PID '+k,val='';
  if(k==='01'){const a=parseInt(e.h.substr(0,2),16);name='Monitor status';val=(a&128?'<span class="bad">MIL ON</span>':'<span class="ok">MIL off</span>')+', '+(a&127)+' DTC'}
  else{const d=decode(k,e.h);if(d){name=d.name;val=d.v+' '+d.unit}}
  return '<tr><td class="mono">'+k+'</td><td>'+esc(name)+'</td><td>'+val+'</td><td class="mono dim">'+e.h+'</td><td class="mono">'+e.e+'</td><td class="dim">'+age(e.a)+'</td></tr>'});
 $('live').innerHTML=rows.join('')||'<tr><td colspan="6" class="dim">No data yet.</td></tr>';
 const sup=supportedList(p);$('supTxt').textContent=sup.length?'ECU supports '+sup.length+' PIDs: '+sup.join(' '):'';
 const D=S.dtc,sec=(k,cls,t)=>D[k]?'<div style="margin:6px 0"><span class="dim">'+t+':</span> '+(D[k].codes.length?'<span class="codes" style="display:inline-flex">'+D[k].codes.map(c=>'<span class="code '+cls+'">'+c+'</span>').join('')+'</span>':'<span class="ok">none</span>')+'</div>':'';
 const any=D.stored||D.pending||D.permanent;$('dtcs').innerHTML=any?sec('stored','s','Stored')+sec('pending','p','Pending')+sec('permanent','m','Permanent')+'<div class="hint">Read '+ago(Math.min(...['stored','pending','permanent'].filter(k=>D[k]).map(k=>D[k].a)))+'.</div>':'Not read yet. Press Read DTCs.';
 $('veh').innerHTML=S.vin?'<div>VIN <b class="mono">'+esc(S.vin)+'</b> <span class="dim">(ECU '+esc(S.vinEcu)+')</span></div>':'<span class="dim">VIN not read. Many motorcycles do not report it.</span>'}
// ---------------- Bus
$('bPause').onclick=()=>{paused=!paused;$('bPause').textContent=paused?'Resume':'Pause'};
$('bClrT').onclick=()=>{cmd('CLRT');fetch('/api/sniff?clear=1');prevD={}};
$('bRec').onclick=()=>{rec=!rec;if(rec){recRows=[];prevD={}}$('bRec').textContent=rec?'Stop recording':'Record';$('bRec').classList.toggle('dng',rec)};
$('bCsv').onclick=()=>{let rows=recRows;if(!rows.length&&lastFrames.length)rows=lastFrames.map(f=>[new Date().toISOString(),f.i,f.x?'29':'11',f.d.length/2,f.d.match(/../g)?.join(' ')||'',f.c,f.p]);
 if(!rows.length){toast('Nothing to save yet');return}const csv='time,id,id_bits,len,data,count,period_ms\n'+rows.map(r=>r.join(',')).join('\n');
 const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([csv],{type:'text/csv'}));a.download='can-'+Date.now()+'.csv';a.click()};
$('bHf').onclick=()=>{const id=$('hfId').value.trim().toUpperCase(),m=$('hfMask').value.trim().toUpperCase();
 if(!/^[0-9A-F]{1,8}$/.test(id)||!/^[0-9A-F]{1,8}$/.test(m)){toast('Enter the ID and mask in hex');return}
 const len=id.length>3?8:3;cmd('FILT,'+id.padStart(len,'0')+','+m.padStart(len,'0'))};
$('bHfOff').onclick=()=>cmd('FILT,OFF');
function txId(){const ext=$('txExt').checked,id=$('txId').value.trim().toUpperCase().replace(/^0X/,'');
 if(!/^[0-9A-F]{1,8}$/.test(id))return null;const v=parseInt(id,16);if(ext?v>0x1FFFFFFF:v>0x7FF)return null;return id.padStart(ext?8:3,'0')}
function hexData(s){const d=s.toUpperCase().replace(/0X/g,'').replace(/[^0-9A-F]/g,'');return d.length%2||d.length>16?null:d}
$('bTx').onclick=()=>{if(!$('txArm').checked){toast('Tick "I understand" first');return}const id=txId(),d=hexData($('txData').value);
 if(!id||d===null){toast('Check the ID and the data (up to 8 bytes hex)');return}cmd('TX,'+id+','+d)};
$('slots').innerHTML=[0,1,2,3].map(i=>'<div class="form" style="margin-top:6px"><span class="dim">Slot '+i+'</span><input id="sId'+i+'" class="mono" placeholder="ID" style="width:110px"><label><input type="checkbox" id="sExt'+i+'"> 29-bit</label><input id="sD'+i+'" class="mono" placeholder="data" style="flex:1;min-width:180px"><input id="sP'+i+'" type="number" min="10" max="60000" value="100" style="width:90px"><span class="dim">ms</span><button data-s="'+i+'">Start</button><button data-o="'+i+'">Stop</button></div>').join('');
document.querySelectorAll('#slots button[data-s]').forEach(b=>b.onclick=()=>{const i=b.dataset.s;if(!$('txArm').checked){toast('Tick "I understand" first');return}
 const ext=$('sExt'+i).checked,id=$('sId'+i).value.trim().toUpperCase(),d=hexData($('sD'+i).value),p=parseInt($('sP'+i).value);
 if(!/^[0-9A-F]{1,8}$/.test(id)||d===null||!(p>=10&&p<=60000)){toast('Check the ID, data and period (10-60000 ms)');return}
 cmd('TXP,'+i+','+id.padStart(ext?8:3,'0')+','+d+','+p)});
document.querySelectorAll('#slots button[data-o]').forEach(b=>b.onclick=()=>cmd('TXP,'+b.dataset.o+',OFF'));
let lastFrames=[];
function ascii(h){let s='';for(let i=0;i<h.length;i+=2){const c=parseInt(h.substr(i,2),16);s+=c>=32&&c<127?String.fromCharCode(c):'.'}return esc(s)}
async function pollSniff(){if(view!=='bus'||paused)return;try{const r=await fetch('/api/sniff');const j=await r.json();lastFrames=j.f;
 const now=new Date().toISOString();
 if(rec)for(const f of j.f){const k=f.i+(f.x?'x':'');if(prevD[k]!==f.d){prevD[k]=f.d;recRows.push([now,f.i,f.x?'29':'11',f.d.length/2,f.d.match(/../g)?.join(' ')||'',f.c,f.p])}}
 const q=$('fText').value.trim().toUpperCase();
 const rows=j.f.filter(f=>!q||f.i.includes(q)).sort((a,b)=>a.x-b.x||parseInt(a.i,16)-parseInt(b.i,16)).map(f=>{
  const bytes=(f.d.match(/../g)||[]).map((x,i)=>'<span class="byte'+(f.g[i]>=0&&f.g[i]<1500?' hot':'')+'">'+x+'</span>').join('');
  return '<tr'+(f.a>3000?' class="dim"':'')+'><td class="mono">'+f.i+'</td><td>'+f.d.length/2+'</td><td class="mono">'+bytes+'</td><td class="mono dim">'+ascii(f.d)+'</td><td>'+f.c+'</td><td>'+(f.p?f.p+' ms':'-')+'</td><td class="dim">'+age(f.a)+'</td></tr>'});
 $('sniff').innerHTML=rows.join('')||'<tr><td colspan="7" class="dim">No frames yet. Press Sniff (or Bridge) above.</td></tr>';
 $('busInfo').textContent=j.f.length+' IDs'+(rec?' - recording '+recRows.length+' changes':'')+(S&&S.lost?' - Nano table full ('+S.lost+' frames of other IDs not shown)':'');
}catch(e){}}
setInterval(pollSniff,500);
// ---------------- Simulator: pid, name, unit, min, max, step, default, encode
const SIM=[['0C','Engine speed','rpm',0,8000,50,850,v=>{const r=Math.round(v*4);return H2(r>>8)+H2(r)}],['0D','Vehicle speed','km/h',0,255,1,0,v=>H2(v)],
 ['05','Coolant temp',DEG,-40,150,1,90,v=>H2(v+40)],['0F','Intake air temp',DEG,-40,100,1,30,v=>H2(v+40)],
 ['11','Throttle','%',0,100,1,12,v=>H2(Math.round(v*2.55))],['04','Engine load','%',0,100,1,20,v=>H2(Math.round(v*2.55))],
 ['0B','Intake MAP','kPa',10,255,1,35,v=>H2(v)],['10','MAF air flow','g/s',0,300,0.5,3.5,v=>{const r=Math.round(v*100);return H2(r>>8)+H2(r)}],
 ['0E','Timing advance',DEGS,-20,50,0.5,10,v=>H2(Math.round((v+64)*2))],['2F','Fuel level','%',0,100,1,60,v=>H2(Math.round(v*2.55))],
 ['42','Module voltage','V',0,18,0.1,14.1,v=>{const r=Math.round(v*1000);return H2(r>>8)+H2(r)}],['46','Ambient air',DEG,-40,60,1,28,v=>H2(v+40)],
 ['5C','Engine oil temp',DEG,-40,160,1,95,v=>H2(v+40)],['33','Barometric','kPa',60,110,1,101,v=>H2(v)]];
const PRESET={idle:{'0C':850,'0D':0,'11':12,'04':20,'0B':35,'10':3.5,'05':90},city:{'0C':2200,'0D':50,'11':25,'04':40,'0B':55,'10':12,'05':92},
 hwy:{'0C':3100,'0D':110,'11':35,'04':55,'0B':70,'10':28,'05':95},hot:{'05':125,'5C':140,'0C':900,'0D':0}};
const simT={};
$('simGrid').innerHTML=SIM.map(([p,n,u,mn,mx,st,df])=>'<div><div class="t"><span>'+n+' <span class="dim mono">'+p+'</span></span><b id="sv'+p+'">'+df+' '+u+'</b></div><input type="range" id="sr'+p+'" min="'+mn+'" max="'+mx+'" step="'+st+'" value="'+df+'"></div>').join('');
function simLabel(s){$('sv'+s[0]).textContent=$('sr'+s[0]).value+' '+s[2]}
function simSend(s){cmd('SIMV,'+s[0]+','+s[7](parseFloat($('sr'+s[0]).value)))}
SIM.forEach(s=>{$('sr'+s[0]).oninput=()=>{simLabel(s);clearTimeout(simT[s[0]]);simT[s[0]]=setTimeout(()=>simSend(s),150)}});
function sendAllSim(){simSent=true;SIM.forEach(simSend)}
$('bSimAll').onclick=sendAllSim;
document.querySelectorAll('button[data-p]').forEach(b=>b.onclick=()=>{const p=PRESET[b.dataset.p];SIM.forEach(s=>{if(s[0] in p){$('sr'+s[0]).value=p[s[0]];simLabel(s);simSend(s)}})});
$('bSimDtc').onclick=()=>{const l=$('simDtc').value.trim().toUpperCase().split(/[\s,]+/).filter(x=>x);
 if(l.some(x=>!/^[PCBU][0-3][0-9A-F]{3}$/.test(x))){toast('DTCs look like P0113');return}if(l.length>6){toast('Up to 6 DTCs');return}cmd('SIMDTC'+(l.length?','+l.join(','):''))};
$('bAbsDtc').onclick=()=>{const l=$('absDtc').value.trim().toUpperCase().split(/[\s,]+/).filter(x=>x);
 if(l.some(x=>!/^[PCBU][0-3][0-9A-F]{3}(-[0-9A-F]{1,2}(-[0-9A-F]{1,2})?)?$/.test(x))){toast('ABS codes look like C0200-31-AF');return}if(l.length>6){toast('Up to 6 codes');return}cmd('SIMABS'+(l.length?','+l.join(','):''))};
document.querySelectorAll('button[data-a]').forEach(b=>b.onclick=()=>cmd('ABSOPT,'+b.dataset.a));
// ---------------- Status / log
const EF=[[0x20,'BUS-OFF'],[0x10,'TX passive'],[0x08,'RX passive'],[0x04,'TX warning'],[0x02,'RX warning'],[0x40,'RX0 overflow'],[0x80,'RX1 overflow']];
function node(id,c){$(id).className='node '+c}
function renderStatus(){const s=S,ph=PHASE[s.phase]||[s.phase,'dim'];
 document.querySelectorAll('#modes button').forEach(b=>b.classList.toggle('act',b.dataset.m===s.mode));
 node('nEsp','on');node('nNano',s.nano?'on':'off');node('nBus',!s.nano?'':s.phase==='RUN'?'on':s.phase==='OFF'||s.phase==='NOBUS'?'off':'mid');
 $('bridge').classList.toggle('hide',s.mode!=='BRIDGE');
 const ef=EF.filter(e=>s.eflg&e[0]).map(e=>e[1]).join(', ');
 const txt=s.mode==='SIM'&&s.phase==='RUN'?'Simulating ECU':s.mode==='SIMABS'&&s.phase==='RUN'?'Simulating ABS module':s.mode==='SNIFF'&&s.phase==='RUN'?'Listening (silent, no ACK)':s.mode==='BRIDGE'&&s.phase==='RUN'?'Bridge (ACKs frames, TX allowed)':ph[0];
 $('strip').innerHTML=!s.nano?'<span class="bad">No data from the Nano.</span> Check Nano D9 &rarr; divider &rarr; ESP32 GPIO16, and GND.':
  '<span>Mode <b>'+s.mode+'</b></span><span class="'+ph[1]+'">'+esc(txt)+'</span><span>Bit rate <b>'+(s.kbps?s.kbps+' kbps':'-')+'</b></span>'+(s.mode==='SCAN'&&s.addr?'<span>IDs <b>'+s.addr+'-bit</b></span>':'')+
  '<span>Frames rx <b>'+s.rx+'</b></span><span>TX ok/fail <b>'+s.txOk+'/'+s.txFail+'</b></span><span>TEC/REC <b>'+s.tec+'/'+s.rec+'</b></span>'+(ef?'<span class="bad">'+ef+'</span>':'')+
  (s.linkBad?'<span class="dim">link errors '+s.linkBad+'</span>':'')+(s.busy?'<span class="warn">sending command...</span>':'')}
function renderLog(){if(S.logSeq===lastLog)return;if(lastLog>=0&&S.log.length&&S.log[0].l===3)toast(S.log[0].m);lastLog=S.logSeq;
 $('log').innerHTML=S.log.map(e=>'<div><span class="age">'+age(e.a)+'</span><span class="'+['dim','ok','warn','bad'][e.l]+'">'+esc(e.m)+'</span></div>').join('')||'<div class="dim">Nothing yet.</div>'}
async function poll(){try{const r=await fetch('/api/state');S=await r.json();renderStatus();renderScan();renderLog()}catch(e){node('nEsp','off');node('nNano','');node('nBus','');$('strip').innerHTML='<span class="bad">ESP32 not reachable.</span> Join Wi-Fi UCAN-Module and open http://192.168.4.1/'}}
setInterval(poll,500);poll();show('scan');
</script></body></html>)HTML";
