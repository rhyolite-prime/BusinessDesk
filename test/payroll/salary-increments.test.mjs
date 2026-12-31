// Pure salary increment rules and wiring checks; run with:
//   node --test test/payroll/salary-increments.test.mjs
import test from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
import {
  incrementLabel,
  previewSalaryIncrement,
  salaryIncreaseModeForPage,
} from '../../frontend/app/features/payroll/salary-increments.ts'

const root = new URL('../../', import.meta.url)

test('each catalog page maps to its legacy increment mode', () => {
  assert.equal(
    salaryIncreaseModeForPage('salary-increase-increase-across-board'),
    'across-board',
  )
  assert.equal(
    salaryIncreaseModeForPage('salary-increase-increase-by-category'),
    'by-category',
  )
  assert.equal(
    salaryIncreaseModeForPage('salary-increase-increase-by-grade-notch'),
    'by-grade-notch',
  )
  assert.equal(salaryIncreaseModeForPage('other'), 'across-board')
  assert.equal(incrementLabel('by-grade-notch'), 'Increase By Grade & Notch')
})

test('fixed amount preview preserves the previous salary and adds the amount', () => {
  assert.deepEqual(
    previewSalaryIncrement(2500, { isFixedAmount: true, amount: 150.5, percentage: 0 }),
    { previousSalary: 2500, incrementAmount: 150.5, monthlySalary: 2650.5 },
  )
  assert.deepEqual(
    previewSalaryIncrement(0, { isFixedAmount: true, amount: 100, percentage: 0 }),
    { previousSalary: 0, incrementAmount: 100, monthlySalary: 100 },
  )
})

test('percentage preview records the actual salary change (legacy bug fixed)', () => {
  const result = previewSalaryIncrement(1234.56, {
    isFixedAmount: false,
    amount: 0,
    percentage: 7.5,
  })
  assert.equal(result.previousSalary, 1234.56)
  assert.equal(result.incrementAmount, 92.59)
  assert.equal(result.monthlySalary, 1327.15)
  // Legacy recorded newSalary * percentage / 100 (99.54), which did not equal
  // the change in monthly salary.
  assert.ok(
    Math.abs(result.monthlySalary - result.previousSalary - result.incrementAmount) < 0.005,
  )
})

test('migration 066 defines batch and history tables in the payroll reset group', () => {
  const sql = readFileSync(new URL('database/migrations/066_payroll_salary_increments.sql', root), 'utf8')
  for (const name of ['pay_salary_increment_batches', 'pay_salary_increment_history']) {
    assert.match(sql, new RegExp(`CREATE TABLE ${name} \\(`))
    assert.match(sql, new RegExp(`\\('${name}','Payroll','payroll'\\)`))
  }
  assert.match(sql, /CHECK \(current_salary = previous_salary \+ increment_amount\)/)
})

test('BFF whitelist and payroll service expose the salary increment resources', () => {
  const bff = readFileSync(new URL('frontend/server/utils/payroll-api.ts', root), 'utf8')
  const service = readFileSync(
    new URL('domain_services/payroll/PayrollSalaryIncrements.cc', root),
    'utf8',
  )
  for (const resource of [
    'salary-increments',
    'salary-increment-candidates',
    'salary-increment-batches',
    'salary-increment-history',
  ]) {
    assert.ok(bff.includes(`'${resource}'`), `BFF must allow ${resource}`)
    assert.ok(service.includes(`"${resource}"`), `service must handle ${resource}`)
  }
})

test('controller forwards candidate and history query filters to the service', () => {
  const controller = readFileSync(
    new URL('controllers/PayrollController.cc', root),
    'utf8',
  )
  for (const key of [
    'mode',
    'salaryType',
    'categoryId',
    'salaryGradeId',
    'salaryNotchId',
    'batchId',
    'employeeId',
  ]) {
    assert.ok(controller.includes(`"${key}"`), `mergeParentFilters must forward ${key}`)
  }
})

