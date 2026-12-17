(() => {
'use strict';
const nativeFetch=window.fetch.bind(window),key='slideguitar-automatic-session';
let token='',state={setup:false,paired:false,owns_control:false,occupied:false};
let connected=false,polling=false,claiming=null,generation=0,render=()=>{};
try{token=sessionStorage.getItem(key)||'';}catch{}
const headers=extra=>({'X-Setup-Request':'1',...(token?{'X-Control-Token':token}:{}),...extra});
async function api(path,method='GET') {
 const abort=new AbortController(),timer=setTimeout(()=>abort.abort(),1500);
 try{const r=await nativeFetch(path,{method,headers:headers(),cache:'no-store',signal:abort.signal});const body=await r.json();if(!r.ok)throw Error(body.error||'Connection unavailable');return body;}finally{clearTimeout(timer);}
}
function disarm(){
 for(const id of ['enable-motor','tune-enable','enable-servo-test','music-enable']){
  const control=document.getElementById(id);if(control?.checked){control.checked=false;control.dispatchEvent(new Event('change'));}
 }
}
async function ensureControl(){
 if(state.owns_control)return;
 if(claiming)return claiming;
 const current=generation;
 claiming=(async()=>{
  if(!connected||document.hidden)throw Error('Control connection unavailable.');
  if(state.occupied)throw Error('Another page is using the controls. Stop motion to switch operators.');
  if(!state.paired){const session=await api('/access/session','POST');token=session.token;try{sessionStorage.setItem(key,token);}catch{}}
  if(current!==generation||document.hidden)throw Error('Action cancelled.');
  const claimed=await api('/access/claim','POST');
  if(current!==generation||document.hidden){if(claimed.owns_control)await api('/access/release','POST');throw Error('Action cancelled.');}
  state=claimed;render();
 })();
 try{await claiming;}finally{claiming=null;}
}
async function waitForRailCooldown(current,signal){
 for(let attempt=0;attempt<16;attempt++){
  if(current!==generation||signal?.aborted||document.hidden)throw Error('Action cancelled.');
  const response=await nativeFetch('/motor/state',{headers:headers(),cache:'no-store',signal});
  if(!response.ok)throw Error('Could not check rail readiness.');
  const rail=await response.json();
  if(!Number.isFinite(rail.cooldown_ms)||rail.cooldown_ms<0)throw Error('Invalid rail readiness response.');
  if(current!==generation||signal?.aborted||document.hidden)throw Error('Action cancelled.');
  if(rail.cooldown_ms===0)return;
  if(attempt===15)throw Error('Rail cooldown did not finish. Try again.');
  await new Promise(resolve=>setTimeout(resolve,Math.min(100,rail.cooldown_ms)));
 }
}
window.fetch=async(input,options={})=>{
 const url=new URL(typeof input==='string'?input:input.url,location.href),method=(options.method||'GET').toUpperCase();
 if(url.origin!==location.origin)return new Response('Use this device origin.',{status:403});
 const mutation=method!=='GET'&&!url.pathname.startsWith('/access/'),current=generation;
 if(mutation){
  // Background events from an observer must not interrupt the person operating.
  if(url.pathname==='/motor/stop'&&!state.owns_control)return new Response('OK');
  if(url.pathname!=='/motor/stop'){
   await ensureControl();
   if(url.pathname==='/motor/arm')await waitForRailCooldown(current,options.signal);
   if(current!==generation||options.signal?.aborted||document.hidden){
    leave();throw Error('Action cancelled.');
   }
  }
 }
 const h=new Headers(options.headers||{});if(token)h.set('X-Control-Token',token);
 const response=await nativeFetch(input,{...options,headers:h});
 if(mutation&&url.pathname==='/motor/stop'){++generation;state.owns_control=false;state.occupied=false;render();}
 return response;
};
function leave(){
 ++generation;
 if(state.owns_control)nativeFetch('/access/release',{method:'POST',headers:headers(),keepalive:true}).catch(()=>{});
 state.owns_control=false;disarm();render();
}
document.addEventListener('DOMContentLoaded',()=>{
 const el=id=>document.getElementById(id),status=el('access-status');
 render=()=>{
  const occupied=state.occupied&&!state.owns_control;
  el('control-surface').disabled=!connected||occupied;
  status.hidden=connected&&!occupied;
  status.textContent=!connected?'Connection unavailable. Reconnect to the ESP32.':occupied?'Another page is using the controls. Stop all motion to switch operators.':'';
  el('stop').disabled=false;
  if(!connected||occupied)disarm();
  const updates=el('settings')?.closest('details');if(updates)updates.hidden=!state.setup;
 };
 async function poll(){
  if(polling||document.hidden||claiming)return;polling=true;const current=generation;
  try{
   if(state.owns_control)await api('/access/keepalive','POST');
   const updated=await api('/access/state');if(current!==generation)return;
   const lost=state.owns_control&&!updated.owns_control;state=updated;connected=true;
   if(!state.paired){token='';try{sessionStorage.removeItem(key);}catch{}}
   if(lost){window.notePlaybackStop?.('The control session expired.');disarm();}
  }catch(error){if(current!==generation)return;window.notePlaybackStop?.('Control session check failed. '+error.message);connected=false;state.owns_control=false;disarm();}
  finally{polling=false;render();}
 }
 // Explicit Stop always works, including for observers and before any session.
 el('stop').addEventListener('click',()=>{
  ++generation;state.owns_control=false;state.occupied=false;disarm();render();
  nativeFetch('/motor/stop',{method:'POST',headers:headers(),keepalive:true}).catch(()=>{});
 },true);
 window.addEventListener('pagehide',leave);window.addEventListener('blur',leave);
 document.addEventListener('visibilitychange',()=>{if(document.hidden)leave();else poll();});
 render();poll();setInterval(poll,500);
});
})();
