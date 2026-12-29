<script setup lang="ts">
import { getPayrollPeopleConfig } from '../../../features/payroll/people-config'
definePageMeta({ layout: 'admin-payroll' })
useHead({ title: 'Employee Benefits In Kind · Payroll' })
</script>
<template><PayrollPeoplePage :config="getPayrollPeopleConfig('people-employee-benefits-in-kind')!" /></template>
