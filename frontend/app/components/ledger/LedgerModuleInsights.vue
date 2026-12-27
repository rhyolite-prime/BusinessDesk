<script setup lang="ts">
import {
  Activity,
  AlertTriangle,
  ArrowRight,
  Banknote,
  BookOpenCheck,
  CalendarDays,
  CheckCircle2,
  CircleDollarSign,
  Clock3,
  FileCheck2,
  FileText,
  ShieldCheck,
  TrendingUp,
  Wallet,
  WalletCards,
} from '@lucide/vue'
import type { Component } from 'vue'
import type { EChartsOption } from 'echarts'
import type { ModuleInsights } from '../../features/ledger/types'

const props = defineProps<{
  insights: ModuleInsights
  currency: string
  period: string
}>()

const number = (value: number | string) =>
  new Intl.NumberFormat('en-GH', { maximumFractionDigits: 0 }).format(Number(value) || 0)
const money = (value: number | string, currency = props.currency) =>
  currency ? formatCurrency(value, currency) : `${formatDecimalAmount(value)} ${props.currency}`.trim()
const compact = (value: number | string) => formatCompact(Number(value) || 0)
const percent = (value: number) => `${new Intl.NumberFormat('en-GH', { maximumFractionDigits: 1 }).format(value)}%`
const monthLabel = (value: string) => {
  const date = new Date(`${value.slice(0, 10)}T00:00:00Z`)
  return Number.isNaN(date.getTime()) ? value : new Intl.DateTimeFormat('en-GH', { month: 'short', year: '2-digit', timeZone: 'UTC' }).format(date)
}
const statusLabel = (value: string) => value.replaceAll('_', ' ').replace(/\b\w/g, letter => letter.toUpperCase())
const escapeHtml = (value: unknown) => String(value ?? '').replace(/[&<>"']/g, character => ({
  '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;',
}[character] || character))

const tooltipStyle = {
  backgroundColor: '#14231f',
  borderWidth: 0,
  textStyle: { color: '#f8fafc', fontSize: 11 },
  confine: true,
} as const

const kpis = computed<Array<{ label: string; value: string; detail: string; icon: Component; tone: string }>>(() => {
  const { budget, vouchers, imprest, pettyCash, reconciliation } = props.insights
  const exceptions = reconciliation.unmatched + reconciliation.suggested
  const used = Number(budget.budget) > 0 ? Number(budget.actual) / Number(budget.budget) * 100 : null
  return [
    {
      label: 'Budget remaining', value: money(budget.variance),
      detail: used === null ? `${number(budget.scheduleCount)} approved schedules` : `${percent(used)} of revised budget used`,
      icon: CircleDollarSign, tone: 'bg-emerald-50 text-emerald-700 dark:bg-emerald-900/25 dark:text-emerald-300',
    },
    {
      label: 'Posted vouchers', value: money(vouchers.postedValue),
      detail: `${number(vouchers.postedCount)} posted · ${number(vouchers.count)} in period`,
      icon: FileCheck2, tone: 'bg-blue-50 text-blue-700 dark:bg-blue-900/25 dark:text-blue-300',
    },
    {
      label: 'Open imprests', value: number(imprest.openCount),
      detail: `${number(imprest.overdueCount)} overdue · ${imprest.byCurrency.length} currencies`,
      icon: WalletCards, tone: 'bg-amber-50 text-amber-700 dark:bg-amber-900/25 dark:text-amber-300',
    },
    {
      label: 'Petty cash spend', value: money(pettyCash.spend),
      detail: `${number(pettyCash.batchCount)} batches · ${number(pettyCash.postedBatchCount)} posted`,
      icon: Wallet, tone: 'bg-violet-50 text-violet-700 dark:bg-violet-900/25 dark:text-violet-300',
    },
    {
      label: 'Reconciliation exceptions', value: number(exceptions),
      detail: `${number(reconciliation.lines)} lines · ${number(reconciliation.matched)} matched`,
      icon: ShieldCheck, tone: exceptions ? 'bg-rose-50 text-rose-700 dark:bg-rose-900/25 dark:text-rose-300' : 'bg-emerald-50 text-emerald-700 dark:bg-emerald-900/25 dark:text-emerald-300',
    },
  ]
})

