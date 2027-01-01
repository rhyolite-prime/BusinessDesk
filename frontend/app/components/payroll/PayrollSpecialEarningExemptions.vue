<script setup lang="ts">
import { Plus, X } from '@lucide/vue'

// Exemption editor for special earnings. Every employee starts included
// (there are no exemption rows by default); each added row excludes the
// matching employees by category, salary grade/notch or manual selection.

interface Exemption {
  scope: 'category' | 'grade' | 'notch' | 'employee'
  referenceId: string
  referenceName?: string
}
interface Option {
  id: string
  label: string
  notches?: Array<{ id: string; notch: string }>
}

const props = defineProps<{
  modelValue: Exemption[]
  categories: Option[]
  grades: Option[]
  employees: Option[]
  disabled?: boolean
}>()
const emit = defineEmits<{ (e: 'update:modelValue', value: Exemption[]): void }>()

const scope = ref<'category' | 'grade-notch' | 'employee'>('category')
const categoryId = ref('')
const gradeId = ref('')
const notchId = ref('')
const employeeId = ref('')
const error = ref('')

const notches = computed(() => props.grades.find((g) => g.id === gradeId.value)?.notches || [])

function add() {
  error.value = ''
  if (scope.value === 'category') {
    if (!categoryId.value) { error.value = 'Select a category to exempt.'; return }
    push({ scope: 'category', referenceId: categoryId.value })
    categoryId.value = ''
  } else if (scope.value === 'grade-notch') {
    if (!notchId.value) { error.value = 'Select the salary notch to exempt.'; return }
    push({ scope: 'notch', referenceId: notchId.value })
    notchId.value = ''
  } else {
    if (!employeeId.value) { error.value = 'Select an employee to exempt.'; return }
    push({ scope: 'employee', referenceId: employeeId.value })
    employeeId.value = ''
  }
}

function push(exemption: Exemption) {
  if (props.modelValue.some((row) => row.scope === exemption.scope && row.referenceId === exemption.referenceId)) {
    error.value = 'That exemption is already on the list.'
    return
  }
  emit('update:modelValue', [...props.modelValue, exemption])
}

function remove(index: number) {
  const next = [...props.modelValue]
  next.splice(index, 1)
  emit('update:modelValue', next)
}

function nameFor(exemption: Exemption): string {
  const options = exemption.scope === 'category'
    ? props.categories
    : exemption.scope === 'employee'
      ? props.employees
      : props.grades.flatMap((g) => g.notches || []).map((n) => ({ id: n.id, label: n.notch }))
  const stored = props.modelValue.find((row) => row.referenceId === exemption.referenceId)?.referenceName
  if (stored) return stored
  return options.find((option) => option.id === exemption.referenceId)?.label
    || exemption.referenceName
    || exemption.referenceId
}

const scopeLabel = (exemption: Exemption) =>
  exemption.scope === 'category' ? 'Category' : exemption.scope === 'grade' ? 'Grade' : exemption.scope === 'notch' ? 'Notch' : 'Employee'

watch(gradeId, () => { notchId.value = '' })
</script>

<template>
  <div class="space-y-3">
    <div class="flex flex-wrap items-end gap-2 rounded-lg border border-slate-200 bg-slate-50/60 p-3 dark:border-slate-800 dark:bg-slate-900/40">
      <label class="text-xs font-semibold text-slate-600 dark:text-slate-300">Exempt by
        <select v-model="scope" :disabled="disabled" class="mt-1 block w-44 rounded-lg border border-slate-200 bg-white px-3 py-2 text-sm dark:border-slate-700 dark:bg-[#15201e]">
          <option value="category">Employee category</option>
          <option value="grade-notch">Salary grade &amp; notch</option>
          <option value="employee">Individual employees</option>
        </select>
      </label>
      <label v-if="scope === 'category'" class="min-w-[220px] text-xs font-semibold text-slate-600 dark:text-slate-300">Category
        <select v-model="categoryId" :disabled="disabled" class="mt-1 block w-full rounded-lg border border-slate-200 bg-white px-3 py-2 text-sm dark:border-slate-700 dark:bg-[#15201e]">
          <option value="">Select a category</option>
          <option v-for="category in categories" :key="category.id" :value="category.id">{{ category.label }}</option>
        </select>
      </label>
      <template v-if="scope === 'grade-notch'">
        <label class="min-w-[180px] text-xs font-semibold text-slate-600 dark:text-slate-300">Salary grade
          <select v-model="gradeId" :disabled="disabled" class="mt-1 block w-full rounded-lg border border-slate-200 bg-white px-3 py-2 text-sm dark:border-slate-700 dark:bg-[#15201e]">
            <option value="">Select a grade</option>
            <option v-for="grade in grades" :key="grade.id" :value="grade.id">{{ grade.label }}</option>
          </select>
        </label>
        <label class="min-w-[180px] text-xs font-semibold text-slate-600 dark:text-slate-300">Notch
          <select v-model="notchId" :disabled="disabled || !gradeId" class="mt-1 block w-full rounded-lg border border-slate-200 bg-white px-3 py-2 text-sm disabled:opacity-50 dark:border-slate-700 dark:bg-[#15201e]">
            <option value="">Select a notch</option>
            <option v-for="notch in notches" :key="notch.id" :value="notch.id">{{ notch.notch }}</option>
          </select>
        </label>
      </template>
      <label v-if="scope === 'employee'" class="min-w-[240px] flex-1 text-xs font-semibold text-slate-600 dark:text-slate-300">Employee
        <AccountControlPicker show-label portal class="mt-1" label="Employee" kind="employees" :model-value="employeeId" :options="employees.map(option => ({ id: option.id, label: option.label, type: 'Employees' }))" :disabled="disabled" @update:model-value="value => { employeeId = value }" />
      </label>
      <button type="button" :disabled="disabled" class="inline-flex h-9 items-center gap-1.5 rounded-lg border border-slate-200 bg-white px-3 text-xs font-semibold text-slate-700 hover:bg-slate-100 disabled:opacity-50 dark:border-slate-700 dark:bg-[#15201e] dark:text-slate-200" @click="add"><Plus :size="14" /> Exempt</button>
    </div>
    <p class="text-[11px] text-slate-500 dark:text-slate-400">With no exemptions every eligible employee is included. Exempting here removes those employees from this earning; everything else stays in.</p>
    <p v-if="error" role="alert" class="text-xs text-rose-600">{{ error }}</p>
    <div v-if="modelValue.length" class="flex flex-wrap gap-2">
      <span v-for="(exemption, index) in modelValue" :key="`${exemption.scope}-${exemption.referenceId}`" class="inline-flex items-center gap-1.5 rounded-full bg-amber-50 py-1 pl-3 pr-1.5 text-[11px] font-medium text-amber-800 dark:bg-amber-900/30 dark:text-amber-200">
        <span class="text-[10px] uppercase tracking-wide opacity-70">{{ scopeLabel(exemption) }}</span>
        {{ nameFor(exemption) }}
        <button type="button" :disabled="disabled" class="rounded-full p-0.5 hover:bg-amber-100 disabled:opacity-40 dark:hover:bg-amber-900/50" :aria-label="`Remove exemption ${nameFor(exemption)}`" @click="remove(index)"><X :size="12" /></button>
      </span>
    </div>
    <p v-else class="text-[11px] font-medium text-emerald-700 dark:text-emerald-300">All employees are included.</p>
  </div>
</template>
