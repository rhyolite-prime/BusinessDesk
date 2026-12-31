import { isCostCenterAllowed } from './cost-center-permissions.ts'
import { ledgerOrganizationalUnits } from './organization-data.ts'

export type LedgerPettyCashStatus = 'draft' | 'posted'
export type LedgerPettyCashJournalMode = 'consolidated' | 'non-consolidated'

export interface LedgerPettyCashLine {
  id: string
  transactionDate: string
  referenceNumber: string
  expenseAccountId: string
  description: string
  amount: string
  organizationUnitId: string
  recipientName: string
  /** Echoed by the API so the register can label without another lookup. */
  expenseAccountName?: string
  organizationUnitName?: string
  recipientId?: string
  exchangeRate?: string
}

export interface PettyCashCurrencyOption {
  id: string
  code: string
  name: string
  isActive: boolean
}

export interface LedgerPettyCashBatch {
  id: string
  batchDate: string
  batchNumber: string
  sourceDocumentNumber: string
  pettyCashAccountId: string
  batchOriginator?: string
  currencyCode: string
  exchangeRate: string
  journalMode: LedgerPettyCashJournalMode
  status: LedgerPettyCashStatus
  createdAt: string
  lines: LedgerPettyCashLine[]
}

export interface LedgerPettyCashBatch extends Record<string, unknown> {
  id: string
  batchDate: string
  batchNumber: string
  sourceDocumentNumber: string
  pettyCashAccountId: string
  batchOriginator?: string
  currencyCode: string
  exchangeRate: string
  journalMode: LedgerPettyCashJournalMode
  status: LedgerPettyCashStatus
  createdAt: string
  lines: LedgerPettyCashLine[]
  accountingUnitId?: string
  pettyCashAccountName?: string
  totalAmount?: string
  version?: number
  postedAt?: string
  postedByName?: string
  createdByName?: string
  journalBatchId?: string
  journalNumber?: string
}

export interface SaveLedgerPettyCashInput {
  id?: string
  batchDate: string
  batchNumber?: string
  sourceDocumentNumber?: string
  pettyCashAccountId: string
  batchOriginator?: string
  currencyCode?: string
  currencyId?: string
  exchangeRate: string
  journalMode: LedgerPettyCashJournalMode
  lines: LedgerPettyCashLine[]
  version?: number
}

export interface PettyCashBatchQuery {
  status?: string
  search?: string
  dateFrom?: string
  dateTo?: string
  pageNo?: number
  pageSize?: number
}

export interface PettyCashBatchList {
  items: LedgerPettyCashBatch[]
  total: number
  page: number
  pageSize: number
  totalPages: number
}

/**
 * Header defaults for a new batch. The base currency always posts at rate
 * 1.0000; a foreign-currency batch overwrites it after the account is chosen.
 */
export function newPettyCashBatchDefaults(batchDate: string) {
  return {
    batchDate,
    batchNumber: '',
    sourceDocumentNumber: '',
    pettyCashAccountId: '',
    batchOriginator: '',
    currencyCode: '',
    exchangeRate: '1.0000',
    journalMode: 'non-consolidated' as LedgerPettyCashJournalMode,
    lines: [] as LedgerPettyCashLine[],
  }
}

/** A blank expense row for the entry form. */
export function emptyPettyCashLine(batchDate = '', sequence = 1): LedgerPettyCashLine {
  return {
    id: `petty-cash-line-${Date.now().toString(36)}-${sequence}`,
    transactionDate: batchDate,
    referenceNumber: '',
    expenseAccountId: '',
    description: '',
    amount: '',
    organizationUnitId: '',
    recipientName: '',
  }
}

const NUMERIC_TEXT = /^(0|[1-9][0-9]{0,13})(\.[0-9]{1,6})?$/
const RATE_TEXT = /^(0|[1-9][0-9]{0,9})(\.[0-9]{1,10})?$/

function text(value: unknown, fallback = ''): string {
  if (typeof value === 'string') return value
  if (typeof value === 'number') return String(value)
  return fallback
}

function journalModeValue(value: unknown): LedgerPettyCashJournalMode {
  return text(value).toLowerCase() === 'consolidated' ? 'consolidated' : 'non-consolidated'
}

function statusValue(value: unknown): LedgerPettyCashStatus {
  return text(value).toLowerCase() === 'posted' ? 'posted' : 'draft'
}

