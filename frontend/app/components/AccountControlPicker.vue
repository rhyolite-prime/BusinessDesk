<script setup lang="ts">
import { Check, ChevronDown, Search } from '@lucide/vue'
interface ControlOption { id: string; label: string; type: string; groupKey?: string; min?: number; max?: number }
const props = defineProps<{ modelValue: string; options: ControlOption[]; disabled?: boolean; kind?: 'controls' | 'heads' | 'parents' | 'cost-centers' | 'accounts' | 'banks' | 'categories' | 'suppliers' | 'employees' | 'customers' | 'recipients'; portal?: boolean; showLabel?: boolean; label?: string; unavailableText?: string; emptyLabel?: string }>()
const copy = computed(() => props.kind === 'recipients' ? {
  label: 'Petty cash recipient', plural: 'recipients', search: 'Search recipients',
  placeholder: 'Select a recipient', unavailable: 'Unavailable recipient (replace)',
  hint: 'Search recipient name…', empty: 'No matching recipients.',
} : props.kind === 'suppliers' ? {
  label: 'Supplier / payee', plural: 'suppliers', search: 'Search suppliers',
  placeholder: 'Select a supplier', unavailable: 'Unavailable supplier (replace)',
  hint: 'Search supplier name or number…', empty: 'No matching suppliers.',
} : props.kind === 'employees' ? {
  label: 'Employee / payee', plural: 'employees', search: 'Search employees',
  placeholder: 'Select an employee', unavailable: 'Unavailable employee (replace)',
  hint: 'Search employee name or identifier…', empty: 'No matching employees.',
} : props.kind === 'customers' ? {
  label: 'Customer', plural: 'customers', search: 'Search customers',
  placeholder: 'Select a customer', unavailable: 'Unavailable customer (replace)',
  hint: 'Search customer name or number…', empty: 'No matching customers.',
} : props.kind === 'accounts' ? {
  label: 'GL account', plural: 'accounts', search: 'Search GL accounts',
  placeholder: 'Select a GL account', unavailable: 'Unavailable account (replace)',
  hint: 'Search account number or name…', empty: 'No matching GL accounts.',
} : props.kind === 'banks' ? {
  label: 'Bank account', plural: 'bank accounts', search: 'Search bank accounts',
  placeholder: 'Select a bank account', unavailable: 'Unavailable bank account (replace)',
  hint: 'Search bank name or account number…', empty: 'No matching bank accounts.',
} : props.kind === 'categories' ? {
  label: 'Imprest category', plural: 'imprest categories', search: 'Search imprest categories',
  placeholder: 'Select an imprest category', unavailable: 'Unavailable imprest category (replace)',
  hint: 'Search imprest category name…', empty: 'No matching imprest categories.',
} : props.kind === 'cost-centers' ? {
  label: 'Cost center', plural: 'cost centers', search: 'Search cost centers',
  placeholder: 'Not configured', unavailable: 'Unavailable cost center (replace)',
  hint: 'Search name or hierarchy…', empty: 'No matching cost centers.',
} : props.kind === 'parents' ? {
  label: 'Parent head', plural: 'parent heads', search: 'Search parent heads',
  placeholder: 'Top level (no parent)', unavailable: 'Current parent is inactive/unavailable — select another',
  hint: 'Search name, hierarchy or type…', empty: 'No matching parent heads.',
} : props.kind === 'heads' ? {
  label: 'Chart of account', plural: 'chart heads', search: 'Search chart heads',
  placeholder: 'Select active chart head', unavailable: 'Current head is inactive/unavailable — select another',
  hint: 'Search name, hierarchy or type…', empty: 'No matching chart heads.',
} : {
  label: 'Account control', plural: 'controls', search: 'Search account controls',
  placeholder: 'Select active leaf control', unavailable: 'Current control is inactive/unavailable — select another',
  hint: 'Search name, hierarchy, type or range…', empty: 'No matching account controls.',
})
const optionLabel = (option: ControlOption) => option.min !== undefined && option.max !== undefined
  ? `${option.label} (${option.min}–${option.max})` : option.label
