<script setup lang="ts">
import {
  CalendarClock,
  CalendarDays,
  Check,
  Loader2,
  Pause,
  Pencil,
  Play,
  Plus,
  RefreshCw,
  Trash2,
  Wand2,
  X,
} from '@lucide/vue'
import {
  PERIOD_OFFSET_OPTIONS,
  WEEKDAY_LABELS,
  emptyScheduleDraft,
  formatDateTime,
  normalizeRunTime,
  payablePeriodLabel,
  quartzCronPreview,
  scheduleDraftFrom,
  schedulePayload,
  scheduleSummary,
  validateScheduleDraft,
  type PayrollSchedule,
  type ScheduleDraft,
} from '../../features/payroll/processing'

const request = useRequestFetch()
const toast = useToast()
const { businessId, ensureBusiness } = useActiveBusiness()

function withBusiness(url: string): string {
  const separator = url.includes('?') ? '&' : '?'
  return `${url}${separator}accountingUnitId=${encodeURIComponent(businessId.value)}`
}
function scoped<T>(url: string, options?: Record<string, any>): Promise<T> {
  return (request as any)(withBusiness(url), options)
}

const schedules = ref<PayrollSchedule[]>([])
const loading = ref(false)
const loadError = ref('')
const actionError = ref('')
const notice = ref('')

const dialogOpen = ref(false)
const editingId = ref('')
const formError = ref('')
const saving = ref(false)
const draft = reactive<ScheduleDraft>(emptyScheduleDraft())
const newDate = ref('')

const deleteTarget = ref<PayrollSchedule | null>(null)
const deleting = ref(false)
const busyId = ref('')

const frequencyOptions = [
  { value: 'monthly', label: 'Monthly' },
  { value: 'weekly', label: 'Weekly' },
  { value: 'quarterly', label: 'Quarterly' },
  { value: 'annually', label: 'Annually' },
]
const modeOptions = [
  { value: 'once', label: 'Specific date(s)' },
  { value: 'recurring', label: 'Recurring' },
]
const weekdayOptions = WEEKDAY_LABELS.map((label, index) => ({ value: String(index), label }))
const dayOptions = Array.from({ length: 28 }, (_, index) => ({
  value: String(index + 1),
  label: String(index + 1),
}))
const intervalOptions = Array.from({ length: 24 }, (_, index) => ({
  value: String(index + 1),
  label: index === 0 ? '1 (every period)' : String(index + 1),
}))

const previewSummary = computed(() => scheduleSummary({ ...draft, id: 'draft' } as PayrollSchedule))
const previewCron = computed(() => quartzCronPreview(draft))
const firstRunDate = computed(() =>
  draft.mode === 'once' ? draft.runDates[0] || draft.startsOn : draft.startsOn,
)
const paidPeriod = computed(() => (firstRunDate.value ? payablePeriodLabel(firstRunDate.value, draft.periodOffset) : ''))

function statusTone(status: string) {
  return status === 'active' ? 'green' : status === 'paused' ? 'amber' : status === 'completed' ? 'blue' : 'gray'
}

async function load() {
  if (!businessId.value) return
  loading.value = true
  loadError.value = ''
  try {
    const result = await scoped<{ data?: PayrollSchedule[] }>('/api/payroll-processing/schedules', {
      query: { accountingUnitId: businessId.value },
      timeout: 20000,
      retry: 0,
    })
    schedules.value = result?.data ?? []
  } catch (error: any) {
    loadError.value = error?.data?.statusMessage || 'Could not load the payroll schedules.'
    schedules.value = []
  } finally {
    loading.value = false
  }
}

function openCreate() {
  Object.assign(draft, emptyScheduleDraft())
  editingId.value = ''
  formError.value = ''
  newDate.value = ''
  dialogOpen.value = true
}

function openEdit(schedule: PayrollSchedule) {
  Object.assign(draft, scheduleDraftFrom(schedule))
  editingId.value = schedule.id
  formError.value = ''
  newDate.value = ''
  dialogOpen.value = true
}

