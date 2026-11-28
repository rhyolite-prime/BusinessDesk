// New/Edit supplier modal layout: fields that appear side by side must be siblings
// in the same two-column grid row, and their controls must share one height.
//
// Both defects this guards are invisible to a runtime smoke test but obvious on
// screen: a guidance paragraph placed between two fields inside the grid pushes
// the next field into a new row, and a control that is `py-2 text-sm` tall next to
// a `h-10` lookup sits a few pixels out of line.
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import { createRequire } from 'node:module'

const require = createRequire(new URL('../../frontend/package.json', import.meta.url))
const { parse } = require('@vue/compiler-sfc')

let checks = 0
const check = (value, label) => {
  assert.ok(value, label)
  checks++
}

const FILES = [
  'frontend/app/components/SupplierDirectory.vue',
  'frontend/app/components/CustomerDirectory.vue',
]

/** Walk the template AST, calling `visit` for every element node. */
function walk(node, visit) {
  if (!node) return
  if (node.type === 1) visit(node)
  for (const child of node.children ?? []) walk(child, visit)
  if (node.branches) for (const branch of node.branches) walk(branch, visit)
  if (node.codegenNode) return
}

/** Templates of the files under test, with a helper to collect their field grids. */
function load(file) {
  const source = readFileSync(file, 'utf8')
  const { descriptor, errors } = parse(source, { filename: file })
  assert.equal(errors.length, 0, `${file} parses without template errors`)
  const grids = []
  walk(descriptor.template.ast, (element) => {
    const cls = element.props.find((p) => p.type === 6 && p.name === 'class')
    if (!cls || cls.value?.content !== 'grid gap-4 sm:grid-cols-2') return
    // Direct element children are the cells; text/comment nodes are layout-free.
    grids.push({
      element,
      cells: element.children.filter((child) => child.type === 1).map((child) => child.tag),
      children: element.children,
    })
  })
  return { source, grids }
}

const supplier = load(FILES[0])
const customer = load(FILES[1])

// ── 1. The two-column grids still exist ─────────────────────────────────────
check(supplier.grids.length === 3, 'supplier modal keeps its three field grids')
check(customer.grids.length === 3, 'customer modal keeps its three field grids')

const [identity, currency, posting] = supplier.grids

// ── 2. Guidance text is not a grid cell ─────────────────────────────────────
const note = identity.children.find(
  (child) => child.type === 1 || (child.type === 2 && child.content.includes('not reserved')),
)
check(
  !identity.children.some(
    (child) => child.type === 2 && child.content.includes('not reserved'),
  ),
  'the next-number guidance is not a cell inside the Identity grid',
)
check(
  /<p\s+v-if="!editing"\s+class="mb-4 text-xs text-ink-faint"\s*>[\s\S]{0,400}?supplier-account-id[\s\S]{0,700}?<\/p>\s*<div class="grid gap-4 sm:grid-cols-2">/.test(
    supplier.source,
  ),
  'the next-number guidance sits above the Identity grid',
)

// ── 3. Tax office and Supplier group share one row ──────────────────────────
// One v-for renders every text field, so its cell count is the length of the shared
// field list. An odd count puts Tax office (the last field) in the left column of a
// row, and the very next cell — the Supplier group lookup — fills the right column.
const textLoop = identity.children.findIndex(
  (child) =>
    child.type === 1 &&
    child.tag === 'FormField' &&
    child.props.some(
      (p) => p.type === 7 && p.name === 'for' && p.exp?.content === 'field in supplierTextFields',
    ),
)
check(textLoop !== -1, 'Identity renders its text fields from the shared field list')

const fieldList = readFileSync('frontend/app/features/ledger/supplier-fields.ts', 'utf8')
const textFieldKeys = [...fieldList.matchAll(/\{ key: '(\w+)'[^}]*\}/g)]
  .map((m) => m[1])
  .filter((key) => key !== 'creditLimit')
check(textFieldKeys.at(-1) === 'taxOffice', 'Tax office is the last field of the shared list')
check(
  textFieldKeys.length % 2 === 1,
  'the text field list is odd, so Tax office leaves one cell of its row for the lookup',
)

const afterLoop = identity.children.slice(textLoop + 1)
check(afterLoop[0]?.type === 1 && afterLoop[0].tag === 'SupplierLookup', 'Supplier group is the cell right after Tax office')
check(
  !afterLoop.some((child) => child.type === 1 && child.tag === 'p'),
  'no paragraph is rendered between Tax office and Supplier group',
)
const groupLookup = afterLoop[0]
check(
  groupLookup.props.some((p) => p.type === 6 && p.name === 'label' && p.value.content === 'Supplier group'),
  'the lookup paired with Tax office is Supplier group',
)
check(
  identity.children.filter((child) => child.type === 1).length === 4,
  'Identity keeps exactly four cells: text fields, group, status and the resident toggle',
)

// ── 4. Currency and Credit limit share one row ──────────────────────────────
check(currency.cells[0] === 'SupplierLookup', 'Currency is the first cell of its grid')
check(currency.cells[1] === 'FormField', 'Credit limit is the second cell, beside Currency')

// ── 5. Every control in a mixed row has the same height ─────────────────────
// The lookups and the Status select are `h-10`; a TextInput default is `py-2
// text-sm`, so each one that shares a row with them must be pinned to `h-10`.
const controlHeight = (element) => {
  const cls = element.props.find((p) => p.type === 6 && p.name === 'class')
  return cls?.value?.content ?? ''
}
for (const [name, grid] of [
  ['Identity', identity],
  ['Currency and credit', currency],
  ['GL posting defaults', posting],
]) {
  const inputs = []
  walk(grid.element, (element) => {
    if (element.tag === 'TextInput') inputs.push(element)
  })
  check(
    inputs.every((element) => /\bh-10\b/.test(controlHeight(element))),
    `${name}: every text input matches the h-10 control height`,
  )
  check(
    grid.cells.includes('SupplierLookup') || grid.cells.includes('CustomerLookup'),
    `${name}: the grid mixes a lookup with other controls`,
  )
}
check(
  /\bclass="h-10 w-full rounded-lg border border-line bg-surface/.test(supplier.source),
  'the Status select keeps the same h-10 height',
)

// ── 6. The customer modal, which shares the primitives, stays aligned ───────
for (const [name, grid] of [['identity', customer.grids[0]], ['currency', customer.grids[1]]]) {
  const inputs = []
  walk(grid.element, (element) => {
    if (element.tag === 'TextInput') inputs.push(element)
  })
  check(
    inputs.every((element) => /\bh-10\b/.test(controlHeight(element))),
    `customer ${name} inputs match their lookup height`,
  )
}
check(
  customer.grids[1].cells[0] === 'CustomerLookup' && customer.grids[1].cells[1] === 'FormField',
  'customer Currency and Credit limit still share a row',
)

console.log(`${checks} supplier/customer form alignment checks passed`)
