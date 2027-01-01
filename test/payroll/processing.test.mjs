// Pure payroll processing/scheduling/float rules plus BFF wiring checks; run with:
//   node --test test/payroll/processing.test.mjs
import test from 'node:test'
import assert from 'node:assert/strict'
import { existsSync, readFileSync, readdirSync } from 'node:fs'
import {
  DEFAULT_FLOAT_FEE_PERCENTAGE,
  checklistProgress,
  computeFloatFee,
  emptyScheduleDraft,
  floatHealth,
  formatMoney,
  normalizeRunTime,
  payablePeriodLabel,
  quartzCronPreview,
  runStatusLabel,
  runStatusTone,
  scheduleDraftFrom,
  schedulePayload,
  scheduleSummary,
  stepState,
  validateFunding,
  validateScheduleDraft,
} from '../../frontend/app/features/payroll/processing.ts'

const root = new URL('../../', import.meta.url)
const read = (path) => readFileSync(new URL(path, root), 'utf8')

// ---------------------------------------------------------------------------
// Float funding fee (the 3.5% host transaction fee)
// ---------------------------------------------------------------------------

test('a 1,000 top-up at 3.5% charges 1,035 and credits 1,000 to the float', () => {
  const split = computeFloatFee(1000, 3.5)
  assert.equal(split.amount, 1000)
  assert.equal(split.fee, 35)
  assert.equal(split.total, 1035)
  assert.equal(split.effectiveRate, 3.5)
})

test('fee maths rounds to cents and survives string inputs from the form', () => {
  // 3.5% of 999.99 = 34.99965 → 35.00
  const split = computeFloatFee('999.99', '3.5')
  assert.equal(split.fee, 35)
  assert.equal(split.total, 1034.99)
  // Inputs with more precision are normalised to cents before the fee.
  assert.equal(computeFloatFee('100.005', 3.5).amount, 100.01)
  assert.equal(computeFloatFee('0', 3.5).total, 0)
  assert.equal(computeFloatFee('250', 0).fee, 0)
})

test('host minimum and maximum fees clamp the percentage', () => {
  assert.equal(computeFloatFee(100, 3.5, 10, 0).fee, 10)
  assert.equal(computeFloatFee(100000, 3.5, 0, 500).fee, 500)
  // A maximum of zero means "no cap" rather than "free".
  assert.equal(computeFloatFee(100000, 3.5, 0, 0).fee, 3500)
  // The minimum never lowers a fee that is already larger.
  assert.equal(computeFloatFee(10000, 3.5, 5, 0).fee, 350)
})

test('the tenant is always charged amount + fee, never the fee from the credit', () => {
  for (const amount of [1, 50.55, 1000, 12345.67]) {
    const split = computeFloatFee(amount, 3.5)
    assert.equal(split.total, Math.round((split.amount + split.fee) * 100) / 100)
    assert.ok(split.total > split.amount)
  }
})

test('covering a net-pay shortfall credits the shortfall and charges it plus the fee', () => {
  const shortfall = 965
  const split = computeFloatFee(shortfall, 3.5)
  // The float receives exactly what the salaries need…
  assert.equal(split.amount, shortfall)
  // …and the tenant is debited the fee on top of it.
  assert.equal(split.fee, 33.78)
  assert.equal(split.total, 998.78)
  assert.equal(computeFloatFee(0, 3.5).total, 0)
})

test('funding validation rejects zero, excess precision and oversized top-ups', () => {
  assert.equal(validateFunding(100, 3.5), '')
  assert.match(validateFunding(0, 3.5), /greater than zero/)
  assert.match(validateFunding('', 3.5), /greater than zero/)
  assert.match(validateFunding(10.123, 3.5), /two decimal places/)
  assert.match(validateFunding(60_000_000, 3.5), /50,000,000/)
  assert.match(validateFunding(100, 101), /between 0% and 100%/)
})

test('default fee rate matches the migration seed', () => {
  assert.equal(DEFAULT_FLOAT_FEE_PERCENTAGE, 3.5)
  const migration = read('database/migrations/067_payroll_processing_float_scheduling.sql')
  assert.match(migration, /3\.5000/)
  assert.match(migration, /core_payroll_float_fee_settings/)
})

test('float health reports missing, frozen, short and healthy states', () => {
  const base = {
    id: 'a',
    currencyCode: 'GHS',
    balance: 5000,
    status: 'active',
    lowBalanceThreshold: 0,
    totalFunded: 0,
    totalFees: 0,
    totalPaid: 0,
  }
  assert.equal(floatHealth(null, 1000).tone, 'amber')
  assert.equal(floatHealth({ ...base, status: 'frozen' }, 1000).tone, 'red')
  assert.equal(floatHealth({ ...base, balance: 100 }, 1000).tone, 'amber')
  assert.match(floatHealth({ ...base, balance: 100 }, 1000).detail, /Short by/)
  assert.equal(floatHealth(base, 4000).tone, 'green')
  assert.equal(floatHealth({ ...base, lowBalanceThreshold: 9000 }, 0).tone, 'amber')
})

