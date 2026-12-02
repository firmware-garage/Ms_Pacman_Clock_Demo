// The control page, served from flash. Plain HTML/JS, no external files, so it
// works on the AP with no internet.
#pragma once
#include <pgmspace.h>

static const char INDEX_HTML[] PROGMEM = R"HTML(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Ms. Pac-Man screen test</title>
<style>
body{font-family:system-ui,sans-serif;background:#111;color:#eee;margin:0;padding:12px;max-width:640px}
h1{font-size:1.2em;color:#ffd600;margin:4px 0 10px}
h2{font-size:.95em;color:#aaa;margin:16px 0 6px;text-transform:uppercase;letter-spacing:.05em}
#scenes{display:grid;grid-template-columns:1fr 1fr;gap:6px}
.sh{grid-column:1/-1;font-size:.85em;opacity:.7;margin-top:6px}
button{background:#222;color:#eee;border:1px solid #444;border-radius:6px;padding:10px 8px;font-size:.95em;text-align:left}
button:active{background:#333}
button.on{border-color:#ffd600;background:#2a2600}
.row{display:flex;gap:6px;flex-wrap:wrap;align-items:center;margin:6px 0}
.row button{text-align:center;min-width:64px}
.n{color:#ffd600;font-weight:bold;margin-right:4px}
.s{color:#888;font-size:.85em}
input[type=range]{flex:1;min-width:160px}
label{display:flex;gap:6px;align-items:center}
#bar{height:6px;background:#333;border-radius:3px;overflow:hidden}
#fill{height:100%;background:#ffd600;width:0}
#stat{font-family:monospace;font-size:.8em;color:#9a9;white-space:pre-wrap}
.warn{color:#f88}
</style></head><body>
<h1>Ms. Pac-Man screen test</h1>
<div id="now">loading...</div>
<div id="bar"><div id="fill"></div></div>
<div class="row">
 <button onclick="cmd('step',-1)">&#9664;&#9664; frame</button>
 <button id="pp" onclick="cmd('toggle')">Pause</button>
 <button onclick="cmd('step',1)">frame &#9654;&#9654;</button>
 <button onclick="cmd('restart')">Restart</button>
</div>
<div class="row">
 <label><input type="checkbox" id="loop" onchange="cmd('loop',this.checked?1:0)">Loop scene</label>
 <label><input type="checkbox" id="cycle" onchange="cmd('cycle',this.checked?1:0)">Cycle all <span id="nsc"></span></label>
 <label><input type="checkbox" id="corner" onchange="cmd('corner',this.checked?1:0)">Corner clock</label>
</div>
<h2>Scenes</h2>
<div id="scenes"></div>
<h2>Brightness <span id="bv" class="s"></span></h2>
<div class="row"><input type="range" id="bright" min="0" max="255" oninput="bv.textContent=this.value" onchange="cmd('bright',this.value)"></div>
<h2>Speed <span id="sv" class="s"></span></h2>
<div class="row">
 <button onclick="cmd('speed',25)">25%</button><button onclick="cmd('speed',50)">50%</button>
 <button onclick="cmd('speed',100)">100%</button><button onclick="cmd('speed',200)">200%</button>
</div>
<h2>Corner clock text</h2>
<div class="row"><input id="ct" size="6" maxlength="5" placeholder="10:30"><button onclick="cmd('ctime',ct.value)">Set</button>
 <span class="s">try a five-character time like 12:58 to see the full width</span></div>
<h2>Panel test patterns</h2>
<div class="row" id="pats"></div>
<p class="s">Picking a scene leaves pattern mode. White at full brightness draws the most current: check the supply.</p>
<h2>Status</h2>
<div id="stat"></div>
<script>
const $=id=>document.getElementById(id);let S=[],busy=0;
function cmd(c,v){busy=2;return fetch('/api/cmd?c='+c+(v!==undefined?'&v='+encodeURIComponent(v):'')).then(()=>setTimeout(poll,60))}
function ms(t){return (t/1000).toFixed(2)+' s'}
fetch('/api/scenes').then(r=>r.json()).then(j=>{S=j;
 $('nsc').textContent=j.length;
 const K={boot:'7:45 boot',finale:'4:00 finale',font:'static pages'};
 $('scenes').innerHTML=j.map((s,i)=>(s.kind!='gag'&&(i==0||j[i-1].kind=='gag')?'<div class="sh">Clock screens</div>':'')+`<button id="sc${i}" onclick="cmd('select',${i})"><span class="n">${i+1}</span>${s.title}<br><span class="s">${ms(s.ms)}${K[s.kind]?' &middot; '+K[s.kind]:(s.corner?'':' &middot; full screen')}</span></button>`).join('');
 poll();setInterval(poll,400)});
$('pats').innerHTML=['red','green','blue','white','grid','rows','palette'].map(p=>`<button onclick="cmd('pattern','${p}')">${p}</button>`).join('');
function poll(){fetch('/api/state').then(r=>r.json()).then(s=>{
 const sc=S[s.scene]||{title:'?'};
 $('now').innerHTML=s.pattern!='none'?`Pattern: <b>${s.pattern}</b>`:
  `<span class="n">${s.scene+1}</span><b>${sc.title}</b> <span class="s">frame ${s.frame+1}/${s.frames} &middot; hold ${s.hold} ms &middot; ${ms(s.elapsed)} / ${ms(s.total)}</span>`;
 $('fill').style.width=(100*s.elapsed/s.total)+'%';
 $('pp').textContent=s.playing?'Pause':'Play';
 S.forEach((_,i)=>$('sc'+i).classList.toggle('on',i==s.scene&&s.pattern=='none'));
 if(busy>0){busy--}else{
  $('loop').checked=s.loop;$('cycle').checked=s.cycle;$('corner').checked=s.corner;
  $('bright').max=s.brightMax;if(document.activeElement!=$('bright')){$('bright').value=s.bright;$('bv').textContent=s.bright}}
 $('sv').textContent=s.speed+'%';
 $('stat').innerHTML=`draw+flip ${s.drawUs} us   worst loop gap <span class="${s.maxLate>20?'warn':''}">${s.maxLate} ms</span>   frames drawn ${s.drawn}\n`+
  `wifi ${s.rssi?s.rssi+' dBm':'AP mode'}   heap ${(s.heap/1024)|0} KB   psram ${(s.psram/1024)|0} KB   up ${s.uptime} s   v${s.ver}`;
}).catch(()=>{$('now').innerHTML='<span class="warn">no reply from the S3</span>'})}
</script></body></html>)HTML";
