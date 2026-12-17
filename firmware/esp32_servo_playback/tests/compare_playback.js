// Exercise the public controls and compare observable results with the frozen .50 page.
const {fixture,flush,source}=require('./test_music_ui.js');
const assert=require('node:assert/strict');
const fs=require('node:fs'),path=require('node:path');
const baseline=fs.readFileSync(path.join(__dirname,'../../esp32_servo_rail/main/music_panel.js'),'utf8');

async function observe(panel,settings){
 const f=await fixture(0,panel),e=f.elements;
 for(const arc of f.arcs)arc.valid=arc.channel!==settings.missing;
 f.window.refreshMusicPlayback();await flush();
 const {steps,mask,missing,...values}=settings;
 for(const [key,value] of Object.entries(values))e['music-'+key].value=String(value);
 for(let i=0;i<6;i++){
  e['music-servo-'+i].checked=!!(mask&(1<<i));
  if(steps)steps.forEach((bits,j)=>{e['music-pick-'+j+'-'+i].checked=!!(bits&(1<<i));});
 }
 e['music-accent-0'].checked=e['music-accent-7'].checked=true;
 e['music-pattern'].events.input();
 e['music-enable'].checked=true;e['music-enable'].onchange();
 const display=['music-play','music-duration','music-status','music-pattern-hint',
  'music-alignment-hint',...Array.from({length:6},(_,i)=>'music-servo-'+i)]
  .map(key=>{const v=e[key];return [v.disabled,v.value,v.max,v.checked,v.textContent];});
 await e['music-play'].onclick();
 const requests=f.calls.filter(c=>c.options.method==='POST').map(c=>[c.url,{...c.options.headers}]);
 return {display,requests};
}
(async()=>{
 const cases=[];
 for(let mask=0;mask<64;mask++)cases.push({pattern:0,mask,offset:mask%2?500:-500});
 for(const beats of [2,4]){
  cases.push({pattern:1,beats});
  for(const order of [0,1,2])for(const alignment of [0,50,100])
   cases.push({pattern:2,beats,order,delay:80,alignment});
 }
 for(let bpm=40;bpm<=120;bpm++){
  for(const steps of [[33,0,8,2,16,4,8,2],[3,0,0,0,0,0,0,1],[32,32,16,2,0,1,0,4]])
   cases.push({pattern:3,bpm,steps,duration:500});
 }
 cases.push({pattern:3,steps:Array(8).fill(0)},{pattern:3,steps:[32,4,0,1,0,2,1,0],missing:5});
 for(const [key,value] of [['bpm',''],['bpm',121],['offset',''],['beats',3],['delay',81],['duration',501],['alignment',101],['order',3]])
  cases.push({pattern:0,mask:1,[key]:value});
 for(const settings of cases){
  const expected=await observe(baseline,settings);
  const actual=await observe(source,settings);
  assert.deepEqual(actual,expected,JSON.stringify(settings));
 }
 console.log('Matched .50 playback controls and POST requests in '+cases.length+' cases.');
})().catch(error=>{console.error(error);process.exitCode=1;});
