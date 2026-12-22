<script setup lang="ts">
import {
  AlertCircle,
  ArrowLeft,
  ArrowRight,
  CalendarDays,
  Check,
  CheckCircle2,
  Database,
  FileSpreadsheet,
  History,
  Info,
  Link2,
  Loader2,
  Play,
  RotateCcw,
  Search,
  ShieldCheck,
  UploadCloud,
} from '@lucide/vue'
import DataPreview from '../../../components/reconciliation/DataPreview.vue'
import ExcelUpload from '../../../components/reconciliation/ExcelUpload.vue'
import FieldMapper from '../../../components/reconciliation/FieldMapper.vue'
import ReconciliationResults from '../../../components/reconciliation/ReconciliationResults.vue'
import { useJournals } from '../../../features/ledger/useJournals'
import { parseExcelFile } from '../../../features/reconciliation/excel'
import { matchRules, normalizedHeader } from '../../../features/reconciliation/matching'
import {
  emptyDataset,
  journalFields,
  journalFieldLabels,
  type DatasetSide,
  type FieldPair,
  type JournalAccount,
  type ReconciliationDataset,
  type ReconciliationJob,
  type ReconciliationMode,
  type ReconciliationResult,
} from '../../../features/reconciliation/types'

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'Reconciliation' })

const request = useRequestFetch()
const journalApi = useJournals()
const { unitId } = journalApi

const mode = ref<ReconciliationMode | null>(null)
const step = ref(0)
const leftDataset = ref<ReconciliationDataset | null>(null)
const rightDataset = ref<ReconciliationDataset | null>(null)
const pairs = ref<FieldPair[]>([])
const busySide = ref<DatasetSide | ''>('')
const error = ref('')
const notice = ref('')

const units = ref<Awaited<ReturnType<typeof journalApi.units>>>([])
const accounts = ref<JournalAccount[]>([])
const accountSearch = ref('')
const accountOpen = ref(false)
const selectedAccountId = ref('')
const dateFrom = ref('')
const dateTo = ref('')
const journalLoading = ref(false)
const accountsLoading = ref(false)

const leftDatasetName = ref('')
const rightDatasetName = ref('')
const processing = ref(false)
const job = ref<ReconciliationJob | null>(null)
const jobId = ref('')
const progress = ref(0)
const progressMessage = ref('')
const result = ref<ReconciliationResult | null>(null)
let socket: WebSocket | undefined
let pollTimer: number | undefined

const steps = [
  { number: 1, label: 'Sources' },
  { number: 2, label: 'Field mapping' },
  { number: 3, label: 'Run & monitor' },
  { number: 4, label: 'Differences' },
]

const modeLabel = computed(() => mode.value === 'excel-journal' ? 'Excel ↔ Journal transactions' : 'Excel ↔ Excel')
const selectedAccount = computed(() => accounts.value.find(account => account.id === selectedAccountId.value))
const accountChoices = computed(() => {
  const query = accountSearch.value.trim().toLowerCase()
  if (!query) return accounts.value
  return accounts.value.filter(account => `${account.accountNumber} ${account.accountName}`.toLowerCase().includes(query))
})
const dateRangeInvalid = computed(() => Boolean(dateFrom.value && dateTo.value && dateFrom.value > dateTo.value))
const sourcesReady = computed(() => Boolean(
  leftDataset.value?.headers.length &&
  (mode.value === 'excel-excel' ? rightDataset.value?.headers.length : rightDataset.value?.kind === 'journal'),
))
const canMap = computed(() => sourcesReady.value && pairs.value.length > 0)
// Preferred labels entered on the Run & monitor step. Blank falls back to the
// source's own name (workbook file or journal account), then the generic label.
// Fallbacks are capped at the 120-char name limit so a long file name can
// never make an otherwise-valid run fail validation.
function datasetLabel(preferred: string, source: string | undefined, fallback: string) {
  if (preferred.trim()) return preferred.trim()
  const name = source?.trim() || fallback
  return name.length > 120 ? name.slice(0, 117).trimEnd() + '…' : name
}
const leftDatasetLabel = computed(() => datasetLabel(leftDatasetName.value, leftDataset.value?.fileName, 'Dataset A'))
const rightDatasetLabel = computed(() => datasetLabel(rightDatasetName.value, rightDataset.value?.fileName, 'Dataset B'))
const datasetNamesInvalid = computed(() => {
  const left = leftDatasetName.value.trim()
  const right = rightDatasetName.value.trim()
  return Boolean(left && right && left.toLocaleLowerCase() === right.toLocaleLowerCase())
})
const canProcess = computed(() => {
  if (!canMap.value || processing.value || datasetNamesInvalid.value) return false
  if (mode.value === 'excel-excel') return Boolean(leftDataset.value?.file && rightDataset.value?.file)
  return Boolean(
    leftDataset.value?.file && selectedAccountId.value && unitId.value && dateFrom.value && dateTo.value && !dateRangeInvalid.value,
  )
})

function makeId() {
  return globalThis.crypto?.randomUUID?.() || `${Date.now()}-${Math.random()}`
}

function resetResult() {
  result.value = null
  job.value = null
  jobId.value = ''
  progress.value = 0
  progressMessage.value = ''
}

function closeProgress() {
  if (pollTimer !== undefined) {
    window.clearInterval(pollTimer)
    pollTimer = undefined
  }
  socket?.close()
  socket = undefined
}

function resetWizard() {
  closeProgress()
  mode.value = null
  step.value = 0
  leftDataset.value = null
  rightDataset.value = null
  pairs.value = []
  selectedAccountId.value = ''
  accountSearch.value = ''
  dateFrom.value = ''
  dateTo.value = ''
  leftDatasetName.value = ''
  rightDatasetName.value = ''
  processing.value = false
  error.value = ''
  notice.value = ''
  resetResult()
}

