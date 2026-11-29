<script setup lang="ts">
defineProps<{ label: string; hint?: string; required?: boolean }>()
</script>

<template>
  <label class="block">
    <!-- `block` keeps the label line box at the label's own 12px/18px metrics.
         Left inline, the line box inherits the surrounding body strut (16px/24px),
         which pushed the control below it 6px lower than a lookup's `block` label
         and made mixed rows sit on two different baselines. -->
    <span class="block text-xs font-semibold leading-[18px] text-ink-soft">
      {{ label }}<span v-if="required" class="text-red-500"> *</span>
    </span>
    <div class="mt-1.5">
      <slot />
    </div>
    <span v-if="hint" class="text-[11px] text-ink-faint mt-1 block">{{ hint }}</span>
  </label>
</template>
