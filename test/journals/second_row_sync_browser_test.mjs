// Transport/browser tests use a mock upstream; production SQL has its own PG suite.
import http from 'node:http'
import assert from 'node:assert/strict'
import { spawn } from 'node:child_process'
import { createRequire } from 'node:module'
import {parseLedgerAmount as amount,parseLedgerRate as rate,convertLedgerAmount as convert,formatLedgerAmount as fmt} from '../../frontend/app/features/ledger/money.ts'
const unit='30000000-0000-4000-8000-000000000001',unit2='30000000-0000-4000-8000-000000000002',account='50000000-0000-4000-8000-000000000001',account2='50000000-0000-4000-8000-000000000002',foreign='50000000-0000-4000-8000-000000000003',currency='40000000-0000-4000-8000-000000000001',usd='40000000-0000-4000-8000-000000000002',period='60000000-0000-4000-8000-000000000001'
const euro='40000000-0000-4000-8000-000000000004',euroAccount='50000000-0000-4000-8000-000000000004'
const center='70000000-0000-4000-8000-000000000001',center2='70000000-0000-4000-8000-000000000002',inactive='40000000-0000-4000-8000-000000000003'
const choices={baseCurrencyId:currency,accounts:[{id:account,accountNumber:'100',name:'Cash',currencyId:currency},{id:account2,accountNumber:'200',name:'Capital',currencyId:currency},{id:foreign,accountNumber:'101',name:'USD cash',currencyId:usd},{id:euroAccount,accountNumber:'102',name:'EUR cash',currencyId:euro}],currencies:[{id:currency,code:'GHS',name:'Cedi'},{id:usd,code:'USD',name:'US dollar'},{id:euro,code:'EUR',name:'Euro'}],costCenters:[{id:center,name:'Head office'},{id:center2,name:'Branch'}],periods:[{id:period,period:202610,beginDate:'2026-10-01',endDate:'2026-10-31'}]}
let rows=[],next=0,checks=0,failure=false,schemaMissing=false,currencyConfigurationMissing=false,posts=0
let periodSchemaMissing=false
let periodRows=[{id:period,accountingUnitId:unit,period:202610,beginDate:'2026-10-01',endDate:'2026-10-31',status:'open',version:1,lastClosedAt:null,closeReason:null}]
const periodEvents=new Map()
const seen=[],check=(ok,label)=>{assert.ok(ok,label);checks++}
const upstream=http.createServer(async(req,res)=>{
 let raw='';for await(const chunk of req)raw+=chunk
 const body=raw?JSON.parse(raw):null,url=new URL(req.url,'http://test'),token=req.headers.authorization,u=url.searchParams.get('accountingUnitId')
 const send=(status,result,error)=>{res.writeHead(status,{'content-type':'application/json'});res.end(JSON.stringify({success:status<300,result,error}))}
 seen.push({path:url.pathname,method:req.method,token,body,unit:u})
 if(url.pathname==='/api/v1/auth/tenant-login')return send(200,{token:'tenant-token',expiresIn:3600,requiresTwoFactorAuth:false})
 if(url.pathname==='/api/v1/auth/me')return token==='Bearer tenant-token'?send(200,{userId:account,username:'tenant',accountId:'acme'}):send(401,null)
 if(token!=='Bearer tenant-token')return send(404,null)
 if(url.pathname==='/api/v1/ledger/accounting-units')return send(200,{data:[{id:unit,code:'HQ',name:'Head Office',isActive:true},{id:unit2,code:'BR',name:'Branch',isActive:true}],totalPages:1,totalCount:2})
 if(url.pathname==='/api/v1/shared/currencies')return send(200,{data:url.searchParams.get('pageNo')==='2'?[{id:usd,code:'USD',name:'US dollar from Shared Config',isActive:true},{id:euro,code:'EUR',name:'Euro from Shared Config',isActive:true}]:[{id:currency,code:'GHS',name:'Cedi from Shared Config',isActive:true},{id:inactive,code:'ZZZ',name:'Inactive currency',isActive:false}],totalPages:2,totalCount:4})
 if(url.pathname.startsWith('/api/v1/ledger/accounting-periods')){
  if(periodSchemaMissing)return send(503,null,{code:'schema_not_ready',message:'PRIVATE SQL'})
  if(![unit,unit2].includes(u))return send(404,null)
  const pid=url.pathname.split('/')[5],operation=url.pathname.split('/')[6],record=periodRows.find(p=>p.id===pid&&p.accountingUnitId===u)
  if(req.method==='GET'){if(operation==='history')return record?send(200,{items:periodEvents.get(pid)||[]}):send(404,null);const year=Number(url.searchParams.get('year')||2026);if(!Number.isInteger(year)||year<1900||year>2999)return send(400,null,{code:'validation_error'});return send(200,{items:periodRows.filter(p=>p.accountingUnitId===u&&Math.floor(p.period/100)===year)})}
  const allowed=operation?['accountingUnitId','version','reason']:['accountingUnitId','period','beginDate','endDate']
  if(!body||body.accountingUnitId!==u||Object.keys(body).some(k=>!allowed.includes(k)))return send(400,null,{code:'validation_error',message:'PRIVATE period field'})
  if(!operation){if(periodRows.some(p=>p.accountingUnitId===u&&(p.period===body.period||(p.beginDate<=body.endDate&&p.endDate>=body.beginDate))))return send(409,null,{code:'conflict'});const saved={...body,id:`60000000-0000-4000-8000-${String(periodRows.length+1).padStart(12,'0')}`,status:'closed',version:1,lastClosedAt:null,closeReason:null};periodRows.push(saved);periodEvents.set(saved.id,[{action:'created',previousStatus:null,newStatus:'closed',version:1,reason:'',createdAt:'2026-10-21T12:00:00Z',createdByUserId:account,actorFullName:'Ada Mensah',actorEmail:'ada@example.test'}]);return send(201,saved)}
  if(!record)return send(404,null)
  if(record.version!==body.version||record.status==='locked')return send(409,null,{code:'conflict'})
  if(!body.reason?.trim())return send(400,null,{code:'validation_error'})
  const previous=record.status;record.status=operation==='open'?'open':'closed';record.version++;if(operation==='close'){record.lastClosedAt='2026-10-21T12:00:00Z';record.closeReason=body.reason}
  periodEvents.set(pid,[{action:operation==='open'?'opened':'closed',previousStatus:previous,newStatus:record.status,version:record.version,reason:body.reason,createdAt:'2026-10-21T12:00:00Z',createdByUserId:account,actorFullName:'Ada Mensah',actorEmail:'ada@example.test'},...(periodEvents.get(pid)||[])]);return send(200,record)
 }
 if(!url.pathname.startsWith('/api/v1/ledger/journals'))return send(404,null)
 if(currencyConfigurationMissing)return send(400,null,{code:'validation_error',message:'Set a live active default currency on the company profile before entering journals.'})
 if(schemaMissing)return send(503,null,{code:'schema_not_ready',message:'PRIVATE schema'})
 if(failure)return send(503,null,{message:'PRIVATE SQL'})
 if(![unit,unit2].includes(u))return send(404,null)
 if(url.pathname.endsWith('/options'))return send(200,{...choices,periods:periodRows.filter(p=>p.accountingUnitId===u&&p.status==='open')})
 if(url.pathname.endsWith('/next-number'))return send(200,{batchNumber:'GJ-preview',reserved:false})
 const id=url.pathname.split('/')[5],row=rows.find(r=>r.accountingUnitId===u&&r.id===id)
 if(req.method==='GET')return id?(row?send(200,row):send(404,null)):send(200,{items:rows.filter(r=>r.accountingUnitId===u),total:rows.filter(r=>r.accountingUnitId===u).length})
 if(url.pathname.endsWith('/post')){if(!row)return send(404,null);if(row.status==='posted')return send(200,row);if(row.status!=='draft'||row.version!==body.version)return send(409,null,{code:'conflict'});const p=periodRows.find(p=>p.id===body.periodId&&p.accountingUnitId===u);if(!p||p.status!=='open')return send(409,null,{code:'conflict'});if(row.totalDebit!==row.totalCredit||row.batchDate<p.beginDate||row.batchDate>p.endDate||row.lines.some(l=>(l.transactionDate||row.batchDate)<p.beginDate||(l.transactionDate||row.batchDate)>p.endDate))return send(400,null,{code:'validation_error'});row.status='posted';row.version++;posts++;return send(200,row)}
 if(req.method==='DELETE'){if(!row)return send(404,null);if(row.status!=='draft'||String(row.version)!==url.searchParams.get('version'))return send(409,null,{code:'conflict'});rows=rows.filter(r=>r!==row);return send(200,{id,isDeleted:true})}
 if(!body||body.accountingUnitId!==u||Object.keys(body).some(k=>!['accountingUnitId','batchDate','description','isMultiCurrency','periodId','lines','version'].includes(k)))return send(400,null,{code:'validation_error',message:'PRIVATE field'})
 if(req.method==='PUT'&&(!row||row.status!=='draft'||row.version!==body.version))return send(409,null,{code:'conflict'})
 if(!body.lines||body.lines.some(l=>Object.keys(l).some(k=>!['id','accountId','currencyId','costCenterId','organizationUnitId','exchangeRate','debit','credit','description','referenceNumber','chequeNumber','transactionDate'].includes(k))))return send(400,null,{code:'validation_error'})
 const lines=body.lines.map((l,i)=>({...l,costCenterId:l.organizationUnitId??l.costCenterId??null,organizationUnitId:l.organizationUnitId??l.costCenterId??null,organizationUnitName:choices.costCenters.find(c=>c.id===(l.organizationUnitId??l.costCenterId))?.name||'',id:l.id||`b0000000-0000-4000-8000-${String(i+1).padStart(12,'0')}`,accountName:choices.accounts.find(a=>a.id===l.accountId)?.name,accountNumber:'100',currencyCode:l.currencyId===usd?'USD':'GHS',baseDebit:fmt(convert(amount(l.debit),rate(l.exchangeRate))),baseCredit:fmt(convert(amount(l.credit),rate(l.exchangeRate)))}))
 const saved={...body,id:row?.id||`a0000000-0000-4000-8000-${String(++next).padStart(12,'0')}`,batchNumber:row?.batchNumber||`GJ-${next}`,status:'draft',version:(row?.version||0)+1,lines,totalDebit:fmt(lines.reduce((s,l)=>s+amount(l.baseDebit),0n)),totalCredit:fmt(lines.reduce((s,l)=>s+amount(l.baseCredit),0n))}
 rows=[saved,...rows.filter(r=>r!==row)];return send(req.method==='POST'?201:200,saved)
})
await new Promise(resolve=>upstream.listen(0,'0.0.0.0',resolve))
const reserve=http.createServer();await new Promise(resolve=>reserve.listen(0,'0.0.0.0',resolve));const port=reserve.address().port;await new Promise(resolve=>reserve.close(resolve))
const base=`http://127.0.0.1:${port}`,backend=`http://127.0.0.1:${upstream.address().port}`
const app=spawn(process.execPath,['frontend/.output/server/index.mjs'],{env:{...process.env,PORT:String(port),HOST:'0.0.0.0',NODE_ENV:'production',NUXT_AUTH_API_BASE_URL:backend,NUXT_LEDGER_API_BASE_URL:backend},stdio:['ignore','pipe','pipe']})
let log='';app.stderr.on('data',data=>{log+=data})
await new Promise((resolve,reject)=>{const timer=setTimeout(()=>reject(new Error(log)),30000);app.stdout.on('data',data=>{log+=data;if(log.includes('Listening on')){clearTimeout(timer);resolve()}});app.on('exit',code=>{clearTimeout(timer);reject(new Error(`App exited ${code}: ${log}`))})})
async function call(path,method='GET',body,cookie='',origin=base){
 const response=await fetch(base+path,{method,headers:{'content-type':'application/json',origin,cookie},body:body?JSON.stringify(body):undefined,redirect:'manual'})
 const text=await response.text();let result;try{result=JSON.parse(text)}catch{result=text}
 return {response,body:result}
}
try{
 let r=await call('/api/ledger/journals');check(r.response.status===401,'anonymous denied')
 const login=await call('/api/auth/login','POST',{accountId:'acme',usernameOrEmail:'tenant',password:'test-only'}),cookie=login.response.headers.getSetCookie().find(c=>c.startsWith('bd_access=')).split(';')[0],query=`?accountingUnitId=${unit}`
 r=await call('/api/ledger/journals/exchange-rate?from=GHS&to=GHS');check(r.response.status===401,'rate lookup requires authentication')
 r=await call('/api/ledger/journals/exchange-rate?from=GHS&to=GHS','GET',undefined,cookie);check(r.response.status===200&&r.body.rate==='1'&&r.body.from==='GHS','authenticated same-currency lookup returns exactly 1')
 r=await call('/api/ledger/journals/exchange-rate?from=USD%2Fevil&to=GHS','GET',undefined,cookie);check(r.response.status===400,'rate lookup rejects non-symbol input')
 r=await call('/api/ledger/journals','GET',undefined,cookie);check(r.response.status===400,'unit required')
 r=await call('/api/ledger/journals/options'+query,'GET',undefined,cookie);check(r.body.baseCurrencyId===currency&&r.body.accounts.length===4,'real options')
 currencyConfigurationMissing=true;r=await call('/api/ledger/journals/options'+query,'GET',undefined,cookie);check(r.response.status===400&&r.body.statusMessage.includes('company profile'),'missing company default produces an actionable journal configuration error');currencyConfigurationMissing=false
 schemaMissing=true;r=await call('/api/ledger/journals'+query,'GET',undefined,cookie);check(r.response.status===503&&r.body.statusMessage.includes('012_journals.sql')&&r.body.statusMessage.includes('014_journal_organization_units.sql')&&!JSON.stringify(r.body).includes('PRIVATE'),'actionable migration error');schemaMissing=false
 failure=true;r=await call('/api/ledger/journals'+query,'GET',undefined,cookie);check(r.response.status===503&&!JSON.stringify(r.body).includes('PRIVATE'),'sanitized DB failure');failure=false
 r=await call('/api/ledger/accounting-periods?accountingUnitId='+unit);check(r.response.status===401,'period API requires authentication')
 r=await call('/api/ledger/accounting-periods?accountingUnitId='+unit+'&year=2026','GET',undefined,cookie);check(r.response.status===200&&r.body.items.length===1,'period proxy returns scoped year listing')
 r=await call('/api/ledger/accounting-periods','POST',{accountingUnitId:unit,period:202611,beginDate:'2026-11-01',endDate:'2026-11-30'},cookie,'https://attacker.example');check(r.response.status===403,'period mutations enforce origin')
 r=await call('/api/ledger/accounting-periods','POST',{accountingUnitId:unit,tenantId:unit},cookie);check(r.response.status===400&&!JSON.stringify(r.body).includes('PRIVATE'),'period payload scope fields rejected without leaking errors')
 periodSchemaMissing=true;r=await call('/api/ledger/accounting-periods?accountingUnitId='+unit,'GET',undefined,cookie);check(r.response.status===503&&r.body.statusMessage.includes('013_accounting_period_management.sql')&&!JSON.stringify(r.body).includes('PRIVATE'),'period migration failure is actionable and sanitized');periodSchemaMissing=false
 const input={accountingUnitId:unit,batchDate:'2026-10-20',description:'Local API',isMultiCurrency:false,lines:[{accountId:account,currencyId:currency,exchangeRate:'1',debit:'1.123456',credit:'0'},{accountId:account2,currencyId:currency,exchangeRate:'1',debit:'0',credit:'1.123456'}]}
 r=await call('/api/ledger/journals','POST',input,cookie);check(r.response.status===200&&r.body.totalDebit==='1.123456','create decimal strings');const id=r.body.id
 check(r.response.headers.get('cache-control')==='no-store','no cache')
 r=await call(`/api/ledger/journals/${id}`+query,'GET',undefined,cookie);check(r.body.id===id,'get')
 r=await call(`/api/ledger/journals/${id}`,'PUT',{...input,version:1,description:'Updated'},cookie);check(r.body.version===2&&r.body.description==='Updated','update')
 r=await call(`/api/ledger/journals/${id}`,'PUT',{...input,version:1},cookie);check(r.response.status===409,'stale version conflict')
 r=await call('/api/ledger/journals','POST',input,cookie,'https://attacker.example');check(r.response.status===403,'mutation origin enforced')
 r=await call('/api/ledger/journals','POST',{...input,tenantId:unit},cookie);check(r.response.status===400&&!JSON.stringify(r.body).includes('PRIVATE'),'scope override rejected')
 r=await call(`/api/ledger/journals/${id}/post`,'POST',{accountingUnitId:unit,version:2,periodId:period},cookie);check(r.body.status==='posted'&&posts===1,'post action')
 r=await call(`/api/ledger/journals/${id}/post`,'POST',{accountingUnitId:unit,version:2,periodId:period},cookie);check(r.body.status==='posted'&&posts===1,'repeat post idempotent')
 r=await call(`/api/ledger/journals/${id}`+query+'&version=3','DELETE',undefined,cookie);check(r.response.status===409,'posted delete blocked')
 if(process.env.JOURNAL_BROWSER_DEPS){
  const require=createRequire(`${process.env.JOURNAL_BROWSER_DEPS}/package.json`),{chromium}=require('playwright-core'),binary=require('@sparticuz/chromium').default||require('@sparticuz/chromium')
  const browser=await chromium.launch({args:binary.args,executablePath:await binary.executablePath(),headless:true});rows=[]
  try{
   const context=await browser.newContext({viewport:{width:1280,height:800}});await context.addCookies([{name:'bd_access',value:'tenant-token',url:base,httpOnly:true}]);const page=await context.newPage(),errors=[];page.on('pageerror',e=>errors.push(e.message))
   await page.goto(base+'/ledger/journals');await page.getByLabel('Accounting unit',{exact:false}).selectOption(unit);await page.getByRole('link',{name:'New journal',exact:true}).click()
   const first=page.getByRole('article',{name:'Journal line 1',exact:true}),second=page.getByRole('article',{name:'Journal line 2',exact:true})
   const pick=async(picker,listbox,text)=>{await picker.click();await page.getByRole('listbox',{name:listbox,exact:true}).getByRole('option').filter({hasText:text}).first().click()}
   await pick(first.getByLabel('GL account',{exact:false}),'GL accounts','100 \u00b7 Cash');await pick(second.getByLabel('GL account',{exact:false}),'GL accounts','200 \u00b7 Capital')
   check((await first.getByLabel('GL account',{exact:false}).textContent()).includes('100 \u00b7 Cash')&&(await second.getByLabel('GL account',{exact:false}).textContent()).includes('200 \u00b7 Capital'),'GL accounts chosen through the account picker')
   // Cheque number typed on row 1 repeats on row 2 until row 2 is edited by hand.
   await first.getByLabel('Cheque number',{exact:true}).fill('CHQ-7788');check(await second.getByLabel('Cheque number',{exact:true}).inputValue()==='CHQ-7788','cheque number repeats on the second row while typed on the first')
   await second.getByLabel('Cheque number',{exact:true}).fill('CHQ-OWN');await first.getByLabel('Cheque number',{exact:true}).fill('CHQ-9999');check(await second.getByLabel('Cheque number',{exact:true}).inputValue()==='CHQ-OWN','manual cheque edit on the second row is preserved')
   // An amount typed on row 1 balances row 2 on the opposite side; editing row 2 stops the suggestions.
   await first.getByLabel('Debit',{exact:true}).fill('100');await second.getByText('Second line suggested from the first line').waitFor();check(await second.getByLabel('Credit',{exact:true}).inputValue()==='100.000000','row one debit balances row two credit')
   await first.getByLabel('Credit',{exact:true}).fill('40');check(await second.getByLabel('Debit',{exact:true}).inputValue()==='40.000000'&&await second.getByLabel('Credit',{exact:true}).inputValue()==='0.000000','row one credit balances row two debit')
   await second.getByLabel('Credit',{exact:true}).fill('55');check(await second.getByText('Second line suggested from the first line',{exact:false}).count()===0,'editing the second row stops automatic suggestions')
   await first.getByLabel('Debit',{exact:true}).fill('90');check(await second.getByLabel('Credit',{exact:true}).inputValue()==='55','row two manual amount is never overwritten by balancing')
   // Fresh pair again: a foreign account on row 2 makes its foreign amount set
   // row 1's local credit/debit equivalent automatically.
   const until=async(label,fn)=>{for(let i=0;i<100;i++){if(await fn())return;await new Promise(r=>setTimeout(r,50))}check(false,label)}
   await page.goto(base+'/ledger/journals');await page.getByLabel('Accounting unit',{exact:false}).selectOption(unit);await page.getByRole('link',{name:'New journal',exact:true}).click()
   await page.getByLabel('Multi-currency journal').check()
   await pick(first.getByLabel('GL account',{exact:false}),'GL accounts','100 \u00b7 Cash')
   await pick(second.getByLabel('GL account',{exact:false}),'GL accounts','101 \u00b7 USD cash')
   await second.getByLabel('Exchange rate',{exact:true}).fill('12.5')
   await second.getByLabel('Foreign debit',{exact:true}).fill('100')
   await second.getByText('First line set to the local equivalent').waitFor()
   check(await first.getByLabel('Local credit',{exact:true}).inputValue()==='1250.000000','row 2 foreign debit sets the local credit equivalent on row 1')
   check(await first.getByLabel('Local debit',{exact:true}).inputValue()==='0.000000','row 1 stays on a single side')
   await second.getByLabel('Foreign debit',{exact:true}).fill('200')
   await until('row 1 follows edits of the foreign amount',async()=>await first.getByLabel('Local credit',{exact:true}).inputValue()==='2500.000000')
   await second.getByLabel('Foreign credit',{exact:true}).fill('50')
   await until('row 2 foreign credit sets the local debit equivalent',async()=>await first.getByLabel('Local debit',{exact:true}).inputValue()==='625.000000')
   await first.getByLabel('Local debit',{exact:true}).fill('10')
   await second.getByLabel('Foreign debit',{exact:true}).fill('100')
   await until('a hand-typed row 1 amount is never overwritten',async()=>await first.getByLabel('Local debit',{exact:true}).inputValue()==='10')
   check(errors.length===0,'no browser runtime errors')
  }finally{await browser.close()}
 }
 check(seen.some(x=>x.path==='/api/v1/shared/currencies')&&seen.filter(x=>x.path==='/api/v1/shared/currencies').every(x=>x.token==='Bearer tenant-token'),'Shared Config catalog requests forward bearer authentication')
 check(seen.filter(x=>x.path.startsWith('/api/v1/ledger/journals')).every(x=>x.token==='Bearer tenant-token'),'bearer on every CRUD/lookup/post request')
 console.log(`${checks} journal second-row sync checks passed`)
}finally{app.kill('SIGTERM');await new Promise(resolve=>upstream.close(resolve))}
