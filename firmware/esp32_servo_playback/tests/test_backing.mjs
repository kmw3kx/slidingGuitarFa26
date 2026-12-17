import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
const html=fs.readFileSync(new URL('../main/setup_page.html',import.meta.url),'utf8');
const engine=html.split('// BEGIN BACKING ENGINE')[1].split('// END BACKING ENGINE')[0];
const Backing=vm.runInNewContext('// BEGIN BACKING ENGINE'+engine+'\nBluesBacking', {});
function fixture(bpm=60) {
  let now=0;
  const context={state:'running',get currentTime(){return now/1000;}};
  const player=new Backing(()=>now,()=>context);
  const bar=Math.floor(240000000/bpm),start=1000000+bar+Math.floor(bar/4);
  const state={blues_active:true,faulted:false,clock_us:1000000,blues_start_us:start,blues_bar_us:bar};
  const heard=[];
  player.context=context;player.enabled=true;
  player.voice=(kind,at,accent)=>heard.push({kind,at,accent});
  const sync=()=>player.observe({...state,clock_us:1000000+now*1000},now,now);
  sync();
  return {player,heard,state,sync,setNow:n=>{now=n;},get now(){return now;}};
}
for(const bpm of [40,60,120]) {
  const f=fixture(bpm),p=f.player,quarter=f.state.blues_bar_us/4000;
  assert.equal(p.cue().phase,'ready');
  for(let t=0;t<160000;t+=25) {
    f.setNow(t);if(t%250===0)f.sync();p.tick();
  }
  const count=f.heard.filter(e=>e.kind==='click');
  assert.equal(count.length,4,'exactly four initial clicks, no count-in on repeat');
  const firstBeat=f.state.blues_start_us/1000000-1;
  count.forEach((e,i)=>assert.ok(Math.abs(e.at-(firstBeat-(4-i)*quarter/1000))<1e-8));
  const drums=f.heard.filter(e=>e.kind==='kick'||e.kind==='snare');
  const unique=new Set(drums.map(e=>Math.round(e.at*1000000)));
  assert.equal(unique.size,drums.length,'lookahead refill never duplicates a beat');
  drums.forEach((e,i)=>{
    assert.ok(Math.abs(e.at-(firstBeat+i*quarter/1000))<1e-8,'later choruses stay on the original clock');
    assert.equal(e.kind,i%2?'snare':'kick');
  });
}
const f=fixture(),p=f.player;
const cueAt=ms=>{f.setNow(ms);f.sync();return p.cue();};
assert.equal(cueAt(1000).text,'Count in · 1 of 4 · then I');
assert.equal(cueAt(4999).beat,4);
assert.equal(cueAt(5000).chord,'I');
assert.equal(cueAt(5000).next,'IV');
assert.equal(cueAt(8000).remaining,1);
assert.equal(cueAt(9000).chord,'IV');
assert.equal(cueAt(13000).remaining,4,'bar 3 counts down to flat III in bar 4');
assert.equal(cueAt(13000).next,'♭III');
assert.equal(cueAt(17000).chord,'♭III');
assert.equal(cueAt(17000).next,'IV');
assert.equal(cueAt(17000).remaining,4);
assert.equal(cueAt(21000).remaining,8,'two IV bars count down to the next different chord');
assert.equal(cueAt(49000).chord,'V');
assert.equal(cueAt(49000).next,'I');
assert.equal(cueAt(53000).bar,1,'chorus wraps without another preparation/count-in');
p.pattern=Array(12).fill('High I');
assert.equal(cueAt(53000).next,null);
assert.match(cueAt(53000).text,/Hold High I/);
f.setNow(55000);assert.equal(p.cue().phase,'stale');
const heard=f.heard.length;p.tick();assert.equal(f.heard.length,heard,'stale data cannot generate sound');
f.sync();p.tick();assert.ok(f.heard.every(e=>e.at>=55),'late timer skips missed beats without a burst');
// Clock offset uses the least delayed recent response, not the slowest one.
const c=fixture().player; c.samples=[];
c.observe({blues_active:true,clock_us:1000000,blues_start_us:6000000,blues_bar_us:4000000},0,20);
assert.equal(c.offset,-990);
c.observe({blues_active:true,clock_us:1300000,blues_start_us:6000000,blues_bar_us:4000000},250,650);
assert.equal(c.offset,-990,'queued response does not shift the clock');
c.observe({blues_active:true,clock_us:2000000,blues_start_us:6000000,blues_bar_us:4000000},1000,1008);
assert.equal(c.offset,-996,'a faster sample refines the offset');
c.observe({blues_active:true,clock_us:NaN,blues_start_us:6000000,blues_bar_us:4000000},1100,1101);
assert.equal(c.lastAt,1008,'malformed status cannot keep audio alive');
c.observe({blues_active:false},1200,1200);
assert.equal(c.cue().phase,'idle');
// Real voice creation against a fake audio device: all scheduled sources cancel on Stop.
let now=900,sources=[],created=0;
const param=()=>({value:0,setValueAtTime(){},exponentialRampToValueAtTime(){}});
const node=()=>({connect(){},disconnect(){this.disconnected=true;}});
const audio={state:'suspended',sampleRate:48000,destination:{},currentTime:.9,
  resume:async()=>{audio.state='running';},
  createGain:()=>({...node(),gain:param()}),
  createBuffer:(_c,n)=>({getChannelData:()=>new Float32Array(n)}),
  createBiquadFilter:()=>({...node(),frequency:param()}),
  createOscillator:()=>{const s={...node(),frequency:param(),start(at){this.at=at;},stop(at){this.stopped=at??'now';}};sources.push(s);return s;},
  createBufferSource:()=>{const s={...node(),start(at){this.at=at;},stop(at){this.stopped=at??'now';}};sources.push(s);return s;}
};
const audible=new Backing(()=>now,()=>{created++;return audio;});
assert.equal(created,0,'opening the page creates no audio device');
await audible.enable('drums');assert.equal(created,1);
audible.observe({blues_active:true,clock_us:1900000,blues_start_us:6000000,blues_bar_us:4000000},900,900);
audible.tick();assert.equal(sources.length,1,'first count-in click scheduled');
assert.equal(sources[0].at,1);
audible.stop();assert.ok(sources.every(s=>s.stopped==='now'&&s.disconnected));
const previous=sources.length;now=1000;audible.tick();assert.equal(sources.length,previous);
await audible.enable('off');assert.equal(created,1);audible.tick();assert.equal(sources.length,previous);
await audible.enable('drums');
now=4950;audio.currentTime=4.95;
audible.observe({blues_active:true,clock_us:5950000,blues_start_us:6000000,blues_bar_us:4000000},now,now);
audible.tick();assert.equal(sources.length,previous+2,'first drum beat has a kick and hat');
audible.observe({blues_active:false},now,now);
assert.ok(sources.every(s=>s.stopped==='now'));
const unavailable=new Backing(()=>0,()=>{throw Error('unsupported');});
await unavailable.enable('drums');assert.match(unavailable.soundError,/Visual cues still work/);
unavailable.stop();assert.equal(unavailable.enabled,false);
console.log('Backing rhythm passed: count-in, shuffle clock at 40/60/120 BPM, three choruses without drift, repeated chords, loop cues, stale/invalid data, no catch-up bursts, audio cancellation and unavailable-browser fallback.');
