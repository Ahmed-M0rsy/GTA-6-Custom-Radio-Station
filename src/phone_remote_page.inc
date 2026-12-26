// The page the phone shows (phone_remote.cpp). One string without outside files: the phone may have no internet.
// Keep it under 16 KB: MSVC takes no longer string literal.
static const char kPhonePage[] = R"PAGE(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#160c22">
<meta name="mobile-web-app-capable" content="yes">
<title>Custom Radio</title>
<link rel="icon" href="data:,">
<style>
:root{color-scheme:dark;--bg:#160c22;--card:#24163a;--line:#3d2a5c;--text:#fbf5ff;--dim:#b9a6d3;--hot:#ff5fa2;--sun:#ffb05c}
*{box-sizing:border-box;margin:0}
[hidden]{display:none!important}
body{min-height:100dvh;background:radial-gradient(120% 60% at 50% 0,#4a1f58,var(--bg) 70%) no-repeat var(--bg);color:var(--text);
font:16px/1.4 system-ui,sans-serif;display:flex;justify-content:center;-webkit-tap-highlight-color:transparent}
main{width:100%;max-width:440px;display:flex;flex-direction:column;gap:22px;
padding:max(20px,env(safe-area-inset-top)) 20px max(24px,env(safe-area-inset-bottom))}
button,input{font:inherit;color:inherit}
button{background:none;border:0;cursor:pointer;touch-action:manipulation}
button:focus-visible,input:focus-visible{outline:3px solid var(--sun);outline-offset:3px}
button:active{transform:scale(.95)}
svg{width:1em;height:1em;fill:currentColor;display:block}
#station{color:var(--sun);font-weight:700;overflow-wrap:anywhere}
#title{font-size:clamp(26px,8vw,36px);line-height:1.15;font-weight:800;overflow-wrap:anywhere;text-wrap:balance;
display:-webkit-box;-webkit-box-orient:vertical;-webkit-line-clamp:4;overflow:hidden}
#artist{color:var(--dim);font-size:18px;margin-top:6px;overflow-wrap:anywhere}
#song{min-height:150px;display:flex;flex-direction:column;justify-content:flex-end}
#msg{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:12px 14px}
input[type=range]{-webkit-appearance:none;appearance:none;width:100%;height:36px;background:none;cursor:pointer;touch-action:pan-y;--v:0%}
input[type=range]::-webkit-slider-runnable-track{height:6px;border-radius:3px;background:linear-gradient(90deg,var(--hot) var(--v),var(--line) var(--v))}
input[type=range]::-moz-range-track{height:6px;border-radius:3px;background:linear-gradient(90deg,var(--hot) var(--v),var(--line) var(--v))}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:22px;height:22px;margin-top:-8px;border-radius:50%;background:var(--text)}
input[type=range]::-moz-range-thumb{width:22px;height:22px;border:0;border-radius:50%;background:var(--text)}
.times{display:flex;justify-content:space-between;color:var(--dim);font-size:14px;font-variant-numeric:tabular-nums}
.keys{display:flex;align-items:center;justify-content:space-between}
.keys button{width:56px;height:56px;border-radius:50%;display:grid;place-items:center;font-size:30px}
.keys .small{font-size:22px;color:var(--dim)}
.keys .small[aria-pressed=true]{color:var(--hot);background:var(--card)}
#pause{width:80px;height:80px;font-size:38px;background:linear-gradient(145deg,var(--sun),var(--hot));color:#2a0a24}
.vol{display:flex;align-items:center;gap:14px;font-size:22px;color:var(--dim)}
#vol-n{font-size:16px;min-width:3ch;text-align:right;font-variant-numeric:tabular-nums}
h2{font-size:15px;font-weight:600;color:var(--dim);margin-bottom:10px}
#sources{display:flex;flex-direction:column;gap:8px}
#sources button{min-height:48px;padding:10px 16px;text-align:start;border-radius:12px;background:var(--card);border:1px solid var(--line);overflow-wrap:anywhere}
#sources button[aria-pressed=true]{border-color:var(--hot);box-shadow:inset 4px 0 var(--hot);font-weight:700}
:disabled{opacity:.4;cursor:default}
form{display:flex;flex-direction:column;gap:16px;margin-top:12vh}
form h1{font-size:32px;line-height:1.15}
form p{color:var(--dim)}
#pin{height:60px;border-radius:12px;border:1px solid var(--line);background:var(--card);text-align:center;font-size:28px;letter-spacing:.25em}
form button{height:56px;border-radius:12px;font-weight:700;background:linear-gradient(145deg,var(--sun),var(--hot));color:#2a0a24}
#wrong{color:var(--sun);min-height:1.4em}
</style>
</head>
<body>
<main>
<form id="login" hidden>
<h1>Custom Radio</h1>
<p>Type the PIN from the game: Pause, Custom Radio Settings, Controls, Phone remote.</p>
<input id="pin" inputmode="numeric" autocomplete="off" maxlength="12" aria-label="PIN">
<button>Connect</button>
<p id="wrong" role="alert"></p>
</form>
<div id="radio" hidden style="display:contents">
<p id="msg" role="status" hidden></p>
<section id="song"><p id="station" dir="auto"></p><h1 id="title" dir="auto"></h1><p id="artist" dir="auto"></p></section>
<div id="seekbox"><input id="seek" type="range" min="0" max="1" step="1" value="0" aria-label="Place in the song">
<div class="times"><span id="pos"></span><span id="len"></span></div></div>
<div class="keys">
<button id="shuffle" class="small" aria-label="Shuffle" aria-pressed="false"><svg viewBox="0 0 24 24"><path d="M17 3l4 4-4 4V8h-2.2l-2.6 3.3-1.3-1.6L13.900 6H17zM3 6h4.500l8.300 10H17v-3l4 4-4 4v-3h-2.200L6.500 8H3zm5.900 6.700l1.300 1.600L7.500 18H3v-2h3.500z"/></svg></button>
<button id="prev" aria-label="Previous song"><svg viewBox="0 0 24 24"><path d="M6 5h2.500v14H6zM20 5v14l-10.500-7z"/></svg></button>
<button id="pause" aria-label="Pause"><svg viewBox="0 0 24 24"><path id="pp" d=""/></svg></button>
<button id="next" aria-label="Next song"><svg viewBox="0 0 24 24"><path d="M15.500 5H18v14h-2.500zM4 5l10.500 7L4 19z"/></svg></button>
<button id="repeat" class="small" aria-label="Repeat this song" aria-pressed="false"><svg viewBox="0 0 24 24"><path d="M7 7h9v3l4-4-4-4v3H5v6h2zm10 10H8v-3l-4 4 4 4v-3h11v-6h-2z"/></svg></button>
</div>
<div class="vol"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M4 9v6h4l5 5V4L8 9zm12-1.500v9a5 5 0 0 0 0-9z"/></svg>
<input id="vol" type="range" min="0" max="100" value="0" aria-label="Volume"><span id="vol-n"></span></div>
<section id="srcbox"><h2>Music sources</h2><div id="sources"></div></section>
</div>
</main>
<script>
'use strict';
const $=id=>document.getElementById(id);
const store={get(k){try{return localStorage.getItem(k)||''}catch{return ''}},set(k,v){try{localStorage.setItem(k,v)}catch{}}};
let token=store.get('radio-token'),state=null,at=0,timer=0,busy=false,listed='';
const held={seek:0,vol:0};
async function call(path,body){
  const stop=new AbortController(),t=setTimeout(()=>stop.abort(),4000);
  try{return await fetch(path,{method:body?'POST':'GET',headers:{'X-Radio-Token':token},body:body&&JSON.stringify(body),signal:stop.signal,cache:'no-store'})}
  finally{clearTimeout(t)}
}
async function login(pin){
  const r=await call('/api/login',{pin});
  if(r.status===200){token=(await r.json()).token;store.set('radio-token',token);store.set('radio-pin',pin);return ''}
  if(r.status===429)return 'Too many wrong PINs. Try again in '+(await r.json()).wait+' seconds.';
  if(r.status===401)store.set('radio-pin','');
  return 'That PIN is not right.';
}
function show(id){$('login').hidden=id!=='login';$('radio').hidden=id!=='radio'}
function ask(why){clearTimeout(timer);show('login');$('wrong').textContent=why||'';$('pin').focus()}
async function poll(){
  clearTimeout(timer);
  if(busy)return;
  busy=true;
  let wait=1000;
  try{
    let r=await call('/api/state');
    if(r.status===401){  // the game was restarted: connect again with the PIN from before
      const pin=store.get('radio-pin'),why=pin?await login(pin):' ';
      if(why){ask(why.trim());return}
      r=await call('/api/state');
    }
    if(!r.ok)throw 0;
    state=await r.json();at=performance.now();draw();
  }catch{
    wait=3000;show('radio');off("Can't reach the game. Is it running, and is this phone on the same network?");
  }finally{busy=false}
  if(!document.hidden&&$('login').hidden)timer=setTimeout(poll,wait);
}
async function send(what,value){
  if(!state)return;
  try{const r=await call('/api/do',{do:what,value:value||0,station:state.station});if(r.status===401){poll();return}}catch{}
  clearTimeout(timer);timer=setTimeout(poll,200);
}
function off(why){
  $('msg').hidden=!why;$('msg').textContent=why;
  for(const e of document.querySelectorAll('#radio button,#radio input'))e.disabled=!!why;
}
const clock=ms=>{const s=Math.max(0,Math.floor(ms/1000)),h=Math.floor(s/3600);
  return (h?h+':'+String(Math.floor(s/60)%60).padStart(2,'0'):Math.floor(s/60))+':'+String(s%60).padStart(2,'0')};
const fill=e=>e.style.setProperty('--v',100*e.value/(e.max||1)+'%');
function place(){
  if(!state||!state.len||held.seek>performance.now())return;
  const run=state.running&&state.here&&!state.paused?Math.min(performance.now()-at,5000):0;
  const p=Math.min(state.len,state.pos+run);
  $('seek').value=p/1000;fill($('seek'));$('pos').textContent=clock(p);
}
function draw(){
  const s=state;
  show('radio');
  off(!s.running?'The game is paused or loading. The radio waits with it.':'');
  const heard=s.here&&s.running;
  if(s.running&&!s.here){$('msg').hidden=false;$('msg').textContent='Tune to '+(s.name||'Custom')+' in the game to steer its songs.'}
  $('station').textContent=s.name;
  $('title').textContent=s.title||(s.here?'Loading the song':'Not tuned in');
  $('artist').textContent=s.artist;
  for(const id of ['prev','next','pause','repeat'])$(id).disabled=!heard;
  $('seek').disabled=!heard||s.paused;
  $('pp').setAttribute('d',s.paused?'M8 5v14l11-7z':'M6 5h4v14H6zm8 0h4v14h-4z');
  $('pause').setAttribute('aria-label',s.paused?'Play':'Pause');
  $('shuffle').setAttribute('aria-pressed',s.shuffle);
  $('repeat').setAttribute('aria-pressed',s.repeat);
  $('seekbox').hidden=!s.len;
  $('seek').max=Math.max(1,Math.floor(s.len/1000));$('len').textContent=clock(s.len);place();
  if(held.vol<performance.now()){$('vol').value=s.volume;$('vol-n').textContent=s.volume;fill($('vol'))}
  $('srcbox').hidden=s.sources.length<2;
  const key=JSON.stringify([s.station,s.sources]);
  if(key!==listed){
    listed=key;
    $('sources').replaceChildren(...s.sources.map(([i,name])=>{
      const b=document.createElement('button');
      b.textContent=name;b.dir='auto';b.dataset.i=i;b.onclick=()=>send('source',i);return b}));
  }
  for(const b of $('sources').children){b.setAttribute('aria-pressed',+b.dataset.i===s.source);b.disabled=!heard}
}
$('login').onsubmit=async e=>{
  e.preventDefault();
  const pin=$('pin').value.trim();
  if(!pin)return;
  let why;
  try{why=await login(pin)}catch{why="Can't reach the game."}
  $('wrong').textContent=why;
  if(!why){$('pin').value='';show('radio');poll()}
};
$('prev').onclick=()=>send('prev');
$('next').onclick=()=>send('next');
$('pause').onclick=()=>send('pause',state.paused?0:1);
$('shuffle').onclick=()=>send('shuffle',state.shuffle?0:1);
$('repeat').onclick=()=>send('repeat',state.repeat?0:1);
$('seek').oninput=e=>{held.seek=performance.now()+3000;fill(e.target);$('pos').textContent=clock(e.target.value*1000)};
$('seek').onchange=e=>{held.seek=performance.now()+700;send('seek',+e.target.value)};
let volTimer=0;
$('vol').oninput=e=>{
  held.vol=performance.now()+1500;fill(e.target);$('vol-n').textContent=e.target.value;
  if(!volTimer)volTimer=setTimeout(()=>{volTimer=0;send('volume',+$('vol').value)},120);
};
document.addEventListener('visibilitychange',()=>{if(!document.hidden&&$('login').hidden)poll()});
setInterval(place,250);
poll();
</script>
</body>
</html>
)PAGE";
