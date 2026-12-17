(() => {
'use strict';
const format = 'SlideGuitar-calibration';
const invalid = 'Invalid or incompatible calibration file. Choose an original SlideGuitar backup.';
const check = ok => { if (!ok) throw Error(invalid); };
const range = (n, lo, hi) => Number.isInteger(n) && n >= lo && n <= hi;
const pulse = n => range(n, 500, 2500);
const pair = (a,b) => pulse(a) && pulse(b) && a !== b;
const blank = () => [1,-1,-1,-1,-1,...Array(78).fill(0)].join(',');

// Six rows, channel 0 first. Zeros preserve unset references and untaught arcs.
function decode(data) {
  check(typeof data === 'string' && data.length < 512);
  const v = data.split(',').map(Number);
  check(v.length === 83 && v[0] === 1 && v.join(',') === data);
  const chords = v.slice(1,5);
  check(chords.every(n => range(n,-1,2147483647)));
  const servos = [];
  for (let channel=0; channel<6; channel++) {
    const base=5+channel*13;
    const angles=v.slice(base,base+2), arc=v.slice(base+2,base+13);
    check(angles.every(x=>x===0) || pair(...angles));
    if (arc.some(x=>x!==0)) {
      const [a,b,c,d,profile,duration,dwell,pause,count,reverse,target]=arc;
      const low=pair(a,b), high=pair(c,d);
      check((low || (a===0 && b===0)) && (high || (c===0 && d===0)));
      check(!low || !high || Math.max(a,b)<Math.min(c,d) || Math.max(c,d)<Math.min(a,b));
      check(range(target,0,2) && (target===1 || low) && (target===0 || high));
      check(range(profile,0,2) && range(duration,20,2000) && range(dwell,100,2000) &&
            range(pause,0,5000) && range(count,1,20) && range(reverse,0,1));
    }
    servos.push({channel,angles,arc});
  }
  let hash=2166136261;
  for (const c of data) hash=Math.imul(hash^c.charCodeAt(0),16777619)>>>0;
  return {format,version:1,chords,servos,checksum:hash.toString(16).padStart(8,'0')};
}

function parseFile(text) {
  check(typeof text==='string' && text.length<=8192);
  try {
    const file=JSON.parse(text);
    const data=[file.version,...file.chords,...file.servos.flatMap(s=>[...s.angles,...s.arc])].join(',');
    // Compare against our exact export schema, rejecting duplicate keys, extra data,
    // numeric strings, reordered channels and accidental edits, including the checksum.
    check(JSON.stringify(decode(data))===text.replace(/\s/g,'') && file.format===format);
    return data;
  } catch { throw Error(invalid); }
}
if (typeof module!=='undefined' && module.exports) module.exports={decode,parseFile,blank};
if (typeof document==='undefined') return;
const el=id=>document.getElementById('cal-'+id);
const status=message=>{ el('status').textContent=message; };
const route='/calibration/data';
let pending=null, busy=false;
function lock(value) {
  busy=value;
  for (const name of ['choose','download','reset','cancel','ack']) el(name).disabled=value;
  el('apply').disabled=value || !pending || !el('ack').checked;
}
function cancel() {
  pending=null;
  el('preview').hidden=true;
  el('ack').checked=false;
  status('');
  lock(false);
}
async function read() {
  const r=await fetch(route,{cache:'no-store',signal:AbortSignal.timeout(5000)});
  if (!r.ok) throw Error('Cannot read saved calibration. Reconnect and try again.');
  const snapshot=await r.json();
  if (snapshot.revision!=='unreadable') check(decode(snapshot.data).checksum===snapshot.revision);
  return snapshot;
}
async function run(task) {
  if (busy) return;
  lock(true);
  try { await task(); }
  catch (e) { status(e.message); }
  finally { lock(false); }
}
el('download').onclick=()=>run(async()=>{
  const {data}=await read();
  if (!data) throw Error('Could not read all saved values. No backup created.');
  const file=decode(data);
  const url=URL.createObjectURL(new Blob([JSON.stringify(file,null,2)],{type:'application/json'}));
  const link=document.createElement('a');
  link.href=url;
  link.download='SlideGuitar-calibration-'+new Date().toISOString().slice(0,19).replace(/:/g,'-')+'.json';
  document.body.append(link);
  link.click();
  link.remove();
  setTimeout(()=>URL.revokeObjectURL(url),30000);
  status('Download requested. Check your saved file before resetting.');
});
function summary(file) {
  const arcs=file.servos.filter(s=>s.arc.some(Boolean)).map(s=>s.channel+1);
  const refs=file.servos.filter(s=>s.angles[0]).length;
  return 'Taught servos — '+(arcs.join(', ')||'none')+'\nCustom angle references — '+refs+
    '\nChord counts (I, IV, V, ♭III) — '+file.chords.map(n=>n<0?'unset':n).join(', ');
}
async function review(file) {
  const reset=!file;
  if (file && file.size>8192) throw Error(invalid);
  const data=reset?blank():parseFile(await file.text());
  const old=await read();
  const current=old.data?summary(decode(old.data)):'Saved calibration could not be read.';
  el('title').textContent=reset?'Clear all saved calibration?':'Replace saved calibration?';
  el('summary').textContent='On this ESP32\n'+current+'\n\n'+
    (reset?'All saved arcs, angle references and chords will be cleared.':'From this file\n'+summary(decode(data)))+
    '\n\nStop motion first. The page will reload and discard unsaved edits. Check the arm mounts and calibrate the rail before moving to a chord.';
  el('apply').textContent=reset?'Clear all calibration':'Apply backup';
  el('ack').checked=false;
  el('preview').hidden=false;
  pending={data,reset,revision:old.revision};
  status('');
}
el('choose').onclick=()=>{ cancel(); el('file').value=''; el('file').click(); };
el('file').onchange=()=>{ const file=el('file').files[0]; if (file) return run(()=>review(file)); };
el('reset').onclick=()=>{ cancel(); return run(()=>review(null)); };
el('cancel').onclick=cancel;
el('ack').onchange=()=>lock(busy);
el('apply').onclick=()=>run(async()=>{
  if (!pending || !el('ack').checked) return;
  const {data,reset,revision}=pending;
  el('ack').checked=false;
  const headers={'X-Setup-Request':'1','X-Calibration-Revision':revision,
    'X-Calibration-Action':reset?'reset-v1':'restore-v1'};
  if (!reset) headers['X-Calibration-Data']=data;
  status('Saving and verifying…');
  let r;
  try {
    r=await fetch(route,{method:'POST',headers,signal:AbortSignal.timeout(6000)});
  } catch {
    throw Error('Save unconfirmed. Reconnect and download the current configuration before retrying.');
  }
  if (!r.ok) throw Error(await r.text() || 'Could not save calibration.');
  const saved=await read().catch(()=>null);
  if (saved?.data!==data) throw Error('Save unconfirmed. Check the saved configuration before using the instrument.');
  const message=reset?'Saved calibration cleared.':'Calibration restored. Check every servo before playing.';
  try { sessionStorage.setItem('sg-calibration-result',message); } catch {}
  status(message);
  location.reload();
});
try {
  const key='sg-calibration-result', message=sessionStorage.getItem(key);
  if (message) {
    sessionStorage.removeItem(key);
    document.getElementById('calibration-files').open=true;
    status(message);
    el('status').scrollIntoView({block:'center'});
  }
} catch {}
})();
