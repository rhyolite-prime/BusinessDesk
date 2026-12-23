// FX revaluation module tests (pure logic; no DOM or backend).
import assert from 'node:assert/strict'
import fs from 'node:fs'
import path from 'node:path'
import { fileURLToPath } from 'node:url'
import ts from '../../frontend/node_modules/typescript/lib/typescript.js'

const here = path.dirname(fileURLToPath(import.meta.url))
const root = path.resolve(here, '..', '..')

let checks = 0
const check = (cond, label) => { checks++; assert.ok(cond, label) }

/** Transpile a frontend TypeScript module to a data: URL, rewriting its
 * relative imports to further data: URLs so plain `node` can import it. */
async function loadTsModule(rel) {
  const cache = new Map()
  const toUrl = async (relPath) => {
    if (cache.has(relPath)) return cache.get(relPath)
    const abs = path.resolve(root, relPath)
    const source = fs.readFileSync(abs, 'utf8')
    let text = ts.transpileModule(source, {
      compilerOptions: { target: ts.ScriptTarget.ES2022, module: ts.ModuleKind.ESNext },
      fileName: abs,
    }).outputText
    const specs = [...text.matchAll(/from\s+['"](\.[^'"]+)['"]/g)].map((m) => m[1])
    for (const spec of specs) {
      let targetAbs = path.resolve(path.dirname(abs), spec)
      if (!fs.existsSync(targetAbs) && fs.existsSync(targetAbs + '.ts')) targetAbs += '.ts'
      const nested = await toUrl(path.relative(root, targetAbs))
      for (const quote of ["'", '"'])
        text = text.split(quote + spec + quote).join(quote + nested + quote)
    }
    const url = `data:text/javascript;base64,${Buffer.from(text).toString('base64')}`
    cache.set(relPath, url)
    return url
  }
  return await toUrl(rel)
}

const fxMod = await import(await loadTsModule('frontend/app/features/reports/fx-revaluation.ts'))
const { foreignCurrenciesForReport, computeFxRevaluation, fxAccountDefaultName, findFxAccounts, buildFxJournalProposal } = fxMod
const { parseLedgerAmount, formatLedgerAmount, convertBaseToTransactionAmount, convertLedgerAmount, parseLedgerRate } = await import(
  await loadTsModule('frontend/app/features/ledger/money.ts')
)

const { buildStandardTrialBalance } = await import(
  await loadTsModule('frontend/app/features/reports/standard-trial-balance.ts')
)

// --- Sample transactions (each pairs a foreign cash line with the local
// 11001-Trade Receivables leg, "normalized to a local equivalent"):
// T1 05/01/2026 USD 1,000 @10.50 = 10,500 | T2 12/01/2026 GBP 2,000 @13.40 = 26,800
// T3 20/01/2026 USD 2,500 @10.65 = 26,625 | T5 15/02/2026 GBP 3,200 @13.70 = 43,840
const accounts = [
  { id: 'acc-recv', accountNumber: '11001', accountName: 'Trade Receivables', type: 0, currencyId: null, status: 'active', isControlAccount: false, allowManualPosting: true, accountHeaderId: 'head-a' },
  { id: 'acc-usd', accountNumber: '10007', accountName: 'Cash in Bank - USD Account', type: 0, currencyId: 'cur-usd', status: 'active', isControlAccount: false, allowManualPosting: true, accountHeaderId: 'head-a' },
  { id: 'acc-gbp', accountNumber: '10008', accountName: 'Cash in Bank - GBP Account', type: 0, currencyId: 'cur-gbp', status: 'active', isControlAccount: false, allowManualPosting: true, accountHeaderId: 'head-a' },
  { id: 'acc-fx', accountNumber: '9101', accountName: 'Unrealized Foreign Exchange Gains', type: 3, currencyId: null, status: 'active', isControlAccount: false, allowManualPosting: true, accountHeaderId: 'head-o' },
  { id: 'acc-cash', accountNumber: '10001', accountName: 'Cash', type: 0, currencyId: null, status: 'active', isControlAccount: false, allowManualPosting: true, accountHeaderId: 'head-a' },
]
const lines = []
let seq = 0
function pair(date, localAmount, foreign) {
  const batchId = `b${++seq}`
  const base = {
    batchId, batchNumber: `JV-${seq}`, description: 'Sample pair', reference: '', source: 'general_journal',
    costCenterId: null, costCenter: null, date, batchDate: date, opening: false,
  }
  lines.push({ id: `l${++seq}`, ...base, accountId: 'acc-recv', accountName: 'Trade Receivables', type: 0,
    currency: 'GHS', rate: '1', debit: localAmount, credit: '0', transactionDebit: localAmount, transactionCredit: '0' })
  lines.push({ id: `l${++seq}`, ...base, accountId: foreign.accountId, accountName: foreign.accountName, type: 0,
    currency: foreign.currency, rate: foreign.rate, debit: '0', credit: localAmount,
    transactionDebit: '0', transactionCredit: foreign.amount })
}
pair('2026-01-05', '10500', { accountId: 'acc-usd', accountName: 'Cash in Bank - USD Account', currency: 'USD', rate: '10.50', amount: '1000' })
pair('2026-01-12', '26800', { accountId: 'acc-gbp', accountName: 'Cash in Bank - GBP Account', currency: 'GBP', rate: '13.40', amount: '2000' })
pair('2026-01-20', '26625', { accountId: 'acc-usd', accountName: 'Cash in Bank - USD Account', currency: 'USD', rate: '10.65', amount: '2500' })
pair('2026-02-15', '43840', { accountId: 'acc-gbp', accountName: 'Cash in Bank - GBP Account', currency: 'GBP', rate: '13.70', amount: '3200' })

