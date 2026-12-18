<script setup lang="ts">
import { Database, FileSpreadsheet, Table2 } from '@lucide/vue'
import type { ReconciliationDataset } from '../../features/reconciliation/types'

defineProps<{
  dataset: ReconciliationDataset | null
  title: string
  emptyText: string
}>()

function display(value: string | undefined) {
  if (value === undefined || value === '') return '—'
  return value.length > 42 ? `${value.slice(0, 42)}…` : value
}
</script>

<template>
  <section class="overflow-hidden rounded-xl border border-slate-200 bg-white dark:border-slate-800 dark:bg-slate-900/50">
    <header class="flex items-center justify-between gap-3 border-b border-slate-100 px-3.5 py-3 dark:border-slate-800">
      <div class="flex min-w-0 items-center gap-2">
        <Table2 :size="14" class="shrink-0 text-slate-400" />
        <h3 class="truncate text-[11px] font-semibold text-slate-700 dark:text-slate-200">{{ title }}</h3>
      </div>
      <span v-if="dataset" class="shrink-0 rounded-full bg-slate-100 px-2 py-1 text-[9px] font-semibold text-slate-500 dark:bg-slate-800 dark:text-slate-400">
        First {{ dataset.records.length }} of {{ dataset.totalRows.toLocaleString() }}
      </span>
    </header>

    <div v-if="dataset && dataset.records.length" class="max-h-[292px] overflow-auto">
      <table class="w-full min-w-[480px] border-collapse text-left">
        <thead class="sticky top-0 z-10 bg-slate-50 dark:bg-slate-800/90">
          <tr>
            <th class="w-12 border-b border-slate-200 px-3 py-2 text-[9px] font-semibold uppercase tracking-wide text-slate-400 dark:border-slate-700">Row</th>
            <th
              v-for="header in dataset.headers"
              :key="header"
              class="max-w-[190px] truncate border-b border-slate-200 px-3 py-2 text-[9px] font-semibold uppercase tracking-wide text-slate-500 dark:border-slate-700 dark:text-slate-400"
              :title="header"
            >
              {{ header }}
            </th>
          </tr>
        </thead>
        <tbody>
          <tr v-for="record in dataset.records" :key="record.rowNumber" class="transition hover:bg-brand-50/40 dark:hover:bg-brand-950/20">
            <td class="border-b border-slate-100 px-3 py-2.5 text-[10px] tnum text-slate-400 dark:border-slate-800">{{ record.rowNumber }}</td>
            <td
              v-for="header in dataset.headers"
              :key="header"
              class="max-w-[190px] truncate border-b border-slate-100 px-3 py-2.5 text-[10px] text-slate-600 dark:border-slate-800 dark:text-slate-300"
              :title="record.values[header]"
            >
              {{ display(record.values[header]) }}
            </td>
          </tr>
        </tbody>
      </table>
    </div>

    <div v-else class="flex min-h-[116px] flex-col items-center justify-center px-5 py-6 text-center">
      <component :is="dataset?.kind === 'journal' ? Database : FileSpreadsheet" :size="19" class="text-slate-300 dark:text-slate-600" />
      <p class="mt-2 text-[10px] leading-4 text-slate-400">{{ emptyText }}</p>
    </div>
  </section>
</template>