// ---------------------------------------------------------------------------
// Checklist / wizard
// ---------------------------------------------------------------------------

const checklist = {
  period: { month: 10, year: 2026, label: 'October 2026', daysInPeriod: 31, payMonth: '2026-10' },
  totals: { employees: 42, skipped: 1, blockers: 1, warnings: 1, passed: 5, checks: 7, mappedPostingAccounts: 10 },
  projection: { gross: 400000, net: 300000 },
  float: { balance: 0, currencyCode: 'GHS', exists: false, covered: false },
  previousRun: { attempt: 1, status: 'processed' },
  canProcess: false,
  steps: [
    { key: 'period', title: 'Pay period', checks: [{ key: 'pay-month', label: 'Pay month open', status: 'pass' }] },
    {
      key: 'workforce',
      title: 'Workforce',
      checks: [
        { key: 'employees', label: 'Employees with salary', status: 'pass' },
        { key: 'days', label: 'Days worked', status: 'warning', actionPath: '/payroll/people/employee-days-worked' },
      ],
    },
    {
      key: 'review',
      title: 'Review',
      checks: [
        { key: 'accounts', label: 'Posting accounts', status: 'blocked', actionPath: '/payroll/process/run-payroll' },
        { key: 'float', label: 'Float funded', status: 'blocked' },
      ],
    },
  ],
}

test('the wizard frontier stops at the first blocking step', () => {
  const progress = checklistProgress(checklist)
  assert.equal(progress.steps, 3)
  assert.equal(progress.blocked, 1)
  assert.equal(progress.attention, 1)
  assert.equal(progress.ready, 1)
  assert.equal(progress.firstBlockedIndex, 2)
  assert.equal(progress.blockers.length, 2)
  assert.equal(progress.warnings.length, 1)
  assert.equal(progress.percent, 71)
})

test('empty or missing checklists never look ready', () => {
  const empty = checklistProgress(null)
  assert.equal(empty.steps, 0)
  assert.equal(empty.percent, 0)
  assert.equal(empty.firstBlockedIndex, -1)
  assert.equal(stepState({ key: 'x', title: 'x', checks: [] }), 'ready')
})

test('step state prioritises blocking over warnings', () => {
  assert.equal(stepState(checklist.steps[0]), 'ready')
  assert.equal(stepState(checklist.steps[1]), 'attention')
  assert.equal(stepState(checklist.steps[2]), 'blocked')
})

test('run status labels and tones map to the backend states', () => {
  assert.equal(runStatusLabel('posted'), 'Posted to ledger')
  assert.equal(runStatusLabel('processing'), 'Processing')
  assert.equal(runStatusTone('failed'), 'red')
  assert.equal(runStatusTone('processed'), 'blue')
  assert.equal(runStatusTone('weird'), 'gray')
})

test('money formatting uses two decimals and the account currency', () => {
  assert.equal(formatMoney(1000), 'GHS 1,000.00')
  assert.equal(formatMoney('1234.5', 'USD'), 'USD 1,234.50')
  assert.equal(formatMoney(null), 'GHS 0.00')
})

// ---------------------------------------------------------------------------
// Scheduling
// ---------------------------------------------------------------------------

test('run time normalisation accepts 24h clock values only', () => {
  assert.equal(normalizeRunTime('8:05'), '08:05')
  assert.equal(normalizeRunTime('08:05:00'), '08:05')
  assert.equal(normalizeRunTime('24:00'), '')
  assert.equal(normalizeRunTime('tomorrow'), '')
})

test('quartz previews match the cron builder in PayrollSchedules.cc', () => {
  assert.equal(
    quartzCronPreview({ mode: 'recurring', frequency: 'monthly', intervalCount: 1, dayOfMonth: 25, runTime: '08:30' }),
    '0 30 8 25 1/1 ?',
  )
  assert.equal(
    quartzCronPreview({ mode: 'recurring', frequency: 'monthly', intervalCount: 3, dayOfMonth: 1, runTime: '09:00' }),
    '0 0 9 1 1/3 ?',
  )
  assert.equal(
    quartzCronPreview({ mode: 'recurring', frequency: 'quarterly', dayOfMonth: 15, runTime: '07:15' }),
    '0 15 7 15 1/3 ?',
  )
  assert.equal(
    quartzCronPreview({ mode: 'recurring', frequency: 'annually', dayOfMonth: 2, runTime: '06:00' }),
    '0 0 6 2 1 ? *',
  )
  // Sunday (0) becomes Quartz weekday 1.
  assert.equal(
    quartzCronPreview({ mode: 'recurring', frequency: 'weekly', weekday: 0, runTime: '10:00' }),
    '0 0 10 ? * 1',
  )
  assert.equal(quartzCronPreview({ mode: 'once', frequency: 'monthly', runTime: '08:00' }), '')
})