function addDate() {
  const value = newDate.value
  if (!/^\d{4}-\d{2}-\d{2}$/.test(value)) {
    formError.value = 'Pick a valid date.'
    return
  }
  if (draft.runDates.includes(value)) {
    formError.value = 'That date is already on the list.'
    return
  }
  draft.runDates = [...draft.runDates, value].sort()
  newDate.value = ''
  formError.value = ''
}

function removeDate(value: string) {
  draft.runDates = draft.runDates.filter(date => date !== value)
}

async function save() {
  const problem = validateScheduleDraft(draft)
  if (problem) {
    formError.value = problem
    return
  }
  saving.value = true
  formError.value = ''
  try {
    const body = schedulePayload(draft)
    if (editingId.value) {
      await scoped(`/api/payroll-processing/schedules/${encodeURIComponent(editingId.value)}`, {
        method: 'PUT',
        body,
        query: { accountingUnitId: businessId.value },
        timeout: 20000,
        retry: 0,
      })
      toast.success('Schedule updated', previewSummary.value)
    } else {
      await scoped('/api/payroll-processing/schedules', {
        method: 'POST',
        body,
        query: { accountingUnitId: businessId.value },
        timeout: 20000,
        retry: 0,
      })
      toast.success('Schedule created', previewSummary.value)
    }
    dialogOpen.value = false
    await load()
  } catch (error: any) {
    formError.value = error?.data?.statusMessage || 'Could not save the schedule.'
  } finally {
    saving.value = false
  }
}

async function toggleStatus(schedule: PayrollSchedule) {
  busyId.value = schedule.id
  actionError.value = ''
  try {
    const next = schedule.status === 'active' ? 'paused' : 'active'
    const body = { ...schedulePayload(scheduleDraftFrom(schedule)), status: next }
    await scoped(`/api/payroll-processing/schedules/${encodeURIComponent(schedule.id)}`, {
      method: 'PUT',
      body,
      query: { accountingUnitId: businessId.value },
      timeout: 20000,
      retry: 0,
    })
    toast.success(next === 'active' ? 'Schedule resumed' : 'Schedule paused', schedule.name)
    await load()
  } catch (error: any) {
    actionError.value = error?.data?.statusMessage || 'Could not change the schedule status.'
  } finally {
    busyId.value = ''
  }
}

async function runNow(schedule: PayrollSchedule) {
  busyId.value = schedule.id
  actionError.value = ''
  notice.value = ''
  try {
    const result = await scoped<Record<string, any>>(
      `/api/payroll-processing/schedules/${encodeURIComponent(schedule.id)}/run-now`,
      { method: 'POST', body: {}, query: { accountingUnitId: businessId.value }, timeout: 120000, retry: 0 },
    )
    const period = result?.period || result?.run?.period || ''
    notice.value = `Ran “${schedule.name}”${period ? ` for ${period}` : ''}. Open Process Pay to review and post it.`
    toast.success('Scheduled payroll processed', notice.value)
    await load()
  } catch (error: any) {
    actionError.value = error?.data?.statusMessage || 'The scheduled payroll could not run.'
    toast.error('Run failed', actionError.value)
  } finally {
    busyId.value = ''
  }
}

async function remove() {
  if (!deleteTarget.value) return
  deleting.value = true
  try {
    await scoped(`/api/payroll-processing/schedules/${encodeURIComponent(deleteTarget.value.id)}`, {
      method: 'DELETE',
      query: { accountingUnitId: businessId.value },
      timeout: 20000,
      retry: 0,
    })
    toast.success('Schedule deleted', deleteTarget.value.name)
    deleteTarget.value = null
    await load()
  } catch (error: any) {
    actionError.value = error?.data?.statusMessage || 'Could not delete the schedule.'
  } finally {
    deleting.value = false
  }
}

watch(() => draft.mode, (mode) => {
  if (mode === 'recurring' && !draft.startsOn && draft.runDates.length) draft.startsOn = draft.runDates[0] as string
})

onMounted(async () => {
  await ensureBusiness()
  if (businessId.value) await load()
})
</script>

