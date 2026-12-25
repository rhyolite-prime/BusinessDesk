import assert from 'node:assert/strict'
import { readFile } from 'node:fs/promises'
import ts from '../../frontend/node_modules/typescript/lib/typescript.js'

const transpile = source => ts.transpileModule(source, {
  compilerOptions: { module: ts.ModuleKind.ESNext, target: ts.ScriptTarget.ES2022 },
}).outputText
const data = source => `data:text/javascript;base64,${Buffer.from(source).toString('base64')}`
const classification = await import(data(transpile(
  await readFile('frontend/app/features/ledger/voucher-withholding-tax-type.ts', 'utf8'),
)))

assert.deepEqual(
  classification.withholdingTaxTypeOptions.map(option => option.label),
  ['Goods (3%)', 'Works (5%)', 'General services (7.5%)', 'Other (Specify)'],
)
assert.equal(classification.withholdingTaxTypeRate('Goods (3%)'), '3')
assert.equal(classification.withholdingTaxTypeRate('Works (5%)'), '5')
assert.equal(classification.withholdingTaxTypeRate('General services (7.5%)'), '7.5')
assert.equal(classification.withholdingTaxTypeRate('Other (Specify)'), '')
assert.equal(classification.withholdingTaxTypeSelection('Professional services'), 'Other (Specify)')
assert.equal(classification.withholdingTaxTypeCustomValue('Professional services'), 'Professional services')
assert.equal(classification.normalizeWithholdingTaxType('Goods'), 'Goods (3%)')
console.log('Withholding tax classification options and labels passed')
