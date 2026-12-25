import assert from 'node:assert/strict'
import { readFile } from 'node:fs/promises'
import { createRequire } from 'node:module'
import { pathToFileURL } from 'node:url'
import ts from '../../frontend/node_modules/typescript/lib/typescript.js'
const transpile = s => ts.transpileModule(s, { compilerOptions: { module: ts.ModuleKind.ESNext, target: ts.ScriptTarget.ES2022 } }).outputText
const data = s => `data:text/javascript;base64,${Buffer.from(s).toString('base64')}`
const require = createRequire(new URL('../../frontend/package.json', import.meta.url))
const { voucherReport } = await import(data(transpile(await readFile('frontend/app/features/ledger/voucher-report.ts', 'utf8'))))
let exportsSource = transpile(await readFile('frontend/app/features/ledger/voucher-report-exports.ts', 'utf8'))
exportsSource = exportsSource.replace(/import\('([^']+)'\)/g, (_, name) => `import('${pathToFileURL(require.resolve(name))}')`)
const { createVoucherPdf, createVoucherExcel, createVoucherWord, voucherPdfDefinition } = await import(data(exportsSource))
// Inline the ledger money helpers so the withholding module stays standalone.
const moneySource = transpile(await readFile('frontend/app/features/ledger/money.ts', 'utf8')).replace(/export /g, '')
const withholdingSource = transpile(await readFile('frontend/app/features/ledger/voucher-withholding.ts', 'utf8'))
  .replace(/^import \{ parseLedgerAmount \} from '\.\/money';$/m, '')
const withholding = await import(data(`${moneySource}\n${withholdingSource}`))
// The payment-voucher builder is loaded with the money, tax and withholding
// helpers inlined, so its payload and journal can be asserted without Nuxt.
const stripImports = (source) => source.replace(/^import[\s\S]*?;[ \t]*$/gm, '')
const taxSource = stripImports(transpile(await readFile('frontend/app/features/ledger/voucher-tax.ts', 'utf8'))).replace(/export /g, '')
const paymentSource = stripImports(transpile(await readFile('frontend/app/features/ledger/voucher-withholding-payment.ts', 'utf8')))
const payment = await import(data(
  `${moneySource}\n${taxSource}\n${withholdingSource.replace(/export /g, '')}\n${paymentSource}`,
))
const pdfjs = await import(pathToFileURL(require.resolve('pdfjs-dist/legacy/build/pdf.mjs')))

// A saved supplier voucher whose proposed journal references accounts that are
// only identified by UUID, mirroring what the voucher service stores.
const expenseAccount = '11111111-1111-4111-8111-111111111111'
const bankAccount = '22222222-2222-4222-8222-222222222222'
const withheldAccount = '33333333-3333-4333-8333-333333333333'
const vatWithheldAccount = '44444444-4444-4444-8444-444444444444'
const unknownAccount = '55555555-5555-4555-8555-555555555555'
const lines = [{
  id: 'line-1',
  accountId: expenseAccount,
  accountNumber: '5000',
  accountName: 'Operating Expenses',
  description: 'Office stationery',
  invoiceNumber: 'INV-AT-2198',
  referenceNumber: 'INV-AT-2198',
  organizationUnitName: 'Head Office / Finance',
  localAmount: '7500.000000',
  foreignAmount: '0.000000',
  isWithhold: true,
}]
const baseVoucher = {
  id: 'voucher-1',
  type: 'supplier-payment',
  voucherNumber: 'SPV-2026-0042',
  batchNumber: 'SPB-2026-0042',
  accountingUnitId: '99999999-9999-4999-8999-999999999999',
  entryDate: '2026-10-08',
  paymentDate: '2026-10-09',
  status: 'Posted',
  payeeName: 'Adom Trading Company',
  currencyCode: 'GHS',
  baseCurrencyCode: 'GHS',
  exchangeRate: '1.0000000000',
  multiCurrency: false,
  chequeNumber: '',
  bankAccountName: 'GCB Bank PLC · BD-DEMO-001',
  bankGlAccountId: bankAccount,
  bankGlAccountName: '1010 — Bank — Main Operating',
  mode: 'Bank transfer',
  description: 'Office supplies and stationery',
  totalAmount: '7500.000000',
  foreignTotal: '0.000000',
  retentionsTotal: '375.000000',
  netAmount: '6225.000000',
  taxes: {
    nhil: { enabled: true, rate: '2.5' },
    getfund: { enabled: true, rate: '2.5' },
    vat: { enabled: true, rate: '15' },
    cst: { enabled: false, rate: '0' },
    covid: { enabled: false, rate: '0' },
    incomeWithholding: { enabled: true, rate: '5', accountId: withheldAccount },
    vatWithholding: { enabled: true, rate: '7', accountId: vatWithheldAccount },
  },
  taxSummary: {
    gross: '7500.000000', base: '6000.000000', nhil: '150.000000', getfund: '150.000000',
    vat: '900.000000', cst: '0.000000', covid: '0.000000',
    incomeWithholding: '300.000000', vatWithholding: '420.000000',
    retained: '375.000000', net: '6405.000000',
    lines: [{ gross: '7500.000000' }], retentions: ['375.000000'], rounding: '0.000000',
  },
  lines,
  retentions: [{
    id: 'retention-1', accountId: '66666666-6666-4666-8666-666666666666',
    accountNumber: '2200', accountName: 'Retention Payable', description: 'Retention',
    value: '5', isPercentage: true, amount: '375.000000',
  }],
  proposedJournal: {
    accountingUnitId: '99999999-9999-4999-8999-999999999999',
    batchDate: '2026-10-08',
    description: 'Office supplies and stationery',
    periodId: null,
    isMultiCurrency: false,
    lines: [
      { accountId: expenseAccount, currencyId: 'c', organizationUnitId: null, exchangeRate: '1.0000000000', debit: '7500.000000', credit: '0.000000', description: 'Office stationery', referenceNumber: 'INV-AT-2198', chequeNumber: '', transactionDate: '2026-10-08' },
      { accountId: bankAccount, currencyId: 'c', organizationUnitId: null, exchangeRate: '1.0000000000', debit: '0.000000', credit: '6405.000000', description: 'Net supplier payment', referenceNumber: 'INV-AT-2198', chequeNumber: '', transactionDate: '2026-10-08' },
      { accountId: withheldAccount, currencyId: 'c', organizationUnitId: null, exchangeRate: '1.0000000000', debit: '0.000000', credit: '300.000000', description: 'incomeWithholding · 5%', referenceNumber: 'INV-AT-2198', chequeNumber: '', transactionDate: '2026-10-08' },
      { accountId: vatWithheldAccount, currencyId: 'c', organizationUnitId: null, exchangeRate: '1.0000000000', debit: '0.000000', credit: '420.000000', description: 'vatWithholding · 7%', referenceNumber: 'INV-AT-2198', chequeNumber: '', transactionDate: '2026-10-08' },
      { accountId: '66666666-6666-4666-8666-666666666666', currencyId: 'c', organizationUnitId: null, exchangeRate: '1.0000000000', debit: '0.000000', credit: '375.000000', description: 'Retention', referenceNumber: 'INV-AT-2198', chequeNumber: '', transactionDate: '2026-10-08' },
    ],
  },
}
const journalRows = report => report.voucherRows.slice(report.voucherRows.findIndex(row => row.journalSection))
const journalAccountText = report => journalRows(report).slice(2, -1).map(row => row.cells[0].text)

