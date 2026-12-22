<script setup lang="ts">
import { AlertCircle, ArrowLeft, Loader2, Printer } from '@lucide/vue'
import type { ReconciliationHistoryItem, ReconciliationRecordPayload } from '../../../../../features/reconciliation/types'

definePageMeta({ layout: false })
useHead({ title: 'Reconciliation statement' })

const route = useRoute()
const request = useRequestFetch()
const id = String(route.params.id || '')
const history = ref<ReconciliationHistoryItem | null>(null)
const loading = ref(true)
const error = ref('')
const result = computed(() => history.value?.result)
// Preferred labels live on the history record; the result snapshot carries
// the same values for newer runs. Fall back to the generic labels.
const leftDatasetLabel = computed(() => history.value?.leftDatasetName?.trim() || result.value?.leftDatasetName?.trim() || 'Dataset A')
const rightDatasetLabel = computed(() => history.value?.rightDatasetName?.trim() || result.value?.rightDatasetName?.trim() || 'Dataset B')
const hasDatasetNames = computed(() => Boolean(history.value?.leftDatasetName?.trim() || history.value?.rightDatasetName?.trim() || result.value?.leftDatasetName?.trim() || result.value?.rightDatasetName?.trim()))

async function load() {
  loading.value = true
  error.value = ''
  try {
    history.value = await request<ReconciliationHistoryItem>(`/api/reconciliation/history/${encodeURIComponent(id)}`)
  } catch (cause: any) {
    error.value = cause?.data?.statusMessage || cause?.statusMessage || cause?.message || 'The reconciliation statement could not be loaded.'
  } finally {
    loading.value = false
  }
}

function formatDate(value: string) {
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  return new Intl.DateTimeFormat('en-GB', { dateStyle: 'long', timeStyle: 'short' }).format(date)
}

function recordText(record: ReconciliationRecordPayload | undefined) {
  if (!record) return '—'
  const { rowNumber, ...values } = record
  const first = Object.entries(values).find(([, value]) => value !== '')?.[1]
  return `#${rowNumber}${first !== undefined && first !== '' ? ` · ${first}` : ''}`
}

function recordValues(record: ReconciliationRecordPayload | undefined) {
  if (!record) return []
  const { rowNumber: _rowNumber, ...values } = record
  return Object.entries(values).filter(([, value]) => value !== '').slice(0, 8)
}

function differenceLabel(type: string) {
  return type === 'left_only' ? `Only in ${leftDatasetLabel.value}` : type === 'right_only' ? `Only in ${rightDatasetLabel.value}` : 'Ambiguous'
}

// Engine reasons refer to the sources generically ("dataset B"); swap in the
// preferred labels at render time so new and legacy snapshots read the same.
function reasonText(reason: string) {
  return reason.replace(/dataset ([AB])\b/g, (_match: string, side: string) =>
    side === 'A' ? leftDatasetLabel.value : rightDatasetLabel.value)
}

function printStatement() {
  if (import.meta.client) window.print()
}

onMounted(load)
</script>

