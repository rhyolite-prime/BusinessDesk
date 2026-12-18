<script setup lang="ts">
import { ArrowLeftRight, GripVertical, Link2, X } from '@lucide/vue'
import { matchRules } from '../../features/reconciliation/matching'
import { journalFieldLabels, type FieldPair, type MatchAlgorithm } from '../../features/reconciliation/types'

const props = withDefaults(defineProps<{
  leftHeaders: string[]
  rightHeaders: string[]
  pairs: FieldPair[]
  leftLabel: string
  rightLabel: string
  reverseEnabled?: boolean
}>(), {
  reverseEnabled: true,
})

const emit = defineEmits<{
  'update:pairs': [pairs: FieldPair[]]
}>()

type Side = 'left' | 'right'
const dragged = ref<{ side: Side; header: string } | null>(null)
const selected = ref<{ side: Side; header: string } | null>(null)

function headerLabel(side: Side, header: string) {
  return side === 'right' ? journalFieldLabels[header] || header : header
}

function pairFields(left: string, right: string) {
  if (!left || !right) return
  const existing = props.pairs.find(pair => pair.left === left && pair.right === right)
  if (existing) {
    selected.value = null
    return
  }
  // A field can participate in only one comparison. Replace an earlier pair
  // rather than creating ambiguous many-to-many mappings.
  const next = props.pairs.filter(pair => pair.left !== left && pair.right !== right)
  next.push({
    id: globalThis.crypto?.randomUUID?.() || `${Date.now()}-${Math.random()}`,
    left,
    right,
    algorithm: 'exact',
  })
  emit('update:pairs', next)
  selected.value = null
}

function selectOrPair(side: Side, header: string) {
  if (!selected.value) {
    selected.value = { side, header }
    return
  }
  if (selected.value.side === side) {
    selected.value = { side, header }
    return
  }
  if (selected.value.side === 'left') pairFields(selected.value.header, header)
  else pairFields(header, selected.value.header)
}

function onDrop(event: DragEvent, side: Side, header: string) {
  event.preventDefault()
  const source = dragged.value
  dragged.value = null
  if (!source || source.side === side) return
  if (source.side === 'left') pairFields(source.header, header)
  else pairFields(header, source.header)
}

function updateAlgorithm(id: string, event: Event) {
  const algorithm = (event.target as HTMLSelectElement).value as MatchAlgorithm
  emit('update:pairs', props.pairs.map(pair => pair.id === id ? { ...pair, algorithm } : pair))
}

function swap(pair: FieldPair) {
  if (!props.reverseEnabled) return
  emit('update:pairs', props.pairs.map(item => item.id === pair.id ? { ...item, reversed: !item.reversed } : item))
}

function remove(id: string) {
  emit('update:pairs', props.pairs.filter(pair => pair.id !== id))
}

function clearSelection() {
  selected.value = null
}
</script>