// 1. Without the chart of accounts, the voucher's own saved labels are used and
// no raw UUID is printed.
const withoutCatalog = voucherReport(baseVoucher, 'Example Company')
const fallbackAccounts = journalAccountText(withoutCatalog)
assert.deepEqual(fallbackAccounts, [
  '5000 — Operating Expenses',
  '1010 — Bank — Main Operating',
  'Unavailable account',
  'Unavailable account',
  '2200 — Retention Payable',
])
assert.ok(!JSON.stringify(withoutCatalog.voucherRows).includes(withheldAccount), 'Never prints the withholding account UUID')

// 2. With the chart of accounts for the unit, every line is resolved by name.
const catalog = [
  { id: expenseAccount, accountNumber: '5000', name: 'Operating Expenses' },
  { id: bankAccount, accountNumber: '1010', name: 'Bank — Main Operating' },
  { id: withheldAccount, accountNumber: '2200', name: 'Withholding Tax Payable' },
  { id: vatWithheldAccount, accountNumber: '2210', name: 'VAT Withholding Payable' },
  { id: '66666666-6666-4666-8666-666666666666', accountNumber: '2300', name: 'Retention Payable' },
  { id: unknownAccount, accountNumber: '9999', name: 'Unrelated Account' },
]
const report = voucherReport(baseVoucher, 'Example Company', catalog)
assert.deepEqual(journalAccountText(report), [
  '5000 — Operating Expenses',
  '1010 — Bank — Main Operating',
  '2200 — Withholding Tax Payable',
  '2210 — VAT Withholding Payable',
  '2300 — Retention Payable',
])
const serialized = JSON.stringify(report.voucherRows)
for (const uuid of [expenseAccount, bankAccount, withheldAccount, vatWithheldAccount]) {
  assert.ok(!serialized.includes(uuid), `Proposed journal never shows account ID ${uuid}`)
}
assert.ok(!serialized.includes('Unrelated Account'), 'Only referenced accounts appear')
assert.equal(journalRows(report)[0].cells[0].text, 'Proposed journal entry')
assert.equal(journalRows(report)[1].cells[0].text, 'Account')
assert.equal(journalRows(report).at(-1).cells[0].text, 'Journal totals')
assert.equal(journalRows(report).at(-1).cells[1].text, '7,500.00')
assert.equal(journalRows(report).at(-1).cells[2].text, '7,500.00')

// 3. The settlement table is unchanged and the journal section is separate.
const settlementRows = report.voucherRows.slice(0, report.voucherRows.findIndex(row => row.journalSection))
assert.equal(settlementRows.length, 18, '5 header + 1 allocation + 10 totals + retention heading and row')
assert.ok(settlementRows.every(row => row.cells.reduce((n, c) => n + (c.span || 1), 0) === 7))
assert.ok(settlementRows.some(row => row.cells.some(c => c.text === 'Withholding Tax (5%)')))