const monthlyRows = computed(() => props.insights.monthlyTrend.slice(-12))
const monthlyOption = computed<EChartsOption>(() => ({
  animationDuration: 450,
  tooltip: {
    ...tooltipStyle, trigger: 'axis',
    formatter: (items: any) => {
      const rows = Array.isArray(items) ? items : [items]
      return `<strong>${escapeHtml(rows[0]?.axisValue)}</strong><br/>${rows.map((item: any) => `${item.marker} ${escapeHtml(item.seriesName)}: ${money(item.value)}`).join('<br/>')}`
    },
  },
  grid: { left: 58, right: 18, top: 28, bottom: 34 },
  xAxis: {
    type: 'category', data: monthlyRows.value.map(row => monthLabel(row.month)),
    axisLine: { lineStyle: { color: '#e2e8f0' } }, axisTick: { show: false },
    axisLabel: { color: '#64748b', fontSize: 10 },
  },
  yAxis: {
    type: 'value', axisLabel: { color: '#64748b', fontSize: 10, formatter: (value: number) => compact(value) },
    splitLine: { lineStyle: { color: '#eef2f7' } },
  },
  series: [
    { name: 'Revenue', type: 'line', smooth: true, data: monthlyRows.value.map(row => Number(row.revenue)), lineStyle: { color: '#2563eb', width: 2.5 }, itemStyle: { color: '#2563eb' }, areaStyle: { color: 'rgba(37,99,235,0.08)' } },
    { name: 'Expenditure', type: 'bar', data: monthlyRows.value.map(row => Number(row.expenditure)), itemStyle: { color: '#8b5cf6', borderRadius: [4, 4, 0, 0] }, barMaxWidth: 22 },
    { name: 'Budget', type: 'line', smooth: true, data: monthlyRows.value.map(row => Number(row.budget)), lineStyle: { color: '#d97706', width: 2, type: 'dashed' }, itemStyle: { color: '#d97706' } },
  ],
}))

const budgetRows = computed(() => props.insights.budget.rows)
const budgetOption = computed<EChartsOption>(() => ({
  animationDuration: 450,
  tooltip: {
    ...tooltipStyle, trigger: 'axis', axisPointer: { type: 'shadow' },
    formatter: (items: any) => {
      const rows = Array.isArray(items) ? items : [items]
      return `<strong>${escapeHtml(rows[0]?.name)}</strong><br/>${rows.map((item: any) => `${item.marker} ${escapeHtml(item.seriesName)}: ${money(item.value)}`).join('<br/>')}`
    },
  },
  grid: { left: 8, right: 22, top: 28, bottom: 8, containLabel: true },
  xAxis: { type: 'value', axisLabel: { color: '#64748b', fontSize: 10, formatter: (value: number) => compact(value) }, splitLine: { lineStyle: { color: '#eef2f7' } } },
  yAxis: { type: 'category', inverse: true, data: budgetRows.value.map(row => row.accountName), axisLine: { show: false }, axisTick: { show: false }, axisLabel: { color: '#475569', fontSize: 10, width: 110, overflow: 'truncate' } },
  series: [
    { name: 'Budget', type: 'bar', data: budgetRows.value.map(row => Number(row.budget)), itemStyle: { color: '#cbd5e1', borderRadius: [0, 5, 5, 0] }, barMaxWidth: 12 },
    { name: 'Actual', type: 'bar', data: budgetRows.value.map(row => Number(row.actual)), itemStyle: { color: '#0b6e4f', borderRadius: [0, 5, 5, 0] }, barMaxWidth: 12 },
  ],
}))

const voucherSlices = computed(() => props.insights.vouchers.byType
  .map((row, index) => ({ name: row.label, value: row.count, itemStyle: { color: ['#2563eb', '#8b5cf6', '#0b6e4f'][index % 3] } }))
  .filter(row => row.value > 0))
