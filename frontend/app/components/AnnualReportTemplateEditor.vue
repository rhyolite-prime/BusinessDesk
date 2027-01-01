<script setup lang="ts">
import { computed, reactive, ref, watch } from 'vue'
import { ChevronDown, ChevronUp, Plus, Trash2 } from '@lucide/vue'
import {
  ACCOUNT_CATEGORIES,
  METRIC_KEYS,
  type AnnualReportCashFlowLabels,
  type AnnualReportMetricKey,
  type AnnualReportTableCell,
  type AnnualReportTableSection,
  type AnnualReportTemplate,
  type AnnualReportTemplateSection,
  cloneAnnualReportTemplate,
} from '../features/reports/annual-report'

/**
 * Editor for an Annual Report & Financial Statements template.
 *
 * The host uses it to maintain the generic template of an industry
 * classification; a tenant uses the same editor to adjust the template - and
 * optionally save the result as a reusable custom template - before generating a
 * report. Statement line sources and keys stay read-only: they are the contract
 * that binds ledger amounts, so editing them is a host template change, not a
 * wording change.
 */
const props = withDefaults(
  defineProps<{
    modelValue: AnnualReportTemplate
    /** Shown above the editor (e.g. the industry classification name). */
    subject?: string
    readOnly?: boolean
  }>(),
  { subject: '', readOnly: false },
)
const emit = defineEmits<{ 'update:modelValue': [AnnualReportTemplate] }>()

function normalizeTemplate(template: AnnualReportTemplate): AnnualReportTemplate {
  const copy = cloneAnnualReportTemplate(template)
  copy.cover = copy.cover || { kicker: '', tagline: '', summary: '', facts: [] }
  copy.cover.facts = copy.cover.facts || []
  copy.performanceHighlights = copy.performanceHighlights || []
  copy.sections = Array.isArray(copy.sections) && copy.sections.length ? copy.sections : []
  return copy
}
const cashFlowLabelKeys: (keyof AnnualReportCashFlowLabels)[] = ['operating', 'investing', 'financing', 'netChange', 'opening', 'closing']
const draft = reactive<AnnualReportTemplate>(normalizeTemplate(props.modelValue))
const openSection = reactive<Record<string, boolean>>({})
// Echo detection: the parent stores exactly what this editor emitted, so the
// returned prop must not be copied back into the draft (that would re-emit and
// loop forever). A genuinely different template - host reset, another custom
// template - does not match and is copied in.
let lastEmitted = ''

watch(
  () => props.modelValue,
  (value) => {
    if (lastEmitted && JSON.stringify(value) === lastEmitted) return
    Object.assign(draft, normalizeTemplate(value))
  },
  { deep: true },
)
watch(
  draft,
  () => {
    if (props.readOnly) return
    const snapshot = cloneAnnualReportTemplate(draft)
    lastEmitted = JSON.stringify(snapshot)
    emit('update:modelValue', snapshot)
  },
  { deep: true },
)

const sectionTypes = [
  { value: 'narrative', label: 'Narrative section' },
  { value: 'statement', label: 'Statement' },
  { value: 'cash-flow', label: 'Statement of cash flows' },
  { value: 'notes', label: 'Notes' },
  { value: 'signature', label: 'Approval / signatures' },
  { value: 'table', label: 'Table (contents, movements, notes)' },
] as const

const metricOptions = computed(() => METRIC_KEYS.map((key) => ({ key, label: key })))
const categoryLabel = (key: string) => ACCOUNT_CATEGORIES.find((item) => item.key === key)?.label || key