test('schedule summaries read like a payroll calendar', () => {
  const base = { ...emptyScheduleDraft(), id: 's', name: 'Salaries' }
  assert.equal(
    scheduleSummary({ ...base, mode: 'once', runDates: ['2026-11-25'], runTime: '08:30' }),
    'Once on 2026-11-25 at 08:30',
  )
  assert.equal(
    scheduleSummary({ ...base, mode: 'recurring', frequency: 'monthly', intervalCount: 1, dayOfMonth: 25, runTime: '08:30' }),
    'Monthly on the 25th at 08:30',
  )
  assert.equal(
    scheduleSummary({ ...base, mode: 'recurring', frequency: 'monthly', intervalCount: 3, dayOfMonth: 1, runTime: '09:00' }),
    'Every 3 months on the 1st of the month at 09:00',
  )
  assert.equal(
    scheduleSummary({ ...base, mode: 'recurring', frequency: 'weekly', intervalCount: 2, weekday: 5, runTime: '17:00' }),
    'Every 2 weeks on Friday at 17:00',
  )
})

test('the paid period follows the schedule offset', () => {
  assert.equal(payablePeriodLabel('2026-11-25', 0), 'November 2026')
  assert.equal(payablePeriodLabel('2026-11-25', -1), 'October 2026')
  assert.equal(payablePeriodLabel('2026-01-05', -2), 'November 2025')
  assert.equal(payablePeriodLabel('2026-12-31', 1), 'January 2027')
})

test('schedule validation catches every blocker the API would reject', () => {
  const draft = emptyScheduleDraft(new Date('2026-12-31T10:00:00Z'))
  assert.equal(validateScheduleDraft({ ...draft, name: 'Salaries' }), '')

  assert.match(validateScheduleDraft({ ...draft, name: ' ' }), /name/)
  assert.match(validateScheduleDraft({ ...draft, name: 'x'.repeat(121) }), /under 120/)
  assert.match(validateScheduleDraft({ ...draft, name: 'S', runTime: '99:00' }), /run time/)
  assert.match(validateScheduleDraft({ ...draft, name: 'S', mode: 'once', runDates: [] }), /at least one run date/)
  assert.match(validateScheduleDraft({ ...draft, name: 'S', mode: 'once', runDates: ['bad'] }), /at least one run date/)
  assert.match(validateScheduleDraft({ ...draft, name: 'S', startsOn: '' }), /start date/)
  assert.match(
    validateScheduleDraft({ ...draft, name: 'S', startsOn: '2026-05-10', endsOn: '2026-05-01' }),
    /end date cannot be before/,
  )
  assert.match(validateScheduleDraft({ ...draft, name: 'S', dayOfMonth: 31 }), /between 1 and 28/)
  assert.match(validateScheduleDraft({ ...draft, name: 'S', intervalCount: 30 }), /between 1 and 24/)
  assert.match(validateScheduleDraft({ ...draft, name: 'S', periodOffset: 2 }), /period offset/)
  assert.match(validateScheduleDraft({ ...draft, name: 'S', notifyEmail: 'nope' }), /email/)
})

test('the payload sends numbers and a valid startsOn for one-off schedules', () => {
  const draft = {
    ...emptyScheduleDraft(new Date('2026-12-31T10:00:00Z')),
    name: '  Salaries  ',
    mode: 'once',
    runDates: ['2026-12-28'],
    dayOfMonth: '25',
    weekday: '3',
    intervalCount: '2',
    periodOffset: '-1',
  }
  const payload = schedulePayload(draft)
  assert.equal(payload.name, 'Salaries')
  assert.equal(payload.runDates[0], '2026-12-28')
  assert.equal(payload.startsOn, '2026-12-28')
  assert.equal(payload.dayOfMonth, 25)
  assert.equal(payload.weekday, 3)
  assert.equal(payload.intervalCount, 2)
  assert.equal(payload.periodOffset, -1)
  assert.equal(typeof payload.runTime, 'string')
})

test('a stored schedule round-trips into an editable draft', () => {
  const stored = {
    id: 's1',
    name: 'Monthly salaries',
    mode: 'recurring',
    runDates: [],
    frequency: 'monthly',
    intervalCount: 1,
    dayOfMonth: 25,
    weekday: null,
    runTime: '08:30:00',
    startsOn: '2026-01-01',
    endsOn: '',
    periodOffset: -1,
    requireChecklist: true,
    autoPayout: false,
    notifyEmail: 'payroll@example.com',
    status: 'active',
  }
  const draft = scheduleDraftFrom(stored)
  assert.equal(draft.runTime, '08:30')
  assert.equal(draft.startsOn, '2026-01-01')
  assert.equal(draft.weekday, 1)
  assert.equal(draft.periodOffset, -1)
  assert.equal(validateScheduleDraft(draft), '')
})

// ---------------------------------------------------------------------------
// Wiring: BFF routes, pages and catalog entries
// ---------------------------------------------------------------------------

