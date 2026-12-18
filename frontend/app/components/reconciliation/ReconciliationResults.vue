<script setup lang="ts">
import { CheckCircle2, Copy, Download, FileJson, GitCompareArrows, Inbox, Link2 } from '@lucide/vue'
import type { ReconciliationRecordPayload, ReconciliationResult } from '../../features/reconciliation/types'

const props = defineProps<{ result: ReconciliationResult }>()
const tab = ref<'differences' | 'matches' | 'json'>('differences')
const copied = ref(false)

const summaryCards = computed(() => [
  { label: 'Matched records', value: props.result.summary.matched, tone: 'emerald', icon: Link2 },
  { label: 'Only in dataset A', value: props.result.summary.leftOnly, tone: 'amber', icon: Inbox },
  { label: 'Only in dataset B', value: props.result.summary.rightOnly, tone: 'rose', icon: Inbox },
  { label: 'Needs review', value: props.result.summary.ambiguous, tone: 'slate', icon: GitCompareArrows },
])

function recordText(record: ReconciliationRecordPayload | undefined) {
  if (!record) return '—'
  const { rowNumber, ...values } = record
  const first = Object.entries(values).find(([, value]) => value)?.[1]
  return `#${rowNumber}${first ? ` · ${first}` : ''}`
}

function differenceValues(record: ReconciliationRecordPayload | undefined) {
  if (!record) return []
  const { rowNumber: _rowNumber, ...values } = record
  return Object.entries(values).filter(([, value]) => value !== '').slice(0, 5)
}

async function copyJson() {
  await navigator.clipboard.writeText(JSON.stringify(props.result, null, 2))
  copied.value = true
  window.setTimeout(() => { copied.value = false }, 1800)
}

function downloadJson() {
  const blob = new Blob([JSON.stringify(props.result, null, 2)], { type: 'application/json' })
  const url = URL.createObjectURL(blob)
  const anchor = document.createElement('a')
  anchor.href = url
  anchor.download = `reconciliation-${props.result.jobId}.json`
  anchor.click()
  URL.revokeObjectURL(url)
}
</script>

