<script setup lang="ts">
import WithholdingPaymentForm from '../../../../features/ledger/components/WithholdingPaymentForm.vue'
import {
  withholdingComponentFromSlug,
  type VoucherWithholdingComponent,
} from '../../../../features/ledger/voucher-withholding'

definePageMeta({ layout: 'admin-ledger' })

const route = useRoute()
const component = withholdingComponentFromSlug(route.params.component)
if (!component)
  throw createError({
    statusCode: 404,
    statusMessage: 'Withholding payment voucher not found.',
  })
const resolvedComponent: VoucherWithholdingComponent = component
</script>

<template>
  <WithholdingPaymentForm :key="resolvedComponent" :component="resolvedComponent" />
</template>
