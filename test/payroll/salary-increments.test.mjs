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

