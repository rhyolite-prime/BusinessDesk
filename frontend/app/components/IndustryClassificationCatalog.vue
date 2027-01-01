<script setup lang="ts">
import { computed, reactive, ref, watch } from 'vue'
import { Check, FileText, Pencil, Plus, RefreshCw, Search, Trash2, X } from '@lucide/vue'
import { cloneAnnualReportTemplate, starterAnnualReportTemplate, type AnnualReportTemplate } from '../features/reports/annual-report'

/**
 * Host administration of the shared industry classification catalogue and the
 * generic Annual Report & Financial Statements template of each classification.
 * Same shape as the shared currency catalogue: the host maintains it, tenants
 * read it and link each business to one classification.
 */
interface ClassificationTemplateSummary {
  id: string
  code: string
  name: string
  templateVersion: number
  isActive: boolean
  lastModifiedAt?: string
}
interface Classification {
  id: string
  code: string
  name: string
  description: string
  sortOrder: number
  isActive: boolean
  accountingUnitCount: number
  template: ClassificationTemplateSummary | null
}
interface HostTemplate {
  id: string
  code: string
  name: string
  description: string
  templateVersion: number
  isActive: boolean
  lastModifiedAt?: string
  industryClassificationId: string
  structure: AnnualReportTemplate
}

const request = useRequestFetch()
const rows = ref<Classification[]>([])
const total = ref(0)
const loading = ref(true)
const saving = ref(false)
const error = ref('')
const saveError = ref('')
const deleteError = ref('')
const search = ref('')

const showForm = ref(false)
const editingId = ref<string | null>(null)
const form = reactive({ code: '', name: '', description: '', sortOrder: 0, isActive: true })

const showTemplate = ref(false)
const templateBusy = ref(false)
const templateError = ref('')
const templateTarget = ref<Classification | null>(null)
const templateMeta = reactive({ name: '', description: '', isActive: true })
const templateStructure = ref<AnnualReportTemplate | null>(null)
const templateVersion = ref(1)
const templateDirty = ref(false)

const deleteTarget = ref<Classification | null>(null)

const message = (e: any) => e?.data?.statusMessage || e?.statusMessage || e?.message || 'Request failed. Please retry.'
const filtered = computed(() => {
  const query = search.value.trim().toLowerCase()
  if (!query) return rows.value
  return rows.value.filter(row => row.code.includes(query) || row.name.toLowerCase().includes(query))
})

async function load() {
  loading.value = true
  error.value = ''
  try {
    const result = await request<{ data: Classification[]; totalCount: number }>('/api/host/industry-classifications', {
      query: { pageNo: 1, pageSize: 100, query: '' },
    })
    rows.value = result.data || []
    total.value = result.totalCount || rows.value.length
  } catch (e: any) {
    rows.value = []
    error.value = message(e)
  } finally {
    loading.value = false
  }
}

function openCreate() {
  editingId.value = null
  saveError.value = ''
  Object.assign(form, { code: '', name: '', description: '', sortOrder: (rows.value.length + 1) * 10, isActive: true })
  showForm.value = true
}
function openEdit(row: Classification) {
  editingId.value = row.id
  saveError.value = ''
  Object.assign(form, { code: row.code, name: row.name, description: row.description, sortOrder: row.sortOrder, isActive: row.isActive })
  showForm.value = true
}

async function save() {
  if (saving.value) return
  saving.value = true
  saveError.value = ''
  try {
    const body = {
      code: form.code.trim().toLowerCase(),
      name: form.name.trim(),
      description: form.description.trim(),
      sortOrder: Number(form.sortOrder),
      isActive: form.isActive,
    }
    if (editingId.value) await request(`/api/host/industry-classifications/${editingId.value}`, { method: 'PUT', body })
    else await request('/api/host/industry-classifications', { method: 'POST', body })
    showForm.value = false
    await load()
  } catch (e: any) {
    saveError.value = message(e)
  } finally {
    saving.value = false
  }
}

async function remove() {
  if (!deleteTarget.value || saving.value) return
  saving.value = true
  deleteError.value = ''
  try {
    await request(`/api/host/industry-classifications/${deleteTarget.value.id}`, { method: 'DELETE' })
    deleteTarget.value = null
    await load()
  } catch (e: any) {
    deleteError.value = message(e)
  } finally {
    saving.value = false
  }
}

