// Tablet web page, served from flash. Plain HTML/JS, no internet needed.
#pragma once
#include <pgmspace.h>

static const char INDEX_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<meta name="mobile-web-app-capable" content="yes">
<title>Grade Control</title>
<style>
:root{--bg:#0d1014;--panel:#171b21;--line:#2a313b;--text:#e8ecf1;--dim:#8b95a3;--up:#ff5a4e;--on:#2ee87a;--down:#3aa0ff;--acc:#ffc531}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
html,body{margin:0;height:100%;background:var(--bg);color:var(--text);font:16px/1.3 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
button{font:inherit;color:var(--text);background:#252c36;border:1px solid var(--line);border-radius:10px;padding:14px 18px;min-height:56px;font-weight:600;touch-action:manipulation}
button:active{background:#33404f}
button.pri{background:var(--acc);color:#111;border-color:var(--acc)}
button.sm{min-height:40px;padding:8px 12px;font-size:14px}
input,select{font:inherit;color:var(--text);background:#0f1318;border:1px solid var(--line);border-radius:8px;padding:8px;width:100%;min-height:40px}
#top{display:flex;align-items:center;gap:10px;padding:8px 12px;border-bottom:1px solid var(--line);height:56px}
#top .t{font-weight:700;letter-spacing:.5px}
.dot{width:14px;height:14px;border-radius:50%;background:#555;display:inline-block}
.sp{flex:1}
#err{color:var(--acc);font-weight:600}
.view{display:none;height:calc(100% - 56px)}
.view.on{display:flex}
#dig{flex-direction:row}
#left{width:42%;min-width:300px;display:flex;flex-direction:column;padding:12px;gap:10px}
#right{flex:1;display:flex;flex-direction:column;padding:12px 12px 12px 0;gap:10px}
.card{background:var(--panel);border:1px solid var(--line);border-radius:14px;padding:12px}
#big{flex:1;display:flex;flex-direction:column;align-items:center;justify-content:center;text-align:center;transition:background .15s}
#arrow{font-size:72px;line-height:1}
#delta{font-size:84px;font-weight:800;font-variant-numeric:tabular-nums;line-height:1}
#dlab{font-size:22px;font-weight:700;letter-spacing:2px;color:var(--dim)}
#bar{display:flex;flex-direction:column;gap:4px;flex:0 0 44px !important}
#bar div{flex:1;border-radius:4px;background:#222}
.row{display:flex;gap:10px}
.row>*{flex:1}
.kv{display:flex;justify-content:space-between;font-variant-numeric:tabular-nums}
.kv b{font-size:22px}
.lbl{color:var(--dim);font-size:13px}
canvas{flex:1 1 0;min-width:0;min-height:0;background:var(--panel);border:1px solid var(--line);border-radius:14px}
#setup{flex-direction:column;overflow:auto;padding:12px;gap:12px;display:none}
#setup.on{display:flex}
h3{margin:4px 0 8px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(230px,1fr));gap:10px}
.grid label{display:flex;flex-direction:column;gap:4px;font-size:13px;color:var(--dim)}
table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums}
td,th{padding:6px;border-bottom:1px solid var(--line);text-align:left;font-size:14px}
#toast{position:fixed;left:50%;bottom:20px;transform:translateX(-50%);background:#000c;border:1px solid var(--line);padding:12px 18px;border-radius:10px;display:none;max-width:90%}
.help{color:var(--dim);font-size:13px;margin:4px 0 8px}
.chip{font-size:13px;font-weight:700;padding:4px 8px;border-radius:6px;background:#252c36;color:var(--dim);white-space:nowrap}
.chip.g{background:#0f4a2a;color:#bff5d4}.chip.y{background:#5a4a10;color:#ffe9a8}.chip.r{background:#5a1612;color:#ffc9c4}
#warn{color:var(--acc);font-size:14px;font-weight:600;text-align:center}
.lr{display:flex;justify-content:space-between;font-variant-numeric:tabular-nums;font-size:20px;font-weight:700}
#cbkt{cursor:pointer;border:1px solid var(--line)}
#bkdlg{position:fixed;inset:0;background:#000b;display:none;align-items:center;justify-content:center;z-index:9}
#bkdlg.on{display:flex}
#bkdlg>div{background:var(--panel);border:1px solid var(--line);border-radius:14px;padding:16px;min-width:300px;max-width:92%}
#bkpick button{display:block;width:100%;margin:6px 0;text-align:left}
#bkpick button.on{outline:3px solid var(--on)}
.bkrow{display:flex;gap:8px;align-items:center;padding:6px 0;border-bottom:1px solid var(--line)}
.bkrow b{flex:1}
.bkrow button{flex:0 0 auto;min-width:90px}
@media (max-width:760px){#dig{flex-direction:column}#left{width:100%;min-width:0}#right{padding:0 12px 12px}}
</style></head><body>
<div id="top">
  <span class="dot" id="conn"></span><span class="t">GRADE</span>
  <span class="chip" id="cmode">--</span><span class="chip" id="cgnss" style="display:none"></span>
  <span class="chip" id="cntrip" style="display:none"></span><span class="chip" id="chdg" style="display:none"></span>
  <span class="chip" id="cbkt" title="Change bucket">Bucket</span>
  <span id="err"></span><span class="sp"></span>
  <span class="lbl" id="benchlbl">No benchmark</span>
  <button class="sm" id="snd">Sound off</button>
  <button class="sm" id="units">cm</button>
  <button class="sm" id="tab">Setup</button>
</div>

<div id="dig" class="view on">
  <div id="left">
    <div id="big" class="card">
      <div id="dlab">NO BENCH</div>
      <div id="arrow"></div>
      <div id="delta">--</div>
      <div class="lbl" id="sub"></div>
      <div id="warn"></div>
    </div>
    <div class="card" id="lrcard">
      <div class="lr"><span id="lcorner">L --</span><span id="tiltv"></span><span id="rcorner">R --</span></div>
    </div>
    <div class="row">
      <button class="pri" id="bbench">BENCH</button>
      <button id="bhold">HOLD</button>
    </div>
    <div class="row">
      <button id="dminus">Depth -</button>
      <button id="dval" class="sm" style="min-height:56px">--</button>
      <button id="dplus">Depth +</button>
    </div>
    <div class="row">
      <button id="sminus">Slope -</button>
      <button id="sval" class="sm" style="min-height:56px">--</button>
      <button id="splus">Slope +</button>
    </div>
  </div>
  <div id="right">
    <div class="row" style="flex:1;min-height:0">
      <canvas id="cv"></canvas>
      <div id="bar"></div>
    </div>
    <div class="card row" style="flex:0 0 auto">
      <div><div class="lbl" id="rellbl">Height vs bench</div><div class="kv"><b id="rel">--</b></div></div>
      <div><div class="lbl">Reach</div><div class="kv"><b id="reach">--</b></div></div>
      <div><div class="lbl">Pitch / Roll</div><div class="kv"><b id="pr">--</b></div></div>
      <div><div class="lbl">Edge slope</div><div class="kv"><b id="edge">--</b></div></div>
    </div>
  </div>
</div>

<div id="setup" class="view">
  <div class="card">
    <h3>Sensors</h3>
    <table id="senstab"><thead><tr><th>Node</th><th>Link</th><th>Status</th><th>Rate</th><th>Lost</th><th>Battery</th><th>Temp</th><th>Firmware</th><th>Up vector (raw)</th></tr></thead><tbody></tbody></table>
    <div class="help">Each node sends ~25 Hz. "still" = node gyro says it is not moving. No row = never heard from that node (check its role and wiring). <span id="canst"></span></div>
    <div class="row"><div id="angles" class="lbl"></div></div>
  </div>

  <div class="card">
    <h3>Node firmware (over CAN)</h3>
    <div class="help">Update the sensor nodes from here, no laptop at the boom. Build the node firmware (e.g. <i>pio run -e node_c3</i>), pick its <i>.pio/build/node_c3/firmware.bin</i> below and press Load, then Update. One node at a time, about a minute each; that node's readings stop meanwhile, so don't dig. A node needs firmware v4 or newer (flashed once over USB) to take updates over CAN. The file is checked: it must be a node firmware for that node's hardware (GradeNode / BNO085 box / SCL3300 box).</div>
    <div class="row" style="align-items:center"><input type="file" id="fwfile" accept=".bin" style="flex:2"><button class="sm" id="fwload">Load</button></div>
    <div class="lbl" id="fwimg" style="margin:8px 0"></div>
    <table id="fwtab"><tbody></tbody></table>
    <div class="row" style="margin-top:10px"><button class="sm" id="fwall">Update all CAN nodes</button><button class="sm" id="fwstop">Stop</button></div>
  </div>

  <div class="card">
    <h3>GNSS / 3D</h3>
    <table><tbody id="gnsstab"></tbody></table>
    <div class="help">Heading comes from the single antenna swinging around the swing centre (plus the cab gyro). After start-up or after tracking, swing the house about 90&deg; once. Elevation works without heading; heading is only needed for sloped 3D designs and lines.</div>
    <div class="row" style="flex-wrap:wrap">
      <button class="sm" id="b3elev">Tip on known elevation...</button>
      <button class="sm" id="b3dir">Slope direction = arm now</button>
      <button class="sm" id="b3a">Line: point A</button>
      <button class="sm" id="b3b">Line: point B</button>
      <button class="sm" id="b3hdg">Re-learn heading</button>
    </div>
    <div class="help">Line A-B: touch the tip on the start of the run (A), then the end (B). Sets slope direction and slope from the two points; grade runs through A at the set depth (depth 0 = through the points).</div>
  </div>

  <div class="card">
    <h3>Buckets</h3>
    <div class="help">Each bucket keeps its own tip length, edge width, linkage tip angle, tilt settings, and (sensor on the bucket) sensor trim. Boom, stick, guide link and cab are shared by all buckets. To add one: put the bucket on, press New bucket (it starts as a copy of the current one), set its sizes in "Machine geometry" below, press Save, then calibrate the bucket with it on. When the tilt bucket's sensor shows up on the CAN bus, its profile is picked automatically. When that sensor goes away, the last plain bucket is picked and you are asked which bucket is on. A benchmark stays good when you change buckets as long as the tracks don't move.</div>
    <div id="bklist"></div>
    <div class="row" style="margin-top:10px"><button id="bknew">New bucket...</button></div>
  </div>

  <div class="card">
    <h3>Calibration</h3>
    <div class="help">Machine on flat level concrete. For each link, measure the height of the two points above the floor with a tape (or enter an angle from a digital level held on the pin-to-pin line), then press Calibrate. Do boom, then stick, then bucket. Do these with the boom swing straight. Swing sensor: boom straight, press <i>zero swing</i>; then swing the boom well over, measure the angle (see README) and press <i>set swing angle</i>.</div>
    <div class="grid" id="calgrid"></div>
    <div class="row" style="margin-top:10px">
      <button id="calcab">Machine is level: set cab level</button>
      <button id="caltilt">Cutting edge is level: zero tilt</button>
      <button id="calswz">Boom is straight: zero swing</button>
      <button id="calsws">Boom swung: set swing angle...</button>
    </div>
    <h3 style="margin-top:16px">Accuracy check</h3>
    <div class="help">Put the bucket tip on one solid point, press Record. Re-touch the SAME point with the arm in very different poses (reached out, tucked in, bucket curled) and Record each. Spread under ~2 cm = good calibration.</div>
    <div class="row"><button id="chkrec">Record point</button><button id="chkclr">Clear</button><div id="chkout" class="lbl" style="flex:2"></div></div>
  </div>

  <div class="card">
    <h3>Grade</h3>
    <div class="grid" id="gradegrid"></div>
  </div>
  <div class="card"><h3>Machine geometry &amp; sensor mounting</h3>
    <div class="help">Lengths are pin centre to pin centre. "Axis along" = the sensor board axis (printed on the board) that points along the link away from the machine. "Axis up" = the board axis pointing to the top side of the link. Check with the live angles above: boom raised should read positive.</div>
    <div id="geo"></div>
  </div>
  <div class="card"><h3>GNSS receiver &amp; antenna</h3>
    <div class="help">F9P TX &rarr; ESP32 GPIO16, F9P RX &larr; GPIO17, GND. Antenna position: measure from the swing centre (centre of the slew ring) to the antenna, and from the ground under the tracks up to the antenna phase centre (base of antenna + ~5 cm for most survey antennas). Put it as far from the swing centre as you can.</div>
    <div class="grid" id="gnssgrid"></div></div>
  <div class="card"><h3>Hotspot &amp; NTRIP</h3>
    <div class="help">The controller joins your phone hotspot (or a cab router) for internet and feeds NTRIP corrections to the receiver. The tablet stays on the controller's own WiFi.</div>
    <div class="grid" id="ntripgrid"></div></div>
  <div class="card"><h3>Network</h3><div class="grid" id="netgrid"></div>
    <div class="help" id="netinfo"></div>
    <div class="row" style="margin-top:10px"><button id="bclear">Clear benchmark</button><button id="brst">Restart controller</button></div>
  </div>
  <div class="row"><button class="pri" id="save">Save settings</button></div>
</div>
<div id="toast"></div>
<div id="bkdlg"><div>
  <h3 id="bkttl">Which bucket is on?</h3>
  <div class="help" id="bkhelp"></div>
  <div id="bkpick"></div>
  <div class="row" style="margin-top:10px"><button id="bkclose">Close</button></div>
</div></div>

<script>
const $=id=>document.getElementById(id);
let bks={list:[],active:0},bkAsk=false,ws,cfg={},info={},live={},units=localStorage.units||'cm',sound=false,chk=[];
const AX=[[1,'+X'],[-1,'-X'],[2,'+Y'],[-2,'-Y'],[3,'+Z'],[-3,'-Z']];
const U={cm:{f:100,d:1,s:' cm'},in:{f:39.3701,d:1,s:' in'},ft:{f:3.28084,d:2,s:' ft'},m:{f:1,d:3,s:' m'}};
const geoSchema=[
 ['Machine',[['footFwd','Boom foot pin ahead of swing centre (boom straight)','len'],['footUp','Boom foot pin above track bottom','len'],['cabEnabled','Cab sensor fitted','bool'],['cab.along','Cab sensor axis pointing forward','axis'],['cab.up','Cab sensor axis pointing up','axis']]],
 ['Boom swing (offset boom)',[['swingEnabled','Boom swing angle sensor fitted','bool'],['swingPivotFwd','Swing kingpin ahead of swing centre','len'],['swingPivotLeft','Swing kingpin left of centre line (- = right)','len'],['swingZeroV','Sensor volts with boom straight (set by calibration)','num'],['swingDegPerV','Degrees per volt, + = boom swings left (set by calibration)','num']]],
 ['Boom',[['boomLen','Boom foot pin to stick pin','len'],['boom.along','Sensor axis along boom','axis'],['boom.up','Sensor axis to top of boom','axis'],['boom.offset','Boom trim (deg, set by calibration)','num']]],
 ['Stick',[['stickLen','Stick pin to bucket pin','len'],['stick.along','Sensor axis along stick','axis'],['stick.up','Sensor axis to cylinder side of stick','axis'],['stick.offset','Stick trim (deg)','num']]],
 ['Bucket (saved with the selected bucket, except sensor location)',[['bucketMode','Bucket sensor location','mode'],['bucketTipLen','Bucket pin to cutting edge centre','len'],['bucketWidth','Cutting edge width','len'],['bucket.along','Sensor axis along bucket (pin to tip) / along guide link','axis'],['bucket.up','Sensor axis "up" side','axis'],['bucket.offset','Sensor trim (deg)','num']]],
 ['Bucket linkage (only if sensor is on the guide link)',[['linkBx','Guide link pivot: along stick from bucket pin (- = towards boom)','len'],['linkBy','Guide link pivot: offset to cylinder side','len'],['guideLen','Guide link length (pivot to H-link pin)','len'],['hLinkLen','H-link length','len'],['adLen','Bucket pin to H-link pin on bucket','len'],['tipFromAD','Angle from H-link pin line to tip line (deg)','num'],['linkBranch','Linkage assembly (flip if bucket reads mirrored)','branch']]],
 ['Tilt / wrist bucket (saved with the selected bucket)',[['tiltEnabled','Tilt bucket / tilt coupler fitted','bool'],['tilt.along','Tilt sensor axis along tilt axis (away from machine)','axis'],['tilt.up','Tilt sensor axis up (when not tilted)','axis'],['tiltAxisDeg','Tilt axis angle vs pin-to-tip line (deg)','num'],['tiltPivotAlong','Tilt axis point: along pin-to-tip line','len'],['tiltPivotPerp','Tilt axis point: offset up from that line','len'],['tiltZero','Tilt zero (deg, set by calibration)','num']]]
];
const gradeSchema=[['depth','Grade depth below benchmark / grade point','len'],['slopePct','Slope % (2D: + rises going out; 3D: + rises toward slope direction)','num'],['crossPct','3D cross slope % (+ rises to the right)','num'],['azDeg','3D slope direction (deg from north)','num'],['tolerance','On-grade window (+/-)','len'],['refPoint','Measure from','ref']];
const gnssSchema=[['gnssEnabled','GNSS receiver fitted','bool'],['mode','Mode','gmode'],['allowFloat','Allow RTK float for 3D (not recommended)','bool'],['heightRef','Elevations','href'],['antFwd','Antenna: forward of swing centre (- = behind)','len'],['antLeft','Antenna: left of swing centre (- = right)','len'],['antUp','Antenna phase centre above track bottom','len'],['elevTrim','Elevation trim (set by known-elevation check)','len'],['gnssBaud','Receiver baud (0 = auto)','int'],['gnssAutoCfg','Auto-configure F9P (NAV-PVT 10 Hz, RTCM in)','bool']];
const ntripSchema=[['staSsid','Hotspot WiFi name (phone / cab router)','text'],['staPass','Hotspot password','text'],['ntripEnabled','NTRIP on','bool'],['ntripHost','Caster host','text'],['ntripPort','Caster port','int'],['ntripMount','Mountpoint','text'],['ntripUser','User','text'],['ntripPass','Password','text'],['ntripGga','Send position to caster (needed for VRS / nearest base)','bool']];
const netSchema=[['ssid','Controller WiFi name (tablet joins this)','text'],['pass','Controller WiFi password (8+ chars, blank = open)','text'],['channel','Controller WiFi channel (when no hotspot)','int'],['netId','Machine id for radio nodes','int']];

function fmt(m,sign){if(m===undefined||m===null||isNaN(m))return'--';const u=U[units];let v=(m*u.f).toFixed(u.d);if(sign&&m>0)v='+'+v;return v+u.s}
function toast(t,ok){const e=$('toast');e.textContent=t;e.style.display='block';e.style.borderColor=ok===false?'var(--up)':'var(--line)';clearTimeout(e._t);e._t=setTimeout(()=>e.style.display='none',3500)}
function send(o){if(ws&&ws.readyState==1)ws.send(JSON.stringify(o))}

function connect(){
  ws=new WebSocket('ws://'+(location.hostname||'192.168.4.1')+':81/');
  ws.onopen=()=>{$('conn').style.background='var(--on)'};
  ws.onclose=()=>{$('conn').style.background='var(--up)';setTimeout(connect,1000)};
  ws.onmessage=e=>{const m=JSON.parse(e.data);
    if(m.type=='live'){live=m;render()}
    else if(m.type=='config'){cfg=m.cfg;info=m.info||{};bks=m.buckets||bks;buildForms();buildBuckets();updGradeBtns();
      $('netinfo').textContent='Controller radio MAC (for wireless nodes: "ctrl" command): '+(info.mac||'?')+(info.ip&&info.ip!='0.0.0.0'?'   Hotspot IP: '+info.ip:'')}
    else if(m.type=='msg')toast(m.text,m.ok)};
}

// ---------- forms ----------
function field(k,label,type){
  const v=cfg[k];let h;
  if(type=='bool')h=`<select data-k="${k}" data-t="bool"><option value="1"${v?' selected':''}>Yes</option><option value="0"${!v?' selected':''}>No</option></select>`;
  else if(type=='axis')h=`<select data-k="${k}" data-t="int">${AX.map(a=>`<option value="${a[0]}"${a[0]==v?' selected':''}>${a[1]}</option>`).join('')}</select>`;
  else if(type=='mode')h=`<select data-k="${k}" data-t="int"><option value="0"${v==0?' selected':''}>On bucket / coupler (direct)</option><option value="1"${v==1?' selected':''}>On guide link (linkage)</option></select>`;
  else if(type=='branch')h=`<select data-k="${k}" data-t="int"><option value="-1"${v==-1?' selected':''}>Normal (-1)</option><option value="1"${v==1?' selected':''}>Flipped (+1)</option></select>`;
  else if(type=='gmode')h=`<select data-k="${k}" data-t="int">${['Auto: 3D with RTK fix, else 2D','2D only (indoors)','3D only'].map((n,i)=>`<option value="${i}"${v==i?' selected':''}>${n}</option>`).join('')}</select>`;
  else if(type=='href')h=`<select data-k="${k}" data-t="int"><option value="0"${v==0?' selected':''}>Mean sea level (receiver geoid)</option><option value="1"${v==1?' selected':''}>Ellipsoid</option></select>`;
  else if(type=='ref')h=`<select data-k="${k}" data-t="int">${['Edge centre','Left corner','Right corner','Lowest point'].map((n,i)=>`<option value="${i}"${v==i?' selected':''}>${n}</option>`).join('')}</select>`;
  else if(type=='len')h=`<input type="number" step="any" inputmode="decimal" data-k="${k}" data-t="len" value="${v===undefined?'':+(v*U[units].f).toFixed(U[units].d+1)}">`;
  else if(type=='text')h=`<input data-k="${k}" data-t="text" value="${v===undefined?'':String(v).replace(/"/g,'&quot;')}">`;
  else h=`<input type="number" step="any" inputmode="decimal" data-k="${k}" data-t="${type=='int'?'int':'num'}" value="${v===undefined?'':v}">`;
  return `<label>${label}${type=='len'?' ('+U[units].s.trim()+')':''}${h}</label>`;
}
function buildForms(){
  $('geo').innerHTML=geoSchema.map(s=>`<h3>${s[0]}</h3><div class="grid">${s[1].map(f=>field(...f)).join('')}</div>`).join('');
  $('gradegrid').innerHTML=gradeSchema.map(f=>field(...f)).join('');
  $('netgrid').innerHTML=netSchema.map(f=>field(...f)).join('');
  $('gnssgrid').innerHTML=gnssSchema.map(f=>field(...f)).join('');
  $('ntripgrid').innerHTML=ntripSchema.map(f=>field(...f)).join('');
  buildCal();
}
function readForms(){
  const o={};
  document.querySelectorAll('#setup [data-k]').forEach(e=>{const t=e.dataset.t,k=e.dataset.k;
    if(t=='bool')o[k]=e.value=='1';
    else if(t=='int'){const n=parseInt(e.value);if(!isNaN(n))o[k]=n}
    else if(t=='len'){const n=parseFloat(e.value);if(!isNaN(n))o[k]=n/U[units].f}
    else if(t=='num'){const n=parseFloat(e.value);if(!isNaN(n))o[k]=n}
    else o[k]=e.value});
  return o;
}

// ---------- buckets ----------
function esc(t){return String(t).replace(/[&<>"']/g,c=>'&#'+c.charCodeAt(0)+';')}
function bkName(b){return esc(b.name)+(b.tilt?' (tilt)':'')}
function buildBuckets(){
  $('bklist').innerHTML=bks.list.map((b,i)=>`<div class="bkrow"><b>${bkName(b)}${i==bks.active?' &#10003;':''}</b>
    ${i==bks.active?'':`<button class="sm" onclick="send({cmd:'bucketSelect',i:${i}})">Use</button>`}
    <button class="sm" onclick="bkRename(${i})">Rename</button>
    ${bks.list.length>1?`<button class="sm" onclick="bkDelete(${i})">Delete</button>`:''}</div>`).join('');
  if($('bkdlg').classList.contains('on'))fillPick();
}
function bkRename(i){const n=prompt('Bucket name:',bks.list[i].name);if(n&&n.trim())send({cmd:'bucketRename',i:i,name:n.trim().slice(0,19)})}
function bkDelete(i){if(confirm('Delete bucket "'+bks.list[i].name+'"?'))send({cmd:'bucketDelete',i:i})}
$('bknew').onclick=()=>{const n=prompt('Name for the new bucket (e.g. Dig 600, Ditch 1200, Tilt 1000):');if(!n||!n.trim())return;
  send({cmd:'bucketNew',name:n.trim().slice(0,19),tilt:confirm('Is it a tilt bucket (has its own tilt sensor)?')})};
function fillPick(){$('bkpick').innerHTML=bks.list.map((b,i)=>`<button class="${i==bks.active?'on':''}" onclick="bkPick(${i})">${bkName(b)}</button>`).join('')}
function openBk(ask){
  $('bkttl').textContent=ask?'Tilt sensor gone - which bucket is on?':'Bucket';
  $('bkhelp').textContent=ask?'The tilt bucket\'s sensor stopped reporting, so the last plain bucket was picked. Tap the bucket that is on now. (If the tilt bucket is still on, check its plug: it switches back by itself.)':'';
  $('bkclose').textContent=ask?'Yes, this one is right':'Close';
  fillPick();$('bkdlg').classList.add('on');
}
function bkPick(i){send({cmd:'bucketSelect',i:i});$('bkdlg').classList.remove('on')}
$('bkclose').onclick=()=>{if(live.bktAsk)send({cmd:'bucketOk'});$('bkdlg').classList.remove('on')};
$('cbkt').onclick=()=>openBk(!!live.bktAsk);

// ---------- calibration ----------
const calItems=[['boom','Boom','boomLen','boom foot pin','stick pin'],['stick','Stick','stickLen','stick pin','bucket pin'],['bucket','Bucket (pin to edge)','bucketTipLen','bucket pin','cutting edge centre'],['guide','Guide link (linkage mode)','guideLen','guide link pivot','H-link pin']];
function buildCal(){
  $('calgrid').innerHTML=calItems.map(c=>`<div class="card"><b>${c[1]}</b>
   <label class="lbl">Height of ${c[3]} (${U[units].s.trim()})<input type="number" step="any" inputmode="decimal" id="cr_${c[0]}"></label>
   <label class="lbl">Height of ${c[4]} (${U[units].s.trim()})<input type="number" step="any" inputmode="decimal" id="cf_${c[0]}"></label>
   <label class="lbl">...or angle from level (deg, + = up going out)<input type="number" step="any" inputmode="decimal" id="ca_${c[0]}"></label>
   <div class="lbl" id="cnow_${c[0]}"></div>
   <button class="sm" onclick="cal('${c[0]}','${c[2]}')">Calibrate ${c[0]}</button></div>`).join('');
}
function cal(w,lenKey){
  let deg=parseFloat($('ca_'+w).value);
  if(isNaN(deg)){const r=parseFloat($('cr_'+w).value),f=parseFloat($('cf_'+w).value);
    if(isNaN(r)||isNaN(f))return toast('Enter both heights or an angle',false);
    const L=cfg[lenKey],dh=(f-r)/U[units].f;
    if(!L||Math.abs(dh)>L)return toast('Height difference longer than the link - check numbers',false);
    deg=Math.asin(dh/L)*180/Math.PI;}
  send({cmd:'cal',what:w,deg:deg});
}
$('b3elev').onclick=()=>{const v=prompt('Bucket tip is on a point with elevation (m):');if(v!==null&&!isNaN(parseFloat(v)))send({cmd:'calElev',elev:parseFloat(v)})};
$('b3dir').onclick=()=>send({cmd:'dirArm'});
$('b3a').onclick=()=>send({cmd:'ptA'});
$('b3b').onclick=()=>send({cmd:'ptB'});
$('b3hdg').onclick=()=>send({cmd:'resetHeading'});
$('calcab').onclick=()=>send({cmd:'cal',what:'cab'});
$('caltilt').onclick=()=>send({cmd:'cal',what:'tilt'});
$('calswz').onclick=()=>send({cmd:'cal',what:'swing',deg:0});
$('calsws').onclick=()=>{const v=prompt('Boom swing angle now, degrees (+ = left, - = right). Swing well over to one side first (40-60 degrees):');
  const d=parseFloat(v);if(v!==null&&!isNaN(d))send({cmd:'cal',what:'swing',deg:d})};
$('chkrec').onclick=()=>{if(!live.ok)return toast('No solution',false);chk.push(live.h);showChk()};
$('chkclr').onclick=()=>{chk=[];showChk()};
function showChk(){if(!chk.length){$('chkout').textContent='';return}
  const mn=Math.min(...chk),mx=Math.max(...chk);
  $('chkout').textContent=`${chk.length} points, spread ${fmt(mx-mn)}  [${chk.map(v=>fmt(v)).join(', ')}]`;}

// ---------- dig screen ----------
function is3D(){return live.mode=='3D'}
function updGradeBtns(){$('dval').textContent=(is3D()&&live.telev!==undefined)?'Grade '+live.telev.toFixed(3)+' m':'Depth '+fmt(cfg.depth);$('sval').textContent='Slope '+(cfg.slopePct||0).toFixed(2)+'%';}
function stepLen(){return units=='cm'?0.01:units=='m'?0.01:units=='in'?0.0254:0.03048}
$('dminus').onclick=()=>send({cmd:'grade',cfg:{depth:Math.round(((cfg.depth||0)-stepLen())*10000)/10000}});
$('dplus').onclick=()=>send({cmd:'grade',cfg:{depth:Math.round(((cfg.depth||0)+stepLen())*10000)/10000}});
$('sminus').onclick=()=>send({cmd:'grade',cfg:{slopePct:Math.round(((cfg.slopePct||0)-0.25)*100)/100}});
$('splus').onclick=()=>send({cmd:'grade',cfg:{slopePct:Math.round(((cfg.slopePct||0)+0.25)*100)/100}});
$('dval').onclick=()=>{if(is3D()){const v=prompt('Grade elevation at the grade point (m):',live.telev!==undefined?live.telev.toFixed(3):'');if(v!==null&&!isNaN(parseFloat(v)))send({cmd:'targetElev',elev:parseFloat(v)});return}const v=prompt('Grade depth below benchmark ('+U[units].s.trim()+'):',((cfg.depth||0)*U[units].f).toFixed(U[units].d));if(v!==null&&!isNaN(parseFloat(v)))send({cmd:'grade',cfg:{depth:parseFloat(v)/U[units].f}})};
$('sval').onclick=()=>{const v=prompt('Slope % (+ rises going away from machine):',cfg.slopePct||0);if(v!==null&&!isNaN(parseFloat(v)))send({cmd:'grade',cfg:{slopePct:parseFloat(v)}})};
$('bbench').onclick=()=>{if(confirm(is3D()?'Set the 3D grade point at the bucket tip? (grade = this elevation minus depth)':'Bucket on the benchmark? Set bench here.'))send({cmd:'bench'})};
$('bhold').onclick=()=>send({cmd:live.hold?'resume':'hold'});
$('bclear').onclick=()=>{if(confirm('Clear benchmark?'))send({cmd:'clearBench'})};
$('brst').onclick=()=>{if(confirm('Restart controller?'))send({cmd:'restart'})};
$('fwload').onclick=()=>{const f=$('fwfile').files[0];if(!f)return toast('Pick the node firmware .bin first',false);
  const fd=new FormData();fd.append('bin',f,f.name);$('fwimg').textContent='Uploading '+f.name+'...';
  fetch('/fwnode',{method:'POST',body:fd}).then(r=>r.json()).then(j=>toast(j.msg,j.ok)).catch(()=>toast('Upload failed',false))};
$('fwall').onclick=()=>{if(confirm('Update every node on the CAN bus? Readings stop while each node updates.'))send({cmd:'fwStart',role:'all'})};
$('fwstop').onclick=()=>send({cmd:'fwAbort'});
function fwUp(r){if(confirm('Update the '+r+' node? Its readings stop for about a minute.'))send({cmd:'fwStart',role:r})}
function fwRender(S){
  const F=live.fw||{},R=F.res||{};
  $('fwimg').textContent=F.upl?'Uploading...':(F.img?'Loaded: '+F.img:'No node firmware loaded');
  const roles=[...new Set([...Object.keys(S).filter(k=>S[k].link=='CAN'),...Object.keys(R)])];
  $('fwtab').tBodies[0].innerHTML=roles.map(k=>{const s=S[k]||{};let st=R[k]||'';
    if(F.role==k)st=`${F.msg} ${F.pct}%`+(F.n?' (node '+F.n+')':'');
    return `<tr><td>${k}</td><td>${s.fw?'v'+s.fw:(s.link?'v3 or older':'')}</td><td>${st}</td><td><button class="sm" onclick="fwUp('${k}')"${F.role||!F.img?' disabled':''}>Update</button></td></tr>`}).join('')||'<tr><td class="lbl">No CAN nodes heard</td></tr>';
}
$('save').onclick=()=>send({cmd:'setConfig',cfg:readForms()});
$('tab').onclick=()=>{const s=$('setup').classList.toggle('on');$('dig').classList.toggle('on',!s);$('tab').textContent=s?'Dig':'Setup';if(s)buildForms()};
$('units').onclick=()=>{const k=Object.keys(U);units=k[(k.indexOf(units)+1)%k.length];localStorage.units=units;$('units').textContent=units;updGradeBtns();if($('setup').classList.contains('on'))buildForms();render()};
$('units').textContent=units;
$('snd').onclick=()=>{sound=!sound;$('snd').textContent=sound?'Sound on':'Sound off';if(sound)initAudio()};

const BAR=11;for(let i=0;i<BAR;i++)$('bar').appendChild(document.createElement('div'));
function render(){
  const L=live;
  $('err').textContent=L.ok?'':(L.err||'');
  const m3=L.mode=='3D';
  $('benchlbl').textContent=m3?(L.bench?'Grade point set':'No grade point'):(L.bench?(L.hold?'TRANSFER HELD':'Bench set'):'No benchmark');
  $('bhold').textContent=L.hold?'RESUME':'HOLD';$('bhold').style.visibility=(L.mode=='2D')?'visible':'hidden';
  $('bbench').textContent=m3?'SET GRADE PT':'BENCH';
  if(L.bkt!==undefined)chip('cbkt',L.bkt,L.bktAsk?'y':'');
  if(L.bktAsk&&!bkAsk)openBk(true);
  if(!L.bktAsk&&bkAsk&&$('bkttl').textContent.startsWith('Tilt'))$('bkdlg').classList.remove('on');
  bkAsk=!!L.bktAsk;
  chip('cmode',L.mode||'--',L.mode=='3D'?'g':L.mode=='2D HOLD'?'y':L.mode=='2D'?'':'r');
  const G=L.gnss;
  if(G){const q=G.q,nm={0:'NO FIX',1:'GPS',2:'DGPS',4:'RTK FIX',5:'RTK FLOAT'}[q]||'NO GNSS';
    chip('cgnss',(G.q!==undefined?nm+' '+G.sv+'sv':'GNSS: '+G.st),q==4?'g':q==5?'y':'r');
    const N=L.ntrip||{};chip('cntrip','NTRIP '+(N.st=='receiving'&&N.age<5000?'OK':N.st||'off'),N.st=='receiving'&&N.age<5000?'g':N.st=='off'?'':'y');
    const H=L.hdg||{};chip('chdg',H.ok?('HDG '+Math.round(H.az)+'\u00b0'+(H.st==2?' (gyro)':'')):('HDG swing '+(H.arc||0)+'/70\u00b0'),H.ok?(H.st==2?'y':'g'):'');
  }else['cgnss','cntrip','chdg'].forEach(i=>$(i).style.display='none');
  $('warn').textContent=L.approx?'No heading: slope uses machine position - swing 90\u00b0':(L.mode=='2D HOLD'?'RTK lost - holding grade in 2D, don\'t track':'');
  $('rellbl').textContent=m3?'Tip elevation':'Height vs bench';
  updGradeBtns();
  const big=$('big');
  let col='var(--panel)',arrow='',lab='NO BENCH',dv='--';
  if(L.ok&&L.delta!==undefined){
    dv=fmt(Math.abs(L.delta));
    if(L.state>0){col='#5a1612';arrow='&#9660;';lab='ABOVE GRADE'}
    else if(L.state<0){col='#10325a';arrow='&#9650;';lab='BELOW GRADE'}
    else{col='#0f4a2a';arrow='&#9679;';lab='ON GRADE'}
  }else if(L.ok&&m3&&L.elev!==undefined){dv=L.elev.toFixed(3);lab='ELEVATION (no grade pt)'}
  else if(L.ok&&L.mode=='NO FIX'){lab='WAITING FOR RTK'}
  else if(L.ok){dv=fmt(L.h);lab='HEIGHT (no bench)'}
  big.style.background=col;$('arrow').innerHTML=arrow;$('delta').textContent=dv;$('dlab').textContent=lab;
  $('sub').textContent=!L.ok?'':(m3&&L.elev!==undefined?('tip '+L.elev.toFixed(3)+(L.telev!==undefined?'  grade '+L.telev.toFixed(3):'  (no grade point)')):(L.target!==undefined?'target '+fmt(L.target,1)+' vs bench':''));
  if(L.ok&&L.ld!==undefined){$('lcorner').textContent='L '+fmt(L.ld,1);$('rcorner').textContent='R '+fmt(L.rd,1)}
  else{$('lcorner').textContent='L --';$('rcorner').textContent='R --'}
  $('tiltv').textContent=L.tilt!==undefined?('tilt '+L.tilt.toFixed(1)+'°'+(L.tiltOk?'':' (hold)')):'';
  $('rel').textContent=m3?(L.elev!==undefined?L.elev.toFixed(3)+' m':'--'):(L.ok&&L.rel!==undefined?fmt(L.rel,1):'--');
  $('reach').textContent=L.ok?fmt(L.reach):'--';
  $('pr').textContent=L.ok?(L.pitch.toFixed(1)+'° / '+L.roll.toFixed(1)+'°'):'--';
  $('edge').textContent=L.ok&&L.edge!==undefined?L.edge.toFixed(1)+'%':'--';
  // light bar: centre = on grade, top = above
  const bars=$('bar').children,tol=cfg.tolerance||0.015;
  let idx=-1;if(L.ok&&L.delta!==undefined){idx=Math.round((BAR-1)/2-L.delta/tol/1.5);idx=Math.max(0,Math.min(BAR-1,idx))}
  for(let i=0;i<BAR;i++){const c=i<(BAR-1)/2?'var(--up)':i>(BAR-1)/2?'var(--down)':'var(--on)';bars[i].style.background=i==idx?c:'#222'}
  draw();sens();beepState();
}
function chip(id,t,c){const e=$(id);e.style.display='';e.textContent=t;e.className='chip'+(c?' '+c:'')}
function sens(){
  if(!$('setup').classList.contains('on'))return;
  const S=live.sens||{},tb=$('senstab').tBodies[0];
  tb.innerHTML=Object.keys(S).map(k=>{const s=S[k];const st=s.age>600?'<span style="color:var(--up)">LOST</span>':(s.ok?(s.still?'still':'moving'):'<span style="color:var(--up)">FAULT</span>');
    return `<tr><td>${k}</td><td>${s.link||''}</td><td>${st}</td><td>${s.hz.toFixed(0)} Hz</td><td>${s.lost}</td><td>${s.batt!==undefined?s.batt+' V':''}</td><td>${s.temp!==undefined?s.temp+' C':''}</td><td>${s.fw?'v'+s.fw:''}</td><td>${s.up.map(v=>v.toFixed(3)).join(', ')}</td></tr>`}).join('');
  fwRender(S);
  const L=live;
  $('canst').textContent=L.can?`CAN bus: ${L.can.st}, ${L.can.rx} frames, bus-off ${L.can.boff}x`:'';
  const G=L.gnss,N=L.ntrip||{},H=L.hdg||{};
  $('gnsstab').innerHTML=G?[
    ['Receiver',G.st+(G.baud?' @ '+G.baud+' baud':'')],
    ['Fix',G.q!==undefined?(({0:'none',1:'GPS',2:'DGPS',4:'RTK fixed',5:'RTK float'})[G.q]+', '+G.sv+' sats, H '+(G.hacc*100).toFixed(1)+' cm, V '+(G.vacc*100).toFixed(1)+' cm'):'--'],
    ['Hotspot WiFi',L.wifi?'connected':'not connected'],
    ['NTRIP',(N.st||'off')+(N.kb!==undefined?', '+N.kb+' kB':'')+(N.age!==undefined?', last data '+(N.age/1000).toFixed(1)+' s ago':'')],
    ['Heading',H.ok?(Math.round(H.az)+'\u00b0 '+(H.st==1?'(locked on swing centre)':'(gyro only - swing to re-lock)')):('learning: swing '+(H.arc||0)+' of 70\u00b0'+(H.gyro?'':' (no cab gyro - slower)'))+(H.gyro?(H.gsrc==2?' \u00b7 gyro: controller IMU':' \u00b7 gyro: cab node'):'')],
    ['Mode',L.mode||'--']
  ].map(r=>`<tr><td>${r[0]}</td><td>${r[1]}</td></tr>`).join(''):'<tr><td>GNSS disabled</td></tr>';
  if(L.ok){$('angles').textContent=`boom ${L.boom.toFixed(2)}°  stick ${L.stick.toFixed(2)}°  bucket ${L.bucket.toFixed(2)}°`+(cfg.bucketMode==1?`  guide ${L.guide.toFixed(2)}°`:'')+`  lean ${L.lean.toFixed(2)}°  pitch ${L.pitch.toFixed(2)}°  roll ${L.roll.toFixed(2)}°`+(L.tilt!==undefined?`  tilt ${L.tilt.toFixed(2)}°`:'')+(L.swing!==undefined?`  swing ${L.swing.toFixed(1)}°`:'')+`  tip height ${fmt(L.h)}`;
    ['boom','stick','bucket','guide'].forEach(k=>{const e=$('cnow_'+k);if(e)e.textContent='now: '+(L[k]!==undefined?L[k].toFixed(2)+'°':'--')});}
  else $('angles').textContent=L.err||'';
}

// ---------- side view ----------
const cv=$('cv'),cx=cv.getContext('2d');
function draw(){
  const r=cv.getBoundingClientRect(),dpr=window.devicePixelRatio||1;
  if(cv.width!=Math.round(r.width*dpr)||cv.height!=Math.round(r.height*dpr)){cv.width=Math.round(r.width*dpr);cv.height=Math.round(r.height*dpr)}
  const W=cv.width,H=cv.height;cx.clearRect(0,0,W,H);
  const x0=-1.6,x1=6.2,z0=-3.6,z1=3.4,s=Math.min(W/(x1-x0),H/(z1-z0));
  const ox=(W-(x1-x0)*s)/2-x0*s,oz=(H-(z1-z0)*s)/2+z1*s;
  const P=(x,z)=>[ox+x*s,oz-z*s];
  cx.lineWidth=1*dpr;cx.strokeStyle='#2a313b';cx.fillStyle='#8b95a3';cx.font=(12*dpr)+'px system-ui';
  for(let z=-3;z<=3;z++){const a=P(x0,z),b=P(x1,z);cx.beginPath();cx.moveTo(a[0],a[1]);cx.lineTo(b[0],b[1]);cx.stroke()}
  // ground under tracks
  cx.strokeStyle='#6b5a3a';cx.lineWidth=2*dpr;let a=P(x0,0),b=P(x1,0);cx.beginPath();cx.moveTo(a[0],a[1]);cx.lineTo(b[0],b[1]);cx.stroke();
  // machine body
  cx.fillStyle='#2a3340';let t=P(-1.1,0.45);cx.fillRect(t[0],t[1],2.2*s,0.45*s);
  cx.fillStyle='#1f8a8f';t=P(-0.9,1.0);cx.fillRect(t[0],t[1],1.4*s,0.5*s);
  cx.fillStyle='#2b3a46';t=P(-0.6,2.3);cx.fillRect(t[0],t[1],0.9*s,1.3*s);
  const L=live;
  // target grade line
  if(L.ok&&L.tz!==undefined&&L.pts){
    const tx=L.pts[4][0],tz=x=>L.tz+(L.ts||0)/100*(x-tx);
    cx.strokeStyle='#2ee87a';cx.lineWidth=3*dpr;cx.setLineDash([10*dpr,6*dpr]);
    a=P(0.5,tz(0.5));b=P(x1,tz(x1));cx.beginPath();cx.moveTo(a[0],a[1]);cx.lineTo(b[0],b[1]);cx.stroke();cx.setLineDash([]);
  }
  if(!L.ok||!L.pts)return;
  const pts=L.pts.slice(1).map(p=>P(p[0],p[1]));
  cx.lineCap='round';
  const w=[14,11,6];const c=['#1f9aa0','#1f9aa0','#c9d1d9'];
  for(let i=0;i<pts.length-1;i++){cx.strokeStyle=c[i];cx.lineWidth=w[i]*dpr;cx.beginPath();cx.moveTo(pts[i][0],pts[i][1]);cx.lineTo(pts[i+1][0],pts[i+1][1]);cx.stroke()}
  cx.fillStyle='#e8ecf1';pts.slice(0,3).forEach(p=>{cx.beginPath();cx.arc(p[0],p[1],4*dpr,0,7);cx.fill()});
  const tp=pts[pts.length-1];cx.fillStyle=L.state>0?'#ff5a4e':L.state<0?'#3aa0ff':'#2ee87a';cx.beginPath();cx.arc(tp[0],tp[1],7*dpr,0,7);cx.fill();
}
window.addEventListener('resize',draw);

// ---------- audio (like a laser receiver) ----------
let ac,osc,gain,nextBeep=0;
function initAudio(){if(ac)return;ac=new (window.AudioContext||window.webkitAudioContext)();osc=ac.createOscillator();gain=ac.createGain();gain.gain.value=0;osc.connect(gain).connect(ac.destination);osc.start()}
function beepState(){
  if(!sound||!ac||!live.ok||live.delta===undefined){if(gain)gain.gain.value=0;return}
  const now=ac.currentTime,d=live.delta,tol=cfg.tolerance||0.015;
  if(live.state==0){osc.frequency.value=900;gain.gain.setTargetAtTime(0.15,now,0.01);return}
  if(now<nextBeep)return;
  const far=Math.min(Math.abs(d)/(tol*10),1),per=0.12+far*0.5;
  osc.frequency.value=d>0?1300:500;
  gain.gain.cancelScheduledValues(now);gain.gain.setValueAtTime(0.25,now);gain.gain.setValueAtTime(0,now+per*0.45);
  nextBeep=now+per;
}
connect();
</script></body></html>)rawliteral";