const snapshot = {
  companyName: 'Example', unitName: 'HQ', currencyCode: 'GHS', decimals: 2, fiscalMonth: 1,
  generatedAt: '2026-03-01T08:00:00Z', through: '2026-02-28', accounts, lines, budgets: [],
}
const fullPeriod = { startDate: '2026-01-01', endDate: '2026-02-28' }
const foreignLineIds = lines.filter((l) => l.currency !== 'GHS').map((l) => l.id)
const localLineIds = lines.filter((l) => l.currency === 'GHS').map((l) => l.id)

// --- foreignCurrenciesForReport: distinct foreign currencies only, latest rate
{
  const currencies = foreignCurrenciesForReport(snapshot, fullPeriod)
  check(currencies.length === 2, 'two distinct foreign currencies in period')
  check(currencies[0].code === 'GBP' && currencies[0].currentRate === '13.70', 'GBP latest rate from the Feb pair')
  check(currencies[1].code === 'USD' && currencies[1].currentRate === '10.65', 'USD latest rate from the Jan 20 pair')
  const january = foreignCurrenciesForReport(snapshot, { startDate: '2026-01-01', endDate: '2026-01-31' })
  check(january.find((c) => c.code === 'GBP')?.currentRate === '13.40', 'rate respects the report period')
  check(foreignCurrenciesForReport(snapshot, { startDate: '2026-03-01', endDate: '2026-03-31' }).length === 0, 'empty period has no currencies')
}

// --- computeFxRevaluation: pair-by-pair restatement at the entered rates
{
  const plan = computeFxRevaluation(snapshot, fullPeriod, { USD: '11.00', GBP: '13.00' })
  check(plan.accountDeltas.length === 2, 'one delta per foreign account')
  check(plan.accountDeltas[0].accountId === 'acc-gbp' && plan.accountDeltas[0].delta === '3040.000000',
    'GBP gain: (2000+3200)x13 restated vs 26800+43840 recorded')
  check(plan.accountDeltas[1].accountId === 'acc-usd' && plan.accountDeltas[1].delta === '-1375.000000',
    'USD loss: (1000+2500)x11 restated vs 10500+26625 recorded')
  check(plan.total === '1665.000000', 'running total of gains/losses across transactions')
  check(plan.currencies.find((c) => c.code === 'USD')?.newRate === '11.00', 'entered USD rate recorded')
  check(plan.currencies.find((c) => c.code === 'GBP')?.newRate === '13.00', 'entered GBP rate recorded')
  // Only the foreign legs are restated; the normalized local legs stay put.
  for (const id of foreignLineIds) {
    const adj = plan.lineAdjustments[id]
    check(!!adj && typeof adj.credit === 'string' && typeof adj.debit === 'string', `adjustment present for ${id}`)
  }
  for (const id of localLineIds) check(plan.lineAdjustments[id] === undefined, `local leg untouched (${id})`)
  const t1 = plan.lineAdjustments[foreignLineIds[0]]
  check(t1.credit === '11000.000000' && t1.debit === '0.000000', 'T1 USD 1,000 restated at 11.00')
  const t3 = plan.lineAdjustments[foreignLineIds[2]]
  check(t3.credit === '27500.000000', 'T3 USD 2,500 restated at 11.00')
}

// --- default rates (untouched modal) restate older pairs to the latest rate
{
  const plan = computeFxRevaluation(snapshot, fullPeriod, {})
  check(plan.currencies.every((c) => c.newRate === c.currentRate), 'defaults equal current rates')
  check(plan.accountDeltas.find((d) => d.accountId === 'acc-usd')?.delta === '-150.000000',
    'USD: T1 restated 1000x10.65=10650 vs 10500, T3 already at 10.65')
  check(plan.accountDeltas.find((d) => d.accountId === 'acc-gbp')?.delta === '-600.000000',
    'GBP: T2 restated 2000x13.70=27400 vs 26800, T5 already at 13.70')
  check(plan.total === '-750.000000', 'default-rate running total')
  // Invalid/zero rates cannot break the run: they fall back to the current rate.
  const safe = computeFxRevaluation(snapshot, fullPeriod, { USD: '0', GBP: 'nonsense' })
  check(safe.currencies.every((c) => c.newRate === c.currentRate), 'invalid rates fall back to current')
}

