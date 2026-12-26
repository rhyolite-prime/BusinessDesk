<script setup lang="ts">
import { useLedgerVoucherApi } from '../../../../features/ledger/useLedgerVoucherApi'
import { useActiveBusiness } from '../../../../composables/useActiveBusiness'

const route = useRoute()
const id = String(route.params.id || '')
const api = useLedgerVoucherApi()
const { businessId: unitId, ensureBusiness } = useActiveBusiness()
const error = ref('')

onMounted(async () => {
  if (!id) {
    await navigateTo('/ledger/vouchers')
    return
  }
  try {
    await ensureBusiness()
    const scope = unitId.value
    if (!scope) {
      error.value = 'Select an active accounting unit in the global switcher before editing a voucher.'
      return
    }
    const voucher = await api.get(id, scope)
    if (scope !== unitId.value) {
      error.value = 'The accounting unit changed while this voucher was loading. Try opening the edit link again.'
      return
    }
    if (!voucher?.type) {
      await navigateTo('/ledger/vouchers')
      return
    }
    if (!voucher.accountingUnitId || voucher.accountingUnitId !== scope) {
      error.value = 'This voucher belongs to a different accounting unit. Select that business in the global switcher before editing it.'
      return
    }
    await navigateTo(`/ledger/vouchers/new/${voucher.type}?id=${encodeURIComponent(id)}`)
  } catch (e: any) {
    error.value = e?.data?.statusMessage || e?.statusMessage || e?.message || 'Failed to load voucher for editing'
  }
})
</script>

<template>
  <div class="mx-auto max-w-md p-8 text-center text-sm text-slate-500">
    <p v-if="error" class="rounded-lg border border-rose-200 bg-rose-50 p-4 text-xs font-semibold text-rose-700 dark:border-rose-900/50 dark:bg-rose-950/20 dark:text-rose-300">
      {{ error }}
    </p>
    <div v-else class="flex items-center justify-center gap-2">
      <span class="h-4 w-4 animate-spin rounded-full border-2 border-brand-700 border-t-transparent" />
      <span>Redirecting to voucher editor…</span>
    </div>
  </div>
</template>
