<script setup lang="ts">
import { getPayrollPeopleConfig } from '../../../features/payroll/people-config'
definePageMeta({ layout: 'admin-payroll' })
useHead({ title: 'Bonus & One-time Allowance · Payroll' })
</script>
<template><PayrollPeoplePage :config="getPayrollPeopleConfig('people-bonus-one-time-allowance')!" /></template>