// --- fxAccountDefaultName / findFxAccounts
{
  check(fxAccountDefaultName('1665.000000') === 'Unrealized Foreign Exchange Gains', 'gain name')
  check(fxAccountDefaultName('-1665.000000') === 'Unrealized Foreign Exchange Loss', 'loss name')
  check(fxAccountDefaultName('0.000000') === 'Unrealized Foreign Exchange Gains', 'zero defaults to gains')
  const found = findFxAccounts([
    accounts[0], accounts[1],
    { id: 'x1', accountNumber: '9103', accountName: 'Unrealized  Exchange Loss', type: 3, currencyId: null },
    { id: 'x2', accountNumber: '9102', accountName: 'FX Gains', type: 3, currencyId: null },
    { id: 'x3', accountNumber: '4001', accountName: 'Sales', type: 4, currencyId: null },
  ])
  check(found.length === 2 && found[0].accountNumber === '9102' && found[1].accountNumber === '9103',
    'finds FX gain/loss accounts, sorted by number, ignores Sales')
  check(!findFxAccounts(accounts).some((a) => a.accountName === 'Cash'), 'plain cash account is not an FX account')
}

// --- buildFxJournalProposal: debit foreign accounts, credit/offset the FX
// account so the entry balances.
{
  const deltas = [
    { accountId: 'acc-gbp', currencyCode: 'GBP', delta: '3040.000000' },
    { accountId: 'acc-usd', currencyCode: 'USD', delta: '-1375.000000' },
  ]
  const proposal = buildFxJournalProposal({
    accountDeltas: deltas,
    accounts,
    baseCurrencyId: 'cur-ghs',
    baseCurrencyCode: 'GHS',
    fxAccount: { id: 'acc-fx', accountNumber: '9101', accountName: 'Unrealized Foreign Exchange Gains' },
    rates: { GBP: '13.00', USD: '11.00' },
    date: '2026-02-28',
    description: 'Unrealized FX revaluation 2026-01-01 to 2026-02-28',
  })
  check(proposal.lines.length === 3, 'two foreign lines plus the FX balancing line')
  const [gbpLine, usdLine, fxLine] = proposal.lines
  check(gbpLine.accountId === 'acc-gbp' && gbpLine.debit !== '0.000000' && gbpLine.credit === '0.000000',
    'GBP gain is debited to the foreign account')
  check(gbpLine.currencyId === 'cur-gbp' && gbpLine.currencyCode === 'GBP' && gbpLine.exchangeRate === '13.00',
    'foreign line carries its currency and entered rate')
  check(gbpLine.accountLabel === '10008 · Cash in Bank - GBP Account', 'account label retained for the wizard')
  check(usdLine.accountId === 'acc-usd' && usdLine.credit !== '0.000000' && usdLine.debit === '0.000000',
    'USD loss is credited to the foreign account')
  check(fxLine.accountId === 'acc-fx' && fxLine.credit === '1665.000002' && fxLine.debit === '0.000000',
    'FX account credited the net total so the entry balances')
  check(fxLine.exchangeRate === '1' && fxLine.currencyId === 'cur-ghs' && fxLine.currencyCode === 'GHS',
    'FX balancing line is base currency at rate 1')
  check(fxLine.description === 'Unrealized FX revaluation 2026-01-01 to 2026-02-28', 'description reaches the FX line')
  check(proposal.hasForeign === true && proposal.posted === '1665.000002', 'posted foreign total recorded')
  // Exact base-currency balance under the server's rules (round per line, 6dp).
  const baseOf = (line, side) =>
    convertLedgerAmount(parseLedgerAmount(line[side]), parseLedgerRate(line.exchangeRate))
  const balance = proposal.lines.reduce((sum, line) => sum + baseOf(line, 'debit') - baseOf(line, 'credit'), 0n)
  check(balance === 0n, 'proposal balances exactly in base currency')
  for (const line of proposal.lines) {
    check(parseLedgerRate(line.exchangeRate) !== null, 'server-valid rate')
    const amount = line.debit !== '0.000000' ? line.debit : line.credit
    const base = convertLedgerAmount(parseLedgerAmount(amount), parseLedgerRate(line.exchangeRate))
    check(base > 0n, 'positive amounts do not round away to zero')
  }

  // Loss-only: the FX account is debited instead, still balanced.
  const loss = buildFxJournalProposal({
    accountDeltas: [{ accountId: 'acc-usd', currencyCode: 'USD', delta: '-16.000000' }],
    accounts,
    baseCurrencyId: 'cur-ghs',
    baseCurrencyCode: 'GHS',
    fxAccount: { id: 'acc-fx', accountNumber: '9101', accountName: 'Unrealized Foreign Exchange Loss' },
    rates: { USD: '16.00' },
    date: '2026-02-28',
    description: 'loss',
  })
  check(loss.lines.length === 2, 'loss proposal: foreign line plus FX line')
  check(loss.lines[1].debit === '16.000000' && loss.lines[1].credit === '0.000000', 'loss debits the FX account')
  check(loss.posted === '-16.000000', 'posted carries the signed foreign total (loss is negative)')
  const lossBalance = loss.lines.reduce((sum, line) => sum + baseOf(line, 'debit') - baseOf(line, 'credit'), 0n)
  check(lossBalance === 0n, 'loss proposal balances')

  // Zero deltas and accounts without a currency id are skipped; with nothing
  // foreign left there is no FX balancing line at all.
  const skipped = buildFxJournalProposal({
    accountDeltas: [
      { accountId: 'acc-usd', currencyCode: 'USD', delta: '0.000000' },
      { accountId: 'acc-cash', currencyCode: 'GHS', delta: '-4.000000' },
    ],
    accounts,
    baseCurrencyId: 'cur-ghs',
    baseCurrencyCode: 'GHS',
    fxAccount: { id: 'acc-fx', accountNumber: '9101', accountName: 'Unrealized Foreign Exchange Gains' },
    rates: {},
    date: '2026-02-28',
    description: 'skipped',
  })
  check(skipped.lines.length === 0 && skipped.hasForeign === false, 'no foreign currency means nothing to propose')

  // A round-trip keeps the server's rounding invariant up to dust (the FX
  // balancing line absorbs the sub-unit remainder).
  const rate13 = parseLedgerRate('13.00')
  const amount = convertBaseToTransactionAmount(3040000000n, rate13)
  const back = convertLedgerAmount(amount, rate13)
  check(back >= 3040000000n && back - 3040000000n <= 10n, 'round trip preserves the base amount within dust')
}