test('server posting rounds the stored salary before deriving the increment', () => {
  // Mirrors previewSalaryIncrement, which rounds previousSalary first; keeps
  // previewed increments identical to posted ones for numeric(18,4) salaries
  // and makes the migration CHECK exact.
  const service = readFileSync(
    new URL('domain_services/payroll/PayrollSalaryIncrements.cc', root),
    'utf8',
  )
  assert.match(
    service,
    /round2\(row\["monthly_salary"\]\.as<double>\(\)\)/,
    'posting must round monthly_salary before computing the increment',
  )
  const shared = readFileSync(
    new URL('frontend/app/features/payroll/salary-increments.ts', root),
    'utf8',
  )
  assert.match(shared, /const previousSalary = round2\(Number\(currentSalary\)/)
})

// execOn dispatches std::vector<std::string> parameters to execSqlCoro by
// expanding an index_sequence per arity; an unhandled arity throws at runtime
// (post inserts use 13 and 16 parameters, which once exceeded the switch).
// This counts the elements of every brace-initialised parameter vector in the
// source and requires the dispatch to cover the largest one. Conditional
// push_backs add at most 3 entries on top of the smallest base vector (6
// total), far below the largest static block.
test('execOn covers every parameter count used by increment queries', () => {
  const source = readFileSync(
    new URL('domain_services/payroll/PayrollSalaryIncrements.cc', root),
    'utf8',
  )
  const capacity = Math.max(
    ...[...source.matchAll(/case (\d+): co_return co_await execPack/g)].map(
      (m) => Number(m[1]),
    ),
  )
  assert.ok(capacity >= 1, 'execOn dispatch cases must exist')

  // Count top-level elements of each `std::vector<std::string> name{...}` block
  // (nested ()/{} and string literals are skipped while scanning).
  let maxUsed = 0
  for (const m of source.matchAll(/std::vector<std::string>\s+\w+\s*\{/g)) {
    let depth = 0
    let inString = false
    let elements = 1
    let started = false
    let empty = true
    for (let i = m.index + m[0].length; i < source.length; i++) {
      const ch = source[i]
      if (inString) {
        if (ch === '\\') i++
        else if (ch === '"') inString = false
        continue
      }
      if (ch === '"') {
        inString = true
        empty = false
        continue
      }
      if (ch === '{' || ch === '(') depth++
      else if (ch === '}' || ch === ')') {
        if (depth === 0 && ch === '}') {
          started = true
          break
        }
        depth--
      } else if (ch === ',' && depth === 0) {
        elements++
        empty = false
      } else if (!/\s/.test(ch)) empty = false
    }
    assert.ok(started, 'unterminated parameter vector in source')
    if (!empty) maxUsed = Math.max(maxUsed, elements)
  }
  assert.ok(
    maxUsed >= 16,
    `parameter scan must see the 16-entry history insert (found max ${maxUsed})`,
  )
  assert.ok(
    capacity >= maxUsed,
    `execOn handles at most ${capacity} parameters but a query uses ${maxUsed}`,
  )
})

// NULLIF(anyelement, anyelement) hides its argument from PostgreSQL's
// target-column type inference: an untyped parameter inside it defaults to
// text, and assigning that to a uuid column aborts the insert ('column ... is
// of type uuid but expression is of type text'). Nullable uuid scope refs
// must therefore be cast explicitly, matching the DmDocuments/DmEnterprise
// pattern.
test('nullable uuid scope refs in the batch insert are cast to uuid', () => {
  const source = readFileSync(
    new URL('domain_services/payroll/PayrollSalaryIncrements.cc', root),
    'utf8',
  )
  const nullif = [...source.matchAll(/NULLIF\((\$\d+),''\)(::uuid)?/g)]
  assert.ok(nullif.length >= 3, 'batch insert must keep its three NULLIF refs')
  for (const [, param, cast] of nullif) {
    assert.equal(cast, '::uuid', `NULLIF(${param},'') must be cast ::uuid`)
  }
})

// Employees classified before migration 063 carry only stored biodata names
// (category_name/salary_grade_name/salary_notch_name) with NULL uuid refs; the
// biodata screen shows them under those names via the catalogName fallback.
// Candidates and posting scope must therefore match the uuid OR the stored
// name, or those employees vanish from the category/grade/notch screens even
// though they visibly belong to the selected scope.
test('candidate scope matches legacy stored classification names too', () => {
  const raw = readFileSync(
    new URL('domain_services/payroll/PayrollSalaryIncrements.cc', root),
    'utf8',
  )
  // Glue adjacent C++ string literals so SQL split across lines still matches.
  const source = raw.replace(/"[\t ]*\r?\n[\t ]*"/g, '')
  assert.match(
    source,
    /lower\(e\.category_name\)=lower\(\(SELECT c2\.name FROM pay_employee_categories c2/,
    'category candidates must fall back to the stored biodata name',
  )
  assert.match(
    source,
    /lower\(e\.salary_grade_name\)=lower\(\(SELECT g2\.name FROM pay_salary_grades g2/,
    'grade candidates must fall back to the stored biodata name',
  )
  assert.match(
    source,
    /lower\(e\.salary_notch_name\)=lower\(\(SELECT n2\.notch FROM pay_salary_notches n2/,
    'notch candidates must fall back to the stored biodata name',
  )
  // Posting must re-validate with the same rule, not uuid-only.
  assert.match(
    source,
    /biodata_category_name/,
    'posting must fetch stored biodata names',
  )
  assert.match(
    source,
    /ieq\(row\["biodata_category_name"\]\.as<std::string>\(\),\s*spec\.categoryName\)/,
    'matchesScope must accept the stored-name match for categories',
  )
  assert.match(
    source,
    /resolveRef\("pay_employee_categories",\s*spec\.categoryId, "name"\)/,
    'posting must resolve the selected category name',
  )
})




