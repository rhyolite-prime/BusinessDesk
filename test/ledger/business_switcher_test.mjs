// Structural checks: the global business switcher in SharedTopbar turns into
// an AccountControlPicker-style searchable combobox once a tenant has more
// than five businesses, and stays a plain menu at five or fewer.
import assert from 'node:assert'
import { readFileSync } from 'node:fs'

const read = path => readFileSync(new URL(`../../${path}`, import.meta.url), 'utf8')
let count = 0
const check = (ok, label) => {
  assert.ok(ok, label)
  count += 1
}

const topbar = read('frontend/layers/shared-resource/app/components/SharedTopbar.vue')

// 1. Threshold: searchable mode only above five businesses.
check(topbar.includes('businessSearchThreshold = 5'), 'threshold constant is five businesses')
check(topbar.includes('businesses.value.length > businessSearchThreshold'), 'searchable mode compares the visible catalog against the threshold')
check(topbar.includes('const visibleBusinesses = computed'), 'list renders through a mode-aware visibleBusinesses computed')

// 2. Search field parity with the account control picker.
check(topbar.includes('ref="businessSearchInput"'), 'panel hosts a dedicated search input')
check(topbar.includes('placeholder="Search name or code…"'), 'search placeholder names the matchable fields')
check(topbar.includes('role="combobox"'), 'search input uses combobox semantics')
check(topbar.includes('aria-autocomplete="list"'), 'search input advertises list autocompletion')
check(topbar.includes('aria-controls="business-menu-list"'), 'search input points at the result list')
check(topbar.includes('<Search :size="15"'), 'search icon rendered inside the panel header')

// 3. Filtering: multi-term, case-insensitive, name + code — same shape as the picker.
check(topbar.includes('const terms = businessSearch.value.trim().toLowerCase().split(/\\s+/).filter(Boolean)'), 'query splits into lower-cased terms')
check(topbar.includes('terms.every(term =>'), 'every term must match (AND semantics like the picker)')
check(topbar.includes('`${business.name} ${business.code}`.toLowerCase()'), 'search matches business name and code')

// 4. Keyboard navigation: arrows move the highlight, Enter picks, Escape closes.
check(topbar.includes('function businessMenuKeydown'), 'keydown handler exists for the search field')
check(topbar.includes("event.key === 'ArrowDown' || event.key === 'ArrowUp'"), 'arrow keys move the active row')
check(topbar.includes("event.key === 'Enter'"), 'enter selects the active business')
check(topbar.includes("event.key === 'Escape'"), 'escape closes the menu and restores the trigger')
check(topbar.includes('scrollIntoView({ block: \'nearest\' })'), 'active row scrolls into view inside the list only')
check(topbar.includes('watch(businessSearch, () => { businessActive.value = 0 })'), 'typing restarts the highlight at the top')
check(topbar.includes('businessSearchInput.value?.focus({ preventScroll: true })'), 'opening searchable mode focuses the search field')
check(topbar.includes('findIndex(business => business.id === businessId.value)'), 'opening highlights the current business')

// 5. Result affordances: footer count hint + empty state.
check(topbar.includes('filteredBusinesses.length }} of {{ businesses.length }} businesses'), 'footer shows filtered/total counts')
check(topbar.includes('↑ ↓ to navigate · Enter to select'), 'footer documents keyboard shortcuts like the picker')
check(topbar.includes('No matching businesses.'), 'empty search shows an explicit empty state')

// 6. Mode-aware semantics: plain menu at <=5, listbox/option when searchable.
check(topbar.includes(":role=\"searchableBusinesses ? 'listbox' : 'menu'\""), 'list role follows the mode')
check(topbar.includes(":role=\"searchableBusinesses ? 'option' : 'menuitem'\""), 'row role follows the mode')
check(topbar.includes(':aria-selected="searchableBusinesses ? business.id === businessId : undefined"'), 'option rows expose aria-selected only when searchable')
check(topbar.includes(':aria-haspopup="searchableBusinesses ? \'listbox\' : \'menu\'"'), 'trigger popup semantics follow the mode')
check(topbar.includes('v-for="(business, index) in visibleBusinesses"'), 'rows iterate the mode-aware list with an index for highlighting')
check(topbar.includes('hoverBusiness(index)'), 'pointer movement updates the active row like the picker')
check(topbar.includes('function hoverBusiness'), 'hover handler guards plain-menu rows from highlight state')

console.log(`All business switcher checks passed (${count} assertions)`)
