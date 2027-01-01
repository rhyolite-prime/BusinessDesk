import { createError, getQuery, setHeader, type H3Event } from 'h3'
import { requireBusinessDeskSession } from './auth'
import { headUuid } from './account-head-api'
/** One PostgreSQL snapshot of the ledgers through a date; the report builders add it up. */
export async function financialReportSnapshot(event:H3Event,accountingUnitId:string,through:string,gl?:boolean) {
 const {accessToken}=await requireBusinessDeskSession(event)
 if(!headUuid(accountingUnitId)||!/^\d{4}-\d{2}-\d{2}$/.test(through))throw createError({statusCode:400,statusMessage:'Valid accounting unit and through date required.'})
 const config=useRuntimeConfig(event),base=String(config.ledgerApiBaseUrl||config.authApiBaseUrl||'').replace(/\/$/,'')
 if(!base)throw createError({statusCode:503,statusMessage:'Financial reporting API is not configured.'})
 try {
  const result=await $fetch<{success:boolean;result:any;error?:{code:string;message:string}}>(`${base}/api/v1/ledger/financial-reports`,{method:'GET',query:{accountingUnitId,through,...(gl===undefined?{}:{gl:String(gl)})},headers:{authorization:`Bearer ${accessToken}`},retry:0,timeout:60000})
  if(!result.success)throw createError({statusCode:result.error?.code==='validation_error'?400:result.error?.code==='forbidden'?403:503})
  return result.result
 }catch(e:any){
  const status=e?.response?.status||e?.statusCode,detail=e?.response?._data?.error?.message
  const safe=typeof detail==='string'&&['Report exceeds 50,000 posted lines'].some(prefix=>detail.startsWith(prefix))?detail:undefined
  const messages:Record<number,string>={400:'Check the dates and report size limit.',401:'Sign in again.',403:'Tenant access required.',404:'Active unit or base currency not found.'}
  throw createError({statusCode:messages[status]?status:503,statusMessage:safe||messages[status]||'Financial report service unavailable. Verify ledger prerequisites.'})
 }
}
export async function financialReportRequest(event:H3Event) {
 setHeader(event,'Cache-Control','no-store')
 const query=getQuery(event), gl=query.gl===undefined?undefined:String(query.gl).toLowerCase()
 if(gl!==undefined&&!['true','false','1','0'].includes(gl))throw createError({statusCode:400,statusMessage:'G/L filter must be true or false.'})
 if(typeof query.through!=='string')throw createError({statusCode:400,statusMessage:'Valid accounting unit and through date required.'})
 return financialReportSnapshot(event,String(query.accountingUnitId||''),query.through,gl===undefined?undefined:gl==='true'||gl==='1')
}
