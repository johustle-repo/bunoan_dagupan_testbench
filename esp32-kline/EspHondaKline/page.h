// Web dashboard of the Honda K-line Tester, served at http://192.168.4.1/
// Three tabs: Live (engine data), Codes (read / clear fault codes) and
// Raw (every data table in hex, changed bytes marked, scan 00-FF).
#pragma once

const char PAGE[] PROGMEM = R"PAGE(<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0f172a">
<title>Honda K-line Tester</title>
<style>
:root{--bg:#f1f5f9;--card:#fff;--ink:#0f172a;--mute:#64748b;--line:#e2e8f0;--soft:#f8fafc;--acc:#dc2626;
--ok:#16a34a;--okb:#dcfce7;--warn:#d97706;--warnb:#fef3c7;--bad:#dc2626;--badb:#fee2e2;--info:#0284c7;--infob:#e0f2fe}
@media (prefers-color-scheme:dark){:root{--bg:#0b1120;--card:#131c2e;--ink:#e2e8f0;--mute:#94a3b8;--line:#243047;--soft:#0f1729;
--okb:#052e1a;--warnb:#3a2a06;--badb:#3b0d0d;--infob:#082f49}}
*{box-sizing:border-box}html,body{margin:0}
body{font:16px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;background:var(--bg);color:var(--ink);padding-bottom:80px}
header{background:#0f172a;color:#fff;padding:12px 16px;display:flex;align-items:center;gap:10px}
h1{font-size:18px;margin:0;flex:1}
.conn{font-size:12.5px;display:flex;align-items:center;gap:6px;color:#cbd5e1}
.dot{width:9px;height:9px;border-radius:50%;background:#64748b}.dot.ok{background:#22c55e}.dot.bad{background:#ef4444}.dot.wait{background:#f59e0b}
main{max-width:620px;margin:0 auto;padding:14px}
.card{background:var(--card);border:1px solid var(--line);border-radius:16px;padding:16px;margin-bottom:14px;overflow-wrap:anywhere}
.state{display:flex;align-items:center;gap:14px}
.ico{width:52px;height:52px;border-radius:50%;display:grid;place-items:center;font-size:24px;font-weight:800;flex:none;background:var(--soft);color:var(--mute)}
.ico.ok{background:var(--okb);color:var(--ok)}.ico.warn{background:var(--warnb);color:var(--warn)}.ico.bad{background:var(--badb);color:var(--bad)}
.ico.busy::after{content:"";width:24px;height:24px;border:3px solid var(--info);border-right-color:transparent;border-radius:50%;animation:rot .8s linear infinite}
@keyframes rot{to{transform:rotate(360deg)}}
.state h2{margin:0;font-size:18px}.state p{margin:2px 0 0;color:var(--mute);font-size:14px}
.msg{display:none;margin-top:12px;padding:10px 12px;border-radius:10px;font-size:14.5px}
.msg.show{display:block}.msg.l0{background:var(--infob)}.msg.l1{background:var(--okb)}.msg.l2{background:var(--warnb)}.msg.l3{background:var(--badb)}
.bar{height:6px;background:var(--soft);border-radius:99px;margin-top:12px;overflow:hidden;display:none}.bar i{display:block;height:100%;background:var(--info);transition:width .4s}
button{font:inherit;font-weight:650;border:0;border-radius:14px;cursor:pointer;min-height:48px;padding:10px 16px}
button:disabled{opacity:.4;cursor:not-allowed}button:active:not(:disabled){transform:scale(.98)}
.big{display:grid;grid-template-columns:1fr 1fr;gap:12px;margin-bottom:14px}.big button{min-height:72px;font-size:18px}
.read{background:#2563eb;color:#fff}.clear{background:var(--card);color:var(--bad);border:2px solid var(--bad)}
.sec{background:var(--soft);color:var(--ink);border:1px solid var(--line);width:100%;margin-top:12px}
.rpm{text-align:center}.rpm .v{font:800 56px/1 ui-monospace,Consolas,monospace}.rpm .u{color:var(--mute);font-size:14px}
.rbar{height:10px;background:var(--soft);border-radius:99px;margin-top:12px;overflow:hidden}.rbar i{display:block;height:100%;background:linear-gradient(90deg,#16a34a,#f59e0b 70%,#dc2626);transition:width .3s}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(132px,1fr));gap:10px}
.t{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:11px 12px}
.t .k{font-size:12.5px;color:var(--mute)}.t .v{font:700 24px ui-monospace,Consolas,monospace;margin-top:2px}.t .v small{font:500 13px system-ui;color:var(--mute);margin-left:3px}
.t.na .v{color:var(--mute);opacity:.5}
.pills{display:flex;flex-wrap:wrap;gap:8px;margin-top:12px}
.tag{display:inline-block;font-size:12.5px;font-weight:650;padding:3px 10px;border-radius:99px;background:var(--soft);color:var(--mute);border:1px solid var(--line)}
.tag.on{background:var(--okb);color:var(--ok);border-color:transparent}.tag.bad{background:var(--badb);color:var(--bad);border-color:transparent}.tag.warn{background:var(--warnb);color:var(--warn);border-color:transparent}
.dtc{border:1px solid var(--line);border-left:5px solid var(--warn);border-radius:12px;padding:11px 12px;margin-top:10px}
.dtc.act{border-left-color:var(--bad)}
.code{font:700 20px ui-monospace,Consolas,monospace}.desc{margin:2px 0 4px;font-size:14.5px}
h3{font-size:14px;color:var(--mute);margin:16px 0 0;font-weight:650}h3:first-child{margin-top:0}
.empty{text-align:center;color:var(--mute);padding:14px 0}
.hint{font-size:13.5px;color:var(--mute);margin:10px 0 0}
.tb{border-top:1px solid var(--line);padding:10px 0}.tb:first-child{border-top:0;padding-top:0}
.tb .hd{display:flex;gap:8px;align-items:center;font-size:13px;color:var(--mute)}.tb .hd b{font:700 15px ui-monospace,Consolas,monospace;color:var(--ink)}
.hex{font:13px/1.9 ui-monospace,Consolas,monospace;display:flex;flex-wrap:wrap;gap:2px 4px;margin-top:4px}
.hex span{display:inline-flex;flex-direction:column;align-items:center;min-width:26px}
.hex span i{font-style:normal;font-size:9.5px;line-height:1.1;color:var(--mute)}
.hex span.hdr{color:var(--mute)}.hex span.ch{background:var(--warnb);color:var(--warn);border-radius:5px;font-weight:700}
.row{display:flex;gap:10px;align-items:center;justify-content:space-between}
.sw{display:flex;align-items:center;gap:8px;font-size:14px;color:var(--mute)}
nav{position:fixed;bottom:0;left:0;right:0;background:var(--card);border-top:1px solid var(--line);display:flex;padding:6px 6px calc(6px + env(safe-area-inset-bottom))}
nav button{flex:1;background:none;color:var(--mute);font-size:15px}nav button.on{color:var(--acc)}
.tab{display:none}.tab.on{display:block}
.diag{font-size:12.5px;color:var(--mute);margin-top:10px}
</style></head><body>
<header>
<svg viewBox="0 0 24 24" width="30" height="30" fill="none" stroke="#f87171" stroke-width="2" stroke-linecap="round"><circle cx="12" cy="13" r="8"/><path d="M12 13l4-4M7 13h1M16 13h1M12 8v1"/></svg>
<h1>Honda K-line Tester</h1><div class="conn"><span class="dot" id="dot"></span><span id="conn">…</span></div>
</header>
<main>
<div class="card">
 <div class="state"><div class="ico" id="ico">?</div><div><h2 id="sh">Connecting…</h2><p id="sp">Ignition ON, engine OFF or running.</p></div></div>
 <div class="bar" id="bar"><i id="bari"></i></div>
 <div class="msg" id="msg"></div>
</div>

<section class="tab on" id="tab-live">
 <div class="card rpm"><div class="v" id="rpm">----</div><div class="u">RPM</div><div class="rbar"><i id="rbar" style="width:0"></i></div></div>
 <div class="grid" id="tiles"></div>
 <div class="pills" id="pills"></div>
 <p class="hint" id="liveHint">Tiles stay grey when this ECU's tables do not carry that value.</p>
</section>

<section class="tab" id="tab-codes">
 <div class="big"><button class="read" id="bRead">Read codes</button><button class="clear" id="bClear">Clear codes</button></div>
 <div class="card" id="codes"><div class="empty">Press <b>Read codes</b> with the ignition ON and the engine OFF.</div></div>
 <p class="hint">Codes show as main-sub (e.g. 7-1 = ECT sensor voltage low). Current = fault present now; stored = fault seen before. Reading and clearing are refused while the engine runs.</p>
</section>

<section class="tab" id="tab-raw">
 <div class="card">
  <div class="row"><b>Data tables</b><label class="sw"><input type="checkbox" id="dump"> Serial dump</label></div>
  <p class="hint">Bytes that changed since the previous read are highlighted. The small number under each byte is its D-number (D9 = first data byte).</p>
  <button class="sec" id="bScan">Scan all tables 00-FF (about 40 s)</button>
  <button class="sec" id="bWake">Reconnect</button>
  <div class="diag" id="diag"></div>
 </div>
 <div class="card" id="raw"><div class="empty">No tables yet.</div></div>
</section>
</main>
<nav><button class="on" data-t="live">Live</button><button data-t="codes">Codes</button><button data-t="raw">Raw</button></nav>

<script>
const $=id=>document.getElementById(id);
let S={},tab='live',lastMsg=0,lastDtc=-1;
const TILES=[["speed","Speed","km/h",0],["ect","Coolant","°C",0],["eot","Oil temp","°C",0],["iat","Intake air","°C",0],
["tps","Throttle","%",1],["tpsV","TPS voltage","V",2],["map","MAP","kPa",0],["batt","Battery","V",1],["inj","Injector","ms",2],
["ign","Ignition","°",1],["o2","O2 sensor","V",2],["stft","Fuel trim","%",1],["o2b","O2 bank 2","V",2]];
$('tiles').innerHTML=TILES.map(t=>`<div class="t na" id="t_${t[0]}"><div class="k">${t[1]}</div><div class="v"><span>--</span><small>${t[2]}</small></div></div>`).join('');

document.querySelectorAll('nav button').forEach(b=>b.onclick=()=>{
 tab=b.dataset.t;document.querySelectorAll('nav button').forEach(x=>x.classList.toggle('on',x==b));
 document.querySelectorAll('.tab').forEach(x=>x.classList.toggle('on',x.id=='tab-'+tab));if(tab=='raw')raw();});
const cmd=q=>fetch('/api/cmd?q='+encodeURIComponent(q)).then(poll);
$('bRead').onclick=()=>cmd('READ');
$('bClear').onclick=()=>{if(confirm('Clear all fault codes in the ECU?\nIgnition ON, engine OFF.'))cmd('CLEAR')};
$('bScan').onclick=()=>cmd('SCAN');$('bWake').onclick=()=>cmd('RECONNECT');
$('dump').onchange=e=>cmd('DUMP,'+(e.target.checked?1:0));
const esc=s=>String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));

function render(){
 const up=S.link=='up',busy=!!S.busy,fresh=!!S.fresh;
 $('dot').className='dot '+(up?'ok':S.link=='waking'?'wait':'bad');
 $('conn').textContent=up?'ECU connected':S.link=='waking'?'Waking ECU…':'No ECU';
 let ic='',h,p;
 if(busy){ic='busy';h=S.busy+'…';p='Keep the ignition ON.'}
 else if(up){ic='ok';h='ECU connected';p='Table '+(S.main||'-')+(S.ecuId?' · ECU ID '+S.ecuId:'')+(fresh&&S.rpm>0?' · engine running':'')}
 else{ic='bad';h='No answer from the ECU';p='Ignition ON? K-line on pin 2, 12 V on pin 4, GND on pin 1. Retrying every 2.5 s.'}
 const ico=$('ico');ico.className='ico '+ic;ico.textContent=busy?'':up?'✓':'!';
 $('sh').textContent=h;$('sp').textContent=p;
 $('bar').style.display=busy&&S.progress>=0?'block':'none';$('bari').style.width=Math.max(0,S.progress)+'%';
 if(S.msgSeq!=lastMsg&&S.msg){lastMsg=S.msgSeq;const m=$('msg');m.className='msg show l'+S.msgLevel;m.textContent=S.msg;}
 $('bRead').disabled=$('bClear').disabled=$('bScan').disabled=busy;
 // Live
 const rpm=S.rpm;$('rpm').textContent=rpm==null?'----':rpm;$('rbar').style.width=Math.min(100,(rpm||0)/100)+'%';
 for(const t of TILES){const v=S[t[0]],el=$('t_'+t[0]);el.classList.toggle('na',v==null||!fresh);el.querySelector('span').textContent=v==null?'--':(+v).toFixed(t[3]);}
 const pill=(on,label,cls)=>on<0?'':`<span class="tag ${on?cls||'on':''}">${label}${on?' ON':' OFF'}</span>`;
 $('pills').innerHTML=pill(S.pump,'Fuel pump')+pill(S.fan,'Fan')+pill(S.fastIdle,'Fast idle','warn')+
  (S.mode>=0?`<span class="tag">ECU mode ${S.mode}</span>`:'')+(S.gearRaw>=0?`<span class="tag">Gear/stand byte 0x${S.gearRaw.toString(16).toUpperCase().padStart(2,'0')}</span>`:'');
 $('liveHint').textContent=up&&!fresh?'Waiting for live data from the main table…':'Tiles stay grey when this ECU\'s tables do not carry that value.';
 // Codes
 if(S.dtcValid&&S.dtcSeq!=lastDtc){lastDtc=S.dtcSeq;
  const list=(a,act)=>a.map(c=>`<div class="dtc${act?' act':''}"><div class="code">${esc(c.code)}</div><div class="desc">${esc(c.name)}</div><span class="tag ${act?'bad':'warn'}">${act?'Current':'Stored'}</span></div>`).join('');
  $('codes').innerHTML=(S.cur.length+S.sto.length==0)?'<div class="empty" style="color:var(--ok);font-weight:650">✓ No fault codes</div>':
   `<h3>Current (${S.cur.length})</h3>${list(S.cur,1)||'<div class="empty">None</div>'}<h3>Stored (${S.sto.length})</h3>${list(S.sto,0)||'<div class="empty">None</div>'}`;}
 $('dump').checked=!!S.dump;
 $('diag').textContent=`Wake-ups ${S.wakes} · init answer ${S.init?'yes':'no'} · polls ${S.polls} (failed ${S.pollFails}) · echo ${S.echo}/${S.echo+S.noEcho}`;
}
function raw(){fetch('/api/raw').then(r=>r.json()).then(R=>{
 if(!R.tables.length){$('raw').innerHTML='<div class="empty">No tables yet.</div>';return}
 R.tables.sort((a,b)=>parseInt(a.id,16)-parseInt(b.id,16));
 $('raw').innerHTML=R.tables.map(t=>{let h='';const n=t.b.length/2;
  for(let i=0;i<n;i++){const b=t.b.substr(i*2,2),p=t.p.substr(i*2,2),hdr=i<4||i==n-1,ch=!hdr&&p&&p!=b;
   h+=`<span class="${hdr?'hdr':ch?'ch':''}">${b}<i>${hdr?(i==n-1?'cs':''):'D'+(i+5)}</i></span>`}
  return `<div class="tb"><div class="hd"><b>T${t.id}</b>${t.polled?'<span class="tag on">polled</span>':'<span class="tag">scan</span>'}<span>${n} bytes · read ${t.count}× · ${t.age}s ago</span></div><div class="hex">${h}</div></div>`}).join('');
}).catch(()=>{})}
function poll(){return fetch('/api/state').then(r=>r.json()).then(j=>{S=j;render()}).catch(()=>{$('dot').className='dot bad';$('conn').textContent='Wi-Fi lost'})}
poll();setInterval(poll,500);setInterval(()=>{if(tab=='raw')raw()},1000);
</script></body></html>)PAGE";