async function ensureUnits() {
  if (units.value.length) {
    if (!unitId.value && units.value.length) unitId.value = units.value[0].id
    return
  }
  try {
    units.value = await journalApi.units()
    if (!unitId.value && units.value.length) unitId.value = units.value[0].id
  } catch (cause: any) {
    error.value = cause?.data?.statusMessage || cause?.statusMessage || 'Accounting units could not be loaded.'
  }
}

async function loadAccounts() {
  if (!unitId.value || mode.value !== 'excel-journal') return
  accountsLoading.value = true
  try {
    const response = await request<{ data: JournalAccount[] }>('/api/ledger/accounts', {
      query: { accountingUnitId: unitId.value, pageNo: 1, pageSize: 200 },
    })
    accounts.value = response.data || []
    if (selectedAccountId.value && !accounts.value.some(account => account.id === selectedAccountId.value)) selectedAccountId.value = ''
  } catch (cause: any) {
    error.value = cause?.data?.statusMessage || cause?.statusMessage || 'Accounts could not be loaded.'
  } finally {
    accountsLoading.value = false
  }
}

async function selectMode(value: ReconciliationMode) {
  closeProgress()
  mode.value = value
  step.value = 1
  leftDataset.value = null
  rightDataset.value = null
  pairs.value = []
  selectedAccountId.value = ''
  accountSearch.value = ''
  leftDatasetName.value = ''
  rightDatasetName.value = ''
  resetResult()
  error.value = ''
  notice.value = ''
  if (value === 'excel-journal') await ensureUnits()
}

function datasetFromExcel(side: DatasetSide, parsed: Awaited<ReturnType<typeof parseExcelFile>>, file: File): ReconciliationDataset {
  return {
    side,
    kind: 'excel',
    file,
    fileName: parsed.fileName,
    sheetName: parsed.sheetName,
    headers: parsed.headers,
    records: parsed.records,
    totalRows: parsed.totalRows,
  }
}

async function onFileSelected(side: DatasetSide, file: File) {
  busySide.value = side
  error.value = ''
  notice.value = ''
  try {
    const parsed = await parseExcelFile(file)
    const dataset = datasetFromExcel(side, parsed, file)
    if (side === 'left') leftDataset.value = dataset
    else rightDataset.value = dataset
    pairs.value = []
    if (mode.value === 'excel-excel' && leftDataset.value && rightDataset.value) autoPair()
    notice.value = `${file.name} is ready. Preview shows the first 10 records.`
  } catch (cause: any) {
    error.value = cause?.message || 'The workbook could not be read.'
  } finally {
    busySide.value = ''
  }
}

function clearDataset(side: DatasetSide) {
  if (side === 'left') leftDataset.value = null
  else rightDataset.value = null
  pairs.value = []
  resetResult()
  notice.value = ''
}

async function loadJournalPreview() {
  error.value = ''
  notice.value = ''
  if (!unitId.value || !selectedAccountId.value || !dateFrom.value || !dateTo.value) {
    error.value = 'Select an accounting unit, account and both dates to load journal transactions.'
    return
  }
  if (dateRangeInvalid.value) {
    error.value = 'The start date must be on or before the end date.'
    return
  }
  journalLoading.value = true
  try {
    const response = await request<{
      fileName: string
      sheetName: string
      headers: string[]
      records: Array<{ rowNumber: number; values: Record<string, string> }>
      totalRows: number
    }>('/api/reconciliation/journal-preview', {
      query: {
        accountingUnitId: unitId.value,
        accountId: selectedAccountId.value,
        dateFrom: dateFrom.value,
        dateTo: dateTo.value,
      },
    })
    rightDataset.value = {
      side: 'right',
      kind: 'journal',
      fileName: selectedAccount.value ? `${selectedAccount.value.accountNumber} · ${selectedAccount.value.accountName}` : 'Journal transactions',
      sheetName: response.sheetName || 'Journal lines',
      headers: response.headers.length ? response.headers : [...journalFields],
      records: response.records,
      totalRows: response.totalRows,
    }
    pairs.value = []
    notice.value = `${response.totalRows.toLocaleString()} journal records found. Preview shows the first 10.`
  } catch (cause: any) {
    rightDataset.value = null
    error.value = cause?.data?.statusMessage || cause?.statusMessage || 'Journal transactions could not be loaded.'
  } finally {
    journalLoading.value = false
  }
}

function autoPair() {
  if (!leftDataset.value || !rightDataset.value) return
  const leftHeaders = leftDataset.value.headers
  const rightHeaders = rightDataset.value.headers
  const usedLeft = new Set<string>()
  const usedRight = new Set<string>()
  const next: FieldPair[] = []
  const rightNormalized = rightHeaders.map(header => ({
    header,
    normalized: normalizedHeader(mode.value === 'excel-journal' ? journalFieldLabels[header] || header : header),
  }))
  for (const left of leftHeaders) {
    const normalized = normalizedHeader(left)
    if (!normalized) continue
    let candidate = rightNormalized.find(item => !usedRight.has(item.header) && item.normalized === normalized)
    if (!candidate && normalized.length >= 4) {
      candidate = rightNormalized.find(item => !usedRight.has(item.header) && (item.normalized.includes(normalized) || normalized.includes(item.normalized)))
    }
    if (!candidate) continue
    usedLeft.add(left)
    usedRight.add(candidate.header)
    next.push({ id: makeId(), left, right: candidate.header, algorithm: left === candidate.header ? 'exact' : 'normalized' })
  }
  pairs.value = next
  if (next.length) notice.value = `Suggested ${next.length} field ${next.length === 1 ? 'pair' : 'pairs'}. Review the rules before running.`
}

function chooseAccount(account: JournalAccount) {
  selectedAccountId.value = account.id
  accountSearch.value = `${account.accountNumber} · ${account.accountName}`
  accountOpen.value = false
  rightDataset.value = null
  pairs.value = []
  resetResult()
}

function clearAccount() {
  selectedAccountId.value = ''
  accountSearch.value = ''
  rightDataset.value = null
  pairs.value = []
  resetResult()
}

