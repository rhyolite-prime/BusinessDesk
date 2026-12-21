<script setup lang="ts">
import type { ReconciliationHistorySaveInput, ReconciliationResult } from '~/features/reconciliation/types'

const props = defineProps<{
  result: ReconciliationResult
}>()

const emit = defineEmits<{
  cancel: []
  saved: []
}>()

const { businessId } = useActiveBusiness()
const name = ref('')
const saving = ref(false)
const errorMessage = ref('')
const nameInput = ref<HTMLInputElement | null>(null)
const toast = useToast()

async function save() {
  errorMessage.value = ''
  const activityName = name.value.trim()
  if (activityName.length < 3 || activityName.length > 120) {
    errorMessage.value = 'Enter an activity name between 3 and 120 characters.'
    return
  }

  saving.value = true
  try {
    const payload: ReconciliationHistorySaveInput = {
      name: activityName,
      result: props.result,
      // Stamp the snapshot with the active business (multi-business workspace).
      ...(businessId.value ? { accountingUnitId: businessId.value } : {}),
    }
    await $fetch('/api/reconciliation/history', {
      method: 'POST',
      body: payload,
    })
    name.value = ''
    emit('saved')
    toast.success('Reconciliation activity saved', 'You can now view its differences and statement from Reconciliation history.')
  } catch (error: any) {
    errorMessage.value = error?.data?.statusMessage || error?.data?.error?.message || (typeof error?.data?.error === 'string' ? error.data.error : '') || error?.message || 'Unable to save this reconciliation activity.'
  } finally {
    saving.value = false
  }
}

onMounted(() => nameInput.value?.focus())
</script>

<template>
  <div class="fixed inset-0 z-[70] flex items-center justify-center p-4" role="dialog" aria-modal="true" aria-labelledby="save-reconciliation-title" @keydown.esc="!saving && emit('cancel')">
    <button class="absolute inset-0 bg-slate-950/50" aria-label="Close save dialog" :disabled="saving" @click="emit('cancel')" />
    <form class="relative w-full max-w-md rounded-xl border border-slate-200 bg-white p-6 shadow-xl" @submit.prevent="save">
      <div class="mb-5">
        <h2 id="save-reconciliation-title" class="text-lg font-semibold text-slate-900">Save reconciliation activity</h2>
        <p class="mt-1 text-sm text-slate-500">Give this reconciliation a name so you can find its saved differences and statement later.</p>
      </div>
      <label for="reconciliation-activity-name" class="mb-1.5 block text-sm font-medium text-slate-700">Activity name</label>
      <input
        id="reconciliation-activity-name"
        ref="nameInput"
        v-model="name"
        type="text"
        maxlength="120"
        required
        :disabled="saving"
        class="w-full rounded-lg border border-slate-300 px-3 py-2 text-sm focus:border-blue-500 focus:outline-none focus:ring-2 focus:ring-blue-100"
        placeholder="e.g. November bank reconciliation"
      >
      <p v-if="errorMessage" class="mt-2 text-sm text-red-600" role="alert">{{ errorMessage }}</p>
      <div class="mt-6 flex justify-end gap-3">
        <button type="button" class="rounded-lg border border-slate-300 px-4 py-2 text-sm font-medium text-slate-700" :disabled="saving" @click="emit('cancel')">Cancel</button>
        <button type="submit" class="rounded-lg bg-blue-600 px-4 py-2 text-sm font-medium text-white disabled:opacity-60" :disabled="saving">
          {{ saving ? 'Saving…' : 'Save activity' }}
        </button>
      </div>
    </form>
  </div>
</template>
