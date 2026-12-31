<script setup lang="ts">
import { AlertTriangle, Loader2, Trash2 } from '@lucide/vue'
import type { ReconciliationHistoryItem } from '~/features/reconciliation/types'

const props = defineProps<{
  item: ReconciliationHistoryItem
}>()

const emit = defineEmits<{
  cancel: []
  deleted: []
}>()

const request = useRequestFetch()
const deleting = ref(false)
const errorMessage = ref('')
const toast = useToast()

function message(cause: any, fallback: string) {
  return cause?.data?.statusMessage || cause?.statusMessage || cause?.message || fallback
}

async function remove() {
  if (deleting.value) return
  deleting.value = true
  errorMessage.value = ''
  try {
    await request(`/api/reconciliation/history/${encodeURIComponent(props.item.id)}`, {
      method: 'DELETE',
    })
    toast.success('Reconciliation activity deleted', `"${props.item.name}" and its saved statement have been removed.`)
    emit('deleted')
  } catch (error: any) {
    errorMessage.value = message(error, 'The reconciliation activity could not be deleted.')
  } finally {
    deleting.value = false
  }
}
</script>

<template>
  <div
    class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4 backdrop-blur-[2px]"
    role="dialog"
    aria-modal="true"
    aria-labelledby="delete-reconciliation-title"
    @click.self="!deleting && emit('cancel')"
    @keydown.esc="!deleting && emit('cancel')"
  >
    <section class="w-full max-w-[420px] rounded-2xl border border-slate-200 bg-white p-6 shadow-2xl dark:border-slate-700 dark:bg-slate-900">
      <div class="flex items-start gap-3">
        <span class="flex h-10 w-10 shrink-0 items-center justify-center rounded-xl bg-rose-50 text-rose-600 dark:bg-rose-950/40 dark:text-rose-300">
          <AlertTriangle :size="18" />
        </span>
        <div>
          <h2 id="delete-reconciliation-title" class="text-base font-semibold text-slate-900 dark:text-white">Delete reconciliation activity?</h2>
          <p class="mt-1 text-xs leading-5 text-slate-500 dark:text-slate-400">
            Delete <span class="font-semibold text-slate-700 dark:text-slate-200">“{{ item.name }}”</span>? Its saved differences, matched records and statement will be permanently removed. This cannot be undone.
          </p>
        </div>
      </div>
      <p v-if="errorMessage" class="mt-4 rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-xs text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-200" role="alert">
        {{ errorMessage }}
      </p>
      <div class="mt-6 flex justify-end gap-2">
        <button
          type="button"
          class="inline-flex h-9 items-center rounded-lg border border-slate-200 px-4 text-xs font-semibold text-slate-600 transition hover:border-slate-300 hover:text-slate-800 disabled:opacity-50 dark:border-slate-700 dark:text-slate-300 dark:hover:border-slate-600 dark:hover:text-white"
          :disabled="deleting"
          @click="emit('cancel')"
        >
          Cancel
        </button>
        <button
          type="button"
          class="inline-flex h-9 items-center gap-1.5 rounded-lg bg-rose-600 px-4 text-xs font-semibold text-white shadow-sm transition hover:bg-rose-700 disabled:opacity-60 dark:bg-rose-700 dark:hover:bg-rose-600"
          :disabled="deleting"
          @click="remove"
        >
          <Loader2 v-if="deleting" :size="14" class="animate-spin" />
          <Trash2 v-else :size="14" />
          {{ deleting ? 'Deleting…' : 'Delete activity' }}
        </button>
      </div>
    </section>
  </div>
</template>
