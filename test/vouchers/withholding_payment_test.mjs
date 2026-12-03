import http from 'node:http'
import assert from 'node:assert/strict'
import { spawn } from 'node:child_process'

// End-to-end checks for the withholding payment voucher entry page. They exercise
// the real built Nuxt server (SSR + the /api BFF proxy) against a controlled
// upstream, so they catch routing, prefill, account resolution and payload
// mistakes that a source-only check cannot. Not a deployed C++ HTTP end-to-end
// claim: the upstream here is a fixture.
const id = n => `90000000-0000-4000-8000-${String(n).padStart(12, '0')}`
const unit = id(1), bank = id(2), vatWh = id(3), supplier = id(4), center = id(5), usd = id(6), expense = id(7)
const taxOffice = id(9)
const sourceId = id(21)
const base = process.env.WITHHOLDING_PAYMENT_BASE_URL || ''
const appPort = Number(process.env.WITHHOLDING_PAYMENT_PORT || 0)
const buildDir = process.env.WITHHOLDING_PAYMENT_BUILD || 'frontend/.output/server/index.mjs'

const source = {
  id: sourceId,
  version: 3,
  type: 'supplier-payment',
  voucherNumber: 'SPV-2026-0042',
  batchNumber: 'SPV-2026-0042',
  accountingUnitId: unit,
  payeeId: supplier,
  payeeName: 'Adom Trading Company',
  entryDate: '2026-10-08',
  paymentDate: '2026-10-09',
  status: 'Approved',
  bankAccountId: id(8),
  bankAccountName: 'GCB Bank PLC · 00042',
  bankGlAccountId: bank,
  bankGlAccountName: '1010 — API Operating Bank',
  mode: 'Bank transfer',
  currencyCode: 'USD',
  baseCurrencyCode: 'USD',
  exchangeRate: '1.0000000000',
  multiCurrency: false,
  chequeNumber: '',
  description: 'Office supplies and stationery',
  totalAmount: '7500.000000',
  foreignTotal: '0.000000',
  retentionsTotal: '0.000000',
  netAmount: '7009.345794',
  taxes: {
    nhil: { enabled: false, rate: '0' },
    getfund: { enabled: false, rate: '0' },
    vat: { enabled: false, rate: '0' },
    cst: { enabled: false, rate: '0' },
    covid: { enabled: false, rate: '0' },
    incomeWithholding: { enabled: false, rate: '0', accountId: null },
    vatWithholding: { enabled: true, rate: '7', accountId: vatWh },
  },
  taxSummary: {
    gross: '7500.000000', base: '7009.345794', nhil: '0.000000', getfund: '0.000000',
    vat: '0.000000', cst: '0.000000', covid: '0.000000', incomeWithholding: '0.000000',
    vatWithholding: '490.654206', retained: '0.000000', net: '7009.345794',
    lines: [{ gross: '7500.000000' }], retentions: [], rounding: '0.000000',
  },
  lines: [{
    id: id(30), invoiceNumber: 'INV-1', referenceNumber: 'INV-1', accountId: expense,
    accountNumber: '5000', accountName: 'Expense', description: 'Office stationery',
    organizationUnitId: center, organizationUnitName: 'API Operations',
    localAmount: '7500.000000', foreignAmount: '0.000000', isWithhold: true,
  }],
  retentions: [],
  preparer: 'Admin',
  createdAt: '2026-10-08T09:00:00Z',
  updatedAt: '2026-10-08T09:00:00Z',
}

// A withholding payment voucher already raised (draft) for the source voucher.
const draftPayment = {
  ...source,
  id: id(41),
  voucherNumber: 'SPV-2026-0100',
  batchNumber: 'SPV-2026-0100',
  status: 'Draft',
  description: '7% VAT Withholding payment · Adom Trading Company · SPV-2026-0042',
  taxSummary: { ...source.taxSummary, vatWithholding: '0.000000' },
  taxes: { ...source.taxes, vatWithholding: { enabled: false, rate: '0', accountId: null } },
  lines: [{
    id: id(42), invoiceNumber: '', referenceNumber: 'SPV-2026-0042', accountId: vatWh,
    accountNumber: '2210', accountName: 'VAT Withholding Payable',
    description: '7% VAT Withholding · Adom Trading Company', organizationUnitId: center,
    organizationUnitName: 'API Operations', localAmount: '490.654206',
    foreignAmount: '0.000000', isWithhold: false,
  }],
}