// 4. PDF: the journal starts on its own page, repeats its own header and shows
// account names rather than IDs.
const pdf = await createVoucherPdf(report)
assert.equal(Buffer.from(pdf).subarray(0, 4).toString(), '%PDF')
const definition = voucherPdfDefinition(report)
assert.equal(definition.content.length, 2, 'PDF has settlement and journal tables')
assert.equal(definition.content[1].pageBreak, 'before')
assert.equal(definition.content[1].table.headerRows, 2)
const pdfDoc = await pdfjs.getDocument({ data: pdf.slice(), disableWorker: true }).promise
let journalPage = ''
for (let i = 1; i <= pdfDoc.numPages; i++) {
  const page = await pdfDoc.getPage(i)
  const text = (await page.getTextContent()).items.map(item => item.str || '').join(' ')
  if (text.includes('Proposed journal entry')) journalPage = text
}
await pdfDoc.destroy()
assert.ok(journalPage, 'PDF prints the proposed journal entry')
for (const label of ['5000 — Operating Expenses', '2200 — Withholding Tax Payable', '2210 — VAT Withholding Payable', '2300 — Retention Payable']) {
  assert.ok(journalPage.replace(/\s+/g, ' ').includes(label), `PDF shows ${label}`)
}
assert.ok(!journalPage.includes(expenseAccount) && !journalPage.includes(withheldAccount), 'PDF shows no account UUIDs')

// 5. Excel/Word exports keep the resolved names and the journal page break.
const book = new (require('exceljs').Workbook)()
await book.xlsx.load(await (await createVoucherExcel(report)).arrayBuffer())
const sheet = book.getWorksheet('Voucher')
const sheetValues = []
sheet.eachRow(row => row.eachCell(cell => sheetValues.push(String(cell.value ?? ''))))
assert.ok(sheetValues.includes('2200 — Withholding Tax Payable'), 'Excel shows resolved account names')
assert.ok(!sheetValues.some(value => /^[0-9a-f]{8}-[0-9a-f]{4}-/i.test(value)), 'Excel shows no account UUIDs')
const zip = await require('jszip').loadAsync(await (await createVoucherWord(report)).arrayBuffer())
const documentXml = await zip.file('word/document.xml').async('string')
assert.ok(documentXml.includes('2210 — VAT Withholding Payable'), 'Word shows resolved account names')
assert.ok(!documentXml.includes(vatWithheldAccount), 'Word shows no account UUIDs')
assert.ok(documentXml.includes('<w:pageBreakBefore/>'), 'Word starts the journal on a new page')

// 6. Withholding registers: payment status and the component actually withheld.
const view = (component, paid) => ({ component, paid })
assert.equal(withholding.withholdingViewTitle(view('income', false)), 'Unpaid Withholding')
assert.equal(withholding.withholdingViewTitle(view('vat', false)), 'Unpaid VAT Withholding')
assert.equal(withholding.withholdingViewTitle(view('income', true)), 'Paid Withholding')
assert.equal(withholding.withholdingViewTitle(view('vat', true)), 'Paid VAT Withholding')
assert.equal(withholding.withholdingViewSlug(view('vat', false)), 'unpaid-vat-withholding')
assert.equal(withholding.withholdingComponentFromSlug('vat-withholding'), 'vat')
assert.equal(withholding.withholdingComponentFromSlug('withholding'), 'income')
assert.equal(withholding.withholdingComponentFromSlug('nonsense'), null)
assert.equal(withholding.voucherHasWithholding(baseVoucher, 'income'), true)
assert.equal(withholding.voucherHasWithholding(baseVoucher, 'vat'), true)
assert.equal(withholding.voucherWithholdingAccountId(baseVoucher, 'vat'), vatWithheldAccount)
assert.equal(withholding.voucherWithholdingRate(baseVoucher, 'vat'), '7')
assert.equal(
  withholding.voucherWithholdingRate(
    {
      ...baseVoucher,
      taxes: { ...baseVoucher.taxes, vatWithholding: { enabled: false, rate: '0', accountId: null } },
      withholdingVatPercentage: '7.500000',
    },
    'vat',
  ),
  '7.5',
  'legacy VAT withholding percentage fallback strips trailing zeros',
)

// The source voucher's own posting no longer marks the withholding as remitted.
assert.equal(withholding.matchesWithholdingView(baseVoucher, view('income', true)), false)
assert.equal(withholding.matchesWithholdingView(baseVoucher, view('income', false)), true)
assert.equal(withholding.matchesWithholdingView({ ...baseVoucher, status: 'Approved' }, view('vat', false)), true)
assert.equal(withholding.matchesWithholdingView({ ...baseVoucher, status: 'Draft' }, view('vat', false)), true, 'drafts still queue their withholding as unpaid')
assert.equal(withholding.matchesWithholdingView({ ...baseVoucher, status: 'Reversed' }, view('vat', false)), false, 'a cancelled voucher never queues a remittance')

