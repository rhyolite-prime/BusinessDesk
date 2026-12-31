<script setup lang="ts">
import { Info, Loader2, Percent, RefreshCw, Save, ShieldCheck } from '@lucide/vue'
import { computeFloatFee, formatMoney, type FloatFee } from '../../features/payroll/processing'

const toast = useToast()

const fee = ref<FloatFee | null>(null)
const loading = ref(false)
const saving = ref(false)
const error = ref('')
const saved = ref('')

const form = reactive({
  feePercentage: '3.5',
  minimumFee: '0',
  maximumFee: '0',
  notes: '',
})

const samples = [1000, 10000, 50000]

function hydrate(value: FloatFee) {
  fee.value = value
  form.feePercentage = String(value.feePercentage ?? 3.5)
  form.minimumFee = String(value.minimumFee ?? 0)
  form.maximumFee = String(value.maximumFee ?? 0)
  form.notes = value.notes || ''
}

async function load() {
  loading.value = true
  error.value = ''
  try {
    hydrate(await $fetch<FloatFee>('/api/host/payroll-float-fee', { retry: 0, timeout: 15000 }))
  } catch (e: any) {
    error.value = e?.data?.statusMessage || 'Could not load the payroll float fee.'
  } finally {
    loading.value = false
  }
}

async function save() {
  error.value = ''
  saved.value = ''
  const percentage = Number(form.feePercentage)
  if (!Number.isFinite(percentage) || percentage < 0 || percentage > 100) {
    error.value = 'Enter a fee percentage between 0 and 100.'
    return
  }
  const minimum = Number(form.minimumFee || 0)
  const maximum = Number(form.maximumFee || 0)
  if (!Number.isFinite(minimum) || minimum < 0 || !Number.isFinite(maximum) || maximum < 0) {
    error.value = 'Minimum and maximum fees cannot be negative.'
    return
  }
  if (maximum > 0 && maximum < minimum) {
    error.value = 'The maximum fee must be at least the minimum fee.'
    return
  }
  saving.value = true
  try {
    const result = await $fetch<{ feePercentage: number; message?: string }>('/api/host/payroll-float-fee', {
      method: 'PUT',
      body: {
        feePercentage: percentage,
        minimumFee: minimum,
        maximumFee: maximum,
        notes: form.notes.trim(),
      },
      retry: 0,
      timeout: 20000,
    })
    saved.value = result?.message || `Float funding fee updated to ${percentage}%.`
    toast.success('Fee updated', saved.value)
    await load()
  } catch (e: any) {
    error.value = e?.data?.statusMessage || 'Could not update the fee.'
  } finally {
    saving.value = false
  }
}

const preview = computed(() =>
  samples.map(topUp => ({
    topUp,
    ...computeFloatFee(
      topUp,
      Number(form.feePercentage) || 0,
      Number(form.minimumFee) || 0,
      Number(form.maximumFee) || 0,
    ),
  })),
)

onMounted(load)
</script>