const voucherOption = computed<EChartsOption>(() => ({
  animationDuration: 450,
  tooltip: { ...tooltipStyle, trigger: 'item', formatter: (params: any) => `${escapeHtml(params.name)}<br/><strong>${params.value}</strong> vouchers (${params.percent}%)` },
  series: [{
    type: 'pie', radius: ['62%', '88%'], center: ['50%', '50%'], padAngle: 2,
    label: { show: false }, labelLine: { show: false },
    itemStyle: { borderColor: '#fff', borderWidth: 2, borderRadius: 4 },
    data: voucherSlices.value.length ? voucherSlices.value : [{ name: 'No vouchers', value: 1, itemStyle: { color: '#e2e8f0' } }],
  }],
}))

const pettyRows = computed(() => props.insights.pettyCash.byAccount)
const pettyOption = computed<EChartsOption>(() => ({
  animationDuration: 450,
  tooltip: { ...tooltipStyle, trigger: 'axis', axisPointer: { type: 'shadow' }, formatter: (items: any) => {
    const item = Array.isArray(items) ? items[0] : items
    return `${escapeHtml(item?.name)}<br/><strong>${money(item?.value || 0)}</strong>`
  } },
  grid: { left: 8, right: 28, top: 8, bottom: 8, containLabel: true },
  xAxis: { type: 'value', show: false, max: Math.max(1, ...pettyRows.value.map(row => Number(row.amount))) * 1.2 },
  yAxis: { type: 'category', inverse: true, data: pettyRows.value.map(row => row.accountName), axisLine: { show: false }, axisTick: { show: false }, axisLabel: { color: '#475569', fontSize: 10, width: 115, overflow: 'truncate' } },
  series: [{ type: 'bar', data: pettyRows.value.map(row => ({ value: Number(row.amount), itemStyle: { color: '#7c3aed', borderRadius: [0, 6, 6, 0] } })), barWidth: 14, label: { show: true, position: 'right', color: '#64748b', fontSize: 10, formatter: (params: any) => compact(params.value) } }],
}))

const reconciliationSlices = computed(() => [
  { name: 'Matched', value: props.insights.reconciliation.matched, color: '#0b6e4f' },
  { name: 'Unmatched', value: props.insights.reconciliation.unmatched, color: '#e11d48' },
  { name: 'Suggested', value: props.insights.reconciliation.suggested, color: '#d97706' },
  { name: 'Ignored', value: props.insights.reconciliation.ignored, color: '#94a3b8' },
].filter(row => row.value > 0).map(row => ({ name: row.name, value: row.value, itemStyle: { color: row.color } })))
const reconciliationOption = computed<EChartsOption>(() => ({
  animationDuration: 450,
  tooltip: { ...tooltipStyle, trigger: 'item', formatter: (params: any) => `${escapeHtml(params.name)}<br/><strong>${params.value}</strong> lines (${params.percent}%)` },
  series: [{
    type: 'pie', radius: ['62%', '88%'], center: ['50%', '50%'], padAngle: 2,
    label: { show: false }, labelLine: { show: false },
    itemStyle: { borderColor: '#fff', borderWidth: 2, borderRadius: 4 },
    data: reconciliationSlices.value.length ? reconciliationSlices.value : [{ name: 'No statement lines', value: 1, itemStyle: { color: '#e2e8f0' } }],
  }],
}))

const imprestSlices = computed(() => {
  const overdue = Math.min(props.insights.imprest.overdueCount, props.insights.imprest.openCount)
  const current = Math.max(0, props.insights.imprest.openCount - overdue)
  return [
    { name: 'Current', value: current, itemStyle: { color: '#0b6e4f' } },
    { name: 'Overdue', value: overdue, itemStyle: { color: '#e11d48' } },
  ].filter(row => row.value > 0)
})
const imprestOption = computed<EChartsOption>(() => ({
  animationDuration: 450,
  tooltip: { ...tooltipStyle, trigger: 'item', formatter: (params: any) => `${escapeHtml(params.name)}<br/><strong>${params.value}</strong> imprests` },
  series: [{ type: 'pie', radius: ['62%', '88%'], center: ['50%', '50%'], label: { show: false }, labelLine: { show: false }, itemStyle: { borderColor: '#fff', borderWidth: 2 }, data: imprestSlices.value.length ? imprestSlices.value : [{ name: 'No open imprests', value: 1, itemStyle: { color: '#e2e8f0' } }] }],
}))

