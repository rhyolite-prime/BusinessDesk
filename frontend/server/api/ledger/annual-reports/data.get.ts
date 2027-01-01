import { createError, getQuery } from 'h3'
import { annualReportRequest, annualReportUnitId } from '../../../utils/annual-report-api'
import { balanceSheetChart, postedBalances } from '../../../utils/report-generation-api'
import { financialReportSnapshot } from '../../../utils/financial-report-api'

const iso = (date: Date) => date.toISOString().slice(0, 10)

/** Fiscal year label and the four boundaries the annual report compares. */
export function annualReportWindow(fiscalYear: number, firstMonth: number) {
  const month = Math.max(1, Math.min(12, firstMonth))
  const start = new Date(Date.UTC(fiscalYear, month - 1, 1))
  const end = new Date(Date.UTC(fiscalYear + 1, month - 1, 0))
  const priorStart = new Date(Date.UTC(fiscalYear - 1, month - 1, 1))
  const priorEnd = new Date(Date.UTC(fiscalYear, month - 1, 0))
  // Balances as at the day the comparative year opened: the comparative
  // cash-flow statement needs its own opening cash.
  const earlierThrough = new Date(Date.UTC(fiscalYear - 1, month - 1, 0))
  return { fiscalYear, start: iso(start), end: iso(end), priorStart: iso(priorStart), priorEnd: iso(priorEnd), earlierThrough: iso(earlierThrough) }
}

/**
 * Everything the Annual Reports page binds a template against: the business
 * context (industry classification, host/custom templates), the posted totals
 * through this fiscal year end, the prior fiscal year end and the day the prior
 * year opened, the chart headings
 * used to classify accounts, and - when the ledger is small enough - the line
 * snapshot the cash-flow statement is derived from.
 */
export default defineEventHandler(async event => {
  const query = getQuery(event)
  const unitId = annualReportUnitId(query.accountingUnitId)
  const context = await annualReportRequest(event, `annual-reports/context/${unitId}`)
  const firstMonth = Number(context?.company?.fiscalMonth || context?.unit?.fiscalYearStartMonth || 1)
  const today = new Date()
  const currentFiscalYear = today.getUTCMonth() + 1 >= firstMonth ? today.getUTCFullYear() : today.getUTCFullYear() - 1
  const fiscalYear = query.fiscalYear === undefined || query.fiscalYear === '' ? currentFiscalYear : Number(query.fiscalYear)
  if (!Number.isInteger(fiscalYear) || fiscalYear < 1990 || fiscalYear > 2100)
    throw createError({ statusCode: 400, statusMessage: 'Select a fiscal year between 1990 and 2100.' })
  const window = annualReportWindow(fiscalYear, firstMonth)
  const [current, prior, earlier, chart] = await Promise.all([
    postedBalances(event, unitId, { through: window.end }),
    postedBalances(event, unitId, { through: window.priorEnd }),
    postedBalances(event, unitId, { through: window.earlierThrough }),
    balanceSheetChart(event, unitId),
  ])
  // The cash-flow statement needs the posted lines; a ledger above the line
  // limit still produces the other statements, with the limitation reported.
  let lines: any[] | null = null
  try {
    const snapshot = await financialReportSnapshot(event, unitId, window.end)
    lines = Array.isArray(snapshot?.lines) ? snapshot.lines : []
  } catch {
    lines = null
  }
  return {
    context,
    window: { ...window, fiscalYear, firstMonth },
    currentFiscalYear,
    chart,
    current,
    prior,
    earlier,
    lines,
    lineLimitReached: lines === null,
  }
})