function closeAccountLater() {
  window.setTimeout(() => { accountOpen.value = false }, 150)
}

function changeMode() {
  // Return to the source-choice screen instead of restarting the selected
  // mode at the upload step. This also closes any live job connection.
  resetWizard()
}

function goToStep(value: number) {
  if (value === 2 && !sourcesReady.value) return
  if (value === 3 && !canMap.value) return
  if (value === 4 && !result.value) return
  step.value = value
  error.value = ''
}

function applyJob(update: ReconciliationJob) {
  job.value = update
  progress.value = Math.max(0, Math.min(100, Number(update.progress) || 0))
  progressMessage.value = update.message || ''
  if (update.status === 'completed' && update.result) {
    result.value = update.result
    processing.value = false
    progress.value = 100
    step.value = 4
    closeProgress()
  } else if (update.status === 'failed') {
    processing.value = false
    error.value = typeof update.error === 'string' ? update.error : update.error?.message || 'Reconciliation failed.'
    closeProgress()
  }
}

async function fetchJob(id = jobId.value) {
  if (!id) return
  try {
    const update = await request<ReconciliationJob>(`/api/reconciliation/jobs/${encodeURIComponent(id)}`)
    applyJob(update)
  } catch (cause: any) {
    if (!processing.value) return
    error.value = cause?.data?.statusMessage || cause?.statusMessage || 'Job status is temporarily unavailable; retrying…'
  }
}

function connectProgress(id: string) {
  if (typeof WebSocket === 'undefined') return
  closeProgress()
  const protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:'
  const current = new WebSocket(`${protocol}//${window.location.host}/api/reconciliation/socket?jobId=${encodeURIComponent(id)}`)
  socket = current
  current.onmessage = event => {
    if (socket !== current) return
    try {
      const message = JSON.parse(String(event.data))
      if (message.type === 'error') {
        processing.value = false
        error.value = message.error?.message || 'The progress connection was rejected.'
        closeProgress()
        return
      }
      if (message.type !== 'progress' || !message.job) return
      const update = message.job as ReconciliationJob
      if (update.status === 'completed' || update.status === 'failed') {
        // Fetch the authoritative result over authenticated HTTP.
        jobId.value = update.jobId
        void fetchJob(update.jobId)
        return
      }
      applyJob(update)
    } catch {
      // Polling remains available if a socket message is incomplete.
    }
  }
  current.onerror = () => {
    // The authenticated HTTP status fallback remains active.
    if (socket === current && processing.value) progressMessage.value = 'Live progress is reconnecting; using status fallback…'
  }
}

function startPolling(id: string) {
  if (pollTimer !== undefined) window.clearInterval(pollTimer)
  void fetchJob(id)
  pollTimer = window.setInterval(() => { void fetchJob(id) }, 1400)
}

async function processReconciliation() {
  if (!canProcess.value || !mode.value || !leftDataset.value) return
  error.value = ''
  notice.value = ''
  resetResult()
  processing.value = true
  progress.value = 4
  progressMessage.value = 'Uploading workbooks and mapping rules…'
  const form = new FormData()
  form.append('metadata', JSON.stringify({
    mode: mode.value,
    left: { sheet: leftDataset.value.sheetName },
    right: mode.value === 'excel-excel' && rightDataset.value ? { sheet: rightDataset.value.sheetName } : undefined,
    pairs: pairs.value.map(pair => ({ left: pair.left, right: pair.right, algorithm: pair.algorithm, reversed: pair.reversed === true })),
    // Preferred A/B labels (effective names, so blanks send the source name).
    leftDatasetName: leftDatasetLabel.value,
    rightDatasetName: rightDatasetLabel.value,
    accountingUnitId: mode.value === 'excel-journal' ? unitId.value : undefined,
    accountId: mode.value === 'excel-journal' ? selectedAccountId.value : undefined,
    dateFrom: mode.value === 'excel-journal' ? dateFrom.value : undefined,
    dateTo: mode.value === 'excel-journal' ? dateTo.value : undefined,
  }))
  form.append('leftFile', leftDataset.value.file!, leftDataset.value.file!.name)
  if (mode.value === 'excel-excel' && rightDataset.value?.file) form.append('rightFile', rightDataset.value.file, rightDataset.value.file.name)

  try {
    const created = await request<ReconciliationJob>('/api/reconciliation/jobs', { method: 'POST', body: form })
    jobId.value = created.jobId
    job.value = created
    progress.value = created.progress || 4
    progressMessage.value = created.message || 'Job queued.'
    step.value = 3
    connectProgress(created.jobId)
    startPolling(created.jobId)
  } catch (cause: any) {
    processing.value = false
    closeProgress()
    error.value = cause?.data?.statusMessage || cause?.statusMessage || cause?.message || 'The reconciliation job could not be started.'
  }
}

// A preferred name belongs to the source it was typed for: replacing or
// clearing that source drops its name so it cannot label a different file.
watch(leftDataset, () => { leftDatasetName.value = '' })
watch(rightDataset, () => { rightDatasetName.value = '' })

watch(unitId, value => {
  if (mode.value === 'excel-journal' && value) {
    rightDataset.value = null
    pairs.value = []
    selectedAccountId.value = ''
    accountSearch.value = ''
    resetResult()
    void loadAccounts()
  }
})

watch(mode, value => {
  if (value === 'excel-journal' && unitId.value) void loadAccounts()
})

onBeforeUnmount(closeProgress)
</script>

