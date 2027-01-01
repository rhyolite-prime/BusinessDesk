<script setup lang="ts">
import { computed } from 'vue'
import { moneyText, type AnnualReportDocument } from '../features/reports/annual-report'

const props = defineProps<{ document: AnnualReportDocument }>()
const accent = computed(() => (/^#[0-9a-fA-F]{6}$/.test(props.document.accentColor) ? props.document.accentColor : '#176B53'))
const money = (value: bigint) => moneyText(value, props.document.decimals)
const columnLabels = computed(() => {
  const end = props.document.periodEnd
  return { current: end ? `Year to ${end}` : 'This year', prior: 'Prior year' }
})
const statements = computed(() => props.document.sections.filter(section => section.kind === 'statement' || section.kind === 'cash-flow'))
</script>

<template>
  <article class="annual-report mx-auto w-full max-w-[900px] bg-white text-slate-800 shadow-sm ring-1 ring-slate-200 dark:bg-[#15201e] dark:text-slate-100 dark:ring-slate-700">
    <header class="px-8 py-10 text-white" :style="{ backgroundColor: accent }">
      <p class="text-[11px] font-semibold uppercase tracking-[0.18em] opacity-90">{{ document.cover.kicker }}</p>
      <h1 class="mt-3 text-3xl font-semibold leading-tight">{{ document.companyName }}</h1>
      <p class="mt-2 text-lg opacity-95">{{ document.title }}</p>
      <div class="mt-5 h-px w-40 bg-white/70" />
      <p class="mt-4 text-sm opacity-95">{{ document.cover.tagline }}</p>
      <p class="text-xs opacity-90">{{ document.periodLabel }}</p>
    </header>

    <section class="px-8 py-6">
      <p v-if="document.cover.summary" class="text-sm leading-relaxed text-slate-600 dark:text-slate-300">{{ document.cover.summary }}</p>
      <dl v-if="document.cover.facts.length" class="mt-5 grid gap-4 sm:grid-cols-2">
        <div v-for="fact in document.cover.facts" :key="fact.label">
          <dt class="text-[10px] font-semibold uppercase tracking-wide text-slate-400">{{ fact.label }}</dt>
          <dd class="mt-1 text-sm">{{ fact.value }}</dd>
        </div>
      </dl>
      <p class="mt-5 text-[11px] text-slate-400">
        All amounts in {{ document.currencyCode }}, presented to {{ document.decimals }} decimal place{{ document.decimals === 1 ? '' : 's' }}.
      </p>
    </section>

    <section v-if="document.highlights.length" class="px-8 pb-6">
      <h2 class="text-lg font-semibold" :style="{ color: accent }">Performance highlights</h2>
      <div class="mt-3 grid gap-3 sm:grid-cols-3">
        <div v-for="highlight in document.highlights" :key="highlight.label" class="rounded-lg bg-slate-50 p-3 dark:bg-slate-900/50">
          <p class="text-[10px] uppercase tracking-wide text-slate-400">{{ highlight.label }}</p>
          <p class="mt-1 text-lg font-semibold" :style="{ color: accent }">{{ highlight.value }}</p>
          <p class="text-[10px] text-slate-400">Prior year {{ highlight.prior }}</p>
        </div>
      </div>
    </section>

    <section v-for="section in document.sections" :key="section.key" class="px-8 pb-8">
      <h2 class="text-lg font-semibold" :style="{ color: accent }">{{ section.title }}</h2>
      <p v-if="'subtitle' in section && section.subtitle" class="mb-2 text-xs text-slate-500 dark:text-slate-400">{{ section.subtitle }}</p>

      <template v-if="section.kind === 'narrative'">
        <p v-for="(paragraph, index) in section.paragraphs" :key="index" class="mt-3 text-justify text-sm leading-relaxed text-slate-700 dark:text-slate-300">{{ paragraph }}</p>
      </template>

      <template v-else-if="section.kind === 'statement' || section.kind === 'cash-flow'">
        <table class="mt-2 w-full text-sm">
          <thead>
            <tr class="border-b text-[10px] uppercase tracking-wide text-slate-400">
              <th class="py-1 text-left font-semibold" />
              <th class="py-1 text-right font-semibold">{{ columnLabels.current }}</th>
              <th class="py-1 text-right font-semibold">{{ columnLabels.prior }}</th>
            </tr>
          </thead>
          <tbody>
            <tr v-for="(row, index) in section.rows" :key="index" :class="row.style === 'total' ? 'border-t border-slate-300 dark:border-slate-600' : ''">
              <td
                class="py-1.5"
                :class="[
                  row.style === 'heading' ? 'text-[10px] font-semibold uppercase tracking-wide' : '',
                  row.style === 'subtotal' || row.style === 'total' ? 'font-semibold' : '',
                  row.style === 'total' ? 'underline decoration-slate-400/60 underline-offset-4' : '',
                ]"
                :style="{ paddingLeft: `${row.indent * 14}px`, color: row.style === 'heading' ? accent : undefined }"
              >
                {{ row.label }}
              </td>
              <td class="py-1.5 text-right tabular-nums" :class="row.style === 'subtotal' || row.style === 'total' ? 'font-semibold' : ''">{{ row.style === 'heading' ? '' : money(row.current) }}</td>
              <td class="py-1.5 text-right tabular-nums text-slate-500 dark:text-slate-400" :class="row.style === 'subtotal' || row.style === 'total' ? 'font-semibold' : ''">{{ row.style === 'heading' ? '' : money(row.prior) }}</td>
            </tr>
          </tbody>
        </table>
      </template>

      <template v-else-if="section.kind === 'table'">
        <table class="mt-2 w-full text-sm">
          <thead>
            <tr class="border-b text-[10px] uppercase tracking-wide text-slate-400">
              <th
                v-for="(column, index) in section.columns"
                :key="index"
                class="py-1 font-semibold"
                :class="[column.align === 'right' ? 'text-right' : 'text-left', column.bold ? 'text-slate-600 dark:text-slate-200' : '']"
              >
                {{ column.label }}
              </th>
            </tr>
          </thead>
          <tbody>
            <tr v-for="(row, rowIndex) in section.rows" :key="rowIndex" class="border-b border-slate-100 last:border-0 dark:border-slate-700/40">
              <td
                v-for="(cell, cellIndex) in row.cells"
                :key="cellIndex"
                class="py-1.5"
                :class="[
                  section.columns[cellIndex]?.align === 'right' ? 'text-right tabular-nums' : 'text-left',
                  cell.bold || section.columns[cellIndex]?.bold ? 'font-semibold' : '',
                ]"
              >
                {{ cell.text }}
              </td>
            </tr>
          </tbody>
        </table>
        <p v-if="section.footer" class="mt-2 text-[11px] leading-relaxed text-slate-500 dark:text-slate-400">{{ section.footer }}</p>
      </template>

      <template v-else-if="section.kind === 'notes'">
        <div v-for="note in section.notes" :key="note.number" class="mt-3">
          <h3 class="text-sm font-semibold">{{ note.number }}. {{ note.title }}</h3>
          <p v-for="(paragraph, index) in note.paragraphs" :key="index" class="mt-1.5 text-justify text-xs leading-relaxed text-slate-600 dark:text-slate-300">{{ paragraph }}</p>
        </div>
      </template>

      <template v-else>
        <p v-for="(paragraph, index) in section.paragraphs" :key="index" class="mt-2 text-sm leading-relaxed text-slate-700 dark:text-slate-300">{{ paragraph }}</p>
        <div class="mt-8 grid gap-6 sm:grid-cols-2">
          <div v-for="line in section.lines" :key="line.label">
            <div class="border-b border-slate-400 pb-1 text-xs text-slate-500">{{ line.value }}</div>
            <p class="mt-1 text-[11px] font-semibold uppercase tracking-wide text-slate-400">{{ line.label }}</p>
          </div>
        </div>
      </template>
    </section>

    <footer class="flex flex-wrap items-center justify-between gap-2 border-t border-slate-200 px-8 py-4 text-[10px] text-slate-400 dark:border-slate-700">
      <span>{{ document.classificationName }} · {{ document.templateName }} v{{ document.templateVersion }}</span>
      <span>Generated {{ document.generatedAt.slice(0, 10) }} · BusinessDesk</span>
    </footer>
  </article>
</template>