async function openTemplate(row: Classification) {
  templateTarget.value = row
  showTemplate.value = true
  templateError.value = ''
  templateBusy.value = true
  templateStructure.value = null
  templateDirty.value = false
  try {
    const result = await request<{ template: HostTemplate | null }>(`/api/host/industry-classifications/${row.id}/template`)
    const template = result.template
    // A classification created after the seed has no generic template yet: start
    // from the smallest valid document so the host can publish version 1.
    templateStructure.value = template
      ? cloneAnnualReportTemplate(template.structure)
      : starterAnnualReportTemplate(row.code, row.name)
    templateVersion.value = template?.templateVersion || 0
    Object.assign(templateMeta, {
      name: template?.name || `${row.name} Annual Report & Financial Statements`,
      description: template?.description || '',
      isActive: template?.isActive ?? true,
    })
  } catch (e: any) {
    templateError.value = message(e)
  } finally {
    templateBusy.value = false
  }
}

function onTemplateEdited(value: AnnualReportTemplate) {
  templateStructure.value = value
  templateDirty.value = true
}

async function saveTemplate() {
  if (!templateTarget.value || !templateStructure.value || templateBusy.value) return
  templateBusy.value = true
  templateError.value = ''
  try {
    const result = await request<{ templateVersion: number }>(`/api/host/industry-classifications/${templateTarget.value.id}/template`, {
      method: 'PUT',
      body: {
        name: templateMeta.name.trim(),
        description: templateMeta.description.trim(),
        isActive: templateMeta.isActive,
        structure: templateStructure.value,
      },
    })
    templateVersion.value = result.templateVersion || templateVersion.value + 1
    templateDirty.value = false
    showTemplate.value = false
    await load()
  } catch (e: any) {
    templateError.value = message(e)
  } finally {
    templateBusy.value = false
  }
}

watch(search, () => { /* filtering is local: the catalogue is small and host-scoped */ })
onMounted(load)
</script>