<template>
  <div>
    <div class="mb-4 flex flex-col justify-between gap-2 sm:flex-row sm:items-center">
      <p class="text-[11px] leading-5 text-slate-500 dark:text-slate-400">
        Drag a field onto its counterpart, or click one field on each side. Each field can be paired once; use the arrow to reverse directional rules.
      </p>
      <button v-if="selected" type="button" class="self-start text-[10px] font-semibold text-brand-700 hover:text-brand-800 dark:text-brand-300 sm:self-auto" @click="clearSelection">
        Clear selection
      </button>
    </div>

    <div class="relative grid gap-4 lg:grid-cols-[minmax(0,1fr)_54px_minmax(0,1fr)]">
      <div class="absolute bottom-0 left-1/2 top-0 hidden border-l border-dashed border-slate-200 lg:block dark:border-slate-800" />

      <section class="rounded-xl border border-slate-200 bg-slate-50/60 p-3 dark:border-slate-800 dark:bg-slate-900/40">
        <div class="mb-3 flex items-center justify-between gap-2">
          <h3 class="text-[11px] font-semibold text-slate-700 dark:text-slate-200">{{ leftLabel }}</h3>
          <span class="rounded-full bg-white px-2 py-1 text-[9px] text-slate-400 ring-1 ring-slate-200 dark:bg-slate-800 dark:ring-slate-700">{{ leftHeaders.length }} fields</span>
        </div>
        <div class="flex max-h-[330px] flex-wrap content-start gap-2 overflow-y-auto p-0.5">
          <button
            v-for="header in leftHeaders"
            :key="header"
            type="button"
            draggable="true"
            class="inline-flex max-w-full cursor-grab items-center gap-1.5 rounded-lg border px-2.5 py-2 text-left text-[10px] font-medium transition active:cursor-grabbing"
            :class="selected?.side === 'left' && selected?.header === header
              ? 'border-brand-500 bg-brand-100 text-brand-800 ring-2 ring-brand-100 dark:bg-brand-900/50 dark:text-brand-200'
              : 'border-slate-200 bg-white text-slate-600 hover:border-brand-300 hover:text-brand-700 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-300 dark:hover:border-brand-700'"
            @dragstart="dragged = { side: 'left', header }; $event.dataTransfer?.setData('text/plain', header); $event.dataTransfer!.effectAllowed = 'copy'"
            @dragend="dragged = null"
            @dragover.prevent
            @drop="onDrop($event, 'left', header)"
            @click="selectOrPair('left', header)"
          >
            <GripVertical :size="12" class="shrink-0 text-slate-300" />
            <span class="truncate" :title="header">{{ header }}</span>
          </button>
          <p v-if="!leftHeaders.length" class="p-3 text-[10px] text-slate-400">Upload a workbook to see its columns.</p>
        </div>
      </section>

      <div class="flex items-center justify-center text-brand-600 dark:text-brand-400">
        <span class="flex h-9 w-9 items-center justify-center rounded-full border border-dashed border-brand-300 bg-brand-50 dark:border-brand-800 dark:bg-brand-950/30">
          <ArrowLeftRight :size="17" />
        </span>
      </div>

      <section class="rounded-xl border border-slate-200 bg-slate-50/60 p-3 dark:border-slate-800 dark:bg-slate-900/40">
        <div class="mb-3 flex items-center justify-between gap-2">
          <h3 class="text-[11px] font-semibold text-slate-700 dark:text-slate-200">{{ rightLabel }}</h3>
          <span class="rounded-full bg-white px-2 py-1 text-[9px] text-slate-400 ring-1 ring-slate-200 dark:bg-slate-800 dark:ring-slate-700">{{ rightHeaders.length }} fields</span>
        </div>
        <div class="flex max-h-[330px] flex-wrap content-start gap-2 overflow-y-auto p-0.5">
          <button
            v-for="header in rightHeaders"
            :key="header"
            type="button"
            draggable="true"
            class="inline-flex max-w-full cursor-grab items-center gap-1.5 rounded-lg border px-2.5 py-2 text-left text-[10px] font-medium transition active:cursor-grabbing"
            :class="selected?.side === 'right' && selected?.header === header
              ? 'border-brand-500 bg-brand-100 text-brand-800 ring-2 ring-brand-100 dark:bg-brand-900/50 dark:text-brand-200'
              : 'border-slate-200 bg-white text-slate-600 hover:border-brand-300 hover:text-brand-700 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-300 dark:hover:border-brand-700'"
            @dragstart="dragged = { side: 'right', header }; $event.dataTransfer?.setData('text/plain', header); $event.dataTransfer!.effectAllowed = 'copy'"
            @dragend="dragged = null"
            @dragover.prevent
            @drop="onDrop($event, 'right', header)"
            @click="selectOrPair('right', header)"
          >
            <GripVertical :size="12" class="shrink-0 text-slate-300" />
            <span class="truncate" :title="headerLabel('right', header)">{{ headerLabel('right', header) }}</span>
          </button>
          <p v-if="!rightHeaders.length" class="p-3 text-[10px] text-slate-400">Load a second dataset to see its fields.</p>
        </div>
      </section>
    </div>

    <section class="mt-5 overflow-hidden rounded-xl border border-slate-200 bg-white dark:border-slate-800 dark:bg-slate-900/50">
      <header class="flex items-center justify-between border-b border-slate-100 px-4 py-3 dark:border-slate-800">
        <div class="flex items-center gap-2">
          <Link2 :size="14" class="text-brand-600 dark:text-brand-400" />
          <h3 class="text-[11px] font-semibold text-slate-700 dark:text-slate-200">Comparison pairs</h3>
        </div>
        <span class="text-[10px] font-medium text-slate-400">{{ pairs.length }} {{ pairs.length === 1 ? 'rule' : 'rules' }}</span>
      </header>

      <div v-if="pairs.length" class="divide-y divide-slate-100 dark:divide-slate-800">
        <div v-for="pair in pairs" :key="pair.id" class="grid gap-3 px-4 py-3 md:grid-cols-[minmax(0,1fr)_36px_minmax(0,1fr)_minmax(190px,0.8fr)_30px] md:items-center">
          <div class="min-w-0">
            <p class="text-[9px] font-semibold uppercase tracking-wide text-slate-400">Dataset A</p>
            <p class="mt-1 truncate text-[11px] font-medium text-slate-700 dark:text-slate-200" :title="pair.left">{{ pair.left }}</p>
          </div>
          <button
            type="button"
            class="hidden h-8 w-8 items-center justify-center rounded-full text-brand-600 transition hover:bg-brand-50 disabled:cursor-not-allowed disabled:opacity-35 md:flex dark:text-brand-400 dark:hover:bg-brand-950/40"
            :disabled="!reverseEnabled"
            :title="reverseEnabled ? (pair.reversed ? 'Restore comparison direction' : 'Reverse comparison direction') : 'Reversing is unavailable'"
            @click="swap(pair)"
          >
            <ArrowLeftRight :size="15" />
          </button>
          <div class="min-w-0">
            <p class="text-[9px] font-semibold uppercase tracking-wide text-slate-400">Dataset B</p>
            <p class="mt-1 truncate text-[11px] font-medium text-slate-700 dark:text-slate-200" :title="headerLabel('right', pair.right)">{{ headerLabel('right', pair.right) }}</p>
          </div>
          <label class="block">
            <span class="sr-only">Matching algorithm for {{ pair.left }} and {{ pair.right }}</span>
            <select
              :value="pair.algorithm"
              class="h-9 w-full rounded-lg border border-slate-200 bg-white px-2.5 text-[10px] font-medium text-slate-600 outline-none transition focus:border-brand-400 focus:ring-2 focus:ring-brand-100 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-300"
              @change="updateAlgorithm(pair.id, $event)"
            >
              <option v-for="rule in matchRules" :key="rule.value" :value="rule.value">{{ rule.label }}</option>
            </select>
          </label>
          <button type="button" class="hidden h-8 w-8 items-center justify-center rounded-lg text-slate-400 transition hover:bg-rose-50 hover:text-rose-600 md:flex dark:hover:bg-rose-950/30" aria-label="Remove comparison pair" @click="remove(pair.id)">
            <X :size="14" />
          </button>
          <p class="text-[10px] leading-4 text-slate-400 md:col-span-4">{{ matchRules.find(rule => rule.value === pair.algorithm)?.description }}<span v-if="pair.reversed" class="ml-1 font-semibold text-brand-600 dark:text-brand-300">Operands reversed.</span></p>
          <button type="button" class="text-left text-[10px] font-semibold text-rose-600 md:hidden" @click="remove(pair.id)">Remove pair</button>
        </div>
      </div>
      <div v-else class="flex flex-col items-center px-5 py-9 text-center">
        <Link2 :size="21" class="text-slate-300 dark:text-slate-600" />
        <p class="mt-2 text-[11px] font-medium text-slate-500 dark:text-slate-400">No fields paired yet</p>
        <p class="mt-1 max-w-sm text-[10px] leading-4 text-slate-400">Pair at least one column to build the reconciliation engine.</p>
      </div>
    </section>
  </div>
</template>
