<script setup lang="ts">
import { Pencil, Play, Plus, Trash2, X } from '@lucide/vue'

// Special earnings: named earnings with Excel-like formulas (for example
// {name: "13th Month", formula: "basic salary*2"}). Processing mirrors Process
// Pay — choose the earning and period, exempt by category, grade/notch or
// manual selection (every employee is included by default), preview the
// per-employee values, and apply. Applied rows flow into Process Pay for the
// period like the legacy MonthlyBonus rows flagged IsSpecialEarning.

type Row = Record<string, any>

interface Exemption {
  scope: 'category' | 'grade' | 'notch' | 'employee'
  referenceId: string
  referenceName?: string
}

const request = useRequestFetch()
const { businessId, ensureBusiness } = useActiveBusiness()
const apiBase = '/api/payroll-processing/special-earnings'

function withBusiness(url: string): string {
  const sep = url.includes('?') ? '&' : '?'
  return `${url}${sep}accountingUnitId=${encodeURIComponent(businessId.value)}`
}
function scopedRequest(url: string, options?: Record<string, any>) {
  return (request as any)(withBusiness(url), options)
}

const message = (e: unknown) =>
  (e as { data?: { statusMessage?: string }; message?: string })?.data
    ?.statusMessage ||
  (e as { message?: string })?.message ||
  'Request failed. Please retry.'

const formatMoney = (value: unknown) => {
  const n = Number(value)
  return Number.isFinite(n)
    ? n.toLocaleString('en-GH', { minimumFractionDigits: 2, maximumFractionDigits: 2 })
    : '—'
}

const months = ['January', 'February', 'March', 'April', 'May', 'June', 'July', 'August', 'September', 'October', 'November', 'December']
const years = (() => {
  const current = new Date().getFullYear()
  return [current - 1, current, current + 1]
})()

const rows = ref<Row[]>([])
const tokens = ref<Array<{ key: string; label: string; group: string; description: string; example: string }>>([])
const functions = ref<Array<{ name: string; signature: string; description: string }>>([])
const loading = ref(true)
const listError = ref('')
const notice = ref('')

const earningTypes = ref<Array<{ id: string; name: string }>>([])
const categories = ref<Array<{ id: string; label: string }>>([])
const grades = ref<Array<{ id: string; label: string; notches: Array<{ id: string; notch: string }> }>>([])
const employees = ref<Array<{ id: string; label: string }>>([])
const setupError = ref('')

function asList(data: any): Row[] {
  return Array.isArray(data) ? data : (data?.data as Row[]) || []
}

async function loadEmployees(unit: string) {
  const all: Array<{ id: string; label: string }> = []
  for (let page = 1; page <= 50; page++) {
    const data = (await request('/api/shared/employees/options', {
      query: { pageNo: page, pageSize: 100, query: '', accountingUnitId: unit },
    })) as Row
    const batch = (data?.data as Row[]) || []
    for (const item of batch)
      all.push({ id: String(item.id), label: `${item.name || ''} · ${item.employeeIdentifier || ''}`.trim() })
    if (!batch.length || all.length >= Number(data?.totalCount || all.length)) break
  }
  return all
}

async function loadSetup() {
  try {
    const [types, cats, gradeRes, emps] = await Promise.all([
      scopedRequest('/api/payroll/allowance-types').catch(() => ({ data: [] })),
      scopedRequest('/api/payroll/employee-categories').catch(() => ({ data: [] })),
      scopedRequest('/api/payroll/salary-grades').catch(() => []),
      loadEmployees(businessId.value).catch(() => [] as Array<{ id: string; label: string }>),
    ])
    earningTypes.value = asList(types).map((row) => ({ id: String(row.id), name: String(row.name || '') }))
    categories.value = asList(cats).map((row) => ({ id: String(row.id), label: String(row.name || '') }))
    grades.value = asList(gradeRes).map((row) => ({
      id: String(row.id),
      label: String(row.name || ''),
      notches: (row.salaryNotches || []).map((notch: Row) => ({ id: String(notch.id), notch: String(notch.notch || '') })),
    }))
    employees.value = emps
    setupError.value = earningTypes.value.length ? '' : 'Create an allowance (earning) type first — every special earning posts under one.'
  } catch (e) {
    setupError.value = message(e)
  }
}

async function loadList() {
  loading.value = true
  listError.value = ''
  try {
    const data = (await scopedRequest(apiBase)) as Row
    rows.value = asList(data)
    tokens.value = (data?.tokens as any[]) || tokens.value
    functions.value = (data?.functions as any[]) || functions.value
  } catch (e) {
    listError.value = message(e)
  } finally {
    loading.value = false
  }
}

onMounted(async () => {
  await ensureBusiness()
  await Promise.all([loadList(), loadSetup()])
})

watch(businessId, async (value, previous) => {
  if (value && value !== previous) {
    await Promise.all([loadList(), loadSetup()])
  }
})