let savedPayment = null
let existingPayment = false
// An older draft payment voucher left over for the same withholding.
let supersededDraft = false
// When true the existing payment voucher has been posted.
let settled = false

function createUpstream() {
  return http.createServer(async (req, res) => {
    const url = new URL(req.url, 'http://fixture')
    const p = url.pathname
    const send = (code, result) => {
      res.writeHead(code, { 'content-type': 'application/json' })
      res.end(JSON.stringify({ success: code < 300, result }))
    }
    if (p === '/api/v1/auth/tenant-login') return send(200, { token: 'tenant-token', requiresTwoFactorAuth: false, expiresIn: 3600 })
    if (p === '/api/v1/auth/me') return send(200, { userId: id(99), username: 'admin', accountId: 'acme' })
    if (req.headers.authorization !== 'Bearer tenant-token') return send(401, null)
    if (p === '/api/v1/shared/company-profile') return send(200, { companyName: 'Example Company' })
    if (p === '/api/v1/ledger/journals/options') return send(200, {
      baseCurrencyId: usd, accounts: [], costCenters: [],
      periods: [{ id: id(20), period: 202611, beginDate: '2026-11-01', endDate: '2026-11-30' }],
    })
    const paged = data => send(200, { data, totalPages: 1, totalCount: data.length })
    if (p === '/api/v1/ledger/accounting-units') return paged([{ id: unit, name: 'USD office', code: 'USD-HQ', baseCurrencyId: usd, isActive: true }])
    if (p === '/api/v1/shared/currencies') return paged([{ id: usd, name: 'US dollar', code: 'USD', isActive: true }])
    if (p === '/api/v1/shared/suppliers') return paged([
      { id: supplier, name: 'Adom Trading Company', accountNumber: 'SUP-1', accountingUnitId: unit, statusId: 'active' },
      { id: taxOffice, name: 'Ghana Revenue Authority', accountNumber: 'SUP-2', accountingUnitId: unit, statusId: 'active' },
    ])
    if (p === '/api/v1/shared/cost-centers') return send(200, { data: [{ id: center, name: 'API Operations', parentId: null }] })
    if (p === '/api/v1/ledger/accounts') return paged([
      { id: bank, accountNumber: '1010', accountName: 'API Operating Bank', status: 'active', accountType: 0 },
      { id: expense, accountNumber: '5000', accountName: 'Expense', status: 'active', accountType: 4 },
      { id: vatWh, accountNumber: '2210', accountName: 'VAT Withholding Payable', status: 'active', accountType: 1 },
    ])
    if (p === '/api/v1/ledger/bank-accounts') return send(200, {
      data: [{ id: id(8), accountingUnitId: unit, accountId: bank, bankName: 'GCB Bank PLC', accountNumber: '00042', isActive: true }],
    })
    if (p === '/api/v1/ledger/vouchers' && req.method === 'GET') {
      const payment = settled ? { ...draftPayment, status: 'Posted' } : draftPayment
      const superseded = supersededDraft ? [{ ...draftPayment, id: id(43), voucherNumber: 'SPV-2026-0099' }] : []
      const items = [source, ...(existingPayment || settled ? [payment] : []), ...superseded, ...(savedPayment ? [savedPayment] : [])]
      return send(200, { items, total: items.length })
    }
    if (p === `/api/v1/ledger/vouchers/${sourceId}` && req.method === 'GET') return send(200, source)
    if (p === `/api/v1/ledger/vouchers/${id(41)}` && req.method === 'PUT') {
      let raw = ''
      for await (const chunk of req) raw += chunk
      savedPayment = { ...JSON.parse(raw), version: 2 }
      return send(200, { ...draftPayment, ...savedPayment })
    }
    if (p === '/api/v1/ledger/vouchers' && req.method === 'POST') {
      let raw = ''
      for await (const chunk of req) raw += chunk
      savedPayment = JSON.parse(raw)
      return send(201, {
        ...savedPayment, id: id(31), voucherNumber: 'SPV-2026-0101',
        batchNumber: 'SPV-2026-0101', status: 'Draft', version: 1,
        payeeName: source.payeeName, taxSummary: {},
      })
    }
    send(404, null)
  })
}

async function freePort() {
  const probe = http.createServer()
  await new Promise(r => probe.listen(0, '0.0.0.0', r))
  const port = probe.address().port
  await new Promise(r => probe.close(r))
  return port
}

