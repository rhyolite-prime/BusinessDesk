// Field alignment primitives: a FormField and a lookup in the same grid row must
// place their labels and controls on one baseline.
//
// The offset this guards is subtle but visible: the lookups (`SupplierLookup`,
// `CustomerLookup`) render their label with Tailwind's `block`, so the line box is
// the label's own 12px/18px. FormField rendered its label with an inline span, so
// the line box inherited the surrounding 16px body strut — 24px — and every control
// below it sat ~6px lower than the lookup beside it.
import assert from 'node:assert/strict'
import { readdirSync, readFileSync } from 'node:fs'
import { createRequire } from 'node:module'

const require = createRequire(new URL('../../frontend/package.json', import.meta.url))
const { parse } = require('@vue/compiler-sfc')

let checks = 0
const check = (value, label) => {
  assert.ok(value, label)
  checks++
}

function templateAst(file) {
  const source = readFileSync(file, 'utf8')
  const { descriptor, errors } = parse(source, { filename: file })
  assert.equal(errors.length, 0, `${file} parses`)
  return { source, ast: descriptor.template.ast }
}

function find(element, visit, found = []) {
  if (!element) return found
  if (element.type === 1 && visit(element)) found.push(element)
  for (const child of element.children ?? []) find(child, visit, found)
  return found
}

const classOf = (element) =>
  element.props.find((p) => p.type === 6 && p.name === 'class')?.value?.content ?? ''

/** Static `class` plus the text of a `:class` binding, for dynamic captions. */
const classText = (element) =>
  [
    classOf(element),
    ...element.props
      .filter((p) => p.type === 7 && p.rawName === ':class')
      .map((p) => p.exp?.content ?? ''),
  ].join(' ')

// ── FormField: label and control spacing ────────────────────────────────────
const formField = templateAst('frontend/layers/shared/app/components/FormField.vue')
const label = find(formField.ast, (el) => el.tag === 'label')[0]
check(!!label, 'FormField renders a labelling <label>')

const labelText = find(label, (el) => el.tag === 'span' && /\btext-xs\b/.test(classOf(el)))[0]
check(!!labelText, 'FormField renders its caption in a text-xs span')
check(
  /\bblock\b/.test(classOf(labelText)),
  'the FormField caption is a block, so its line box uses the label metrics, not the body strut',
)
check(
  !/\binline\b/.test(classOf(labelText)),
  'the FormField caption is not inline',
)

const slotWrap = find(label, (el) => el.tag === 'div')[0]
check(/\bmt-1\.5\b/.test(classOf(slotWrap)), 'FormField keeps its 6px label-to-control gap')

// The hint is block and sits below the control, so it never shifts the control.
const hint = find(label, (el) => el.tag === 'span' && /\btext-\[11px\](?:\s|$)/.test(classOf(el)))[0]
check(!!hint && /\bblock\b/.test(classOf(hint)) && /\bmt-1\b/.test(classOf(hint)),
  'the optional hint is block and spaced below the control')

// ── Lookups: same primitives ────────────────────────────────────────────────
for (const file of [
  'frontend/app/components/SupplierLookup.vue',
  'frontend/app/components/CustomerLookup.vue',
]) {
  const { ast } = templateAst(file)
  const lookupLabel = find(ast, (el) => el.tag === 'label' && /\btext-xs\b/.test(classOf(el)))[0]
  check(!!lookupLabel, `${file} renders a text-xs label`)
  check(
    /\bblock\b/.test(classOf(lookupLabel)),
    `${file} uses a block label, matching FormField`,
  )
  const select = find(ast, (el) => el.tag === 'select')[0]
  check(!!select, `${file} renders a select`)
  check(
    /\bh-10\b/.test(classOf(select)),
    `${file} controls are h-10, the height FormField inputs are pinned to`,
  )
}