<template>
  <div class="space-y-6">
    <PageHeader
      title="Payroll float fee"
      subtitle="The platform's transaction fee on every payroll float top-up, applied to every tenant."
      icon="wallet"
    >
      <BaseButton variant="secondary" size="sm" :disabled="loading" @click="load">
        <RefreshCw :size="14" :class="loading ? 'animate-spin' : ''" /> Refresh
      </BaseButton>
    </PageHeader>

    <div v-if="loading && !fee" class="flex items-center gap-2 rounded-xl border border-line bg-surface px-4 py-8 text-sm text-ink-faint">
      <Loader2 :size="16" class="animate-spin" /> Loading the current fee…
    </div>

    <template v-else>
      <p v-if="error" class="rounded-lg border border-rose-200 bg-rose-50 px-4 py-3 text-xs text-rose-900">{{ error }}</p>
      <p v-if="saved" class="rounded-lg border border-emerald-200 bg-emerald-50 px-4 py-3 text-xs text-emerald-900">{{ saved }}</p>

      <section class="grid grid-cols-1 gap-5 lg:grid-cols-[minmax(0,1fr)_minmax(0,1fr)]">
        <article class="rounded-xl border border-line bg-surface p-5 shadow-sm sm:p-6">
          <div class="flex items-center gap-2">
            <span class="grid h-9 w-9 place-items-center rounded-lg bg-primary-soft text-primary"><Percent :size="16" /></span>
            <div>
              <h2 class="text-sm font-semibold text-ink">Funding fee rules</h2>
              <p class="text-[11px] text-ink-faint">Stored once for the platform; tenants cannot override it.</p>
            </div>
          </div>

          <div class="mt-5 grid grid-cols-1 gap-4 sm:grid-cols-2">
            <FormField label="Fee percentage" required hint="Charged on the top-up amount">
              <TextInput v-model="form.feePercentage" type="number" min="0" max="100" step="0.0001" />
            </FormField>
            <FormField label="Minimum fee" hint="0 = no minimum">
              <TextInput v-model="form.minimumFee" type="number" min="0" step="0.01" />
            </FormField>
            <FormField label="Maximum fee" hint="0 = no cap">
              <TextInput v-model="form.maximumFee" type="number" min="0" step="0.01" />
            </FormField>
            <FormField label="Effective from" hint="Changes apply to the next top-up">
              <TextInput :model-value="fee?.updatedAt ? new Date(fee.updatedAt).toISOString().slice(0, 10) : '—'" disabled />
            </FormField>
          </div>
          <FormField label="Internal note" class="mt-4">
            <TextareaInput v-model="form.notes" :rows="2" placeholder="Why this rate was set, approved by, review date…" />
          </FormField>

          <div class="mt-5 flex flex-wrap items-center gap-2">
            <BaseButton :loading="saving" @click="save"><Save :size="15" /> Save fee</BaseButton>
            <span class="flex items-center gap-1.5 text-[11px] text-ink-faint">
              <ShieldCheck :size="13" /> Only host administrators can change this rate.
            </span>
          </div>
        </article>

        <article class="rounded-xl border border-line bg-surface p-5 shadow-sm sm:p-6">
          <h2 class="text-sm font-semibold text-ink">What tenants will be charged</h2>
          <p class="mt-1 text-[11px] leading-5 text-ink-faint">
            A tenant is debited the amount plus the fee; the float is credited with the amount only.
          </p>
          <table class="mt-4 min-w-full text-left text-xs">
            <thead class="border-b border-line text-[10px] uppercase tracking-wide text-ink-faint">
              <tr>
                <th class="px-2 py-2">Top-up</th>
                <th class="px-2 py-2 text-right">Fee</th>
                <th class="px-2 py-2 text-right">Total charged</th>
                <th class="px-2 py-2 text-right">Float credit</th>
              </tr>
            </thead>
            <tbody>
              <tr v-for="row in preview" :key="row.topUp" class="border-b border-line/70">
                <td class="px-2 py-2 font-medium text-ink">{{ formatMoney(row.topUp) }}</td>
                <td class="px-2 py-2 text-right">{{ formatMoney(row.fee) }}</td>
                <td class="px-2 py-2 text-right font-semibold">{{ formatMoney(row.total) }}</td>
                <td class="px-2 py-2 text-right">{{ formatMoney(row.topUp) }}</td>
              </tr>
            </tbody>
          </table>
          <div class="mt-4 flex items-start gap-2 rounded-lg border border-line bg-canvas/60 px-3 py-2 text-[11px] leading-5 text-ink-soft">
            <Info :size="13" class="mt-0.5 shrink-0" />
            <span>
              Minimum and maximum fees clamp the calculated percentage. Raise the fee carefully: every tenant's existing
              float balance stays untouched, but future top-ups cost more.
            </span>
          </div>
        </article>
      </section>
    </template>
  </div>
</template>
