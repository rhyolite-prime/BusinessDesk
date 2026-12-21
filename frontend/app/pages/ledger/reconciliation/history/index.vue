<script setup lang="ts">
import {
  AlertCircle,
  ArrowLeft,
  ChevronLeft,
  ChevronRight,
  Eye,
  History,
  Loader2,
  Printer,
  RefreshCw,
  Trash2,
} from '@lucide/vue'
import ReconciliationHistoryDeleteModal from '../../../../components/reconciliation/ReconciliationHistoryDeleteModal.vue'
import type { ReconciliationHistoryPage, ReconciliationHistoryItem } from '../../../../features/reconciliation/types'

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'Reconciliation history' })

const request = useRequestFetch()
const { businessId, ensureBusiness } = useActiveBusiness()
const loading = ref(true)
const error = ref('')
const page = ref(1)
const pageSize = 20
const data = ref<ReconciliationHistoryPage>({ items: [], total: 0, pageNo: 1, pageSize, totalPages: 0 })
const deleteTarget = ref<ReconciliationHistoryItem | null>(null)

function message(cause: any, fallback: string) {
  return cause?.data?.statusMessage || cause?.statusMessage || cause?.message || fallback
}

function formatDate(value: string) {
  const date = new Date(value)
  if (Number.isNaN(date.getTime())) return value
  return new Intl.DateTimeFormat('en-GB', { dateStyle: 'medium', timeStyle: 'short' }).format(date)
}

function modeLabel(item: ReconciliationHistoryItem) {
  return item.mode === 'excel-journal' ? 'Excel ↔ Journal' : 'Excel ↔ Excel'
}

function datasetNamesLabel(item: ReconciliationHistoryItem) {
  const left = item.leftDatasetName?.trim()
  const right = item.rightDatasetName?.trim()
  if (!left && !right) return ''
  return `A: ${left || 'Dataset A'} · B: ${right || 'Dataset B'}`
}

function differenceCount(item: ReconciliationHistoryItem) {
  return item.summary.leftOnly + item.summary.rightOnly + item.summary.ambiguous
}

async function load() {
  loading.value = true
  error.value = ''
  try {
    data.value = await request<ReconciliationHistoryPage>('/api/reconciliation/history', {
      query: {
        pageNo: page.value,
        pageSize,
        // The global switcher scopes this view: one business at a time.
        ...(businessId.value ? { accountingUnitId: businessId.value } : {}),
      },
    })
  } catch (cause: any) {
    error.value = message(cause, 'Reconciliation history could not be loaded.')
  } finally {
    loading.value = false
  }
}

async function handleDeleted() {
  deleteTarget.value = null
  // Deleting the only row on a later page would leave an empty page behind.
  if (data.value.items.length <= 1 && page.value > 1) page.value -= 1
  await load()
}

function changePage(next: number) {
  if (next < 1 || (data.value.totalPages > 0 && next > data.value.totalPages)) return
  page.value = next
  void load()
}

// Switching business switches the history view.
watch(businessId, () => {
  deleteTarget.value = null
  page.value = 1
  void load()
})

onMounted(async () => {
  await ensureBusiness()
  void load()
})
</script>