function moveSection(index: number, direction: -1 | 1) {
  const target = index + direction
  if (target < 0 || target >= draft.sections.length) return
  const [section] = draft.sections.splice(index, 1)
  if (section) draft.sections.splice(target, 0, section)
}
function removeSection(index: number) {
  draft.sections.splice(index, 1)
}
const newSectionType = ref<AnnualReportTemplateSection['type']>('narrative')
/** A new section always starts at the smallest shape its type accepts. */
function emptySection(key: string, type: AnnualReportTemplateSection['type']): AnnualReportTemplateSection {
  if (type === 'table')
    return { key, type: 'table', title: 'New table', columns: [{ label: 'Line item' }, { label: 'This year' }], rows: [{ cells: [{ text: '' }, { text: '' }] }] }
  if (type === 'statement')
    return { key, type: 'statement', title: 'New statement', lines: [{ label: 'Total', source: 'metric', keys: ['totalEquity'], style: 'total' }] }
  if (type === 'cash-flow')
    return {
      key,
      type: 'cash-flow',
      title: 'Statement of cash flows',
      labels: {
        operating: 'Net cash from operating activities',
        investing: 'Net cash used in investing activities',
        financing: 'Net cash from financing activities',
        netChange: 'Net increase/(decrease) in cash',
        opening: 'Cash at the beginning of the year',
        closing: 'Cash at the end of the year',
      },
    }
  if (type === 'notes') return { key, type: 'notes', title: 'Notes', notes: [{ number: '1', title: 'New note', body: [''] }] }
  if (type === 'signature') return { key, type: 'signature', title: 'Approval', body: [''], lines: [{ label: 'Director', value: '_____________________________' }] }
  return { key, type: 'narrative', title: 'New section', body: [''] }
}
function addSection() {
  const key = `section-${draft.sections.length + 1}`
  draft.sections.push(emptySection(key, newSectionType.value))
  openSection[key] = true
}
function addParagraph(body: string[]) {
  body.push('')
}
function addNoteBody(body: string[]) {
  body.push('')
}
function addFact() {
  if (!draft.cover) draft.cover = { kicker: '', tagline: '', summary: '', facts: [] }
  if (!draft.cover.facts) draft.cover.facts = []
  draft.cover.facts.push({ label: 'Label', value: '{{period.label}}' })
}
function addHighlight() {
  if (!draft.performanceHighlights) draft.performanceHighlights = []
  draft.performanceHighlights.push({ label: 'New metric', metric: 'revenue', format: 'currency' })
}
function addNote() {
  const section = draft.sections.find((item) => item.type === 'notes')
  if (section && section.type === 'notes') {
    section.notes.push({ number: String(section.notes.length + 1), title: 'New note', body: [''] })
  }
}
function onCellMetricChange(cell: AnnualReportTableCell, value: string) {
  delete cell.metric
  delete cell.prior
  if (value) cell.metric = value as AnnualReportMetricKey
  else cell.text = cell.text || ''
  if (!cell.text && !cell.metric) cell.text = ''
}
function addTableRow(section: AnnualReportTableSection) {
  section.rows.push({ cells: section.columns.map(() => ({ text: '' })) })
}
function addTableColumn(section: AnnualReportTableSection) {
  if (section.columns.length >= 8) return
  section.columns.push({ label: `Column ${section.columns.length + 1}` })
  for (const row of section.rows) row.cells.push({ text: '' })
}
function addSignatureLine() {
  const section = draft.sections.find((item) => item.type === 'signature')
  if (section && section.type === 'signature') {
    if (!section.lines) section.lines = []
    section.lines.push({ label: 'Director', value: '_____________________________' })
  }
}
const typeLabel = (type: string) => sectionTypes.find((item) => item.value === type)?.label || type
const isOpen = (key: string) => openSection[key] !== false
function toggle(key: string) {
  openSection[key] = !isOpen(key)
}
</script>