// ---------------------------------------------------------------------------
// Definition editor
// ---------------------------------------------------------------------------

const showEditor = ref(false)
const saving = ref(false)
const editorError = ref('')
const draft = ref<Row>(blankDraft())
const exemptionsDraft = ref<Exemption[]>([])
const formulaInput = ref<HTMLTextAreaElement | null>(null)
const tokenSearch = ref('')

function blankDraft(): Row {
  return { id: '', name: '', description: '', formula: '', earningTypeId: '', taxable: true, ssf: false, pf: false, isActive: true }
}

const filteredTokens = computed(() => {
  const term = tokenSearch.value.trim().toLowerCase()
  const list = tokens.value
  if (!term) return list
  return list.filter((token) =>
    `${token.key} ${token.label} ${token.group} ${token.description}`.toLowerCase().includes(term),
  )
})

const tokenGroups = computed(() => {
  const groups: Record<string, typeof filteredTokens.value> = {}
  for (const token of filteredTokens.value) {
    groups[token.group] = groups[token.group] || []
    groups[token.group].push(token)
  }
  return groups
})

function openEditor(row?: Row) {
  editorError.value = ''
  draft.value = row
    ? {
        id: String(row.id),
        name: String(row.name || ''),
        description: String(row.description || ''),
        formula: String(row.formula || ''),
        earningTypeId: String(row.earningTypeId || ''),
        taxable: Boolean(row.taxable),
        ssf: Boolean(row.ssf),
        pf: Boolean(row.pf),
        isActive: Boolean(row.isActive),
      }
    : blankDraft()
  if (!row) draft.value.earningTypeId = earningTypes.value[0]?.id || ''
  exemptionsDraft.value = []
  tokenSearch.value = ''
  showEditor.value = true
}

