<script setup lang="ts">
import { computed, reactive, ref, watch } from 'vue'
import { FileDown, FileSpreadsheet, FileText, Loader2, Pencil, Printer, RefreshCw, Save, Trash2, X } from '@lucide/vue'
import {
  buildAnnualReport,
  cloneAnnualReportTemplate,
  type AnnualReportContext,
  type AnnualReportCustomTemplate,
  type AnnualReportDocument,
  type AnnualReportTemplate,
} from '../../../features/reports/annual-report'
import {
  createAnnualReportExcel,
  createAnnualReportPdf,
  createAnnualReportWord,
} from '../../../features/reports/annual-report-export'
import { printReportPdf } from '../../../features/reports/print-report'

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'Annual Report & Financial Statements' })

interface ReportData {
  context: AnnualReportContext
  window: { fiscalYear: number; firstMonth: number; start: string; end: string; priorStart: string; priorEnd: string }
  currentFiscalYear: number
  chart: any
  current: any
  prior: any
  earlier: any
}

const request = useRequestFetch()
const toast = useToast()
const { businesses, businessId, loadBusinesses, selectBusiness } = useActiveBusiness()

const loading = ref(false)
const error = ref('')
const payload = ref<ReportData | null>(null)
const fiscalYear = ref<number | null>(null)
const template = ref<AnnualReportTemplate | null>(null)
const templateSource = ref<'host' | 'custom'>('host')
const customTemplateId = ref('')
const templateDirty = ref(false)
const editing = ref(false)
const showSaveDialog = ref(false)
const savingTemplate = ref(false)
const saveError = ref('')
const customName = ref('')
const customDescription = ref('')
const document = ref<AnnualReportDocument | null>(null)
const generating = ref(false)
const exporting = ref('')

const saveForm = reactive({ name: '', description: '' })

const selectedBusiness = computed(() => businesses.value.find(business => business.id === businessId.value))
const context = computed(() => payload.value?.context || null)
const hostTemplate = computed(() => context.value?.hostTemplate || null)
const customTemplates = computed<AnnualReportCustomTemplate[]>(() => context.value?.customTemplates || [])
const fiscalYears = computed(() => {
  const anchor = payload.value?.currentFiscalYear || new Date().getFullYear()
  return Array.from({ length: 7 }, (_, index) => anchor - index)
})
const dataWarning = computed(() => {
  if (!context.value) return ''
  if (!context.value.hostTemplate) return 'The host has not published a generic template for this industry classification yet. You can still start from another classification template, but ask a host administrator to publish one.'
  return ''
})

const errorMessage = (e: any) => e?.data?.statusMessage || e?.statusMessage || e?.message || 'Request failed. Please retry.'

async function loadData(unitId = businessId.value, year: number | null = fiscalYear.value) {
  if (!unitId) { payload.value = null; return }
  loading.value = true
  error.value = ''
  document.value = null
  try {
    const result = await request<ReportData>('/api/ledger/annual-reports/data', {
      query: { accountingUnitId: unitId, ...(year ? { fiscalYear: year } : {}) },
    })
    payload.value = result
    fiscalYear.value = result.window.fiscalYear
    await applyHostTemplate()
  } catch (e: any) {
    payload.value = null
    template.value = null
    error.value = errorMessage(e)
  } finally {
    loading.value = false
  }
}

async function applyHostTemplate() {
  const host = payload.value?.context.hostTemplate
  templateSource.value = 'host'
  customTemplateId.value = ''
  templateDirty.value = false
  template.value = host ? cloneAnnualReportTemplate(host.structure) : null
  editing.value = false
}

async function selectTemplate(event: Event) {
  const value = (event.target as HTMLSelectElement).value
  if (!value || value === 'host') { await applyHostTemplate(); return }
  const id = value.replace(/^custom:/, '')
  await openCustomTemplate(id)
}

async function openCustomTemplate(id: string) {
  loading.value = true
  error.value = ''
  try {
    const row = await request<AnnualReportCustomTemplate & { structure: AnnualReportTemplate }>(`/api/ledger/annual-report-templates/${id}`)
    template.value = cloneAnnualReportTemplate(row.structure)
    templateSource.value = 'custom'
    customTemplateId.value = row.id
    templateDirty.value = false
    editing.value = false
    saveForm.name = row.name
    saveForm.description = row.description || ''
  } catch (e: any) {
    error.value = errorMessage(e)
  } finally {
    loading.value = false
  }
}

function onTemplateEdited(value: AnnualReportTemplate) {
  template.value = value
  templateDirty.value = true
}

