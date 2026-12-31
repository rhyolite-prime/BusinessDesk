<script setup lang="ts">
import PeriodCloseWizard from '../../../features/ledger/components/PeriodCloseWizard.vue'

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'Close accounting period' })

const route = useRoute()
const periodId = computed(() =>
  typeof route.query.periodId === 'string' ? route.query.periodId : '',
)
const unitIdHint = computed(() =>
  typeof route.query.unitId === 'string' ? route.query.unitId : undefined,
)
const validPeriodId = computed(() =>
  /^[a-fA-F0-9]{8}(-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}$/.test(periodId.value),
)
</script>

<template>
  <PeriodCloseWizard
    v-if="validPeriodId"
    :period-id="periodId"
    :unit-id-hint="unitIdHint"
  />
  <div v-else class="space-y-6">
    <PageHeader
      title="Close accounting period"
      icon="shield-check"
      subtitle="Guided period close"
    />
    <BaseCard>
      <EmptyState
        icon="calendar-days"
        title="No period selected"
        message="Open Accounting Periods, then choose Close period on the period you want to close."
      />
      <div class="mt-4 flex justify-center">
        <BaseButton to="/ledger/accounting-periods" icon="calendar-days">
          Go to accounting periods
        </BaseButton>
      </div>
    </BaseCard>
  </div>
</template>