const emit = defineEmits<{ 'update:modelValue': [value: string] }>()
const id = useId(), root = ref<HTMLElement | null>(null), trigger = ref<HTMLButtonElement | null>(null), searchInput = ref<HTMLInputElement | null>(null), clearButton = ref<HTMLButtonElement | null>(null)
// Voucher and account selectors float over the surrounding form. Table-cell
// menus use a portal to escape overflow containers without changing row layout.
const floatingKinds = ['cost-centers', 'accounts', 'banks', 'categories', 'suppliers', 'employees', 'customers', 'recipients']
const floating = computed(() => !props.portal && floatingKinds.includes(props.kind || ''))
const open = ref(false), query = ref(''), active = ref(-1)
const panel = ref<HTMLElement | null>(null)
const portalStyle = ref<Record<string, string>>({})
function positionPanel() {
  if (!props.portal || !open.value || !trigger.value) return
  const rect = trigger.value.getBoundingClientRect(), viewport = window.visualViewport
  const edge = 8, gap = 8, left = (viewport?.offsetLeft || 0) + edge, top = (viewport?.offsetTop || 0) + edge
  const right = left + (viewport?.width || window.innerWidth) - edge * 2
  const bottom = top + (viewport?.height || window.innerHeight) - edge * 2
  // Dismiss when scrolling the anchor out of view, rather than leave a detached menu.
  if (rect.bottom <= top || rect.top >= bottom || rect.right <= left || rect.left >= right) {
    open.value = false
    return
  }
  const below = bottom - rect.bottom - gap, above = rect.top - top - gap
  const downward = below >= 360 || below >= above
  const width = Math.min(Math.max(rect.width, 320), right - left)
  portalStyle.value = {
    position: 'fixed', width: `${width}px`,
    left: `${Math.max(left, Math.min(rect.left, right - width))}px`,
    maxHeight: `${Math.max(0, Math.min(420, downward ? below : above))}px`,
    ...(downward ? { top: `${rect.bottom + gap}px` } : { bottom: `${window.innerHeight - rect.top + gap}px` }),
  }
}
function contains(target: EventTarget | null) {
  return target instanceof Node && (root.value?.contains(target) || panel.value?.contains(target))
}
function focusout(event: FocusEvent) { if (!contains(event.relatedTarget)) open.value = false }
function reposition(event: Event) {
  // Scrolling search results must not reposition the menu or move the page.
  if (panel.value?.contains(event.target as Node)) return
  positionPanel()
}
const fieldLabel = computed(() => props.label || copy.value.label)
const optionGroupKey = (option: ControlOption) => props.kind === 'cost-centers' ? option.groupKey || option.type : option.type
const groupDefinitions = computed(() => {
  if (!floatingKinds.includes(props.kind || '')) return ['Unknown', 'Asset', 'Liability', 'Equity', 'Revenue', 'Expense'].map(type => ({ key: type, type }))
  const definitions = new Map(props.options.map(option => [optionGroupKey(option), { key: optionGroupKey(option), type: option.type }]))
  return [...definitions.values()].sort((a, b) => a.key === 'root' ? b.key === 'root' ? 0 : -1 : b.key === 'root' ? 1 : a.type.localeCompare(b.type) || a.key.localeCompare(b.key))
})
const selected = computed(() => props.options.find(option => option.id === props.modelValue))
const ordered = computed(() => [...props.options].sort((a, b) => groupDefinitions.value.findIndex(group => group.key === optionGroupKey(a)) - groupDefinitions.value.findIndex(group => group.key === optionGroupKey(b)) || (a.min ?? 0) - (b.min ?? 0) || (a.max ?? 0) - (b.max ?? 0) || a.label.localeCompare(b.label)))
const filtered = computed(() => {
  const terms = query.value.trim().toLowerCase().split(/\s+/).filter(Boolean)
  return ordered.value.filter(option => terms.every(term => `${option.type} ${option.label} ${option.min ?? ''} ${option.max ?? ''}`.toLowerCase().includes(term)))
})
const groups = computed(() => groupDefinitions.value.map(group => ({ ...group, options: filtered.value.filter(option => optionGroupKey(option) === group.key) })).filter(group => group.options.length))
const title = (option: ControlOption) => option.label.split(' / ').at(-1)
const hierarchy = (option: ControlOption) => option.label.split(' / ').slice(0, -1).join(' / ')
async function expand() {
  if (props.disabled) return
  open.value = true; query.value = ''
  active.value = Math.max(0, filtered.value.findIndex(option => option.id === props.modelValue))
  // Set the portal position before it enters the DOM; a briefly static panel
  // can shift the page and push its own trigger out of view on open.
  positionPanel()
  await nextTick(); positionPanel(); await nextTick()
  if (!open.value) return
  searchInput.value?.focus({ preventScroll: !!props.portal }); scrollActive()
}
function close() { open.value = false; trigger.value?.focus({ preventScroll: !!props.portal }) }
function chooseTopLevel() { emit('update:modelValue', ''); close() }
function choose(option: ControlOption) { open.value = false; emit('update:modelValue', option.id); trigger.value?.focus({ preventScroll: !!props.portal }) }
function onOptionPointerDown(event: PointerEvent, option: ControlOption) {
  // Select on press for mouse/pen so the panel closes immediately; the
  // click handler alone is unreliable because preventing pointerdown can
  // suppress the compatibility click in some browsers. Touch keeps the
  // click path so scroll gestures in the list do not select accidentally.
  if (event.pointerType === 'touch') return
  event.preventDefault()
  choose(option)
}
function scrollActive() {
  const option = panel.value?.querySelector<HTMLElement>(`[data-index="${active.value}"]`)
  const list = panel.value?.querySelector<HTMLElement>('[role="listbox"]')
  if (!option || !list) return
  // Scroll only the results, not the table/page containing the trigger.
  const item = option.getBoundingClientRect(), box = list.getBoundingClientRect()
  const headingHeight = option.parentElement?.firstElementChild?.getBoundingClientRect().height || 0
  if (item.top < box.top + headingHeight) list.scrollTop += item.top - box.top - headingHeight
  else if (item.bottom > box.bottom) list.scrollTop += item.bottom - box.bottom
}
function clearKeydown(event: KeyboardEvent) {
  if (event.key === 'Escape' || (event.key === 'Tab' && event.shiftKey)) {
    event.preventDefault(); event.stopPropagation(); close()
  }
}
function keydown(event: KeyboardEvent) {
  if (event.key === 'Escape') { event.preventDefault(); event.stopPropagation(); close() }
  if (event.key === 'Tab') {
    // The optional empty choice precedes the search field, including in portals.
    if (event.shiftKey && clearButton.value) {
      event.preventDefault(); clearButton.value.focus({ preventScroll: !!props.portal }); return
    }
    if (props.portal) trigger.value?.focus({ preventScroll: true })
    open.value = false
  }
  if (event.key === 'ArrowDown' || event.key === 'ArrowUp') {
    event.preventDefault()
    active.value = Math.max(0, Math.min(filtered.value.length - 1, active.value + (event.key === 'ArrowDown' ? 1 : -1)))
    void nextTick(scrollActive)
  }
  if (event.key === 'Enter') { event.preventDefault(); const option = filtered.value[active.value]; if (option) choose(option) }
}
function outside(event: PointerEvent) { if (!contains(event.target)) open.value = false }
watch(query, () => { active.value = 0 })
watch(() => props.disabled, disabled => { if (disabled) open.value = false })
onMounted(() => {
  document.addEventListener('pointerdown', outside)
  if (props.portal) {
    window.addEventListener('scroll', reposition, true)
    window.addEventListener('resize', positionPanel)
    window.visualViewport?.addEventListener('resize', positionPanel)
    window.visualViewport?.addEventListener('scroll', positionPanel)
  }
})
onBeforeUnmount(() => {
  document.removeEventListener('pointerdown', outside)
  window.removeEventListener('scroll', reposition, true)
  window.removeEventListener('resize', positionPanel)
  window.visualViewport?.removeEventListener('resize', positionPanel)
  window.visualViewport?.removeEventListener('scroll', positionPanel)
})
</script>

