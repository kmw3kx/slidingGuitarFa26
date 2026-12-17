const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const path=require('node:path'),root=path.join(__dirname,'..');
const source=fs.readFileSync(path.join(root,'main/music_panel.js'),'utf8'),html=fs.readFileSync(path.join(root,'main/setup_page.html'),'utf8');
const flush=async()=>{for(let i=0;i<40;i++)await Promise.resolve();};
async function fixture(channel=2,panel=source){
 const ids=[...html.matchAll(/id="([^"]+)"/g)].map(m=>m[1]);
 const elements=Object.fromEntries(ids.map(id=>[id,{value:'',checked:false,disabled:false,textContent:'',setAttribute(k,v){this[k]=v;},events:{},addEventListener(k,f){this.events[k]=f;}}]));
 Object.assign(elements['music-bpm'],{value:'120'});elements['music-beats'].value='2';elements['music-pattern'].value='0';elements['music-order'].value='0';elements['music-delay'].value='30';elements['music-alignment'].value='0';elements['music-duration'].value='250';elements['music-offset'].value='0';elements['music-volume'].value='35';elements['music-sound'].value='click';elements['music-servo-0'].checked=elements['music-servo-1'].checked=true;
 const state={active:false,available:true,clock_us:1000000,start_us:0,bar_us:4000000,message:'Ready.'};
 const arcs=[0,1,2,3,4,5].map(channel=>({channel,valid:channel<2,start_us:1400,end_us:1600,angle_zero_us:500,angle_180_us:2500}));
 const calls=[],listeners={},timers=new Map(),gates=new Map(),audio=[];let serial=0,offline=false;
 class Backing {constructor(){audio.push(this);}stop(){this.enabled=false;}async enable(mode){this.enabled=true;this.mode=mode;}setVolume(){}observe(s){this.state=s;}tick(){}cue(){return {phase:'idle'};}}
 const document={hidden:false,getElementById:id=>elements[id],addEventListener(k,f){listeners[k]=f;}};
 const window={BluesBacking:Backing,addEventListener(k,f){listeners[k]=f;}};
 const context=vm.createContext({window,document,AbortController,performance,console,setTimeout(f,ms){timers.set(++serial,{f,ms});return serial;},clearTimeout(id){timers.delete(id);},setInterval(){},async fetch(url,options={}){
  calls.push({url,options});if(offline)throw Error('Offline');if(gates.has(url))await gates.get(url);
  if(options.method==='POST'&&url.startsWith('/strum/')&&options.headers['X-Servo-Channel']!==String(channel))
   return {ok:false,text:async()=>'{"error":"Another page is using the controls, or the connection expired. Try again."}'};
  let data='OK';if(url==='/strum/state')data={channel};else if(url==='/music/state')data={...state};else if(url==='/strum/pair/settings')data={servos:arcs};else if(url==='/strum/arm')data={ticket:'12345678'};else if(url==='/music/start')Object.assign(state,{active:true,start_us:6000000});else if(url==='/motor/stop')state.active=false;
  return {ok:true,text:async()=>typeof data==='string'?data:JSON.stringify(data)};
 }});
 vm.runInContext(panel,context);await flush();return {elements,state,arcs,calls,listeners,timers,gates,audio,window,document,setOffline:v=>offline=v};
}
if(require.main!==module)module.exports={fixture,flush,source};
else (async()=>{
 {
  const b=await fixture(),el=b.elements;
  let host;
  el['blues-pattern'].appendChild=node=>{host=node;};
  el['standalone-pattern'].appendChild=()=>{host=null;};
  el['blues-bpm'].value='100';
  b.window.bluesPattern.mount(true);await flush();
  assert.equal(host,el['pattern-editor']);assert(el['standalone-tempo'].hidden);
  assert.equal(b.window.bluesPattern.snapshot().issue,'');
  assert.equal(b.window.bluesPattern.snapshot().wire.split(',').length,17);
  el['music-pattern'].value='2';el['music-pattern'].events.input();
  assert.match(b.window.bluesPattern.snapshot().issue,/Servo 3/);
  b.arcs.forEach(a=>a.valid=true);
  b.window.refreshMusicPlayback();await flush();
  assert.equal(b.window.bluesPattern.snapshot().issue,'');
  assert.match(b.window.bluesPattern.snapshot().wire,/^63,2,250,500,2,0,30,0,/);
  b.window.bluesPattern.mount(false);
  assert.equal(host,null);assert(!el['standalone-tempo'].hidden);
  assert(!b.calls.some(c=>c.options.method==='POST'));
 }
 let f=await fixture(),e=f.elements;assert(!f.calls.some(c=>c.options.method==='POST'),'page load is read-only');
 e['music-enable'].checked=true;e['music-enable'].onchange();assert(!e['music-play'].disabled);
 e['music-servo-2'].checked=true;e['music-servo-2'].events.input();assert(e['music-play'].disabled);assert.match(e['music-status'].textContent,/Servo 3/);
 f.arcs[2].valid=true;e['servo-test-mode'].value='single';
 // The strum module can temporarily render the old mode while its Stop completes.
 // Refresh is invoked after that asynchronous transition, regardless of the early change event.
 e['servo-test-mode'].events.change();e['servo-test-mode'].value='music';f.window.refreshMusicPlayback();await flush();e['music-offset'].value='-150';e['music-offset'].events.input();
 await e['music-play'].onclick();assert(f.state.active);assert.equal(f.calls.find(c=>c.url==='/music/start').options.headers['X-Music-Config'],'7,120,250,350');
 assert(f.calls.some(c=>c.url==='/strum/keepalive'));
 for(const call of f.calls.filter(c=>c.options.method==='POST'&&c.url.startsWith('/strum/')))assert.equal(call.options.headers['X-Servo-Channel'],'2');assert(!f.calls.some(c=>['/motor/arm','/notes/move','/calibration/start','/blues/start'].includes(c.url)));
 assert.equal(f.audio[0].state.blues_start_us,6000000);assert.equal(f.audio[0].state.faulted,false);assert(e['music-bpm'].disabled);
 await e['music-stop'].onclick();assert(!f.state.active&&!f.audio[0].enabled&&!e['music-enable'].checked);
 // Header contract works whichever individual servo was last selected.
 for(const channel of [0,1,2,3,4,5]){
  const g=await fixture(channel);g.elements['music-enable'].checked=true;g.elements['music-enable'].onchange();
  await g.elements['music-play'].onclick();assert(g.state.active);
  const lease=[...g.timers.values()].find(t=>t.ms===350);assert(lease);await lease.f();
  for(const call of g.calls.filter(c=>c.options.method==='POST'&&c.url.startsWith('/strum/')))assert.equal(call.options.headers['X-Servo-Channel'],String(channel));
  await g.elements['music-stop'].onclick();
 }
 // All six use their own saved arcs; the faster setting leaves BPM unchanged.
 f=await fixture(5);e=f.elements;
 for(let i=0;i<6;i++){f.arcs[i].valid=true;e['music-servo-'+i].checked=true;}
 f.window.refreshMusicPlayback();await flush();
 e['music-beats'].value='2';e['music-enable'].checked=true;e['music-enable'].onchange();
 await e['music-play'].onclick();assert(f.state.active);
 const start=f.calls.find(c=>c.url==='/music/start');
 assert.equal(start.options.headers['X-Music-Config'],'63,120,250,500');
 assert.equal(start.options.headers['X-Music-Beats'],'2');assert(e['music-beats'].disabled);
 await e['music-stop'].onclick();e['music-beats'].value='3';e['music-enable'].checked=true;e['music-enable'].onchange();assert(e['music-play'].disabled);
 // Each new untaught servo blocks only playback that selects it.
 for(let i=3;i<6;i++){
  f=await fixture();e=f.elements;e['music-servo-'+i].checked=true;e['music-enable'].checked=true;e['music-enable'].onchange();
  assert(e['music-play'].disabled);assert.match(e['music-status'].textContent,new RegExp('Servo '+(i+1)));
 }
 // Alternating pattern requires all six saved arcs, selects fixed trios, and
 // changes no hardware until Play. Its pattern header is explicit.
 f=await fixture(5);e=f.elements;e['music-pattern'].value='1';e['music-pattern'].events.input();
 assert(!f.calls.some(c=>c.options.method==='POST'));
 for(let i=0;i<6;i++)assert(e['music-servo-'+i].checked&&e['music-servo-'+i].disabled);
 e['music-enable'].checked=true;e['music-enable'].onchange();assert(e['music-play'].disabled);
 assert.match(e['music-status'].textContent,/all six/);
 for(const arc of f.arcs)arc.valid=true;f.window.refreshMusicPlayback();await flush();
 await e['music-play'].onclick();assert(f.state.active);
 const alternate=f.calls.find(c=>c.url==='/music/start');
 assert.equal(alternate.options.headers['X-Music-Pattern'],'1');assert.equal(alternate.options.headers['X-Music-Beats'],'2');
 assert.equal(alternate.options.headers['X-Music-Config'],'63,120,250,500');assert(e['music-pattern'].disabled);
 await e['music-stop'].onclick();e['music-pattern'].value='0';e['music-pattern'].events.input();
 for(let i=0;i<6;i++)assert(!e['music-servo-'+i].disabled);
 assert.match(html,/id="music-bpm"[^>]*value="120"/);
 assert.match(html,/id="music-beats"><option value="2">/);
 // Sequential pattern: slider value, visible span, all-six gating and wire contract.
 f=await fixture();e=f.elements;e['music-pattern'].value='2';e['music-pattern'].events.input();
 assert(!e['music-delay-controls'].hidden);assert.equal(e['music-delay-value'].textContent,'30 ms');
 e['music-enable'].checked=true;e['music-enable'].onchange();assert(e['music-play'].disabled);
 for(const arc of f.arcs)arc.valid=true;f.window.refreshMusicPlayback();await flush();
 e['music-delay'].value='80';e['music-delay'].events.input();
 assert.equal(e['music-delay-value'].textContent,'80 ms');assert.match(e['music-delay-hint'].textContent,/400 ms/);
 assert(!f.calls.some(c=>c.options.method==='POST'));
 await e['music-play'].onclick();assert(f.state.active&&!e['music-delay'].disabled);
 const sequential=f.calls.find(c=>c.url==='/music/start');
 assert.equal(sequential.options.headers['X-Music-Pattern'],'2');assert.equal(sequential.options.headers['X-Music-Delay'],'80');
 assert.equal(sequential.options.headers['X-Music-Config'],'63,120,250,500');
 await e['music-stop'].onclick();assert(!e['music-delay'].disabled);
 e['music-delay'].value='81';e['music-enable'].checked=true;e['music-enable'].onchange();assert(e['music-play'].disabled);
 e['music-delay'].value='0';e['music-delay'].events.input();assert(!e['music-play'].disabled);
 e['music-pattern'].value='0';e['music-pattern'].events.input();assert(e['music-delay-controls'].hidden);
 assert.match(html,/id="music-delay" type="range" min="0" max="80" step="5" value="30"/);
 // Order is independent of arm direction and is fixed for a playback session.
 for(const order of [0,1,2]){
  f=await fixture();e=f.elements;for(const arc of f.arcs)arc.valid=true;
  f.window.refreshMusicPlayback();await flush();
  e['music-pattern'].value='2';e['music-order'].value=String(order);e['music-order'].events.input();
  assert(!e['music-order'].disabled);assert(!f.calls.some(c=>c.options.method==='POST'));
  e['music-enable'].checked=true;e['music-enable'].onchange();await e['music-play'].onclick();
  assert(f.state.active&&e['music-order'].disabled);
  assert.equal(f.calls.find(c=>c.url==='/music/start').options.headers['X-Music-Order'],String(order));
  assert(!f.calls.some(c=>c.url==='/strum/settings'));
  await e['music-stop'].onclick();assert(!e['music-order'].disabled);
 }
 f=await fixture();e=f.elements;e['music-order'].value='3';e['music-enable'].checked=true;e['music-enable'].onchange();assert(e['music-play'].disabled);
 // Live dragging coalesces values, serializes requests, and does not restart
 // audio or the transport. Stop invalidates both queued and in-flight work.
 f=await fixture();e=f.elements;for(const arc of f.arcs)arc.valid=true;
 f.window.refreshMusicPlayback();await flush();e['music-pattern'].value='2';e['music-pattern'].events.input();
 e['music-enable'].checked=true;e['music-enable'].onchange();await e['music-play'].onclick();
 const fireDelay=async()=>{const item=[...f.timers].find(([id,t])=>t.ms===120);assert(item);f.timers.delete(item[0]);const promise=item[1].f();await flush();return {promise};};
 const drag=value=>{e['music-delay'].value=String(value);e['music-delay'].events.input();};
 let releaseDelay;f.gates.set('/music/delay',new Promise(r=>releaseDelay=r));
 drag(40);drag(60);assert.equal([...f.timers.values()].filter(t=>t.ms===120).length,1);
 const sending=await fireDelay();assert.equal(f.calls.filter(c=>c.url==='/music/delay').length,1);
 drag(20);drag(0);await fireDelay();assert.equal(f.calls.filter(c=>c.url==='/music/delay').length,1);
 releaseDelay();await sending.promise;await flush();await (await fireDelay()).promise;
 assert.deepEqual(f.calls.filter(c=>c.url==='/music/delay').map(c=>c.options.headers['X-Music-Delay']),['60','0']);
 assert(f.calls.filter(c=>c.url==='/music/delay').every(c=>c.options.headers['X-Strum-Ticket']==='12345678'));
 assert.equal(f.calls.filter(c=>c.url==='/music/start').length,1);assert(f.audio[0].enabled&&f.state.active);
 assert(!f.calls.some(c=>c.url==='/motor/stop'));
 drag(80);await e['music-stop'].onclick();assert(![...f.timers.values()].some(t=>t.ms===120));
 assert.equal(f.calls.filter(c=>c.url==='/music/delay').length,2);
 // An old response after Stop must not send the newer queued value.
 e['music-enable'].checked=true;e['music-enable'].onchange();await e['music-play'].onclick();
 f.gates.set('/music/delay',new Promise(r=>releaseDelay=r));drag(10);const late=await fireDelay();drag(30);
 await e['music-stop'].onclick();releaseDelay();await late.promise;await flush();
 assert(!f.state.active&&!f.audio[0].enabled);assert(![...f.timers.values()].some(t=>t.ms===120));
 assert.equal(f.calls.filter(c=>c.url==='/music/delay').length,3);
 // Sweep slider is live in every pattern. Mixed delay/sweep drags share one
 // serialized queue; current audio and the single transport start remain intact.
 assert.match(html,/id="music-duration" type="range" min="100" max="500" step="10" value="250"/);
 for(const pattern of ['0','1','2']){
  f=await fixture();e=f.elements;for(const arc of f.arcs)arc.valid=true;f.window.refreshMusicPlayback();await flush();
  e['music-pattern'].value=pattern;e['music-pattern'].events.input();
  e['music-duration'].value='230';e['music-duration'].events.input();assert.equal(e['music-duration-value'].textContent,'230 ms');
  e['music-enable'].checked=true;e['music-enable'].onchange();await e['music-play'].onclick();assert(f.state.active&&!e['music-duration'].disabled);
  assert.match(f.calls.find(c=>c.url==='/music/start').options.headers['X-Music-Config'],/,230,/);
  e['music-duration'].value='500';e['music-duration'].events.input();await (await fireDelay()).promise;
  assert.equal(f.calls.find(c=>c.url==='/music/duration').options.headers['X-Music-Duration'],'500');
  assert.equal(f.calls.filter(c=>c.url==='/music/start').length,1);assert(f.audio[0].enabled&&!e['music-duration'].disabled);
  await e['music-stop'].onclick();
 }
 f=await fixture();e=f.elements;for(const arc of f.arcs)arc.valid=true;f.window.refreshMusicPlayback();await flush();
 e['music-pattern'].value='2';e['music-pattern'].events.input();e['music-enable'].checked=true;e['music-enable'].onchange();await e['music-play'].onclick();
 let releaseSweep;f.gates.set('/music/duration',new Promise(r=>releaseSweep=r));
 e['music-duration'].value='100';e['music-duration'].events.input();const sweepFlight=await fireDelay();
 drag(80);e['music-duration'].value='300';e['music-duration'].events.input();e['music-duration'].value='500';e['music-duration'].events.input();
 await fireDelay();assert.equal(f.calls.filter(c=>['/music/delay','/music/duration'].includes(c.url)).length,1);
 releaseSweep();await sweepFlight.promise;await flush();await (await fireDelay()).promise;await (await fireDelay()).promise;
 const edits=f.calls.filter(c=>['/music/delay','/music/duration'].includes(c.url));
 assert.deepEqual(edits.map(c=>c.url),['/music/duration','/music/delay','/music/duration']);
 assert.equal(edits[2].options.headers['X-Music-Duration'],'500');assert.equal(edits[1].options.headers['X-Music-Delay'],'80');
 assert(f.state.active&&f.audio[0].enabled);assert(!f.calls.some(c=>c.url==='/motor/stop'));
 e['music-duration'].value='100';e['music-duration'].events.input();await e['music-stop'].onclick();assert(![...f.timers.values()].some(t=>t.ms===120));
 e['music-enable'].checked=true;e['music-duration'].value='501';e['music-enable'].onchange();assert(e['music-play'].disabled);
 // Failure of a live adjustment stops local audio and cancels the queue.
 e['music-duration'].value='250';e['music-duration'].events.input();await e['music-play'].onclick();
 f.setOffline(true);e['music-duration'].value='400';e['music-duration'].events.input();await (await fireDelay()).promise;
 assert(!f.audio[0].enabled&&!e['music-enable'].checked);assert.match(e['music-status'].textContent,/Could not adjust timing/);
 // Beat alignment is a live sequential-only slider with explicit landmarks.
 assert.match(html,/id="music-alignment" type="range" min="0" max="100" step="5" value="0"/);
 f=await fixture();e=f.elements;for(const arc of f.arcs)arc.valid=true;f.window.refreshMusicPlayback();await flush();
 e['music-pattern'].value='2';e['music-pattern'].events.input();
 e['music-alignment'].value='50';e['music-alignment'].events.input();
 assert.equal(e['music-alignment-value'].textContent,'Centered on beat');assert.match(e['music-alignment-hint'].textContent,/75 ms earlier; 75 ms after/);
 e['music-enable'].checked=true;e['music-enable'].onchange();await e['music-play'].onclick();
 assert(!e['music-alignment'].disabled);assert.equal(f.calls.find(c=>c.url==='/music/start').options.headers['X-Music-Alignment'],'50');
 e['music-alignment'].value='100';e['music-alignment'].events.input();await (await fireDelay()).promise;
 assert.equal(e['music-alignment-value'].textContent,'Last string on beat');
 assert.equal(f.calls.find(c=>c.url==='/music/alignment').options.headers['X-Music-Alignment'],'100');
 assert.equal(f.calls.filter(c=>c.url==='/music/start').length,1);
 e['music-delay'].value='0';e['music-delay'].events.input();assert.match(e['music-alignment-hint'].textContent,/start together/);
 e['music-alignment'].value='0';e['music-alignment'].events.input();await e['music-stop'].onclick();
 assert(![...f.timers.values()].some(t=>t.ms===120));assert(!f.audio[0].enabled);
 e['music-enable'].checked=true;e['music-alignment'].value='101';e['music-enable'].onchange();assert(e['music-play'].disabled);
 // Eight-step picking: default bass is 6/5, rests and pinches are explicit,
 // only used arcs are required, and repeat spacing bounds the live slider.
 f=await fixture();e=f.elements;
 for(const arc of f.arcs)arc.valid=true;f.window.refreshMusicPlayback();await flush();
 e['music-pattern'].value='3';e['music-pick-preset'].onclick();
 assert(!e['music-picking-controls'].hidden&&e['music-frequency-controls'].hidden&&e['music-delay-controls'].hidden);
 assert(e['music-pick-0-5'].checked&&e['music-pick-2-4'].checked);
 assert(e['music-accent-0'].checked&&e['music-accent-4'].checked);
 f.arcs[3].valid=false;f.window.refreshMusicPlayback();await flush(); // unused string 4
 e['music-enable'].checked=true;e['music-enable'].onchange();assert(!e['music-play'].disabled);
 await e['music-play'].onclick();assert(f.state.active&&e['music-pick-0-5'].disabled&&e['music-accent-0'].disabled);
 const picking=f.calls.find(c=>c.url==='/music/start');
 assert.equal(picking.options.headers['X-Music-Steps'],'32,4,16,2,32,4,16,1');
 assert.equal(picking.options.headers['X-Music-Accents'],'17');assert.equal(picking.options.headers['X-Music-Config'],'55,120,250,500');
 await e['music-stop'].onclick();assert(!e['music-pick-0-5'].disabled);
 for(let step=0;step<8;step++)for(let i=0;i<6;i++)e['music-pick-'+step+'-'+i].checked=false;
 e['music-pick-0-0'].events.input();e['music-enable'].checked=true;e['music-enable'].onchange();assert(e['music-play'].disabled);
 assert.equal(e['music-pick-summary-0'].textContent,'Rest');
 e['music-pick-0-0'].checked=e['music-pick-7-0'].checked=true;e['music-pick-0-0'].events.input();
 assert.equal(e['music-duration'].max,'220');assert.equal(e['music-duration'].value,'220');
 assert(!e['music-play'].disabled); // no unnecessary global all-six requirement
 e['music-pick-0-1'].checked=true;e['music-pick-0-1'].events.input();
 assert.match(e['music-pick-summary-0'].textContent,/2, 1/);
 await e['music-play'].onclick();assert(f.state.active);
 const dense=f.calls.filter(c=>c.url==='/music/start').at(-1);
 assert.equal(dense.options.headers['X-Music-Steps'],'3,0,0,0,0,0,0,1');
 await e['music-stop'].onclick();
 assert.match(html,/Repeat 1 → 6 \(high to low\)/);assert.match(html,/Repeat 6 → 1 \(low to high\)/);
 // Fresh calibration still gates the exact selection that was submitted.
 f=await fixture();e=f.elements;e['music-enable'].checked=true;
 f.arcs[0].valid=false;
 await e['music-play'].onclick();
 assert(!f.calls.some(c=>c.url==='/strum/arm'||c.url==='/music/start'));
 assert.match(e['music-status'].textContent,/Save an arc for Servo 1/);
 assert(!f.audio[0].enabled&&!e['music-enable'].checked);

 // Controls can be re-rendered by a delayed page update. An arm response
 // must never substitute unvalidated strings, even if other arcs are saved.
 f=await fixture();e=f.elements;e['music-enable'].checked=true;
 let resumeArm;f.gates.set('/strum/arm',new Promise(resolve=>resumeArm=resolve));
 const delayed=e['music-play'].onclick();await flush();
 assert(f.calls.some(c=>c.url==='/strum/arm'));
 e['music-bpm'].value='40';e['music-pattern'].value='2';
 e['music-order'].value='1';e['music-servo-4'].checked=true;
 resumeArm();await delayed;
 const submitted=f.calls.find(c=>c.url==='/music/start').options.headers;
 assert.equal(submitted['X-Music-Pattern'],'0');
 assert.equal(submitted['X-Music-Order'],'0');
 assert.equal(submitted['X-Music-Config'],'3,120,250,500');
 await e['music-stop'].onclick();

 // No start may escape Stop during a delayed arm response.
 f=await fixture();e=f.elements;e['music-enable'].checked=true;e['music-enable'].onchange();let release;f.gates.set('/strum/arm',new Promise(r=>release=r));
 const starting=e['music-play'].onclick();await flush();await e['music-stop'].onclick();release();await starting;
 assert(!f.calls.some(c=>c.url==='/music/start'));assert(!f.audio[0].enabled);
 // Page hiding and connection failure cancel playback and its audio.
 for(const kind of ['hidden','offline']){
  f=await fixture();e=f.elements;e['music-enable'].checked=true;e['music-enable'].onchange();await e['music-play'].onclick();
  if(kind==='hidden'){f.document.hidden=true;f.listeners.visibilitychange();await flush();}
  else{f.setOffline(true);await f.window.pollMusicPlayback();}
  assert(!f.audio[0].enabled&&!e['music-enable'].checked);assert(f.calls.some(c=>c.url==='/motor/stop'));
 }
 console.log('Music UI: saved-arc gating, six servos, signed timing offset, shared audio timeline, no rail commands, Stop during delayed start, background and connection-loss cancellation passed.');
})().catch(e=>{console.error(e);process.exitCode=1;});