// A zero-deducted voucher is not withholding even if its form flags were enabled.
const zeroWithholding = {
  ...baseVoucher,
  taxSummary: { ...baseVoucher.taxSummary, incomeWithholding: '0.000000', vatWithholding: '0.000000' },
}
assert.equal(withholding.voucherHasWithholding(zeroWithholding, 'income'), false)
assert.equal(withholding.voucherHasWithholding(zeroWithholding, 'vat'), false)
assert.equal(withholding.matchesWithholdingView(zeroWithholding, view('income', false)), false)
// Legacy records without a calculation snapshot fall back to the stored flags/totals.
const legacy = {
  ...baseVoucher,
  taxSummary: undefined,
  totalWithheld: '300.000000',
  taxes: { ...baseVoucher.taxes, vatWithholding: { enabled: false, rate: '0' } },
}
assert.equal(withholding.voucherHasWithholding(legacy, 'income'), true, 'legacy total counts as withholding')
assert.equal(withholding.voucherHasWithholding(legacy, 'vat'), false, 'legacy disabled flag is respected')
assert.equal(withholding.matchesWithholdingView(legacy, view('vat', true)), false)
assert.equal(withholding.voucherWithholdingAmount(legacy, 'income'), '300.000000')

// 7. A withholding payment voucher is a supplier payment whose single line debits
// the withholding GL credited by the source voucher; it settles the source only
// once it is posted.
const paymentVoucher = (overrides = {}) => ({
  ...baseVoucher,
  id: 'payment-1',
  voucherNumber: 'SPV-2026-0101',
  status: 'Draft',
  taxSummary: {
    ...baseVoucher.taxSummary,
    incomeWithholding: '0.000000',
    vatWithholding: '0.000000',
  },
  taxes: {
    ...baseVoucher.taxes,
    incomeWithholding: { enabled: false, rate: '0', accountId: null },
    vatWithholding: { enabled: false, rate: '0', accountId: null },
  },
  lines: [{
    id: 'payment-line',
    accountId: vatWithheldAccount,
    accountNumber: '2210',
    accountName: 'VAT Withholding Payable',
    description: '7% VAT Withholding · Adom Trading Company',
    invoiceNumber: '',
    referenceNumber: 'SPV-2026-0042',
    organizationUnitId: '',
    organizationUnitName: '',
    localAmount: '420.000000',
    foreignAmount: '0.000000',
    isWithhold: false,
  }],
  retentions: [],
  ...overrides,
})
const draftPayment = paymentVoucher()
// The payment points at the voucher it settles by carrying its number as the line
// reference; changing that reference (which the user may do) breaks the link.
const draftPaymentOtherRef = paymentVoucher({
  lines: [{ ...paymentVoucher().lines[0], referenceNumber: 'SPV-2026-0099' }],
})
assert.equal(withholding.isWithholdingPaymentVoucher(draftPayment, baseVoucher, 'vat'), true)
assert.equal(withholding.isWithholdingPaymentVoucher(draftPayment, baseVoucher, 'income'), false, 'an income payment cannot settle VAT withholding')
assert.equal(withholding.isWithholdingPaymentVoucher(paymentVoucher({ lines: [...lines] }), baseVoucher, 'vat'), false, 'ordinary supplier payments do not settle withholding')
assert.equal(withholding.isWithholdingPaymentVoucher(paymentVoucher({ status: 'Reversed' }), baseVoucher, 'vat'), false, 'a reversed payment settles nothing')
assert.equal(withholding.withholdingIsPaid(baseVoucher, 'vat', [draftPayment]), false, 'a draft payment leaves the withholding unpaid')
assert.equal(withholding.withholdingIsPaid(baseVoucher, 'vat', [paymentVoucher({ status: 'Posted' })]), true)
assert.equal(withholding.matchesWithholdingView(baseVoucher, view('vat', false), [draftPayment]), true)
assert.equal(withholding.matchesWithholdingView(baseVoucher, view('vat', true), [draftPayment]), false)
assert.equal(withholding.matchesWithholdingView(baseVoucher, view('vat', true), [paymentVoucher({ status: 'Posted' })]), true)
assert.equal(withholding.withholdingPaymentVoucher(baseVoucher, [draftPayment], 'vat')?.voucherNumber, 'SPV-2026-0101')
assert.equal(withholding.withholdingPaymentVoucher(baseVoucher, [draftPayment], 'income'), null)

// 7b. Settlement is attributed to one voucher: a payment naming another voucher and
// paying another supplier (or another amount) never moves this row to Paid.
const otherSourcePayment = paymentVoucher({
  id: 'payment-2',
  voucherNumber: 'SPV-2026-0102',
  status: 'Posted',
  payeeId: 'another-supplier',
  payeeName: 'Another Supplier Ltd',
  lines: [{ ...paymentVoucher().lines[0], referenceNumber: 'SPV-2026-0099' }],
})
assert.equal(
  withholding.withholdingIsPaid(baseVoucher, 'vat', [baseVoucher, otherSourcePayment]),
  false,
  'a payment for another voucher and supplier does not settle this withholding',
)
// Same withholding GL but a different amount than this voucher withheld: the
// payment belongs to another voucher's withholding.
const otherAmountPayment = paymentVoucher({
  id: 'payment-3',
  voucherNumber: 'SPV-2026-0103',
  status: 'Posted',
  payeeId: 'another-supplier',
  lines: [{ ...paymentVoucher().lines[0], localAmount: '100.000000' }],
})
assert.equal(
  withholding.withholdingIsPaid(baseVoucher, 'vat', [baseVoucher, otherAmountPayment]),
  false,
  'a payment of another amount does not settle this withholding',
)
assert.equal(
  withholding.withholdingPaymentSourceId(otherAmountPayment, 'vat', [baseVoucher, otherAmountPayment]),
  '',
  'a payment of another amount cannot be attributed',
)
assert.equal(
  withholding.withholdingPaymentSourceId(draftPayment, 'vat', [draftPayment]),
  '',
  'a payment whose source is not loaded settles nothing',
)