const moduleLabels: Record<string, string> = {
  journal: 'Journal', voucher: 'Voucher', budget: 'Budget', imprest: 'Imprest',
  petty_cash: 'Petty cash', reconciliation: 'Reconciliation',
}
const moduleIcons: Record<string, Component> = {
  journal: BookOpenCheck, voucher: FileText, budget: CircleDollarSign,
  imprest: WalletCards, petty_cash: Wallet, reconciliation: ShieldCheck,
}
const actionItems = computed(() => props.insights.approvalItems.slice(0, 7))
const reconciliationRate = computed(() => props.insights.reconciliation.lines
  ? props.insights.reconciliation.matched / props.insights.reconciliation.lines * 100 : null)
</script>

<template>
  <section class="space-y-4" aria-labelledby="module-insights-title">
    <header class="flex flex-wrap items-end justify-between gap-3 px-1">
      <div>
        <div class="flex items-center gap-2 text-[10px] font-bold uppercase tracking-[0.16em] text-brand-700 dark:text-brand-300"><Activity :size="14" /> Finance module pulse</div>
        <h2 id="module-insights-title" class="mt-1 text-lg font-bold tracking-tight text-slate-900 dark:text-white">One view across the books</h2>
        <p class="mt-1 text-xs text-slate-500 dark:text-slate-400">{{ period }} · posted values in {{ currency || 'the business base currency' }}</p>
      </div>
      <span class="rounded-full border border-slate-200 bg-white px-3 py-1.5 text-[10px] font-semibold text-slate-500 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-300">Live PostgreSQL aggregates</span>
    </header>

    <div class="grid grid-cols-1 gap-3 sm:grid-cols-2 xl:grid-cols-5" aria-label="Module indicators">
      <article v-for="card in kpis" :key="card.label" class="rounded-xl border border-slate-200/80 bg-white p-4 shadow-[0_1px_2px_rgba(15,23,42,0.04)] dark:border-slate-800 dark:bg-[#15201e]">
        <div class="flex items-center gap-3">
          <span class="flex h-9 w-9 shrink-0 items-center justify-center rounded-lg" :class="card.tone"><component :is="card.icon" :size="17" /></span>
          <p class="text-[10px] font-semibold uppercase tracking-[0.08em] text-slate-400">{{ card.label }}</p>
        </div>
        <p class="mt-2 break-words text-sm font-bold leading-5 tabular-nums text-slate-900 dark:text-white">{{ card.value }}</p>
        <p class="mt-1 text-[10px] leading-relaxed text-slate-500 dark:text-slate-400">{{ card.detail }}</p>
      </article>
    </div>

    <div class="grid grid-cols-1 gap-4 xl:grid-cols-[minmax(0,1.45fr)_minmax(310px,1fr)]">
      <article class="rounded-xl border border-slate-200/80 bg-white p-5 shadow-[0_1px_2px_rgba(15,23,42,0.04)] dark:border-slate-800 dark:bg-[#15201e]">
        <header class="flex items-start justify-between gap-3">
          <div><h3 class="text-sm font-semibold text-slate-900 dark:text-white">Monthly performance</h3><p class="mt-1 text-[11px] text-slate-400">Posted revenue and expenditure against revised expense budget</p></div>
          <TrendingUp :size="18" class="text-blue-600" />
        </header>
        <div class="mt-4 flex flex-wrap gap-x-4 gap-y-2 text-[10px] text-slate-500">
          <span class="inline-flex items-center gap-1.5"><span class="h-2 w-2 rounded-full bg-blue-600" /> Revenue</span>
          <span class="inline-flex items-center gap-1.5"><span class="h-2 w-2 rounded-full bg-violet-500" /> Expenditure</span>
          <span class="inline-flex items-center gap-1.5"><span class="h-2 w-2 rounded-full bg-amber-500" /> Budget</span>
        </div>
        <SharedEChart v-if="monthlyRows.length" class="mt-2" :option="monthlyOption" :height="245" :aria-label="`Monthly revenue, expenditure and budget chart for ${period}`" />
        <div v-else class="mt-4 flex h-[245px] items-center justify-center rounded-lg bg-slate-50 text-xs text-slate-400 dark:bg-slate-900/40">No monthly activity in this period.</div>
        <p v-if="insights.monthlyTrend.length > monthlyRows.length" class="mt-2 text-[10px] text-slate-400">Chart shows the latest {{ monthlyRows.length }} months; KPI cards use the full selected period.</p>
      </article>

      <article class="rounded-xl border border-slate-200/80 bg-white p-5 shadow-[0_1px_2px_rgba(15,23,42,0.04)] dark:border-slate-800 dark:bg-[#15201e]">
        <header class="flex items-start justify-between gap-3">
          <div><h3 class="text-sm font-semibold text-slate-900 dark:text-white">Action queue</h3><p class="mt-1 text-[11px] text-slate-400">{{ number(insights.approvalCount) }} pending records across modules</p></div>
          <span class="flex h-9 w-9 items-center justify-center rounded-lg bg-amber-50 text-amber-700 dark:bg-amber-900/25 dark:text-amber-300"><Clock3 :size="17" /></span>
        </header>
        <div v-if="actionItems.length" class="mt-4 divide-y divide-slate-100 dark:divide-slate-800">
          <NuxtLink v-for="item in actionItems" :key="`${item.module}-${item.id}`" :to="item.route" class="group flex items-start gap-3 py-3 first:pt-0 last:pb-0">
            <span class="mt-0.5 flex h-8 w-8 shrink-0 items-center justify-center rounded-lg bg-slate-50 text-slate-500 dark:bg-slate-800 dark:text-slate-300"><component :is="moduleIcons[item.module] || FileText" :size="15" /></span>
            <span class="min-w-0 flex-1"><span class="flex items-center gap-2"><span class="truncate text-xs font-semibold text-slate-800 dark:text-slate-100">{{ item.title || item.number }}</span><span class="shrink-0 rounded-full bg-amber-50 px-2 py-0.5 text-[9px] font-semibold text-amber-700 dark:bg-amber-900/25 dark:text-amber-300">{{ moduleLabels[item.module] || item.module }}</span></span><span class="mt-1 block truncate text-[10px] text-slate-400">{{ item.number }} · {{ formatDate(item.date) }} · {{ money(item.amount, item.currency || currency) }}</span></span>
            <ArrowRight :size="14" class="mt-1 shrink-0 text-slate-300 transition group-hover:text-brand-700" />
          </NuxtLink>
        </div>
        <div v-else class="mt-4 flex min-h-[210px] flex-col items-center justify-center rounded-xl bg-emerald-50/70 px-5 text-center dark:bg-emerald-900/15"><CheckCircle2 :size="28" class="text-emerald-600" /><p class="mt-3 text-xs font-semibold text-slate-800 dark:text-slate-100">No pending module actions</p><p class="mt-1 text-[10px] text-slate-500">Journals, vouchers, budgets, imprests, petty cash and reconciliation are clear for this scope.</p></div>
      </article>
    </div>

    <div class="grid grid-cols-1 gap-4 xl:grid-cols-2">
      <article class="rounded-xl border border-slate-200/80 bg-white p-5 shadow-[0_1px_2px_rgba(15,23,42,0.04)] dark:border-slate-800 dark:bg-[#15201e]">
        <header class="flex items-start justify-between gap-3"><div><h3 class="text-sm font-semibold text-slate-900 dark:text-white">Budget versus actual</h3><p class="mt-1 text-[11px] text-slate-400">Approved/closed revised budgets · largest expense accounts</p></div><NuxtLink to="/ledger/budgets" class="text-[11px] font-semibold text-brand-700 dark:text-brand-300">Open budgets</NuxtLink></header>
        <div class="mt-4 flex items-end justify-between gap-3"><div><p class="text-[10px] text-slate-400">Revised budget</p><p class="mt-1 text-sm font-bold tabular-nums text-slate-900 dark:text-white">{{ money(insights.budget.budget) }}</p></div><div class="text-right"><p class="text-[10px] text-slate-400">Posted actual</p><p class="mt-1 text-sm font-bold tabular-nums text-slate-900 dark:text-white">{{ money(insights.budget.actual) }}</p></div></div>
        <SharedEChart v-if="budgetRows.length" class="mt-3" :option="budgetOption" :height="205" aria-label="Budget versus actual expense by account" />
        <div v-else class="mt-3 flex h-[205px] items-center justify-center rounded-lg bg-slate-50 text-xs text-slate-400 dark:bg-slate-900/40">No approved budget or posted expense accounts in this scope.</div>
        <p class="mt-2 text-[10px] text-slate-400">{{ number(insights.budget.scheduleCount) }} schedules · variance {{ money(insights.budget.variance) }}</p>
      </article>

      <article class="rounded-xl border border-slate-200/80 bg-white p-5 shadow-[0_1px_2px_rgba(15,23,42,0.04)] dark:border-slate-800 dark:bg-[#15201e]">
        <header class="flex items-start justify-between gap-3"><div><h3 class="text-sm font-semibold text-slate-900 dark:text-white">Voucher activity</h3><p class="mt-1 text-[11px] text-slate-400">Counts by voucher type · value in {{ currency }}</p></div><NuxtLink to="/ledger/vouchers/history" class="text-[11px] font-semibold text-brand-700 dark:text-brand-300">Register</NuxtLink></header>
        <div class="mt-3 flex flex-col items-center gap-4 sm:flex-row">
          <div class="relative h-40 w-40 shrink-0"><SharedEChart class="absolute inset-0" :option="voucherOption" height="100%" aria-label="Voucher count by type" /><div class="pointer-events-none absolute inset-[30px] flex flex-col items-center justify-center rounded-full bg-white dark:bg-[#15201e]"><span class="text-2xl font-bold tabular-nums text-slate-900 dark:text-white">{{ number(insights.vouchers.count) }}</span><span class="text-[9px] uppercase tracking-wider text-slate-400">vouchers</span></div></div>
          <div class="w-full flex-1 space-y-2.5"><div v-for="(row, index) in insights.vouchers.byType" :key="row.type" class="flex items-center gap-2 text-[11px]"><span class="h-2.5 w-2.5 rounded-full" :style="{ backgroundColor: ['#2563eb', '#8b5cf6', '#0b6e4f'][index % 3] }" /><span class="flex-1 text-slate-500 dark:text-slate-400">{{ row.label }}</span><span class="font-semibold tabular-nums text-slate-700 dark:text-slate-200">{{ number(row.count) }}</span></div><p v-if="!insights.vouchers.byType.length" class="text-xs text-slate-400">No voucher activity in this period.</p></div>
        </div>
        <div class="mt-4 grid grid-cols-2 gap-3 border-t border-slate-100 pt-3 dark:border-slate-800"><div><p class="text-[10px] text-slate-400">Posted value</p><p class="mt-1 text-xs font-semibold tabular-nums text-slate-700 dark:text-slate-200">{{ money(insights.vouchers.postedValue) }}</p></div><div><p class="text-[10px] text-slate-400">Awaiting approval</p><p class="mt-1 text-xs font-semibold tabular-nums text-slate-700 dark:text-slate-200">{{ number(insights.vouchers.pendingApprovalCount) }}</p></div></div>
      </article>

      <article class="rounded-xl border border-slate-200/80 bg-white p-5 shadow-[0_1px_2px_rgba(15,23,42,0.04)] dark:border-slate-800 dark:bg-[#15201e]">
        <header class="flex items-start justify-between gap-3"><div><h3 class="text-sm font-semibold text-slate-900 dark:text-white">Petty cash spend</h3><p class="mt-1 text-[11px] text-slate-400">Posted expense lines by account · {{ currency }}</p></div><NuxtLink to="/ledger/petty-cash" class="text-[11px] font-semibold text-brand-700 dark:text-brand-300">Open register</NuxtLink></header>
        <SharedEChart v-if="pettyRows.length" class="mt-4" :option="pettyOption" :height="190" aria-label="Petty cash spend by expense account" />
        <div v-else class="mt-4 flex h-[190px] items-center justify-center rounded-lg bg-slate-50 text-xs text-slate-400 dark:bg-slate-900/40">No posted petty cash expense lines in this scope.</div>
        <div class="mt-3 flex flex-wrap gap-2 text-[10px] text-slate-500"><span class="rounded-full bg-slate-50 px-2.5 py-1 dark:bg-slate-800">{{ number(insights.pettyCash.batchCount) }} batches</span><span class="rounded-full bg-slate-50 px-2.5 py-1 dark:bg-slate-800">{{ number(insights.pettyCash.draftCount) }} drafts</span><span class="rounded-full bg-slate-50 px-2.5 py-1 dark:bg-slate-800">{{ number(insights.pettyCash.approvedCount) }} approved</span></div>
      </article>

      <article class="rounded-xl border border-slate-200/80 bg-white p-5 shadow-[0_1px_2px_rgba(15,23,42,0.04)] dark:border-slate-800 dark:bg-[#15201e]">
        <header class="flex items-start justify-between gap-3"><div><h3 class="text-sm font-semibold text-slate-900 dark:text-white">Bank reconciliation</h3><p class="mt-1 text-[11px] text-slate-400">Statement lines ending in the selected period</p></div><NuxtLink to="/ledger/reconciliation/history" class="text-[11px] font-semibold text-brand-700 dark:text-brand-300">History</NuxtLink></header>
        <div class="mt-3 flex flex-col items-center gap-4 sm:flex-row">
          <div class="relative h-40 w-40 shrink-0"><SharedEChart class="absolute inset-0" :option="reconciliationOption" height="100%" aria-label="Bank reconciliation match status" /><div class="pointer-events-none absolute inset-[30px] flex flex-col items-center justify-center rounded-full bg-white dark:bg-[#15201e]"><span class="text-xl font-bold tabular-nums text-slate-900 dark:text-white">{{ reconciliationRate === null ? '—' : percent(reconciliationRate) }}</span><span class="text-[9px] uppercase tracking-wider text-slate-400">matched</span></div></div>
          <div class="w-full flex-1 space-y-2 text-[11px]"><div v-for="row in [{ label: 'Matched', value: insights.reconciliation.matched, color: '#0b6e4f' }, { label: 'Unmatched', value: insights.reconciliation.unmatched, color: '#e11d48' }, { label: 'Suggested', value: insights.reconciliation.suggested, color: '#d97706' }, { label: 'Ignored', value: insights.reconciliation.ignored, color: '#94a3b8' }]" :key="row.label" class="flex items-center gap-2"><span class="h-2.5 w-2.5 rounded-full" :style="{ backgroundColor: row.color }" /><span class="flex-1 text-slate-500 dark:text-slate-400">{{ row.label }}</span><span class="font-semibold tabular-nums text-slate-700 dark:text-slate-200">{{ number(row.value) }}</span></div><p v-if="!insights.reconciliation.lines" class="text-xs text-slate-400">No bank statement lines in this period.</p></div>
        </div>
        <p v-if="insights.reconciliationHistory.latest" class="mt-3 rounded-lg bg-slate-50 px-3 py-2 text-[10px] text-slate-500 dark:bg-slate-900/40 dark:text-slate-400">Latest saved comparison: {{ insights.reconciliationHistory.latest.name }} · {{ number(insights.reconciliationHistory.latest.matched) }} matched · {{ number(insights.reconciliationHistory.differenceCount) }} differences across {{ number(insights.reconciliationHistory.count) }} activities.</p>
        <p class="mt-3 border-t border-slate-100 pt-3 text-[10px] text-slate-400 dark:border-slate-800">{{ number(insights.reconciliation.statements) }} statements · {{ number(insights.reconciliation.reconciled) }} reconciled · bank and saved comparison activity are separate.</p>
      </article>
    </div>

    <article class="rounded-xl border border-slate-200/80 bg-white p-5 shadow-[0_1px_2px_rgba(15,23,42,0.04)] dark:border-slate-800 dark:bg-[#15201e]">
      <header class="flex flex-wrap items-start justify-between gap-3"><div><h3 class="text-sm font-semibold text-slate-900 dark:text-white">Accountable imprest</h3><p class="mt-1 text-[11px] text-slate-400">Open posted advances through {{ period }} · native currency balances</p></div><NuxtLink to="/ledger/imprests" class="text-[11px] font-semibold text-brand-700 dark:text-brand-300">Open imprests</NuxtLink></header>
      <div class="mt-4 grid gap-5 lg:grid-cols-[180px_minmax(0,1fr)]">
        <div class="relative mx-auto h-40 w-40"><SharedEChart class="absolute inset-0" :option="imprestOption" height="100%" aria-label="Current and overdue accountable imprests" /><div class="pointer-events-none absolute inset-[30px] flex flex-col items-center justify-center rounded-full bg-white dark:bg-[#15201e]"><span class="text-2xl font-bold tabular-nums text-slate-900 dark:text-white">{{ number(insights.imprest.openCount) }}</span><span class="text-[9px] uppercase tracking-wider text-slate-400">open</span></div></div>
        <div>
          <div v-if="insights.imprest.byCurrency.length" class="flex flex-wrap gap-2"><span v-for="row in insights.imprest.byCurrency" :key="row.currency" class="rounded-lg border border-slate-200 px-3 py-2 text-[11px] dark:border-slate-700"><strong class="tabular-nums text-slate-800 dark:text-slate-100">{{ money(row.balance, row.currency) }}</strong><span class="ml-2 text-slate-400">{{ row.currency }} · {{ number(row.count) }}</span></span></div>
          <p v-else class="rounded-lg bg-slate-50 px-4 py-5 text-xs text-slate-400 dark:bg-slate-900/40">No open posted imprest balances in this scope.</p>
          <div v-if="insights.imprest.rows.length" class="mt-4 divide-y divide-slate-100 dark:divide-slate-800"><div v-for="row in insights.imprest.rows" :key="row.id" class="flex items-center gap-3 py-2.5"><span class="flex h-7 w-7 shrink-0 items-center justify-center rounded-lg" :class="row.daysOverdue ? 'bg-rose-50 text-rose-600 dark:bg-rose-900/25' : 'bg-slate-50 text-slate-500 dark:bg-slate-800'"><AlertTriangle v-if="row.daysOverdue" :size="13" /><CalendarDays v-else :size="13" /></span><div class="min-w-0 flex-1"><p class="truncate text-[11px] font-semibold text-slate-700 dark:text-slate-200">{{ row.employee }} · {{ row.number }}</p><p class="mt-0.5 truncate text-[10px] text-slate-400">{{ row.category || 'Accountable advance' }} · due {{ formatDate(row.expectedDate) }}</p></div><div class="text-right"><p class="text-[11px] font-semibold tabular-nums text-slate-700 dark:text-slate-200">{{ money(row.balance, row.currency) }}</p><p class="mt-0.5 text-[9px]" :class="row.daysOverdue ? 'text-rose-600' : 'text-slate-400'">{{ row.daysOverdue ? `${number(row.daysOverdue)} days overdue` : statusLabel(row.status) }}</p></div></div></div>
        </div>
      </div>
    </article>
  </section>
</template>
