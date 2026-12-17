'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm'),path=require('node:path');
const html=fs.readFileSync(path.join(__dirname,'../main/setup_page.html'),'utf8');
const source=fs.readFileSync(path.join(__dirname,'../main/strum_panel.js'),'utf8');
const flush=async()=>{for(let i=0;i<30;i++)await Promise.resolve();};
async function page(saved={valid:true,low:[1200,1300],high:[1600,1700],profile:0,duration_ms:200,dwell_ms:250,pause_ms:500,repeats:5,reverse:0,target:2}) {
 const elements=new Map(),listeners={},timers=new Map(),calls=[],gates=new Map();let id=0,offline=false,rejectTravel=false,rejectAngles=false,rejectRenew=false;
 const el=id=>{assert(html.includes('id="'+id+'"'),id);if(!elements.has(id))elements.set(id,{id,value:'',checked:false,disabled:false,textContent:'',listeners:{},setAttribute(){},addEventListener(k,f){this.listeners[k]=f;}});return elements.get(id);};
 el('pair-chord').value='1';el('tune-pulse').value='1500';el('pair-servo-0').checked=el('pair-servo-1').checked=true;el('pair-duration').value='250';
 const banks={0:saved,1:{...saved,channel:1,low:[0,0],high:[0,0],target:0},2:{...saved,channel:2,low:[0,0],high:[0,0],target:0}};
 for(let c=3;c<6;c++)banks[c]={...saved,channel:c,low:[0,0],high:[0,0],target:0};
 const state={channel:0,session:false,phase:'off',command_us:0,stroke:0,count:0,available:true,enabled:false,pending:false,error:0,remaining_ms:30000};
 const rail={calibrated:true,encoder_ok:true,faulted:false,running:false,busy:false,max_counts:2300,mode:'ready',notes:[2200,1300,1000,1800]};
 const document={hidden:false,getElementById:el,addEventListener(k,f){listeners[k]=f;}};
 const context=vm.createContext({document,window:{addEventListener(k,f){listeners[k]=f;},async stopInstrumentForStrum(){calls.push({url:'local-stop'});}},AbortController,console,
  setTimeout(f,ms){if(ms===100||ms===500){Promise.resolve().then(f);return ++id;}timers.set(++id,{f,ms});return id;},clearTimeout(i){timers.delete(i);},setInterval(f,ms){if(ms===250)listeners.poll=f;else listeners.network=f;},
  async fetch(url,options={}){calls.push({url,options});if(offline)throw Error('Offline');if(gates.has(url))await gates.get(url);
   if(url==='/strum/keepalive'&&rejectRenew)return {ok:false,text:async()=> 'Session ended'};
   let data='OK';if(url==='/strum/settings')data=saved;
   if(url==='/strum/select'){const channel=Number(options.headers['X-Servo-Channel']);saved=banks[channel];state.channel=channel;state.session=false;state.phase='off';state.enabled=false;data=saved;}if(url==='/strum/state')data={...state};
   if(url==='/strum/pair/settings')data={servos:[0,1,2,3,4,5].map(channel=>{const b=banks[channel],r=b.target===1?b.high:b.target===2?[...b.low,...b.high]:b.low;return {channel,valid:r.every(x=>x>=1000&&x<=2000)&&Math.min(...r)!==Math.max(...r),start_us:b.reverse?Math.max(...r):Math.min(...r),end_us:b.reverse?Math.min(...r):Math.max(...r),angle_zero_us:b.angle_zero_us||500,angle_180_us:b.angle_180_us||2500};})};
   if(url==='/strum/pair/prepare'){state.pair_mask=Number(options.headers['X-Pair-Config'].split(',')[0]);state.pair_ready=false;state.enabled=true;state.phase='holding';}
   if(url==='/strum/pair/start'){state.phase='sweeping';state.pair_ready=false;state.count=Number(options.headers['X-Strum-Count']??1);state.stroke=1;}
   if(url==='/motor/state')data={...rail};
   if(url==='/motor/arm')data={ticket:'12345678'};
   if(url==='/strum/chord'){data={ticket:'12345678'};state.session=true;state.chord_active=true;state.chord_phase='moving rail';state.chord_message='Moving to the saved chord.';}
   if(url==='/strum/arm'){state.session=true;data={ticket:'12345678'};}
   if(url==='/strum/position'){state.command_us=Number(options.headers['X-Strum-Position'].split(',')[0]);state.enabled=true;state.phase='holding';}
   if(url==='/strum/nudge'){const a=options.headers['X-Strum-Nudge'].split(',').map(Number);state.command_us+=a[1]?a[0]:-a[0];state.phase='holding';}
   if(url==='/strum/angles'){
    if(rejectAngles)return {ok:false,text:async()=> 'Angle references were not saved.'};
    const a=options.headers['X-Servo-Angles'].split(',').map(Number);saved={...saved,angle_zero_us:a[0],angle_180_us:a[1],angles_saved:true};data=saved;
   }
   if(url==='/strum/travel'){
    if(rejectTravel)return {ok:false,text:async()=> 'Travel limits were not saved.'};
    const a=options.headers['X-Servo-Travel'].split(',').map(Number);saved={...saved,travel_min_us:a[0],travel_max_us:a[1],travel_saved:true};data=saved;
   }
   if(url==='/strum/start'){state.phase='sweeping';state.count=Number(options.headers['X-Strum-Count']);state.stroke=1;}
   if(url==='/motor/stop'){state.chord_active=false;state.session=false;state.enabled=false;state.phase='off';state.pair_mask=0;state.pair_ready=false;}
   if(url==='/strum/save'){const a=options.headers['X-Strum-Config'].split(',').map(Number);data={low:a.slice(0,2),high:a.slice(2,4),profile:a[4],duration_ms:a[5],dwell_ms:a[6],pause_ms:a[7],repeats:a[8],reverse:a[9],target:a[10]};}
   if(url==='/strum/save'){saved=data;banks[state.channel]=saved;}
   return {ok:true,text:async()=>typeof data==='string'?data:JSON.stringify(data)};
  }});
 vm.runInContext(source,context);await flush();
 // setup_page.html owns the global Stop request; this harness loads only strum_panel.js.
 const localStop=el('stop').listeners.click;el('stop').listeners.click=()=>{localStop();context.fetch('/motor/stop',{method:'POST'}).catch(()=>{});};
 const click=async id=>{await el(id).onclick();await flush();};
 const change=(id,value)=>{el(id).value=String(value);el(id).listeners.change();};
 const enable=()=>{el('tune-enable').checked=true;el('tune-enable').listeners.change();};
 return {rejectRenew:()=>rejectRenew=true,el,state,rail,calls,click,change,enable,listeners,gates,timers,document,banks,setOffline:()=>offline=true,saved:()=>saved,rejectTravel:()=>rejectTravel=true,rejectAngles:()=>rejectAngles=true};
}
(async()=>{
 let p=await page();assert.equal(p.calls.filter(x=>x.options?.method==='POST').length,0);assert.equal(p.el('tune-low-a').value,'1200');
 p.enable();assert.equal(p.el('tune-prepare').disabled,false);assert.equal(p.el('tune-once').disabled,false);
 p.change('tune-low-a',1250);assert.equal(p.calls.filter(x=>x.options?.method==='POST').length,0);
 await p.click('tune-undo');assert.equal(p.el('tune-low-a').value,'1200');
 await p.click('tune-prepare');assert.equal(p.state.command_us,1200);assert.equal(p.el('tune-once').disabled,false);
 await p.click('teach-low-a');assert.equal(p.el('tune-low-a').value,'1200');
 await p.click('tune-repeat');assert.equal(p.state.count,5);assert.equal(p.el('tune-once').disabled,true);
 const start=p.calls.find(x=>x.url==='/strum/start');assert.equal(start.options.headers['X-Strum-Count'],'5');assert.equal(start.options.headers['X-Strum-Config'],'1200,1300,1600,1700,0,200,250,500,5,0,2');
 p.state.phase='complete';p.state.enabled=false;await p.listeners.poll();assert.equal(p.el('tune-once').disabled,false);
 p.change('tune-target',1);p.change('tune-reverse',1);await p.click('tune-prepare');assert.equal(p.state.command_us,1700);
 await p.click('tune-save');assert.equal(p.state.enabled,false);assert.match(p.el('tune-saved').textContent,/Saved settings/);
 p.change('tune-high-b',1750);await p.click('tune-recall');assert.equal(p.el('tune-high-b').value,'1700');
 // Preserve the concrete NACK error and offer a stopped reconnect.
 p=await page();p.state.available=false;p.state.error=264;p.state.error_name='ESP_ERR_INVALID_RESPONSE';p.state.error_stage='PCA sleep register';await p.listeners.poll();
 assert.match(p.el('tune-status').textContent,/264/);assert.match(p.el('tune-status').textContent,/acknowledge/);assert.match(p.el('tune-status').textContent,/PCA sleep register/);
 assert.equal(p.el('tune-reconnect').disabled,false);await p.click('tune-reconnect');assert(p.calls.some(x=>x.url==='/servo/retry'));assert(!p.calls.some(x=>x.url==='/strum/position'));
 // Reversed mounting and overlap validation.
 p=await page({...{low:[1800,1700],high:[1400,1300],profile:2,duration_ms:200,dwell_ms:250,pause_ms:500,repeats:5,reverse:1,target:0}});
 p.enable();await p.click('tune-prepare');assert.equal(p.state.command_us,1800);
 p.change('tune-high-b',1750);assert.equal(p.el('tune-once').disabled,true);assert.match(p.el('tune-validation').textContent,/overlap/);
 // Stop while a delayed arm response arrives must never send a position command.
 p=await page();p.enable();let release;p.gates.set('/strum/arm',new Promise(r=>release=r));const moving=p.click('tune-prepare');await flush();
 p.el('stop').listeners.click();release();await moving;assert(!p.calls.some(x=>x.url==='/strum/position'));assert.equal(p.state.enabled,false);
 // A late start response must leave output stopped too.
 p=await page();p.enable();await p.click('tune-prepare');let releaseStart;p.gates.set('/strum/start',new Promise(r=>releaseStart=r));const striking=p.click('tune-once');await flush();
 p.el('stop').listeners.click();releaseStart();await striking;assert.equal(p.state.enabled,false);assert.equal(p.state.session,false);
 // The nearby startup preference is explicit, saved separately and never a strum command.
 p=await page();await p.click('tune-disable-startup');assert(p.calls.some(x=>x.url==='/calibration/disable'));assert(!p.calls.some(x=>x.url==='/strum/position'||x.url==='/strum/start'));
 // Lost contact and backgrounding both disarm; no delayed renewal can resurrect a session.
 p=await page();p.enable();await p.click('tune-prepare');p.setOffline();await p.listeners.poll();assert.equal(p.el('tune-enable').checked,false);assert.equal(p.el('tune-once').disabled,true);
 p=await page();p.enable();await p.click('tune-prepare');p.document.hidden=true;p.listeners.visibilitychange();await flush();assert.equal(p.state.enabled,false);
 // An empty saved arc receives real 80/100 degree defaults without saving or moving.
 p=await page({low:[0,0],high:[0,0],profile:0,duration_ms:200,dwell_ms:250,pause_ms:500,repeats:5,reverse:0,target:2});p.enable();
 assert.equal(p.el('arc-start').value,'80');assert.equal(p.el('arc-end').value,'100');
 assert.equal(p.el('tune-prepare').disabled,false);assert.equal(p.el('tune-move').disabled,false);
 assert.equal(p.calls.filter(x=>x.options?.method==='POST').length,0);
 assert.match(p.el('tune-saved').textContent,/Unsaved/);
 await p.click('tune-once');assert.equal(p.state.command_us,1389);
 assert.equal(p.calls.find(x=>x.url==='/strum/start').options.headers['X-Strum-Config'].split(',').slice(0,2).join(','),'1389,1611');
 // Defaults follow reversed physical angle references; legacy travel does not restrict them.
 const emptyArc={low:[0,0],high:[0,0],profile:0,duration_ms:200,dwell_ms:250,pause_ms:500,repeats:5,reverse:0,target:0};
 p=await page({...emptyArc,angle_zero_us:2500,angle_180_us:500,angles_saved:true});
 assert.equal(p.el('arc-start').value,'80');assert.equal(p.el('arc-end').value,'100');assert.equal(p.el('tune-reverse').value,'1');
 assert.equal(p.calls.filter(x=>x.options?.method==='POST').length,0);
 p=await page({...emptyArc,travel_min_us:1700,travel_max_us:1900});p.enable();
 assert.equal(p.el('tune-once').disabled,false);assert.equal(p.el('arc-start').min,0);assert.equal(p.el('arc-end').max,180);
 p=await page({...emptyArc,low:[1200,0]});assert.equal(p.el('tune-low-a').value,'1200');assert.equal(p.el('tune-low-b').value,'');
 // One servo beneath one string needs only that string's two edges.
 p=await page({low:[1200,1300],high:[0,0],profile:0,duration_ms:200,dwell_ms:250,pause_ms:500,repeats:5,reverse:0,target:0});p.enable();
 assert.equal(p.el('tune-prepare').disabled,false);await p.click('tune-prepare');assert.equal(p.el('tune-once').disabled,false);
 p.change('tune-target',2);assert.equal(p.el('tune-prepare').disabled,true);assert.match(p.el('tune-validation').textContent,/both regions/);
 // Full command span works despite old saved travel; raw nudges need no exploration mode.
 p=await page({...emptyArc,travel_min_us:1000,travel_max_us:2000,travel_saved:true});p.enable();
 p.el('tune-pulse').value='500';await p.click('tune-move');assert.equal(p.state.command_us,500);
 await p.click('tune-plus25');assert.equal(p.state.command_us,525);
 assert.equal(p.calls.find(x=>x.url==='/strum/nudge').options.headers['X-Strum-Nudge'],'25,1,0');
 p.el('tune-pulse').value='2500';await p.click('tune-move');assert.equal(p.state.command_us,2500);
 await p.click('tune-plus25');assert.equal(p.state.command_us,2500);
 assert(!p.calls.some(x=>x.url==='/strum/travel'));

 // Continuous mode has an explicit Stop action and uses count zero.
 p=await page();p.enable();await p.click('tune-prepare');await p.click('tune-continuous');
 assert.equal(p.state.count,0);assert.equal(p.el('tune-continuous').textContent,'Stop strumming');
 await p.click('tune-continuous');assert.equal(p.state.enabled,false);assert.equal(p.state.session,false);
 // Degrees are a stable command scale. Editing never starts motion.
 const one={low:[1200,1300],high:[0,0],profile:1,duration_ms:250,dwell_ms:250,pause_ms:500,repeats:5,reverse:0,target:0};
 p=await page(one);p.enable();
 assert.equal(p.el('servo-angle').value,'90');assert.equal(p.el('servo-angle-min').textContent,'0°');
 await p.click('angle-plus15');assert.equal(p.state.command_us,1667);await p.click('angle-minus5');assert.equal(p.state.command_us,1611);
 p.calls.length=0;
 p.el('servo-angle').value='100';p.el('servo-angle').listeners.input();
 assert.equal(p.el('tune-pulse').value,'1611');assert(!p.calls.some(x=>x.url==='/strum/position'));
 await p.click('tune-move');assert.equal(p.state.command_us,1611);
 await p.click('teach-low-a');
 p.el('servo-angle').value='80';p.el('servo-angle').listeners.input();await p.click('tune-move');await p.click('teach-low-b');
 assert.equal(p.el('tune-low-a').value,'1611');assert.equal(p.el('tune-low-b').value,'1389');
 assert.equal(p.el('tune-reverse').value,'1');assert.equal(p.el('start-angle').textContent,'100°');assert.equal(p.el('end-angle').textContent,'80°');
 await p.click('tune-prepare');assert.equal(p.state.command_us,1611);await p.click('tune-once');assert.equal(p.state.count,1);
 // Changing tabs cancels both local ownership and the device request, with no automatic enable on return.
 await p.click('slider-tab');assert.equal(p.state.enabled,false);assert.equal(p.el('servo-view').hidden,true);assert.equal(p.el('slider-view').hidden,false);
 await p.click('servo-tab');assert.equal(p.el('servo-view').hidden,false);assert.equal(p.el('tune-enable').checked,false);
 assert.equal(p.el('tune-once').disabled,true);
 p=await page({...one,travel_min_us:650,travel_max_us:2350,travel_saved:true});
 assert.equal(p.el('servo-angle').value,'90');assert.equal(p.el('servo-angle-min').textContent,'0°');
 assert(!p.calls.some(x=>x.options?.method==='POST'));
 p.el('simple-sweep').value='100';p.el('simple-sweep').listeners.change();assert.equal(p.el('tune-profile').value,'1');assert.equal(p.el('tune-duration').value,'100');
 await p.click('swap-sweep');assert.equal(p.el('tune-reverse').value,'1');assert(!p.calls.some(x=>x.url==='/strum/position'));
 // A tab change during arming must not let the late reply start the servo.
 p=await page(one);p.enable();let releaseTab;p.gates.set('/strum/arm',new Promise(r=>releaseTab=r));
 const lateMove=p.click('tune-prepare');await flush();await p.click('slider-tab');releaseTab();await lateMove;
 assert(!p.calls.some(x=>x.url==='/strum/position'));assert.equal(p.state.enabled,false);assert.equal(p.el('slider-view').hidden,false);

 // Directly typed degrees prepare and sweep without a separate teaching step.
 const input=(p,id,value)=>{p.el(id).value=String(value);p.document.activeElement=p.el(id);p.el(id).listeners.input();p.document.activeElement=null;};
 p=await page({...one,angle_zero_us:1000,angle_180_us:2000,angles_saved:true});
 input(p,'arc-start',80);input(p,'arc-end',100);
 assert.equal(p.el('tune-low-a').value,'1444');assert.equal(p.el('tune-low-b').value,'1556');
 assert.equal(p.el('arc-start').value,'80');assert.equal(p.el('strum-arc').textContent,'80° → 100°');
 assert(!p.calls.some(x=>x.options?.method==='POST'));
 p.enable();await p.click('tune-once');
 assert.equal(p.calls.find(x=>x.url==='/strum/position').options.headers['X-Strum-Position'],'1444,200,1');
 assert.equal(p.calls.find(x=>x.url==='/strum/start').options.headers['X-Strum-Config'],'1444,1556,0,0,1,250,250,500,5,0,0');
 assert(p.calls.findIndex(x=>x.url==='/strum/position')<p.calls.findIndex(x=>x.url==='/strum/start'));
 // User-requested 0–30 arc saves and runs without any travel setup, even with legacy limits.
 p=await page({...one,travel_min_us:1000,travel_max_us:2000,travel_saved:true});
 input(p,'arc-start',0);input(p,'arc-end',30);assert.equal(p.el('tune-once').disabled,true);
 assert(!p.calls.some(x=>x.options?.method==='POST'));await p.click('tune-save');
 assert.deepEqual(p.saved().low,[500,833]);p=await page(p.saved());p.enable();await p.click('tune-once');
 assert.equal(p.calls.find(x=>x.url==='/strum/start').options.headers['X-Strum-Config'].split(',').slice(0,2).join(','),'500,833');
 // Reversed reference directions still mean Start -> End, and edits stay inert.
 p=await page({...one,angle_zero_us:2000,angle_180_us:1000,angles_saved:true});
 input(p,'arc-start',80);input(p,'arc-end',100);p.enable();await p.click('tune-once');
 assert.equal(p.state.command_us,1556);
 assert.equal(p.calls.find(x=>x.url==='/strum/start').options.headers['X-Strum-Config'],'1556,1444,0,0,1,250,250,500,5,1,0');
 assert.equal(p.el('servo-angle-min').textContent,'0°');assert.equal(p.el('servo-angle-max').textContent,'180°');
 // Saving references persists on the device, preserves the physical arc,
 // and does not arm or move. A new page uses the saved references.
 p=await page(one);input(p,'angle-zero-us',1000);input(p,'angle-180-us',2000);
 assert(!p.calls.some(x=>x.options?.method==='POST'));await p.click('angle-save');
 assert.equal(p.saved().angle_zero_us,1000);
 assert.equal(p.el('tune-low-a').value,'1200');assert.equal(p.el('arc-start').value,'36');
 assert(!p.calls.some(x=>['/strum/arm','/strum/position','/strum/start'].includes(x.url)));
 p=await page(p.saved());assert.equal(p.el('angle-zero-us').value,'1000');assert.equal(p.el('arc-end').value,'54');
 input(p,'angle-zero-us',1100);p.rejectAngles();await p.click('angle-save');
 assert.equal(p.el('arc-start').value,'36');assert.equal(p.el('tune-enable').checked,false);
 assert.match(p.el('tune-status').textContent,/not saved/);
 input(p,'angle-zero-us',2000);assert.equal(p.el('angle-save').disabled,true);
 input(p,'angle-zero-us',499);assert.equal(p.el('angle-save').disabled,true);
 // A blank, equal or out-of-range arc cannot request movement.
 p=await page(one);p.enable();input(p,'arc-start','');assert.equal(p.el('tune-once').disabled,true);
 input(p,'arc-start',80);input(p,'arc-end',80);await p.click('tune-once');assert(!p.calls.some(x=>x.url==='/strum/start'));
 input(p,'arc-end',181);assert.equal(p.el('tune-once').disabled,true);
 // Stop during automatic preparation prevents the subsequent sweep.
 p=await page(one);p.enable();let finishPosition;
 p.gates.set('/strum/position',new Promise(r=>finishPosition=r));
 const autoSweep=p.click('tune-once');await flush();p.el('stop').listeners.click();finishPosition();await autoSweep;
 assert(!p.calls.some(x=>x.url==='/strum/start'));assert.equal(p.state.enabled,false);

 // Switching stops the current servo, invalidates its ticket and restores each saved arc.
 p=await page({...emptyArc,channel:0,low:[1200,1300]});p.change('tune-low-a',1250);await p.click('tune-save');
 p.enable();await p.click('tune-continuous');assert(p.state.enabled);
 p.el('servo-select').value='1';await p.el('servo-select').listeners.change();await flush();
 assert.equal(p.state.channel,1);assert.equal(p.state.enabled,false);assert.equal(p.el('tune-enable').checked,false);
 assert.equal(p.el('arc-start').value,'80');assert.equal(p.el('arc-end').value,'100');
 p.change('tune-low-a',1500);p.change('tune-low-b',1600);await p.click('tune-save');
 const saves=p.calls.filter(x=>x.url==='/strum/save');assert.equal(saves.at(-1).options.headers['X-Servo-Channel'],'1');
 p.el('servo-select').value='2';await p.el('servo-select').listeners.change();await flush();assert.equal(p.el('arc-start').value,'80');
 p.el('servo-select').value='0';await p.el('servo-select').listeners.change();await flush();assert.equal(p.el('tune-low-a').value,'1250');
 p.el('servo-select').value='1';await p.el('servo-select').listeners.change();await flush();assert.equal(p.el('tune-low-a').value,'1500');
 assert.equal(p.el('tune-undo').disabled,true);

 // Paired tests use two independently saved arcs and an explicit settled preparation.
 const pairPage=async()=>{const q=await page(one);q.banks[1]={...one,low:[1800,1600],reverse:1};q.el('servo-test-mode').value='pair';await q.el('servo-test-mode').listeners.change();await flush();q.enable();return q;};
 p=await page(one);p.el('servo-test-mode').value='pair';await p.el('servo-test-mode').listeners.change();p.enable();
 assert.equal(p.el('pair-prepare').disabled,true);assert.match(p.el('pair-status').textContent,/Save/);
 p=await pairPage();assert.equal(p.el('solo-controls').hidden,true);assert.equal(p.el('pair-prepare').disabled,false);
 assert.match(p.el('pair-arc-1').textContent,/117° → 99°/);assert.equal(p.el('pair-once').disabled,true);
 p.el('pair-servo-2').checked=true;p.el('pair-servo-2').listeners.change();assert.equal(p.el('pair-prepare').disabled,true);
 p.el('pair-servo-2').checked=false;p.el('pair-servo-2').listeners.change();
 await p.click('pair-prepare');assert.equal(p.state.pair_mask,3);assert.equal(p.el('pair-once').disabled,true);
 assert.equal(p.calls.find(x=>x.url==='/strum/pair/prepare').options.headers['X-Pair-Config'],'3,250');
 await p.click('pair-once');assert(!p.calls.some(x=>x.url==='/strum/pair/start'));
 p.state.pair_ready=true;await p.listeners.poll();assert.equal(p.el('pair-once').disabled,false);
 await p.click('pair-once');assert.equal(p.state.phase,'sweeping');assert.equal(p.el('pair-once').disabled,true);
 p.el('stop').listeners.click();await flush();assert.equal(p.state.pair_mask,0);assert.equal(p.state.enabled,false);
 // Save/prepare always refreshes the saved banks. Unsaved individual edits do not alter a pair.
 p=await pairPage();p.banks[1]={...one,low:[0,0]};await p.click('pair-prepare');
 assert(!p.calls.some(x=>x.url==='/strum/pair/prepare'));assert.equal(p.el('pair-prepare').disabled,true);
 // Stop and switching mode cannot allow a late paired request to leave outputs active.
 for(const endpoint of ['/strum/pair/prepare','/strum/pair/start']){
   p=await pairPage();if(endpoint.endsWith('/start')){await p.click('pair-prepare');p.state.pair_ready=true;await p.listeners.poll();}
   let releasePair;p.gates.set(endpoint,new Promise(r=>releasePair=r));const job=p.click(endpoint.endsWith('/start')?'pair-once':'pair-prepare');await flush();
   p.el('stop').listeners.click();releasePair();await job;assert.equal(p.state.enabled,false);assert.equal(p.state.pair_mask,0);
 }
 p=await pairPage();await p.click('pair-prepare');p.el('servo-test-mode').value='single';await p.el('servo-test-mode').listeners.change();
 assert.equal(p.state.enabled,false);assert.equal(p.state.pair_mask,0);assert.equal(p.el('tune-enable').checked,false);assert.equal(p.el('solo-controls').hidden,false);
 // Continuous pair start stays gated by preparation, then its own button stops both.
 p=await pairPage();assert.equal(p.el('pair-continuous').disabled,true);await p.click('pair-continuous');
 assert(!p.calls.some(x=>x.url==='/strum/pair/start'));await p.click('pair-prepare');
 assert.equal(p.el('pair-continuous').disabled,true);assert.equal(p.el('pair-continuous').textContent,'Strum both continuously');
 p.state.pair_ready=true;await p.listeners.poll();await p.click('pair-continuous');
 assert.equal(p.calls.find(x=>x.url==='/strum/pair/start').options.headers['X-Strum-Count'],'0');
 assert.equal(p.state.count,0);assert.equal(p.el('pair-continuous').textContent,'Stop strumming');
 assert.match(p.el('pair-status').textContent,/Strumming both continuously/);assert.equal(p.el('pair-once').disabled,true);
 assert.equal(p.el('pair-servo-0').disabled,true);await p.click('pair-continuous');assert.equal(p.state.enabled,false);assert.equal(p.state.pair_mask,0);
 // A late continuous start, lost contact, backgrounding and view changes all disarm.
 for(const scenario of ['late','offline','background','mode']){
   p=await pairPage();await p.click('pair-prepare');p.state.pair_ready=true;await p.listeners.poll();
   if(scenario==='late'){
     let releasePair;p.gates.set('/strum/pair/start',new Promise(r=>releasePair=r));const job=p.click('pair-continuous');await flush();p.el('stop').listeners.click();releasePair();await job;
     assert.equal(p.state.enabled,false);assert.equal(p.state.pair_mask,0);
   }else{
     await p.click('pair-continuous');
     if(scenario==='offline'){p.setOffline();await p.listeners.poll();assert.equal(p.el('tune-enable').checked,false);assert.equal(p.el('pair-continuous').disabled,true);}
     else if(scenario==='background'){p.document.hidden=true;p.listeners.visibilitychange();await flush();assert.equal(p.state.enabled,false);}
     else {p.el('servo-test-mode').value='single';await p.el('servo-test-mode').listeners.change();assert.equal(p.state.enabled,false);}
   }
 }
 // The integrated action uses a rail ticket, one chord request, and no browser-timed move/strum chain.
 p=await pairPage();await p.listeners.poll();
 assert.equal(p.el('pair-chord-once').disabled,true);
 p.el('pair-rail-enable').checked=true;p.el('pair-rail-enable').listeners.change();
 assert.equal(p.el('pair-chord-once').disabled,false);
 p.change('pair-chord',2);await p.click('pair-chord-once');
 const chord=p.calls.find(x=>x.url==='/strum/chord');
 assert.equal(chord.options.headers['X-Note-Slot'],'2');
 assert.equal(chord.options.headers['X-Pair-Config'],'3,250');
 assert.equal(chord.options.headers['X-Motor-Ticket'],'12345678');
 assert(!p.calls.some(x=>x.url==='/strum/arm'||x.url==='/notes/move'||x.url==='/strum/pair/start'));
 assert.equal(p.el('pair-chord-once').disabled,true);
 assert.match(p.el('pair-chord-status').textContent,/Moving/);
 p.state.chord_active=false;p.state.chord_phase='complete';p.state.chord_message='Chord reached. Paired strum complete.';p.state.session=false;
 await p.listeners.poll();assert.match(p.el('pair-chord-status').textContent,/complete/);assert.equal(p.el('pair-rail-enable').checked,false);
 // Normal completion racing the next renewal is not a connection fault.
 p=await pairPage();await p.listeners.poll();p.el('pair-rail-enable').checked=true;p.el('pair-rail-enable').listeners.change();
 await p.click('pair-chord-once');p.state.chord_active=false;p.state.session=false;p.state.chord_phase='complete';p.state.chord_message='Chord reached. Paired strum complete.';
 p.rejectRenew();await [...p.timers.values()].find(t=>t.ms===350).f();await flush();
 assert.match(p.el('pair-chord-status').textContent,/complete/);assert(!p.el('tune-status').textContent.includes('Connection interrupted'));
 for(const invalid of ['calibrated','encoder_ok','fault','missing']){
   p=await pairPage();if(invalid==='fault')p.rail.faulted=true;else if(invalid==='missing')p.rail.notes[0]=-1;else p.rail[invalid]=false;
   await p.listeners.poll();p.el('pair-rail-enable').checked=true;p.el('pair-rail-enable').listeners.change();
   assert.equal(p.el('pair-chord-once').disabled,true);await p.click('pair-chord-once');
   assert(!p.calls.some(x=>x.url==='/strum/chord'));
   assert.equal(p.el('pair-prepare').disabled,false); // Servo-only tests remain independent.
 }
 for(const endpoint of ['/motor/arm','/strum/chord']){
   p=await pairPage();await p.listeners.poll();p.el('pair-rail-enable').checked=true;p.el('pair-rail-enable').listeners.change();
   let releaseChord;p.gates.set(endpoint,new Promise(r=>releaseChord=r));const job=p.click('pair-chord-once');await flush();
   p.el('stop').listeners.click();releaseChord();await job;
   assert.equal(p.state.chord_active,false);assert.equal(p.state.enabled,false);
   if(endpoint==='/motor/arm')assert(!p.calls.some(x=>x.url==='/strum/chord'));
 }
 console.log('Chord/pair UI passed: explicit rail enable, saved chord/pair request, rail readiness, completion, independent servo tests and cancellation during delayed arm/start.');
 console.log('Continuous paired UI passed: prepare gate, count zero, running label, Stop button, delayed-start cancellation, lost contact, background and mode switch.');
 console.log('Paired UI passed: saved-arc validation, exact-two selection, settle gate, one sweep, refreshed calibration, Stop races and mode switching.');
 console.log('Strum phone passed: no startup/edit motion, degree calibration, direct arcs, automatic preparation, teaching, finite repeats, reversed mounting, save/recall/undo, delayed-arm Stop, connection loss and background cancellation.');
})().catch(e=>{console.error(e);process.exitCode=1;});
