const fs=require('node:fs'),path=require('node:path'),http=require('node:http'),assert=require('node:assert/strict');
const folder=path.join(process.env.LOCALAPPDATA,'Temp','slideguitar-driver-meter-52a');
const key=fs.readFileSync(path.join(folder,'.meter-key'),'utf8').trim();
const elf='30929e4976a276a8c618ee90de7b8b362135cfb52ac575155fd03bf960d208d2';
let generation=0,active=false;
const wait=ms=>new Promise(r=>setTimeout(r,ms));
async function request(route,token='',extra=null){
 const r=await fetch('http://172.27.157.27:8080'+route,{method:extra?'POST':'GET',headers:{'X-Setup-Request':'1',...(token?{'X-Control-Token':token}:{}),...extra},signal:AbortSignal.timeout(1800)});
 if(!r.ok)throw Error(route+' failed ('+r.status+'). Check connection and control ownership.');
 const v=await r.text();return v.startsWith('{')?JSON.parse(v):v;
}
async function status(){
 const info=await request('/firmware/info');
 assert(info.elf_sha256===elf && info.version==='1.0.52-pulse','Expected repeat diagnostic missing.');
 return request('/motor/state');
}
function idle(m){
 assert(!m.running&&!m.busy&&!m.auto_calibration&&!m.faulted&&!m.servo_enabled&&!m.midi_enabled&&m.encoder_ok&&m.mode==='uncalibrated'&&!m.boot_calibration_ms,'Controller not idle.');
}
async function pulse(direction){
 const g=generation;
 const check=()=>assert(g===generation,'Cancelled.');
 let token='',sent=false;
 const first=await status();idle(first);
 assert(!first.meter_wait,'Cooling down. Wait two seconds.');
 assert(!(await request('/access/state')).occupied,'Another page has control.');
 check();
 try{
  token=(await request('/access/session','',{})).token;check();
  assert((await request('/access/claim',token,{})).owns_control,'Control unavailable.');
  await wait(580);check();
  const m=await request('/motor/state');idle(m);check();
  assert(m.clock_us>first.clock_us&&m.meter_seq===first.meter_seq&&!m.cooldown_ms&&!m.meter_wait);
  const auth={'X-Driver-Only':key};
  const a=await request('/motor/arm',token,auth);check();
  assert(/^[0-9a-fA-F]{8}$/.test(a.ticket));
  sent=true;
  await request('/meter/pulse',token,{...auth,'X-Motor-Ticket':a.ticket,'X-Motor-Direction':String(direction)});
  for(let i=0;i<12;i++){
   await wait(120);check();
   const last=await request('/motor/state');
   assert(last.meter_seq===m.meter_seq+1,'Unexpected pulse ID.');
   if(!last.running){
    const msg=(direction===1?'Forward':'Reverse')+' #'+last.meter_seq+' • '+last.meter_ms+' ms • counts '+m.position_counts+' to '+last.position_counts;
    console.log(msg);idle(last);
    assert(last.meter_ms>=1000&&last.meter_ms<1100,msg+' • interrupted, check encoder signals');
    return msg;
   }
  }
  throw Error('Stop was not verified.');
 } finally{
  try{if(sent)await request('/motor/stop',token,{});}
  finally{if(token)await request('/access/release',token,{});}
 }
}
const host='127.0.0.1:8772';
const html=fs.readFileSync(path.join(__dirname,'driver_meter.html'));
http.createServer(async(req,res)=>{
 res.setHeader('Cache-Control','no-store');
 res.setHeader('X-Frame-Options','DENY');
 res.setHeader('Content-Type','application/json');
 function reply(obj,code=200){res.statusCode=code;res.end(JSON.stringify(obj));}
 if(req.headers.host!==host)return reply({},403);
 try{
  if(req.method==='GET'&&req.url==='/'){
    res.setHeader('Content-Type','text/html; charset=utf-8');return res.end(html);
  }
  if(req.method==='GET'&&req.url==='/status'){
    const m=await status();
    return reply({running:m.running,count:m.position_counts,ms:m.meter_ms,seq:m.meter_seq,wait:m.meter_wait,active});
  }
  if(req.method!=='POST'||req.headers.origin!=='http://'+host||req.headers['x-meter']!=='unloaded')return reply({},403);
  if(req.url==='/stop'){
    generation++;await request('/motor/stop','',{});
    return reply({msg:'Stop sent'});
  }
  if(!['/forward','/reverse'].includes(req.url))return reply({},404);
  if(active)return reply({error:'Busy'},409);
  active=true;
  res.on('close',()=>{if(!res.writableEnded){generation++;request('/motor/stop','',{}).catch(()=>{});}});
  try{reply({msg:await pulse(req.url==='/forward'?1:-1)});}
  finally{active=false;}
 }catch(e){reply({error:e.message},409);}
}).listen(8772,'127.0.0.1',()=>console.log('Meter ready at http://'+host));