<template>
  <div ref="root" class="relative min-w-0" :class="open && floating ? 'z-40' : ''" @focusout="focusout">
    <!-- The caption is `block` with its own 18px line box and the same 6px gap as a
         FormField, so a picker beside a text field keeps the two controls level. -->
    <span :id="`${id}-label`" :class="showLabel ? 'mb-1.5 block text-xs font-semibold leading-[18px] text-ink-soft dark:text-slate-300' : 'sr-only'">{{ fieldLabel }}</span>
    <button ref="trigger" type="button" :disabled="disabled" :aria-labelledby="`${id}-label ${id}-value`" aria-haspopup="listbox" :aria-expanded="open" :aria-controls="`${id}-list`"
      class="flex h-10 w-full items-center justify-between gap-3 rounded-lg border border-slate-200 bg-white px-3 py-2 text-left text-sm focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-brand-500 disabled:opacity-50 dark:border-slate-700 dark:bg-slate-900" @click="open ? close() : expand()" @keydown.down.prevent="expand">
      <span :id="`${id}-value`" class="min-w-0 break-words">{{ selected ? optionLabel(selected) : modelValue ? unavailableText || copy.unavailable : emptyLabel || copy.placeholder }}</span><ChevronDown :size="16" class="shrink-0 text-slate-400" />
    </button>
    <Teleport to="body" :disabled="!portal">
    <div v-if="open" ref="panel" :style="portal ? portalStyle : undefined" @focusout="focusout" :class="portal ? 'z-[100] flex flex-col' : floating ? 'absolute left-0 right-0 top-full z-50 mt-2' : 'mt-2'" class="overflow-hidden rounded-xl border border-slate-200 bg-white shadow-lg dark:border-slate-700 dark:bg-slate-900">
      <button v-if="emptyLabel || kind === 'parents' || kind === 'cost-centers'" ref="clearButton" type="button" class="flex w-full shrink-0 items-center gap-2 border-b border-slate-100 px-3 py-3 text-left text-sm font-medium hover:bg-slate-50 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-inset focus-visible:ring-brand-500 dark:border-slate-800 dark:hover:bg-slate-800" @click="chooseTopLevel" @keydown="clearKeydown">
        <Check :size="15" class="shrink-0 text-brand-600" :class="modelValue ? 'invisible' : ''" /> {{ emptyLabel || (kind === 'cost-centers' ? 'Not configured' : 'Top level (no parent)') }}
      </button>
      <div class="relative shrink-0 border-b border-slate-100 p-2 dark:border-slate-800">
        <Search :size="15" class="pointer-events-none absolute left-5 top-5 text-slate-400" />
        <input ref="searchInput" v-model="query" type="search" role="combobox" :aria-label="copy.search" aria-autocomplete="list" :aria-expanded="open" :aria-controls="`${id}-list`" :aria-activedescendant="filtered[active] ? `${id}-option-${active}` : undefined" :placeholder="copy.hint" class="h-10 w-full rounded-lg bg-slate-50 pl-9 pr-3 text-sm outline-none focus:ring-2 focus:ring-brand-500 dark:bg-slate-800" @keydown="keydown" />
      </div>
      <div :id="`${id}-list`" role="listbox" :aria-label="kind === 'recipients' ? 'Petty cash recipients' : kind === 'suppliers' ? 'Suppliers' : kind === 'employees' ? 'Employees' : kind === 'customers' ? 'Customers' : kind === 'accounts' ? 'GL accounts' : kind === 'banks' ? 'Bank accounts' : kind === 'categories' ? 'Imprest categories' : kind === 'cost-centers' ? 'Cost centers' : kind === 'parents' ? 'Parent heads' : kind === 'heads' ? 'Chart heads' : 'Account controls'" class="min-h-0 max-h-64 overflow-y-auto overscroll-contain">
        <div v-for="group in groups" :key="group.key" role="group" :aria-label="group.type">
          <div class="sticky top-0 z-10 flex justify-between bg-slate-100 px-3 py-2 text-[11px] font-semibold uppercase tracking-wide text-slate-500 dark:bg-slate-800 dark:text-slate-300"><span>{{ group.type }}</span><span>{{ group.options.length }}</span></div>
          <div v-for="option in group.options" :id="`${id}-option-${filtered.indexOf(option)}`" :key="option.id" role="option" :aria-selected="modelValue === option.id" :data-index="filtered.indexOf(option)"
            class="flex cursor-pointer items-start gap-2 border-b border-slate-100 px-3 py-2.5 last:border-0 dark:border-slate-800" :class="active === filtered.indexOf(option) ? 'bg-brand-50 dark:bg-slate-800' : 'hover:bg-slate-50 dark:hover:bg-slate-800'" @pointerdown="onOptionPointerDown($event, option)" @click="choose(option)" @pointermove="active = filtered.indexOf(option)">
            <Check :size="15" class="mt-0.5 shrink-0 text-brand-600" :class="modelValue === option.id ? '' : 'invisible'" />
            <div class="min-w-0 flex-1"><span class="block break-words text-sm font-medium">{{ title(option) }}</span><span v-if="hierarchy(option)" class="mt-0.5 block break-words text-[11px] text-slate-500 dark:text-slate-400">{{ hierarchy(option) }}</span></div>
            <span v-if="option.min !== undefined && option.max !== undefined" class="shrink-0 rounded bg-slate-100 px-1.5 py-1 text-[10px] tabular-nums text-slate-600 dark:bg-slate-700 dark:text-slate-200">{{ option.min }}–{{ option.max }}</span>
          </div>
        </div>
        <p v-if="!filtered.length" role="status" class="p-5 text-center text-sm text-slate-500">{{ copy.empty }}</p>
      </div>
      <p class="shrink-0 border-t border-slate-100 px-3 py-2 text-[10px] text-slate-500 dark:border-slate-800">{{ filtered.length }} of {{ options.length }} {{ copy.plural }} · ↑ ↓ to navigate · Enter to select</p>
    </div>
    </Teleport>
  </div>
</template>