<template>
  <div class="space-y-6">
    <header class="flex flex-col justify-between gap-5 xl:flex-row xl:items-end">
      <div>
        <NuxtLink to="/ledger" class="mb-4 inline-flex items-center gap-2 text-[11px] font-semibold text-slate-400 transition hover:text-brand-700 dark:hover:text-brand-300">
          <ArrowLeft :size="14" /> General Ledger
        </NuxtLink>
         
        <h1 class="mt-2 text-2xl font-semibold tracking-[-0.035em] text-slate-900 sm:text-[30px] dark:text-white">Reconciliation</h1>
        <p class="mt-2 max-w-2xl text-xs leading-5 text-slate-500 dark:text-slate-400">Compare two datasets, map the fields that matter, and review exactly which records match or need attention.</p>
      </div>
      <div class="flex flex-wrap gap-2">
        <NuxtLink to="/ledger/reconciliation/history" class="inline-flex h-10 w-fit items-center gap-2 rounded-lg border border-slate-200 bg-white px-4 text-[11px] font-semibold text-slate-600 shadow-sm transition hover:border-brand-300 hover:text-brand-700 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-300">
          <History :size="14" /> History
        </NuxtLink>
        <button v-if="step > 0" type="button" class="inline-flex h-10 w-fit items-center gap-2 rounded-lg border border-slate-200 bg-white px-4 text-[11px] font-semibold text-slate-600 shadow-sm transition hover:border-brand-300 hover:text-brand-700 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-300" @click="resetWizard">
          <RotateCcw :size="14" /> Start over
        </button>
      </div>
    </header>

    <div v-if="step > 0" class="flex items-center gap-0 overflow-x-auto rounded-xl border border-slate-200 bg-white p-2 shadow-sm dark:border-slate-800 dark:bg-slate-900/50" aria-label="Reconciliation progress">
      <template v-for="(item, index) in steps" :key="item.number">
        <button type="button" class="flex min-w-[128px] flex-1 items-center gap-2 rounded-lg px-3 py-2 text-left transition disabled:cursor-default" :class="step === item.number ? 'bg-brand-50 text-brand-800 dark:bg-brand-950/40 dark:text-brand-200' : 'text-slate-400'" :disabled="item.number > step || (item.number === 4 && !result)" @click="goToStep(item.number)">
          <span class="flex h-6 w-6 shrink-0 items-center justify-center rounded-full text-[10px] font-bold" :class="step > item.number ? 'bg-emerald-100 text-emerald-700 dark:bg-emerald-950/50 dark:text-emerald-300' : step === item.number ? 'bg-brand-700 text-white' : 'bg-slate-100 text-slate-400 dark:bg-slate-800'">
            <Check v-if="step > item.number" :size="12" /> <span v-else>{{ item.number }}</span>
          </span>
          <span class="text-[10px] font-semibold">{{ item.label }}</span>
        </button>
        <span v-if="index < steps.length - 1" class="mx-1 h-0 w-4 shrink-0 border-t border-dashed border-slate-300 dark:border-slate-600" />
      </template>
    </div>

    <div v-if="error" class="flex items-start gap-2.5 rounded-xl border border-rose-200 bg-rose-50 px-4 py-3 text-[11px] leading-5 text-rose-800 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-200" role="alert">
      <AlertCircle :size="16" class="mt-0.5 shrink-0" /> <span>{{ error }}</span>
      <button type="button" class="ml-auto shrink-0 font-semibold" aria-label="Dismiss error" @click="error = ''">Dismiss</button>
    </div>
    <div v-if="notice && !processing" class="flex items-start gap-2.5 rounded-xl border border-emerald-200 bg-emerald-50 px-4 py-3 text-[11px] leading-5 text-emerald-800 dark:border-emerald-900 dark:bg-emerald-950/30 dark:text-emerald-200">
      <CheckCircle2 :size="15" class="mt-0.5 shrink-0" /> {{ notice }}
    </div>

    <!-- Step 0: the user chooses the source combination. -->
    <section v-if="step === 0" class="mx-auto max-w-5xl py-4 sm:py-8">
      <div class="text-center">
        <span class="mx-auto flex h-12 w-12 items-center justify-center rounded-2xl bg-brand-100 text-brand-700 dark:bg-brand-950/50 dark:text-brand-300"><Link2 :size="23" /></span>
        <h2 class="mt-4 text-xl font-semibold tracking-tight text-slate-900 dark:text-white">How would you like to reconcile?</h2>
        <p class="mx-auto mt-2 max-w-xl text-xs leading-5 text-slate-500 dark:text-slate-400">Choose your sources to open a guided setup. You can map columns and review every rule before anything is processed.</p>
      </div>
      <div class="mt-8 grid gap-5 md:grid-cols-2">
        <button type="button" class="group rounded-2xl border border-slate-200 bg-white p-6 text-left shadow-sm transition hover:-translate-y-1 hover:border-brand-300 hover:shadow-lg dark:border-slate-800 dark:bg-slate-900/60 dark:hover:border-brand-800" @click="selectMode('excel-excel')">
          <div class="flex items-start justify-between">
            <span class="flex h-12 w-12 items-center justify-center rounded-xl bg-emerald-50 text-emerald-700 dark:bg-emerald-950/40 dark:text-emerald-300"><FileSpreadsheet :size="24" /></span>
            <span class="flex h-8 w-8 items-center justify-center rounded-full bg-slate-100 text-slate-400 transition group-hover:bg-brand-700 group-hover:text-white dark:bg-slate-800"><ArrowRight :size="15" /></span>
          </div>
          <h3 class="mt-5 text-base font-semibold text-slate-800 dark:text-slate-100">Excel to Excel</h3>
          <p class="mt-2 text-[11px] leading-5 text-slate-500 dark:text-slate-400">Upload two workbooks and reconcile rows using the columns and matching rules you choose.</p>
          <ul class="mt-5 space-y-2 text-[10px] text-slate-500 dark:text-slate-400">
            <li class="flex items-center gap-2"><Check :size="12" class="text-emerald-500" /> Two drag-and-drop file areas</li>
            <li class="flex items-center gap-2"><Check :size="12" class="text-emerald-500" /> First 10 records previewed on each side</li>
            <li class="flex items-center gap-2"><Check :size="12" class="text-emerald-500" /> Reversible column pairs</li>
          </ul>
        </button>
        <button type="button" class="group rounded-2xl border border-slate-200 bg-white p-6 text-left shadow-sm transition hover:-translate-y-1 hover:border-brand-300 hover:shadow-lg dark:border-slate-800 dark:bg-slate-900/60 dark:hover:border-brand-800" @click="selectMode('excel-journal')">
          <div class="flex items-start justify-between">
            <span class="flex h-12 w-12 items-center justify-center rounded-xl bg-blue-50 text-blue-700 dark:bg-blue-950/40 dark:text-blue-300"><Database :size="24" /></span>
            <span class="flex h-8 w-8 items-center justify-center rounded-full bg-slate-100 text-slate-400 transition group-hover:bg-brand-700 group-hover:text-white dark:bg-slate-800"><ArrowRight :size="15" /></span>
          </div>
          <h3 class="mt-5 text-base font-semibold text-slate-800 dark:text-slate-100">Excel to Journal Transactions</h3>
          <p class="mt-2 text-[11px] leading-5 text-slate-500 dark:text-slate-400">Upload one workbook, then filter internal journal lines by account and transaction date.</p>
          <ul class="mt-5 space-y-2 text-[10px] text-slate-500 dark:text-slate-400">
            <li class="flex items-center gap-2"><Check :size="12" class="text-emerald-500" /> Searchable account selector</li>
            <li class="flex items-center gap-2"><Check :size="12" class="text-emerald-500" /> Start and end date filters</li>
            <li class="flex items-center gap-2"><Check :size="12" class="text-emerald-500" /> Journal fields mapped on the right</li>
          </ul>
        </button>
      </div>
       
    </section>

    <template v-else>
      <div class="flex flex-col justify-between gap-3 rounded-xl border border-slate-200 bg-white px-4 py-3 sm:flex-row sm:items-center dark:border-slate-800 dark:bg-slate-900/50">
        <div class="flex items-center gap-2 text-[11px] font-medium text-slate-600 dark:text-slate-300"><span class="flex h-7 w-7 items-center justify-center rounded-lg bg-brand-50 text-brand-700 dark:bg-brand-950/40 dark:text-brand-300"><Link2 :size="14" /></span>{{ modeLabel }}</div>
        <button type="button" class="text-left text-[10px] font-semibold text-brand-700 hover:text-brand-800 dark:text-brand-300" @click="changeMode">Change source option</button>
      </div>

      <!-- Step 1: two dashed source panels. -->
      <section v-if="step === 1" class="relative">
        <div class="mb-4">
          <h2 class="text-base font-semibold text-slate-800 dark:text-slate-100">Connect your datasets</h2>
          <p class="mt-1 text-[11px] text-slate-500 dark:text-slate-400">Upload or filter both sides. Each preview contains up to 10 records.</p>
        </div>
        <div class="relative grid gap-5 lg:grid-cols-2">
          <div class="absolute bottom-0 left-1/2 top-0 hidden border-l border-dashed border-slate-300 lg:block dark:border-slate-700" />
          <div class="rounded-2xl border border-slate-200 bg-white/60 p-4 shadow-sm dark:border-slate-800 dark:bg-slate-900/30 sm:p-5">
            <div class="mb-4 flex items-center gap-3">
              <span class="flex h-9 w-9 items-center justify-center rounded-lg bg-emerald-50 text-emerald-700 dark:bg-emerald-950/40 dark:text-emerald-300"><FileSpreadsheet :size="18" /></span>
              <div><p class="text-[9px] font-bold uppercase tracking-[0.14em] text-slate-400">Dataset A</p><h3 class="mt-0.5 text-xs font-semibold text-slate-700 dark:text-slate-200">Excel workbook</h3></div>
            </div>
            <ExcelUpload :dataset="leftDataset" label="Dataset A" :loading="busySide === 'left'" @select="onFileSelected('left', $event)" @clear="clearDataset('left')" />
            <div class="mt-4"><DataPreview :dataset="leftDataset" title="Workbook preview" empty-text="Select a workbook to preview its headers and first 10 records." /></div>
          </div>

          <div class="rounded-2xl border border-slate-200 bg-white/60 p-4 shadow-sm dark:border-slate-800 dark:bg-slate-900/30 sm:p-5">
            <div class="mb-4 flex items-center gap-3">
              <span class="flex h-9 w-9 items-center justify-center rounded-lg bg-blue-50 text-blue-700 dark:bg-blue-950/40 dark:text-blue-300"><Database v-if="mode === 'excel-journal'" :size="18" /><FileSpreadsheet v-else :size="18" /></span>
              <div><p class="text-[9px] font-bold uppercase tracking-[0.14em] text-slate-400">Dataset B</p><h3 class="mt-0.5 text-xs font-semibold text-slate-700 dark:text-slate-200">{{ mode === 'excel-journal' ? 'Journal transactions' : 'Excel workbook' }}</h3></div>
            </div>

            <ExcelUpload v-if="mode === 'excel-excel'" :dataset="rightDataset" label="Dataset B" :loading="busySide === 'right'" @select="onFileSelected('right', $event)" @clear="clearDataset('right')" />

            <div v-else class="rounded-xl border border-slate-200 bg-slate-50/70 p-3.5 dark:border-slate-700 dark:bg-slate-900/40">
              <label class="block">
                <span class="mb-1.5 block text-[10px] font-semibold text-slate-600 dark:text-slate-300">Accounting unit</span>
                <select v-model="unitId" class="h-10 w-full rounded-lg border border-slate-200 bg-white px-3 text-[11px] text-slate-700 outline-none focus:border-brand-400 focus:ring-2 focus:ring-brand-100 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-200">
                  <option value="" disabled>Select an accounting unit</option>
                  <option v-for="unit in units" :key="unit.id" :value="unit.id">{{ unit.code }} · {{ unit.name }}</option>
                </select>
              </label>
              <div class="mt-3 grid gap-3 sm:grid-cols-2">
                <label class="block">
                  <span class="mb-1.5 block text-[10px] font-semibold text-slate-600 dark:text-slate-300">Start date</span>
                  <input v-model="dateFrom" type="date" class="h-10 w-full rounded-lg border border-slate-200 bg-white px-3 text-[11px] text-slate-700 outline-none focus:border-brand-400 focus:ring-2 focus:ring-brand-100 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-200">
                </label>
                <label class="block">
                  <span class="mb-1.5 block text-[10px] font-semibold text-slate-600 dark:text-slate-300">End date</span>
                  <input v-model="dateTo" type="date" class="h-10 w-full rounded-lg border border-slate-200 bg-white px-3 text-[11px] text-slate-700 outline-none focus:border-brand-400 focus:ring-2 focus:ring-brand-100 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-200">
                </label>
              </div>
              <div class="relative mt-3">
                <label class="mb-1.5 block text-[10px] font-semibold text-slate-600 dark:text-slate-300" for="reconciliation-account">Journal account</label>
                <div class="relative">
                  <Search :size="14" class="pointer-events-none absolute left-3 top-1/2 -translate-y-1/2 text-slate-400" />
                  <input id="reconciliation-account" v-model="accountSearch" type="search" autocomplete="off" placeholder="Search account number or name…" class="h-10 w-full rounded-lg border border-slate-200 bg-white pl-9 pr-9 text-[11px] text-slate-700 outline-none placeholder:text-slate-400 focus:border-brand-400 focus:ring-2 focus:ring-brand-100 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-200" @focus="accountOpen = true; accountSearch = ''" @input="accountOpen = true; selectedAccountId = ''; rightDataset = null; pairs = []" @blur="closeAccountLater">
                  <button v-if="selectedAccount" type="button" class="absolute right-2 top-1/2 -translate-y-1/2 rounded p-1 text-slate-400 hover:text-rose-600" aria-label="Clear selected account" @click="clearAccount">×</button>
                  <Loader2 v-else-if="accountsLoading" :size="14" class="absolute right-3 top-1/2 -translate-y-1/2 animate-spin text-slate-400" />
                </div>
                <div v-if="accountOpen" class="absolute z-30 mt-1 max-h-56 w-full overflow-auto rounded-lg border border-slate-200 bg-white p-1 shadow-xl dark:border-slate-700 dark:bg-slate-800">
                  <button v-for="account in accountChoices" :key="account.id" type="button" class="flex w-full items-center justify-between gap-3 rounded-md px-3 py-2 text-left transition hover:bg-brand-50 dark:hover:bg-brand-950/40" @mousedown.prevent="chooseAccount(account)">
                    <span class="min-w-0"><span class="block truncate text-[11px] font-medium text-slate-700 dark:text-slate-200">{{ account.accountName }}</span><span class="mt-0.5 block text-[9px] text-slate-400">{{ account.accountNumber }}</span></span>
                    <Check v-if="selectedAccountId === account.id" :size="13" class="shrink-0 text-brand-600" />
                  </button>
                  <p v-if="!accountChoices.length" class="px-3 py-4 text-center text-[10px] text-slate-400">No accounts match your search.</p>
                </div>
              </div>
              <button type="button" class="mt-3 inline-flex h-9 w-full items-center justify-center gap-2 rounded-lg bg-slate-800 px-3 text-[10px] font-semibold text-white transition hover:bg-slate-900 disabled:cursor-not-allowed disabled:opacity-50 dark:bg-slate-700 dark:hover:bg-slate-600" :disabled="journalLoading || !unitId || !selectedAccountId || !dateFrom || !dateTo || dateRangeInvalid" @click="loadJournalPreview">
                <Loader2 v-if="journalLoading" :size="13" class="animate-spin" /><Database v-else :size="13" />{{ journalLoading ? 'Loading journal lines…' : 'Load journal preview' }}
              </button>
              <p v-if="dateRangeInvalid" class="mt-2 text-[10px] text-rose-600">Start date must be before end date.</p>
            </div>

            <div class="mt-4"><DataPreview :dataset="rightDataset" title="Dataset B preview" :empty-text="mode === 'excel-journal' ? 'Choose an account and date range, then load journal lines.' : 'Select a workbook to preview its headers and first 10 records.'" /></div>
          </div>
        </div>
        <div class="mt-5 flex flex-col-reverse justify-between gap-3 sm:flex-row">
          <button type="button" class="inline-flex h-10 items-center justify-center gap-2 rounded-lg px-4 text-[11px] font-semibold text-slate-500 transition hover:bg-slate-100 hover:text-slate-700 dark:hover:bg-slate-800" @click="changeMode"><ArrowLeft :size="14" /> Back to options</button>
          <button type="button" class="inline-flex h-10 items-center justify-center gap-2 rounded-lg bg-brand-700 px-5 text-[11px] font-semibold text-white shadow-sm transition hover:bg-brand-800 disabled:cursor-not-allowed disabled:opacity-40" :disabled="!sourcesReady" @click="goToStep(2)">Map fields & rules <ArrowRight :size="14" /></button>
        </div>
      </section>

      <!-- Step 2: drag/drop field pairing and per-pair algorithms. -->
      <section v-else-if="step === 2" class="space-y-5">
        <div class="flex flex-col justify-between gap-3 sm:flex-row sm:items-end">
          <div><p class="text-[10px] font-bold uppercase tracking-[0.14em] text-brand-700 dark:text-brand-300">Step 2 of 3</p><h2 class="mt-1 text-base font-semibold text-slate-800 dark:text-slate-100">Pair fields and choose matching rules</h2><p class="mt-1 text-[11px] text-slate-500 dark:text-slate-400">All paired rules must pass for two records to match.</p></div>
          <button type="button" class="inline-flex h-9 w-fit items-center gap-2 rounded-lg border border-slate-200 bg-white px-3 text-[10px] font-semibold text-slate-600 shadow-sm transition hover:border-brand-300 hover:text-brand-700 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-300" @click="autoPair"><Link2 :size="13" /> Suggest similar fields</button>
        </div>
        <FieldMapper v-model:pairs="pairs" :left-headers="leftDataset?.headers || []" :right-headers="rightDataset?.headers || []" :left-label="leftDataset?.fileName || 'Dataset A'" :right-label="mode === 'excel-journal' ? 'Journal transaction fields' : rightDataset?.fileName || 'Dataset B'" reverse-enabled />
        <details class="rounded-xl border border-slate-200 bg-white px-4 py-3 dark:border-slate-800 dark:bg-slate-900/50">
          <summary class="cursor-pointer text-[11px] font-semibold text-slate-600 dark:text-slate-300">Understanding the matching algorithms</summary>
          <div class="mt-3 grid gap-3 sm:grid-cols-2 lg:grid-cols-3">
            <div v-for="rule in matchRules" :key="rule.value" class="rounded-lg bg-slate-50 p-3 dark:bg-slate-800/50"><p class="text-[10px] font-semibold text-slate-700 dark:text-slate-200">{{ rule.label }}</p><p class="mt-1 text-[9px] leading-4 text-slate-400">{{ rule.description }}</p></div>
          </div>
        </details>
        <div class="flex flex-col-reverse justify-between gap-3 sm:flex-row">
          <button type="button" class="inline-flex h-10 items-center justify-center gap-2 rounded-lg px-4 text-[11px] font-semibold text-slate-500 transition hover:bg-slate-100 hover:text-slate-700 dark:hover:bg-slate-800" @click="goToStep(1)"><ArrowLeft :size="14" /> Back to sources</button>
          <button type="button" class="inline-flex h-10 items-center justify-center gap-2 rounded-lg bg-brand-700 px-5 text-[11px] font-semibold text-white shadow-sm transition hover:bg-brand-800 disabled:cursor-not-allowed disabled:opacity-40" :disabled="!canMap" @click="goToStep(3)">Review & run <ArrowRight :size="14" /></button>
        </div>
      </section>

      <!-- Step 3: review, upload, and live Drogon progress. -->
      <section v-else-if="step === 3" class="mx-auto max-w-4xl space-y-5">
        <div><p class="text-[10px] font-bold uppercase tracking-[0.14em] text-brand-700 dark:text-brand-300">Step 3 of 3</p><h2 class="mt-1 text-base font-semibold text-slate-800 dark:text-slate-100">Ready to reconcile</h2><p class="mt-1 text-[11px] text-slate-500 dark:text-slate-400">Review the setup, then start the backend job.</p></div>
        <div class="grid gap-3 sm:grid-cols-3">
          <div class="rounded-xl border border-slate-200 bg-white p-4 dark:border-slate-800 dark:bg-slate-900/50"><p class="text-[10px] text-slate-400">Dataset A</p><p class="mt-2 truncate text-[11px] font-semibold text-slate-700 dark:text-slate-200">{{ leftDataset?.fileName }}</p><p class="mt-1 text-[10px] text-slate-400">{{ leftDataset?.totalRows.toLocaleString() }} records</p></div>
          <div class="rounded-xl border border-slate-200 bg-white p-4 dark:border-slate-800 dark:bg-slate-900/50"><p class="text-[10px] text-slate-400">Dataset B</p><p class="mt-2 truncate text-[11px] font-semibold text-slate-700 dark:text-slate-200">{{ rightDataset?.fileName }}</p><p class="mt-1 text-[10px] text-slate-400">{{ rightDataset?.totalRows.toLocaleString() }} records</p></div>
          <div class="rounded-xl border border-slate-200 bg-white p-4 dark:border-slate-800 dark:bg-slate-900/50"><p class="text-[10px] text-slate-400">Comparison rules</p><p class="mt-2 text-[11px] font-semibold text-slate-700 dark:text-slate-200">{{ pairs.length }} field {{ pairs.length === 1 ? 'pair' : 'pairs' }}</p><p class="mt-1 text-[10px] text-slate-400">All rules must pass</p></div>
        </div>

        <section class="rounded-xl border border-slate-200 bg-white p-4 dark:border-slate-800 dark:bg-slate-900/50" aria-labelledby="dataset-names-title">
          <h3 id="dataset-names-title" class="text-[11px] font-semibold text-slate-700 dark:text-slate-200">Name your datasets</h3>
          <p class="mt-1 text-[10px] leading-4 text-slate-400">These preferred names label Dataset A and Dataset B in the Differences step and are saved with the activity when you save it to history. Leave a name blank to use its source name.</p>
          <div class="mt-3 grid gap-3 sm:grid-cols-2">
            <label class="block">
              <span class="mb-1.5 block text-[10px] font-semibold text-slate-600 dark:text-slate-300">Dataset A name</span>
              <input
                v-model="leftDatasetName"
                type="text"
                maxlength="120"
                :placeholder="leftDataset?.fileName || 'Dataset A'"
                :disabled="processing"
                class="h-10 w-full rounded-lg border border-slate-200 bg-white px-3 text-[11px] text-slate-700 outline-none placeholder:text-slate-400 focus:border-brand-400 focus:ring-2 focus:ring-brand-100 disabled:opacity-50 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-200"
              >
              <span class="mt-1 block truncate text-[9px] text-slate-400">Source: {{ leftDataset?.fileName || 'Dataset A' }}</span>
            </label>
            <label class="block">
              <span class="mb-1.5 block text-[10px] font-semibold text-slate-600 dark:text-slate-300">Dataset B name</span>
              <input
                v-model="rightDatasetName"
                type="text"
                maxlength="120"
                :placeholder="rightDataset?.fileName || 'Dataset B'"
                :disabled="processing"
                class="h-10 w-full rounded-lg border border-slate-200 bg-white px-3 text-[11px] text-slate-700 outline-none placeholder:text-slate-400 focus:border-brand-400 focus:ring-2 focus:ring-brand-100 disabled:opacity-50 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-200"
              >
              <span class="mt-1 block truncate text-[9px] text-slate-400">Source: {{ rightDataset?.fileName || 'Dataset B' }}</span>
            </label>
          </div>
          <p v-if="datasetNamesInvalid" class="mt-2 text-[10px] text-rose-600 dark:text-rose-300" role="alert">Dataset A and Dataset B names must be different so the results stay unambiguous.</p>
        </section>

        <div v-if="mode === 'excel-journal'" class="flex items-start gap-3 rounded-xl border border-blue-200 bg-blue-50/70 px-4 py-3 dark:border-blue-900 dark:bg-blue-950/25">
          <CalendarDays :size="16" class="mt-0.5 shrink-0 text-blue-600 dark:text-blue-300" /><div><p class="text-[11px] font-semibold text-blue-900 dark:text-blue-200">Journal scope</p><p class="mt-1 text-[10px] leading-4 text-blue-700 dark:text-blue-300">{{ selectedAccount?.accountNumber }} · {{ selectedAccount?.accountName }} &nbsp;|&nbsp; {{ dateFrom }} to {{ dateTo }}</p></div>
        </div>

        <div class="overflow-hidden rounded-xl border border-slate-200 bg-white dark:border-slate-800 dark:bg-slate-900/50">
          <div class="border-b border-slate-100 px-4 py-3 dark:border-slate-800"><h3 class="text-[11px] font-semibold text-slate-700 dark:text-slate-200">Configured comparisons</h3></div>
          <div class="divide-y divide-slate-100 dark:divide-slate-800">
            <div v-for="pair in pairs" :key="pair.id" class="flex flex-wrap items-center gap-2 px-4 py-3 text-[10px]"><span class="font-medium text-slate-700 dark:text-slate-200">{{ pair.left }}</span><ArrowRight :size="12" class="text-slate-400" /><span class="text-slate-500 dark:text-slate-400">{{ mode === 'excel-journal' ? journalFieldLabels[pair.right] || pair.right : pair.right }}</span><span class="ml-auto rounded-full bg-slate-100 px-2 py-1 text-[9px] text-slate-500 dark:bg-slate-800 dark:text-slate-400">{{ matchRules.find(rule => rule.value === pair.algorithm)?.label }}<span v-if="pair.reversed"> · reversed</span></span></div>
          </div>
        </div>

        <div v-if="processing || job" class="rounded-2xl border border-brand-200 bg-white p-5 shadow-sm dark:border-brand-900 dark:bg-slate-900/60">
          <div class="flex items-start gap-3">
            <span class="flex h-10 w-10 shrink-0 items-center justify-center rounded-xl bg-brand-50 text-brand-700 dark:bg-brand-950/50 dark:text-brand-300"><Loader2 v-if="processing" :size="20" class="animate-spin" /><CheckCircle2 v-else :size="20" /></span>
            <div class="min-w-0 flex-1"><div class="flex flex-wrap items-center justify-between gap-2"><h3 class="text-xs font-semibold text-slate-800 dark:text-slate-100">{{ processing ? 'Reconciliation in progress' : job?.status === 'failed' ? 'Reconciliation needs attention' : 'Job status' }}</h3><span class="text-[10px] font-semibold tnum text-brand-700 dark:text-brand-300">{{ progress }}%</span></div><p class="mt-1 text-[10px] leading-4 text-slate-500 dark:text-slate-400">{{ progressMessage || 'Waiting for the backend to report progress…' }}</p></div>
          </div>
          <div class="mt-4 h-2 overflow-hidden rounded-full bg-slate-100 dark:bg-slate-800"><div class="h-full rounded-full bg-gradient-to-r from-brand-600 to-emerald-500 transition-all duration-500" :style="{ width: `${progress}%` }" /></div>
          <p class="mt-3 flex items-center gap-1.5 text-[9px] text-slate-400"><span class="h-1.5 w-1.5 rounded-full bg-emerald-500" /> Live updates via Drogon WebSocket · automatic status fallback enabled</p>
        </div>

        <div class="flex flex-col-reverse justify-between gap-3 sm:flex-row">
          <button type="button" class="inline-flex h-10 items-center justify-center gap-2 rounded-lg px-4 text-[11px] font-semibold text-slate-500 transition hover:bg-slate-100 hover:text-slate-700 disabled:opacity-40 dark:hover:bg-slate-800" :disabled="processing" @click="goToStep(2)"><ArrowLeft :size="14" /> Edit mapping</button>
          <button v-if="!processing" type="button" class="inline-flex h-11 items-center justify-center gap-2 rounded-lg bg-brand-700 px-6 text-[11px] font-semibold text-white shadow-sm transition hover:bg-brand-800 disabled:cursor-not-allowed disabled:opacity-40" :disabled="!canProcess" @click="processReconciliation"><Play :size="14" fill="currentColor" />{{ job?.status === 'failed' ? 'Retry reconciliation' : 'Start reconciliation' }}</button>
          <button v-else type="button" class="inline-flex h-11 cursor-wait items-center justify-center gap-2 rounded-lg bg-brand-100 px-6 text-[11px] font-semibold text-brand-700 dark:bg-brand-950/50 dark:text-brand-300" disabled><Loader2 :size="14" class="animate-spin" /> Processing…</button>
        </div>
      </section>

      <!-- Step 4: saved or new structured differences and matched records. -->
      <section v-else-if="step === 4 && result">
        <ReconciliationResults :result="result" />
        <div class="flex justify-end"><button type="button" class="inline-flex h-10 items-center gap-2 rounded-lg border border-slate-200 bg-white px-4 text-[11px] font-semibold text-slate-600 shadow-sm transition hover:border-brand-300 hover:text-brand-700 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-300" @click="resetWizard"><RotateCcw :size="14" /> New reconciliation</button></div>
      </section>
    </template>
  </div>
</template>