function insertToken(key: string) {
  const input = formulaInput.value
  if (!input) {
    draft.value.formula = draft.value.formula ? `${draft.value.formula} ${key}` : key
    return
  }
  const start = input.selectionStart ?? draft.value.formula.length
  const end = input.selectionEnd ?? start
  const before = draft.value.formula.slice(0, start)
  const after = draft.value.formula.slice(end)
  const needsSpace = before.length > 0 && !/[\s(+-]$/.test(before)
  draft.value.formula = `${before}${needsSpace ? ' ' : ''}${key}${after}`
  nextTick(() => {
    input.focus()
    const position = start + (needsSpace ? 1 : 0) + key.length
    input.setSelectionRange(position, position)
  })
}

async function saveEditor() {
  if (saving.value) return
  editorError.value = ''
  saving.value = true
  try {
    const body = {
      name: draft.value.name,
      description: draft.value.description,
      formula: draft.value.formula,
      earningTypeId: draft.value.earningTypeId,
      taxable: draft.value.taxable,
      ssf: draft.value.ssf,
      pf: draft.value.pf,
      isActive: draft.value.isActive,
      exemptions: exemptionsDraft.value,
    }
    if (draft.value.id)
      await scopedRequest(`${apiBase}/${draft.value.id}`, { method: 'PUT', body })
    else
      await scopedRequest(apiBase, { method: 'POST', body })
    showEditor.value = false
    notice.value = draft.value.id ? 'Special earning updated.' : 'Special earning created.'
    await loadList()
  } catch (e) {
    editorError.value = message(e)
  } finally {
    saving.value = false
  }
}

const deleteTarget = ref<Row | null>(null)
const deleting = ref(false)

async function confirmDelete() {
  if (!deleteTarget.value || deleting.value) return
  deleting.value = true
  try {
    await scopedRequest(`${apiBase}/${deleteTarget.value.id}`, { method: 'DELETE' })
    notice.value = `${deleteTarget.value.name} deleted. Earnings already applied to a period are kept.`
    deleteTarget.value = null
    await loadList()
  } catch (e) {
    listError.value = message(e)
  } finally {
    deleting.value = false
  }
}

// ---------------------------------------------------------------------------
// Process wizard: period -> exemptions -> preview -> applied
// ---------------------------------------------------------------------------

const wizard = ref<{ open: boolean; step: number; earning: Row | null; month: number; year: number; exemptions: Exemption[]; busy: boolean; error: string; preview: Row | null; applied: Row | null }>({
  open: false,
  step: 1,
  earning: null,
  month: new Date().getMonth() + 1,
  year: new Date().getFullYear(),
  exemptions: [],
  busy: false,
  error: '',
  preview: null,
  applied: null,
})

function openWizard(row: Row) {
  wizard.value = {
    open: true,
    step: 1,
    earning: row,
    month: new Date().getMonth() + 1,
    year: new Date().getFullYear(),
    exemptions: [],
    busy: false,
    error: '',
    preview: null,
    applied: null,
  }
  // Seed the draft with the stored exemptions (edit-only; replaced on apply).
  loadEarningForWizard(String(row.id))
}

async function loadEarningForWizard(id: string) {
  try {
    const data = (await scopedRequest(`${apiBase}/${id}`)) as Row
    wizard.value.exemptions = ((data?.earning?.exemptions as Exemption[]) || []).map((row) => ({
      scope: row.scope,
      referenceId: row.referenceId,
      referenceName: row.referenceName,
    }))
  } catch {
    /* the wizard still works with all-inclusive defaults */
  }
}

async function runPreview() {
  const earning = wizard.value.earning
  if (!earning || wizard.value.busy) return
  wizard.value.busy = true
  wizard.value.error = ''
  try {
    const data = (await scopedRequest(`${apiBase}/${earning.id}/preview`, {
      method: 'POST',
      body: { month: wizard.value.month, year: wizard.value.year, exemptions: wizard.value.exemptions },
    })) as Row
    wizard.value.preview = data
    wizard.value.step = 3
  } catch (e) {
    wizard.value.error = message(e)
  } finally {
    wizard.value.busy = false
  }
}

async function applyEarning() {
  const earning = wizard.value.earning
  if (!earning || wizard.value.busy) return
  wizard.value.busy = true
  wizard.value.error = ''
  try {
    const data = (await scopedRequest(`${apiBase}/${earning.id}/process`, {
      method: 'POST',
      body: { month: wizard.value.month, year: wizard.value.year, exemptions: wizard.value.exemptions },
    })) as Row
    wizard.value.applied = data
    wizard.value.step = 4
    await loadList()
  } catch (e) {
    wizard.value.error = message(e)
  } finally {
    wizard.value.busy = false
  }
}

function toggleEmployee(employee: Row) {
  const id = String(employee.employeeId)
  const exemptions = wizard.value.exemptions
  const existing = exemptions.findIndex((row) => row.scope === 'employee' && row.referenceId === id)
  if (existing >= 0) {
    const next = [...exemptions]
    next.splice(existing, 1)
    wizard.value.exemptions = next
  } else {
    wizard.value.exemptions = [...exemptions, { scope: 'employee', referenceId: id, referenceName: String(employee.name || '') }]
  }
}

const isExempted = (employee: Row) =>
  !employee.included ||
  wizard.value.exemptions.some((row) => row.scope === 'employee' && row.referenceId === String(employee.employeeId))

const previewEmployees = computed(() => {
  const list = (wizard.value.preview?.employees as Row[]) || []
  return list.map((employee): Row => ({
    ...employee,
    effectiveIncluded: employee.included && !wizard.value.exemptions.some((row) => row.scope === 'employee' && row.referenceId === String(employee.employeeId)),
  }))
})

const previewTotals = computed(() => {
  const included = previewEmployees.value.filter((row) => row.effectiveIncluded)
  const amount = included.reduce((sum, row) => sum + (Number(row.amount) || 0), 0)
  const taxable = included.filter((row) => wizard.value.earning?.taxable).reduce((sum, row) => sum + (Number(row.amount) || 0), 0)
  return {
    included: included.length,
    exempted: previewEmployees.value.length - included.length,
    amount,
    taxable,
    nonTaxable: amount - taxable,
  }
})

const periodLabel = computed(() => `${months[wizard.value.month - 1] || wizard.value.month} ${wizard.value.year}`)
</script>

<template>
  <div class="space-y-6">
    <section class="flex flex-col justify-between gap-4 sm:flex-row sm:items-end">
      <div>
        <div class="mb-2 text-xs font-medium text-slate-400">Payroll <span class="mx-1 text-slate-300">/</span> Process pay</div>
        <h1 class="text-[26px] font-semibold tracking-tight text-slate-900 dark:text-white sm:text-[30px]">Special earnings</h1>
        <p class="mt-1.5 max-w-2xl text-sm text-slate-500 dark:text-slate-400">Named earnings with Excel-like formulas — for example a 13th month of <code class="rounded bg-slate-100 px-1 text-[11px] dark:bg-slate-800">basic salary*2</code>. Process one for a period and every included employee's value flows into Process Pay for that month, ready to calculate and post.</p>
      </div>
      <button type="button" :disabled="loading" class="inline-flex h-10 items-center justify-center gap-2 rounded-lg bg-brand-700 px-4 text-xs font-semibold text-white shadow-sm shadow-brand-900/15 hover:bg-brand-800" @click="openEditor()"><Plus :size="15" /> New special earning</button>
    </section>

    <p v-if="loading" role="status" class="text-sm text-slate-400">Loading special earnings…</p>
    <p v-if="listError" role="alert" class="rounded-lg bg-rose-50 p-3 text-xs text-rose-700 dark:bg-rose-950/40 dark:text-rose-200">{{ listError }}</p>
    <p v-if="notice" role="status" class="rounded-lg bg-emerald-50 p-3 text-xs text-emerald-700 dark:bg-emerald-950/40 dark:text-emerald-200">{{ notice }}</p>
    <p v-if="setupError" role="alert" class="rounded-lg bg-amber-50 p-3 text-xs text-amber-800 dark:bg-amber-950/40 dark:text-amber-200">{{ setupError }}</p>

    <section v-if="!loading && rows.length" class="grid gap-4 md:grid-cols-2 xl:grid-cols-3">
      <article v-for="row in rows" :key="row.id" class="flex flex-col rounded-xl border border-slate-200/80 bg-white p-5 shadow-[0_1px_2px_rgba(15,23,42,0.03)] dark:border-slate-800 dark:bg-[#15201e]">
        <div class="flex items-start justify-between gap-2">
          <div>
            <h2 class="text-sm font-semibold text-slate-900 dark:text-white">{{ row.name }}</h2>
            <p class="mt-0.5 text-[11px] text-slate-500 dark:text-slate-400">{{ row.earningTypeName || 'Earning type' }} · {{ row.taxable ? 'Taxable' : 'Non-taxable' }}<template v-if="row.ssf"> · SSF</template><template v-if="row.pf"> · PF</template></p>
          </div>
          <span :class="['rounded-full px-2 py-1 text-[10px] font-semibold', row.isActive ? 'bg-emerald-50 text-emerald-700 dark:bg-emerald-900/30 dark:text-emerald-300' : 'bg-slate-100 text-slate-500 dark:bg-slate-800 dark:text-slate-400']">{{ row.isActive ? 'Active' : 'Inactive' }}</span>
        </div>
        <code class="mt-3 block whitespace-pre-wrap rounded-lg bg-slate-50 px-3 py-2 font-mono text-[11px] text-slate-700 dark:bg-slate-900 dark:text-slate-200">{{ row.formula }}</code>
        <p class="mt-2 text-[11px] text-slate-500 dark:text-slate-400">
          <template v-if="row.lastProcessed?.at">Last processed {{ months[(row.lastProcessed.month || 1) - 1] }} {{ row.lastProcessed.year }} · </template>{{ row.exemptionCount ? `${row.exemptionCount} exemption${row.exemptionCount === 1 ? '' : 's'}` : 'All employees included' }}
        </p>
        <div class="mt-4 flex items-center gap-2 border-t border-slate-100 pt-3 dark:border-slate-800">
          <button type="button" class="inline-flex h-8 items-center gap-1.5 rounded-lg bg-brand-700 px-3 text-[11px] font-semibold text-white hover:bg-brand-800" @click="openWizard(row)"><Play :size="12" /> Process</button>
          <button type="button" class="inline-flex h-8 items-center gap-1.5 rounded-lg border border-slate-200 px-3 text-[11px] font-semibold text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800" @click="openEditor(row)"><Pencil :size="12" /> Edit</button>
          <button type="button" class="ml-auto inline-flex h-8 items-center gap-1.5 rounded-lg border border-rose-200 px-3 text-[11px] font-semibold text-rose-600 hover:bg-rose-50 dark:border-rose-900/60 dark:hover:bg-rose-950/40" @click="deleteTarget = row"><Trash2 :size="12" /> Delete</button>
        </div>
      </article>
    </section>

    <section v-if="!loading && !rows.length && !listError" class="rounded-xl border border-dashed border-slate-300 bg-white p-10 text-center dark:border-slate-700 dark:bg-[#15201e]">
      <h2 class="text-sm font-semibold text-slate-800 dark:text-slate-100">No special earnings yet</h2>
      <p class="mx-auto mt-2 max-w-md text-xs text-slate-500 dark:text-slate-400">Create one with a name and a formula — the suggestive token search lists every variable the formula can use, from <code class="rounded bg-slate-100 px-1 dark:bg-slate-800">basic salary</code> to <code class="rounded bg-slate-100 px-1 dark:bg-slate-800">overtime amount</code>.</p>
      <button type="button" class="mt-4 inline-flex h-9 items-center gap-2 rounded-lg bg-brand-700 px-4 text-xs font-semibold text-white hover:bg-brand-800" @click="openEditor()"><Plus :size="14" /> New special earning</button>
    </section>

    <!-- Definition editor -->
    <div v-if="showEditor" class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/50 p-3 backdrop-blur-[2px] sm:p-5" role="presentation" @click.self="!saving && (showEditor = false)">
      <section role="dialog" aria-modal="true" aria-labelledby="special-earning-editor-title" class="flex h-[calc(100dvh-3rem)] max-h-[900px] w-full max-w-[1080px] flex-col overflow-hidden rounded-2xl border border-slate-200 bg-white shadow-2xl dark:border-slate-700 dark:bg-[#172321]">
        <header class="flex shrink-0 items-start justify-between gap-4 border-b border-slate-100 px-5 py-4 dark:border-slate-800 sm:px-6">
          <div>
            <h2 id="special-earning-editor-title" class="text-lg font-semibold text-slate-900 dark:text-white">{{ draft.id ? 'Edit special earning' : 'New special earning' }}</h2>
            <p class="mt-1 text-xs text-slate-500">Build the formula with the searchable variables on the right — click a token to insert it at the cursor.</p>
          </div>
          <button type="button" :disabled="saving" class="rounded-lg p-2 text-slate-400 hover:bg-slate-100 dark:hover:bg-slate-800" aria-label="Close dialog" @click="showEditor = false"><X :size="17" /></button>
        </header>
        <form class="flex min-h-0 flex-1 flex-col overflow-hidden" @submit.prevent="saveEditor">
          <div class="grid min-h-0 flex-1 grid-cols-1 overflow-hidden lg:grid-cols-[1fr_320px]">
            <div class="min-h-0 space-y-4 overflow-y-auto overscroll-contain p-4 sm:p-6">
              <div class="grid gap-3 sm:grid-cols-2">
                <label class="text-xs font-semibold text-slate-600 dark:text-slate-300">Name
                  <input v-model="draft.name" type="text" required maxlength="160" placeholder="13th Month" class="mt-1.5 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-sm dark:border-slate-700" />
                </label>
                <label class="text-xs font-semibold text-slate-600 dark:text-slate-300">Earning type
                  <select v-model="draft.earningTypeId" required class="mt-1.5 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-sm dark:border-slate-700">
                    <option value="" disabled>Select an earning type</option>
                    <option v-for="type in earningTypes" :key="type.id" :value="type.id">{{ type.name }}</option>
                  </select>
                </label>
              </div>
              <label class="block text-xs font-semibold text-slate-600 dark:text-slate-300">Description <span class="font-normal text-slate-400">(optional)</span>
                <input v-model="draft.description" type="text" maxlength="500" placeholder="Annual 13th month salary bonus" class="mt-1.5 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-sm dark:border-slate-700" />
              </label>
              <div>
                <label class="block text-xs font-semibold text-slate-600 dark:text-slate-300">Formula</label>
                <textarea ref="formulaInput" v-model="draft.formula" rows="4" required maxlength="2000" placeholder="basic salary*2" class="mt-1.5 block w-full rounded-lg border border-slate-200 bg-slate-50 px-3 py-2 font-mono text-sm text-slate-800 focus:border-brand-600 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-100" />
                <div class="mt-2 flex flex-wrap items-center gap-x-4 gap-y-1 text-[11px] text-slate-500 dark:text-slate-400">
                  <label class="inline-flex items-center gap-1.5 font-semibold text-slate-600 dark:text-slate-300"><input v-model="draft.taxable" type="checkbox" class="h-3.5 w-3.5 rounded" /> Taxable</label>
                  <label class="inline-flex items-center gap-1.5 font-semibold text-slate-600 dark:text-slate-300"><input v-model="draft.ssf" type="checkbox" class="h-3.5 w-3.5 rounded" /> SSNIT</label>
                  <label class="inline-flex items-center gap-1.5 font-semibold text-slate-600 dark:text-slate-300"><input v-model="draft.pf" type="checkbox" class="h-3.5 w-3.5 rounded" /> Provident fund</label>
                  <label class="inline-flex items-center gap-1.5 font-semibold text-slate-600 dark:text-slate-300"><input v-model="draft.isActive" type="checkbox" class="h-3.5 w-3.5 rounded" /> Active</label>
                </div>
              </div>
              <fieldset class="rounded-xl border border-slate-200/80 p-4 dark:border-slate-800">
                <legend class="px-1 text-xs font-semibold text-slate-800 dark:text-slate-100">Exemptions</legend>
                <PayrollSpecialEarningExemptions v-model="exemptionsDraft" :categories="categories" :grades="grades" :employees="employees" :disabled="saving" />
              </fieldset>
              <p v-if="editorError" role="alert" class="rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-xs text-rose-700 dark:border-rose-900/60 dark:bg-rose-950/30 dark:text-rose-200">{{ editorError }}</p>
            </div>
            <aside class="flex min-h-0 flex-col border-t border-slate-100 bg-slate-50/60 dark:border-slate-800 dark:bg-slate-900/40 lg:border-l lg:border-t-0">
              <div class="shrink-0 border-b border-slate-100 p-4 dark:border-slate-800">
                <h3 class="text-xs font-semibold text-slate-800 dark:text-slate-100">Variables &amp; functions</h3>
                <input v-model="tokenSearch" type="search" placeholder="Search tokens…" class="mt-2 h-9 w-full rounded-lg border border-slate-200 bg-white px-3 text-xs dark:border-slate-700 dark:bg-[#15201e]" />
              </div>
              <div class="min-h-0 flex-1 overflow-y-auto p-4">
                <div v-for="(group, name) in tokenGroups" :key="name" class="mb-4">
                  <p class="mb-1.5 text-[10px] font-semibold uppercase tracking-wide text-slate-400">{{ name }}</p>
                  <button v-for="token in group" :key="token.key" type="button" class="mb-1.5 block w-full rounded-lg border border-slate-200 bg-white px-3 py-2 text-left hover:border-brand-600 dark:border-slate-700 dark:bg-[#15201e]" @click="insertToken(token.key)">
                    <span class="block font-mono text-[11px] font-semibold text-slate-800 dark:text-slate-100">{{ token.key }}</span>
                    <span class="mt-0.5 block text-[10px] leading-snug text-slate-500 dark:text-slate-400">{{ token.description }}</span>
                  </button>
                </div>
                <div>
                  <p class="mb-1.5 text-[10px] font-semibold uppercase tracking-wide text-slate-400">Functions</p>
                  <div v-for="fn in functions" :key="fn.name" class="mb-1.5 rounded-lg border border-slate-200 bg-white px-3 py-2 dark:border-slate-700 dark:bg-[#15201e]">
                    <span class="block font-mono text-[11px] font-semibold text-slate-800 dark:text-slate-100">{{ fn.signature }}</span>
                    <span class="mt-0.5 block text-[10px] leading-snug text-slate-500 dark:text-slate-400">{{ fn.description }}</span>
                  </div>
                </div>
              </div>
            </aside>
          </div>
          <footer class="flex shrink-0 items-center justify-end gap-2 border-t border-slate-100 px-5 py-3 dark:border-slate-800 sm:px-6">
            <button type="button" :disabled="saving" class="h-9 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800" @click="showEditor = false">Cancel</button>
            <button type="submit" :disabled="saving" class="inline-flex h-9 items-center gap-1.5 rounded-lg bg-brand-700 px-3 text-xs font-semibold text-white hover:bg-brand-800">{{ saving ? 'Saving…' : 'Save earning' }}</button>
          </footer>
        </form>
      </section>
    </div>

    <!-- Process wizard -->
    <div v-if="wizard.open && wizard.earning" class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/50 p-3 backdrop-blur-[2px] sm:p-5" role="presentation" @click.self="!wizard.busy && (wizard.open = false)">
      <section role="dialog" aria-modal="true" aria-labelledby="special-earning-wizard-title" class="flex h-[calc(100dvh-3rem)] max-h-[900px] w-full max-w-[1080px] flex-col overflow-hidden rounded-2xl border border-slate-200 bg-white shadow-2xl dark:border-slate-700 dark:bg-[#172321]">
        <header class="flex shrink-0 items-start justify-between gap-4 border-b border-slate-100 px-5 py-4 dark:border-slate-800 sm:px-6">
          <div>
            <h2 id="special-earning-wizard-title" class="text-lg font-semibold text-slate-900 dark:text-white">Process {{ wizard.earning.name }}</h2>
            <p class="mt-1 text-xs text-slate-500">Step {{ wizard.step }} of 4 — {{ ['Choose the period', 'Exemptions', 'Preview the values', 'Applied'][wizard.step - 1] }}</p>
          </div>
          <button type="button" :disabled="wizard.busy" class="rounded-lg p-2 text-slate-400 hover:bg-slate-100 dark:hover:bg-slate-800" aria-label="Close dialog" @click="wizard.open = false"><X :size="17" /></button>
        </header>
        <div class="min-h-0 flex-1 overflow-y-auto p-4 sm:p-6">
          <p v-if="wizard.error" role="alert" class="mb-4 rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-xs text-rose-700 dark:border-rose-900/60 dark:bg-rose-950/30 dark:text-rose-200">{{ wizard.error }}</p>

          <div v-if="wizard.step === 1" class="space-y-4">
            <code class="block whitespace-pre-wrap rounded-lg bg-slate-50 px-3 py-2 font-mono text-[12px] text-slate-700 dark:bg-slate-900 dark:text-slate-200">{{ wizard.earning.formula }}</code>
            <div class="flex flex-wrap items-end gap-3">
              <label class="text-xs font-semibold text-slate-600 dark:text-slate-300">Month
                <select v-model.number="wizard.month" class="mt-1.5 block w-44 rounded-lg border border-slate-200 bg-transparent px-3 py-2 text-sm dark:border-slate-700">
                  <option v-for="(name, index) in months" :key="name" :value="index + 1">{{ name }}</option>
                </select>
              </label>
              <label class="text-xs font-semibold text-slate-600 dark:text-slate-300">Year
                <select v-model.number="wizard.year" class="mt-1.5 block w-28 rounded-lg border border-slate-200 bg-transparent px-3 py-2 text-sm dark:border-slate-700">
                  <option v-for="year in years" :key="year" :value="year">{{ year }}</option>
                </select>
              </label>
            </div>
            <p class="text-[11px] text-slate-500 dark:text-slate-400">Processing replaces any values this earning already generated for {{ periodLabel }} and writes one earning row per included employee. Process Pay for that period then calculates, taxes and posts them.</p>
          </div>

          <div v-else-if="wizard.step === 2" class="space-y-4">
            <PayrollSpecialEarningExemptions v-model="wizard.exemptions" :categories="categories" :grades="grades" :employees="employees" :disabled="wizard.busy" />
            <p class="text-[11px] text-slate-500 dark:text-slate-400">These exemptions are saved with <strong>{{ wizard.earning.name }}</strong> when you apply the run, so the next period starts from them.</p>
          </div>

          <div v-else-if="wizard.step === 3" class="space-y-4">
            <div class="grid gap-3 sm:grid-cols-4">
              <div class="rounded-xl border border-slate-200/80 bg-white px-4 py-3 dark:border-slate-800 dark:bg-[#15201e]"><p class="text-[10px] font-medium text-slate-500">Included</p><p class="mt-1 text-xl font-semibold text-slate-900 dark:text-white">{{ previewTotals.included }}</p></div>
              <div class="rounded-xl border border-slate-200/80 bg-white px-4 py-3 dark:border-slate-800 dark:bg-[#15201e]"><p class="text-[10px] font-medium text-slate-500">Exempted</p><p class="mt-1 text-xl font-semibold text-slate-900 dark:text-white">{{ previewTotals.exempted }}</p></div>
              <div class="rounded-xl border border-slate-200/80 bg-white px-4 py-3 dark:border-slate-800 dark:bg-[#15201e]"><p class="text-[10px] font-medium text-slate-500">Total value</p><p class="mt-1 text-xl font-semibold text-slate-900 dark:text-white">{{ formatMoney(previewTotals.amount) }}</p></div>
              <div class="rounded-xl border border-slate-200/80 bg-white px-4 py-3 dark:border-slate-800 dark:bg-[#15201e]"><p class="text-[10px] font-medium text-slate-500">{{ wizard.earning.taxable ? 'Taxable' : 'Non-taxable' }}</p><p class="mt-1 text-xl font-semibold text-slate-900 dark:text-white">{{ formatMoney(wizard.earning.taxable ? previewTotals.taxable : previewTotals.nonTaxable) }}</p></div>
            </div>
            <p class="text-[11px] text-slate-500 dark:text-slate-400">Every employee starts included. Toggle an employee to add or remove a manual exemption, then re-run the preview.</p>
            <div class="overflow-hidden rounded-xl border border-slate-200/80 dark:border-slate-800">
              <table class="min-w-full divide-y divide-slate-100 text-left text-xs dark:divide-slate-800">
                <thead class="bg-slate-50 text-[10px] uppercase tracking-wide text-slate-400 dark:bg-slate-900/60">
                  <tr>
                    <th class="px-3 py-2 font-semibold">Employee</th>
                    <th class="px-3 py-2 font-semibold">Category / grade</th>
                    <th class="px-3 py-2 text-right font-semibold">Value</th>
                    <th class="px-3 py-2 font-semibold">Status</th>
                    <th class="px-3 py-2 font-semibold">Exempt</th>
                  </tr>
                </thead>
                <tbody class="divide-y divide-slate-100 bg-white dark:divide-slate-800 dark:bg-[#15201e]">
                  <tr v-for="employee in previewEmployees" :key="employee.employeeId">
                    <td class="px-3 py-2"><span class="font-medium text-slate-800 dark:text-slate-100">{{ employee.name }}</span><span class="block text-[10px] text-slate-400">{{ employee.identifier }}</span></td>
                    <td class="px-3 py-2 text-slate-500">{{ employee.category || '—' }}<template v-if="employee.grade"> · {{ employee.grade }}<template v-if="employee.notch"> / {{ employee.notch }}</template></template></td>
                    <td class="px-3 py-2 text-right font-mono text-slate-800 dark:text-slate-100">{{ employee.effectiveIncluded ? formatMoney(employee.amount) : '—' }}</td>
                    <td class="px-3 py-2">
                      <span v-if="employee.error" class="text-rose-600 dark:text-rose-300">{{ employee.error }}</span>
                      <span v-else-if="!employee.effectiveIncluded" class="text-amber-700 dark:text-amber-300">{{ employee.reason || 'Manually exempted' }}</span>
                      <span v-else class="text-emerald-700 dark:text-emerald-300">Included</span>
                    </td>
                    <td class="px-3 py-2">
                      <button v-if="employee.included && !employee.error" type="button" :disabled="wizard.busy" class="rounded-lg border px-2 py-1 text-[10px] font-semibold" :class="isExempted(employee) ? 'border-emerald-300 text-emerald-700 hover:bg-emerald-50 dark:border-emerald-800 dark:text-emerald-300' : 'border-amber-300 text-amber-700 hover:bg-amber-50 dark:border-amber-800 dark:text-amber-300'" @click="toggleEmployee(employee)">{{ isExempted(employee) ? 'Include' : 'Exempt' }}</button>
                      <span v-else class="text-slate-300">—</span>
                    </td>
                  </tr>
                </tbody>
              </table>
            </div>
          </div>

          <div v-else class="space-y-4">
            <div class="rounded-xl border border-emerald-200 bg-emerald-50 p-4 dark:border-emerald-900/60 dark:bg-emerald-950/30">
              <h3 class="text-sm font-semibold text-emerald-800 dark:text-emerald-200">{{ wizard.earning.name }} applied to {{ wizard.applied?.period }}</h3>
              <p class="mt-1 text-xs text-emerald-700 dark:text-emerald-300">{{ wizard.applied?.applied }} employee value(s) written ({{ wizard.applied?.replaced || 0 }} previous row(s) replaced), {{ formatMoney(wizard.applied?.totals?.amount) }} total{{ wizard.applied?.exempted ? `, ${wizard.applied.exempted} exempted` : '' }}.</p>
            </div>
            <p class="text-xs text-slate-600 dark:text-slate-300">Run <strong>Process Pay</strong> for {{ periodLabel }} to calculate and post these earnings with the monthly payroll — they are already part of that run's bonus earnings.</p>
            <NuxtLink to="/payroll/process/run-payroll" class="inline-flex h-9 items-center gap-2 rounded-lg bg-brand-700 px-4 text-xs font-semibold text-white hover:bg-brand-800" @click="wizard.open = false">Open Process Pay →</NuxtLink>
          </div>
        </div>
        <footer class="flex shrink-0 items-center justify-between gap-2 border-t border-slate-100 px-5 py-3 dark:border-slate-800 sm:px-6">
          <button v-if="wizard.step > 1 && wizard.step < 4" type="button" :disabled="wizard.busy" class="h-9 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800" @click="wizard.step -= 1">Back</button>
          <span v-else />
          <div class="flex gap-2">
            <button v-if="wizard.step === 1" type="button" :disabled="wizard.busy" class="inline-flex h-9 items-center gap-1.5 rounded-lg bg-brand-700 px-3 text-xs font-semibold text-white hover:bg-brand-800" @click="wizard.step = 2">Continue to exemptions</button>
            <button v-if="wizard.step === 2" type="button" :disabled="wizard.busy" class="inline-flex h-9 items-center gap-1.5 rounded-lg bg-brand-700 px-3 text-xs font-semibold text-white hover:bg-brand-800" @click="runPreview">{{ wizard.busy ? 'Computing…' : 'Preview the values' }}</button>
            <template v-if="wizard.step === 3">
              <button type="button" :disabled="wizard.busy" class="h-9 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800" @click="runPreview">{{ wizard.busy ? 'Computing…' : 'Re-run preview' }}</button>
              <button type="button" :disabled="wizard.busy || previewTotals.included <= 0" class="inline-flex h-9 items-center gap-1.5 rounded-lg bg-brand-700 px-3 text-xs font-semibold text-white hover:bg-brand-800 disabled:opacity-50" @click="applyEarning">{{ wizard.busy ? 'Applying…' : `Apply to ${periodLabel}` }}</button>
            </template>
            <button v-if="wizard.step === 4" type="button" class="h-9 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800" @click="wizard.open = false">Close</button>
          </div>
        </footer>
      </section>
    </div>

    <!-- Delete confirmation -->
    <div v-if="deleteTarget" class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/50 p-4 backdrop-blur-[2px]" role="presentation" @click.self="deleteTarget = null">
      <section role="dialog" aria-modal="true" aria-labelledby="delete-earning-title" class="w-full max-w-md rounded-2xl border border-slate-200 bg-white p-5 shadow-2xl dark:border-slate-700 dark:bg-[#172321]">
        <h2 id="delete-earning-title" class="text-sm font-semibold text-slate-900 dark:text-white">Delete {{ deleteTarget.name }}?</h2>
        <p class="mt-2 text-xs text-slate-500 dark:text-slate-400">The definition and its exemptions are retired. Values already applied to a pay period stay in payroll — Process Pay still processes them for that period.</p>
        <div class="mt-4 flex justify-end gap-2">
          <button type="button" :disabled="deleting" class="h-9 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 dark:border-slate-700 dark:text-slate-300" @click="deleteTarget = null">Cancel</button>
          <button type="button" :disabled="deleting" class="inline-flex h-9 items-center gap-1.5 rounded-lg bg-rose-600 px-3 text-xs font-semibold text-white hover:bg-rose-700" @click="confirmDelete">{{ deleting ? 'Deleting…' : 'Delete earning' }}</button>
        </div>
      </section>
    </div>
  </div>
</template>
