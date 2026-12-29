// Built Nuxt + Chromium checks against a controlled authenticated upstream.
import http from 'node:http'
import assert from 'node:assert/strict'
import {spawn} from 'node:child_process'
import {createRequire} from 'node:module'
import {blankEmployee} from '../../frontend/app/features/employees/fields.ts'

const require=createRequire((process.env.EMPLOYEE_TEST_DEPS||'/tmp/employee-tools')+'/package.json')
const {chromium}=require('playwright-core')
const chromiumModule=require('@sparticuz/chromium'),binary=chromiumModule.default||chromiumModule
const unit='30000000-0000-4000-8000-000000000001'
const department='40000000-0000-4000-8000-000000000001'
const category='40000000-0000-4000-8000-000000000002'
const rank='40000000-0000-4000-8000-000000000003'
const grade='50000000-0000-4000-8000-000000000001'
const notch='50000000-0000-4000-8000-000000000002'
const status='60000000-0000-4000-8000-000000000001'
const employeeId='e0190000-0000-4000-8000-000000000001'
const extraId='e0190000-0000-4000-8000-000000000002'
const nextNumber=()=>`TEN-${String(allocated+1).padStart(3,'0')}`
let allocated=0,writes=0,checks=0,conflict=false,canWrite=true,extra=null
const seen=[]
const check=(value,label)=>{assert.ok(value,label);checks++}
function record(overrides={}) {
 return {
  ...blankEmployee(),id:employeeId,version:1,employeeIdentifier:'LEGACY-001',
  firstName:'Ama',otherName:'',lastName:'Mensah',title:'Ms',gender:'Female',
  status,statusName:'Active',departmentId:department,departmentName:'Finance',
  categoryId:category,categoryName:'Permanent',dateAppointed:'2024-01-15',
  salaryGradeId:grade,salaryGradeName:'General',salaryNotchId:notch,
  salaryNotchName:'Step 1',rankId:rank,rankName:'Staff',dateOfBirth:'1992-03-12',
  accountingUnitId:unit,createdAt:'2026-10-22T12:00:00Z',lastModifiedAt:null,
  ...overrides,
 }
}
let employee=record()
const summary=e=>Object.fromEntries([
 'id','version','employeeIdentifier','firstName','otherName','lastName',
 'departmentName','categoryName','status','statusName','accountingUnitId',
].map(key=>[key,e[key]]))
const upstream=http.createServer(async(req,res)=>{
 const url=new URL(req.url,'http://fixture'),p=url.pathname,token=req.headers.authorization
 let raw='';for await(const chunk of req)raw+=chunk
 const body=raw?JSON.parse(raw):null
 seen.push({p,token,body:body?structuredClone(body):body,method:req.method,query:url.searchParams})
 const send=(code,result,error)=>{res.writeHead(code,{'content-type':'application/json','cache-control':'no-store'});res.end(JSON.stringify({success:code<300,result,error}))}
 if(p==='/api/v1/auth/me')return token==='Bearer tenant-token'?send(200,{userId:'20000000-0000-4000-8000-000000000001',username:'admin',accountId:'acme'}):send(401,null,{code:'unauthorized'})
 if(p==='/api/v1/account/entitlements')return send(200,{modules:{gl:true,payroll:true,hr:true}})
 if(p==='/api/v1/preferences')return send(200,{settings:{},version:1})
 if(token!=='Bearer tenant-token')return send(401,null,{code:'unauthorized'})
 if(p==='/api/v1/ledger/accounting-units')return send(200,{data:[{id:unit,code:'ACC',name:'Accra',isActive:true,allowedUserIds:[]}],totalCount:1,totalPages:1})
 if(p==='/api/v1/shared/departments')return send(200,{data:[{id:department,name:'Finance'}],totalCount:1})
 const setup={
  'employee-categories':[{id:category,name:'Permanent'}],
  'employee-statuses':[{id:status,name:'Active',isDefault:true}],
  'employee-ranks':[{id:rank,name:'Staff'}],
  'salary-grades':[{id:grade,name:'General',salaryNotches:[{id:notch,salaryGradeId:grade,notch:'Step 1',salary:0}]}],
 }
 if(p.startsWith('/api/v1/payroll/')) {
  const resource=p.slice('/api/v1/payroll/'.length)
  return setup[resource]?send(200,setup[resource]):send(404,null,{code:'not_found'})
 }
 if(p==='/api/v1/shared/employees/next-number')return send(200,{employeeIdentifier:nextNumber()})
 if(p==='/api/v1/shared/employees/options') {
  const rows=[employee,extra].filter(Boolean)
  return send(200,{data:rows.map(e=>({id:e.id,employeeIdentifier:e.employeeIdentifier,name:[e.firstName,e.otherName,e.lastName].filter(Boolean).join(' '),status:e.status,statusName:e.statusName||'',accountingUnitId:unit})),totalCount:rows.length})
 }
 if(p==='/api/v1/shared/employees'&&req.method==='GET') {
  const query=(url.searchParams.get('query')||'').toLowerCase(),selected=url.searchParams.get('accountingUnitId')
  let rows=[employee,extra].filter(e=>e&&(!selected||e.accountingUnitId===selected))
  if(query)rows=rows.filter(e=>`${e.employeeIdentifier} ${e.firstName} ${e.lastName} ${e.departmentName}`.toLowerCase().includes(query))
  return send(200,{data:rows.map(summary),totalCount:rows.length,capabilities:{canWrite}})
 }
 if(p==='/api/v1/shared/employees'&&req.method==='POST') {
  writes++
  if(!body.employeeIdentifier){body.employeeIdentifier=nextNumber();allocated++}
  extra=record({...body,id:extraId,version:1,createdAt:'2026-10-22T12:00:00Z',lastModifiedAt:null,
   departmentName:'Finance',categoryName:'Permanent',salaryGradeName:'General',salaryNotchName:'Step 1',rankName:'Staff',statusName:body.status?'Active':''})
  return send(201,extra)
 }
 const detail=p.match(/^\/api\/v1\/shared\/employees\/([0-9a-f-]+)$/)?.[1]
 if(detail===employee.id&&req.method==='GET')return send(200,employee)
 if(detail===extra?.id&&req.method==='GET')return send(200,extra)
 if(detail===employee.id&&req.method==='PUT') {
  if(conflict)return send(409,null,{code:'conflict',message:'Record changed'})
  writes++;employee={...employee,...body,version:employee.version+1,statusName:body.status?'Active':''};return send(200,employee)
 }
 if(detail===extra?.id&&req.method==='DELETE') {
  if(body.version!==extra.version)return send(409,null,{code:'conflict'})
  writes++;extra=null;return send(200,{id:extraId})
 }
 send(404,null,{code:'not_found'})
})
await new Promise(resolve=>upstream.listen(0,'127.0.0.1',resolve))
const reserve=http.createServer();await new Promise(resolve=>reserve.listen(0,'127.0.0.1',resolve))
const port=reserve.address().port;await new Promise(resolve=>reserve.close(resolve))
const base=`http://127.0.0.1:${port}`,backend=`http://127.0.0.1:${upstream.address().port}`
const app=spawn(process.execPath,['frontend/.output/server/index.mjs'],{env:{...process.env,NODE_ENV:'production',PORT:String(port),HOST:'0.0.0.0',NUXT_AUTH_API_BASE_URL:backend,NUXT_LEDGER_API_BASE_URL:backend},stdio:['ignore','pipe','pipe']})
let log='';app.stderr.on('data',chunk=>log+=chunk)
await new Promise((resolve,reject)=>{const timer=setTimeout(()=>reject(new Error(log)),30000);app.stdout.on('data',chunk=>{log+=chunk;if(log.includes('Listening on')){clearTimeout(timer);resolve()}});app.on('exit',code=>{clearTimeout(timer);reject(new Error(`App exit ${code}: ${log}`))})})
async function call(path,method='GET',body,cookie='bd_access=tenant-token',origin=base) {
 const response=await fetch(base+path,{method,headers:{origin,cookie,'content-type':'application/json'},body:body===undefined?undefined:JSON.stringify(body)})
 return {response,body:await response.json()}
}
let browser
try {
 let result=await call(`/api/shared/employees/next-number?accountingUnitId=${unit}`)
 check(result.response.status===200&&result.body.employeeIdentifier==='TEN-001'&&allocated===0,'BFF preview is read-only and does not allocate')
 check(result.response.headers.get('cache-control')==='no-store','preview is not cached')
 result=await call('/api/shared/employees/next-number')
 check(result.response.status===400,'preview requires an accounting unit')
 result=await call('/api/shared/employees','POST',{},'bd_access=tenant-token','https://untrusted.invalid')
 check(result.response.status===403&&writes===0,'cross-origin employee writes are rejected')
 result=await call('/api/shared/employees','GET',undefined,'')
 check(result.response.status===401,'anonymous employee requests require a session')
 result=await call('/api/shared/employees/not-a-uuid')
 check(result.response.status===400,'malformed employee IDs are rejected')

 browser=await chromium.launch({args:binary.args.filter(arg=>arg!=='--single-process'),executablePath:await binary.executablePath(),headless:true})
 const context=await browser.newContext();await context.addCookies([{name:'bd_access',value:'tenant-token',url:base,httpOnly:true}])
 const page=await context.newPage(),errors=[];page.on('pageerror',error=>errors.push(error.message));page.setDefaultTimeout(20000)
 await page.goto(base+'/ledger/shared-config/employees')
 await page.getByText('Ama Mensah',{exact:true}).waitFor()
 check(await page.getByText('Active',{exact:true}).isVisible(),'directory renders payroll status names')
 await page.getByRole('button',{name:'View Ama Mensah',exact:true}).click()
 let modal=page.getByRole('dialog')
 check(await modal.getByLabel('Employee ID',{exact:true}).isDisabled(),'view keeps Employee ID read-only')
 await modal.getByRole('button',{name:'Close dialog',exact:true}).click()

 await page.getByRole('button',{name:'New employee',exact:true}).click();modal=page.getByRole('dialog')
 await page.waitForFunction(()=>document.querySelector('input[aria-label="Employee ID"]')?.value==='TEN-001')
 check(await modal.getByLabel('Employee ID',{exact:true}).isDisabled()&&allocated===0,'create preview is read-only and non-consuming')
 await modal.getByRole('button',{name:'Cancel',exact:true}).click();await modal.waitFor({state:'hidden'})
 check(allocated===0,'cancelling a preview consumes no number')

 await page.getByRole('button',{name:'New employee',exact:true}).click();modal=page.getByRole('dialog')
 await page.waitForFunction(()=>document.querySelector('input[aria-label="Employee ID"]')?.value==='TEN-001')
 await modal.getByLabel('First name',{exact:true}).fill('Browser')
 await modal.getByLabel('Last name',{exact:true}).fill('Employee')
 await modal.getByLabel('Date appointed',{exact:true}).fill('2024-01-01')
 await modal.getByRole('button',{name:'Continue',exact:true}).click()
 await modal.getByLabel('Date of birth',{exact:true}).fill('1990-01-01')
 await modal.getByLabel('Languages',{exact:true}).fill('English\nTwi')
 await modal.getByRole('button',{name:'Continue',exact:true}).click()
 async function choose(label,value) {
  const select=modal.getByLabel(label,{exact:true});await select.waitFor()
  await page.waitForFunction(label=>{const element=[...document.querySelectorAll('select')].find(node=>node.getAttribute('aria-label')===label);return element&&element.options.length>1},label)
  await select.selectOption(value)
 }
 await choose('Department',department);await choose('Category',category)
 await choose('Salary grade',grade);await choose('Salary grade / notch',notch);await choose('Rank',rank)
 await modal.getByLabel('Medical expenses limit',{exact:true}).fill('12345.123456')
 await modal.getByRole('button',{name:'Save employee',exact:true}).click()
 await page.getByText('Employee TEN-001 saved.',{exact:true}).waitFor()
 const post=seen.find(item=>item.method==='POST'&&item.p==='/api/v1/shared/employees')
 check(extra?.employeeIdentifier==='TEN-001'&&allocated===1&&post.body.employeeIdentifier===''&&extra.languages.join(',')==='English,Twi'&&extra.medicalExpensesLimit==='12345.123456','three-step creation submits a blank ID for atomic allocation and saves arrays/decimals')
 check(post.body.accountingUnitId===unit&&!post.body.userId&&!('taxIdentificationNo' in post.body)&&!('driverLicenseNo' in post.body),'create payload has business scope and no public legacy/link fields')

 await page.getByRole('button',{name:'Edit Ama Mensah',exact:true}).click();modal=page.getByRole('dialog')
 check(await modal.getByLabel('Employee ID',{exact:true}).isDisabled(),'edit keeps Employee ID read-only')
 await modal.getByLabel('Other names',{exact:true}).fill('Updated')
 await modal.getByRole('button',{name:'Continue',exact:true}).click()
 await modal.getByRole('button',{name:'Continue',exact:true}).click()
 await modal.getByRole('button',{name:'Save employee',exact:true}).click();await modal.waitFor({state:'hidden'})
 check(employee.version===2&&employee.otherName==='Updated','edit forwards the current version and refreshes')

 await page.getByRole('button',{name:'Delete Browser Employee',exact:true}).click();modal=page.getByRole('dialog')
 await modal.getByRole('button',{name:'Delete employee',exact:true}).click()
 await page.getByText('Employee deleted.',{exact:true}).waitFor()
 check(extra===null,'delete confirmation removes the created fixture')
 await page.goto(base+'/payroll/people/employee-bio-data')
 await page.getByRole('heading',{name:'Employee biodata',exact:true}).waitFor()
 check(await page.getByRole('table').count()===1,'payroll biodata route uses the same live shared directory')
 canWrite=false;await page.getByRole('button',{name:'Refresh',exact:true}).click()
 await page.getByRole('button',{name:'New employee',exact:true}).waitFor({state:'hidden'})
 check(await page.getByRole('button',{name:/^Edit /}).count()===0,'read-only role hides employee write controls')
 check(errors.length===0,`no browser runtime errors: ${errors.join(';')}`)
 check(seen.filter(item=>item.p.startsWith('/api/v1/shared/employees')).every(item=>item.token==='Bearer tenant-token'),'all employee upstream requests carry the tenant bearer')
 console.log(`${checks} employee browser/BFF checks passed`)
} finally {
 if(browser)await browser.close()
 app.kill('SIGTERM');await new Promise(resolve=>upstream.close(resolve))
}