<template>
  <div class="statement-page min-h-screen bg-slate-100 px-4 py-6 text-slate-900 sm:px-6 sm:py-10">
    <div class="statement-no-print mx-auto mb-5 flex max-w-[1100px] flex-wrap items-center justify-between gap-3">
      <NuxtLink :to="`/ledger/reconciliation/history/${id}`" class="inline-flex items-center gap-2 text-xs font-semibold text-slate-500 hover:text-brand-700"><ArrowLeft :size="14" /> Back to saved differences</NuxtLink>
      <button type="button" class="inline-flex h-10 items-center gap-2 rounded-lg bg-brand-700 px-4 text-xs font-semibold text-white shadow-sm hover:bg-brand-800 disabled:opacity-50" :disabled="loading || !result" @click="printStatement"><Printer :size="15" /> Print statement</button>
    </div>

    <div v-if="loading" class="statement-no-print mx-auto flex max-w-[1100px] items-center justify-center gap-2 rounded-xl bg-white px-5 py-20 text-xs text-slate-500 shadow-sm"><Loader2 :size="18" class="animate-spin text-brand-600" /> Loading reconciliation statement…</div>
    <div v-else-if="error" class="statement-no-print mx-auto flex max-w-[1100px] items-start gap-2 rounded-xl border border-rose-200 bg-rose-50 px-4 py-4 text-xs text-rose-800" role="alert"><AlertCircle :size="16" class="mt-0.5 shrink-0" /> {{ error }}<button type="button" class="ml-auto font-semibold" @click="load">Try again</button></div>

    <article v-else-if="history && result" class="statement-document mx-auto max-w-[1100px] overflow-hidden rounded-xl border border-slate-200 bg-white shadow-sm">
      <header class="border-b-2 border-slate-800 px-6 py-7 sm:px-10">
        <div class="flex flex-col justify-between gap-5 sm:flex-row sm:items-start">
          <div>
            <p class="text-[10px] font-bold uppercase tracking-[0.2em] text-brand-700">BusinessDesk · General Ledger</p>
            <h1 class="mt-2 text-2xl font-semibold tracking-tight">Reconciliation statement</h1>
            <p class="mt-2 text-sm font-medium text-slate-600">{{ history.name }}</p>
          </div>
          <div class="text-left text-[11px] leading-5 text-slate-500 sm:text-right">
            <p><span class="font-semibold text-slate-700">Saved:</span> {{ formatDate(history.createdAt) }}</p>
            <p><span class="font-semibold text-slate-700">Sources:</span> {{ history.mode === 'excel-journal' ? 'Excel ↔ Journal transactions' : 'Excel ↔ Excel' }}</p>
            <p v-if="hasDatasetNames"><span class="font-semibold text-slate-700">Dataset A:</span> {{ leftDatasetLabel }}</p>
            <p v-if="hasDatasetNames"><span class="font-semibold text-slate-700">Dataset B:</span> {{ rightDatasetLabel }}</p>
            <p><span class="font-semibold text-slate-700">Activity ID:</span> {{ history.id }}</p>
          </div>
        </div>
      </header>

      <section class="statement-section px-6 py-6 sm:px-10">
        <h2 class="text-sm font-semibold">Reconciliation summary</h2>
        <div class="mt-4 grid grid-cols-2 gap-3 sm:grid-cols-3 lg:grid-cols-6">
          <div class="rounded-lg border border-slate-200 p-3"><p class="text-[9px] uppercase tracking-wide text-slate-400">Dataset A records</p><p class="mt-2 text-xl font-semibold tnum">{{ result.summary.leftRecords.toLocaleString() }}</p></div>
          <div class="rounded-lg border border-slate-200 p-3"><p class="text-[9px] uppercase tracking-wide text-slate-400">Dataset B records</p><p class="mt-2 text-xl font-semibold tnum">{{ result.summary.rightRecords.toLocaleString() }}</p></div>
          <div class="rounded-lg border border-emerald-200 bg-emerald-50 p-3"><p class="text-[9px] uppercase tracking-wide text-emerald-600">Matched</p><p class="mt-2 text-xl font-semibold tnum text-emerald-700">{{ result.summary.matched.toLocaleString() }}</p></div>
          <div class="rounded-lg border border-amber-200 bg-amber-50 p-3"><p class="text-[9px] uppercase tracking-wide text-amber-600" :title="`Only in ${leftDatasetLabel}`">Only in {{ leftDatasetLabel }}</p><p class="mt-2 text-xl font-semibold tnum text-amber-700">{{ result.summary.leftOnly.toLocaleString() }}</p></div>
          <div class="rounded-lg border border-rose-200 bg-rose-50 p-3"><p class="text-[9px] uppercase tracking-wide text-rose-600" :title="`Only in ${rightDatasetLabel}`">Only in {{ rightDatasetLabel }}</p><p class="mt-2 text-xl font-semibold tnum text-rose-700">{{ result.summary.rightOnly.toLocaleString() }}</p></div>
          <div class="rounded-lg border border-slate-200 p-3"><p class="text-[9px] uppercase tracking-wide text-slate-400">Needs review</p><p class="mt-2 text-xl font-semibold tnum">{{ result.summary.ambiguous.toLocaleString() }}</p></div>
        </div>
        <p class="mt-4 text-[11px] leading-5 text-slate-500">Completed {{ formatDate(result.completedAt) }}. Summary counts include every source record.</p>
        <p v-if="result.truncated" class="mt-2 rounded-lg border border-amber-200 bg-amber-50 px-3 py-2 text-[11px] text-amber-800">This saved snapshot contains up to 5,000 difference and match rows. The summary counts are complete.</p>
      </section>

      <section class="statement-section border-t border-slate-200 px-6 py-6 sm:px-10">
        <h2 class="text-sm font-semibold">Comparison rules</h2>
        <table class="statement-table mt-4 w-full border-collapse text-left text-[11px]">
          <thead><tr class="border-y border-slate-200 bg-slate-50 text-[9px] uppercase tracking-wide text-slate-500"><th class="px-3 py-2 font-semibold">Dataset A field</th><th class="px-3 py-2 font-semibold">Dataset B field</th><th class="px-3 py-2 font-semibold">Algorithm</th><th class="px-3 py-2 font-semibold">Direction</th></tr></thead>
          <tbody class="divide-y divide-slate-100"><tr v-for="(pair, index) in result.pairs" :key="index"><td class="px-3 py-2">{{ pair.left }}</td><td class="px-3 py-2">{{ pair.right }}</td><td class="px-3 py-2">{{ pair.algorithm }}</td><td class="px-3 py-2">{{ pair.reversed ? 'Reversed' : 'Standard' }}</td></tr></tbody>
        </table>
      </section>

      <section class="statement-section border-t border-slate-200 px-6 py-6 sm:px-10">
        <div class="flex items-baseline justify-between gap-3"><h2 class="text-sm font-semibold">Differences requiring attention</h2><span class="text-[10px] text-slate-400">{{ result.differences.length.toLocaleString() }} saved rows</span></div>
        <table v-if="result.differences.length" class="statement-table mt-4 w-full border-collapse text-left text-[10px]">
          <thead><tr class="border-y border-slate-200 bg-slate-50 text-[9px] uppercase tracking-wide text-slate-500"><th class="px-3 py-2 font-semibold">Type</th><th class="px-3 py-2 font-semibold">{{ leftDatasetLabel }}</th><th class="px-3 py-2 font-semibold">{{ rightDatasetLabel }}</th><th class="px-3 py-2 font-semibold">Reason</th></tr></thead>
          <tbody class="divide-y divide-slate-100"><tr v-for="(difference, index) in result.differences" :key="index" class="align-top"><td class="px-3 py-2 font-medium">{{ differenceLabel(difference.type) }}</td><td class="max-w-[220px] px-3 py-2"><p class="font-medium">{{ recordText(difference.left) }}</p><p class="mt-1 text-[9px] leading-4 text-slate-500">{{ recordValues(difference.left).map(([, value]) => value).join(' · ') }}</p></td><td class="max-w-[220px] px-3 py-2"><p class="font-medium">{{ recordText(difference.right) }}</p><p class="mt-1 text-[9px] leading-4 text-slate-500">{{ recordValues(difference.right).map(([, value]) => value).join(' · ') }}</p></td><td class="max-w-[260px] px-3 py-2 leading-4 text-slate-600">{{ reasonText(difference.reason) }}</td></tr></tbody>
        </table>
        <p v-else class="mt-4 rounded-lg bg-emerald-50 px-4 py-3 text-[11px] text-emerald-700">No unmatched records were saved for this activity.</p>
      </section>

      <section class="statement-section border-t border-slate-200 px-6 py-6 sm:px-10">
        <div class="flex items-baseline justify-between gap-3"><h2 class="text-sm font-semibold">Matched records</h2><span class="text-[10px] text-slate-400">{{ result.matches.length.toLocaleString() }} saved rows</span></div>
        <table v-if="result.matches.length" class="statement-table mt-4 w-full border-collapse text-left text-[10px]">
          <thead><tr class="border-y border-slate-200 bg-slate-50 text-[9px] uppercase tracking-wide text-slate-500"><th class="px-3 py-2 font-semibold">{{ leftDatasetLabel }} row</th><th class="px-3 py-2 font-semibold">{{ rightDatasetLabel }} row</th><th class="px-3 py-2 font-semibold">Match score</th><th class="px-3 py-2 font-semibold">{{ leftDatasetLabel }} record</th><th class="px-3 py-2 font-semibold">{{ rightDatasetLabel }} record</th></tr></thead>
          <tbody class="divide-y divide-slate-100"><tr v-for="match in result.matches" :key="`${match.leftRow}-${match.rightRow}`"><td class="px-3 py-2">Row {{ match.leftRow }}</td><td class="px-3 py-2">Row {{ match.rightRow }}</td><td class="px-3 py-2 font-semibold text-emerald-700">{{ match.score }}%</td><td class="max-w-[180px] px-3 py-2">{{ recordText(match.left) }}</td><td class="max-w-[180px] px-3 py-2">{{ recordText(match.right) }}</td></tr></tbody>
        </table>
        <p v-else class="mt-4 text-[11px] text-slate-500">No one-to-one matches were saved for this activity.</p>
      </section>

      <footer class="border-t border-slate-200 px-6 py-6 sm:px-10">
        <p class="text-[10px] leading-5 text-slate-500">This statement is a record of the saved reconciliation snapshot. Review the differences and matched records before approving the reconciliation.</p>
        <div class="mt-8 grid gap-8 sm:grid-cols-2"><div><p class="border-b border-slate-400 pb-1 text-[10px] text-slate-500">Prepared by / date</p></div><div><p class="border-b border-slate-400 pb-1 text-[10px] text-slate-500">Reviewed by / date</p></div></div>
      </footer>
    </article>
  </div>
</template>

<style>
@media print {
  @page { size: A4; margin: 14mm; }
  html, body { background: #fff !important; }
  .statement-page { min-height: 0 !important; padding: 0 !important; background: #fff !important; }
  .statement-no-print { display: none !important; }
  .statement-document { max-width: none !important; margin: 0 !important; overflow: visible !important; border: 0 !important; border-radius: 0 !important; box-shadow: none !important; }
  .statement-section { break-inside: auto; }
  .statement-table { font-size: 8px !important; }
  .statement-table tr { break-inside: avoid; }
  .statement-document header, .statement-document footer { break-inside: avoid; }
}
</style>