// 7c. A superseded draft must never hide the posted remittance: the settled
// register is decided by any posted payment, whatever the order of the list.
const postedPayment = paymentVoucher({
  id: 'payment-9',
  voucherNumber: 'SPV-2026-0199',
  status: 'Posted',
})
const scenario = (payments) => [
  withholding.matchesWithholdingView(baseVoucher, view('vat', false), payments),
  withholding.matchesWithholdingView(baseVoucher, view('vat', true), payments),
  withholding.withholdingPaymentVoucher(baseVoucher, payments, 'vat')?.status ?? null,
]
// A payment whose reference names another voucher does not settle this one.
assert.deepEqual(scenario([draftPaymentOtherRef, postedPayment]), [false, true, 'Posted'])
const drawer = () => paymentVoucher({ id: 'draft-a', voucherNumber: 'SPV-2026-0150' })
// Only a draft: the withholding is captured but not remitted, so it stays unpaid.
assert.deepEqual(scenario([drawer()]), [true, false, 'Draft'])
// A draft before or after the posted one changes nothing: the row is settled.
for (const payments of [[postedPayment, drawer()], [drawer(), postedPayment]]) {
  const [unpaid, paid, reference] = scenario(payments)
  assert.equal(unpaid, false, 'a posted payment removes the row from the Unpaid register')
  assert.equal(paid, true, 'the row belongs to the Paid register')
  assert.equal(reference, 'Posted', 'the posted payment is the settled reference')
}
assert.equal(withholding.withholdingPaymentVoucher(baseVoucher, [draftPayment, postedPayment], 'vat')?.voucherNumber, 'SPV-2026-0199')
assert.equal(withholding.withholdingPaymentVoucher(baseVoucher, [postedPayment, draftPayment], 'vat')?.voucherNumber, 'SPV-2026-0199')
assert.equal(withholding.withholdingIsPaid(baseVoucher, 'vat', [draftPayment, postedPayment]), true)
assert.equal(withholding.withholdingIsPaid(baseVoucher, 'vat', [postedPayment, draftPayment]), true)
assert.equal(withholding.withholdingIsPaid(baseVoucher, 'vat', [draftPayment]), false)

// 7d. sourceVoucherId links a payment directly to its parent voucher even when
// payee (e.g. GRA), reference and description were edited, and parent
// isWithholdingPaid / isVatWithholdingPaid flags settle the row directly.
const directLinkedPayment = paymentVoucher({
  id: 'payment-direct',
  voucherNumber: 'SPV-2026-0210',
  status: 'Posted',
  payeeId: 'gra-authority',
  payeeName: 'Ghana Revenue Authority',
  sourceVoucherId: baseVoucher.id,
  taxType: 'vat-withholding',
  lines: [
    {
      ...paymentVoucher().lines[0],
      referenceNumber: 'CUSTOM-REF',
      description: 'Remittance batch 2026-11',
    },
  ],
})
assert.equal(
  withholding.withholdingPaymentSourceId(directLinkedPayment, 'vat', [baseVoucher, directLinkedPayment]),
  baseVoucher.id,
  'sourceVoucherId matches parent even with different payee and edited reference/description',
)
assert.equal(
  withholding.withholdingPaymentSourceId(directLinkedPayment, 'income', [baseVoucher, directLinkedPayment]),
  '',
  'taxType vat-withholding does not settle income withholding',
)
assert.equal(
  withholding.withholdingIsPaid({ ...baseVoucher, isVatWithholdingPaid: true }, 'vat', []),
  true,
  'parent isVatWithholdingPaid settles VAT withholding independently',
)
assert.equal(
  withholding.withholdingIsPaid({ ...baseVoucher, isVatWithholdingPaid: true }, 'income', []),
  false,
  'parent isVatWithholdingPaid leaves income withholding unpaid',
)
assert.equal(
  withholding.withholdingIsPaid({ ...baseVoucher, isWithholdingPaid: true }, 'income', []),
  true,
  'parent isWithholdingPaid settles income withholding',
)
assert.equal(
  withholding.matchesWithholdingView(
    postedPayment,
    view('vat', false),
    [baseVoucher, postedPayment],
  ),
  false,
  'the payment voucher is not itself an outstanding withholding',
)

