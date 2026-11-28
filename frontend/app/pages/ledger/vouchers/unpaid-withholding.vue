<script setup lang="ts">
import VoucherRegister from '../../../features/ledger/components/VoucherRegister.vue'
import { withholdingViewTitle, type WithholdingView } from '../../../features/ledger/voucher-withholding'

const view: WithholdingView = { component: 'income', paid: false }

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: withholdingViewTitle(view) })
</script>

<template>
  <VoucherRegister history :withholding="view" />
</template>