function resetTemplate() {
  if (templateSource.value === 'custom' && customTemplateId.value) void openCustomTemplate(customTemplateId.value)
  else void applyHostTemplate()
}

function generate() {
  if (!payload.value || !template.value) return
  generating.value = true
  error.value = ''
  try {
    document.value = buildAnnualReport({
      template: template.value,
      templateName: templateSource.value === 'host'
        ? (payload.value.context.hostTemplate?.name || 'Host generic template')
        : (customTemplates.value.find(item => item.id === customTemplateId.value)?.name || 'Custom template'),
      templateSource: templateSource.value,
      templateVersion: templateSource.value === 'host'
        ? (payload.value.context.hostTemplate?.templateVersion || 1)
        : (customTemplates.value.find(item => item.id === customTemplateId.value)?.templateVersion || 1),
      source: {
        context: payload.value.context,
        window: payload.value.window,
        chart: payload.value.chart,
        current: payload.value.current,
        prior: payload.value.prior,
        earlier: payload.value.earlier,
        currentFiscalYear: payload.value.currentFiscalYear,
      },
    })
    toast.success('Annual report generated', `${document.value.companyName} · ${document.value.periodLabel}`)
  } catch (e: any) {
    error.value = errorMessage(e)
  } finally {
    generating.value = false
  }
}

function openSaveDialog() {
  saveError.value = ''
  customName.value = templateSource.value === 'host'
    ? `${context.value?.industryClassification.name || 'Annual'} report — ${payload.value?.window.fiscalYear || ''}`.trim()
    : (customTemplates.value.find(item => item.id === customTemplateId.value)?.name || '')
  customDescription.value = ''
  showSaveDialog.value = true
}

async function saveAsCustom() {
  if (!template.value || !context.value || savingTemplate.value) return
  savingTemplate.value = true
  saveError.value = ''
  try {
    const created = await request<AnnualReportCustomTemplate>('/api/ledger/annual-report-templates', {
      method: 'POST',
      body: {
        name: customName.value.trim(),
        description: customDescription.value.trim(),
        industryClassificationId: context.value.industryClassification.id,
        ...(context.value.hostTemplate ? { basedOnTemplateId: context.value.hostTemplate.id } : {}),
        structure: template.value,
      },
    })
    showSaveDialog.value = false
    toast.success('Custom template saved', `${created.name} is now reusable for this classification.`)
    await refreshContext()
    await openCustomTemplate(created.id)
  } catch (e: any) {
    saveError.value = errorMessage(e)
  } finally {
    savingTemplate.value = false
  }
}

async function saveCustomChanges() {
  if (!template.value || templateSource.value !== 'custom' || !customTemplateId.value || savingTemplate.value || !context.value) return
  savingTemplate.value = true
  error.value = ''
  try {
    await request(`/api/ledger/annual-report-templates/${customTemplateId.value}`, {
      method: 'PUT',
      body: {
        name: customTemplates.value.find(item => item.id === customTemplateId.value)?.name || saveForm.name || 'Custom template',
        industryClassificationId: context.value.industryClassification.id,
        structure: template.value,
        isActive: true,
      },
    })
    templateDirty.value = false
    toast.success('Template updated', 'Your custom template was saved.')
    await refreshContext()
  } catch (e: any) {
    error.value = errorMessage(e)
  } finally {
    savingTemplate.value = false
  }
}

async function deleteCustom() {
  if (!customTemplateId.value || savingTemplate.value) return
  savingTemplate.value = true
  error.value = ''
  try {
    await request(`/api/ledger/annual-report-templates/${customTemplateId.value}`, { method: 'DELETE' })
    toast.success('Custom template deleted', 'The host generic template is unchanged.')
    await refreshContext()
    await applyHostTemplate()
  } catch (e: any) {
    error.value = errorMessage(e)
  } finally {
    savingTemplate.value = false
  }
}

async function refreshContext() {
  if (!payload.value) return
  try {
    const refreshed = await request<AnnualReportContext>(`/api/ledger/annual-reports/context/${businessId.value}`)
    payload.value = { ...payload.value, context: refreshed }
  } catch {
    // A failed refresh must not lose the generated report on screen.
  }
}

function download(blob: Blob, name: string) {
  const url = URL.createObjectURL(blob)
  const link = window.document.createElement('a')
  link.href = url
  link.download = name
  link.click()
  URL.revokeObjectURL(url)
}