// 7d. When the user edits both labels away, the payment is still attributed by
// payee and amount — but only when exactly one voucher matches; otherwise the
// payment settles nothing rather than the wrong voucher.
const relabelled = paymentVoucher({
  id: 'payment-4',
  voucherNumber: 'SPV-2026-0175',
  status: 'Posted',
  payeeId: baseVoucher.payeeId,
  lines: [{
    ...paymentVoucher().lines[0],
    referenceNumber: 'RELABELLED',
    description: 'VAT withholding remittance',
  }],
})
assert.equal(withholding.withholdingIsPaid(baseVoucher, 'vat', [relabelled]), true, 'payee and amount identify the settled voucher')
// A label that names nothing loaded is still attributed by the payee the payment
// carries, so an edited reference does not strand a settled voucher.
const editedReference = paymentVoucher({
  id: 'payment-5',
  voucherNumber: 'SPV-2026-0185',
  status: 'Posted',
  lines: [{
    ...paymentVoucher().lines[0],
    invoiceNumber: 'PWV-2026-0042',
    referenceNumber: 'PWV449',
    description: '7% VAT Withholding · Adom Trading Company',
  }],
})
assert.equal(
  withholding.withholdingIsPaid(baseVoucher, 'vat', [baseVoucher, editedReference]),
  true,
  'a payment with an edited reference still settles the voucher it pays',
)
assert.equal(
  withholding.matchesWithholdingView(baseVoucher, view('vat', false), [baseVoucher, editedReference]),
  false,
  'the settled voucher leaves the unpaid register',
)
// Amount matching is exact: a payment of a different amount is another voucher's
// withholding, even when it sits on the same GL.
const shortPayment = paymentVoucher({
  id: 'payment-6',
  voucherNumber: 'SPV-2026-0186',
  status: 'Posted',
  lines: [{ ...paymentVoucher().lines[0], localAmount: '420.100000' }],
})
assert.equal(
  withholding.withholdingIsPaid(baseVoucher, 'vat', [baseVoucher, shortPayment]),
  false,
  'a payment of a different amount settles nothing',
)
const samePayeeTwin = {
  ...baseVoucher,
  id: 'voucher-2',
  voucherNumber: 'SPV-2026-0043',
}
assert.equal(
  withholding.withholdingIsPaid(
    baseVoucher,
    'vat',
    [baseVoucher, samePayeeTwin, relabelled],
  ),
  false,
  'an ambiguous relabelled payment settles nothing',
)
assert.equal(
  withholding.withholdingPaymentSourceId(relabelled, 'vat', [baseVoucher, samePayeeTwin, relabelled]),
  '',
  'the payment cannot be attributed when two vouchers look the same',
)

// 8. The Pay action raises a payment voucher, so it is offered on the unpaid
// registers for approved (or already supplier-paid) vouchers that withhold the
// component and have not been settled by a posted payment voucher.
const approved = { ...baseVoucher, status: 'Approved' }
assert.equal(withholding.canPayWithholdingVoucher(approved, view('income', false)), true)
assert.equal(withholding.canPayWithholdingVoucher(approved, view('vat', false)), true)
assert.equal(withholding.canPayWithholdingVoucher(baseVoucher, view('income', false)), true, 'a supplier-paid voucher still needs its withholding remitted')
assert.equal(withholding.canPayWithholdingVoucher(approved, view('income', true)), false, 'Paid registers never offer Pay')
assert.equal(withholding.canPayWithholdingVoucher({ ...approved, status: 'Draft' }, view('income', false)), false, 'Drafts must finish the workflow first')
assert.equal(withholding.canPayWithholdingVoucher({ ...approved, status: 'Pending approval' }, view('income', false)), false, 'Unapproved vouchers cannot be paid')
assert.equal(withholding.canPayWithholdingVoucher(zeroWithholding, view('income', false)), false, 'No withholding component, no Pay action')
assert.equal(withholding.canPayWithholdingVoucher(legacy, view('vat', false)), false, 'Legacy voucher without VAT withholding')
assert.equal(
  withholding.canPayWithholdingVoucher(approved, view('vat', false), [paymentVoucher({ status: 'Posted' })]),
  false,
  'A settled withholding no longer offers Pay',
)
assert.equal(
  withholding.canPayWithholdingVoucher(approved, view('vat', false), [draftPayment]),
  true,
  'An unposted payment voucher still leaves the row payable',
)
assert.equal(
  withholding.withholdingPaymentRoute('vat', 'voucher-1'),
  '/ledger/vouchers/withholding-payment/vat-withholding?withholding=voucher-1',
)
assert.equal(withholding.withholdingPaymentTitle('income'), 'Payment Voucher (Withholding)')
assert.equal(withholding.withholdingPaymentTitle('vat'), 'Payment Voucher (VAT Withholding)')

// 9. The payment voucher payload keeps one fixed withholding line and a zeroed
// tax configuration, so no second withholding is calculated on the payment.
const paymentSourceVoucher = payment.withholdingPaymentSource(approved, 'vat', '420.000000')
const built = payment.withholdingPaymentInput(
  paymentSourceVoucher,
  {
    bankGlAccountId: bankAccount,
    bankGlAccountName: '1010 — Bank — Main Operating',
    bankAccountId: '77777777-7777-4777-8777-777777777777',
    bankAccountName: 'GCB Bank PLC · BD-DEMO-001',
    mode: 'Bank transfer',
    chequeNumber: '',
    entryDate: '2026-11-28',
    paymentDate: '2026-11-28',
  },
  {
    requestId: '88888888-8888-4888-8888-888888888888',
    periodId: '99999999-9999-4999-8999-999999999998',
    accountingUnitId: baseVoucher.accountingUnitId,
    currencyCode: 'GHS',
    description: '7% VAT Withholding payment',
  },
)
assert.equal(built.type, 'supplier-payment', 'the payment saves as a regular supplier payment voucher')
assert.equal(built.sourceVoucherId, approved.id, 'the payment records the parent sourceVoucherId')
assert.equal(built.taxType, 'vat-withholding', 'the payment records which withholding component it settles')
assert.equal(built.payeeId, approved.payeeId, 'the payee is pre-filled from the withholding voucher')
assert.equal(built.bankGlAccountId, bankAccount, 'the bank G/L forms the other leg')
assert.equal(built.lines.length, 1, 'exactly one transaction line')
assert.equal(built.lines[0].accountId, vatWithheldAccount, 'the line debits the VAT withholding GL')
assert.equal(built.lines[0].localAmount, '420.000000', 'the withheld amount is fixed')
assert.equal(built.lines[0].isWithhold, false, 'the payment line is not withheld again')
assert.equal(built.retentions.length, 0)
for (const key of Object.keys(built.taxes)) {
  assert.equal(built.taxes[key].enabled, false, `${key} is disabled on the payment voucher`)
}
assert.equal(built.multiCurrency, false)
assert.equal(built.exchangeRate, '1.0000000000')
assert.deepEqual(
  payment.withholdingPaymentLineDefaults(paymentSourceVoucher),
  { invoiceNumber: '0', referenceNumber: 'SPV-2026-0042' },
  'the editable line labels are prefilled from the source voucher',
)
assert.equal(built.lines[0].invoiceNumber, '0', 'the invoice number defaults to 0')
assert.equal(built.lines[0].referenceNumber, 'SPV-2026-0042', 'the reference number defaults to the source voucher')

