const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm');
const source=fs.readFileSync(require('node:path').join(__dirname,'../main/shared_access.js'),'utf8');
const tick=()=>new Promise(r=>setImmediate(r));
async function fixture(setup=false){
 const events={},windowEvents={},elements={},calls=[];let paired=false,owns=false,occupied=false,fail=false,deferred=null;let railCooldown=0,railReads=0,railGate=null;
 const element=id=>elements[id]??={value:'',checked:false,hidden:false,disabled:false,textContent:'',listeners:{},closest:()=>null,addEventListener(name,fn){this.listeners[name]=fn},dispatchEvent(){}};
 const document={hidden:false,getElementById:element,addEventListener:(name,fn)=>events[name]=fn};
 const native=async(path,options={})=>{
  calls.push({path,options});if(fail)throw Error('offline');
  if(path==='/motor/state'){railReads++;if(railGate)await railGate;const value=railCooldown;railCooldown=Math.max(0,railCooldown-100);return Response.json({cooldown_ms:value});}
  if(path==='/motor/arm'&&railCooldown>0)return new Response('Cooldown',{status:409});
  if(path==='/access/session'){paired=true;return Response.json({token:'a'.repeat(32)});}
  if(path==='/access/claim'){if(deferred)await deferred;owns=true;occupied=true;}
  if(path==='/access/release'||path==='/motor/stop'){owns=false;occupied=false;}
  return Response.json({setup,paired,owns_control:owns,occupied});
 };
 let poll;const window={fetch:native,addEventListener:(name,fn)=>windowEvents[name]=fn};
 vm.runInNewContext(source,{window,document,sessionStorage:{getItem:()=>null,setItem(){},removeItem(){}},location:{href:'http://device:8080/',origin:'http://device:8080'},URL,Headers,Response,AbortController,Event,setTimeout,clearTimeout,setInterval:fn=>poll=fn});
 events.DOMContentLoaded();await tick();
 return{window,events,windowEvents,element,calls,poll,document,cooldown:value=>railCooldown=value,reads:()=>railReads,gateRail:promise=>railGate=promise,fail:()=>fail=true,occupied:()=>{occupied=true;owns=false;},defer:()=>new Promise(resolve=>{deferred=new Promise(r=>resolve(r));})};
}
(async()=>{
 const f=await fixture();assert(!f.element('control-surface').disabled);assert(f.element('access-status').hidden);
 assert.equal(f.calls.filter(c=>c.options.method==='POST').length,0,'Opening page does not claim or move hardware');
 await f.window.fetch('/motor/stop',{method:'POST'});f.windowEvents.blur();await tick();
 assert.equal(f.calls.filter(c=>c.options.method==='POST').length,0,'Observer background events never stop operator');
 f.element('stop').listeners.click();await tick();assert.equal(f.calls.at(-1).path,'/motor/stop','Explicit Stop works without session');
 await f.window.fetch('/strum/arm',{method:'POST'});assert.equal(f.calls.at(-1).options.headers.get('X-Control-Token'),'a'.repeat(32));
 assert.equal(f.calls.filter(c=>c.path==='/access/session').length,1);assert.equal(f.calls.filter(c=>c.path==='/access/claim').length,1);
 await f.window.fetch('/strum/position',{method:'POST'});assert.equal(f.calls.filter(c=>c.path==='/access/claim').length,1);
 f.element('stop').listeners.click();await tick();assert.equal(f.calls.at(-1).path,'/motor/stop');
 await f.window.fetch('/strum/arm',{method:'POST'});assert.equal(f.calls.filter(c=>c.path==='/access/claim').length,2,'Next action automatically reacquires after Stop');
 f.fail();await f.poll();assert(f.element('control-surface').disabled,'Connection failure disarms');
 const observer=await fixture();observer.occupied();await observer.poll();assert(observer.element('control-surface').disabled);
 await assert.rejects(observer.window.fetch('/strum/arm',{method:'POST'}),/Another page/);assert(!observer.calls.some(c=>c.path==='/strum/arm'));
 const late=await fixture(),resolve=await late.defer();const claim=late.window.fetch('/strum/arm',{method:'POST'});await tick();late.windowEvents.blur();resolve();await assert.rejects(claim,/cancelled/);
 assert(!late.calls.some(c=>c.path==='/strum/arm'));assert(late.calls.some(c=>c.path==='/access/release'));
 const rail=await fixture();rail.cooldown(500);const armed=await rail.window.fetch('/motor/arm',{method:'POST'});assert(armed.ok);assert.equal(rail.reads(),6);
 assert.equal(rail.calls.filter(c=>c.path==='/motor/arm').length,1,'Wait first; never retry an arming mutation');
 for(const cancel of ['stop','blur','abort']){
  const f=await fixture();f.cooldown(500);let release;f.gateRail(new Promise(r=>release=r));const abort=new AbortController();
  const request=f.window.fetch('/motor/arm',{method:'POST',signal:abort.signal});await tick();
  if(cancel==='stop')f.element('stop').listeners.click();else if(cancel==='blur')f.windowEvents.blur();else abort.abort();
  release();await assert.rejects(request,/cancelled/);assert(!f.calls.some(c=>c.path==='/motor/arm'),'Cancellation cannot arm later');
 }
 const stuck=await fixture();stuck.cooldown(10000);await assert.rejects(stuck.window.fetch('/motor/arm',{method:'POST'}),/cooldown did not finish/);assert(!stuck.calls.some(c=>c.path==='/motor/arm'));
 console.log('Rail acquisition passed: waits through cooldown before one arm request, bounded wait, Stop, focus loss and abort cancellation.');
 console.log('Automatic control passed: no startup motion, no pairing/claim UI, first-action acquisition, Stop and reacquisition, observer isolation, connection loss and delayed-claim cancellation.');
})().catch(e=>{console.error(e);process.exitCode=1;});