<template>
  <div class="space-y-6">
    <PageHeader
      title="Payroll Schedule"
      subtitle="Run payroll automatically on specific dates or on a recurring cadence."
      icon="calendar"
    >
      <BaseButton to="/payroll" variant="secondary" size="sm">
        <CalendarDays :size="14" /> Dashboard
      </BaseButton>
      <BaseButton variant="secondary" size="sm" :disabled="loading" @click="load">
        <RefreshCw :size="14" :class="loading ? 'animate-spin' : ''" /> Refresh
      </BaseButton>
      <BaseButton size="sm" @click="openCreate"><Plus :size="15" /> New schedule</BaseButton>
    </PageHeader>

    <section class="flex items-start gap-3 rounded-xl border border-blue-200 bg-blue-50/80 px-4 py-3">
      <CalendarClock :size="16" class="mt-0.5 shrink-0 text-blue-700" />
      <div class="text-[11px] leading-5 text-blue-900">
        <p class="font-semibold">How scheduled runs work</p>
        <p class="mt-0.5">
          A due schedule re-runs payroll for its pay period using exactly the same engine as Process Pay: the month's live
          results are soft-deleted and recalculated. Posting to the ledger and paying salaries stay manual unless the schedule
          is set to pay automatically.
        </p>
      </div>
    </section>

    <p v-if="loadError" class="rounded-lg border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-900">{{ loadError }}</p>
    <p v-if="actionError" class="rounded-lg border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-900">{{ actionError }}</p>
    <p v-if="notice" class="rounded-lg border border-emerald-200 bg-emerald-50 px-4 py-3 text-xs text-emerald-900">{{ notice }}</p>

    <div v-if="loading" class="flex items-center gap-2 rounded-xl border border-line bg-surface px-4 py-8 text-sm text-ink-faint">
      <Loader2 :size="16" class="animate-spin" /> Loading schedules…
    </div>

    <EmptyState
      v-else-if="!schedules.length"
      title="No payroll schedules yet"
      message="Create a schedule so payroll is calculated on pay day even when nobody is at a desk."
      icon="calendar"
    >
      <BaseButton size="sm" @click="openCreate"><Plus :size="15" /> Create the first schedule</BaseButton>
    </EmptyState>

    <div v-else class="grid grid-cols-1 gap-4 lg:grid-cols-2">
      <article v-for="schedule in schedules" :key="schedule.id" class="rounded-xl border border-line bg-surface p-5 shadow-sm">
        <div class="flex flex-wrap items-start justify-between gap-2">
          <div class="min-w-0">
            <div class="flex items-center gap-2">
              <h2 class="truncate text-sm font-semibold text-ink">{{ schedule.name }}</h2>
              <Badge :tone="statusTone(schedule.status)" dot size="sm">{{ schedule.status }}</Badge>
            </div>
            <p class="mt-1 text-[11px] leading-5 text-ink-soft">{{ scheduleSummary(schedule) }}</p>
          </div>
          <div class="flex gap-1">
            <button
              type="button"
              class="rounded-md p-1.5 text-ink-faint transition hover:bg-canvas hover:text-primary"
              :aria-label="`Edit ${schedule.name}`"
              title="Edit schedule"
              @click="openEdit(schedule)"
            >
              <Pencil :size="14" />
            </button>
            <button
              type="button"
              class="rounded-md p-1.5 text-ink-faint transition hover:bg-rose-50 hover:text-rose-600"
              :aria-label="`Delete ${schedule.name}`"
              title="Delete schedule"
              @click="deleteTarget = schedule"
            >
              <Trash2 :size="14" />
            </button>
          </div>
        </div>

        <dl class="mt-4 grid grid-cols-2 gap-3 text-[11px]">
          <div class="rounded-lg border border-line px-3 py-2">
            <dt class="font-semibold uppercase tracking-wide text-ink-faint">Next run (UTC)</dt>
            <dd class="mt-1 font-medium text-ink">{{ formatDateTime(schedule.nextRunAt) }}</dd>
          </div>
          <div class="rounded-lg border border-line px-3 py-2">
            <dt class="font-semibold uppercase tracking-wide text-ink-faint">Pays</dt>
            <dd class="mt-1 font-medium text-ink">{{ schedule.runDates.length && schedule.mode === 'once' ? schedule.runDates[0] : payablePeriodLabel(schedule.nextRunAt || schedule.startsOn || new Date().toISOString(), schedule.periodOffset) || '—' }}</dd>
          </div>
          <div class="rounded-lg border border-line px-3 py-2">
            <dt class="font-semibold uppercase tracking-wide text-ink-faint">Last run</dt>
            <dd class="mt-1 font-medium text-ink">{{ formatDateTime(schedule.lastRunAt) }}</dd>
          </div>
          <div class="rounded-lg border border-line px-3 py-2">
            <dt class="font-semibold uppercase tracking-wide text-ink-faint">Last result</dt>
            <dd class="mt-1 font-medium text-ink">{{ schedule.lastRunStatus || '—' }}</dd>
          </div>
        </dl>

        <p v-if="schedule.lastRunMessage" class="mt-2 line-clamp-2 text-[11px] text-ink-faint">{{ schedule.lastRunMessage }}</p>

        <div class="mt-4 flex flex-wrap items-center gap-2">
          <BaseButton size="sm" :disabled="busyId === schedule.id" @click="runNow(schedule)">
            <Play :size="13" /> Run now
          </BaseButton>
          <BaseButton
            v-if="schedule.status !== 'cancelled' && schedule.status !== 'completed'"
            variant="secondary"
            size="sm"
            :disabled="busyId === schedule.id"
            @click="toggleStatus(schedule)"
          >
            <component :is="schedule.status === 'active' ? Pause : Play" :size="13" />
            {{ schedule.status === 'active' ? 'Pause' : 'Resume' }}
          </BaseButton>
          <Badge :tone="schedule.schedulerJobId ? 'green' : 'gray'" size="sm">
            {{ schedule.schedulerJobId ? 'Registered with scheduler' : 'Not registered yet' }}
          </Badge>
          <span v-if="schedule.quartzSchedule" class="text-[10px] font-mono text-ink-faint">cron {{ schedule.quartzSchedule }}</span>
        </div>
      </article>
    </div>

    <ModalShell
      :open="dialogOpen"
      :title="editingId ? 'Edit payroll schedule' : 'New payroll schedule'"
      subtitle="Dates and times are interpreted in UTC"
      width="max-w-3xl"
      @close="dialogOpen = false"
    >
      <form class="space-y-4" @submit.prevent="save">
        <div class="grid grid-cols-1 gap-4 sm:grid-cols-2">
          <FormField label="Schedule name" required class="sm:col-span-2">
            <TextInput v-model="draft.name" placeholder="e.g. Monthly salaries" />
          </FormField>
          <FormField label="Type" required>
            <SelectInput v-model="draft.mode" :options="modeOptions" />
          </FormField>
          <FormField label="Run time (UTC)" required hint="24-hour clock, e.g. 08:30">
            <TextInput v-model="draft.runTime" placeholder="08:00" />
          </FormField>
        </div>

        <div v-if="draft.mode === 'once'" class="rounded-lg border border-line p-4">
          <p class="text-xs font-semibold text-ink">Dates to run payroll</p>
          <div class="mt-3 flex flex-wrap items-end gap-2">
            <FormField label="Add a date">
              <TextInput v-model="newDate" type="date" />
            </FormField>
            <BaseButton variant="secondary" size="sm" @click="addDate"><Plus :size="13" /> Add</BaseButton>
          </div>
          <ul class="mt-3 flex flex-wrap gap-2">
            <li v-for="date in draft.runDates" :key="date" class="inline-flex items-center gap-1 rounded-full bg-canvas px-2.5 py-1 text-[11px] font-medium text-ink">
              {{ date }}
              <button type="button" class="text-ink-faint hover:text-rose-600" :aria-label="`Remove ${date}`" @click="removeDate(date)">
                <X :size="12" />
              </button>
            </li>
            <li v-if="!draft.runDates.length" class="text-[11px] text-ink-faint">No dates yet.</li>
          </ul>
        </div>

        <div v-else class="grid grid-cols-1 gap-4 sm:grid-cols-2">
          <FormField label="Repeat" required>
            <SelectInput v-model="draft.frequency" :options="frequencyOptions" />
          </FormField>
          <FormField label="Every" required hint="1–24 times the repeat unit">
            <SelectInput v-model="draft.intervalCount" :options="intervalOptions" />
          </FormField>
          <FormField v-if="draft.frequency === 'weekly'" label="Weekday" required>
            <SelectInput v-model="draft.weekday" :options="weekdayOptions" />
          </FormField>
          <FormField v-else label="Day of the month" required hint="1–28 keeps every month valid">
            <SelectInput v-model="draft.dayOfMonth" :options="dayOptions" />
          </FormField>
          <FormField label="First run on" required>
            <TextInput v-model="draft.startsOn" type="date" />
          </FormField>
          <FormField label="Stop repeating after" hint="Leave empty to run indefinitely">
            <TextInput v-model="draft.endsOn" type="date" />
          </FormField>
        </div>

        <div class="grid grid-cols-1 gap-4 sm:grid-cols-2">
          <FormField label="Payroll period to process" required>
            <SelectInput v-model="draft.periodOffset" :options="PERIOD_OFFSET_OPTIONS" />
          </FormField>
          <FormField label="Notify on failure (email)">
            <TextInput v-model="draft.notifyEmail" type="email" placeholder="payroll@company.com" />
          </FormField>
        </div>

        <div class="space-y-2 rounded-lg border border-line bg-canvas/50 p-4">
          <label class="flex items-start gap-2.5 text-xs text-ink">
            <input v-model="draft.requireChecklist" type="checkbox" class="mt-0.5 h-4 w-4 rounded border-line text-primary" />
            <span>
              <span class="font-semibold">Require the pre-payroll checklist</span>
              <span class="mt-0.5 block text-[11px] text-ink-faint">Skip the run when a blocking dependency (statutory rates, missing accounts) is unresolved.</span>
            </span>
          </label>
          <label class="flex items-start gap-2.5 text-xs text-ink">
            <input v-model="draft.autoPayout" type="checkbox" class="mt-0.5 h-4 w-4 rounded border-line text-primary" />
            <span>
              <span class="font-semibold">Pay salaries from the float automatically</span>
              <span class="mt-0.5 block text-[11px] text-ink-faint">Only runs when the float balance covers the net pay and the run is already posted.</span>
            </span>
          </label>
        </div>

        <div class="rounded-lg border border-primary/20 bg-primary-soft/40 px-4 py-3">
          <p class="flex items-center gap-2 text-xs font-semibold text-ink"><Wand2 :size="14" /> {{ previewSummary }}</p>
          <p class="mt-1 text-[11px] text-ink-soft">
            Pays <span class="font-semibold text-ink">{{ paidPeriod || '—' }}</span>
            <span v-if="previewCron"> · scheduler cron <span class="font-mono">{{ previewCron }}</span></span>
          </p>
        </div>
        <p v-if="formError" class="rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-[11px] text-rose-900">{{ formError }}</p>
      </form>
      <template #footer>
        <BaseButton variant="ghost" size="sm" @click="dialogOpen = false">Cancel</BaseButton>
        <BaseButton size="sm" :loading="saving" @click="save">
          <Check :size="14" /> {{ editingId ? 'Save changes' : 'Create schedule' }}
        </BaseButton>
      </template>
    </ModalShell>

    <ConfirmDialog
      :open="Boolean(deleteTarget)"
      title="Delete payroll schedule"
      :message="`Delete “${deleteTarget?.name}”? Payroll runs already produced by it are kept.`"
      confirm-label="Delete schedule"
      tone="danger"
      :loading="deleting"
      @confirm="remove"
      @cancel="deleteTarget = null"
    />
  </div>
</template>
