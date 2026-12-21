// CAN tools page at http://192.168.4.1/can (CanTools.h): the Universal CAN
// module's Scan / Sniff / Bridge / Simulator pages plus the read history, on
// the ABS tester's own CAN controller. Kept in a .h file so the Arduino
// prototype generator does not read its JavaScript as C++.
// Plain ASCII only (HTML entities / \u escapes). Polls /api/canstate twice a
// second and /api/sniff on the Bus tab; commands go to /api/can?q=...
#pragma once
#include <pgmspace.h>

const char CAN_TOOLS_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#05080d">
<title>ABS Tester - CAN tools</title>
<style>
:root{--bg:#05080d;--card:#0b131d;--card2:#0e1824;--line:#1d2a3a;--text:#eef4fa;--dim:#8b9bb0;--faint:#435167;
--ok:#3ddc84;--warn:#ffb547;--bad:#ff4b4b;--accent:#4fd2f5;--r:14px}
*{box-sizing:border-box}html,body{margin:0}
body{background:radial-gradient(1200px 600px at 30% -10%,#0d1826 0,var(--bg) 60%) fixed,var(--bg);color:var(--text);
font:15px/1.45 "Barlow Semi Condensed","Roboto Condensed","Arial Narrow",system-ui,sans-serif;min-height:100vh}
header{padding:12px 18px;border-bottom:1px solid var(--line);background:rgba(5,8,13,.88);backdrop-filter:blur(8px);position:sticky;top:0;z-index:5}
.row{display:flex;align-items:center;gap:10px;flex-wrap:wrap}
.brand{display:flex;align-items:center;gap:10px;margin-right:auto}
.logo{width:36px;height:36px;border-radius:10px;border:2px solid var(--accent);color:var(--accent);display:grid;place-items:center;font-weight:800;font-size:12px;letter-spacing:.5px}
h1{font-size:17px;margin:0;letter-spacing:.5px}.sub{color:var(--dim);font-size:12px}
a.back{color:var(--accent);text-decoration:none;font-weight:700;border:1px solid var(--line);border-radius:9px;padding:6px 11px}
.chain{display:flex;align-items:center;gap:5px;font-size:12px;color:var(--dim)}
.node{display:flex;align-items:center;gap:6px;padding:3px 9px;border:1px solid var(--line);border-radius:999px;background:var(--card)}
.node i{width:8px;height:8px;border-radius:50%;background:var(--faint)}
.node.on i{background:var(--ok);box-shadow:0 0 8px var(--ok)}.node.off i{background:var(--bad)}.node.mid i{background:var(--warn)}
.wire{width:12px;height:2px;background:var(--line)}
.seg{display:flex;border:1px solid var(--line);border-radius:10px;overflow:hidden;flex-wrap:wrap}
.seg button{border:0;border-right:1px solid var(--line);border-radius:0;background:var(--card);padding:7px 12px}
.seg button:last-child{border-right:0}.seg button.act{background:#0f4c5c;color:#fff}
button,select,input{font:inherit;color:var(--text);background:var(--card2);border:1px solid var(--line);border-radius:9px;padding:7px 11px}
button{cursor:pointer;font-weight:700;letter-spacing:.3px}button:hover{border-color:var(--accent)}button:disabled{opacity:.4;cursor:default}
button.pri{border-color:var(--accent);color:var(--accent)}button.dng{border-color:var(--bad);color:var(--bad)}
input{min-width:0}input[type=range]{padding:0;width:100%}input[type=checkbox]{width:auto}
nav{display:flex;gap:4px;margin-top:10px;flex-wrap:wrap}
nav button{background:transparent;border:0;border-bottom:2px solid transparent;border-radius:0;padding:6px 10px;color:var(--dim)}
nav button.act{color:var(--text);border-bottom-color:var(--accent)}
main{padding:16px 18px;max-width:1200px;margin:auto;display:grid;gap:14px}
.card{background:linear-gradient(180deg,var(--card2),var(--card));border:1px solid var(--line);border-radius:var(--r);padding:14px 16px}
.label{color:var(--accent);font-size:12px;font-weight:700;letter-spacing:.08em;text-transform:uppercase;margin-bottom:8px}
.strip{display:flex;flex-wrap:wrap;gap:8px 18px;font-size:14px;color:var(--dim)}.strip b{color:var(--text);font-weight:700}
.tiles{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:10px}
.tile{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:10px 12px}
.tile .v{font-size:28px;font-weight:800;font-variant-numeric:tabular-nums}.tile .u{color:var(--dim);font-size:13px;margin-left:4px}
.tile .n{color:var(--dim);font-size:12px;letter-spacing:.5px}
.two{display:grid;grid-template-columns:1fr 1fr;gap:14px}@media(max-width:820px){.two{grid-template-columns:minmax(0,1fr)}}
table{width:100%;border-collapse:collapse;font-size:13.5px}
th{text-align:left;color:var(--dim);font-weight:700;font-size:11.5px;text-transform:uppercase;letter-spacing:.05em;padding:6px 8px;border-bottom:1px solid var(--line)}
td{padding:5px 8px;border-bottom:1px solid #121d2a;font-variant-numeric:tabular-nums}
.mono{font-family:ui-monospace,Consolas,monospace}
.scroll{overflow-x:auto}
.byte{display:inline-block;width:2.2em;text-align:center;border-radius:4px}
.byte.hot{background:rgba(255,181,71,.35);color:#fff}
.codes{display:flex;flex-wrap:wrap;gap:6px}.code{font-family:ui-monospace,Consolas,monospace;padding:3px 8px;border-radius:7px;border:1px solid var(--line);background:var(--card)}
.code.s{border-color:var(--bad);color:#ffc9c9}.code.p{border-color:var(--warn);color:#ffe3b3}.code.m{border-color:#a78bfa;color:#ddd6fe}
.ok{color:var(--ok)}.warn{color:var(--warn)}.bad{color:var(--bad)}.dim{color:var(--dim)}
.hint{color:var(--dim);font-size:12.5px;margin-top:8px}
.banner{border:1px solid rgba(255,181,71,.5);background:rgba(255,181,71,.08);color:#ffe3b3;border-radius:10px;padding:9px 12px;font-size:13.5px}
.form{display:flex;flex-wrap:wrap;gap:8px;align-items:center}
.sim{display:grid;grid-template-columns:repeat(auto-fill,minmax(230px,1fr));gap:12px}
.sim .t{display:flex;justify-content:space-between;font-size:13.5px}.sim .t b{font-variant-numeric:tabular-nums}
.log div{padding:4px 0;border-bottom:1px solid #121d2a;font-size:13.5px}.log .age{color:var(--faint);display:inline-block;width:64px}
.hist{display:grid;gap:8px}
.he{display:grid;grid-template-columns:auto 1fr auto;gap:2px 12px;padding:8px 10px;border-radius:10px;border:1px solid var(--line);background:rgba(0,0,0,.18)}
.he .k{grid-row:span 2;align-self:center;font-weight:800;letter-spacing:1px;padding:2px 8px;border-radius:999px;border:1px solid currentColor;font-size:12px}
.he .w{font-weight:700}.he .t{grid-column:2/4;font-size:13.5px;color:var(--dim)}.he .when{color:var(--faint);font-size:12.5px;text-align:right}
#toast{position:fixed;bottom:16px;left:50%;transform:translateX(-50%);background:#3a0d0d;border:1px solid var(--bad);padding:8px 14px;border-radius:10px;display:none;z-index:9}
.hide{display:none!important}
</style></head><body>
<header>
 <div class="row">
  <div class="brand"><div class="logo">CAN</div><div><h1>ABS Tester &middot; CAN tools</h1><div class="sub">Cars &amp; CAN motorcycles &middot; ESP32 TWAI + SN65HVD230 (GPIO21 / GPIO22)</div></div></div>
  <div class="chain"><span class="node" id="nEsp"><i></i>ESP32</span><span class="wire"></span><span class="node" id="nBus"><i></i>Bus</span></div>
  <a class="back" href="/">&larr; Dashboard</a>
 </div>
 <div class="row" style="margin-top:10px">
  <div class="seg" id="modes">
   <button data-m="ABS">ABS codes</button><button data-m="SCAN">Scan</button><button data-m="SNIFF">Sniff</button><button data-m="BRIDGE">Bridge</button><button data-m="SIM">Simulator</button>
  </div>
  <select id="baud" title="Bit rate">
   <option value="AUTO">Auto bit rate</option><option>1000</option><option>800</option><option>500</option><option>250</option><option>200</option><option>125</option>
   <option>100</option><option value="95">95.2</option><option value="83">83.3</option><option>80</option><option>50</option><option>40</option><option value="33">33.3</option><option>25</option>
  </select>
  <select id="addr" title="OBD addressing"><option value="AUTO">Auto 11/29-bit</option><option value="11">11-bit</option><option value="29">29-bit</option></select>
 </div>
 <nav id="tabs"><button data-v="scan">Scanner</button><button data-v="bus">Bus</button><button data-v="sim">Simulator</button><button data-v="hist">History</button><button data-v="log">Log</button></nav>
</header>
<main>
 <div class="card"><div class="strip" id="strip">Waiting for the ESP32...</div></div>

 <section id="v-scan" class="hide" style="display:grid;gap:14px">
  <div class="card">
   <div class="row"><div><div class="label">OBD-II connection (engine ECU)</div><div id="conn" class="dim">Press Scan to connect.</div></div>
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
    <span class="hint" style="margin:0" id="hfNow">3 hex digits = 11-bit, 8 = 29-bit. Mask bit 1 = must match.</span></div>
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
   <div class="hint">Yellow bytes changed in the last 1.5 s. Up to 128 IDs; use the hardware filter on busy buses.</div></div>
 </section>

 <section id="v-sim" class="hide" style="display:grid;gap:14px">
  <div class="banner">Simulator mode makes the tester answer like an engine ECU (0x7E8 / 0x18DAF110). Bench use only. Never connect it to a vehicle in this mode.</div>
  <div class="card"><div class="row"><div class="label" style="margin:0">ECU values</div><div class="row" style="margin-left:auto"><button data-p="idle">Idle</button><button data-p="city">City 50 km/h</button><button data-p="hwy">Highway 110 km/h</button><button data-p="hot">Overheat</button><button class="pri" id="bSimAll">Send all</button></div></div>
   <div class="sim" id="simGrid" style="margin-top:12px"></div></div>
  <div class="card"><div class="label">Stored DTCs</div><div class="form"><input id="simDtc" class="mono" placeholder="P0113 P0300 (empty = none)" style="flex:1;min-width:220px"><button class="pri" id="bSimDtc">Set DTCs</button></div>
   <div class="hint" id="simNow">The MIL turns on while codes are stored. A scan tool's Clear DTC (mode 04) clears them. VIN: ABSTESTER28SIM001.</div></div>
 </section>

 <section id="v-hist" class="hide"><div class="card"><div class="row"><div class="label" style="margin:0">Read history (ABS and OBD)</div><button class="dng" id="bHistClr" style="margin-left:auto">Clear history</button></div>
  <div class="hist" id="hist" style="margin-top:10px"></div><div class="hint">The last 10 reads and clears, newest first. Kept after power-off. No clock on the tester: older power-ups show the boot number.</div></div></section>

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
const PHASE={OFF:['CAN controller not running - check the SN65HVD230 (GPIO21 / GPIO22, 3V3)','bad'],LISTEN:['Searching the bit rate (listen-only)...','warn'],
 PROBE:['Looking for an ECU (OBD request)...','warn'],SUPPORT:['Reading supported PIDs...','warn'],RUN:['Running','ok'],
 NOBUS:['Nothing found - retrying','bad'],READY:['ABS mode: listen-only until FIND on the dashboard','dim']};
let S=null,view='scan',paused=false,rec=false,recRows=[],prevD={},lastLog=-1,simSent=false,toastT,lastFrames=[];
function toast(t){const e=$('toast');e.textContent=t;e.style.display='block';clearTimeout(toastT);toastT=setTimeout(()=>e.style.display='none',3500)}
async function cmd(q){try{const r=await(await fetch('/api/can?q='+encodeURIComponent(q),{cache:'no-store'})).json();if(!r.ok)toast(q.split(',')[0]+': '+r.err)}catch(e){toast('ESP32 not reachable')}}
function esc(s){return String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]))}
function age(ms){return ms<1000?'now':ms<60000?Math.round(ms/1000)+' s':ms<3600000?Math.round(ms/60000)+' min':Math.round(ms/3600000)+' h'}
function ago(ms){return ms<1000?'just now':age(ms)+' ago'}
function show(v){view=v;for(const s of ['scan','bus','sim','hist','log'])$('v-'+s).classList.toggle('hide',s!==v);
 document.querySelectorAll('#tabs button').forEach(b=>b.classList.toggle('act',b.dataset.v===v));if(v==='bus')pollSniff()}
document.querySelectorAll('#tabs button').forEach(b=>b.onclick=()=>show(b.dataset.v));
document.querySelectorAll('#modes button').forEach(b=>b.onclick=()=>{const m=b.dataset.m;
 if(m==='BRIDGE'&&!confirm('Bridge mode acknowledges frames on the bus and can transmit. Continue?'))return;
 if(m==='SIM'&&!confirm('Simulator mode answers as an ECU. Only on the bench, never on a vehicle. Continue?'))return;
 cmd('MODE,'+m);if(m==='SCAN')show('scan');else if(m==='SNIFF'||m==='BRIDGE')show('bus');else if(m==='SIM'){show('sim');if(!simSent)sendAllSim()}});
$('baud').onchange=()=>cmd('BAUD,'+$('baud').value);
$('addr').onchange=()=>cmd('ADDR,'+$('addr').value);
// ---------------- Scanner
function decode(pid,h){const b=[];for(let i=0;i<h.length;i+=2)b.push(parseInt(h.substr(i,2),16));const d=PIDS[pid];
 if(!d||b.length<d[3].length)return null;return {name:d[0],unit:d[1],v:d[3](...b).toFixed(d[2])}}
function supportedList(p){const out=[];for(let base=0;base<0xE0;base+=0x20){const e=p[H2(base)];if(!e||e.h.length<8)continue;
 const m=parseInt(e.h.substr(0,8),16)>>>0;for(let i=0;i<32;i++)if(m&(2**(31-i))){const id=base+i+1;if(id%0x20)out.push(H2(id))}}return out}
$('bRead').onclick=()=>cmd('OBDREAD');
$('bClear').onclick=()=>{if(confirm('Clear all engine trouble codes and freeze frames? On a real vehicle this also resets the readiness monitors.'))cmd('OBDCLEAR')};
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
 $('veh').innerHTML=S.vin?'<div>VIN <b class="mono">'+esc(S.vin)+'</b> <span class="dim">(ECU '+esc(S.vin_ecu)+')</span></div>':'<span class="dim">VIN not read. Many motorcycles do not report it.</span>'}
// ---------------- Bus
$('bPause').onclick=()=>{paused=!paused;$('bPause').textContent=paused?'Resume':'Pause'};
$('bClrT').onclick=()=>{cmd('CLRT');prevD={}};
$('bRec').onclick=()=>{rec=!rec;if(rec){recRows=[];prevD={}}$('bRec').textContent=rec?'Stop recording':'Record';$('bRec').classList.toggle('dng',rec)};
$('bCsv').onclick=()=>{let rows=recRows;if(!rows.length&&lastFrames.length)rows=lastFrames.map(f=>[new Date().toISOString(),f.i,f.x?'29':'11',f.d.length/2,(f.d.match(/../g)||[]).join(' '),f.c,f.p]);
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
$('slots').innerHTML=[0,1,2,3].map(i=>'<div class="form" style="margin-top:6px"><span class="dim">Slot '+i+'</span><input id="sId'+i+'" class="mono" placeholder="ID" style="width:110px"><label><input type="checkbox" id="sExt'+i+'"> 29-bit</label><input id="sD'+i+'" class="mono" placeholder="data" style="flex:1;min-width:180px"><input id="sP'+i+'" type="number" min="10" max="60000" value="100" style="width:90px"><span class="dim">ms</span><button data-s="'+i+'">Start</button><button data-o="'+i+'">Stop</button><span class="dim" id="sOn'+i+'"></span></div>').join('');
document.querySelectorAll('#slots button[data-s]').forEach(b=>b.onclick=()=>{const i=b.dataset.s;if(!$('txArm').checked){toast('Tick "I understand" first');return}
 const ext=$('sExt'+i).checked,id=$('sId'+i).value.trim().toUpperCase(),d=hexData($('sD'+i).value),p=parseInt($('sP'+i).value);
 if(!/^[0-9A-F]{1,8}$/.test(id)||d===null||!(p>=10&&p<=60000)){toast('Check the ID, data and period (10-60000 ms)');return}
 cmd('TXP,'+i+','+id.padStart(ext?8:3,'0')+','+d+','+p)});
document.querySelectorAll('#slots button[data-o]').forEach(b=>b.onclick=()=>cmd('TXP,'+b.dataset.o+',OFF'));
function ascii(h){let s='';for(let i=0;i<h.length;i+=2){const c=parseInt(h.substr(i,2),16);s+=c>=32&&c<127?String.fromCharCode(c):'.'}return esc(s)}
async function pollSniff(){if(view!=='bus'||paused)return;try{const r=await fetch('/api/sniff',{cache:'no-store'});const j=await r.json();lastFrames=j.f;
 const now=new Date().toISOString();
 if(rec)for(const f of j.f){const k=f.i+(f.x?'x':'');if(prevD[k]!==f.d){prevD[k]=f.d;recRows.push([now,f.i,f.x?'29':'11',f.d.length/2,(f.d.match(/../g)||[]).join(' '),f.c,f.p])}}
 const q=$('fText').value.trim().toUpperCase();
 const rows=j.f.filter(f=>!q||f.i.includes(q)).sort((a,b)=>a.x-b.x||parseInt(a.i,16)-parseInt(b.i,16)).map(f=>{
  const bytes=(f.d.match(/../g)||[]).map((x,i)=>'<span class="byte'+(f.g[i]>=0&&f.g[i]<1500?' hot':'')+'">'+x+'</span>').join('');
  return '<tr'+(f.a>3000?' class="dim"':'')+'><td class="mono">'+f.i+'</td><td>'+f.d.length/2+'</td><td class="mono">'+bytes+'</td><td class="mono dim">'+ascii(f.d)+'</td><td>'+f.c+'</td><td>'+(f.p?f.p+' ms':'-')+'</td><td class="dim">'+age(f.a)+'</td></tr>'});
 $('sniff').innerHTML=rows.join('')||'<tr><td colspan="7" class="dim">No frames yet. Press Sniff (or Bridge) above.</td></tr>';
 $('busInfo').textContent=j.f.length+' IDs'+(rec?' - recording '+recRows.length+' changes':'')+(j.lost?' - table full ('+j.lost+' frames of other IDs not shown)':'');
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
// ---------------- History
$('bHistClr').onclick=()=>{if(confirm('Delete the whole read history?'))cmd('HISTCLR')};
let histKey='';
function renderHist(){const key=JSON.stringify(S.hist)+S.boot+Math.floor(S.up_s/30);if(key===histKey)return;histKey=key;
 $('hist').innerHTML=S.hist.map(e=>{const clr=e.k==='C',abs=e.s==='A';
  const when=e.boot===S.boot?ago((S.up_s-e.sec)*1000):'boot '+e.boot+' +'+Math.floor(e.sec/60)+':'+String(e.sec%60).padStart(2,'0');
  return '<div class="he"><span class="k '+(clr?'warn':abs?'ok':'')+'" style="'+(abs||clr?'':'color:var(--accent)')+'">'+(abs?'ABS':'OBD')+' '+(clr?'CLEAR':'READ')+'</span><span class="w">'+esc(e.who)+'</span><span class="when">'+when+'</span>'
   +'<span class="t">'+(clr?'Codes cleared':esc(e.t))+'</span></div>'}).join('')||'<div class="dim">Nothing yet. ABS reads (dashboard) and OBD reads (Scanner) are kept here.</div>'}
// ---------------- Status / log
function node(id,c){$(id).className='node '+c}
function renderStatus(){const s=S,ph=PHASE[s.phase]||[s.phase,'dim'];
 document.querySelectorAll('#modes button').forEach(b=>b.classList.toggle('act',b.dataset.m===s.mode));
 if(document.activeElement!==$('baud'))$('baud').value=s.cfg_kbps?String(s.cfg_kbps):'AUTO';
 if(document.activeElement!==$('addr'))$('addr').value=s.cfg_addr?String(s.cfg_addr):'AUTO';
 node('nEsp','on');node('nBus',s.bus==='bus_off'||s.phase==='OFF'||s.phase==='NOBUS'?'off':s.phase==='RUN'?'on':'mid');
 $('bridge').classList.toggle('hide',s.mode!=='BRIDGE');
 $('hfNow').textContent=s.filt?'Filter on: '+s.filt+' (ID / mask)':'3 hex digits = 11-bit, 8 = 29-bit. Mask bit 1 = must match.';
 s.slots.forEach((x,i)=>$('sOn'+i).textContent=x?'sending '+x.id+' every '+x.p+' ms':'');
 $('simNow').textContent='Stored now: '+(s.sim_dtcs.length?s.sim_dtcs.join(' '):'none')+'. The MIL turns on while codes are stored; a scan tool\'s Clear DTC (mode 04) clears them. VIN: ABSTESTER28SIM001.';
 const txt=s.mode==='SIM'&&s.phase==='RUN'?'Simulating ECU':s.mode==='SNIFF'&&s.phase==='RUN'?'Listening (silent, no ACK)':s.mode==='BRIDGE'&&s.phase==='RUN'?'Bridge (ACKs frames, TX allowed)':ph[0];
 $('strip').innerHTML='<span>Mode <b>'+s.mode+'</b></span><span class="'+ph[1]+'">'+esc(txt)+'</span><span>Bit rate <b>'+(s.kbps?s.kbps+' kbps':'-')+'</b>'+(s.cfg_kbps?'':' (auto)')+'</span>'+(s.mode==='SCAN'&&s.addr?'<span>IDs <b>'+s.addr+'-bit</b></span>':'')+
  '<span>Frames rx <b>'+s.rx+'</b></span><span>TX ok/fail <b>'+s.tx_ok+'/'+s.tx_fail+'</b></span><span>TEC/REC <b>'+s.tec+'/'+s.rec+'</b></span>'+
  (s.bus==='bus_off'?'<span class="bad">BUS-OFF</span>':'')+(s.missed?'<span class="warn">'+s.missed+' frames missed</span>':'')}
function renderLog(){if(S.log_seq===lastLog)return;if(lastLog>=0&&S.log.length&&S.log[0].l===3)toast(S.log[0].m);lastLog=S.log_seq;
 $('log').innerHTML=S.log.map(e=>'<div><span class="age">'+age(e.a)+'</span><span class="'+['dim','ok','warn','bad'][e.l]+'">'+esc(e.m)+'</span></div>').join('')||'<div class="dim">Nothing yet.</div>'}
async function poll(){try{const r=await fetch('/api/canstate',{cache:'no-store'});S=await r.json();renderStatus();renderScan();renderHist();renderLog()}
 catch(e){node('nEsp','off');node('nBus','');$('strip').innerHTML='<span class="bad">ESP32 not reachable.</span> Join the ABS tester Wi-Fi and open http://192.168.4.1/can'}}
setInterval(poll,500);poll();
show(location.hash==='#hist'?'hist':location.hash==='#bus'?'bus':location.hash==='#sim'?'sim':'scan');
</script></body></html>)HTML";
