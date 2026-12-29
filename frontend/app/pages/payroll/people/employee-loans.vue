<script setup lang="ts">
import { getPayrollPeopleConfig } from '../../../features/payroll/people-config'
definePageMeta({ layout: 'admin-payroll' })
useHead({ title: 'Employee Loans · Payroll' })
</script>
<template><PayrollPeoplePage :config="getPayrollPeopleConfig('people-employee-loans')!" /></template>