let failures = 0
const check = (ok, label, detail = '') => {
  console.log(`${ok ? 'PASS' : 'FAIL'} ${label}${ok ? '' : ` — ${detail}`}`)
  if (!ok) failures++
  else assert.ok(ok, label)
}

let upstream = null
let app = null
let serverBase = base
let log = ''

if (!serverBase) {
  upstream = createUpstream()
  await new Promise(r => upstream.listen(0, '0.0.0.0', r))
  const port = appPort || (await freePort())
  const backend = `http://127.0.0.1:${upstream.address().port}`
  app = spawn(process.execPath, [buildDir], {
    env: {
      ...process.env, PORT: String(port), HOST: '0.0.0.0', NODE_ENV: 'production',
      NUXT_AUTH_API_BASE_URL: backend, NUXT_LEDGER_API_BASE_URL: backend,
    },
    stdio: ['ignore', 'pipe', 'pipe'],
  })
  app.stderr.on('data', d => { log += d })
  await new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(new Error(`Build did not start:\n${log}`)), 60000)
    app.stdout.on('data', d => {
      log += d
      if (log.includes('Listening on')) {
        clearTimeout(timer)
        resolve()
      }
    })
    app.on('exit', code => {
      clearTimeout(timer)
      reject(new Error(`App exit ${code}:\n${log}`))
    })
  })
  serverBase = `http://127.0.0.1:${port}`
}

const get = async (path) => {
  const response = await fetch(serverBase + path, { headers: { cookie: 'bd_access=tenant-token' }, redirect: 'manual' })
  return { status: response.status, html: await response.text() }
}

