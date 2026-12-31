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
const { fxRevaluationPlan, fxAccountDefaultName, findFxAccounts, buildFxJournalProposal } = fxMod
const { parseLedgerAmount, formatLedgerAmount, convertBaseToTransactionAmount, convertLedgerAmount, parseLedgerRate } = await import(
  await loadTsModule('frontend/app/features/ledger/money.ts')
)

const { buildStandardTrialBalance } = await import(
  await loadTsModule('frontend/app/features/reports/standard-trial-balance.ts')
)

const accounts = [
  { id: 'acc-recv', accountNumber: '11001', accountName: 'Trade Receivables', type: 0, currencyId: null, status: 'active', isControlAccount: false, allowManualPosting: true, accountHeaderId: 'head-a' },
  { id: 'acc-usd', accountNumber: '10007', accountName: 'Cash in Bank - USD Account', type: 0, currencyId: 'cur-usd', status: 'active', isControlAccount: false, allowManualPosting: true, accountHeaderId: 'head-a' },
  { id: 'acc-gbp', accountNumber: '10008', accountName: 'Cash in Bank - GBP Account', type: 0, currencyId: 'cur-gbp', status: 'active', isControlAccount: false, allowManualPosting: true, accountHeaderId: 'head-a' },
  { id: 'acc-fx', accountNumber: '9101', accountName: 'Unrealized Foreign Exchange Gains', type: 3, currencyId: null, status: 'active', isControlAccount: false, allowManualPosting: true, accountHeaderId: 'head-o' },
  { id: 'acc-cash', accountNumber: '10001', accountName: 'Cash', type: 0, currencyId: null, status: 'active', isControlAccount: false, allowManualPosting: true, accountHeaderId: 'head-a' },
]
// The report service finds the currencies and restates the lines (covered by
// service_pg_test.cc); the plan nets its changes per account and in total.
{
  const plan = fxRevaluationPlan({
    currencies: [],
    changes: [
      { accountId: 'acc-gbp', currencyCode: 'GBP', debit: '3040.000000', credit: '0.000000' },
      { accountId: 'acc-usd', currencyCode: 'USD', debit: '-0.250000', credit: '1374.750000' },
      { accountId: 'acc-cash', currencyCode: 'EUR', debit: '5.000001', credit: '5.000001' },
    ],
  })
  check(plan.accountDeltas.map((d) => `${d.accountId} ${d.currencyCode} ${d.delta}`).join() ===
    'acc-gbp GBP 3040.000000,acc-usd USD -1375.000000,acc-cash EUR 0.000000', 'debit less credit change per account')
  check(plan.total === '1665.000000', 'signed total of gains and losses')
  const none = fxRevaluationPlan({ currencies: [], changes: [] })
  check(none.accountDeltas.length === 0 && none.total === '0.000000', 'nothing to restate')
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
const snapshot = {
  companyName: 'Example', unitName: 'HQ', currencyCode: 'GHS', decimals: 2, fiscalMonth: 1,
  generatedAt: '2026-03-01T08:00:00Z', through: '2026-02-28',
  accounts: accounts.map((a) => ({ id: a.id, number: a.accountNumber, name: a.accountName, type: a.type })),
  balances: [
    { accountId: 'acc-recv', type: 0, date: '2026-01-05', debit: '37125.000000', credit: '0.000000' },
    { accountId: 'acc-usd', type: 0, date: '2026-01-05', debit: '0.000000', credit: '37125.000000' },
  ],
  postedAccounts: [], costCenters: [], revaluation: null,
}
for (const [rate, total, change] of [['10.6501', '-150.350000', '150.350000'], ['10.6073', '-0.550000', '0.550000']]) {
  // USD 1,000 and 2,500 paid out at 10.50 and 10.65, restated at the new rate.
  const changes = [{ accountId: 'acc-usd', currencyCode: 'USD', debit: '0.000000', credit: change }]
  const plan = fxRevaluationPlan({ currencies: [], changes })
  check(plan.total === total && plan.accountDeltas[0].delta === total, `fractional loss at ${rate}`)
  check(fxAccountDefaultName(plan.total) === 'Unrealized Foreign Exchange Loss', 'fractional loss is named a loss')
  const fxAccount = { id: 'acc-fx', number: '9101', name: 'Unrealized Foreign Exchange Loss' }
  for (const subtype of ['I', 'II', 'III']) {
    const { report, warnings } = buildStandardTrialBalance(
      snapshot,
      { subtype, startDate: '2026-01-01', endDate: '2026-02-28', revalue: { changes, total, fxAccount, sectionTitle: 'Other Income' } },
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