function normalizeLine(value: unknown, index: number): LedgerPettyCashLine {
  const line = (value || {}) as Record<string, unknown>
  const amount = text(line.amount, '0')
  const rate = text(line.exchangeRate ?? line.currency_rate, '1.0000')
  return {
    id: text(line.id, `petty-cash-line-${index}`),
    transactionDate: text(line.transactionDate).slice(0, 10),
    referenceNumber: text(line.referenceNumber),
    expenseAccountId: text(line.expenseAccountId),
    description: text(line.description),
    amount: NUMERIC_TEXT.test(amount) ? amount : '0',
    organizationUnitId: text(line.organizationUnitId ?? line.costCentreId),
    recipientName: text(line.recipientName),
    expenseAccountName: text(line.expenseAccountName),
    organizationUnitName: text(line.organizationUnitName ?? line.costCentreName),
    recipientId: text(line.recipientId),
    exchangeRate: RATE_TEXT.test(rate) ? rate : '1.0000',
  }
}

/** API row -> the page model, tolerating nulls from the projection. */
export function normalizePettyCashBatch(value: unknown): LedgerPettyCashBatch {
  const batch = (value || {}) as Record<string, unknown>
  const lines = Array.isArray(batch.lines) ? batch.lines : []
  const rate = text(batch.exchangeRate, '1.0000')
  const total = text(batch.totalAmount, '0')
  return {
    ...batch,
    id: text(batch.id),
    batchDate: text(batch.batchDate).slice(0, 10),
    batchNumber: text(batch.batchNumber),
    sourceDocumentNumber: text(batch.sourceDocumentNumber),
    pettyCashAccountId: text(batch.pettyCashAccountId),
    batchOriginator: text(batch.batchOriginator),
    currencyCode: text(batch.currencyCode),
    exchangeRate: RATE_TEXT.test(rate) ? rate : '1.0000',
    journalMode: journalModeValue(batch.journalMode),
    status: statusValue(batch.status ?? batch.isPosted),
    createdAt: text(batch.createdAt),
    accountingUnitId: text(batch.accountingUnitId),
    pettyCashAccountName: text(batch.pettyCashAccountName),
    totalAmount: NUMERIC_TEXT.test(total) ? total : '0',
    version: typeof batch.version === 'number' ? batch.version : Number(batch.version || 1),
    postedAt: text(batch.postedAt),
    postedByName: text(batch.postedByName),
    createdByName: text(batch.createdByName),
    journalBatchId: text(batch.journalBatchId),
    journalNumber: text(batch.journalNumber),
    lines: lines.map(normalizeLine),
  }
}

/**
 * Petty cash batches for the selected business.
 *
 * `useRequestFetch` forwards the visitor's session to the Nuxt server routes in
 * `server/api/ledger/petty-cash*`, which proxy the ledger service. Nothing is
 * kept in local state as a source of truth: every list, save and post round-trip
 * reads back what the server stored, and a posted batch is written to the General
 * Ledger by the service (its journal number is returned with the batch).
 */