<template>
  <div class="space-y-5">
    <section class="rounded-xl border border-slate-200 bg-white p-4 dark:border-slate-700 dark:bg-[#15201e]">
      <div class="flex flex-wrap items-center justify-between gap-2">
        <h3 class="text-sm font-semibold text-slate-800 dark:text-slate-100">Document</h3>
        <span v-if="subject" class="rounded-md bg-slate-100 px-2 py-1 text-[10px] font-medium text-slate-500 dark:bg-slate-800 dark:text-slate-400">{{ subject }}</span>
      </div>
      <div class="mt-3 grid gap-3 sm:grid-cols-2">
        <label class="block">
          <span class="mb-1 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Report title</span>
          <input v-model="draft.title" :disabled="readOnly" maxlength="160" class="h-9 w-full rounded-lg border border-slate-200 bg-white px-3 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
        </label>
        <label class="block">
          <span class="mb-1 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Subtitle</span>
          <input v-model="draft.subtitle" :disabled="readOnly" maxlength="200" class="h-9 w-full rounded-lg border border-slate-200 bg-white px-3 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
        </label>
        <label class="block">
          <span class="mb-1 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Cover kicker</span>
          <input v-model="draft.cover!.kicker" :disabled="readOnly" maxlength="120" class="h-9 w-full rounded-lg border border-slate-200 bg-white px-3 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
        </label>
        <label class="block">
          <span class="mb-1 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Cover tagline</span>
          <input v-model="draft.cover!.tagline" :disabled="readOnly" maxlength="160" class="h-9 w-full rounded-lg border border-slate-200 bg-white px-3 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
        </label>
        <label class="block sm:col-span-2">
          <span class="mb-1 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Cover summary</span>
          <textarea v-model="draft.cover!.summary" :disabled="readOnly" rows="3" maxlength="1200" class="w-full rounded-lg border border-slate-200 bg-white p-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
        </label>
        <label class="block">
          <span class="mb-1 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Accent colour</span>
          <div class="flex items-center gap-2">
            <input v-model="draft.accentColor" :disabled="readOnly" type="color" class="h-9 w-12 rounded border border-slate-200 bg-white dark:border-slate-700" />
            <input v-model="draft.accentColor" :disabled="readOnly" maxlength="7" class="h-9 w-28 rounded-lg border border-slate-200 bg-white px-3 font-mono text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
          </div>
        </label>
      </div>
      <p class="mt-3 rounded-lg bg-slate-50 p-2 text-[10px] leading-relaxed text-slate-500 dark:bg-slate-900/60 dark:text-slate-400">
        Placeholders bind live amounts and identity: <code v-pre class="font-mono">{{company.name}}</code>,
        <code v-pre class="font-mono">{{period.endLong}}</code>, <code v-pre class="font-mono">{{metrics.revenue}}</code>,
        <code v-pre class="font-mono">{{metrics.profitForYear.prior}}</code>.
      </p>
    </section>

    <section class="rounded-xl border border-slate-200 bg-white p-4 dark:border-slate-700 dark:bg-[#15201e]">
      <div class="flex items-center justify-between">
        <h3 class="text-sm font-semibold text-slate-800 dark:text-slate-100">Cover facts</h3>
        <button v-if="!readOnly" type="button" class="inline-flex items-center gap-1 text-[11px] font-semibold text-brand-700 dark:text-brand-300" @click="addFact"><Plus :size="12" /> Add fact</button>
      </div>
      <div class="mt-2 space-y-2">
        <div v-for="(fact, index) in draft.cover?.facts || []" :key="index" class="flex flex-wrap items-center gap-2">
          <input v-model="fact.label" :disabled="readOnly" maxlength="80" class="h-8 w-40 rounded border border-slate-200 px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
          <input v-model="fact.value" :disabled="readOnly" maxlength="300" class="h-8 flex-1 rounded border border-slate-200 px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
          <button v-if="!readOnly" type="button" aria-label="Remove fact" class="rounded p-1 text-slate-400 hover:text-rose-600" @click="draft.cover!.facts!.splice(index, 1)"><Trash2 :size="13" /></button>
        </div>
      </div>
    </section>

    <section class="rounded-xl border border-slate-200 bg-white p-4 dark:border-slate-700 dark:bg-[#15201e]">
      <div class="flex items-center justify-between">
        <h3 class="text-sm font-semibold text-slate-800 dark:text-slate-100">Performance highlights</h3>
        <button v-if="!readOnly" type="button" class="inline-flex items-center gap-1 text-[11px] font-semibold text-brand-700 dark:text-brand-300" @click="addHighlight"><Plus :size="12" /> Add metric</button>
      </div>
      <div class="mt-2 space-y-2">
        <div v-for="(highlight, index) in draft.performanceHighlights || []" :key="index" class="flex flex-wrap items-center gap-2">
          <input v-model="highlight.label" :disabled="readOnly" maxlength="80" class="h-8 w-44 rounded border border-slate-200 px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
          <select v-model="highlight.metric" :disabled="readOnly" class="h-8 rounded border border-slate-200 bg-white px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white">
            <option v-for="option in metricOptions" :key="option.key" :value="option.key">{{ option.label }}</option>
          </select>
          <select v-model="highlight.format" :disabled="readOnly" class="h-8 rounded border border-slate-200 bg-white px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white">
            <option value="currency">Currency</option>
            <option value="ratio">Ratio</option>
          </select>
          <button v-if="!readOnly" type="button" aria-label="Remove metric" class="rounded p-1 text-slate-400 hover:text-rose-600" @click="draft.performanceHighlights!.splice(index, 1)"><Trash2 :size="13" /></button>
        </div>
      </div>
    </section>

    <section class="space-y-3">
      <div class="flex items-center justify-between">
        <h3 class="text-sm font-semibold text-slate-800 dark:text-slate-100">Sections</h3>
        <div v-if="!readOnly" class="flex items-center gap-1">
          <select v-model="newSectionType" class="h-8 rounded-lg border border-slate-200 bg-white px-2 text-[11px] dark:border-slate-700 dark:bg-slate-900 dark:text-white">
            <option value="narrative">Narrative section</option>
            <option value="table">Table section</option>
            <option value="statement">Statement</option>
            <option value="cash-flow">Statement of cash flows</option>
            <option value="notes">Notes</option>
            <option value="signature">Approval / signatures</option>
          </select>
          <button type="button" class="inline-flex items-center gap-1 rounded-lg border border-slate-200 px-2.5 py-1 text-[11px] font-semibold text-slate-600 dark:border-slate-700 dark:text-slate-300" @click="addSection"><Plus :size="12" /> Add section</button>
        </div>
      </div>
      <article v-for="(section, index) in draft.sections" :key="section.key" class="rounded-xl border border-slate-200 bg-white dark:border-slate-700 dark:bg-[#15201e]">
        <header class="flex flex-wrap items-center justify-between gap-2 border-b border-slate-100 p-3 dark:border-slate-800">
          <button type="button" class="flex min-w-0 flex-1 items-center gap-2 text-left" @click="toggle(section.key)">
            <ChevronDown v-if="isOpen(section.key)" :size="14" class="text-slate-400" />
            <ChevronUp v-else :size="14" class="text-slate-400" />
            <span class="truncate text-xs font-semibold text-slate-800 dark:text-slate-100">{{ section.title || 'Untitled section' }}</span>
            <span class="rounded bg-slate-100 px-1.5 py-0.5 text-[9px] uppercase tracking-wide text-slate-500 dark:bg-slate-800 dark:text-slate-400">{{ typeLabel(section.type) }}</span>
          </button>
          <div v-if="!readOnly" class="flex items-center gap-1">
            <button type="button" aria-label="Move section up" :disabled="index === 0" class="rounded p-1 text-slate-400 hover:text-slate-700 disabled:opacity-30 dark:hover:text-white" @click="moveSection(index, -1)"><ChevronUp :size="13" /></button>
            <button type="button" aria-label="Move section down" :disabled="index === draft.sections.length - 1" class="rounded p-1 text-slate-400 hover:text-slate-700 disabled:opacity-30 dark:hover:text-white" @click="moveSection(index, 1)"><ChevronDown :size="13" /></button>
            <button type="button" aria-label="Remove section" class="rounded p-1 text-slate-400 hover:text-rose-600" @click="removeSection(index)"><Trash2 :size="13" /></button>
          </div>
        </header>
        <div v-show="isOpen(section.key)" class="space-y-2 p-3">
          <div class="grid gap-2 sm:grid-cols-2">
            <label class="block">
              <span class="mb-1 block text-[10px] font-semibold uppercase tracking-wide text-slate-500">Title</span>
              <input v-model="section.title" :disabled="readOnly" maxlength="200" class="h-8 w-full rounded border border-slate-200 px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
            </label>
            <label v-if="section.type !== 'notes'" class="block">
              <span class="mb-1 block text-[10px] font-semibold uppercase tracking-wide text-slate-500">Subtitle</span>
              <input v-model="section.subtitle" :disabled="readOnly" maxlength="200" class="h-8 w-full rounded border border-slate-200 px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
            </label>
          </div>

          <template v-if="section.type === 'narrative' || section.type === 'signature'">
            <div v-for="(_, paragraph) in section.body" :key="paragraph" class="flex items-start gap-2">
              <textarea v-model="section.body[paragraph]" :disabled="readOnly" rows="3" maxlength="4000" class="w-full rounded border border-slate-200 p-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
              <button v-if="!readOnly && section.body.length > 1" type="button" aria-label="Remove paragraph" class="mt-1 rounded p-1 text-slate-400 hover:text-rose-600" @click="section.body.splice(paragraph, 1)"><Trash2 :size="13" /></button>
            </div>
            <button v-if="!readOnly" type="button" class="text-[11px] font-semibold text-brand-700 dark:text-brand-300" @click="section.type === 'narrative' ? addParagraph(section.body) : section.body.push('')">+ Add paragraph</button>
            <div v-if="section.type === 'signature'" class="mt-2 space-y-2 border-t border-slate-100 pt-2 dark:border-slate-800">
              <div v-for="(line, lineIndex) in section.lines || []" :key="lineIndex" class="flex items-center gap-2">
                <input v-model="line.label" :disabled="readOnly" maxlength="80" class="h-8 w-40 rounded border border-slate-200 px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
                <input v-model="line.value" :disabled="readOnly" maxlength="200" class="h-8 flex-1 rounded border border-slate-200 px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
                <button v-if="!readOnly" type="button" aria-label="Remove signature line" class="rounded p-1 text-slate-400 hover:text-rose-600" @click="section.lines!.splice(lineIndex, 1)"><Trash2 :size="13" /></button>
              </div>
              <button v-if="!readOnly" type="button" class="text-[11px] font-semibold text-brand-700 dark:text-brand-300" @click="addSignatureLine">+ Add signature line</button>
            </div>
          </template>

          <template v-else-if="section.type === 'statement'">
            <p class="rounded bg-slate-50 px-2 py-1 text-[10px] text-slate-500 dark:bg-slate-900/60 dark:text-slate-400">
              Sources and keys bind ledger amounts and stay read-only here. Edit labels, indentation and emphasis.
            </p>
            <div v-for="(line, lineIndex) in section.lines" :key="lineIndex" class="grid gap-2 rounded border border-slate-100 p-2 dark:border-slate-800 sm:grid-cols-[1fr_120px_90px_auto] sm:items-center">
              <input v-model="line.label" :disabled="readOnly" maxlength="160" class="h-8 w-full rounded border border-slate-200 px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
              <select v-model="line.style" :disabled="readOnly" class="h-8 rounded border border-slate-200 bg-white px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white">
                <option value="normal">Normal</option>
                <option value="subtotal">Subtotal</option>
                <option value="total">Total</option>
                <option value="heading">Heading</option>
              </select>
              <select v-model.number="line.indent" :disabled="readOnly" class="h-8 rounded border border-slate-200 bg-white px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white">
                <option :value="0">No indent</option>
                <option :value="1">Indent 1</option>
                <option :value="2">Indent 2</option>
                <option :value="3">Indent 3</option>
              </select>
              <span class="truncate text-[10px] text-slate-400" :title="line.source === 'category' ? (line.keys || []).map(categoryLabel).join(', ') : (line.keys || []).join(', ')">
                {{ line.source }}<template v-if="line.keys && line.keys.length">: {{ line.keys.length === 1 ? line.keys[0] : `${line.keys.length} keys` }}</template>
              </span>
            </div>
          </template>

          <template v-else-if="section.type === 'cash-flow'">
            <div class="grid gap-2 sm:grid-cols-2">
              <label v-for="key in cashFlowLabelKeys" :key="key" class="block">
                <span class="mb-1 block text-[10px] font-semibold uppercase tracking-wide text-slate-500">{{ key }}</span>
                <input v-model="section.labels[key]" :disabled="readOnly" maxlength="160" class="h-8 w-full rounded border border-slate-200 px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
              </label>
            </div>
            <p class="text-[10px] text-slate-500 dark:text-slate-400">Derived from the declared account classifications: profit adjusted for depreciation and working capital, non-current assets as investing and borrowings plus capital as financing.</p>
          </template>

          <template v-else-if="section.type === 'table'">
            <div class="overflow-x-auto rounded border border-slate-100 dark:border-slate-800">
              <table class="w-full text-[11px]">
                <thead>
                  <tr class="bg-slate-50 dark:bg-slate-900/60">
                    <th v-for="(column, columnIndex) in section.columns" :key="columnIndex" class="p-1">
                      <input v-model="column.label" :disabled="readOnly" maxlength="80" class="h-7 w-full rounded border border-slate-200 px-1.5 dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
                      <select v-if="!readOnly" v-model="column.align" class="mt-1 h-6 w-full rounded border border-slate-200 px-1 text-[10px] dark:border-slate-700 dark:bg-slate-900 dark:text-white">
                        <option value="left">Left</option>
                        <option value="right">Right</option>
                      </select>
                      <button v-if="!readOnly" type="button" class="mt-1 text-[10px] text-slate-400 hover:text-rose-600" @click="section.columns.splice(columnIndex, 1); section.rows.forEach(row => row.cells.splice(columnIndex, 1))">Remove</button>
                    </th>
                    <th class="w-8" />
                  </tr>
                </thead>
                <tbody>
                  <tr v-for="(row, rowIndex) in section.rows" :key="rowIndex" class="border-t border-slate-100 dark:border-slate-800">
                    <td v-for="(cell, cellIndex) in row.cells" :key="cellIndex" class="p-1 align-top">
                      <input
                        :value="cell.metric ? '' : cell.text || ''"
                        :disabled="readOnly || !!cell.metric"
                        maxlength="300"
                        :placeholder="cell.metric ? `{{ metrics.${cell.metric} }}` : 'Text or {{placeholder}}'"
                        class="h-7 w-full rounded border border-slate-200 px-1.5 dark:border-slate-700 dark:bg-slate-900 dark:text-white"
                        @input="cell.metric ? undefined : (cell.text = ($event.target as HTMLInputElement).value)"
                      />
                      <select
                        v-if="!readOnly"
                        :value="cell.metric || ''"
                        class="mt-1 h-6 w-full rounded border border-slate-200 px-1 text-[10px] dark:border-slate-700 dark:bg-slate-900 dark:text-white"
                        @change="onCellMetricChange(cell, ($event.target as HTMLSelectElement).value)"
                      >
                        <option value="">Text</option>
                        <option v-for="metric in metricOptions" :key="metric.key" :value="metric.key">{{ metric.key }}</option>
                      </select>
                      <label v-if="cell.metric && !readOnly" class="mt-1 flex items-center gap-1 text-[10px] text-slate-500 dark:text-slate-400">
                        <input type="checkbox" :checked="!!cell.prior" @change="cell.prior = ($event.target as HTMLInputElement).checked" /> prior year
                      </label>
                    </td>
                    <td class="p-1 align-top">
                      <button v-if="!readOnly" type="button" aria-label="Remove row" class="rounded p-1 text-slate-400 hover:text-rose-600" @click="section.rows.splice(rowIndex, 1)"><Trash2 :size="13" /></button>
                    </td>
                  </tr>
                </tbody>
              </table>
            </div>
            <div v-if="!readOnly" class="mt-2 flex flex-wrap gap-3">
              <button type="button" class="text-[11px] font-semibold text-brand-700 dark:text-brand-300" @click="addTableRow(section)">+ Add row</button>
              <button type="button" class="text-[11px] font-semibold text-brand-700 dark:text-brand-300" @click="addTableColumn(section)">+ Add column</button>
            </div>
            <label class="mt-2 block text-[11px] text-slate-500 dark:text-slate-400">
              Footer
              <input v-model="section.footer" :disabled="readOnly" maxlength="600" class="mt-1 h-8 w-full rounded border border-slate-200 px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
            </label>
            <p class="text-[10px] text-slate-500 dark:text-slate-400">Each cell is either text (tokens allowed) or a ledger metric, so a table stays bound to posted balances.</p>
          </template>

          <template v-else-if="section.type === 'notes'">
            <div v-for="(note, noteIndex) in section.notes" :key="noteIndex" class="space-y-2 rounded border border-slate-100 p-2 dark:border-slate-800">
              <div class="flex items-center gap-2">
                <input v-model="note.number" :disabled="readOnly" maxlength="8" class="h-8 w-16 rounded border border-slate-200 px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
                <input v-model="note.title" :disabled="readOnly" maxlength="200" class="h-8 flex-1 rounded border border-slate-200 px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
                <button v-if="!readOnly" type="button" aria-label="Remove note" class="rounded p-1 text-slate-400 hover:text-rose-600" @click="section.notes.splice(noteIndex, 1)"><Trash2 :size="13" /></button>
              </div>
              <div v-for="(_, paragraph) in note.body" :key="paragraph" class="flex items-start gap-2">
                <textarea v-model="note.body[paragraph]" :disabled="readOnly" rows="2" maxlength="4000" class="w-full rounded border border-slate-200 p-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
                <button v-if="!readOnly" type="button" aria-label="Remove note paragraph" class="mt-1 rounded p-1 text-slate-400 hover:text-rose-600" @click="note.body.splice(paragraph, 1)"><Trash2 :size="13" /></button>
              </div>
              <button v-if="!readOnly" type="button" class="text-[11px] font-semibold text-brand-700 dark:text-brand-300" @click="addNoteBody(note.body)">+ Add paragraph</button>
            </div>
            <button v-if="!readOnly" type="button" class="text-[11px] font-semibold text-brand-700 dark:text-brand-300" @click="addNote">+ Add note</button>
          </template>
        </div>
      </article>
    </section>
  </div>
</template>
