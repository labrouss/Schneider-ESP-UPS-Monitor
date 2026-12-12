// web_pages.h — dashboard + config pages, served from flash. No external assets.
#pragma once
#include <Arduino.h>

static const char PAGE_DASHBOARD[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>UPS Monitor</title>
<style>
:root{--bg:#0f1216;--card:#171b21;--line:#262c35;--fg:#e6e9ee;--mut:#8a94a3;--ok:#2fb67c;--warn:#e0a526;--crit:#e5484d;--acc:#4c8dff}
@media (prefers-color-scheme:light){:root{--bg:#f4f6f8;--card:#fff;--line:#e2e6ea;--fg:#16191d;--mut:#66707d}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:14px/1.4 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
header{display:flex;align-items:center;gap:12px;padding:14px 20px;border-bottom:1px solid var(--line);flex-wrap:wrap}
h1{font-size:17px;margin:0;font-weight:600}.mut{color:var(--mut)}.sp{flex:1}
.badge{padding:3px 10px;border-radius:99px;font-weight:600;font-size:12px;text-transform:uppercase;letter-spacing:.04em;background:var(--line)}
.b-ok{background:var(--ok);color:#fff}.b-warning{background:var(--warn);color:#111}.b-critical{background:var(--crit);color:#fff}.b-unknown{background:var(--mut);color:#fff}
.tok{font-family:ui-monospace,Consolas,monospace;font-size:13px}
main{display:grid;gap:14px;padding:16px 20px;grid-template-columns:repeat(auto-fit,minmax(300px,1fr))}
.card{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:14px 16px}
.card h2{margin:0 0 10px;font-size:12px;font-weight:600;text-transform:uppercase;letter-spacing:.06em;color:var(--mut)}
.big{font-size:32px;font-weight:650;line-height:1.1}.big small{font-size:14px;color:var(--mut);font-weight:500;margin-left:4px}
.row{display:flex;gap:18px;flex-wrap:wrap}.kv{display:grid;grid-template-columns:auto 1fr;gap:3px 14px;margin-top:10px}
.kv span:nth-child(odd){color:var(--mut)}
table{width:100%;border-collapse:collapse;font-variant-numeric:tabular-nums}th,td{text-align:right;padding:4px 6px}
th:first-child,td:first-child{text-align:left}th{color:var(--mut);font-weight:500;border-bottom:1px solid var(--line)}
.bar{height:8px;background:var(--line);border-radius:4px;overflow:hidden;margin-top:4px}.bar>i{display:block;height:100%;background:var(--acc);transition:width .4s}
.ph{margin-bottom:8px}.ph b{display:inline-block;width:26px}
.al{padding:6px 8px;border-radius:6px;margin-bottom:6px;border-left:4px solid}.al.critical{border-color:var(--crit);background:rgba(229,72,77,.12)}
.al.warning{border-color:var(--warn);background:rgba(224,165,38,.12)}
svg.spark{width:100%;height:46px;display:block;margin-top:8px}svg.spark path{fill:none;stroke:var(--acc);stroke-width:1.6}
.stale main{opacity:.55}#banner{display:none;padding:8px 20px;background:var(--warn);color:#111;font-weight:600}
.stale #banner{display:block}a{color:var(--acc)}footer{padding:8px 20px 20px;color:var(--mut);font-size:12px}
</style></head><body>
<header><h1 id="host">UPS Monitor</h1><span id="health" class="badge b-unknown">…</span><span id="tokens" class="tok mut"></span>
<span class="sp"></span><span class="mut" id="ident"></span><a href="/config">Settings</a></header>
<div id="banner">⚠ No fresh data from the UPS — showing last known values</div>
<div id="defpw" style="display:none;padding:8px 20px;background:var(--crit);color:#fff">Default admin password in use — change it in Settings.</div>
<main>
<section class="card"><h2>Battery</h2><div class="row"><div><div class="big" id="bcap">–<small>%</small></div><div class="mut">charge</div></div>
<div><div class="big" id="brun">–<small>min</small></div><div class="mut">runtime</div></div></div>
<div class="kv"><span>State</span><span id="bstate">–</span><span>Voltage +/−</span><span id="bvolt">–</span>
<span>Current +/−</span><span id="bcur">–</span><span>Temperature</span><span id="btemp">–</span><span>Ambient</span><span id="atemp">–</span></div>
<svg class="spark" id="sp_bat" viewBox="0 0 300 46" preserveAspectRatio="none"><path/></svg></section>

<section class="card"><h2>Output load</h2><div class="row"><div><div class="big" id="lmax">–<small>%</small></div><div class="mut">max phase</div></div>
<div><div class="big" id="kw">–<small>kW</small></div><div class="mut">active power</div></div></div>
<div id="loadph" style="margin-top:10px"></div>
<svg class="spark" id="sp_load" viewBox="0 0 300 46" preserveAspectRatio="none"><path/></svg></section>

<section class="card"><h2>Alarms</h2><div id="alarms" class="mut">–</div>
<div class="kv"><span>Load on</span><span id="src">–</span><span>Rectifier</span><span id="rect">–</span><span>Inverter</span><span id="inv">–</span>
<span>Battery test</span><span id="btest">–</span></div></section>

<section class="card" style="grid-column:1/-1"><h2>Three-phase</h2><table id="tbl"></table>
<svg class="spark" id="sp_vin" viewBox="0 0 300 46" preserveAspectRatio="none"><path/></svg><div class="mut">Input voltage L1 (last 15 min)</div></section>

<section class="card"><h2>Link</h2><div class="kv"><span>Modbus</span><span id="mb">–</span><span>Last good poll</span><span id="age">–</span>
<span>Polls / errors</span><span id="pe">–</span><span>Last error</span><span id="lerr">–</span><span>Wi-Fi</span><span id="wifi">–</span>
<span>ESP uptime</span><span id="up">–</span><span>Firmware</span><span id="fw">–</span></div></section>
</main>
<footer><a href="/log">Live log</a> · API: <a href="/api/status">/api/status</a> · <a href="/api/status?flat=1">/api/status?flat=1</a> · <a href="/metrics">/metrics</a> · <a href="/api/health">/api/health</a></footer>
<script>
const $=id=>document.getElementById(id),H={bat:[],load:[],vin:[]},N=180;
const f=(v,d=1)=>v==null||isNaN(v)?'–':Number(v).toFixed(d);
function dur(s){if(s<0)return'never';if(s<90)return s+' s';if(s<5400)return Math.round(s/60)+' min';if(s<172800)return(s/3600).toFixed(1)+' h';return(s/86400).toFixed(1)+' d'}
function spark(id,arr){const p=$(id).querySelector('path');if(arr.length<2){p.setAttribute('d','');return}
 let lo=Math.min(...arr),hi=Math.max(...arr);if(hi-lo<1){hi+=.5;lo-=.5}
 p.setAttribute('d',arr.map((v,i)=>(i?'L':'M')+(i*300/(N-1)).toFixed(1)+','+(44-(v-lo)/(hi-lo)*42).toFixed(1)).join(''))}
function push(k,v){if(v==null)return;H[k].push(v);if(H[k].length>N)H[k].shift()}
function render(d){
 document.body.classList.toggle('stale',!!d.stale||!d.ok);
 $('host').textContent=d.device.hostname;$('health').textContent=d.health;$('health').className='badge b-'+d.health;
 $('tokens').textContent=d.ups_status;const id=d.identity||{};
 $('ident').textContent=id.sku?(id.sku+' · '+id.rating_kva+' kVA · '+id.type+' · SN '+id.serial):'';
 const st=d.state||{};$('src').textContent=st.load_source||'–';$('rect').textContent=st.rectifier_state||'–';
 $('inv').textContent=st.inverter_state||'–';$('btest').textContent=st.battery_test_result||'–';$('bstate').textContent=st.battery_state||'–';
 $('alarms').innerHTML=(d.alarms&&d.alarms.length)?d.alarms.map(a=>`<div class="al ${a.severity}">${a.label}</div>`).join(''):'<span style="color:var(--ok)">No active alarms</span>';
 const b=d.battery;if(b){$('bcap').innerHTML=f(b.charge_pct,0)+'<small>%</small>';$('brun').innerHTML=f(b.runtime_min,0)+'<small>min</small>';
  $('bvolt').textContent=f(b.voltage_pos)+' / '+f(b.voltage_neg)+' V';$('bcur').textContent=f(b.current_pos)+' / '+f(b.current_neg)+' A';
  $('btemp').textContent=f(b.temperature_c)+' °C';$('atemp').textContent=f(b.ambient_temperature_c)+' °C'}
 const o=d.output,i=d.input,y=d.bypass,t=d.totals;
 if(o&&t){$('lmax').innerHTML=f(t.load_pct_max,0)+'<small>%</small>';$('kw').innerHTML=f(t.output_kw)+'<small>kW</small>';
  $('loadph').innerHTML=o.load_pct.map((v,k)=>`<div class="ph"><b>L${k+1}</b>${f(v)} % · ${f(o.kw[k])} kW · ${f(o.current[k])} A<div class="bar"><i style="width:${Math.min(100,v)}%;background:${v>90?'var(--crit)':v>75?'var(--warn)':'var(--acc)'}"></i></div></div>`).join('')}
 if(i&&o&&y){const ph=Math.max(i.phases,o.phases);let h='<tr><th></th>';for(let k=0;k<ph;k++)h+=`<th colspan="4">L${k+1}</th>`;
  h+='</tr><tr><th></th>'+'<th>V</th><th>A</th><th>Hz</th><th>PF</th>'.repeat(ph)+'</tr>';
  for(const [n,g] of [['Input',i],['Bypass',y],['Output',o]]){h+=`<tr><td>${n}</td>`;for(let k=0;k<ph;k++)h+=k<g.phases?`<td>${f(g.voltage[k])}</td><td>${f(g.current[k])}</td><td>${f(g.frequency[k],2)}</td><td>${f(g.pf[k],2)}</td>`:'<td colspan="4" class="mut">—</td>';h+='</tr>'}
  $('tbl').innerHTML=h}
 const c=d.comm,v=d.device;$('mb').textContent=`${c.mode.toUpperCase()} ${c.baud} · slave ${c.slave} · every ${c.poll_ms/1000}s`;
 $('age').textContent=c.last_ok_age_s<0?'never':dur(c.last_ok_age_s)+' ago';$('pe').textContent=c.polls+' / '+c.errors;$('lerr').textContent=c.last_error||'—';
 $('wifi').textContent=v.ip+' · '+v.rssi_dbm+' dBm';$('up').textContent=dur(v.uptime_s);$('fw').textContent=v.fw+(v.simulated?' (SIMULATION)':'');
 if(d.ok){push('bat',b&&b.charge_pct);push('load',t&&t.load_pct_max);push('vin',i&&i.voltage[0]);spark('sp_bat',H.bat);spark('sp_load',H.load);spark('sp_vin',H.vin)}
}
function poll(){fetch('/api/status').then(r=>r.json()).then(render).catch(()=>{})}
fetch('/api/meta').then(r=>r.json()).then(m=>{if(m.default_password)$('defpw').style.display='block'}).catch(()=>{});
poll();
if(window.EventSource){const es=new EventSource('/events');es.addEventListener('status',e=>{try{render(JSON.parse(e.data))}catch(_){}});
 es.onerror=()=>{};setInterval(()=>{if(es.readyState!==1)poll()},10000)}else setInterval(poll,5000);
</script></body></html>)HTML";

static const char PAGE_CONFIG[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>UPS Monitor — Settings</title>
<style>
:root{--bg:#0f1216;--card:#171b21;--line:#262c35;--fg:#e6e9ee;--mut:#8a94a3;--acc:#4c8dff;--crit:#e5484d}
@media (prefers-color-scheme:light){:root{--bg:#f4f6f8;--card:#fff;--line:#e2e6ea;--fg:#16191d;--mut:#66707d}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:14px/1.4 system-ui,sans-serif}
header{padding:14px 20px;border-bottom:1px solid var(--line);display:flex;gap:12px}h1{font-size:17px;margin:0}
main{max-width:760px;padding:16px 20px}fieldset{background:var(--card);border:1px solid var(--line);border-radius:10px;margin:0 0 14px;padding:12px 16px}
legend{font-weight:600;padding:0 6px}label{display:grid;grid-template-columns:190px 1fr;gap:10px;align-items:center;margin:7px 0}
input,select{background:var(--bg);color:var(--fg);border:1px solid var(--line);border-radius:6px;padding:6px 8px;font:inherit;width:100%}
button{background:var(--acc);color:#fff;border:0;border-radius:6px;padding:8px 16px;font:inherit;font-weight:600;cursor:pointer}
.mut{color:var(--mut);font-size:12px}a{color:var(--acc)}.danger{background:var(--crit)}#msg{margin-left:10px}
.sbar{height:8px;background:var(--line);border-radius:4px;overflow:hidden;margin:10px 0}.sbar>i{display:block;height:100%;width:0;background:var(--acc);transition:width .3s}
#slog{max-height:260px;overflow:auto;background:var(--bg);border:1px solid var(--line);border-radius:6px;padding:8px;font:12px/1.5 ui-monospace,Consolas,monospace;margin:8px 0 0}
#slog .act{color:#e0a526;font-weight:600}#slog .hit{color:#2fb67c;font-weight:700}
#sres{font-weight:600;margin-top:6px}.ok{color:#2fb67c}.bad{color:var(--crit)}
</style></head><body><header><h1>Settings</h1><a href="/">← Dashboard</a><a href="/log">Live log</a></header><main>
<form id="f">
<fieldset><legend>Wi-Fi</legend>
<label>SSID<input name="wifi_ssid" maxlength="32"></label>
<label>Password<input name="wifi_pass" type="password" maxlength="64" placeholder="(unchanged)"></label>
<label>Hostname<input name="hostname" maxlength="32"></label>
<label>Static IP<input name="ip" placeholder="empty = DHCP"></label>
<label>Gateway<input name="gateway"></label><label>Subnet<input name="subnet" placeholder="255.255.255.0"></label><label>DNS<input name="dns"></label>
</fieldset>
<fieldset><legend>Security</legend>
<label>Admin password<input name="admin_pass" type="password" maxlength="32" placeholder="(unchanged)"></label>
<div class="mut">Used for this page (user <b>admin</b>), OTA updates and the setup access point. Min 8 characters.</div>
<label>API token<input name="api_token" maxlength="48" placeholder="empty = read API open"></label>
<div class="mut">If set, /api/*, /metrics and /events require <code>Authorization: Bearer &lt;token&gt;</code>, <code>?token=</code>, or the admin login.</div>
</fieldset>
<fieldset><legend>Modbus (UPS RS-485 port)</legend>
<label>Mode<select name="mb_mode"><option value="ascii">ASCII</option><option value="rtu">RTU</option></select></label>
<label>Baud<select name="mb_baud"><option>2400</option><option>4800</option><option>9600</option><option>19200</option><option>38400</option></select></label>
<label>Data bits<select name="mb_databits"><option>8</option><option>7</option></select></label>
<label>Parity<select name="mb_parity"><option value="N">None</option><option value="E">Even</option><option value="O">Odd</option></select></label>
<label>Stop bits<select name="mb_stopbits"><option>1</option><option>2</option></select></label>
<label>Slave address<input name="mb_slave" type="number" min="1" max="247"></label>
<label>Response timeout (ms)<input name="mb_timeout_ms" type="number" min="100" max="5000"></label>
<label>Poll interval (ms)<input name="poll_ms" type="number" min="1000" max="600000"></label>
<label id="swaprow">Swap RX/TX pins<span><input type="checkbox" name="uart_swap" value="1" style="width:auto"> <span class="mut">ESP32-C3: RX&harr;TX on IO4/IO5, no re-soldering</span></span></label>
</fieldset>
<button>Save &amp; restart</button><span id="msg" class="mut"></span>
</form>
<fieldset style="margin-top:18px"><legend>Auto-detect Modbus settings</legend>
<div class="mut">Tries both RX/TX pin orders &times; ASCII/RTU &times; 2400&ndash;38400 baud &times; 8 character formats (8N1, 7E1, 7N2, 8E1, 7N1, 8N2, 7O1, 8O1) with a 1-register read. Takes about 2 minutes; normal polling pauses meanwhile.
Lines in <span style="color:#e0a526;font-weight:600">amber</span> got bytes back: something is answering, but the settings aren't right yet.
<b>If nothing is found, swap the A/B wires on the RS-485 module and run it again.</b></div>
<label style="grid-template-columns:auto 1fr;margin-top:10px"><input type="checkbox" id="sapply" checked style="width:auto"> Save the detected settings automatically</label>
<button type="button" id="sbtn">Start auto-detect</button> <button type="button" id="sstop" class="danger" style="display:none">Stop</button>
<div class="sbar"><i id="sbar"></i></div><div id="sres" class="mut"></div><pre id="slog" style="display:none"></pre>
</fieldset>
<fieldset style="margin-top:18px"><legend>Firmware update</legend>
<form id="u"><input type="file" name="fw" accept=".bin"> <button style="margin-top:8px">Upload</button> <span id="umsg" class="mut"></span></form></fieldset>
<button class="danger" onclick="fetch('/api/reboot',{method:'POST'}).then(()=>msg.textContent='Rebooting…')">Reboot</button>
</main><script>
const F=document.getElementById('f'),msg=document.getElementById('msg');
function fill(c){for(const[k,v]of Object.entries(c)){const e=F.elements[k];if(!e||e.type==='password')continue;if(e.type==='checkbox')e.checked=!!v;else e.value=v}if(c.can_swap===false)document.getElementById('swaprow').style.display='none'}
fetch('/api/config').then(r=>r.json()).then(fill);
F.onsubmit=e=>{e.preventDefault();const d=new URLSearchParams(new FormData(F));
 for(const k of['wifi_pass','admin_pass'])if(!d.get(k))d.delete(k);
 fetch('/api/config',{method:'POST',body:d}).then(r=>r.text().then(t=>msg.textContent=r.ok?'Saved — restarting, reconnect in ~15 s':'Error: '+t))};
const $s=id=>document.getElementById(id);let sTimer=null;
function sRender(st){
 $s('sbar').style.width=(st.total?Math.round(100*st.tried/st.total):0)+'%';
 const lg=$s('slog');if(st.log.length){lg.style.display='block';lg.innerHTML='';
  st.log.forEach(l=>{const d=document.createElement('div');d.textContent=l;const m=l.match(/\((\d+) B\)$/);
   if(/: (ok|exception)/.test(l))d.className='hit';else if(m&&+m[1]>0)d.className='act';lg.appendChild(d)});lg.scrollTop=lg.scrollHeight}
 const r=$s('sres');
 if(st.running){r.className='mut';r.textContent=`Testing ${st.current} \u2014 ${st.tried}/${st.total}, ${st.elapsed_s}s`+(st.activity?` \u2014 ${st.activity} with activity`:'')}
 else if(st.done&&st.found){const x=st.result;r.className='ok';r.textContent=`\u2705 UPS answered: ${x.mode.toUpperCase()} ${x.baud} ${x.databits}${x.parity}${x.stopbits}, slave ${x.slave}${x.swap?', RX/TX pins swapped':''}`+(st.applied?' \u2014 saved, polling resumed.':' \u2014 not saved (enter it above).');
  fetch('/api/config').then(r=>r.json()).then(fill)}
 else if(st.done){r.className='bad';r.textContent=st.activity?`\u26A0 No valid answer, but ${st.activity} combinations got bytes back (amber): wiring works, check polarity/format. Swap A/B and run again.`:'\u274C Nothing answered in any combination. Swap A/B on the module and run again; then check GND and that Com set = Normal.'}
 $s('sbtn').disabled=st.running;$s('sstop').style.display=st.running?'inline-block':'none';
 if(!st.running&&sTimer){clearInterval(sTimer);sTimer=null}}
function sPoll(){fetch('/api/scan').then(r=>r.json()).then(sRender).catch(()=>{})}
$s('sbtn').onclick=()=>{const b=new URLSearchParams({apply:$s('sapply').checked?'1':'0'});
 fetch('/api/scan',{method:'POST',body:b}).then(r=>{if(r.ok||r.status===409){$s('slog').innerHTML='';sPoll();if(!sTimer)sTimer=setInterval(sPoll,1000)}else r.text().then(t=>$s('sres').textContent=t)})};
$s('sstop').onclick=()=>fetch('/api/scan/stop',{method:'POST'}).then(sPoll);
fetch('/api/scan').then(r=>r.json()).then(st=>{if(st.running||st.done){sRender(st);if(st.running)sTimer=setInterval(sPoll,1000)}}).catch(()=>{});
document.getElementById('u').onsubmit=e=>{e.preventDefault();const um=document.getElementById('umsg'),fd=new FormData(e.target);um.textContent='Uploading…';
 fetch('/update',{method:'POST',body:fd}).then(r=>r.text()).then(t=>um.textContent=t).catch(()=>um.textContent='Failed')};
</script></body></html>)HTML";

static const char PAGE_LOG[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>UPS Monitor — Log</title>
<style>
:root{--bg:#0f1216;--card:#171b21;--line:#262c35;--fg:#e6e9ee;--mut:#8a94a3;--acc:#4c8dff}
*{box-sizing:border-box}html,body{height:100%}body{margin:0;background:var(--bg);color:var(--fg);font:14px/1.4 system-ui,sans-serif;display:flex;flex-direction:column}
header{padding:10px 16px;border-bottom:1px solid var(--line);display:flex;gap:14px;align-items:center;flex-wrap:wrap}
h1{font-size:16px;margin:0}a{color:var(--acc)}label{color:var(--mut);display:flex;gap:6px;align-items:center;cursor:pointer}
button{background:var(--line);color:var(--fg);border:0;border-radius:6px;padding:5px 12px;font:inherit;cursor:pointer}
#st{margin-left:auto;color:var(--mut);font-size:12px}
#out{flex:1;margin:0;padding:10px 16px;overflow:auto;font:12.5px/1.45 ui-monospace,Consolas,monospace;white-space:pre-wrap;word-break:break-all}
.tx{color:#7fb2ff}.rx{color:#2fb67c}.err{color:#e5484d}.warn{color:#e0a526}.dim{color:var(--mut)}
</style></head><body>
<header><h1>Live log</h1><a href="/">Dashboard</a><a href="/config">Settings</a>
<label title="Show every Modbus frame sent and received (admin)"><input type="checkbox" id="trace"> Modbus trace</label>
<label><input type="checkbox" id="auto" checked> Auto-scroll</label>
<label><input type="checkbox" id="pause"> Pause</label>
<button id="clr">Clear view</button><button id="dl">Download</button><span id="st">connecting…</span></header>
<pre id="out"></pre>
<script>
const out=document.getElementById('out'),st=document.getElementById('st'),tr=document.getElementById('trace');let seq=0,all='',busy=false;
function cls(l){if(/\[mb\] TX/.test(l))return'tx';if(/\[mb\] RX/.test(l))return'rx';if(/-> (ok)$/.test(l))return'rx';
 if(/timeout|mismatch|error|fail|exception|-> /i.test(l))return'err';if(/\[scan\]|\[wifi\]|\[ota\]/.test(l))return'warn';return''}
function add(t){if(!t)return;all+=t;if(all.length>200000)all=all.slice(-150000);
 const f=document.createDocumentFragment();t.split('\n').forEach((l,i,a)=>{if(i===a.length-1&&l==='')return;const d=document.createElement('div');d.textContent=l;d.className=cls(l);f.appendChild(d)});
 out.appendChild(f);while(out.childNodes.length>3000)out.removeChild(out.firstChild);if(document.getElementById('auto').checked)out.scrollTop=out.scrollHeight}
function poll(){if(busy||document.getElementById('pause').checked)return;busy=true;
 fetch('/api/log?since='+seq).then(r=>r.json()).then(j=>{if(j.reset){out.innerHTML='';all='';add('--- device restarted ---\n')}
  if(j.truncated&&seq)add('--- some lines were dropped (buffer wrapped) ---\n');add(j.text);seq=j.seq;tr.checked=j.trace;
  st.textContent='live · '+new Date().toLocaleTimeString()}).catch(()=>{st.textContent='disconnected, retrying…'}).finally(()=>busy=false)}
tr.onchange=()=>fetch('/api/log/trace',{method:'POST',body:new URLSearchParams({on:tr.checked?'1':'0'})}).then(r=>{if(!r.ok)tr.checked=!tr.checked}).then(poll);
document.getElementById('clr').onclick=()=>{out.innerHTML=''};
document.getElementById('dl').onclick=()=>{const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([all],{type:'text/plain'}));a.download='ups-monitor-log.txt';a.click()};
poll();setInterval(poll,1000);
</script></body></html>)HTML";
