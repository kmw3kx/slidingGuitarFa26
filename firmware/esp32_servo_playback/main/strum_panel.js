(() => {
'use strict';
const el = id => document.getElementById(id);
const fields = ['low-a','low-b','high-a','high-b','profile','duration','dwell','pause','repeats','reverse','target'];
const controls = fields.map(k => el('tune-'+k));
const enable=el('tune-enable'), status=el('tune-status');
const travel=[500,2500];
let connected=false, loaded=false, saved=null, previous=null, undo=[], runtime=null;
let ticket=null, renewal=null, epoch=0, pending=false, polling=false, message='';
let activeView='servo', changingView=false, channel=0, testMode='single';
let pairSaved=null, railState=null;
// Optional physical angle references; saved travel restrictions no longer apply.
let angleReferences=[500,2500], anglesSaved=false;
const degrees = pulse => (pulse-angleReferences[0])*180/(angleReferences[1]-angleReferences[0]);
const pulseFor = angle => Math.round(angleReferences[0]+angle*(angleReferences[1]-angleReferences[0])/180);
const angleBounds = () => [0,180];
const angleDraft = () => ['angle-zero-us','angle-180-us'].map(id=>Number(el(id).value));
const anglesValid = a => a.every(n=>Number.isInteger(n)&&n>=500&&n<=2500)&&a[0]!==a[1];
function applyAngles(s) {
  const a=[s.angle_zero_us??500,s.angle_180_us??2500];
  if(!anglesValid(a))throw Error('Invalid saved angle references');
  angleReferences=a;anglesSaved=!!s.angles_saved;
  el('angle-zero-us').value=String(a[0]);el('angle-180-us').value=String(a[1]);
}
function syncArc(a=read()) {
  const edges=a[0]&&a[1]?region(a):a.slice(0,2);
  for(const [i,id] of ['arc-start','arc-end'].entries()) {
    if(document.activeElement!==el(id))el(id).value=edges[i]?String(Math.round(degrees(edges[i]))):'';
  }
}
const angleText = pulse => Number(degrees(pulse).toFixed(1))+'°';
function syncAngle() {
  const value=Number(el('tune-pulse').value);
  el('servo-angle').value=el('tune-pulse').value===''?'':String(Number(degrees(value).toFixed(1)));
  el('servo-angle-slider').value=el('servo-angle').value;
}

const read=()=>controls.map(n=>n.value===''?0:Number(n.value));
const same=(a,b)=>a&&b&&JSON.stringify(a)===JSON.stringify(b);
const inTravel=p=>Number.isInteger(p)&&p>=travel[0]&&p<=travel[1];
function applyTravel() {
  window.servoTravelLimits=[...travel];
  el('tune-pulse').min=500;el('tune-pulse').max=2500;
  if(!inTravel(Number(el('tune-pulse').value)))el('tune-pulse').value='1500';
  for(const key of fields.slice(0,4)){el('tune-'+key).min=500;el('tune-'+key).max=2500;}
  for(const id of ['servo-angle','servo-angle-slider','arc-start','arc-end']){el(id).min=0;el(id).max=180;}
  el('servo-angle-min').textContent='0°';el('servo-angle-max').textContent='180°';
  syncAngle();
}

function apply(a) { controls.forEach((n,i)=>n.value=i<4&&!a[i]?'':String(a[i])); previous=read(); render(); }
function remember() { if(previous&&!same(previous,read())) { undo.push(previous); if(undo.length>20)undo.shift(); } previous=read(); }
function validation(a=read()) {
  if(!a.every(Number.isInteger))return 'Use whole numbers.';
  const first=a[0]!==0||a[1]!==0, second=a[2]!==0||a[3]!==0;
  if((a[10]===0&&!first)||(a[10]===1&&!second)||(a[10]===2&&(!first||!second)))return a[10]===2?'Teach both regions before selecting both strings.':'Teach two edges for the selected string.';
  if((first&&(!inTravel(a[0])||!inTravel(a[1])))||(second&&(!inTravel(a[2])||!inTravel(a[3]))))return 'Enter valid servo commands (500–2500 µs).';
  if(a.slice(0,4).some(p=>p&&(degrees(p)<-0.05||degrees(p)>180.05)))return 'Keep the arc within the defined 0°–180° range, or update the angle references.';
  const [l1,l2,h1,h2,p,d,w,g,n,r,t]=a;
  if((first&&l1===l2)||(second&&h1===h2))return 'Each region needs two different edges.';
  if(first&&second&&!(Math.max(l1,l2)<Math.min(h1,h2)||Math.max(h1,h2)<Math.min(l1,l2)))return 'String regions must be separate, without overlap.';
  if(p<0||p>2||d<20||d>2000||w<100||w>2000||g<0||g>5000||n<1||n>20||r<0||r>1||t<0||t>2)return 'Check the experiment limits shown beside each field.';
  return '';
}
function region(a=read()) { let v=a[10]===0?a.slice(0,2):a[10]===1?a.slice(2,4):a.slice(0,4); return a[9]? [Math.max(...v),Math.min(...v)]:[Math.min(...v),Math.max(...v)]; }
const duration=(a,count)=>count*((a[4]?a[5]:0)+a[6])+(count-1)*a[7];
const active=()=>runtime&&(runtime.chord_active||['positioning','sweeping','settling','pause'].includes(runtime.phase));
const holding=()=>!runtime?.pair_mask&&ticket&&runtime?.session&&runtime.phase==='holding'&&runtime.enabled&&!runtime.pending;
const canAct=()=>activeView==='servo'&&!changingView&&!pending&&connected&&loaded&&enable.checked&&runtime?.available&&!runtime.error&&!active();
const ready=()=>testMode==='single'&&!runtime?.pair_mask&&canAct();
const pairContinuous=()=>!!ticket&&!!runtime?.pair_mask&&runtime.count===0&&['sweeping','settling','pause'].includes(runtime.phase);
const pairMask=()=>[0,1,2,3,4,5].reduce((mask,i)=>mask|(el('pair-servo-'+i).checked?1<<i:0),0);
function pairProblem(){
  const mask=pairMask();if([0,1,2,3,4,5].filter(i=>mask&(1<<i)).length!==2)return 'Choose exactly two servos.';
  if(!pairSaved)return 'Reading saved arcs. Reopen this test if the connection was interrupted.';
  const missing=[0,1,2,3,4,5].filter(i=>(mask&(1<<i))&&!pairSaved[i]?.valid);
  return missing.length?'Save a valid individual arc for servo '+missing.map(i=>i+1).join(' and ')+' first.':'';
}
function chordProblem(){
  if(!railState)return 'Reading rail status…';
  if(railState.faulted||!railState.encoder_ok)return 'Rail fault. Open Slider controls to check it.';
  if(!railState.calibrated)return 'Calibrate rail travel in Slider controls first.';
  const slot=Number(el('pair-chord').value)-1,position=railState.notes?.[slot];
  if(!Number.isInteger(position)||position<0||position>railState.max_counts)return 'Save this chord inside the calibrated rail range first.';
  if(railState.running||railState.blues_active||railState.midi_enabled||railState.boot_calibration_ms||['moving_to_target','settling','finding_zero','finding_max'].includes(railState.mode))return 'Wait for the rail to stop first.';
  return '';
}
async function loadPairSettings(){
  try{const s=JSON.parse(await request('/strum/pair/settings'));if(!Array.isArray(s.servos)||s.servos.length!==6)throw Error('Invalid saved arcs');pairSaved=s.servos;}
  catch{pairSaved=null;}
  render();
}
function driverProblem() {
  const code=runtime?.error||0, name=runtime?.error_name||'driver error', stage=runtime?.error_stage||'startup or PWM write';
  const detail=code===264?'The PCA9685 did not acknowledge an I2C request at 0x40.':code===263?'The servo driver timed out.':'The PCA9685 is not ready.';
  return detail+' Error '+code+' ('+name+') during '+stage+'. Retry the connection with outputs off.';
}
function render() {
  el('servo-select').disabled=pending||!loaded||changingView;
  el('servo-test-mode').value=testMode;el('servo-test-mode').disabled=pending||changingView;
  el('single-selection').hidden=el('solo-controls').hidden=testMode!=='single';el('pair-test').hidden=testMode!=='pair';
  el('music-panel').hidden=testMode!=='music';
  for(const id of ['tune-enable-label','tune-status','tune-command'])el(id).hidden=testMode==='music';
  const mask=pairMask(),pairInvalid=pairProblem(),preparedPair=!!ticket&&runtime?.pair_ready&&runtime?.pair_mask===mask;
  for(let i=0;i<6;i++){
    el('pair-servo-'+i).disabled=pending||!!active()||!!runtime?.pair_mask;
    const s=pairSaved?.[i];
    const angle=p=>Math.round((p-s.angle_zero_us)*180/(s.angle_180_us-s.angle_zero_us));
    el('pair-arc-'+i).textContent=s?.valid?'Saved arc: '+angle(s.start_us)+'° → '+angle(s.end_us)+'°':'No usable saved arc.';
  }
  el('pair-duration').disabled=pending||!!active()||!!runtime?.pair_mask;
  el('pair-prepare').disabled=testMode!=='pair'||!canAct()||!!pairInvalid;
  el('pair-once').disabled=testMode!=='pair'||!canAct()||!preparedPair||!!pairInvalid;
  el('pair-continuous').textContent=pairContinuous()?'Stop strumming':'Strum both continuously';
  el('pair-continuous').disabled=pairContinuous()?false:el('pair-once').disabled;
  el('pair-status').textContent=pairInvalid||(!enable.checked?'Enable servo controls above.':pairContinuous()?'Strumming both continuously · stroke '+runtime.stroke:active()?'Both servos: '+runtime.phase:preparedPair?'Both Start positions commanded. Ready to sweep.':runtime?.pair_mask?'Waiting for both servos to settle…':'Prepare both at their saved Start positions.');
  const chordInvalid=chordProblem(),inSequence=!!runtime?.chord_active;
  el('pair-chord').disabled=pending||!!active();
  el('pair-rail-enable').disabled=pending||inSequence;
  el('pair-chord-once').disabled=testMode!=='pair'||!canAct()||!!pairInvalid||!!chordInvalid||!el('pair-rail-enable').checked;
  const chordHint=pairInvalid||chordInvalid||(!enable.checked?'Enable servo controls above.':!el('pair-rail-enable').checked?'Enable chord movement above.':'Ready to move to this chord and strum the pair once.');
  el('pair-chord-status').textContent=inSequence?runtime.chord_message:
    (['complete','stopped'].includes(runtime?.chord_phase)?runtime.chord_message+' ':'')+chordHint;
  if(inSequence)el('pair-status').textContent=runtime.chord_message;
  el('servo-select').value=String(channel);
  el('servo-channel-label').textContent=testMode==='pair'?'Two servos':'Channel '+channel;
  const a=read(), invalid=validation(a), start=region(a)[0];
  syncArc(a);
  const prepared=holding()&&runtime.command_us===start;
  el('tune-validation').textContent=invalid||('Sweep: '+angleText(start)+' → '+angleText(region(a)[1])+'.');
  const edges=a[0]&&a[1]?region(a):a.slice(0,2);
  el('start-angle').textContent=edges[0]?angleText(edges[0]):'Not set';
  el('end-angle').textContent=edges[1]?angleText(edges[1]):'Not set';
  el('strum-arc').textContent=invalid?'Enter a start and end angle.':Math.round(degrees(start))+'° → '+Math.round(degrees(region(a)[1]))+'°';
  el('angle-travel-hint').textContent=anglesSaved?'Using saved angle references.':'Approximate command angles. Save the endpoints that pluck this string; physical degree calibration is optional.';
  let reason=!connected?'Connection unavailable. Output expires automatically.':runtime?.recovering?'Checking PCA9685 connection. Outputs remain off.':(!runtime?.available||runtime.error)?driverProblem():!enable.checked?'Enable servo controls to begin.':testMode==='pair'?(runtime.phase==='timing fault'?'Timing interrupted. Both outputs off; prepare again.':el('pair-status').textContent):active()?(runtime.count===0?'Strumming continuously · stroke '+runtime.stroke:'Running '+runtime.phase+' · stroke '+runtime.stroke+' of '+runtime.count):runtime.phase==='timing fault'?'Timing interrupted. Output off; prepare again.':invalid||(prepared?'Ready to sweep.':'Ready. Sweep once will move to Start first.');
  status.textContent=(message?message+' ':'')+reason;
  el('tune-command').textContent=runtime?.pair_mask?'Two-servo test · '+runtime.phase:runtime?.enabled?'Commanded '+angleText(runtime.command_us)+' · '+runtime.phase+(runtime.phase==='holding'?' · '+Math.ceil(runtime.remaining_ms/1000)+' s hold remaining':''):'Servo output off.';
  for(const id of ['servo-angle','servo-angle-slider','arc-start','arc-end'])el(id).disabled=!loaded||pending||!!active()||changingView;
  for(const [id,delta] of [['angle-minus15',-15],['angle-minus5',-5],['angle-plus5',5],['angle-plus15',15]]){
    const from=holding()?runtime.command_us:Number(el('tune-pulse').value);
    const angle=degrees(from)+delta;el(id).disabled=!ready()||angle<0||angle>180||!inTravel(pulseFor(angle));
  }
  const simple=a[4]===0?'direct':a[4]===1&&[100,250,500].includes(a[5])?String(a[5]):'custom';
  el('simple-sweep').value=simple;el('simple-sweep').disabled=pending||!!active()||!loaded;
  el('swap-sweep').disabled=pending||!!active()||!loaded||!!invalid;
  for(const key of ['move','minus25','plus25','minus5','plus5'])el('tune-'+key).disabled=!ready();
  for(const key of fields.slice(0,4))el('teach-'+key).disabled=!ready()||!holding();
  const draftAngles=angleDraft();
  el('angle-calibration-status').textContent=!anglesValid(draftAngles)?'Use two different whole-number commands between 500 and 2500 µs.':
    !same(draftAngles,angleReferences)?'Unsaved references. Save to apply them; the existing arc keeps its physical commands.':
    anglesSaved?'Angle references saved on the ESP32.':'Nominal defaults; physical angles have not been calibrated.';
  for(const id of ['angle-zero-us','angle-180-us'])el(id).disabled=pending||!!active()||!loaded;
  for(const id of ['angle-set-zero','angle-set-180'])el(id).disabled=!ready()||!holding();
  el('angle-save').disabled=pending||!!active()||!connected||!loaded||!anglesValid(draftAngles);
  el('angle-recall').disabled=pending||!!active()||!loaded;
  el('tune-prepare-reason').textContent=!ready()?reason:invalid||(prepared?'At Start. Ready to sweep to End.':'Sweep once positions at Start before crossing to End.');
  el('tune-prepare').disabled=!ready()||!!invalid;
  el('tune-once').disabled=!ready()||!!invalid;
  el('tune-repeat').disabled=!ready()||!!invalid||duration(a,a[8])>120000;
  el('tune-repeat').textContent='Strum × '+(a[8]||'?');
  const continuous=!!ticket&&runtime?.count===0&&active();
  el('tune-continuous').textContent=continuous?'Stop strumming':'Strum continuously';
  el('tune-continuous').disabled=continuous?pending:(!ready()||!!invalid);
  if(!invalid&&duration(a,a[8])>120000)el('tune-validation').textContent+=' Shorten the sequence to 120 seconds or less.';
  el('tune-reconnect').disabled=pending||!connected||!!runtime?.recovering;
  el('tune-reconnect').hidden=!!runtime?.available&&!runtime?.error&&!runtime?.recovering;
  el('tune-disable-startup').disabled=pending||!connected;
  el('tune-save').disabled=pending||!connected||!loaded||!!invalid;
  el('tune-recall').disabled=pending||!saved;
  el('tune-undo').disabled=pending||!undo.length;
  controls.forEach(n=>n.disabled=pending||!!active()||!loaded);
  el('tune-duration').disabled=pending||!!active()||!loaded||a[4]===0;
  el('tune-saved').textContent=!loaded?'Reading saved regions...':same(a,saved)?(validation(a)?'No saved string calibration yet.':'Saved settings loaded.'): 'Unsaved edits. Save explicitly to keep them after restart.';
  for(const [key,values] of [['low',a.slice(0,2)],['high',a.slice(2,4)]]) {
    const good=values.every(n=>Number.isFinite(n)&&n>=500&&n<=2500);
    el('tune-'+key+'-plot').setAttribute('x',15+(Math.min(...values)-500)*.485);
    el('tune-'+key+'-plot').setAttribute('width',good?Math.abs(values[1]-values[0])*.485:0);
  }
  const marker=el('tune-position-plot'), x=15+((runtime?.command_us||1500)-500)*.485;
  marker.setAttribute('x1',x);marker.setAttribute('x2',x);marker.setAttribute('visibility',runtime?.enabled?'visible':'hidden');
}
async function request(url,headers=null) {
  const abort=new AbortController(), timer=setTimeout(()=>abort.abort(),url==='/motor/arm'?3500:900);
  try {
    const response=await fetch(url,{cache:'no-store',signal:abort.signal,...(headers?{method:'POST',headers:{'X-Setup-Request':'1','X-Servo-Channel':String(channel),...headers}}:{})});
    const text=await response.text(); if(!response.ok)throw Error(text||'Request failed');return text;
  } finally { clearTimeout(timer); }
}
function cancelLocal(invalidate=true) { el('pair-rail-enable').checked=false; if(invalidate)++epoch;ticket=null;clearTimeout(renewal);renewal=null;enable.checked=false; }
async function stop(text='Stopped. Output off.') { cancelLocal();message=text;render();try{await request('/motor/stop',{});}catch{} }
async function renew(token) {
  if(ticket!==token)return;
  try { await request('/strum/keepalive',{'X-Strum-Ticket':token}); if(ticket===token)renewal=setTimeout(()=>renew(token),350); }
  catch {
    if(ticket!==token)return;
    if(runtime?.chord_active){
      try{
        const ended=JSON.parse(await request('/strum/state'));
        if(ticket!==token)return;
        if(!ended.session&&!ended.chord_active&&['complete','stopped'].includes(ended.chord_phase)){
          runtime=ended;cancelLocal();message=ended.chord_message;render();return;
        }
      }catch{}
    }
    if(ticket===token)await stop('Connection interrupted. Re-enable and prepare again.');
  }
}
async function arm(e) {
  if(ticket)return ticket;
  if(window.stopInstrumentForStrum)await window.stopInstrumentForStrum();
  if(e!==epoch||document.hidden||!enable.checked)throw Error('Action cancelled.');
  const result=JSON.parse(await request('/strum/arm',{}));
  if(e!==epoch||document.hidden||!enable.checked) { await request('/motor/stop',{}); throw Error('Action cancelled.'); }
  if(!/^[0-9a-f]{8}$/.test(result.ticket))throw Error('Invalid session.');
  ticket=result.ticket;renew(ticket);return ticket;
}
async function action(fn) {
  if(pending||document.hidden)return;
  pending=true;message='';const e=++epoch;render();
  try { await fn(e); if(e!==epoch)await request('/motor/stop',{}); }
  catch(error) { if(e===epoch)await stop(error.message); }
  finally { pending=false;await poll();render(); }
}
async function move(pulse) {
  if(!ready())return;
  if(!inTravel(pulse)){message='Enter an angle from 0° to 180°.';render();return;}
  el('tune-pulse').value=String(pulse);syncAngle();
  await action(async e=>{const t=await arm(e);if(e!==epoch)return;await request('/strum/position',{'X-Strum-Ticket':t,'X-Strum-Position':[pulse,200,1].join(',')});});
}
async function nudge(delta) {
  if(!ready())return;
  if(!holding()) {
    const value=Number(el('tune-pulse').value)+delta;
    if(inTravel(value))el('tune-pulse').value=String(value);
    return move(value);
  }
  const value=runtime.command_us+delta;
  if(!inTravel(value)){message='Command endpoint reached.';render();return;}
  await action(async e=>{const t=await arm(e);if(e!==epoch)return;await request('/strum/nudge',{'X-Strum-Ticket':t,'X-Strum-Nudge':[Math.abs(delta),delta>0?1:0,0].join(',')});el('tune-pulse').value=String(value);syncAngle();});
}
async function strum(count) {
  if(!ready()||validation())return;
  const a=read(), start=region(a)[0], preparedBeforeArm=holding()&&runtime.command_us===start;
  if(count!==0&&duration(a,count)>120000)return;
  await action(async e=>{
    const t=await arm(e);
    const current=()=>e===epoch&&ticket===t&&enable.checked&&!document.hidden;
    if(!current())return;
    if(!preparedBeforeArm) {
      message='Moving to Start…';render();
      await request('/strum/position',{'X-Strum-Ticket':t,'X-Strum-Position':[start,200,1].join(',')});
      let prepared=false;
      for(let attempts=0;attempts<30&&current();++attempts) {
        const r=JSON.parse(await request('/strum/state'));
        if(!current())return;
        if(!r.session||r.error)throw Error('Positioning was interrupted.');
        if(r.phase==='holding'&&r.enabled&&!r.pending&&r.command_us===start){prepared=true;break;}
        await new Promise(resolve=>setTimeout(resolve,100));
      }
      if(!current())return;
      if(!prepared)throw Error('Could not prepare the start position.');
      // The page has no shaft feedback. Allow settling time after the commanded
      // position is held, then verify that this session still owns that command.
      await new Promise(resolve=>setTimeout(resolve,500));
      if(!current())return;
      const r=JSON.parse(await request('/strum/state'));
      if(!current())return;
      if(!r.session||r.error||!r.enabled||r.pending||r.phase!=='holding'||r.command_us!==start)
        throw Error('Start position was interrupted.');
    }
    message='';
    await request('/strum/start',{'X-Strum-Ticket':t,'X-Strum-Config':a.join(','),'X-Strum-Count':String(count)});
  });
}
async function poll() {
  if(polling||document.hidden||window.bluesRunning?.())return;polling=true;const e=epoch;
  try { const r=JSON.parse(await request('/strum/state'));if(e!==epoch)return;
    if(typeof r.available!=='boolean'||typeof r.phase!=='string')throw Error('Invalid status');
    runtime=r;connected=true;
    if(testMode==='pair'){
      try{const rail=JSON.parse(await request('/motor/state'));if(e!==epoch)return;railState=rail;}
      catch{railState=null;}
    }
    if(Number.isInteger(r.channel)&&r.channel!==channel&&!pending){cancelLocal();loaded=false;await load();message='Servo selection changed. Enable the selected servo to test.';}
    if(ticket&&!r.session&&!pending){cancelLocal();message=['complete','stopped'].includes(r.chord_phase)?r.chord_message:'Tuning session ended. Re-enable to continue.';}
  } catch { if(e===epoch){connected=false;if(ticket)await stop('Connection interrupted.');} }
  finally { polling=false;render(); }
}
function unpack(s) { return [...s.low,...s.high,s.profile,s.duration_ms,s.dwell_ms,s.pause_ms,s.repeats,s.reverse,s.target]; }
function initialArc(a) {
  if(a.slice(0,4).some(Boolean))return a;
  const draft=[...a];draft[0]=pulseFor(80);draft[1]=pulseFor(100);
  draft[9]=draft[0]>draft[1]?1:0;draft[10]=0;
  return draft;
}
function applySettings(s){
  channel=s.channel??0;if(!Number.isInteger(channel)||channel<0||channel>5)throw Error('Invalid servo channel');
  applyAngles(s);applyTravel(s);saved=unpack(s);undo=[];loaded=true;apply(initialArc(saved));
}
async function load() {
  try { applySettings(JSON.parse(await request('/strum/settings')));await loadPairSettings(); }
  catch {message='Could not read saved settings. Reload the page before tuning.';render();}
}
el('servo-test-mode').addEventListener('change',async()=>{
  const mode=el('servo-test-mode').value;if(!['single','pair','music'].includes(mode)||mode===testMode||pending)return;
  if(window.cancelMusicPlayback)window.cancelMusicPlayback();
  const e=epoch+1;await stop('');if(epoch!==e)return;testMode=mode;message='';if(mode==='pair')await loadPairSettings();render();if(mode==='music'&&window.refreshMusicPlayback)window.refreshMusicPlayback();
});
for(let i=0;i<6;i++)el('pair-servo-'+i).addEventListener('change',()=>{message='';render();});
el('pair-duration').addEventListener('change',()=>{message='';render();});
el('pair-prepare').onclick=async()=>{
  if(testMode!=='pair'||!canAct()||pairProblem())return;
  const mask=pairMask(),duration=Number(el('pair-duration').value);
  await action(async e=>{
    await loadPairSettings();if(e!==epoch)return;if(pairProblem())throw Error(pairProblem());
    const t=await arm(e);if(e!==epoch||testMode!=='pair')return;
    await request('/strum/pair/prepare',{'X-Strum-Ticket':t,'X-Pair-Config':[mask,duration].join(',')});
  });
};
function startPair(count){
  if(testMode!=='pair'||!canAct()||!ticket||!runtime?.pair_ready||runtime.pair_mask!==pairMask())return;
  const t=ticket;return action(async e=>{if(e!==epoch)return;await request('/strum/pair/start',{'X-Strum-Ticket':t,'X-Strum-Count':String(count)});});
}

el('pair-chord').addEventListener('change',()=>{message='';render();});
el('pair-rail-enable').addEventListener('change',()=>{if(!el('pair-rail-enable').checked&&runtime?.chord_active)stop();else render();});
el('pair-chord-once').onclick=async()=>{
  if(testMode!=='pair'||!canAct()||pairProblem()||chordProblem()||!el('pair-rail-enable').checked)return;
  const slot=el('pair-chord').value,mask=pairMask(),duration=Number(el('pair-duration').value);
  await action(async e=>{
    clearTimeout(renewal);renewal=null;ticket=null;
    if(window.stopInstrumentForStrum)await window.stopInstrumentForStrum();
    await request('/motor/stop',{});
    const current=()=>e===epoch&&!document.hidden&&enable.checked&&el('pair-rail-enable').checked;
    if(!current())return;
    const armed=JSON.parse(await request('/motor/arm',window.slideHeaders?.(slot) || {}));
    if(!current())return;
    if(!/^[0-9a-f]{8}$/.test(armed.ticket))throw Error('Invalid rail session.');
    const started=JSON.parse(await request('/strum/chord',{'X-Motor-Ticket':armed.ticket,'X-Note-Slot':slot,'X-Pair-Config':[mask,duration].join(',')}));
    if(!current())return;
    if(started.ticket!==armed.ticket)throw Error('Invalid sequence session.');
    ticket=started.ticket;renew(ticket);
  });
};
el('pair-once').onclick=()=>startPair(1);
el('pair-continuous').onclick=()=>pairContinuous()?stop('Both servos stopped.'):startPair(0);
el('servo-select').addEventListener('change',async()=>{
  const next=Number(el('servo-select').value);if(next===channel||pending||next<0||next>5)return;
  await action(async e=>{
    cancelLocal(false);await request('/motor/stop',{});if(e!==epoch)return;
    const settings=JSON.parse(await request('/strum/select',{'X-Servo-Channel':String(next)}));
    if(e!==epoch)return;runtime=null;applySettings(settings);
    message='Servo '+(channel+1)+' selected. Enable it to test.';
  });
});
controls.forEach(n=>n.addEventListener('change',()=>{remember();message='';render();}));
enable.addEventListener('change',()=>{message='';if(!enable.checked)stop();else render();});
el('tune-move').onclick=()=>move(Number(el('tune-pulse').value));
function editArc() {
  const values=['arc-start','arc-end'].map(id=>el(id).value===''?0:pulseFor(Number(el(id).value)));
  el('tune-low-a').value=values[0]?String(values[0]):'';
  el('tune-low-b').value=values[1]?String(values[1]):'';
  // The main editor describes this servo's single-string arc. Legacy paired
  // regions remain available in saved settings until the new arc is saved.
  el('tune-high-a').value=el('tune-high-b').value='';
  el('tune-target').value='0';
  el('tune-reverse').value=values[0]&&values[1]&&values[0]>values[1]?'1':'0';
  remember();message='';render();
}
for(const id of ['arc-start','arc-end'])el(id).addEventListener('input',editArc);
for(const id of ['angle-zero-us','angle-180-us'])el(id).addEventListener('input',()=>{message='';render();});
for(const [id,input] of [['angle-set-zero','angle-zero-us'],['angle-set-180','angle-180-us']])el(id).onclick=()=>{
  if(ready()&&holding()){el(input).value=String(runtime.command_us);message='';render();}
};
el('angle-recall').onclick=()=>{el('angle-zero-us').value=String(angleReferences[0]);el('angle-180-us').value=String(angleReferences[1]);message='Active references restored; no movement.';render();};
el('angle-save').onclick=async()=>{
  const a=angleDraft();if(!anglesValid(a)||pending||active()||!loaded)return;
  await action(async()=>{
    cancelLocal(false);await request('/motor/stop',{});
    const s=JSON.parse(await request('/strum/angles',{'X-Servo-Angles':a.join(',')}));
    applyAngles(s);applyTravel();
    message='Angle references saved. Existing arc commands are unchanged; their degree labels have been updated.';
  });
};
for(const [key,delta] of [['minus25',-25],['plus25',25],['minus5',-5],['plus5',5]])el('tune-'+key).onclick=()=>nudge(delta);
for(const key of fields.slice(0,4))el('teach-'+key).onclick=()=>{
  if(!ready()||!holding())return;
  if(read()[10]===0&&(key==='low-a'||key==='low-b')){
    const a=read(), edge=a[0]&&a[1]?region(a):a.slice(0,2);
    edge[key==='low-a'?0:1]=runtime.command_us;
    el('tune-low-a').value=String(edge[0]||'');el('tune-low-b').value=String(edge[1]||'');
    el('tune-reverse').value=edge[0]&&edge[1]&&edge[0]>edge[1]?'1':'0';
  }else el('tune-'+key).value=String(runtime.command_us);
  remember();render();
};
el('tune-prepare').onclick=()=>{if(!validation())move(region()[0]);};
el('tune-once').onclick=()=>strum(1);
el('tune-repeat').onclick=()=>strum(read()[8]);
el('tune-continuous').onclick=()=>runtime?.count===0&&active()?stop('Continuous strumming stopped.'):strum(0);
el('tune-reconnect').onclick=()=>action(async()=>{cancelLocal(false);await request('/servo/retry',{});message='Connection check requested. Re-enable tuning after it succeeds.';});
el('tune-disable-startup').onclick=()=>action(async()=>{cancelLocal(false);await request('/calibration/disable',{});message='Startup slide calibration disabled and saved. Re-enable tuning when ready.';});
el('tune-save').onclick=async()=>{
  if(validation()||pending||!loaded)return;const a=read();
  await action(async()=>{cancelLocal(false);await request('/motor/stop',{});const s=JSON.parse(await request('/strum/save',{'X-Strum-Config':a.join(',')}));saved=unpack(s);message='Arc saved. Re-enable the servo to test.';});
};
el('tune-recall').onclick=()=>{if(saved){undo.push(read());apply(initialArc(saved));message='Recalled; no movement.';render();}};
el('tune-undo').onclick=()=>{if(undo.length){apply(undo.pop());message='Edit undone; no movement.';render();}};
el('stop').addEventListener('click',()=>{cancelLocal();message='Stopped.';render();});
function leave() { if(ticket||pending){cancelLocal();fetch('/motor/stop',{method:'POST',headers:{'X-Setup-Request':'1'},keepalive:true}).catch(()=>{});}enable.checked=false;render(); }
window.addEventListener('blur',leave);window.addEventListener('pagehide',leave);
document.addEventListener('visibilitychange',()=>{if(document.hidden)leave();else poll();});
async function networkStatus() {
  if(document.hidden||window.bluesRunning?.())return;
  try {
    const state=JSON.parse(await request('/network/state'));
    el('network-state').textContent=state.station_connected ? 'Live diagnostics on wahoo: '+state.diagnostic_url+' (read only). Setup Wi-Fi accepts two devices.' : 'wahoo is not connected. Setup Wi-Fi still works for two devices.';
  } catch {el('network-state').textContent='Live diagnostic address unavailable. Setup controls remain on this page.';}
}

function editAngle(input) {
  const value=input.value===''?NaN:Number(input.value);
  el('tune-pulse').value=Number.isFinite(value)?String(pulseFor(value)):'';
  if(input.id==='servo-angle-slider')el('servo-angle').value=input.value;
  else el('servo-angle-slider').value=input.value;
  message='';render();
}
for(const id of ['servo-angle','servo-angle-slider'])el(id).addEventListener('input',()=>editAngle(el(id)));
el('tune-pulse').addEventListener('change',()=>{syncAngle();render();});
for(const [id,delta] of [['angle-minus15',-15],['angle-minus5',-5],['angle-plus5',5],['angle-plus15',15]])el(id).onclick=()=>{
  if(!ready())return;
  const from=holding()?runtime.command_us:Number(el('tune-pulse').value), angle=degrees(from)+delta;
  if(angle<0||angle>180)return;
  return move(pulseFor(angle));
};
el('simple-sweep').addEventListener('change',()=>{
  const value=el('simple-sweep').value;
  if(value==='custom')return;
  el('tune-profile').value=value==='direct'?'0':'1';
  if(value!=='direct')el('tune-duration').value=value;
  remember();message='';render();
});
el('swap-sweep').onclick=()=>{if(!pending&&!active()&&!validation()){el('tune-reverse').value=read()[9]?'0':'1';remember();message='Direction reversed. Go to the new start before strumming.';render();}};
async function switchView(next) {
  if(activeView===next||changingView)return;
  if(window.cancelMusicPlayback)window.cancelMusicPlayback();
  changingView=true;el('servo-tab').disabled=el('slider-tab').disabled=true;render();
  try {
    await stop('');
    if(window.stopInstrumentForStrum)await window.stopInstrumentForStrum('Controls switched. Enable controls when ready.');
    activeView=next;
    el('servo-view').hidden=next!=='servo';el('slider-view').hidden=next!=='slider';
    el('servo-tab').setAttribute('aria-selected',String(next==='servo'));
    el('slider-tab').setAttribute('aria-selected',String(next==='slider'));
    window.showBluesPattern?.();
  } finally {
    changingView=false;el('servo-tab').disabled=el('slider-tab').disabled=false;message='';render();
  }
}
el('servo-tab').onclick=()=>switchView('servo');el('slider-tab').onclick=()=>switchView('slider');

window.stopServoForMusic=()=>stop('');
render();load();poll();setInterval(poll,250);networkStatus();setInterval(networkStatus,5000);
})();