// --- Signed amounts with a fractional part: the sign belongs in front only.
for (const [units, text] of [
  [-1375500000n, '-1375.500000'], [-500000n, '-0.500000'], [-1n, '-0.000001'],
  [-16000000n, '-16.000000'], [0n, '0.000000'], [1375500000n, '1375.500000'],
]) check(formatLedgerAmount(units) === text, `formats ${units} as ${text}`)

// --- An edited rate producing a fractional net loss renders and is proposed
// in full (regression: "Invalid ledger decimal in report snapshot.").
for (const [rate, total] of [['10.6501', '-150.350000'], ['10.6073', '-0.550000']]) {
  const usd = { ...snapshot, lines: lines.filter((l) => ['2026-01-05', '2026-01-20'].includes(l.date)) }
  const plan = computeFxRevaluation(usd, fullPeriod, { USD: rate })
  check(plan.total === total && plan.accountDeltas[0].delta === total, `fractional loss at ${rate}`)
  check(fxAccountDefaultName(plan.total) === 'Unrealized Foreign Exchange Loss', 'fractional loss is named a loss')
  const fxAccount = { id: 'acc-fx', number: '9101', name: 'Unrealized Foreign Exchange Loss' }
  for (const subtype of ['I', 'II', 'III']) {
    const { report, warnings } = buildStandardTrialBalance(
      { ...usd, accounts: accounts.map((a) => ({ id: a.id, number: a.accountNumber, name: a.accountName, type: a.type })) },
      { subtype, ...fullPeriod, revalue: { lineAdjustments: plan.lineAdjustments, total, fxAccount, sectionTitle: 'Other Income' } },
    )
    const row = report.sections.find((s) => s.title === 'Other Income').rows[0]
    check(row[subtype === 'I' ? 2 : 3] === total.slice(1, -4), `type ${subtype} presents the loss as a debit`)
    check(!warnings.some((w) => w.includes('does not balance')), `type ${subtype} still balances`)
  }
  const proposal = buildFxJournalProposal({
    accountDeltas: plan.accountDeltas, accounts, baseCurrencyId: 'cur-ghs', baseCurrencyCode: 'GHS',
    fxAccount: { id: 'acc-fx', accountNumber: '9101', accountName: fxAccount.name }, rates: { USD: rate }, date: '2026-02-28',
  })
  check(proposal.lines.length === 2, 'fractional loss is not dropped from the journal proposal')
  check(proposal.lines[0].credit !== '0.000000' && proposal.lines[1].debit !== '0.000000', 'loss sides are correct')
}

console.log(`${checks} fx revaluation checks passed`)