test('every payroll processing and float endpoint has a same-origin Nitro route', () => {
  const routes = [
    'frontend/server/api/payroll-processing/checklist.get.ts',
    'frontend/server/api/payroll-processing/runs/index.get.ts',
    'frontend/server/api/payroll-processing/runs/index.post.ts',
    'frontend/server/api/payroll-processing/runs/[id].get.ts',
    'frontend/server/api/payroll-processing/runs/[id]/posting.get.ts',
    'frontend/server/api/payroll-processing/runs/[id]/post.post.ts',
    'frontend/server/api/payroll-processing/posting-accounts.get.ts',
    'frontend/server/api/payroll-processing/posting-accounts.put.ts',
    'frontend/server/api/payroll-processing/schedules/index.get.ts',
    'frontend/server/api/payroll-processing/schedules/index.post.ts',
    'frontend/server/api/payroll-processing/schedules/[id].put.ts',
    'frontend/server/api/payroll-processing/schedules/[id].delete.ts',
    'frontend/server/api/payroll-processing/schedules/[id]/run-now.post.ts',
    'frontend/server/api/payroll-float/account.get.ts',
    'frontend/server/api/payroll-float/transactions.get.ts',
    'frontend/server/api/payroll-float/fund.post.ts',
    'frontend/server/api/payroll-float/payout.post.ts',
    'frontend/server/api/host/payroll-float-fee.get.ts',
    'frontend/server/api/host/payroll-float-fee.put.ts',
  ]
  for (const route of routes) assert.ok(existsSync(new URL(route, root)), `${route} is missing`)
})

test('the BFF allow-list covers every upstream path it exposes', () => {
  const bff = read('frontend/server/utils/payroll-processing-api.ts')
  for (const path of [
    'payroll-processing/checklist',
    'payroll-processing/runs',
    'payroll-processing/posting-accounts',
    'payroll-processing/schedules',
    'payroll-float/account',
    'payroll-float/transactions',
    'payroll-float/fund',
    'payroll-float/payout',
    'host/payroll-float-fee',
  ])
    assert.ok(bff.includes(path), `${path} is not allow-listed`)
  // The business scope is mandatory for tenant calls.
  assert.match(bff, /accountingUnitId/)
  assert.match(bff, /checkAuthOrigin/)
})

test('the payroll catalog exposes the live scheduler and float pages', () => {
  const catalog = read('frontend/app/features/payroll/catalog.ts')
  assert.match(catalog, /id": "process-payroll-schedule"[^}]*path": "\/payroll\/process\/payroll-schedule"/)
  assert.match(catalog, /id": "process-payroll-float"[^}]*path": "\/payroll\/process\/payroll-float"/)
  const workspace = read('frontend/app/components/payroll/PayrollWorkspacePage.vue')
  assert.match(workspace, /PayrollProcessWizard/)
  assert.match(workspace, /PayrollSchedulerPage/)
  assert.match(workspace, /PayrollFloatAccountPage/)
})

