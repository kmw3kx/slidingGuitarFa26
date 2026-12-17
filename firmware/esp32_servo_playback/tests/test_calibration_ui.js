const assert=require('node:assert/strict'), fs=require('node:fs'), vm=require('node:vm');
const {decode,parseFile,blank}=require('../main/calibration_panel.js');
const raw=[1,-1,0,1200,2200,...Array.from({length:6},(_,i)=>
  [2500,500,1100+i,1500,0,0,1,200,250,500,5,i%2,0]).flat()].join(',');
const json=JSON.stringify(decode(raw),null,2);
assert.equal(parseFile(json),raw);
assert.equal(parseFile(JSON.stringify(decode(blank()))),blank());
for(const bad of ['{}','[]','{',' '.repeat(8193),json.replace('1100','1101'),
  json.replace('1100','1100.2'),json.replace('1100','"1100"'),json.replace('{','{"version":1,'),
  json.replace('"version": 1','"version": 2'),json.replace('"channel": 2','"channel": 0')])
  assert.throws(()=>parseFile(bad));
for(const bad of [raw+',1',raw.replace('2500','2501'),raw.replace('1100','1500'),
  raw.replace('2200','2147483648'),raw.replace(',200,250,',',19,250,')]) assert.throws(()=>decode(bad));
const nodes={}, get=id=>nodes[id]??={hidden:false,checked:false,disabled:false,click(){}};
let data=raw, writes=0, reloads=0, fail=false, saved;
const context={
  document:{getElementById:get,body:{append(){}},createElement(){return {click(){},remove(){}};}},
  URL:{createObjectURL(blob){saved=blob;return 'blob:test';},revokeObjectURL(){}},
  Blob, AbortSignal, setTimeout(){}, location:{reload(){reloads++;}},
  sessionStorage:{getItem(){},setItem(){}},
  fetch:async(path,opts)=>{
    assert.equal(path,'/calibration/data');
    if(opts.method==='POST'){
      if(fail)return {ok:false,text:async()=>'Stop first'};
      const h=opts.headers;
      assert.equal(h['X-Setup-Request'],'1');
      assert.equal(h['X-Calibration-Revision'],decode(data).checksum);
      writes++;data=h['X-Calibration-Action']==='reset-v1'?blank():h['X-Calibration-Data'];
    }
    return {ok:true,json:async()=>({data,revision:decode(data).checksum})};
  }
};
vm.runInNewContext(fs.readFileSync(require.resolve('../main/calibration_panel.js'),'utf8'),context);
const el=id=>get('cal-'+id);
async function apply(){el('ack').checked=true;el('ack').onchange();await el('apply').onclick();}
(async()=>{
  await el('download').onclick(); assert.equal(parseFile(await saved.text()),raw);
  await el('reset').onclick(); await el('apply').onclick(); assert.equal(writes,0);
  el('cancel').onclick(); assert(el('preview').hidden);
  await el('reset').onclick(); fail=true; await apply(); assert.equal(reloads,0);
  assert.equal(el('status').textContent,'Stop first'); assert(el('apply').disabled);
  fail=false; await apply(); assert.equal(data,blank()); assert.equal(reloads,1);
  el('choose').onclick();
  el('file').files=[{size:json.length,text:async()=>json}];
  await el('file').onchange(); await new Promise(resolve=>setImmediate(resolve));
  assert.equal(writes,1); assert(el('apply').disabled);
  await apply(); assert.equal(data,raw); assert.equal(reloads,2); assert.equal(writes,2);
  console.log('Calibration UI: JSON round-trip, invalid files, download, confirmation, cancel, conflict and restore passed.');
})().catch(e=>{console.error(e);process.exitCode=1;});