<template>
  <div class="space-y-6">
    <header class="flex flex-col justify-between gap-4 sm:flex-row sm:items-end">
      <div>
        <NuxtLink to="/ledger/reconciliation" class="mb-4 inline-flex items-center gap-2 text-[11px] font-semibold text-slate-400 transition hover:text-brand-700 dark:hover:text-brand-300">
          <ArrowLeft :size="14" /> New reconciliation
        </NuxtLink>
        <div class="flex items-center gap-2">
          <span class="flex h-9 w-9 items-center justify-center rounded-xl bg-brand-50 text-brand-700 dark:bg-brand-950/50 dark:text-brand-300"><History :size="18" /></span>
          <p class="text-[10px] font-bold uppercase tracking-[0.16em] text-brand-700 dark:text-brand-300">General Ledger</p>
        </div>
        <h1 class="mt-2 text-2xl font-semibold tracking-tight text-slate-900 dark:text-white">Reconciliation history</h1>
        <p class="mt-2 text-xs leading-5 text-slate-500 dark:text-slate-400">Reopen saved differences, prepare a printable statement, or delete an activity you no longer need.</p>
      </div>
      <button type="button" class="inline-flex h-10 w-fit items-center gap-2 rounded-lg border border-slate-200 bg-white px-4 text-[11px] font-semibold text-slate-600 shadow-sm transition hover:border-brand-300 hover:text-brand-700 disabled:opacity-50 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-300" :disabled="loading" @click="load">
        <RefreshCw :size="14" :class="loading ? 'animate-spin' : ''" /> Refresh
      </button>
    </header>

    <div v-if="error" class="flex items-start gap-2 rounded-xl border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-800 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-200" role="alert">
      <AlertCircle :size="16" class="mt-0.5 shrink-0" /> {{ error }}
      <button type="button" class="ml-auto font-semibold" @click="load">Try again</button>
    </div>

    <section class="overflow-hidden rounded-xl border border-slate-200 bg-white shadow-sm dark:border-slate-800 dark:bg-slate-900/50">
      <div class="flex items-center justify-between border-b border-slate-100 px-5 py-4 dark:border-slate-800">
        <div><h2 class="text-sm font-semibold text-slate-800 dark:text-slate-100">Saved activities</h2><p class="mt-1 text-[10px] text-slate-400">{{ data.total.toLocaleString() }} {{ data.total === 1 ? 'activity' : 'activities' }} saved by you</p></div>
        <NuxtLink to="/ledger/reconciliation" class="inline-flex h-9 items-center rounded-lg bg-brand-700 px-3 text-[10px] font-semibold text-white hover:bg-brand-800">New reconciliation</NuxtLink>
      </div>

      <div v-if="loading" class="flex items-center justify-center gap-2 px-5 py-16 text-xs text-slate-500"><Loader2 :size="18" class="animate-spin text-brand-600" /> Loading saved activities…</div>
      <div v-else-if="!data.items.length && !error" class="flex flex-col items-center px-5 py-16 text-center">
        <span class="flex h-12 w-12 items-center justify-center rounded-2xl bg-slate-100 text-slate-400 dark:bg-slate-800"><History :size="22" /></span>
        <h3 class="mt-4 text-sm font-semibold text-slate-700 dark:text-slate-200">No saved reconciliation activities</h3>
        <p class="mt-2 max-w-sm text-[11px] leading-5 text-slate-400">Run a reconciliation and choose Save at the Differences step to create your first activity.</p>
        <NuxtLink to="/ledger/reconciliation" class="mt-5 inline-flex h-9 items-center rounded-lg bg-brand-700 px-4 text-[10px] font-semibold text-white">Start a reconciliation</NuxtLink>
      </div>
      <div v-else class="overflow-x-auto">
        <table class="w-full min-w-[980px] text-left">
          <thead class="bg-slate-50 dark:bg-slate-800/70"><tr><th class="px-5 py-3 text-[9px] font-semibold uppercase tracking-wide text-slate-400">Activity</th><th class="px-4 py-3 text-[9px] font-semibold uppercase tracking-wide text-slate-400">Sources</th><th class="px-4 py-3 text-[9px] font-semibold uppercase tracking-wide text-slate-400">Saved</th><th class="px-4 py-3 text-[9px] font-semibold uppercase tracking-wide text-slate-400">Matched</th><th class="px-4 py-3 text-[9px] font-semibold uppercase tracking-wide text-slate-400">Differences</th><th class="px-5 py-3 text-right text-[9px] font-semibold uppercase tracking-wide text-slate-400">Actions</th></tr></thead>
          <tbody class="divide-y divide-slate-100 dark:divide-slate-800">
            <tr v-for="item in data.items" :key="item.id" class="align-middle hover:bg-slate-50/70 dark:hover:bg-slate-800/30">
              <td class="px-5 py-4"><p class="text-xs font-semibold text-slate-800 dark:text-slate-100">{{ item.name }}</p><p class="mt-1 text-[9px] text-slate-400">Activity {{ item.id.slice(0, 8) }}</p></td>
              <td class="px-4 py-4 text-[10px] text-slate-500 dark:text-slate-400"><p>{{ modeLabel(item) }}</p><p v-if="datasetNamesLabel(item)" class="mt-1 max-w-[220px] truncate text-[9px] text-slate-400" :title="datasetNamesLabel(item)">{{ datasetNamesLabel(item) }}</p></td>
              <td class="px-4 py-4 text-[10px] text-slate-500 dark:text-slate-400">{{ formatDate(item.createdAt) }}</td>
              <td class="px-4 py-4 text-xs font-semibold tnum text-emerald-700 dark:text-emerald-300">{{ item.summary.matched.toLocaleString() }}</td>
              <td class="px-4 py-4 text-xs font-semibold tnum text-slate-700 dark:text-slate-200">{{ differenceCount(item).toLocaleString() }}</td>
              <td class="px-5 py-4"><div class="flex justify-end gap-2">
                <NuxtLink :to="`/ledger/reconciliation/history/${item.id}`" class="inline-flex h-8 items-center gap-1.5 rounded-lg border border-slate-200 px-2.5 text-[10px] font-semibold text-slate-600 hover:border-brand-300 hover:text-brand-700 dark:border-slate-700 dark:text-slate-300"><Eye :size="12" /> View differences</NuxtLink>
                <NuxtLink :to="`/ledger/reconciliation/history/${item.id}/statement`" class="inline-flex h-8 items-center gap-1.5 rounded-lg bg-slate-800 px-2.5 text-[10px] font-semibold text-white hover:bg-slate-900 dark:bg-slate-700"><Printer :size="12" /> View & print statement</NuxtLink>
                <button type="button" class="inline-flex h-8 items-center gap-1.5 rounded-lg border border-rose-200 px-2.5 text-[10px] font-semibold text-rose-600 transition hover:bg-rose-50 disabled:cursor-not-allowed disabled:opacity-40 dark:border-rose-900/60 dark:text-rose-300 dark:hover:bg-rose-950/30" :disabled="loading" :aria-label="`Delete ${item.name}`" :title="`Delete ${item.name}`" @click="deleteTarget = item"><Trash2 :size="12" /> Delete</button>
              </div></td>
            </tr>
          </tbody>
        </table>
      </div>
      <div v-if="data.totalPages > 1" class="flex items-center justify-between border-t border-slate-100 px-5 py-3 dark:border-slate-800">
        <p class="text-[10px] text-slate-400">Page {{ data.pageNo }} of {{ data.totalPages }}</p>
        <div class="flex gap-2"><button type="button" class="inline-flex h-8 items-center gap-1 rounded-lg border border-slate-200 px-3 text-[10px] font-semibold text-slate-600 disabled:opacity-40 dark:border-slate-700 dark:text-slate-300" :disabled="data.pageNo <= 1 || loading" @click="changePage(data.pageNo - 1)"><ChevronLeft :size="13" /> Previous</button><button type="button" class="inline-flex h-8 items-center gap-1 rounded-lg border border-slate-200 px-3 text-[10px] font-semibold text-slate-600 disabled:opacity-40 dark:border-slate-700 dark:text-slate-300" :disabled="data.pageNo >= data.totalPages || loading" @click="changePage(data.pageNo + 1)">Next <ChevronRight :size="13" /></button></div>
      </div>
    </section>

    <ReconciliationHistoryDeleteModal
      v-if="deleteTarget"
      :item="deleteTarget"
      @cancel="deleteTarget = null"
      @deleted="handleDeleted"
    />
  </div>
</template>
