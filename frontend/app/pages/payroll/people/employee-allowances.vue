<script setup lang="ts">
import { getPayrollPeopleConfig } from '../../../features/payroll/people-config'
definePageMeta({ layout: 'admin-payroll' })
useHead({ title: 'Employee Allowances · Payroll' })
</script>
<template><PayrollPeoplePage :config="getPayrollPeopleConfig('people-employee-allowances')!" /></template>