test('the wizard reads the created run id from the nested run object', () => {
  // The run-create endpoint nests the run under `run` (result.run.id).
  // Reading a top-level result.id leaves the id undefined and the follow-up
  // run-detail request goes to /runs/undefined, which the API rejects.
  const wizard = read('frontend/app/components/payroll/PayrollProcessWizard.vue')
  assert.match(wizard, /scoped<\{ run\?: PayrollRun \}>\('\/api\/payroll-processing\/runs'/)
  assert.match(wizard, /loadRun\(result\.run\?\.id \?\? ''\)/)
  assert.doesNotMatch(wizard, /loadRun\(result\.id\)/)
})

test('the salary-info checklist check links to the employees-without-salary page', () => {
  const processing = read('domain_services/payroll/PayrollProcessingService.cc')
  assert.match(
    processing,
    /"salary-info", "Salary information"[\s\S]*?"\/payroll\/people\/employee-salary-info-missing", "Fix missing salaries"/,
  )
  const catalog = read('frontend/app/features/payroll/catalog.ts')
  assert.match(
    catalog,
    /id": "people-employee-salary-info-missing"[^}]*path": "\/payroll\/people\/employee-salary-info-missing"/,
  )
  assert.ok(
    existsSync(new URL('frontend/app/pages/payroll/people/employee-salary-info-missing.vue', root)),
    'the employees-without-salary page is missing',
  )
  assert.ok(
    existsSync(new URL('frontend/app/components/payroll/PayrollMissingSalaryPage.vue', root)),
    'the employees-without-salary component is missing',
  )
})

test('the scheduler callback in the API is shared-secret protected', () => {
  const controller = read('controllers/ScheduledActivityController.cc')
  assert.match(controller, /X-Scheduler-Key/)
  assert.match(controller, /WebhookSecret/)
  assert.match(controller, /payroll-schedule:/)
  assert.match(controller, /runDueSchedules/)
})

test('scheduled runs and re-processing share the payroll engine', () => {
  const schedules = read('domain_services/payroll/PayrollSchedules.cc')
  assert.match(schedules, /payroll_internal::processRun/)
  assert.match(schedules, /payroll_internal::processRun\(/)
  assert.match(schedules, /scheduleId, std::string\(\),/)
  const processing = read('domain_services/payroll/PayrollProcessingService.cc')
  // Re-processing soft-deletes the month's live results before recalculating.
  assert.match(processing, /UPDATE pay_monthly_results SET is_deleted=true/)
  assert.match(processing, /triggerSchedule/)
  assert.match(processing, /payroll_schedules::runDue/)
})

test('manual payroll runs store an empty schedule_id as NULL, not an empty uuid', () => {
  // A manual run passes an empty schedule id; binding it as $7::uuid makes
  // Postgres reject ''::uuid and the whole run fails. The insert must guard
  // the nullable uuid columns with NULLIF, like the other nullable binds.
  const processing = read('domain_services/payroll/PayrollProcessingService.cc')
  assert.match(
    processing,
    /INSERT INTO pay_process_runs\([\s\S]*?NULLIF\(\$7,'\'\)::uuid[\s\S]*?NULLIF\(\$8,'\'\)::uuid/,
  )
  assert.doesNotMatch(processing, /NULLIF\(\$6,'\'\)::varchar,\$7::uuid/)
})

test('the pay_process_runs checklist snapshot is stored as a jsonb array', () => {
  // The checklist column has CHECK (jsonb_typeof(checklist) = 'array'), but
  // the checklist serialises as an object. The insert must wrap it in a
  // single-element array and the run-detail read must unwrap it back.
  const processing = read('domain_services/payroll/PayrollProcessingService.cc')
  assert.match(processing, /jsonTextChecklistArray\(checklist\.toJson\(\)\)/)
  assert.match(
    processing,
    /Json::Value wrapped\(Json::arrayValue\);[\s\S]*?wrapped\.append\(value\);/,
  )
  assert.match(
    processing,
    /reader\.parse\(column\(row, "checklist"\), parsed\);[\s\S]*?if \(parsed\.isArray\(\) && parsed\.size\(\) == 1\)[\s\S]*?return parsed\[0\];/,
  )
})

test('scheduled runs register the poller and the per-schedule callback', () => {
  const schedules = read('domain_services/payroll/PayrollSchedules.cc')
  assert.match(schedules, /payroll-schedules-tick/)
  assert.match(schedules, /"payroll-schedule:" \+ scheduleId/)
  assert.match(schedules, /registerTick\(\)/)
})

test('auto payout posts the payroll journal before paying from the float', () => {
  const schedules = read('domain_services/payroll/PayrollSchedules.cc')
  const trigger = schedules.slice(schedules.indexOf('auto_payout'))
  assert.ok(
    trigger.indexOf('PayrollProcessingService::execute') <
      trigger.indexOf('PayrollFloatAccountService::payoutRun'),
    'the journal must be posted first',
  )
})

test('payout journals use the business base currency at rate 1', () => {
  const float = read('domain_services/payroll/PayrollFloatAccountService.cc')
  assert.match(float, /base_currency_id/)
  assert.match(float, /exchangeRate"\] = "1"/)
  // A payout settles only a posted run.
  assert.match(float, /Post the payroll journal before paying salaries from the/)
})

test('the tenant cannot set the fee when funding the float', () => {
  const float = read('domain_services/payroll/PayrollFloatAccountService.cc')
  // The fee comes from the host singleton inside the funding call.
  const fund = float.slice(float.indexOf('if (action == "fund")'), float.indexOf('if (action == "payout")'))
  assert.match(fund, /fees\.feeFor\(amount\)/)
  assert.ok(!/bodyText\(body, "feePercentage"\)/.test(fund))
})

test('controller helpers resolve the response type at global file scope', () => {
  // statusFor/respond live in an anonymous namespace at global scope, where the
  // bare name `dto` does not exist — it is business_desk::dto.
  for (const file of [
    'controllers/PayrollProcessingController.cc',
    'controllers/ScheduledActivityController.cc',
  ]) {
    const controller = read(file)
    assert.ok(
      !/(^|[^:\w])dto::/.test(controller.replace(/business_desk::dto::/g, '')),
      `${file} uses an unqualified dto:: type`,
    )
  }
  assert.match(
    read('controllers/PayrollProcessingController.cc'),
    /using business_desk::dto::BaseApiResponse;/,
  )
})

test('a blocking checklist refuses interactive runs but not opted-out schedules', () => {
  const service = read('domain_services/payroll/PayrollProcessingService.cc')
  assert.match(service, /bool enforceChecklist\)/)
  assert.match(service, /if \(enforceChecklist\)\s+co_return fail\("validation_error", firstBlocker\(checklist\)\)/)
  // No pay-calendar days is never bypassable: the maths would divide by zero.
  assert.match(service, /checklist\.daysInPeriod <= 0/)
  const schedules = read('domain_services/payroll/PayrollSchedules.cc')
  // drogon::orm::Field has no asBool(); booleans go through as<bool>().
  assert.match(schedules, /row\["require_checklist"\]\.as<bool>\(\)\)/)
  assert.ok(!/\.asBool\(\)/.test(schedules.split('parseInput')[0]), 'no asBool() on database fields')
  // A Field must never be assigned straight into a Json::Value.
  assert.ok(!/\]\s*=\s*\w+\[\d+\]\["[a-z_]+"\]\s*;/.test(schedules))
})

test('a month with paid salaries cannot be recalculated away', () => {
  const processing = read('domain_services/payroll/PayrollProcessingService.cc')
  const guard = processing.slice(processing.indexOf('payment_status=\'paid\''))
  assert.ok(
    processing.indexOf("payment_status='paid'") <
      processing.indexOf('UPDATE pay_monthly_results SET is_deleted=true'),
    'the paid-line guard must run before the results are soft deleted',
  )
  assert.match(guard, /Reverse the payout in the ledger/)
})

test('the host fee is read from platform settings, not hardcoded per tenant', () => {
  const float = read('domain_services/payroll/PayrollFloatAccountService.cc')
  assert.match(float, /core_payroll_float_fee_settings/)
  assert.match(float, /is_host_admin_user/)
  const migration = read('database/migrations/067_payroll_processing_float_scheduling.sql')
  assert.match(migration, /CHECK \(total_charged = amount \+ fee_amount\)/)
})

// ---------------------------------------------------------------------------
// Migration 068: the itemised monthly ledger (the legacy Monthly* tables)
// ---------------------------------------------------------------------------

test('migration 068 materialises the itemised monthly ledger', () => {
  const migration = read('database/migrations/068_payroll_monthly_ledger.sql')
  assert.match(migration, /CREATE TABLE pay_monthly_ledger/)
  assert.match(migration, /entry_type varchar\(40\) NOT NULL CHECK/)
  assert.match(migration, /REFERENCES pay_process_runs \(tenant_id, id\) ON DELETE CASCADE/)
  assert.match(migration, /FOREIGN KEY \(tenant_id, employee_id\)\s+REFERENCES hr_employee_biodata \(tenant_id, id\)/)
  assert.match(migration, /UNIQUE \(tenant_id, id\)/)
  assert.match(migration, /INSERT INTO core_tenant_reset_registry/)
  assert.match(migration, /\('pay_monthly_ledger', 'Payroll', 'payroll-processing'\)/)
  // The summary stays exactly as 067 defined it; 068 only adds the line data.
  assert.ok(!/ALTER TABLE pay_monthly_results/.test(migration))
})

test('every legacy Monthly* write has a ledger discriminator', () => {
  const migration = read('database/migrations/068_payroll_monthly_ledger.sql')
  for (const entryType of [
    'allowance', 'deduction', 'benefit_in_kind', 'bonus', 'relief', 'overtime',
    'loan_deduction', 'salary_advance', 'onetime_deduction', 'ssnit',
    'provident_fund', 'second_provident_fund', 'super_annuation', 'irs_tax',
    'cumulative_deduction',
  ]) {
    assert.match(migration, new RegExp(`'${entryType}'`), entryType)
  }
})

test('the legacy monthly table names remain queryable as views', () => {
  const migration = read('database/migrations/068_payroll_monthly_ledger.sql')
  for (const view of [
    'pay_monthly_allowances', 'pay_monthly_deductions',
    'pay_monthly_benefits_in_kind', 'pay_monthly_bonuses', 'pay_monthly_reliefs',
    'pay_monthly_overtime', 'pay_monthly_loan_deductions',
    'pay_monthly_salary_advances', 'pay_monthly_onetime_deductions',
    'pay_monthly_ssnit_deductions', 'pay_monthly_pf_deductions',
    'pay_monthly_sec_pf_deductions', 'pay_monthly_irs_taxes',
    'pay_monthly_cumulative_deductions',
  ]) {
    assert.match(migration, new RegExp(`CREATE VIEW ${view} AS`), view)
  }
  // Paymaster is the per-employee period result: pay_monthly_results by its
  // legacy name, not a second physical table with the same rows.
  assert.match(migration, /CREATE VIEW pay_paymaster AS/)
  assert.match(migration, /CREATE VIEW paymaster AS SELECT \* FROM pay_paymaster/)
})

test('the 068 down migration removes the ledger, archive, views and reset registration', () => {
  const down = read('database/migrations/068_payroll_monthly_ledger.down.sql')
  assert.match(down, /DROP VIEW IF EXISTS paymaster/)
  assert.match(down, /DROP VIEW IF EXISTS paymaster_hist/)
  assert.match(down, /DROP TABLE IF EXISTS pay_monthly_ledger/)
  assert.match(down, /DROP TABLE IF EXISTS pay_monthly_results_hist/)
  assert.match(down, /DROP TABLE IF EXISTS pay_monthly_ledger_hist/)
  assert.match(
    down,
    /'pay_monthly_ledger', 'pay_monthly_results_hist',\s*\n\s*'pay_monthly_ledger_hist'/,
  )
})

test('the engine writes the itemised ledger inside the run transaction', () => {
  const service = read('domain_services/payroll/PayrollProcessingService.cc')
  assert.match(service, /INSERT INTO pay_monthly_ledger/)
  assert.match(service, /FROM jsonb_to_recordset\(\$1::jsonb\)/)
  const clear = service.indexOf('UPDATE pay_monthly_ledger SET is_deleted=true')
  const insert = service.indexOf('INSERT INTO pay_monthly_ledger')
  assert.ok(clear > -1 && insert > -1)
  assert.ok(
    clear < insert,
    'the previous live ledger rows are soft deleted before the run writes new ones',
  )
})

test('ledger lines follow the same recovery scaling as the summary columns', () => {
  const service = read('domain_services/payroll/PayrollProcessingService.cc')
  assert.match(service, /const double loanScale/)
  assert.match(service, /const double advanceScale/)
  assert.match(service, /const double otherScale/)
  assert.match(service, /round2\(loan\.amount \* loanScale\)/)
  assert.match(service, /round2\(advance\.amount \* advanceScale\)/)
  assert.match(service, /round2\(deduction\.amount \* otherScale\)/)
  assert.match(service, /round2\(deduction\.amount \* otherScale\)/)
})

test('run detail returns the itemised ledger for the run', () => {
  const service = read('domain_services/payroll/PayrollProcessingService.cc')
  assert.match(service, /r\.result\["ledger"\] = Json::arrayValue/)
  assert.match(service, /FROM pay_monthly_ledger WHERE tenant_id=\$1 AND "/)
  assert.match(service, /ORDER BY employee_id, sort_order LIMIT 5000/)
})

test('payroll input loaders carry the type ids and names the ledger needs', () => {
  const service = read('domain_services/payroll/PayrollProcessingService.cc')
  assert.match(service, /a\.allowance_type_id::text AS allowance_type_id/)
  assert.match(service, /b\.allowance_type_id::text AS earning_type_id/)
  assert.match(service, /k\.benefit_in_kind_type_id::text AS benefit_in_kind_type_id/)
  assert.match(service, /r\.relief_type_id::text AS relief_type_id/)
  assert.match(service, /d\.deduction_type_id::text AS deduction_type_id/)
  assert.match(service, /o\.deduction_type_id::text AS deduction_type_id/)
  assert.match(service, /t\.overtime_type_id::text AS overtime_type_id/)
  // Loans keep their repayment schedule identity so the ledger can reference it.
  assert.match(service, /s\.period=l\.next_deduction/)
  assert.match(service, /employee_loan_repayment_schedule_id/)
})

test('the migration sequence stays contiguous through 070', () => {
  const files = readdirSync(new URL('database/migrations/', root))
  const numbers = new Set(
    files.map((file) => parseInt(file, 10)).filter(Number.isFinite),
  )
  assert.ok(numbers.has(67))
  assert.ok(numbers.has(68))
  assert.ok(numbers.has(69))
  assert.ok(numbers.has(70))
  assert.equal(Math.max(...numbers), 70)
  assert.ok(
    existsSync(new URL('database/migrations/070_payroll_tax_table_history_restore.down.sql', root)),
  )
})

// ---------------------------------------------------------------------------
// Migration 068: the posted-month archive (the legacy *Hist tables)
// ---------------------------------------------------------------------------

test('migration 068 materialises the posted-month archive (Hist) tables', () => {
  const migration = read('database/migrations/068_payroll_monthly_ledger.sql')
  assert.match(migration, /CREATE TABLE pay_monthly_results_hist \(LIKE pay_monthly_results INCLUDING ALL/)
  assert.match(migration, /CREATE TABLE pay_monthly_ledger_hist \(LIKE pay_monthly_ledger INCLUDING ALL/)
  // Both archive tables cascade with the run and are tenant-resettable.
  const hist = migration.split('-- 3. Hist tables')[1].split('-- 4. Legacy monthly')[0]
  assert.match(hist, /REFERENCES pay_process_runs \(tenant_id, id\) ON DELETE CASCADE/)
  assert.match(migration, /\('pay_monthly_results_hist', 'Payroll', 'payroll-processing'\)/)
  assert.match(migration, /\('pay_monthly_ledger_hist', 'Payroll', 'payroll-processing'\)/)
})

test('migration 068 archives runs that were already posted', () => {
  const migration = read('database/migrations/068_payroll_monthly_ledger.sql')
  const hist = migration.split('-- 3. Hist tables')[1].split('-- 4. Legacy monthly')[0]
  assert.match(hist, /INSERT INTO pay_monthly_results_hist/)
  assert.match(hist, /INSERT INTO pay_monthly_ledger_hist/)
  assert.match(hist, /run\.status = 'posted'/)
  assert.match(hist, /ON CONFLICT \(tenant_id, id\) DO NOTHING/)
})

test('every legacy *Hist table name remains queryable as a view over the archive', () => {
  const migration = read('database/migrations/068_payroll_monthly_ledger.sql')
  for (const view of [
    'pay_monthly_allowances_hist', 'pay_monthly_deductions_hist',
    'pay_monthly_benefits_in_kind_hist', 'pay_monthly_bonuses_hist',
    'pay_monthly_reliefs_hist', 'pay_monthly_overtime_hist',
    'pay_monthly_loan_deductions_hist', 'pay_monthly_salary_advances_hist',
    'pay_monthly_onetime_deductions_hist', 'pay_monthly_ssnit_deductions_hist',
    'pay_monthly_pf_deductions_hist', 'pay_monthly_sec_pf_deductions_hist',
    'pay_monthly_irs_taxes_hist', 'pay_monthly_cumulative_deductions_hist',
    'pay_monthly_super_annuation_hist', 'pay_paymaster_hist', 'paymaster_hist',
  ]) {
    assert.match(migration, new RegExp(`CREATE VIEW ${view} AS`), view)
  }
})

test('posting a run archives it into the Hist tables (PostPayroll parity)', () => {
  const service = read('domain_services/payroll/PayrollProcessingService.cc')
  assert.match(service, /INSERT INTO pay_monthly_results_hist SELECT \* FROM "/)
  assert.match(service, /INSERT INTO pay_monthly_ledger_hist SELECT \* FROM "/)
  // The archive is written after the run is marked posted and keeps the id
  // of the live row it copied, so a retried post stays a no-op.
  const posted = service.indexOf("status='posted', ")
  const archive = service.indexOf('INSERT INTO pay_monthly_results_hist')
  const commit = service.indexOf('Journal posted but the payroll run could not be ')
  assert.ok(posted > -1 && archive > -1 && commit > -1)
  assert.ok(posted < archive, 'archive happens after the run is marked posted')
  assert.ok(archive < commit, 'archive is inside the posting transaction')
  assert.match(service, /ON CONFLICT "\s*"\(tenant_id, id\) DO NOTHING/)
  assert.match(service, /AND is_deleted=false ON CONFLICT "/)
})

test('the float payout keeps the posted archive in step with payments', () => {
  const float = read('domain_services/payroll/PayrollFloatAccountService.cc')
  assert.match(float, /UPDATE pay_monthly_results_hist SET payment_status='paid',/)
  assert.match(float, /float_transaction_id=\$4::uuid, last_modified_at=now\(\)/)
  // The archive update rides the same payout transaction as the live update.
  const live = float.indexOf("UPDATE pay_monthly_results SET payment_status='paid'")
  const hist = float.indexOf('UPDATE pay_monthly_results_hist')
  assert.ok(live > -1 && hist > -1)
  assert.ok(live < hist)
})

// ---------------------------------------------------------------------------
// Payroll posting accounts page (the fix surface for the mapping warning)
// ---------------------------------------------------------------------------

test('the posting-accounts check links to the dedicated posting accounts page', () => {
  const service = read('domain_services/payroll/PayrollProcessingService.cc')
  const check = service.slice(service.indexOf('"posting-accounts", "Payroll posting accounts"'))
  assert.match(check, /"\/payroll\/process\/posting-accounts", "Map accounts"/)
  assert.ok(
    !check.slice(0, check.indexOf('Map accounts')).includes('/payroll/process/run-payroll'),
    'the mapping warning must not send users back to the wizard itself',
  )
})

test('the posting accounts page is registered in the payroll catalog', () => {
  const catalog = read('frontend/app/features/payroll/catalog.ts')
  assert.match(
    catalog,
    /"id": "process-posting-accounts", "title": "Payroll Posting Accounts", "section": "process", "kind": "process", "path": "\/payroll\/process\/posting-accounts", "icon": "book-open"/,
  )
  assert.match(catalog, /"process-posting-accounts"/)
})

test('the posting accounts page exists and renders the catalog component', () => {
  const page = read('frontend/app/pages/payroll/process/posting-accounts.vue')
  assert.match(page, /layout: 'admin-payroll'/)
  assert.match(page, /<PayrollPostingAccountsCatalog \/>/)
})

test('the catalog component mirrors the Default GL Numbers page for the 11 payroll accounts', () => {
  const component = read('frontend/app/components/payroll/PayrollPostingAccountsCatalog.vue')
  // Same fix surface as the wizard dialog: all eleven kAccountSpecs keys.
  for (const key of [
    'salaryExpense', 'allowanceExpense', 'employerContributionExpense',
    'payePayable', 'ssnitPayable', 'pensionPayable', 'deductionsPayable',
    'loansReceivable', 'advancesReceivable', 'netPayPayable', 'floatClearing',
  ]) {
    assert.ok(component.includes(`'${key}'`), key)
  }
  // It reads and writes the same posting-accounts API the wizard uses.
  assert.match(component, /'\/api\/payroll-processing\/posting-accounts'/)
  assert.match(component, /method: 'PUT'/)
  assert.match(component, /body: \{ accounts \}/)
  // GL account choices come from the ledger default-GL options endpoint, and
  // the picker is the same AccountControlPicker used by Default GL Numbers.
  assert.match(component, /'\/api\/ledger\/default-gl-numbers\/options'/)
  assert.match(component, /AccountControlPicker show-label portal/)
  assert.match(component, /kind="accounts"/)
  // The unit selector follows the shared active-business context.
  assert.match(component, /'ledger-accounting-unit'/)
  assert.match(component, /\/api\/ledger\/accounting-units/)
})

test('the wizard dialog links to the full posting accounts page', () => {
  const wizard = read('frontend/app/components/payroll/PayrollProcessWizard.vue')
  assert.match(wizard, /to="\/payroll\/process\/posting-accounts"/)
})
