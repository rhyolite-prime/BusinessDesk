<script setup lang="ts">
import { AlertCircle, ArrowLeft, Loader2, Printer, Trash2 } from '@lucide/vue'
import ReconciliationHistoryDeleteModal from '../../../../../components/reconciliation/ReconciliationHistoryDeleteModal.vue'
import ReconciliationResults from '../../../../../components/reconciliation/ReconciliationResults.vue'
import type { ReconciliationHistoryItem } from '../../../../../features/reconciliation/types'

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'Saved reconciliation activity' })

const route = useRoute()
const request = useRequestFetch()
const id = String(route.params.id || '')
const history = ref<ReconciliationHistoryItem | null>(null)
const loading = ref(true)
const error = ref('')
const showDelete = ref(false)

async function load() {
  loading.value = true
  error.value = ''
  try {
    history.value = await request<ReconciliationHistoryItem>(`/api/reconciliation/history/${encodeURIComponent(id)}`)
  } catch (cause: any) {
    error.value = cause?.data?.statusMessage || cause?.statusMessage || cause?.message || 'The saved reconciliation activity could not be loaded.'
  } finally {
    loading.value = false
  }
}

async function handleDeleted() {
  showDelete.value = false
  await navigateTo('/ledger/reconciliation/history')
}

onMounted(load)
</script>

<template>
  <div class="space-y-6">
    <header class="flex flex-col justify-between gap-4 sm:flex-row sm:items-end">
      <div>
        <NuxtLink to="/ledger/reconciliation/history" class="mb-4 inline-flex items-center gap-2 text-[11px] font-semibold text-slate-400 transition hover:text-brand-700 dark:hover:text-brand-300"><ArrowLeft :size="14" /> Reconciliation history</NuxtLink>
        <p class="text-[10px] font-bold uppercase tracking-[0.16em] text-brand-700 dark:text-brand-300">Saved activity</p>
        <h1 class="mt-2 text-2xl font-semibold tracking-tight text-slate-900 dark:text-white">{{ history?.name || 'Reconciliation activity' }}</h1>
        <p v-if="history" class="mt-2 text-xs text-slate-500 dark:text-slate-400">The saved differences and matched records from this reconciliation.</p>
      </div>
      <div v-if="history" class="flex w-fit flex-wrap gap-2">
        <button type="button" class="inline-flex h-10 items-center gap-2 rounded-lg border border-rose-200 bg-white px-4 text-[11px] font-semibold text-rose-600 shadow-sm transition hover:bg-rose-50 dark:border-rose-900/60 dark:bg-slate-900 dark:text-rose-300 dark:hover:bg-rose-950/30" @click="showDelete = true"><Trash2 :size="14" /> Delete activity</button>
        <NuxtLink :to="`/ledger/reconciliation/history/${id}/statement`" class="inline-flex h-10 w-fit items-center gap-2 rounded-lg bg-brand-700 px-4 text-[11px] font-semibold text-white shadow-sm hover:bg-brand-800"><Printer :size="14" /> View & print statement</NuxtLink>
      </div>
    </header>

    <div v-if="error" class="flex items-start gap-2 rounded-xl border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-800 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-200" role="alert"><AlertCircle :size="16" class="mt-0.5 shrink-0" /> {{ error }}<button type="button" class="ml-auto font-semibold" @click="load">Try again</button></div>
    <div v-else-if="loading" class="flex items-center justify-center gap-2 rounded-xl border border-slate-200 bg-white px-5 py-20 text-xs text-slate-500 dark:border-slate-800 dark:bg-slate-900/50"><Loader2 :size="18" class="animate-spin text-brand-600" /> Loading saved differences…</div>
    <ReconciliationResults
      v-else-if="history?.result"
      :result="history.result"
      :activity-name="history.name"
      :allow-save="false"
    />

    <ReconciliationHistoryDeleteModal
      v-if="showDelete && history"
      :item="history"
      @cancel="showDelete = false"
      @deleted="handleDeleted"
    />
  </div>
</template>