<template>
  <div class="space-y-6">
    <section class="flex flex-col justify-between gap-4 sm:flex-row sm:items-end">
      <div>
        <div class="mb-2 text-xs font-medium text-slate-400">Shared config</div>
        <h1 class="text-[26px] font-semibold tracking-tight text-slate-900 dark:text-white sm:text-[30px]">Industry classifications</h1>
        <p class="mt-1.5 max-w-3xl text-sm text-slate-500 dark:text-slate-400">
          Host-owned catalogue: every tenant links each business to one classification, and the classification selects the generic
          Annual Report &amp; Financial Statements template that binds that business' ledger.
        </p>
      </div>
      <button class="inline-flex h-10 items-center justify-center gap-2 rounded-lg bg-brand-700 px-4 text-xs font-semibold text-white shadow-sm hover:bg-brand-800 disabled:opacity-50" :disabled="loading || saving" @click="openCreate">
        <Plus :size="15" /> Add classification
      </button>
    </section>

    <p v-if="error" role="alert" class="rounded-lg bg-rose-50 p-3 text-sm text-rose-700">{{ error }}</p>

    <section class="overflow-hidden rounded-xl border border-slate-200/80 bg-white shadow-[0_1px_2px_rgba(15,23,42,0.03)] dark:border-slate-800 dark:bg-[#15201e]">
      <div class="flex flex-col justify-between gap-3 border-b border-slate-100 p-4 sm:flex-row sm:items-center sm:px-5 dark:border-slate-800">
        <div class="relative w-full sm:max-w-[360px]">
          <Search :size="15" class="absolute left-3 top-1/2 -translate-y-1/2 text-slate-400" />
          <input v-model="search" type="search" aria-label="Search industry classifications" placeholder="Search classification code or name…" class="h-10 w-full rounded-lg border border-slate-200 bg-white pl-9 pr-3 text-xs outline-none placeholder:text-slate-400 focus:border-brand-500 focus:ring-2 focus:ring-brand-100 dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
        </div>
        <div class="flex items-center gap-3">
          <button :disabled="loading" class="inline-flex items-center gap-1 text-xs font-semibold text-brand-700 underline disabled:opacity-40 dark:text-brand-300" @click="load"><RefreshCw :size="12" /> Refresh</button>
          <span class="rounded-md bg-slate-50 px-2.5 py-2 text-[10px] text-slate-400 dark:bg-slate-800">{{ total }} classifications</span>
        </div>
      </div>
      <div class="overflow-x-auto">
        <table class="w-full min-w-[900px] text-left">
          <thead class="bg-slate-50/70 text-[10px] font-semibold uppercase tracking-[0.1em] text-slate-400 dark:bg-slate-900/50">
            <tr>
              <th class="px-5 py-3">Code</th>
              <th class="px-4 py-3">Classification</th>
              <th class="px-4 py-3">Businesses</th>
              <th class="px-4 py-3">Annual report template</th>
              <th class="px-4 py-3">Status</th>
              <th class="w-32 px-4 py-3 text-right">Actions</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-slate-100 dark:divide-slate-800">
            <tr v-if="loading"><td colspan="6" role="status" class="px-5 py-10 text-center text-xs text-slate-400">Loading industry classifications…</td></tr>
            <tr v-for="row in loading ? [] : filtered" :key="row.id" class="transition hover:bg-slate-50/70 dark:hover:bg-slate-900/40">
              <td class="px-5 py-3.5 font-mono text-[11px] font-semibold text-brand-700 dark:text-brand-300">{{ row.code }}</td>
              <td class="px-4 py-3.5">
                <p class="text-xs font-semibold text-slate-800 dark:text-slate-200">{{ row.name }}</p>
                <p class="mt-0.5 max-w-[420px] text-[11px] text-slate-500 dark:text-slate-400">{{ row.description || 'No description' }}</p>
              </td>
              <td class="px-4 py-3.5 text-xs tabular-nums text-slate-500 dark:text-slate-400">{{ row.accountingUnitCount }}</td>
              <td class="px-4 py-3.5">
                <template v-if="row.template">
                  <p class="text-xs text-slate-700 dark:text-slate-200">{{ row.template.name }}</p>
                  <p class="text-[10px] text-slate-400">Version {{ row.template.templateVersion }}<span v-if="row.template.lastModifiedAt"> · {{ row.template.lastModifiedAt.slice(0, 10) }}</span></p>
                </template>
                <span v-else class="rounded bg-amber-50 px-2 py-1 text-[10px] font-semibold text-amber-700 dark:bg-amber-950/40 dark:text-amber-300">Not published</span>
              </td>
              <td class="px-4 py-3.5">
                <span class="inline-flex items-center gap-1.5 text-[10px] font-medium" :class="row.isActive ? 'text-emerald-700 dark:text-emerald-300' : 'text-slate-400'">
                  <span class="h-1.5 w-1.5 rounded-full" :class="row.isActive ? 'bg-emerald-500' : 'bg-slate-300'" />
                  {{ row.isActive ? 'Active' : 'Inactive' }}
                </span>
              </td>
              <td class="px-4 py-3.5 text-right">
                <button :disabled="saving" class="rounded-md p-1.5 text-slate-400 hover:bg-slate-100 hover:text-slate-700 dark:hover:bg-slate-800 dark:hover:text-white" aria-label="Edit annual report template" title="Annual report template" @click="openTemplate(row)"><FileText :size="14" /></button>
                <button :disabled="saving" class="rounded-md p-1.5 text-slate-400 hover:bg-slate-100 hover:text-slate-700 dark:hover:bg-slate-800 dark:hover:text-white" aria-label="Edit classification" @click="openEdit(row)"><Pencil :size="14" /></button>
                <button :disabled="saving" class="rounded-md p-1.5 text-slate-400 hover:bg-rose-50 hover:text-rose-600 dark:hover:bg-rose-950/30" aria-label="Delete classification" @click="deleteError = ''; deleteTarget = row"><Trash2 :size="14" /></button>
              </td>
            </tr>
            <tr v-if="!loading && !error && !filtered.length">
              <td colspan="6" class="px-5 py-12 text-center">
                <p class="text-sm font-semibold text-slate-700 dark:text-slate-200">No industry classifications found</p>
                <p class="mt-1 text-xs text-slate-400">Add a classification, or clear the search.</p>
              </td>
            </tr>
          </tbody>
        </table>
      </div>
    </section>

    <div v-if="showForm" class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4" @click.self="!saving && (showForm = false)">
      <section role="dialog" aria-modal="true" aria-labelledby="classification-form-title" class="max-h-[92vh] w-full max-w-[560px] overflow-y-auto rounded-2xl border border-slate-200 bg-white p-6 dark:border-slate-700 dark:bg-[#172321]">
        <div class="flex items-start justify-between">
          <div>
            <h2 id="classification-form-title" class="text-lg font-semibold text-slate-900 dark:text-white">{{ editingId ? 'Edit industry classification' : 'New industry classification' }}</h2>
            <p class="mt-1 text-xs text-slate-500">Businesses are linked to this classification at provisioning, and it selects their annual report template.</p>
          </div>
          <button aria-label="Close dialog" class="rounded-lg p-2 text-slate-400 hover:bg-slate-100 dark:hover:bg-slate-800" :disabled="saving" @click="showForm = false"><X :size="17" /></button>
        </div>
        <form class="mt-5" @submit.prevent="save">
          <fieldset :disabled="saving" class="space-y-4">
            <label class="block">
              <span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Code</span>
              <input v-model="form.code" required pattern="[a-z][a-z0-9\-]{1,39}" maxlength="40" placeholder="general-trading-retail" class="h-10 w-full rounded-lg border border-slate-200 px-3 font-mono text-sm outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
              <span class="mt-1 block text-[10px] text-slate-400">Lowercase letters, digits and hyphens. Used by the API and the template.</span>
            </label>
            <label class="block">
              <span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Name</span>
              <input v-model="form.name" required maxlength="120" placeholder="General Trading &amp; Retail" class="h-10 w-full rounded-lg border border-slate-200 px-3 text-sm outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
            </label>
            <label class="block">
              <span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Description</span>
              <textarea v-model="form.description" rows="3" maxlength="600" class="w-full rounded-lg border border-slate-200 p-2 text-sm outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
            </label>
            <div class="grid gap-4 sm:grid-cols-2">
              <label class="block">
                <span class="mb-1.5 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Sort order</span>
                <input v-model.number="form.sortOrder" type="number" min="-10000" max="10000" class="h-10 w-full rounded-lg border border-slate-200 px-3 text-sm dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
              </label>
              <label class="flex items-end gap-2 pb-2 text-xs font-medium text-slate-600 dark:text-slate-300">
                <input v-model="form.isActive" type="checkbox" class="rounded border-slate-300 text-brand-700" /> Selectable for new businesses
              </label>
            </div>
            <p v-if="saveError" role="alert" class="rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-xs text-rose-700">{{ saveError }}</p>
            <div class="flex justify-end gap-2 border-t border-slate-100 pt-4 dark:border-slate-800">
              <button type="button" class="h-10 rounded-lg border border-slate-200 px-4 text-xs font-semibold text-slate-600 dark:border-slate-700 dark:text-slate-300" @click="showForm = false">Cancel</button>
              <button type="submit" class="inline-flex h-10 items-center gap-2 rounded-lg bg-brand-700 px-4 text-xs font-semibold text-white hover:bg-brand-800"><Check :size="14" />{{ saving ? 'Saving…' : editingId ? 'Save changes' : 'Create classification' }}</button>
            </div>
          </fieldset>
        </form>
      </section>
    </div>

    <div v-if="showTemplate && templateTarget" class="fixed inset-0 z-[70] flex items-start justify-center overflow-y-auto bg-slate-950/40 p-4" @click.self="!templateBusy && (showTemplate = false)">
      <section role="dialog" aria-modal="true" aria-labelledby="template-editor-title" class="my-6 w-full max-w-[1100px] rounded-2xl border border-slate-200 bg-white p-5 dark:border-slate-700 dark:bg-[#172321]">
        <div class="flex flex-wrap items-start justify-between gap-3 border-b border-slate-100 pb-4 dark:border-slate-800">
          <div>
            <h2 id="template-editor-title" class="text-lg font-semibold text-slate-900 dark:text-white">Annual report template · {{ templateTarget.name }}</h2>
            <p class="mt-1 max-w-2xl text-xs text-slate-500">
              The host generic template for this classification. Editing publishes a new version for every tenant business linked to it;
              tenant copies keep their own edits.
              <span v-if="templateVersion">Current version {{ templateVersion }}.</span>
            </p>
          </div>
          <button aria-label="Close template editor" class="rounded-lg p-2 text-slate-400 hover:bg-slate-100 dark:hover:bg-slate-800" :disabled="templateBusy" @click="showTemplate = false"><X :size="17" /></button>
        </div>
        <p v-if="templateError" role="alert" class="mt-3 rounded-lg bg-rose-50 p-2 text-xs text-rose-700">{{ templateError }}</p>
        <p v-if="templateBusy && !templateStructure" class="py-10 text-center text-xs text-slate-400">Loading template…</p>
        <template v-if="templateStructure">
          <div class="mt-4 grid gap-3 sm:grid-cols-2">
            <label class="block">
              <span class="mb-1 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Template name</span>
              <input v-model="templateMeta.name" maxlength="160" class="h-9 w-full rounded-lg border border-slate-200 px-3 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
            </label>
            <label class="block">
              <span class="mb-1 block text-[11px] font-semibold text-slate-600 dark:text-slate-300">Description</span>
              <input v-model="templateMeta.description" maxlength="600" class="h-9 w-full rounded-lg border border-slate-200 px-3 text-xs dark:border-slate-700 dark:bg-slate-900 dark:text-white" />
            </label>
          </div>
          <div class="mt-4">
            <AnnualReportTemplateEditor :model-value="templateStructure" :subject="templateTarget.name" @update:model-value="onTemplateEdited" />
          </div>
        </template>
        <footer class="mt-4 flex flex-wrap items-center justify-between gap-2 border-t border-slate-100 pt-4 dark:border-slate-800">
          <label class="flex items-center gap-2 text-xs text-slate-600 dark:text-slate-300">
            <input v-model="templateMeta.isActive" type="checkbox" class="rounded border-slate-300 text-brand-700" /> Publish to tenants
          </label>
          <div class="flex items-center gap-2">
            <span v-if="templateDirty" class="text-[10px] font-semibold text-amber-700 dark:text-amber-300">Unsaved edits</span>
            <button class="h-9 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 dark:border-slate-700 dark:text-slate-300" :disabled="templateBusy" @click="showTemplate = false">Cancel</button>
            <button class="inline-flex h-9 items-center gap-2 rounded-lg bg-brand-700 px-4 text-xs font-semibold text-white disabled:opacity-40" :disabled="templateBusy || !templateStructure" @click="saveTemplate">
              <Check :size="14" /> {{ templateBusy ? 'Saving…' : 'Save template' }}
            </button>
          </div>
        </footer>
      </section>
    </div>

    <div v-if="deleteTarget" class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4" @click.self="!saving && (deleteTarget = null)">
      <section role="dialog" aria-modal="true" aria-labelledby="classification-delete-title" class="w-full max-w-[440px] rounded-2xl border border-slate-200 bg-white p-6 dark:border-slate-700 dark:bg-[#172321]">
        <h2 id="classification-delete-title" class="text-base font-semibold text-slate-900 dark:text-white">Delete industry classification?</h2>
        <p class="mt-2 text-sm text-slate-500">
          Soft-delete {{ deleteTarget.name }} together with its host generic annual report template? A classification linked to live
          businesses cannot be deleted; reclassify those businesses first.
        </p>
        <p v-if="deleteError" role="alert" class="mt-3 text-sm text-rose-600">{{ deleteError }}</p>
        <div class="mt-5 flex justify-end gap-2">
          <button class="h-9 rounded-lg border border-slate-200 px-3 text-xs font-semibold text-slate-600 dark:border-slate-700 dark:text-slate-300" :disabled="saving" @click="deleteTarget = null">Cancel</button>
          <button class="h-9 rounded-lg bg-rose-600 px-3 text-xs font-semibold text-white disabled:opacity-40" :disabled="saving" @click="remove">{{ saving ? 'Deleting…' : 'Delete classification' }}</button>
        </div>
      </section>
    </div>
  </div>
</template>
