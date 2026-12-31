<script setup lang="ts">
import { getPayrollPeopleConfig } from '../../../features/payroll/people-config'
definePageMeta({ layout: 'admin-payroll' })
useHead({ title: 'One-time Deduction · Payroll' })
</script>
<template><PayrollPeoplePage :config="getPayrollPeopleConfig('people-onetime-deduction')!" /></template>
