import assert from 'node:assert/strict'
import {
  EXECUTE_STAGES,
  canLeavePrepare,
  canLeaveReview,
  checkCounts,
  formatMoney,
  netResultLabel,
  periodLabel,
  stepIndexForRun,
  wizardProgressPercent,
} from '../../frontend/app/features/ledger/period-closing.ts'

let checks = 0
const eq = (actual, expected) => {
  assert.deepEqual(actual, expected)
  checks++
}

// Period labels
eq(periodLabel(202611), 'November 2026')
eq(periodLabel(202601), 'January 2026')
eq(periodLabel(202613), '202613')
eq(periodLabel(null), '—')
eq(periodLabel(undefined), '—')

// Money formatting: exact BigInt rounding, thousands separators
eq(formatMoney('0'), '0.00')
eq(formatMoney(''), '0.00')
eq(formatMoney(null), '0.00')
eq(formatMoney('1234567.891'), '1,234,567.89')
eq(formatMoney('1.005'), '1.01')
eq(formatMoney('1.004'), '1.00')
eq(formatMoney('-45.5'), '-45.50')
eq(formatMoney('-0.004'), '0.00')
eq(formatMoney('99999999999999.999999'), '100,000,000,000,000.00')
eq(formatMoney('abc'), 'abc')

// Net result classification
eq(netResultLabel('35000'), { amount: '35,000.00', kind: 'profit' })
eq(netResultLabel('-15000'), { amount: '-15,000.00', kind: 'loss' })
eq(netResultLabel('0'), { amount: '0.00', kind: 'zero' })

// Check counts
const sample = [
  { key: 'a', label: 'A', status: 'pass', detail: '' },
  { key: 'b', label: 'B', status: 'pass', detail: '' },
  { key: 'c', label: 'C', status: 'blocker', detail: '' },
  { key: 'd', label: 'D', status: 'warning', detail: '' },
]
eq(checkCounts(sample), { pass: 2, blocker: 1, warning: 1, total: 4 })
eq(checkCounts(null), { pass: 0, blocker: 0, warning: 0, total: 0 })
eq(checkCounts([]), { pass: 0, blocker: 0, warning: 0, total: 0 })

// Progressive percentage across the 3 steps
const base = {
  stepIndex: 0,
  checksLoaded: false,
  hasBlockers: false,
  cutoffConfirmed: false,
  policyChosen: false,
  reviewLoaded: false,
  warningsAcknowledged: false,
  hasWarnings: false,
  reasonValid: false,
  finalConfirmed: false,
  executing: false,
  completed: false,
}
eq(wizardProgressPercent(base), 0)
eq(wizardProgressPercent({ ...base, checksLoaded: true, hasBlockers: true }), 13)
eq(wizardProgressPercent({ ...base, checksLoaded: true }), 23)
eq(
  wizardProgressPercent({
    ...base,
    checksLoaded: true,
    hasBlockers: true,
    cutoffConfirmed: true,
  }),
  23,
)
eq(
  wizardProgressPercent({ ...base, checksLoaded: true, cutoffConfirmed: true }),
  33,
)
eq(
  wizardProgressPercent({
    ...base,
    stepIndex: 1,
    policyChosen: true,
    reviewLoaded: true,
  }),
  67,
)
eq(
  wizardProgressPercent({
    ...base,
    stepIndex: 1,
    policyChosen: true,
    reviewLoaded: true,
    hasWarnings: true,
  }),
  60,
)
eq(
  wizardProgressPercent({
    ...base,
    stepIndex: 1,
    policyChosen: true,
    reviewLoaded: true,
    hasWarnings: true,
    warningsAcknowledged: true,
  }),
  67,
)
eq(
  wizardProgressPercent({
    ...base,
    stepIndex: 2,
    reasonValid: true,
    finalConfirmed: true,
  }),
  97,
)
eq(wizardProgressPercent({ ...base, stepIndex: 2, executing: true }), 98)
eq(wizardProgressPercent({ ...base, stepIndex: 2, completed: true }), 100)
eq(wizardProgressPercent({ ...base, stepIndex: 9, completed: true }), 100)

// Step gates
const gates = {
  checksLoaded: true,
  hasBlockers: false,
  cutoffConfirmed: true,
  policy: 'retain',
  reviewLoaded: true,
  hasWarnings: false,
  warningsAcknowledged: false,
}
eq(canLeavePrepare(gates), true)
eq(canLeavePrepare({ ...gates, cutoffConfirmed: false }), false)
eq(canLeavePrepare({ ...gates, hasBlockers: true }), false)
eq(canLeavePrepare({ ...gates, checksLoaded: false }), false)
eq(canLeaveReview(gates), true)
eq(canLeaveReview({ ...gates, policy: null }), false)
eq(canLeaveReview({ ...gates, reviewLoaded: false }), false)
eq(canLeaveReview({ ...gates, hasWarnings: true }), false)
eq(
  canLeaveReview({
    ...gates,
    hasWarnings: true,
    warningsAcknowledged: true,
  }),
  true,
)
eq(canLeaveReview({ ...gates, hasBlockers: true }), false)

// Resume step mapping
eq(stepIndexForRun(null), 0)
eq(stepIndexForRun({ status: 'preparing', policy: null }), 0)
eq(stepIndexForRun({ status: 'preparing', policy: 'transfer' }), 1)
eq(stepIndexForRun({ status: 'ready', policy: 'retain' }), 2)
eq(stepIndexForRun({ status: 'closed', policy: 'transfer' }), 2)

eq(EXECUTE_STAGES.length, 5)

console.log(`${checks} period closing wizard checks passed`)