export function useLedgerPettyCash() {
  const request = useRequestFetch()
  const accountingUnitId = useState<string>('ledger-accounting-unit', () => '')
  const batches = useState<LedgerPettyCashBatch[]>('ledger-petty-cash-batches', () => [])
  const total = useState<number>('ledger-petty-cash-total', () => 0)
  const loading = useState<boolean>('ledger-petty-cash-loading', () => false)
  const busyId = useState<string>('ledger-petty-cash-busy', () => '')
  const loadError = useState<string>('ledger-petty-cash-error', () => '')
  const journalVersion = useState<number>('ledger-petty-cash-journal-version', () => 0)

  function requireUnit() {
    const unit = accountingUnitId.value
    if (!unit)
      throw new Error('Select a business before working on petty cash.')
    return unit
  }

  function upsert(batch: LedgerPettyCashBatch | null) {
    if (!batch || !batch.id) return
    const index = batches.value.findIndex((row) => row.id === batch.id)
    if (index >= 0) batches.value[index] = batch
    else batches.value = [batch, ...batches.value]
  }

  /**
   * Use the exact tenant-readable currency catalog displayed under Shared Config
   * (matching the journal entry form in useJournals.ts).
   */
  async function loadCurrencies(): Promise<PettyCashCurrencyOption[]> {
    const rows: PettyCashCurrencyOption[] = []
    for (let pageNo = 1; ; pageNo++) {
      if (pageNo > 50) throw new Error('Too many currencies')
      const result = await request<{ data: PettyCashCurrencyOption[]; totalPages: number }>(
        '/api/shared/currencies',
        { query: { pageNo, pageSize: 200 } },
      )
      const pageRows = Array.isArray(result?.data) ? result.data : []
      rows.push(...pageRows)
      if (!pageRows.length || pageNo >= Number(result?.totalPages || 0)) break
    }
    return rows
      .filter((currency) => currency.isActive)
      .map((currency) => ({
        ...currency,
        code: text(currency.code).toUpperCase(),
      }))
  }

  async function loadBatches(query: PettyCashBatchQuery = {}) {
    const unit = requireUnit()
    loading.value = true
    loadError.value = ''
    try {
      const result = await request<PettyCashBatchList>('/api/ledger/petty-cash', {
        query: {
          accountingUnitId: unit,
          ...(query.status ? { status: query.status } : {}),
          ...(query.search ? { search: query.search } : {}),
          ...(query.dateFrom ? { dateFrom: query.dateFrom } : {}),
          ...(query.dateTo ? { dateTo: query.dateTo } : {}),
          pageNo: query.pageNo || 1,
          pageSize: query.pageSize || 500,
        },
      })
      const items = (result?.items || []).map(normalizePettyCashBatch)
      batches.value = items
      total.value = Number(result?.total || items.length)
      journalVersion.value += 1
      return items
    } catch (error: any) {
      batches.value = []
      total.value = 0
      loadError.value =
        error?.statusMessage || error?.data?.message || 'Petty cash batches could not be loaded.'
      throw error
    } finally {
      loading.value = false
    }
  }

  async function fetchBatch(id: string) {
    if (!id) return null
    const unit = requireUnit()
    try {
      const result = await request<unknown>(
        `/api/ledger/petty-cash/${encodeURIComponent(id)}`,
        { query: { accountingUnitId: unit } },
      )
      const batch = normalizePettyCashBatch(result)
      upsert(batch)
      return batch
    } catch (error: any) {
      loadError.value =
        error?.statusMessage || error?.data?.message || 'This petty cash batch is no longer available.'
      return null
    }
  }

  /**
   * Preview the next batch number from the `petty-cash-batch-id` system number
   * without consuming it. The server assigns the final number on save.
   */
  async function nextBatchNumberFromServer() {
    const unit = requireUnit()
    const result = await request<{ batchNumber?: string; reserved?: boolean }>(
      '/api/ledger/petty-cash/next-number',
      { query: { accountingUnitId: unit } },
    )
    const preview = text(result?.batchNumber).trim()
    if (!preview)
      throw new Error('Configure the General Ledger system number petty-cash-batch-id before creating petty cash batches.')
    return preview
  }

  function payload(input: SaveLedgerPettyCashInput, unit: string) {
    return {
      accountingUnitId: unit,
      batchDate: input.batchDate,
      batchNumber: text(input.batchNumber).trim() || undefined,
      sourceDocumentNumber: text(input.sourceDocumentNumber).trim() || undefined,
      pettyCashAccountId: input.pettyCashAccountId,
      batchOriginator: text(input.batchOriginator).trim() || undefined,
      currencyCode: text(input.currencyCode).trim().toUpperCase() || undefined,
      currencyId: text(input.currencyId).trim() || undefined,
      exchangeRate: input.exchangeRate || '1.0000',
      journalMode: journalModeValue(input.journalMode),
      version: input.version,
      lines: (input.lines || []).map((line, index) => ({
        transactionDate: text(line.transactionDate),
        referenceNumber: text(line.referenceNumber).trim() || undefined,
        expenseAccountId: text(line.expenseAccountId),
        description: text(line.description).trim(),
        amount: text(line.amount),
        organizationUnitId: text(line.organizationUnitId) || undefined,
        recipientName: text(line.recipientName).trim() || undefined,
        recipientId: text(line.recipientId) || undefined,
        position: index + 1,
      })),
    }
  }

  /** Persist the batch as a draft. `version` guards concurrent edits. */
  async function saveBatch(input: SaveLedgerPettyCashInput) {
    const unit = requireUnit()
    const existing = input.id
      ? batches.value.find((batch) => batch.id === input.id)
      : undefined
    if (existing?.status === 'posted') return null
    busyId.value = input.id || ''
    loadError.value = ''
    try {
      const body = payload(input, unit)
      const result = input.id
        ? await request<unknown>(
            `/api/ledger/petty-cash/${encodeURIComponent(input.id)}`,
            {
              method: 'PUT',
              query: { accountingUnitId: unit },
              body: { ...body, version: input.version ?? existing?.version ?? 1 },
            },
          )
        : await request<unknown>('/api/ledger/petty-cash', {
            method: 'POST',
            body,
          })
      const batch = normalizePettyCashBatch(result)
      upsert(batch)
      journalVersion.value += 1
      return batch
    } catch (error: any) {
      loadError.value =
        error?.data?.statusMessage || error?.statusMessage || error?.data?.message || 'The petty cash batch could not be saved.'
      throw error
    } finally {
      busyId.value = ''
    }
  }

  /**
   * Post a draft batch. The ledger service creates and posts the journal in the
   * same transaction and returns the batch with its journal number, so the
   * register can link straight to the posted journal entry.
   */
  async function postBatch(id: string, version?: number) {
    if (!id) return null
    const unit = requireUnit()
    const existing = batches.value.find((batch) => batch.id === id)
    if (existing?.status === 'posted') return existing
    busyId.value = id
    loadError.value = ''
    try {
      const result = await request<unknown>(
        `/api/ledger/petty-cash/${encodeURIComponent(id)}/post`,
        {
          method: 'POST',
          query: { accountingUnitId: unit },
          body: { accountingUnitId: unit, version: version ?? existing?.version ?? 1 },
        },
      )
      const posted = normalizePettyCashBatch(result?.journal ? { ...result, ...{}, id: result.id } : result)
      const withJournal: LedgerPettyCashBatch = {
        ...posted,
        status: 'posted',
        journalBatchId: text((result as any)?.journal?.id) || posted.journalBatchId || '',
        journalNumber: text((result as any)?.journal?.batchNumber) || posted.journalNumber || '',
      }
      upsert(withJournal)
      journalVersion.value += 1
      return withJournal
    } catch (error: any) {
      loadError.value =
        error?.data?.statusMessage ||
        error?.statusMessage ||
        error?.data?.message ||
        'The petty cash batch could not be posted. Check the open period and account settings.'
      throw error
    } finally {
      busyId.value = ''
    }
  }

  /** Delete a draft batch. Posted batches are refused by the service. */
  async function deleteBatch(id: string, version?: number) {
    if (!id) return false
    const unit = requireUnit()
    const existing = batches.value.find((batch) => batch.id === id)
    busyId.value = id
    loadError.value = ''
    try {
      await request<unknown>(
        `/api/ledger/petty-cash/${encodeURIComponent(id)}`,
        {
          method: 'DELETE',
          query: { accountingUnitId: unit },
          body: { accountingUnitId: unit, version: version ?? existing?.version ?? 1 },
        },
      )
      batches.value = batches.value.filter((batch) => batch.id !== id)
      total.value = Math.max(0, total.value - 1)
      journalVersion.value += 1
      return true
    } catch (error: any) {
      loadError.value =
        error?.statusMessage || error?.data?.message || 'The petty cash batch could not be deleted.'
      throw error
    } finally {
      busyId.value = ''
    }
  }

  return {
    batches,
    total,
    loading,
    busyId,
    error: loadError,
    journalVersion,
    accountingUnitId,
    emptyLine: emptyPettyCashLine,
    loadCurrencies,
    loadBatches,
    fetchBatch,
    nextBatchNumberFromServer,
    saveBatch,
    postBatch,
    deleteBatch,
  }
}

export function validatePettyCashLinePermissions(
  line: LedgerPettyCashLine,
  userId: string | null | undefined,
  units: readonly { id: string; name: string; allowedUserIds?: string[] }[] = ledgerOrganizationalUnits,
): boolean {
  if (!line.organizationUnitId) return true
  const unit = units.find((u) => u.id === line.organizationUnitId)
  if (!unit) return false
  return isCostCenterAllowed(unit, userId)
}
