import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { ref, reactive, watch, watchEffect, toRaw, nextTick } from '../../frontend/node_modules/vue/dist/vue.esm-bundler.js'
import { journalDeficit, journalBalancingAmounts } from '../../frontend/app/features/ledger/journal-deficit.ts'

// 1. Verify template bindings and logic in frontend/app/pages/ledger/journals/new.vue
const page = readFileSync('frontend/app/pages/ledger/journals/new.vue', 'utf8')

// Default initialization with 2 rows for double entry
assert.match(page, /lines\.value\s*=\s*row\s*\?\s*row\.lines\.map[\s\S]*?:\s*\[blank\(\),\s*blank\(\)\]/)
assert.match(page, /while\s*\(\s*lines\.value\.length\s*<\s*2\s*\)/)

// Reactive handlers bound to row inputs
assert.match(page, /@input="onInputReference\(l,\s*i\)"/)
assert.match(page, /@update:model-value="value\s*=>\s*onSelectCostCenter\(l,\s*i,\s*value\)"/)
assert.match(page, /@input="onInputDescription\(l,\s*i\)"/)
assert.match(page, /@input="onInputTransactionDate\(l,\s*i\)"/)
assert.match(page, /@input="onInputCheque\(l,\s*i\)"/)

// Watcher for reactive synchronization
assert.match(page, /watch\(\s*\[\s*\(\)\s*=>\s*lines\.value\[0\]\?\.referenceNumber/)
assert.match(page, /\(\)\s*=>\s*lines\.value\[0\]\?\.chequeNumber/)
assert.match(page, /\(\)\s*=>\s*lines\.value\[0\]\?\.costCenterId/)
assert.match(page, /\(\)\s*=>\s*lines\.value\[0\]\?\.description/)
assert.match(page, /\(\)\s*=>\s*lines\.value\[0\]\?\.transactionDate/)

// Fresh two-row balancing runs in local mode too (not only multi-currency)
assert.doesNotMatch(page, /original\.value\s*\|\|\s*!form\.isMultiCurrency\s*\|\|\s*lines\.value\.length\s*!==\s*2/)

// The reverse direction mirrors a typed second row into the first row's local equivalent
assert.match(page, /journalDeficit\(\[second\]\)/)
assert.match(page, /journalBalancingAmounts\(deficit, first\.exchangeRate\)/)
assert.match(page, /First line set to the local equivalent of the second line/)

// Add line logic picking last entered data for Ref No, OU, description, transaction date
assert.match(page, /line\.referenceNumber\s*=\s*ref/)
assert.match(page, /line\.costCenterId\s*=\s*ou/)
assert.match(page, /line\.description\s*=\s*l\.description/)
assert.match(page, /line\.transactionDate\s*=\s*dt/)

// 2. Behavioral test of reactive double-entry mirroring and addLine propagation
function realDate(s) {
  if (!/^\d{4}-\d{2}-\d{2}$/.test(s) || s < '1900-01-01' || s > '2999-12-31') return false
  const d = new Date(`${s}T00:00:00Z`)
  return !Number.isNaN(d.getTime()) && d.toISOString().slice(0, 10) === s
}

function createJournalSession() {
  const loaded = ref(true)
  const readonly = ref(false)
  const original = ref(null)
  const form = reactive({ batchDate: '2026-11-19', description: '', isMultiCurrency: false })
  const options = ref({ baseCurrencyId: 'curr-1' })
  const header = reactive({ costCenterId: null })
  const manualLineDescriptions = new WeakSet()

  function blank() {
    return {
      accountId: '',
      currencyId: options.value.baseCurrencyId,
      costCenterId: header.costCenterId,
      exchangeRate: '1',
      debit: '0',
      credit: '0',
      description: '',
      referenceNumber: '',
      chequeNumber: '',
      transactionDate: form.batchDate,
    }
  }

  const lines = ref([blank(), blank()])

  const secondRowEdited = reactive({
    referenceNumber: false,
    chequeNumber: false,
    costCenterId: false,
    description: false,
    transactionDate: false,
  })
  const lastSyncedRow2 = reactive({
    referenceNumber: '',
    chequeNumber: '',
    costCenterId: null,
    description: '',
    transactionDate: lines.value[0]?.transactionDate || form.batchDate,
  })

  function onInputReference(line, index) {
    if (index === 0 && !original.value && lines.value[1]) {
      if (!secondRowEdited.referenceNumber && lines.value[1].referenceNumber === lastSyncedRow2.referenceNumber) {
        lines.value[1].referenceNumber = line.referenceNumber
        lastSyncedRow2.referenceNumber = line.referenceNumber
      }
    } else if (index === 1) {
      secondRowEdited.referenceNumber = true
    }
  }

  function onInputCheque(line, index) {
    if (index === 0 && !original.value && lines.value[1]) {
      if (!secondRowEdited.chequeNumber && lines.value[1].chequeNumber === lastSyncedRow2.chequeNumber) {
        lines.value[1].chequeNumber = line.chequeNumber
        lastSyncedRow2.chequeNumber = line.chequeNumber
      }
    } else if (index === 1) {
      secondRowEdited.chequeNumber = true
    }
  }

  function onSelectCostCenter(line, index, value) {
    line.costCenterId = value || null
    if (index === 0 && !original.value && lines.value[1]) {
      if (!secondRowEdited.costCenterId && lines.value[1].costCenterId === lastSyncedRow2.costCenterId) {
        lines.value[1].costCenterId = line.costCenterId
        lastSyncedRow2.costCenterId = line.costCenterId
      }
    } else if (index === 1) {
      secondRowEdited.costCenterId = true
    }
  }

  function onInputDescription(line, index) {
    manualLineDescriptions.add(toRaw(line))
    if (index === 0 && !original.value && lines.value[1]) {
      if (!secondRowEdited.description && lines.value[1].description === lastSyncedRow2.description) {
        lines.value[1].description = line.description
        manualLineDescriptions.add(toRaw(lines.value[1]))
        lastSyncedRow2.description = line.description
      }
    } else if (index === 1) {
      secondRowEdited.description = true
    }
  }

  function onInputTransactionDate(line, index) {
    if (index === 0 && !original.value && lines.value[1]) {
      if (!secondRowEdited.transactionDate && lines.value[1].transactionDate === lastSyncedRow2.transactionDate) {
        lines.value[1].transactionDate = line.transactionDate
        lastSyncedRow2.transactionDate = line.transactionDate
      }
    } else if (index === 1) {
      secondRowEdited.transactionDate = true
    }
  }

  watch(
    [
      () => lines.value[0]?.referenceNumber,
      () => lines.value[0]?.chequeNumber,
      () => lines.value[0]?.costCenterId,
      () => lines.value[0]?.description,
      () => lines.value[0]?.transactionDate,
    ],
    ([refNo, cheque, ou, desc, transDate]) => {
      if (!loaded.value || readonly.value || original.value || lines.value.length < 2) return
      const first = lines.value[0]
      const second = lines.value[1]
      if (!first || !second) return

      if (refNo !== undefined && !secondRowEdited.referenceNumber && second.referenceNumber === lastSyncedRow2.referenceNumber) {
        second.referenceNumber = refNo
        lastSyncedRow2.referenceNumber = refNo
      }

      if (cheque !== undefined && !secondRowEdited.chequeNumber && second.chequeNumber === lastSyncedRow2.chequeNumber) {
        second.chequeNumber = cheque
        lastSyncedRow2.chequeNumber = cheque
      }

      if (ou !== undefined && !secondRowEdited.costCenterId && second.costCenterId === lastSyncedRow2.costCenterId) {
        second.costCenterId = ou
        lastSyncedRow2.costCenterId = ou
      }

      if (desc !== undefined && (manualLineDescriptions.has(toRaw(first)) || desc.trim() !== '')) {
        if (!secondRowEdited.description && second.description === lastSyncedRow2.description) {
          second.description = desc
          manualLineDescriptions.add(toRaw(second))
          lastSyncedRow2.description = desc
        }
      }

      if (transDate !== undefined && !secondRowEdited.transactionDate && second.transactionDate === lastSyncedRow2.transactionDate) {
        second.transactionDate = transDate
        lastSyncedRow2.transactionDate = transDate
      }
    },
    { flush: 'sync' }
  )

  function addLine() {
    const line = blank()
    if (lines.value.length >= 2) {
      for (let i = lines.value.length - 1; i >= 0; i--) {
        const ref = lines.value[i].referenceNumber
        if (ref && ref.trim()) {
          line.referenceNumber = ref
          break
        }
      }

      for (let i = lines.value.length - 1; i >= 0; i--) {
        const ou = lines.value[i].costCenterId
        if (ou !== null && ou !== undefined && ou !== '') {
          line.costCenterId = ou
          break
        }
      }

      for (let i = lines.value.length - 1; i >= 0; i--) {
        const l = lines.value[i]
        if (l.description && l.description.trim() && manualLineDescriptions.has(toRaw(l))) {
          line.description = l.description
          manualLineDescriptions.add(toRaw(line))
          break
        }
      }

      for (let i = lines.value.length - 1; i >= 0; i--) {
        const dt = lines.value[i].transactionDate
        if (dt && realDate(dt)) {
          line.transactionDate = dt
          break
        }
      }
    }
    lines.value.push(line)
  }

  const manualAmounts = reactive(new WeakSet())
  function typeAmount(line, side, value) {
    manualAmounts.add(toRaw(line))
    line[side] = value
    if (Number(value) > 0) line[side === 'debit' ? 'credit' : 'debit'] = '0'
  }

  return {
    lines,
    loaded,
    readonly,
    original,
    manualLineDescriptions,
    onInputReference,
    onSelectCostCenter,
    onInputDescription,
    onInputTransactionDate,
    addLine,
    secondRowEdited,
    onInputCheque,
    manualAmounts,
    typeAmount,
  }
}

// Fresh two-row balancing as implemented in the page: local mode included.
function attachLocalBalancing(session) {
  const { lines, loaded, readonly, original, manualAmounts } = session
  watchEffect(() => {
    if (!loaded.value || readonly.value || original.value || lines.value.length !== 2) return
    const first = lines.value[0],
      second = lines.value[1]
    if (!first || !second) return
    if (manualAmounts.has(toRaw(second))) {
      if (manualAmounts.has(toRaw(first))) return
      const deficit = journalDeficit([second])
      const suggested = deficit === null ? null : journalBalancingAmounts(deficit, first.exchangeRate)
      first.debit = suggested?.debit || '0'
      first.credit = suggested?.credit || '0'
      return
    }
    const deficit = journalDeficit([first])
    const suggested = deficit === null ? null : journalBalancingAmounts(deficit, second.exchangeRate)
    second.debit = suggested?.debit || '0'
    second.credit = suggested?.credit || '0'
  })
}

// Test Case 1: Initialized with 2 rows
const session = createJournalSession()
assert.equal(session.lines.value.length, 2, 'Journal form initializes with exactly 2 rows by default')

// Test Case 2: Entering Ref No on row 1 reactively updates row 2
session.lines.value[0].referenceNumber = 'REF-123'
session.onInputReference(session.lines.value[0], 0)
assert.equal(session.lines.value[1].referenceNumber, 'REF-123', 'Ref No repeats on second row reactively')

// Test Case 3: Selecting OU on row 1 reactively updates row 2
session.onSelectCostCenter(session.lines.value[0], 0, 'ou-finance')
assert.equal(session.lines.value[0].costCenterId, 'ou-finance')
assert.equal(session.lines.value[1].costCenterId, 'ou-finance', 'OU repeats on second row reactively')

// Test Case 4: Entering description on row 1 reactively updates row 2
session.lines.value[0].description = 'Office equipment purchase'
session.onInputDescription(session.lines.value[0], 0)
assert.equal(session.lines.value[1].description, 'Office equipment purchase', 'Description repeats on second row reactively')

// Test Case 5: Changing transaction date on row 1 reactively updates row 2
session.lines.value[0].transactionDate = '2026-11-20'
session.onInputTransactionDate(session.lines.value[0], 0)
assert.equal(session.lines.value[1].transactionDate, '2026-11-20', 'Transaction date repeats on second row reactively')

// Test Case 6: Adding row 3 picks the last entered data for Ref No, OU, description, transaction date
session.addLine()
assert.equal(session.lines.value.length, 3, 'New row added aside the first 2 rows')
const row3 = session.lines.value[2]
assert.equal(row3.referenceNumber, 'REF-123', 'Row 3 inherits last entered Ref No')
assert.equal(row3.costCenterId, 'ou-finance', 'Row 3 inherits last entered OU')
assert.equal(row3.description, 'Office equipment purchase', 'Row 3 inherits last entered description')
assert.equal(row3.transactionDate, '2026-11-20', 'Row 3 inherits last entered transaction date')

// Test Case 7: Changing data on row 3 propagates to newly added row 4
session.lines.value[2].referenceNumber = 'REF-999'
session.lines.value[2].description = 'Shipping fee'
session.manualLineDescriptions.add(toRaw(session.lines.value[2]))
session.lines.value[2].costCenterId = 'ou-logistics'
session.lines.value[2].transactionDate = '2026-11-21'

session.addLine()
assert.equal(session.lines.value.length, 4)
const row4 = session.lines.value[3]
assert.equal(row4.referenceNumber, 'REF-999', 'Row 4 inherits last entered Ref No from row 3')
assert.equal(row4.costCenterId, 'ou-logistics', 'Row 4 inherits last entered OU from row 3')
assert.equal(row4.description, 'Shipping fee', 'Row 4 inherits last entered description from row 3')
assert.equal(row4.transactionDate, '2026-11-21', 'Row 4 inherits last entered transaction date from row 3')

// Test Case 8: Manual edits on row 2 decouple row 2 for that field
const session2 = createJournalSession()
session2.lines.value[0].referenceNumber = 'REF-A'
session2.onInputReference(session2.lines.value[0], 0)
assert.equal(session2.lines.value[1].referenceNumber, 'REF-A')

// User explicitly changes row 2's Ref No
session2.lines.value[1].referenceNumber = 'REF-CUSTOM'
session2.onInputReference(session2.lines.value[1], 1)

// Now user edits row 1 Ref No again
session2.lines.value[0].referenceNumber = 'REF-A2'
session2.onInputReference(session2.lines.value[0], 0)
assert.equal(session2.lines.value[1].referenceNumber, 'REF-CUSTOM', 'Manual edit on row 2 is preserved')

// Test Case 9: Cheque number mirrors to row 2 and decouples on manual edit
const session3 = createJournalSession()
session3.lines.value[0].chequeNumber = 'CHQ-4455'
session3.onInputCheque(session3.lines.value[0], 0)
assert.equal(session3.lines.value[1].chequeNumber, 'CHQ-4455', 'Cheque number repeats on second row reactively')
session3.lines.value[1].chequeNumber = 'CHQ-OWN'
session3.onInputCheque(session3.lines.value[1], 1)
session3.lines.value[0].chequeNumber = 'CHQ-6677'
session3.onInputCheque(session3.lines.value[0], 0)
assert.equal(session3.lines.value[1].chequeNumber, 'CHQ-OWN', 'Manual cheque edit on row 2 is preserved')

// Test Case 10: typing an amount on row 1 balances row 2 on the opposite side (local mode)
const session4 = createJournalSession()
attachLocalBalancing(session4)
session4.typeAmount(session4.lines.value[0], 'debit', '100')
await nextTick()
assert.equal(session4.lines.value[1].credit, '100.000000', 'Row 1 debit balances row 2 credit')
assert.equal(session4.lines.value[1].debit, '0.000000', 'Row 2 stays on a single side')
session4.typeAmount(session4.lines.value[0], 'credit', '40')
await nextTick()
assert.equal(session4.lines.value[1].debit, '40.000000', 'Row 1 credit balances row 2 debit')
assert.equal(session4.lines.value[1].credit, '0.000000', 'Balancing switches row 2 to the opposite side')
session4.typeAmount(session4.lines.value[1], 'credit', '55')
session4.typeAmount(session4.lines.value[0], 'debit', '90')
await nextTick()
assert.equal(session4.lines.value[1].credit, '55', 'Manual row 2 amount is never overwritten by balancing')

// Test Case 11: typing an amount on row 2 first sets row 1's local equivalent
const session5 = createJournalSession()
attachLocalBalancing(session5)
session5.typeAmount(session5.lines.value[1], 'debit', '100')
await nextTick()
assert.equal(session5.lines.value[0].credit, '100.000000', 'Row 2 debit sets the local credit equivalent on row 1')
assert.equal(session5.lines.value[0].debit, '0.000000', 'Row 1 stays on a single side')
session5.typeAmount(session5.lines.value[1], 'debit', '30')
await nextTick()
assert.equal(session5.lines.value[0].credit, '30.000000', 'Row 1 follows later edits of the row 2 amount')
session5.typeAmount(session5.lines.value[1], 'credit', '55')
await nextTick()
assert.equal(session5.lines.value[0].debit, '55.000000', 'Row 2 credit sets the local debit equivalent on row 1')
assert.equal(session5.lines.value[0].credit, '0.000000', 'Row 1 switches to the opposite side')

// Test Case 12: a hand-typed amount on row 1 is never overwritten by row 2
const session6 = createJournalSession()
attachLocalBalancing(session6)
session6.typeAmount(session6.lines.value[1], 'debit', '100')
await nextTick()
assert.equal(session6.lines.value[0].credit, '100.000000', 'Fresh pair fills row 1 from row 2')
session6.typeAmount(session6.lines.value[0], 'debit', '10')
await nextTick()
session6.typeAmount(session6.lines.value[1], 'debit', '75')
await nextTick()
assert.equal(session6.lines.value[0].debit, '10', 'Manual row 1 amount is never overwritten by row 2 balancing')
assert.equal(session6.lines.value[1].debit, '75', 'Manual row 2 amount is preserved alongside it')

console.log('All journal double-entry reactive initialization and addLine checks passed')