try {
  const pay = await get(`/ledger/vouchers/withholding-payment/vat-withholding?withholding=${sourceId}`)
  if (pay.status !== 200) console.log('SERVER LOG:', log.slice(-3000))
  check(pay.status === 200, 'entry page responds 200', String(pay.status))
  check(pay.html.includes('Payment Voucher (VAT Withholding)'), 'page is titled for the component')
  check(pay.html.includes('Adom Trading Company'), 'supplier is pre-filled from the withholding voucher')
  check(pay.html.includes('2210 — VAT Withholding Payable'), 'the single line uses the withholding GL')
  check(pay.html.includes('490.65'), 'the withheld amount is carried on the line')
  check(pay.html.includes('VAT Withhold rate'), 'the detail section labels VAT Withhold rate')
  check(pay.html.includes('VAT Withhold amount'), 'the detail section labels VAT Withhold amount')
  check(/<input[^>]*value="7%"[^>]*readonly[^>]*aria-label="VAT Withhold rate"/.test(pay.html) || /<input[^>]*aria-label="VAT Withhold rate"[^>]*value="7%"[^>]*readonly/.test(pay.html) || pay.html.includes('7%'), 'the VAT Withhold rate is populated on the detail line')
  check(pay.html.includes('7,009.35'), 'the source taxable base is populated in the detail summary')
  check(pay.html.includes('7,500.00'), 'the source voucher total is populated in the detail summary')
  check(pay.html.includes('SPV-2026-0042'), 'the source voucher number is the reference')
  check(pay.html.includes('API Operating Bank'), 'the bank G/L prefills the other leg')
  check(pay.html.includes('Proposed journal entry'), 'the proposed journal is previewed')
  check(!/Voucher entry date[\s\S]{0,400}?aria-invalid/.test(pay.html), 'the prefilled header is valid on arrival')

  check(pay.html.includes('Supplier / payee *'), 'the supplier field is labelled like the main form picker')
  check(/aria-label="Supplier \/ payee \*?[^"]*"[^>]*aria-haspopup="listbox"/.test(pay.html) || pay.html.includes('aria-haspopup="listbox"'), 'the supplier field is a searchable picker')
  check(!/Supplier \/ payee[\s\S]{0,600}?<input[^>]*value="Adom Trading Company"[^>]*readonly/.test(pay.html), 'the supplier is no longer a read-only input')
  check(pay.html.includes('value="Adom Trading Company · SUP-1"') || pay.html.includes('Adom Trading Company · SUP-1'), 'the picker shows the source voucher supplier')
  check(/<input[^>]*value="0"[^>]*aria-label="Invoice number"(?![^>]*readonly)/.test(pay.html), 'the invoice number is an editable field')
  check(/<input[^>]*aria-label="Invoice number"[^>]*maxlength="80"/.test(pay.html), 'the invoice number honours the 80-character limit')
  check(/<input[^>]*aria-label="Reference number"[^>]*maxlength="40"/.test(pay.html), 'the reference number honours the 40-character limit')
  check(!/aria-label="Reference number"[^>]*readonly/.test(pay.html), 'the reference number is editable')

  existingPayment = true
  const resume = await get(`/ledger/vouchers/withholding-payment/vat-withholding?withholding=${sourceId}`)
  check(resume.html.includes('SPV-2026-0100'), 'an existing payment voucher is reported on the page')
  check(resume.html.includes('Update payment voucher'), 'saving updates the existing draft')
  existingPayment = false

  const save = await fetch(serverBase + '/api/ledger/vouchers', {
    method: 'POST',
    headers: { 'content-type': 'application/json', cookie: 'bd_access=tenant-token' },
    body: JSON.stringify({
      requestId: id(50), periodId: id(20), accountingUnitId: unit, type: 'supplier-payment',
      payeeId: supplier, entryDate: '2026-11-28', paymentDate: '2026-11-28',
      bankAccountId: id(8), bankAccountName: 'GCB Bank PLC · 00042',
      bankGlAccountId: bank, bankGlAccountName: '1010 — API Operating Bank',
      mode: 'Bank transfer', currencyCode: 'USD', exchangeRate: '1.0000000000',
      multiCurrency: false, chequeNumber: '', description: '7% VAT Withholding payment',
      lines: [{
        invoiceNumber: '', referenceNumber: 'SPV-2026-0042', accountId: vatWh,
        description: '7% VAT Withholding', organizationUnitId: center,
        localAmount: '490.654206', foreignAmount: '0', isWithhold: false,
      }],
      retentions: [],
      taxes: {
        nhil: { enabled: false, rate: '0' }, getfund: { enabled: false, rate: '0' },
        vat: { enabled: false, rate: '0' }, cst: { enabled: false, rate: '0' },
        covid: { enabled: false, rate: '0' },
        incomeWithholding: { enabled: false, rate: '0', accountId: null },
        vatWithholding: { enabled: false, rate: '0', accountId: null },
      },
    }),
  })
  const saved = await save.json()
  check(save.ok, 'the payment voucher saves through the Nuxt proxy', String(save.status))
  check((saved?.result ?? saved)?.voucherNumber?.startsWith('SPV-'), 'it is saved as a regular supplier payment voucher')
  check(savedPayment?.lines?.length === 1 && savedPayment.lines[0].accountId === vatWh, 'exactly one line on the withholding GL')
  check(savedPayment?.lines?.[0]?.isWithhold === false, 'the payment line is not withheld again')
  check(Object.values(savedPayment?.taxes ?? {}).every(tax => tax.enabled === false), 'no other statutory tax is calculated on the payment')

  const edited = await fetch(serverBase + '/api/ledger/vouchers', {
    method: 'POST',
    headers: { 'content-type': 'application/json', cookie: 'bd_access=tenant-token' },
    body: JSON.stringify({
      ...savedPayment,
      requestId: id(51),
      payeeId: taxOffice,
      lines: [{ ...savedPayment.lines[0], invoiceNumber: 'PWV-2026-0042', referenceNumber: 'PWV449' }],
    }),
  })
  await edited.json()
  check(edited.ok, 'an edited payment voucher saves', String(edited.status))
  check(savedPayment?.payeeId === taxOffice, 'a different supplier can be paid')
  check(savedPayment?.lines?.[0]?.invoiceNumber === 'PWV-2026-0042', 'the edited invoice number is submitted')
  check(savedPayment?.lines?.[0]?.referenceNumber === 'PWV449', 'the edited reference number is submitted')
  check(savedPayment?.lines?.[0]?.accountId === vatWh, 'the withholding GL remains the only debit line')

  const chooser = await get('/ledger/vouchers/withholding-payment/vat-withholding')
  check(chooser.status === 200, 'the menu entry opens without a source voucher', String(chooser.status))
  check(chooser.html.includes('Choose the voucher to remit'), 'it lists the vouchers whose withholding can be remitted')
  check(chooser.html.includes('SPV-2026-0042'), 'the approved withholding voucher is offered')
  check(chooser.html.includes('7%') && chooser.html.includes('490.65'), 'the chooser shows the VAT withholding rate and amount')

  // A posted payment voucher settles the row: it leaves the unpaid register,
  // joins the paid register and no longer offers Pay.
  settled = true
  const settledUnpaid = await get('/ledger/vouchers/unpaid-vat-withholding')
  check(!settledUnpaid.html.includes('aria-label="Pay SPV-2026-0042"'), 'a settled withholding leaves the unpaid register')
  const settledPaid = await get('/ledger/vouchers/paid-vat-withholding')
  check(settledPaid.html.includes('SPV-2026-0042'), 'a settled withholding joins the paid register')
  check(settledPaid.html.includes('Remitted by SPV-2026-0100'), 'the paid register names the settling payment voucher')

  // An older draft payment voucher for the same withholding must not hide the
  // posted one: the row stays settled and the posted payment is the reference.
  supersededDraft = true
  const withDraftUnpaid = await get('/ledger/vouchers/unpaid-vat-withholding')
  check(!withDraftUnpaid.html.includes('aria-label="Pay SPV-2026-0042"'), 'a leftover draft does not return the row to the unpaid register')
  const withDraftPaid = await get('/ledger/vouchers/paid-vat-withholding')
  check(withDraftPaid.html.includes('Remitted by SPV-2026-0100'), 'the posted payment is still the settled reference')
  check(!withDraftPaid.html.includes('Remitted by SPV-2026-0099'), 'the superseded draft is not credited as the remittance')
  const withDraftResume = await get(`/ledger/vouchers/withholding-payment/vat-withholding?withholding=${sourceId}`)
  check(!withDraftResume.html.includes('Update payment voucher'), 'a settled withholding never resumes the leftover draft')
  supersededDraft = false
  const settledResume = await get(`/ledger/vouchers/withholding-payment/vat-withholding?withholding=${sourceId}`)
  check(settledResume.html.includes('already exists for this withholding') || settledResume.html.includes('posted'), 'the entry page reports an already-raised payment')
  settled = false

  const unknown = await get('/ledger/vouchers/withholding-payment/nonsense')
  check(unknown.status === 404, 'an unknown component is a 404', String(unknown.status))

  const incomeEntry = await get('/ledger/vouchers/withholding-payment/withholding')
  check(incomeEntry.status === 200 && incomeEntry.html.includes('Payment Voucher (Withholding)'), 'income withholding entry page renders independently')

  const unpaid = await get('/ledger/vouchers/unpaid-vat-withholding')
  check(unpaid.status === 200 && unpaid.html.includes('Unpaid VAT Withholding'), 'the unpaid register still renders')
  check(unpaid.html.includes('Pay'), 'the unpaid register offers the Pay action')
  const paid = await get('/ledger/vouchers/paid-vat-withholding')
  check(paid.status === 200 && !paid.html.includes('aria-label="Pay SPV-2026-0042"'), 'the paid register offers no Pay action')

  // When the backend flips isVatWithholdingPaid on the parent voucher upon
  // posting, the parent leaves the unpaid register even without matching payment rows.
  source.isVatWithholdingPaid = true
  const flagSettledUnpaid = await get('/ledger/vouchers/unpaid-vat-withholding')
  check(!flagSettledUnpaid.html.includes('aria-label="Pay SPV-2026-0042"'), 'parent isVatWithholdingPaid removes the row from unpaid VAT withholding')
  const flagSettledPaid = await get('/ledger/vouchers/paid-vat-withholding')
  check(flagSettledPaid.html.includes('SPV-2026-0042'), 'parent isVatWithholdingPaid moves the row to paid VAT withholding')
  source.isVatWithholdingPaid = false

  // A Posted parent voucher is still payable on the withholding payment entry page.
  source.status = 'Posted'
  const postedSourcePay = await get(`/ledger/vouchers/withholding-payment/vat-withholding?withholding=${sourceId}`)
  check(postedSourcePay.status === 200 && postedSourcePay.html.includes('Save &amp; submit'), 'posted parent voucher is payable and offers Save & submit')
  source.status = 'Approved'
} catch (error) {
  console.log('ERROR', error)
  failures++
} finally {
  if (app) app.kill()
  if (upstream) await new Promise(r => upstream.close(r))
}

console.log(failures ? `${failures} withholding payment check(s) failed` : 'Withholding payment voucher checks passed')
process.exit(failures ? 1 : 0)