// The invoice and reference numbers are the user's to set, within server limits,
// while the GL and amount stay fixed no matter what is submitted.
const edited = payment.withholdingPaymentInput(
  paymentSourceVoucher,
  {
    payeeId: '77777777-7777-4777-8777-777777777777',
    invoiceNumber: '  PWV-2026-0042  ',
    referenceNumber: ' PWV449 ',
    bankGlAccountId: bankAccount,
    bankGlAccountName: '1010 — Bank — Main Operating',
    bankAccountId: '77777777-7777-4777-8777-777777777777',
    bankAccountName: 'GCB Bank PLC · BD-DEMO-001',
    mode: 'Cheque',
    chequeNumber: '000123',
    entryDate: '2026-11-28',
    paymentDate: '2026-11-30',
  },
  {
    requestId: '88888888-8888-4888-8888-888888888889',
    periodId: '99999999-9999-4999-8999-999999999998',
    accountingUnitId: baseVoucher.accountingUnitId,
    currencyCode: 'GHS',
    description: '7% VAT Withholding payment',
    payeeName: 'Ghana Revenue Authority',
  },
)
assert.equal(edited.payeeId, '77777777-7777-4777-8777-777777777777', 'a different supplier can be paid')
assert.equal(edited.lines[0].invoiceNumber, 'PWV-2026-0042', 'the edited invoice number is saved trimmed')
assert.equal(edited.lines[0].referenceNumber, 'PWV449', 'the edited reference number is saved trimmed')
assert.equal(edited.lines[0].description, '7% VAT Withholding · Ghana Revenue Authority', 'the line names the selected supplier')
assert.equal(edited.lines[0].accountId, vatWithheldAccount, 'the GL stays fixed')
assert.equal(edited.lines[0].localAmount, '420.000000', 'the amount stays fixed')
assert.equal(edited.mode, 'Cheque')
assert.equal(edited.chequeNumber, '000123')
const overlong = payment.withholdingPaymentLine(paymentSourceVoucher, {
  invoiceNumber: 'i'.repeat(120),
  referenceNumber: 'r'.repeat(60),
})
assert.equal(overlong.invoiceNumber.length, 80, 'the invoice number is capped at the server limit')
assert.equal(overlong.referenceNumber.length, 40, 'the reference number is capped at the server limit')

const journal = payment.withholdingPaymentJournal(paymentSourceVoucher, '1010 — Bank — Main Operating')
assert.equal(journal.length, 2, 'the proposed journal has the withholding debit and the bank credit')
assert.equal(journal[0].accountId, vatWithheldAccount)
assert.equal(journal[0].debit, '420.000000')
assert.equal(journal[0].credit, '0.000000')
assert.equal(journal[1].account, '1010 — Bank — Main Operating')
assert.equal(journal[1].credit, '420.000000')
assert.equal(payment.withholdingPaymentJournal(paymentSourceVoucher, ''), null, 'no bank G/L, no journal')

