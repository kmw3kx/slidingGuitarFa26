(() => {
'use strict';
const el=id=>document.getElementById(id);
const enable=el('music-enable'),status=el('music-status');
const backing=new window.BluesBacking(()=>performance.now(),()=>new (window.AudioContext||window.webkitAudioContext)());
let state=null,arcs=null,ticket=null,pending=false,polling=false,epoch=0,renewal=null,message='',sessionChannel=null;
let timingTimer=null,timingQueued={},timingFlight=null;
let inBlues=false;
const timingToken=()=>inBlues ? window.bluesTimingToken?.() : ticket;
const running=()=>!!state?.active;
const busy=()=>pending||running()||!!ticket;
const TOGETHER=0, ALTERNATING=1, SEQUENTIAL=2, PICKING=3;

function checkedMask(prefix,count){
 let bits=0;
 for(let i=0;i<count;i++)if(el(prefix+i).checked)bits|=1<<i;
 return bits;
}

// Snapshot the musical controls together. Device readiness, calibration and
// the arm ticket belong to the playback session and stay outside this object.
function currentConfig(){
 const number=id=>{
  const value=el('music-'+id).value;
  return value===''?NaN:Number(value);
 };
 const pattern=number('pattern');
 const steps=Array.from({length:8},(_,step)=>checkedMask('music-pick-'+step+'-',6));
 const mask=pattern===PICKING?steps.reduce((used,step)=>used|step,0):
            pattern===TOGETHER?checkedMask('music-servo-',6):63;
 return {
  pattern,mask,steps,accents:checkedMask('music-accent-',8),
  bpm:inBlues?Number(el('blues-bpm').value):number('bpm'),beats:number('beats'),order:number('order'),
  delay:number('delay'),alignment:number('alignment'),
  duration:number('duration'),offset:number('offset')
 };
}

// Match the scheduler's shortest same-string interval, including the loop
// boundary, then round down to a 10 ms slider step.
function sweepLimit({pattern,steps,bpm}){
 if(pattern!==PICKING||!Number.isFinite(bpm)||bpm<40||bpm>120)return 500;
 let spacing=8;
 for(let step=0;step<8;step++){
  for(let distance=1;distance<spacing;distance++){
   if(steps[step]&steps[(step+distance)%8]){spacing=distance;break;}
  }
 }
 const barUs=Math.floor(240000000/bpm);
 return Math.min(500,Math.floor((Math.floor(barUs*spacing/8000)-24)/10)*10);
}

function selectionIssue({order,pattern,mask}){
 if(![0,1,2].includes(order))return 'Choose a string order.';
 if(![TOGETHER,ALTERNATING,SEQUENTIAL,PICKING].includes(pattern))return 'Choose a strumming pattern.';
 if(!mask)return pattern===PICKING?'Choose at least one string in the picking pattern.':'Select at least one servo.';
 return '';
}

function timingIssue({alignment,delay,bpm,beats,duration,offset},limit){
 if(!Number.isInteger(alignment)||alignment<0||alignment>100)return 'Choose beat alignment from 0 to 100%.';
 if(!Number.isInteger(delay)||delay<0||delay>80)return 'Choose a string delay from 0 to 80 ms.';
 if(!Number.isInteger(bpm)||bpm<40||bpm>120)return 'Choose a tempo from 40 to 120 BPM.';
 if(![2,4].includes(beats))return 'Choose a stroke every two or four beats.';
 if(!Number.isInteger(duration)||duration<100||duration>500)return 'Choose a sweep time from 100 to 500 ms.';
 if(duration>limit)return 'Use a shorter sweep for repeated notes in this pattern.';
 if(!Number.isInteger(offset)||offset< -500||offset>500)return 'Choose a timing offset from −500 to +500 ms.';
 return '';
}

function playbackIssue(config,limit=sweepLimit(config)){
 if(!state)return 'Connection unavailable.';
 if(!state.available)return 'PCA9685 unavailable. Use Retry servo connection above.';
 const issue=selectionIssue(config);
 if(issue)return issue;
 const all=config.pattern===ALTERNATING||config.pattern===SEQUENTIAL;
 for(let i=0;i<6;i++)if((config.mask&(1<<i))&&!arcs?.[i]?.valid)
  return 'Save an arc for Servo '+(i+1)+(all?' first; this pattern uses all six servos.':' first, or remove it from the pattern.');
 return timingIssue(config,limit);
}

// The existing start route expects an unsigned offset and optional picking fields.
function startHeaders(config){
 const headers={
  'X-Music-Beats':String(config.beats),
  'X-Music-Pattern':String(config.pattern),
  'X-Music-Order':String(config.order),
  'X-Music-Delay':String(config.delay),
  'X-Music-Alignment':String(config.alignment),
  'X-Music-Config':[config.mask,config.bpm,config.duration,config.offset+500].join(',')
 };
 if(config.pattern===PICKING){
  headers['X-Music-Steps']=config.steps.join(',');
  headers['X-Music-Accents']=String(config.accents);
 }
 return headers;
}

// Reparent one editor so both views share the selected strings, timing and picking grid.
window.bluesPattern={
 mount(active){
  if(active===inBlues)return;
  inBlues=active;
  clearTimeout(timingTimer);timingQueued={};
  el(active?'blues-pattern':'standalone-pattern').appendChild(el('pattern-editor'));
  el('standalone-tempo').hidden=active;
  if(active){arcs=null;poll();}
  render();
 },
 snapshot(){
  const c=currentConfig();
  return {issue:playbackIssue(c),wire:[c.mask,c.pattern,c.duration,c.offset+500,c.beats,c.order,c.delay,c.alignment,c.accents,...c.steps].join(',')};
 },
 summary(){
  if(running())return state.message+' · '+state.strokes+' events commanded';
  const c=currentConfig();
  const selected=[1,2,3,4,5,6].filter(i=>c.mask&(1<<(i-1)));
  return selected.length?'Saved arcs · servos '+selected.join(', ')+'. The rail and pattern share the blues tempo.':'Choose strings to play.';
 }
};
function changedSelection(){
 if(inBlues)el('servo-confirmed').checked=false;
 message='';render();
}
el('music-all').onclick=()=>{
 if(busy()||currentConfig().pattern!==TOGETHER)return;
 for(let i=0;i<6;i++)el('music-servo-'+i).checked=true;
 changedSelection();
};
function render(){
 const config=currentConfig();
 const {pattern,steps,mask,alignment,delay,order,beats}=config;
 const picking=pattern===PICKING,limit=sweepLimit(config);
 const sweep=el('music-duration');
 sweep.max=String(limit);
 if(picking&&!busy()&&config.duration<=500&&config.duration>limit)sweep.value=String(limit);
 // A real range input can clamp itself when its maximum changes.
 config.duration=Number(sweep.value);
 el('music-picking-controls').hidden=!picking;
 el('music-frequency-controls').hidden=picking;
 el('music-pick-speed-hint').hidden=!picking;
 el('music-pick-speed-hint').textContent='Normal sweep: up to '+limit+' ms for this pattern and tempo, so each arm can finish before its next note.';
 el('music-pick-preset').disabled=busy();
 el('music-all').hidden=pattern!==TOGETHER;
 el('music-all').disabled=busy();
 for(let step=0;step<8;step++){
  for(let i=0;i<6;i++)el('music-pick-'+step+'-'+i).disabled=busy();
  el('music-accent-'+step).disabled=busy();
  el('music-pick-summary-'+step).textContent=steps[step]?'Strings '+[6,5,4,3,2,1].filter(n=>steps[step]&(1<<(n-1))).join(', '):'Rest';
  el('music-pick-step-'+step).setAttribute('aria-current',picking&&state?.active&&state.pattern===PICKING&&state.strokes&&state.active_step===step?'step':'false');
 }
 const issue=playbackIssue(config,limit);
 for(let i=0;i<6;i++){
  el('music-servo-'+i).disabled=busy()||pattern!==TOGETHER;
  if(pattern!==TOGETHER)el('music-servo-'+i).checked=!!(mask&(1<<i));
  const s=arcs?.[i],angle=p=>Math.round((p-s.angle_zero_us)*180/(s.angle_180_us-s.angle_zero_us));
  el('music-arc-'+i).textContent=s?.valid?'Saved arc: '+angle(s.start_us)+'° → '+angle(s.end_us)+'°':'No saved arc.';
 }
 for(const id of ['music-bpm','music-beats','music-pattern','music-order','music-offset'])el(id).disabled=busy();
 el('music-duration').disabled=pending||(busy()&&!(running()&&timingToken()));
 el('music-duration-value').textContent=config.duration+' ms';
 el('music-duration').setAttribute('aria-valuetext',config.duration+' milliseconds per sweep');
 el('music-delay').disabled=pending||(busy()&&!(running()&&timingToken()&&pattern===SEQUENTIAL));
 el('music-alignment').disabled=el('music-delay').disabled;
 const span=5*delay,advance=span*alignment/100;
 const alignmentLabel=alignment===0?'First string on beat':alignment===100?'Last string on beat':alignment===50?'Centered on beat':alignment+'% toward last string';
 el('music-alignment-value').textContent=alignmentLabel;
 el('music-alignment').setAttribute('aria-valuetext',alignmentLabel);
 el('music-alignment-hint').textContent=span?advance+' ms earlier; '+(span-advance)+' ms after the beat. Changes apply on the next available strum.':'No timing spread at 0 ms delay—all strings start together.';
 el('music-delay-controls').hidden=pattern!==SEQUENTIAL;
 el('music-delay-value').textContent=delay+' ms';
 el('music-delay').setAttribute('aria-valuetext',delay+' milliseconds between strings');
 el('music-delay-hint').textContent=span+' ms from the first servo to the last. Changes apply on the next available strum.';
 el('music-pattern-hint').textContent=picking?'Eight half-beat steps repeat with the backing track. Only plucked arms reverse; rests hold position.':pattern===SEQUENTIAL?['Repeat 1 → 6, from high to low.','Repeat 6 → 1, from low to high.','Alternate 1 → 6, then 6 → 1.'][order]+' Each arm reverses on its next pluck.':pattern===ALTERNATING?
  (beats===2?'Beat 1: servos 1, 3, 5. Beat 3: servos 2, 4, 6.':'Each turn alternates between servos 1, 3, 5 and servos 2, 4, 6.')+' Each group reverses on its next turn; the other group holds.':
  'Selected servos strum together on each turn.';
 el('music-play').disabled=inBlues||busy()||!!issue||!enable.checked;
 if(inBlues)window.bluesPatternChanged?.();
 status.textContent=message||(running()?state.message:issue||(!enable.checked?'Enable playback when the arms are clear.':state.message||'Ready.'));
}
async function request(url,headers){
 const abort=new AbortController(),timer=setTimeout(()=>abort.abort(),3000);
 try{
  const channelHeaders={};
  if(headers&&url.startsWith('/strum/')){
   if(!Number.isInteger(sessionChannel)||sessionChannel<0||sessionChannel>5)throw Error('Servo selection unavailable. Try playback again.');
   channelHeaders['X-Servo-Channel']=String(sessionChannel);
  }
  const response=await fetch(url,{cache:'no-store',signal:abort.signal,...(headers?{method:'POST',headers:{'X-Setup-Request':'1',...channelHeaders,...headers}}:{})});
  const text=await response.text();if(!response.ok)throw Error(text||'Request failed.');return text;
 }finally{clearTimeout(timer);}
}
function cancelLocal(text='Stopped.'){
 ++epoch;clearTimeout(timingTimer);timingTimer=null;timingQueued={};timingFlight=null;ticket=null;sessionChannel=null;clearTimeout(renewal);renewal=null;enable.checked=false;backing.stop();message=text;render();
}
async function stop(text='Playback stopped.'){
 cancelLocal(text);try{await request('/motor/stop',{});}catch{}await poll();
}
async function renew(token){
 if(ticket!==token)return;
 try{await request('/strum/keepalive',{'X-Strum-Ticket':token});if(ticket===token)renewal=setTimeout(()=>renew(token),350);}
 catch(error){if(ticket===token)await stop('Connection lost. Playback stopped.');}
}
function scheduleTiming(){
 clearTimeout(timingTimer);timingTimer=setTimeout(sendTiming,120);
}
async function sendTiming(){
 timingTimer=null;
 if(timingFlight||!Object.keys(timingQueued).length||!timingToken()||!running()||pending||document.hidden)return;
 const key=Object.keys(timingQueued)[0];
 const flight={generation:epoch,token:timingToken(),key,value:timingQueued[key]};delete timingQueued[key];timingFlight=flight;
 try{
  const header={delay:'X-Music-Delay',duration:'X-Music-Duration',alignment:'X-Music-Alignment'}[flight.key];
  await request('/music/'+flight.key,{'X-Strum-Ticket':flight.token,[header]:String(flight.value)});
 }catch(error){
  if(epoch===flight.generation&&timingToken()===flight.token)await stop('Could not adjust timing. Playback stopped: '+error.message);
 }finally{
  if(timingFlight===flight){timingFlight=null;if(Object.keys(timingQueued).length)scheduleTiming();}
 }
}
async function loadArcs(){arcs=JSON.parse(await request('/strum/pair/settings')).servos;}
async function poll(){
 if(polling||document.hidden)return;polling=true;const generation=epoch;
 try{
  const sent=performance.now(),next=JSON.parse(await request('/music/state')),received=performance.now();
  if(generation!==epoch)return;state=next;
  backing.observe({blues_active:state.active,faulted:false,clock_us:state.clock_us,blues_start_us:state.start_us,blues_bar_us:state.bar_us},sent,received);
  if(ticket&&!pending&&!state.active)cancelLocal(state.message||'Playback stopped.');
  if(!arcs&&!pending)await loadArcs();
 }catch(error){if(generation===epoch){state=null;if(ticket||pending)await stopWithoutPoll('Connection lost. Playback stopped.');}}
 finally{polling=false;render();}
}
async function stopWithoutPoll(text){cancelLocal(text);try{await request('/motor/stop',{});}catch{}}
el('music-play').onclick=async()=>{
 if(busy()||!enable.checked||document.hidden)return;
 const config=currentConfig();
 if(playbackIssue(config))return;
 pending=true;message='Preparing playback…';const generation=++epoch;
 const alive=()=>generation===epoch&&!document.hidden&&enable.checked;
 const audioReady=backing.enable(el('music-sound').value);render();
 try{
  // Finish other page-owned actions before acquiring a servo-only ticket.
  if(window.stopServoForMusic)await window.stopServoForMusic();if(!alive())return;
  if(window.stopInstrumentForStrum)await window.stopInstrumentForStrum();if(!alive())return;
  await audioReady;if(!alive())return;
  await loadArcs();if(!alive())return;
  const issue=playbackIssue(config);
  if(issue)throw Error(issue);
  // Firmware guards every /strum POST, including multi-servo arm and keepalive.
  const selected=JSON.parse(await request('/strum/state'));if(!alive())return;
  if(!Number.isInteger(selected.channel)||selected.channel<0||selected.channel>5)throw Error('Invalid servo selection. Reload the page.');
  sessionChannel=selected.channel;
  const arm=JSON.parse(await request('/strum/arm',{}));
  if(!alive()){await request('/motor/stop',{});return;}
  if(!/^[0-9a-f]{8}$/.test(arm.ticket))throw Error('Invalid servo session.');
  ticket=arm.ticket;renew(ticket);
  await request('/music/start',{'X-Strum-Ticket':ticket,...startHeaders(config)});
  if(!alive()){await request('/motor/stop',{});return;}
  message='';
 }catch(error){if(generation===epoch)await stopWithoutPoll('Could not start: '+error.message);}
 finally{pending=false;await poll();render();}
};
el('music-stop').onclick=()=>stop();
enable.onchange=()=>{if(!enable.checked&&(ticket||pending))stop();else{message='';render();}};
for(const id of ['music-servo-0','music-servo-1','music-servo-2','music-servo-3','music-servo-4','music-servo-5','music-beats','music-pattern','music-order','music-bpm','music-offset'])el(id).addEventListener('input',changedSelection);
for(let step=0;step<8;step++){
 for(let i=0;i<6;i++)el('music-pick-'+step+'-'+i).addEventListener('input',changedSelection);
 el('music-accent-'+step).addEventListener('input',changedSelection);
}
el('music-pick-preset').onclick=()=>{
 if(busy())return;
 const preset=[6,3,5,2,6,3,5,1];
 for(let step=0;step<8;step++){
  for(let i=0;i<6;i++)el('music-pick-'+step+'-'+i).checked=i+1===preset[step];
  el('music-accent-'+step).checked=step===0||step===4;
 }
 changedSelection();
};
el('music-delay').addEventListener('input',()=>{
 message='';render();
 const value=Number(el('music-delay').value);
 if(timingToken()&&running()&&!pending&&Number(el('music-pattern').value)===SEQUENTIAL&&!document.hidden&&Number.isInteger(value)&&value>=0&&value<=80){timingQueued.delay=value;scheduleTiming();}
});
el('music-alignment').addEventListener('input',()=>{
 message='';render();
 const value=Number(el('music-alignment').value);
 if(timingToken()&&running()&&!pending&&Number(el('music-pattern').value)===SEQUENTIAL&&!document.hidden&&Number.isInteger(value)&&value>=0&&value<=100){timingQueued.alignment=value;scheduleTiming();}
});
el('music-duration').addEventListener('input',()=>{
 message='';render();
 const value=Number(el('music-duration').value);
 if(timingToken()&&running()&&!pending&&!document.hidden&&Number.isInteger(value)&&value>=100&&value<=500){timingQueued.duration=value;scheduleTiming();}
});
el('music-sound').onchange=()=>{if(ticket)backing.enable(el('music-sound').value);};
el('music-volume').oninput=()=>backing.setVolume(Number(el('music-volume').value)/100);
backing.setVolume(Number(el('music-volume').value)/100);
function leave(){const owned=!!ticket||pending;cancelLocal();if(owned)fetch('/motor/stop',{method:'POST',headers:{'X-Setup-Request':'1'},keepalive:true}).catch(()=>{});}
el('stop').addEventListener('click',()=>cancelLocal());
window.addEventListener('blur',leave);window.addEventListener('pagehide',leave);
document.addEventListener('visibilitychange',()=>{if(document.hidden)leave();else poll();});
el('servo-test-mode').addEventListener('change',()=>{if(el('servo-test-mode').value==='music'){arcs=null;poll();}});
window.cancelMusicPlayback=()=>cancelLocal();
window.pollMusicPlayback=poll;
// Called after the async test-mode switch has finished rendering its selection.
window.refreshMusicPlayback=()=>{arcs=null;poll();};
setInterval(()=>{
 backing.tick();const cue=backing.cue();
 el('music-cue').textContent=cue.phase==='count'?'Count in · '+cue.beat+' of 4':cue.phase==='playing'?'Bar '+cue.bar+' · Beat '+cue.beat:cue.phase==='stale'?'Waiting for clock…':running()?'Get ready…':'';
 el('music-audio-status').textContent=backing.soundError||(ticket?'Keep this page open and screen awake.':'');
},25);
render();poll();setInterval(poll,250);
})();