<template>
  <div class="space-y-5">
    <section class="overflow-hidden rounded-2xl border border-emerald-200 bg-gradient-to-br from-emerald-50 via-white to-white shadow-sm dark:border-emerald-900 dark:from-emerald-950/30 dark:via-slate-900 dark:to-slate-900">
      <div class="flex flex-col justify-between gap-4 p-5 sm:flex-row sm:items-center sm:p-6">
        <div class="flex items-start gap-3">
          <span class="flex h-11 w-11 shrink-0 items-center justify-center rounded-xl bg-emerald-600 text-white shadow-sm">
            <CheckCircle2 :size="23" />
          </span>
          <div>
            <p class="text-[10px] font-bold uppercase tracking-[0.14em] text-emerald-700 dark:text-emerald-400">Reconciliation complete</p>
            <h2 class="mt-1 text-lg font-semibold tracking-tight text-slate-900 dark:text-white">Your differences are ready</h2>
            <p class="mt-1 text-[11px] text-slate-500 dark:text-slate-400">
              {{ result.summary.leftRecords.toLocaleString() }} records in A · {{ result.summary.rightRecords.toLocaleString() }} records in B · {{ result.pairs.length }} comparison {{ result.pairs.length === 1 ? 'rule' : 'rules' }}
            </p>
          </div>
        </div>
        <div class="flex flex-wrap gap-2">
          <button type="button" class="inline-flex h-9 items-center gap-2 rounded-lg border border-slate-200 bg-white px-3 text-[10px] font-semibold text-slate-600 shadow-sm transition hover:border-brand-300 hover:text-brand-700 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-300" @click="copyJson">
            <Copy :size="13" /> {{ copied ? 'Copied' : 'Copy JSON' }}
          </button>
          <button type="button" class="inline-flex h-9 items-center gap-2 rounded-lg bg-brand-700 px-3.5 text-[10px] font-semibold text-white shadow-sm transition hover:bg-brand-800" @click="downloadJson">
            <Download :size="13" /> Download JSON
          </button>
        </div>
      </div>
    </section>

    <section class="grid grid-cols-2 gap-3 lg:grid-cols-4" aria-label="Reconciliation summary">
      <article v-for="card in summaryCards" :key="card.label" class="rounded-xl border bg-white p-4 shadow-sm dark:bg-slate-900/50" :class="card.tone === 'emerald' ? 'border-emerald-200 dark:border-emerald-900' : card.tone === 'amber' ? 'border-amber-200 dark:border-amber-900' : card.tone === 'rose' ? 'border-rose-200 dark:border-rose-900' : 'border-slate-200 dark:border-slate-800'">
        <div class="flex items-center justify-between gap-2">
          <p class="text-[10px] font-medium text-slate-500 dark:text-slate-400">{{ card.label }}</p>
          <component :is="card.icon" :size="14" class="text-slate-400" />
        </div>
        <p class="mt-3 text-2xl font-semibold tracking-tight tnum" :class="card.tone === 'emerald' ? 'text-emerald-700 dark:text-emerald-300' : card.tone === 'amber' ? 'text-amber-700 dark:text-amber-300' : card.tone === 'rose' ? 'text-rose-700 dark:text-rose-300' : 'text-slate-700 dark:text-slate-200'">{{ card.value.toLocaleString() }}</p>
      </article>
    </section>

    <section class="overflow-hidden rounded-xl border border-slate-200 bg-white dark:border-slate-800 dark:bg-slate-900/50">
      <div class="flex flex-col justify-between gap-3 border-b border-slate-100 px-4 py-3 sm:flex-row sm:items-center dark:border-slate-800">
        <div class="flex gap-1 rounded-lg bg-slate-100 p-1 dark:bg-slate-800" role="tablist" aria-label="Reconciliation result views">
          <button v-for="item in ([{ id: 'differences', label: 'Differences' }, { id: 'matches', label: 'Matched' }, { id: 'json', label: 'JSON payload' }] as const)" :key="item.id" type="button" role="tab" :aria-selected="tab === item.id" class="rounded-md px-3 py-1.5 text-[10px] font-semibold transition" :class="tab === item.id ? 'bg-white text-brand-700 shadow-sm dark:bg-slate-700 dark:text-brand-300' : 'text-slate-500 hover:text-slate-700 dark:text-slate-400'" @click="tab = item.id">
            {{ item.label }}
          </button>
        </div>
        <p class="text-[10px] text-slate-400">{{ tab === 'differences' ? `${result.differences.length} difference rows` : tab === 'matches' ? `${result.matches.length} one-to-one matches` : 'Structured API response' }}</p>
      </div>

      <div v-if="tab === 'differences'" class="overflow-x-auto">
        <table v-if="result.differences.length" class="w-full min-w-[650px] text-left">
          <thead class="bg-slate-50 dark:bg-slate-800/70"><tr><th class="px-4 py-2.5 text-[9px] font-semibold uppercase tracking-wide text-slate-400">Type</th><th class="px-4 py-2.5 text-[9px] font-semibold uppercase tracking-wide text-slate-400">Dataset A</th><th class="px-4 py-2.5 text-[9px] font-semibold uppercase tracking-wide text-slate-400">Dataset B</th><th class="px-4 py-2.5 text-[9px] font-semibold uppercase tracking-wide text-slate-400">Why it needs attention</th></tr></thead>
          <tbody class="divide-y divide-slate-100 dark:divide-slate-800">
            <tr v-for="(difference, index) in result.differences" :key="index" class="align-top hover:bg-slate-50/70 dark:hover:bg-slate-800/30">
              <td class="px-4 py-3"><span class="inline-flex rounded-full px-2 py-1 text-[9px] font-semibold" :class="difference.type === 'left_only' ? 'bg-amber-50 text-amber-700 dark:bg-amber-950/40 dark:text-amber-300' : difference.type === 'right_only' ? 'bg-rose-50 text-rose-700 dark:bg-rose-950/40 dark:text-rose-300' : 'bg-slate-100 text-slate-600 dark:bg-slate-800 dark:text-slate-300'">{{ difference.type === 'left_only' ? 'Only in A' : difference.type === 'right_only' ? 'Only in B' : 'Ambiguous' }}</span></td>
              <td class="max-w-[220px] px-4 py-3"><p class="truncate text-[10px] font-medium text-slate-700 dark:text-slate-200">{{ recordText(difference.left) }}</p><p v-if="difference.left" class="mt-1 truncate text-[9px] text-slate-400">{{ differenceValues(difference.left).map(([, value]) => value).join(' · ') }}</p></td>
              <td class="max-w-[220px] px-4 py-3"><p class="truncate text-[10px] font-medium text-slate-700 dark:text-slate-200">{{ recordText(difference.right) }}</p><p v-if="difference.right" class="mt-1 truncate text-[9px] text-slate-400">{{ differenceValues(difference.right).map(([, value]) => value).join(' · ') }}</p></td>
              <td class="max-w-[280px] px-4 py-3 text-[10px] leading-4 text-slate-500 dark:text-slate-400">{{ difference.reason }}</td>
            </tr>
          </tbody>
        </table>
        <div v-else class="flex flex-col items-center px-5 py-12 text-center"><CheckCircle2 :size="25" class="text-emerald-500" /><p class="mt-3 text-xs font-semibold text-slate-700 dark:text-slate-200">No unmatched records</p><p class="mt-1 text-[10px] text-slate-400">Every record found a one-to-one match.</p></div>
      </div>

      <div v-else-if="tab === 'matches'" class="overflow-x-auto">
        <table v-if="result.matches.length" class="w-full min-w-[560px] text-left">
          <thead class="bg-slate-50 dark:bg-slate-800/70"><tr><th class="px-4 py-2.5 text-[9px] font-semibold uppercase tracking-wide text-slate-400">Dataset A row</th><th class="px-4 py-2.5 text-[9px] font-semibold uppercase tracking-wide text-slate-400">Dataset B row</th><th class="px-4 py-2.5 text-[9px] font-semibold uppercase tracking-wide text-slate-400">Match score</th></tr></thead>
          <tbody class="divide-y divide-slate-100 dark:divide-slate-800"><tr v-for="match in result.matches" :key="`${match.leftRow}-${match.rightRow}`"><td class="px-4 py-3 text-[10px] font-medium text-slate-700 dark:text-slate-200">Row {{ match.leftRow }}</td><td class="px-4 py-3 text-[10px] font-medium text-slate-700 dark:text-slate-200">Row {{ match.rightRow }}</td><td class="px-4 py-3"><span class="inline-flex items-center gap-1.5 rounded-full bg-emerald-50 px-2 py-1 text-[9px] font-semibold text-emerald-700 dark:bg-emerald-950/40 dark:text-emerald-300"><Link2 :size="11" />{{ match.score }}%</span></td></tr></tbody>
        </table>
        <div v-else class="px-5 py-10 text-center text-[11px] text-slate-400">No one-to-one matches were found.</div>
      </div>

      <div v-else class="relative bg-slate-950 p-4 dark:bg-black/30">
        <pre class="max-h-[480px] overflow-auto text-[10px] leading-5 text-emerald-100">{{ JSON.stringify(result, null, 2) }}</pre>
      </div>
      <p v-if="result.truncated" class="border-t border-amber-100 bg-amber-50 px-4 py-2 text-[10px] text-amber-800 dark:border-amber-900 dark:bg-amber-950/30 dark:text-amber-300">The payload was capped at 5,000 difference rows. Summary counts include every record.</p>
    </section>
  </div>
</template>
