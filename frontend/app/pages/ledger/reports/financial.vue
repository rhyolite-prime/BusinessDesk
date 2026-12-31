<script setup lang="ts">
// Report selection/params are memory-only and POSTed on Generate — never
// carried in the page URL, including on legacy deep links.
await navigateTo({ path: '/ledger/reports' }, { replace: true })
</script>
<template><div /></template>