function fileName(extension: string) {
  const report = document.value
  if (!report) return `annual-report.${extension}`
  const safe = `${report.companyName}-${report.periodEnd}-annual-report`.replace(/[^a-zA-Z0-9._-]+/g, '-').replace(/-+/g, '-')
  return `${safe}.${extension}`
}

async function exportPdf() {
  if (!document.value || exporting.value) return
  exporting.value = 'pdf'
  try { download(new Blob([await createAnnualReportPdf(document.value) as unknown as BlobPart], { type: 'application/pdf' }), fileName('pdf')) }
  catch { toast.error('PDF export failed', 'The report could not be rendered. Please retry.') }
  finally { exporting.value = '' }
}
async function exportWord() {
  if (!document.value || exporting.value) return
  exporting.value = 'word'
  try { download(await createAnnualReportWord(document.value), fileName('docx')) }
  catch { toast.error('Word export failed', 'The report could not be rendered. Please retry.') }
  finally { exporting.value = '' }
}
async function exportExcel() {
  if (!document.value || exporting.value) return
  exporting.value = 'excel'
  try { download(await createAnnualReportExcel(document.value), fileName('xlsx')) }
  catch { toast.error('Excel export failed', 'The report could not be rendered. Please retry.') }
  finally { exporting.value = '' }
}
async function printReport() {
  if (!document.value || exporting.value) return
  exporting.value = 'print'
  try {
    const bytes = await createAnnualReportPdf(document.value)
    printReportPdf(bytes, () => toast.error('Print failed', 'Open the PDF download instead.'))
  } catch { toast.error('Print failed', 'The report could not be rendered.') }
  finally { exporting.value = '' }
}

watch(businessId, (id, previous) => { if (id !== previous) void loadData(id) })

onMounted(async () => {
  await loadBusinesses()
  if (businessId.value) await loadData()
})
</script>

