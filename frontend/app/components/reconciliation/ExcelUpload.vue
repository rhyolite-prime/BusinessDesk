<script setup lang="ts">
import { FileSpreadsheet, Loader2, UploadCloud, X } from '@lucide/vue'
import type { ReconciliationDataset } from '../../features/reconciliation/types'

const props = withDefaults(defineProps<{
  dataset: ReconciliationDataset | null
  label: string
  loading?: boolean
  disabled?: boolean
}>(), {
  loading: false,
  disabled: false,
})

const emit = defineEmits<{
  select: [file: File]
  clear: []
}>()

const input = ref<HTMLInputElement | null>(null)
const dragging = ref(false)

function choose(file?: File) {
  if (file && !props.disabled && !props.loading) emit('select', file)
}

function onDrop(event: DragEvent) {
  dragging.value = false
  choose(event.dataTransfer?.files?.[0])
}

function onInput(event: Event) {
  const target = event.target as HTMLInputElement
  choose(target.files?.[0])
  target.value = ''
}
</script>

<template>
  <div>
    <input
      ref="input"
      type="file"
      accept=".xlsx,.xlsm,application/vnd.openxmlformats-officedocument.spreadsheetml.sheet,application/vnd.ms-excel.sheet.macroEnabled.12"
      class="sr-only"
      :disabled="disabled || loading"
      @change="onInput"
    >

    <div
      v-if="!dataset"
      class="group relative flex min-h-[174px] cursor-pointer flex-col items-center justify-center rounded-xl border border-dashed px-5 py-6 text-center transition"
      :class="[
        dragging ? 'border-brand-500 bg-brand-50 dark:bg-brand-950/30' : 'border-slate-300 bg-slate-50/70 hover:border-brand-400 hover:bg-brand-50/60 dark:border-slate-700 dark:bg-slate-900/40 dark:hover:bg-brand-950/20',
        (disabled || loading) ? 'cursor-not-allowed opacity-60' : '',
      ]"
      role="button"
      tabindex="0"
      :aria-label="`Upload ${label}`"
      @click="!disabled && !loading && input?.click()"
      @keydown.enter.prevent="!disabled && !loading && input?.click()"
      @keydown.space.prevent="!disabled && !loading && input?.click()"
      @dragenter.prevent="dragging = true"
      @dragover.prevent="dragging = true"
      @dragleave.prevent="dragging = false"
      @drop.prevent="onDrop"
    >
      <span class="flex h-11 w-11 items-center justify-center rounded-xl bg-white text-brand-700 shadow-sm ring-1 ring-slate-200 transition group-hover:-translate-y-0.5 dark:bg-slate-800 dark:text-brand-300 dark:ring-slate-700">
        <Loader2 v-if="loading" :size="21" class="animate-spin" />
        <UploadCloud v-else :size="22" :stroke-width="1.7" />
      </span>
      <p class="mt-3 text-xs font-semibold text-slate-700 dark:text-slate-200">
        {{ loading ? 'Reading workbook…' : `Drop ${label} here` }}
      </p>
      <p class="mt-1 text-[10px] leading-4 text-slate-400">or click to browse · .xlsx / .xlsm · max 20 MB</p>
    </div>

    <div v-else class="rounded-xl border border-brand-200 bg-brand-50/60 p-3.5 dark:border-brand-900 dark:bg-brand-950/25">
      <div class="flex items-start gap-3">
        <span class="flex h-10 w-10 shrink-0 items-center justify-center rounded-lg bg-white text-emerald-700 shadow-sm ring-1 ring-emerald-100 dark:bg-slate-800 dark:text-emerald-300 dark:ring-emerald-900">
          <FileSpreadsheet :size="20" />
        </span>
        <div class="min-w-0 flex-1">
          <p class="truncate text-xs font-semibold text-slate-800 dark:text-slate-100" :title="dataset.fileName">{{ dataset.fileName }}</p>
          <p class="mt-1 truncate text-[10px] text-slate-500 dark:text-slate-400">
            {{ dataset.sheetName }} · {{ dataset.totalRows.toLocaleString() }} records
          </p>
          <p class="mt-1 text-[9px] font-medium uppercase tracking-wide text-emerald-700 dark:text-emerald-400">Ready to map</p>
        </div>
        <button
          type="button"
          class="rounded-lg p-1.5 text-slate-400 transition hover:bg-white hover:text-rose-600 dark:hover:bg-slate-800"
          aria-label="Remove workbook"
          title="Remove workbook"
          :disabled="disabled || loading"
          @click="emit('clear')"
        >
          <X :size="15" />
        </button>
      </div>
      <button
        type="button"
        class="mt-3 text-[10px] font-semibold text-brand-700 hover:text-brand-800 dark:text-brand-300"
        :disabled="disabled || loading"
        @click="input?.click()"
      >
        Replace workbook
      </button>
    </div>
  </div>
</template>
