// Only launch against a new, disposable local instance of tools/preview_ui.py.
const {chromium}=require('playwright');
const fs=require('node:fs'), assert=require('node:assert/strict');
const {parseFile}=require('../main/calibration_panel.js');
(async()=>{
  const port=Number(process.argv[2]);
  assert(Number.isInteger(port) && port>0);
  const origin='http://127.0.0.1:'+port;
  const browser=await chromium.launch({channel:'msedge',headless:true});
  try {
    const page=await browser.newPage({viewport:{width:390,height:844},acceptDownloads:true});
    page.setDefaultTimeout(6000);
    const errors=[];
    page.on('pageerror',e=>errors.push(e.message));
    page.on('response',r=>{if(!r.ok()) console.log(r.url(),r.status());});
    await page.goto(origin+'/ui');
    const data=async()=> (await (await page.request.get(origin+'/calibration/data')).json()).data;
    const ready=async()=>page.waitForSelector('#control-surface:not([disabled])');
    await ready();
    await page.click('#calibration-files summary');
    const before=await data();
    const pending=page.waitForEvent('download');
    await page.click('#cal-download');
    const file=await pending;
    const bytes=fs.readFileSync(await file.path());
    assert.equal(parseFile(bytes.toString()),before);
    async function confirm(){
      await page.check('#cal-ack');
      await Promise.all([page.waitForEvent('domcontentloaded'),page.click('#cal-apply')]);
      await ready();
    }
    await page.click('#cal-reset');
    await page.waitForSelector('#cal-preview');
    assert(await page.isDisabled('#cal-apply'));
    await page.click('#cal-cancel');
    assert.equal(await data(),before);
    await page.click('#cal-reset');
    await confirm();
    assert.notEqual(await data(),before);
    await page.setInputFiles('#cal-file',{name:'backup.json',mimeType:'application/json',buffer:bytes});
    await page.waitForSelector('#cal-preview');
    assert(await page.isDisabled('#cal-apply'));
    await confirm();
    assert.equal(await data(),before);
    assert.deepEqual(errors,[]);
    console.log('Phone preview: downloaded JSON, canceled, reset, reloaded, restored and matched original.');
  } finally {await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