<template>
  <div class="space-y-5">
    <header class="flex flex-col gap-3 sm:flex-row sm:items-end sm:justify-between">
      <div>
        <div class="mb-2 text-xs font-medium text-slate-400">Reports</div>
        <h1 class="text-[26px] font-semibold tracking-tight text-slate-900 dark:text-white sm:text-[30px]">Annual Report & Financial Statements</h1>
        <p class="mt-1.5 max-w-3xl text-sm text-slate-500 dark:text-slate-400">
          The business' industry classification selects its host template. Review and edit the template, then generate the report:
          the template binds this business' posted ledger to produce the final statements and notes.
        </p>
      </div>
      <nav class="flex gap-1 rounded-lg border border-slate-200 bg-white p-1 text-xs font-semibold dark:border-slate-700 dark:bg-[#15201e]" aria-label="Reports sections">
        <NuxtLink to="/ledger/reports" class="rounded px-3 py-1.5 text-slate-500 hover:text-slate-800 dark:text-slate-400 dark:hover:text-white">General Reports</NuxtLink>
        <NuxtLink to="/ledger/reports/annual" class="rounded bg-brand-700 px-3 py-1.5 text-white">Annual Reports</NuxtLink>
      </nav>
    </header>

    <p v-if="error" role="alert" class="rounded-lg bg-rose-50 p-3 text-sm text-rose-700 dark:bg-rose-950/30 dark:text-rose-300">{{ error }}</p>
    <p v-if="dataWarning" class="rounded-lg bg-amber-50 p-3 text-xs text-amber-800 dark:bg-amber-950/30 dark:text-amber-300">{{ dataWarning }}</p>

    <section class="rounded-xl border border-slate-200 bg-white p-4 dark:border-slate-700 dark:bg-[#15201e]">
      <div class="grid gap-3 sm:grid-cols-2 lg:grid-cols-4">
        <label class="block">
          <span class="mb-1 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Business</span>
          <select
            :value="businessId"
            class="h-9 w-full rounded-lg border border-slate-200 bg-white px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white"
            @change="selectBusiness(($event.target as HTMLSelectElement).value)"
          >
            <option value="" disabled>Select a business…</option>
            <option v-for="business in businesses" :key="business.id" :value="business.id">{{ business.code }} · {{ business.name }}</option>
          </select>
        </label>
        <div class="block">
          <span class="mb-1 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Industry classification</span>
          <p class="flex h-9 items-center rounded-lg border border-dashed border-slate-200 px-2 text-xs text-slate-600 dark:border-slate-700 dark:text-slate-300">
            {{ context?.industryClassification.name || 'Selected when the business was provisioned' }}
          </p>
        </div>
        <label class="block">
          <span class="mb-1 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Fiscal year</span>
          <select
            :value="fiscalYear || ''"
            class="h-9 w-full rounded-lg border border-slate-200 bg-white px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white"
            @change="loadData(businessId, Number(($event.target as HTMLSelectElement).value))"
          >
            <option v-for="year in fiscalYears" :key="year" :value="year">{{ year }}</option>
          </select>
        </label>
        <label class="block">
          <span class="mb-1 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Template</span>
          <select
            :value="templateSource === 'custom' && customTemplateId ? `custom:${customTemplateId}` : 'host'"
            class="h-9 w-full rounded-lg border border-slate-200 bg-white px-2 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white"
            @change="selectTemplate"
          >
            <option value="host">{{ hostTemplate ? `Host generic — ${context?.industryClassification.name}` : 'Host generic (not published)' }}</option>
            <option v-for="custom in customTemplates" :key="custom.id" :value="`custom:${custom.id}`">Custom — {{ custom.name }}</option>
          </select>
        </label>
      </div>
      <div class="mt-3 flex flex-wrap items-center gap-2 border-t border-slate-100 pt-3 text-[11px] dark:border-slate-800">
        <button
          type="button"
          :disabled="loading || !businessId"
          class="inline-flex items-center gap-1.5 rounded-lg border border-slate-200 px-3 py-1.5 font-semibold text-slate-600 disabled:opacity-40 dark:border-slate-700 dark:text-slate-300"
          @click="loadData()"
        >
          <RefreshCw :size="13" :class="loading ? 'animate-spin' : ''" /> Reload ledger data
        </button>
        <button
          type="button"
          :disabled="!template"
          class="inline-flex items-center gap-1.5 rounded-lg border border-slate-200 px-3 py-1.5 font-semibold text-slate-600 disabled:opacity-40 dark:border-slate-700 dark:text-slate-300"
          @click="editing = !editing"
        >
          <Pencil :size="13" /> {{ editing ? 'Close template editor' : 'Edit template' }}
        </button>
        <button
          type="button"
          :disabled="!template || templateSource !== 'custom' || !templateDirty || savingTemplate"
          class="inline-flex items-center gap-1.5 rounded-lg border border-slate-200 px-3 py-1.5 font-semibold text-slate-600 disabled:opacity-40 dark:border-slate-700 dark:text-slate-300"
          @click="saveCustomChanges"
        >
          <Save :size="13" /> Save template changes
        </button>
        <button
          type="button"
          :disabled="!template"
          class="inline-flex items-center gap-1.5 rounded-lg border border-slate-200 px-3 py-1.5 font-semibold text-slate-600 disabled:opacity-40 dark:border-slate-700 dark:text-slate-300"
          @click="openSaveDialog"
        >
          <Save :size="13" /> Save as my template
        </button>
        <button
          type="button"
          :disabled="!template"
          class="inline-flex items-center gap-1.5 rounded-lg border border-slate-200 px-3 py-1.5 font-semibold text-slate-600 disabled:opacity-40 dark:border-slate-700 dark:text-slate-300"
          @click="resetTemplate"
        >
          <RefreshCw :size="13" /> Reset template
        </button>
        <button
          v-if="templateSource === 'custom' && customTemplateId"
          type="button"
          :disabled="savingTemplate"
          class="inline-flex items-center gap-1.5 rounded-lg border border-rose-200 px-3 py-1.5 font-semibold text-rose-600 disabled:opacity-40 dark:border-rose-900 dark:text-rose-400"
          @click="deleteCustom"
        >
          <Trash2 :size="13" /> Delete custom template
        </button>
        <span v-if="templateDirty" class="rounded bg-amber-50 px-2 py-1 text-[10px] font-semibold text-amber-700 dark:bg-amber-950/40 dark:text-amber-300">Unsaved template edits</span>
        <span v-if="payload" class="ml-auto text-slate-400">Posted totals to {{ payload.window.end }} · prior year to {{ payload.window.priorEnd }}</span>
      </div>
    </section>

    <section v-if="editing && template" class="rounded-xl border border-slate-200 bg-slate-50/60 p-4 dark:border-slate-700 dark:bg-slate-900/30">
      <AnnualReportTemplateEditor
        :model-value="template"
        :subject="context?.industryClassification.name || ''"
        @update:model-value="onTemplateEdited"
      />
    </section>

    <section class="flex flex-wrap items-center gap-2">
      <button
        type="button"
        :disabled="generating || !template || !payload"
        class="inline-flex h-10 items-center gap-2 rounded-lg bg-brand-700 px-4 text-xs font-semibold text-white shadow-sm disabled:opacity-40"
        @click="generate"
      >
        <Loader2 v-if="generating" :size="14" class="animate-spin" />
        <FileText v-else :size="14" />
        Generate annual report
      </button>
      <template v-if="document">
        <button type="button" :disabled="!!exporting" class="inline-flex h-10 items-center gap-2 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 disabled:opacity-40 dark:border-slate-700 dark:text-slate-300" @click="exportPdf"><FileDown :size="14" /> PDF</button>
        <button type="button" :disabled="!!exporting" class="inline-flex h-10 items-center gap-2 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 disabled:opacity-40 dark:border-slate-700 dark:text-slate-300" @click="exportWord"><FileText :size="14" /> Word</button>
        <button type="button" :disabled="!!exporting" class="inline-flex h-10 items-center gap-2 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 disabled:opacity-40 dark:border-slate-700 dark:text-slate-300" @click="exportExcel"><FileSpreadsheet :size="14" /> Excel</button>
        <button type="button" :disabled="!!exporting" class="inline-flex h-10 items-center gap-2 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 disabled:opacity-40 dark:border-slate-700 dark:text-slate-300" @click="printReport"><Printer :size="14" /> Print</button>
      </template>
    </section>

    <section v-if="document?.warnings.length" class="rounded-xl border border-amber-200 bg-amber-50 p-4 text-xs text-amber-800 dark:border-amber-900 dark:bg-amber-950/30 dark:text-amber-200">
      <h2 class="text-[11px] font-semibold uppercase tracking-wide">Checks before issuing</h2>
      <ul class="mt-2 list-disc space-y-1 pl-4">
        <li v-for="warning in document.warnings" :key="warning">{{ warning }}</li>
      </ul>
    </section>

    <section v-if="document" class="rounded-xl border border-slate-200 bg-slate-100/60 p-3 dark:border-slate-700 dark:bg-slate-900/40">
      <AnnualReportPreview :document="document" />
    </section>

    <section v-else-if="!loading && payload" class="rounded-xl border border-dashed border-slate-300 p-10 text-center dark:border-slate-700">
      <p class="text-sm font-semibold text-slate-700 dark:text-slate-200">No annual report generated yet</p>
      <p class="mt-1 text-xs text-slate-500 dark:text-slate-400">
        Review the template if needed, then generate to bind {{ selectedBusiness?.name || 'this business' }}'s posted ledger to its classification template.
      </p>
    </section>

    <div v-if="showSaveDialog" class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4" @click.self="!savingTemplate && (showSaveDialog = false)">
      <section role="dialog" aria-modal="true" aria-labelledby="save-template-title" class="w-full max-w-md rounded-2xl bg-white p-6 dark:bg-[#172321]">
        <div class="flex items-start justify-between">
          <div>
            <h2 id="save-template-title" class="text-lg font-semibold text-slate-900 dark:text-white">Save as my template</h2>
            <p class="mt-1 text-xs text-slate-500">A reusable copy for this classification. The host generic template is never changed.</p>
          </div>
          <button type="button" aria-label="Close" class="rounded p-1 text-slate-400 hover:bg-slate-100 dark:hover:bg-slate-800" @click="showSaveDialog = false"><X :size="16" /></button>
        </div>
        <label class="mt-4 block">
          <span class="mb-1 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Template name</span>
          <input v-model="customName" maxlength="160" class="h-10 w-full rounded-lg border border-slate-200 px-3 text-sm dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
        </label>
        <label class="mt-3 block">
          <span class="mb-1 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Description (optional)</span>
          <input v-model="customDescription" maxlength="600" class="h-10 w-full rounded-lg border border-slate-200 px-3 text-sm dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
        </label>
        <p v-if="saveError" role="alert" class="mt-3 rounded-lg bg-rose-50 p-2 text-xs text-rose-700">{{ saveError }}</p>
        <footer class="mt-5 flex justify-end gap-2 border-t pt-4 dark:border-slate-800">
          <button type="button" class="h-9 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 dark:border-slate-700 dark:text-slate-300" @click="showSaveDialog = false">Cancel</button>
          <button type="button" :disabled="savingTemplate || !customName.trim()" class="h-9 rounded-lg bg-brand-700 px-3 text-xs font-semibold text-white disabled:opacity-40" @click="saveAsCustom">
            {{ savingTemplate ? 'Saving…' : 'Save template' }}
          </button>
        </footer>
      </section>
    </div>
  </div>
</template>