// 10. Pages and menu items exist for all four registers plus both payment
// voucher entry pages.
const pages = {
  'unpaid-withholding': ["component: 'income'", 'paid: false'],
  'unpaid-vat-withholding': ["component: 'vat'", 'paid: false'],
  'paid-withholding': ["component: 'income'", 'paid: true'],
  'paid-vat-withholding': ["component: 'vat'", 'paid: true'],
}
for (const [slug, expectations] of Object.entries(pages)) {
  const source = await readFile(`frontend/app/pages/ledger/vouchers/${slug}.vue`, 'utf8')
  assert.ok(source.includes('VoucherRegister'), `${slug} renders the voucher register`)
  assert.ok(source.includes('history'), `${slug} uses the voucher history columns`)
  assert.ok(source.includes(':withholding="view"'), `${slug} passes its withholding view`)
  for (const expectation of expectations) assert.ok(source.includes(expectation), `${slug} selects ${expectation}`)
}
const vatPaymentPage = await readFile('frontend/app/pages/ledger/vouchers/withholding-payment/vat-withholding.vue', 'utf8')
assert.ok(vatPaymentPage.includes('WithholdingPaymentForm'), 'VAT withholding has its own dedicated payment page')
assert.ok(vatPaymentPage.includes('component="vat"'), 'the VAT withholding payment page selects component="vat"')
const componentEntryPage = await readFile('frontend/app/pages/ledger/vouchers/withholding-payment/[component].vue', 'utf8')
assert.ok(componentEntryPage.includes('WithholdingPaymentForm'), 'the component entry page delegates to WithholdingPaymentForm')
const entryPage = await readFile('frontend/app/features/ledger/components/WithholdingPaymentForm.vue', 'utf8')
assert.ok(entryPage.includes('withholdingPaymentTitle'), 'the entry page is titled for its component')
assert.ok(entryPage.includes('VAT Withhold rate') && entryPage.includes('VAT Withhold amount'), 'the entry form exposes VAT Withhold rate and amount details')
assert.ok(entryPage.includes('voucherApi.create(input)'), 'the entry page saves a regular voucher with its captured scope')
assert.ok(entryPage.includes('withholdingPaymentJournal'), 'the entry page previews the proposed journal')
assert.ok(entryPage.includes('Save &amp; submit') || entryPage.includes('Save & submit'), 'the entry page supports Save & submit')
assert.ok(entryPage.includes("path: '/ledger/vouchers'") && entryPage.includes("type: 'supplier-payment'"), 'saving navigates to supplier vouchers')
assert.ok(entryPage.includes('line?.description'), 'the entry page shows the single withholding line')
assert.ok(
  entryPage.includes('<AccountControlPicker show-label kind="suppliers" label="Supplier / payee *"'),
  'the supplier field is the same searchable picker as the main supplier payment form',
)
assert.ok(entryPage.includes(':options="payeeChoices"'), 'the picker is fed the shared supplier catalog')
assert.ok(entryPage.includes('suppliers,'), 'the page loads suppliers through the shared voucher lookups')
assert.ok(!entryPage.includes(':value="sourceVoucher.payeeName" readonly'), 'the supplier is no longer a read-only field')
assert.ok(
  /<input v-model="form\.invoiceNumber"[^>]*aria-label="Invoice number"/.test(entryPage),
  'the invoice number is editable',
)
assert.ok(
  /<input v-model="form\.referenceNumber"[^>]*aria-label="Reference number"/.test(entryPage),
  'the reference number is editable',
)
assert.ok(!entryPage.includes('readonly aria-label="Invoice number"'), 'the invoice number is no longer read-only')
assert.ok(!entryPage.includes('readonly aria-label="Reference number"'), 'the reference number is no longer read-only')
assert.ok(entryPage.includes("maxlength=\"80\"") && entryPage.includes("maxlength=\"40\""), 'the editable labels honour the server limits')
assert.ok(entryPage.includes('Bank / cash G/L *'), 'the user selects the bank G/L that forms the other leg')
assert.ok(entryPage.includes('await loadCandidates()'), 'without a source voucher the user picks which withholding to pay')
assert.ok(!/addLine|removeLine|Add line/.test(entryPage), 'the payment page never allows a second transaction line')
const sidebar = await readFile('frontend/layers/shared-resource/app/components/SharedSidebar.vue', 'utf8')
for (const [label, slug] of [
  ['Unpaid Withholding', 'unpaid-withholding'],
  ['Unpaid VAT Withholding', 'unpaid-vat-withholding'],
  ['Paid Withholding', 'paid-withholding'],
  ['Paid VAT Withholding', 'paid-vat-withholding'],
]) {
  assert.ok(sidebar.includes(`label: '${label}', to: '/ledger/vouchers/${slug}'`), `Menu links to ${label}`)
}
for (const [label, slug] of [
  ['Withholding Payment Voucher', 'withholding'],
  ['VAT Withholding Payment Voucher', 'vat-withholding'],
]) {
  assert.ok(
    sidebar.includes(`label: '${label}', to: '/ledger/vouchers/withholding-payment/${slug}'`),
    `Menu links to ${label}`,
  )
}

// 11. The register's Pay action opens that entry page instead of posting the
// source voucher, and the paid register names the settling payment voucher.
const register = await readFile('frontend/app/features/ledger/components/VoucherRegister.vue', 'utf8')
assert.ok(register.includes('<button v-if="withholding && canPay(voucher)"'), 'Pay is gated by the withholding view and the pay rule')
assert.ok(register.includes('@click="requestPayAction(voucher)"'), 'Pay button requests the pay action')
assert.ok(register.includes('function requestPayAction('), 'Pay action helper exists')
assert.ok(
  register.includes('withholdingPaymentRoute(props.withholding.component, voucher.id)'),
  'Pay opens the withholding payment voucher entry page',
)
assert.ok(register.includes('withholding && canPay(selectedVoucher)'), 'the details modal offers the same payment')
assert.ok(register.includes('matchesWithholdingView(voucher, view, items)'), 'register filtering reads the posted payment vouchers')
assert.ok(register.includes('Remitted by'), 'the paid register names the settling payment voucher')
assert.ok(!/requestAction\(\s*'post',\s*\[voucher\.id\],\s*`pay /.test(register), 'Pay no longer posts the source voucher')

console.log('Voucher proposed-journal account names, withholding registers and withholding payment vouchers passed')