// ── The picker used for GL accounts sits in the same rows ───────────────────
const picker = templateAst('frontend/app/components/AccountControlPicker.vue')
const pickerLabel = find(
  picker.ast,
  (el) => el.tag === 'span' && /\btext-xs\b/.test(classText(el)),
)[0]
check(!!pickerLabel, 'AccountControlPicker renders its own label span')
check(
  /\bblock\b/.test(classText(pickerLabel)),
  'the picker label is block (or sr-only when the caption is drawn elsewhere)',
)
check(
  /\bleading-\[18px\]/.test(classText(pickerLabel)),
  'the picker caption pins its 18px line box like a FormField caption',
)
check(/\bmb-1\.5\b/.test(classText(pickerLabel)), 'the picker label keeps its 6px gap to the trigger')
const trigger = find(picker.ast, (el) => el.tag === 'button' && /\bh-10\b/.test(classOf(el)))[0]
check(!!trigger, 'the picker trigger is exactly h-10, like a pinned text input')

// A picker caption and a FormField caption must agree on size and gap, or the two
// controls beside each other still sit a few pixels apart.
const captionMetrics = (cls) => ({
  size: /\btext-xs\b/.test(cls) ? 'xs' : 'other',
  gap: /\bmb-1\.5\b/.test(cls) ? 6 : /\bmt-1\.5\b/.test(cls) ? 6 : 0,
})
check(
  captionMetrics(classText(pickerLabel)).size === 'xs',
  'the picker caption uses the 12px caption size',
)
check(
  captionMetrics(classText(pickerLabel)).gap === 6,
  'the picker caption keeps the same 6px gap as a FormField caption',
)

// ── Call sites that pin inputs to the shared row height ─────────────────────
// TextInput defaults to `py-2 text-sm`; beside an h-10 lookup it must be pinned.
for (const file of [
  'frontend/app/components/SupplierDirectory.vue',
  'frontend/app/components/CustomerDirectory.vue',
]) {
  const { source } = templateAst(file)
  check(
    /class="h-10"\s+v-model=/.test(source) || /class="h-10"\s+:model-value=/.test(source),
    `${file} pins its field inputs to the h-10 row height`,
  )
}

// ── Caption metrics as Tailwind actually emits them ─────────────────────────
// Both captions must resolve to the same computed line box and the same gap,
// otherwise the two controls in a shared row still sit a few pixels apart.
const captions = {
  formField: classText(labelText),
  picker: classText(pickerLabel),
}
for (const [name, cls] of Object.entries(captions)) {
  check(/\btext-xs\b/.test(cls), `${name} caption is 12px`)
  check(/leading-\[18px\]/.test(cls), `${name} caption pins an 18px line box`)
}
check(
  /\bmt-1\.5\b/.test(classOf(slotWrap)) &&
    /\bmb-1\.5\b/.test(classText(pickerLabel)),
  'both captions keep the same 6px gap to their control',
)

// The built stylesheet must contain the rules the markup relies on; a utility
// that Tailwind fails to generate silently falls back to inherited metrics.
const cssFiles = readdirSync('frontend/.output/public/_nuxt').filter((f) => f.endsWith('.css'))
const css =
  cssFiles.length === 0
    ? ''
    : readdirSync('frontend/.output/public/_nuxt')
        .filter((f) => f.endsWith('.css'))
        .map((f) => readFileSync(`frontend/.output/public/_nuxt/${f}`, 'utf8'))
        .join('\n')
if (css) {
  const escaped = (name) => name.replace(/[[\]]/g, (c) => `\\${c}`).replace(/\./g, '\\.')
  check(css.includes(`.${escaped('leading-[18px]')}{`), 'the built CSS emits the 18px caption line box')
  check(css.includes('.h-10{height:'), 'the built CSS emits the 40px control height')
} else {
  console.log('note: frontend/.output is not built; skipped generated-CSS checks')
}

console.log(`${checks} field alignment primitive checks passed`)
