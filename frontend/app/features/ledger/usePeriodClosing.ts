import type {
  CloseExecuteInput,
  ClosePolicy,
  PeriodCloseRun,
} from './period-closing-types'
import { useJournals } from './useJournals'

/**
 * Guided period-close run API. Step 1 starts (or resumes) the run, step 2
 * reviews it with a closing policy, and step 3 executes it — every
 * validation, trial-balance snapshot and closing-journal computation is
 * performed by the backend; this composable only transports the wizard's
 * choices (cut-off confirmation, policy, reason).
 */
export function usePeriodClosing() {
  const { request, unitId } = useJournals()
  const base = (periodId: string) =>
    `/api/ledger/accounting-periods/${periodId}/close-runs`

  return {
    unitId,
    /** Begin a run for the period, or resume the live one if present. */
    start: (periodId: string) =>
      request<PeriodCloseRun>(base(periodId), {
        method: 'POST',
        body: { accountingUnitId: unitId.value },
      }),
    /** Completed and past runs for the period, newest first. */
    list: (periodId: string) =>
      request<{ items: PeriodCloseRun[] }>(base(periodId), {
        query: { accountingUnitId: unitId.value },
      }),
    get: (periodId: string, runId: string) =>
      request<PeriodCloseRun>(`${base(periodId)}/${runId}`, {
        query: { accountingUnitId: unitId.value },
      }),
    /**
     * Re-run the validation engine and (when a policy is given) preview the
     * closing entries. Omit policy to only refresh the step-1 checks.
     */
    review: (
      periodId: string,
      runId: string,
      policy?: ClosePolicy | null,
    ) =>
      request<PeriodCloseRun>(`${base(periodId)}/${runId}/review`, {
        method: 'POST',
        body: {
          accountingUnitId: unitId.value,
          ...(policy ? { policy } : {}),
        },
      }),
    /** Atomically validate, post closing entries, lock and evidence. */
    execute: (periodId: string, runId: string, input: CloseExecuteInput) =>
      request<PeriodCloseRun>(`${base(periodId)}/${runId}/execute`, {
        method: 'POST',
        body: { accountingUnitId: unitId.value, ...input },
      }),
    cancel: (periodId: string, runId: string) =>
      request<PeriodCloseRun>(`${base(periodId)}/${runId}/cancel`, {
        method: 'POST',
        body: { accountingUnitId: unitId.value },
      }),
  }
}
