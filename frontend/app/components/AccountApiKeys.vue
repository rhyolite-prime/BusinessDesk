<script setup lang="ts">
import type { PermissionGroup } from '../features/user-management/types'

type Key = { id: string; clientId: string; label: string | null; scopes: string[]; isActive: boolean; createdAt: string | null; lastUsedAt: string | null }
type KeyData = { keys: Key[]; permissionGroups: PermissionGroup[] }
const keys = ref<Key[]>([])
const groups = ref<PermissionGroup[]>([])
const loading = ref(true), busy = ref(false), error = ref(''), formError = ref('')
const label = ref(''), scopes = ref<string[]>([])
const created = ref<(Key & { clientSecret: string }) | null>(null)
const copied = ref('')
const modalOpen = ref(false)
const dialog = ref<HTMLDialogElement | null>(null)
const createButton = ref<HTMLButtonElement | null>(null)
const credentials = ref<HTMLElement | null>(null)
const revokeDialog = ref<HTMLDialogElement | null>(null)
const revokeTarget = ref<Key | null>(null)
const revokeError = ref('')
const keysHeading = ref<HTMLElement | null>(null)
let revokeButton: HTMLButtonElement | null = null

async function openModal() {
  if (busy.value || created.value) return
  formError.value = ''
  modalOpen.value = true
  await nextTick()
  dialog.value?.showModal()
}
function closeModal(restoreFocus = true) {
  if (busy.value) return
  dialog.value?.close()
  modalOpen.value = false
  formError.value = ''
  if (restoreFocus) nextTick(() => createButton.value?.focus())
}
function backdropClick(event: MouseEvent) {
  if (event.target === dialog.value) closeModal()
}

async function load() {
  loading.value = true; error.value = ''
  try {
    const data = await $fetch<KeyData>('/api/account/api-keys')
    keys.value = data.keys; groups.value = data.permissionGroups
  } catch (e: any) { error.value = e?.data?.statusMessage || 'Could not load API keys.' }
  finally { loading.value = false }
}
async function generate() {
  if (busy.value || created.value) return
  if (!label.value.trim() || !scopes.value.length) { formError.value = 'Enter a label and select at least one scope.'; return }
  busy.value = true; formError.value = ''; error.value = ''
  let key: Key & { clientSecret: string }
  try {
    key = await $fetch<Key & { clientSecret: string }>('/api/account/api-keys', { method: 'POST', body: { label: label.value.trim(), scopes: scopes.value } })
  } catch (e: any) {
    formError.value = e?.data?.statusMessage || 'Could not generate the key. Check the list before retrying.'
    busy.value = false
    return
  }
  created.value = key
  const { clientSecret: _secret, ...publicKey } = key
  keys.value = [publicKey, ...keys.value]
  label.value = ''; scopes.value = []; copied.value = ''
  busy.value = false
  closeModal(false)
  await nextTick()
  credentials.value?.focus({ preventScroll: true })
  credentials.value?.scrollIntoView({ behavior: window.matchMedia('(prefers-reduced-motion: reduce)').matches ? 'auto' : 'smooth', block: 'start' })
}
async function promptRevoke(key: Key, event: MouseEvent) {
  if (busy.value || revokeTarget.value) return
  revokeButton = event.currentTarget as HTMLButtonElement
  revokeError.value = ''
  revokeTarget.value = key
  await nextTick()
  revokeDialog.value?.showModal()
}
function closeRevokeDialog(revoked = false) {
  if (busy.value) return
  revokeDialog.value?.close()
  revokeTarget.value = null
  revokeError.value = ''
  nextTick(() => {
    if (!revoked && revokeButton?.isConnected) revokeButton.focus()
    else keysHeading.value?.focus()
    revokeButton = null
  })
}
function revokeBackdropClick(event: MouseEvent) {
  if (event.target === revokeDialog.value) closeRevokeDialog()
}
async function confirmRevoke() {
  const key = revokeTarget.value
  if (busy.value || !key) return
  busy.value = true; revokeError.value = ''; error.value = ''
  try {
    await $fetch(`/api/account/api-keys/${encodeURIComponent(key.id)}/revoke`, { method: 'POST' })
    key.isActive = false
    busy.value = false
    closeRevokeDialog(true)
  } catch (e: any) {
    revokeError.value = e?.data?.statusMessage || 'Could not revoke the key.'
  } finally { busy.value = false }
}
async function copy(value: string, name: string) {
  try { await navigator.clipboard.writeText(value); copied.value = `${name} copied.` }
  catch { copied.value = 'Copy failed. Select and copy the value manually.' }
}
onMounted(load)
</script>

<template>
  <section class="space-y-6" aria-label="API keys">
    <div class="flex flex-wrap items-start justify-between gap-4">
      <div>
        <h3 class="text-lg font-semibold">API keys</h3>
        <p class="mt-1 text-sm text-slate-500">Create credentials with only the permissions an integration needs. Tenant administrators can generate and revoke keys.</p>
      </div>
      <button ref="createButton" type="button" :disabled="loading || busy || !groups.length || !!created" class="rounded-lg bg-brand-700 px-4 py-2.5 text-sm font-semibold text-white hover:bg-brand-800 disabled:opacity-50" @click="openModal">Generate a key</button>
    </div>
    <p class="rounded-lg bg-amber-50 p-3 text-xs text-amber-900">Key authentication is not yet supported by the API. These credentials cannot be used to access endpoints until an authentication integration is added.</p>
    <p v-if="error" role="alert" class="rounded-lg bg-rose-50 p-3 text-sm text-rose-700">{{ error }} <button v-if="!groups.length" type="button" class="underline" @click="load">Retry</button></p>
    <p v-if="loading" class="text-sm text-slate-500">Loading API keys…</p>
    <template v-else>
      <div v-if="created" ref="credentials" tabindex="-1" class="scroll-mt-4 space-y-3 rounded-xl border border-amber-300 bg-amber-50 p-4 text-slate-900" role="region" aria-label="New API credentials">
        <h4 class="font-semibold">Save your credentials now</h4>
        <p class="text-sm">The client secret will not be shown again. Store it securely.</p>
        <div v-for="item in [{ name: 'Client ID', value: created.clientId }, { name: 'Client secret', value: created.clientSecret }]" :key="item.name" class="space-y-1">
          <div class="text-xs font-semibold">{{ item.name }}</div>
          <div class="flex flex-wrap items-center gap-2"><code class="break-all rounded bg-white p-2 text-xs">{{ item.value }}</code><button type="button" class="text-xs font-semibold underline" @click="copy(item.value, item.name)">Copy</button></div>
        </div>
        <p v-if="copied" role="status" class="text-xs">{{ copied }}</p>
        <button type="button" class="text-xs font-semibold underline" @click="created = null">I have saved these credentials</button>
      </div>
      <div class="space-y-3">
        <h4 ref="keysHeading" tabindex="-1" class="font-semibold">Existing keys</h4>
        <div class="overflow-x-auto rounded-xl border border-slate-200 dark:border-slate-700">
          <table class="w-full min-w-[800px] text-left text-sm">
            <caption class="sr-only">Existing API keys</caption>
            <thead class="bg-slate-50 text-xs text-slate-600 dark:bg-slate-800 dark:text-slate-300">
              <tr><th scope="col" class="px-4 py-3">Label / Client ID</th><th scope="col" class="px-4 py-3">Status</th><th scope="col" class="px-4 py-3">Scopes</th><th scope="col" class="px-4 py-3">Created</th><th scope="col" class="px-4 py-3">Last used</th><th scope="col" class="px-4 py-3">Actions</th></tr>
            </thead>
            <tbody class="divide-y divide-slate-200 dark:divide-slate-700">
              <tr v-if="!keys.length"><td colspan="6" class="px-4 py-6 text-center text-slate-500">No API keys yet.</td></tr>
              <tr v-for="key in keys" :key="key.id" class="align-top">
                <th scope="row" class="px-4 py-3 font-semibold"><span>{{ key.label || 'Unlabeled key' }}</span><span class="mt-1 block break-all font-mono text-xs font-normal text-slate-500">{{ key.clientId }}</span></th>
                <td class="px-4 py-3">{{ key.isActive ? 'Active' : 'Revoked' }}</td>
                <td class="max-w-xs break-words px-4 py-3 text-xs">{{ key.scopes.join(', ') || 'None' }}</td>
                <td class="px-4 py-3 text-xs text-slate-500">{{ key.createdAt || 'Unknown' }}</td>
                <td class="px-4 py-3 text-xs text-slate-500">{{ key.lastUsedAt || 'Never' }}</td>
                <td class="px-4 py-3"><button v-if="key.isActive" type="button" :disabled="busy" :aria-label="`Revoke ${key.label || key.clientId}`" class="text-xs font-semibold text-rose-700 underline disabled:opacity-50" @click="promptRevoke(key, $event)">Revoke</button><span v-else class="text-xs text-slate-500">—</span></td>
              </tr>
            </tbody>
          </table>
        </div>
      </div>
    </template>
    <Teleport to="body">
      <dialog v-if="modalOpen" ref="dialog" aria-labelledby="api-key-dialog-title" aria-describedby="api-key-dialog-description" class="m-auto max-h-[90vh] w-[calc(100%-2rem)] max-w-3xl overflow-y-auto rounded-xl border border-slate-200 bg-white p-0 text-slate-900 shadow-xl backdrop:bg-slate-950/60 dark:border-slate-700 dark:bg-[#15201e] dark:text-white" @cancel.prevent="closeModal()" @click="backdropClick">
      <form class="space-y-5 p-5 sm:p-6" @submit.prevent="generate">
        <div class="flex items-start justify-between gap-4"><div><h4 id="api-key-dialog-title" class="text-lg font-semibold">Generate a key</h4><p id="api-key-dialog-description" class="mt-1 text-xs text-slate-500">Choose individual permissions. Broad group permissions are separate scopes.</p></div><button type="button" :disabled="busy" aria-label="Close" class="rounded px-2 py-1 text-xl text-slate-500 hover:bg-slate-100 disabled:opacity-50 dark:hover:bg-slate-800" @click="closeModal()">×</button></div>
        <p v-if="formError" role="alert" class="rounded-lg bg-rose-50 p-3 text-sm text-rose-700">{{ formError }}</p>
        <label class="block text-sm font-medium">Label <input v-model="label" autofocus :disabled="busy" maxlength="100" required placeholder="e.g. Accounting integration" class="mt-1 block w-full rounded-lg border border-slate-300 bg-transparent px-3 py-2 text-sm dark:border-slate-700" /></label>
        <fieldset :disabled="busy" class="space-y-3"><legend class="mb-2 text-sm font-medium">Scopes <span class="text-slate-500">({{ scopes.length }} selected)</span></legend>
          <div v-for="group in groups" :key="group.systemName" class="rounded-lg border border-slate-200 p-3 dark:border-slate-700">
            <label class="flex items-start gap-2 text-sm font-semibold"><input v-model="scopes" type="checkbox" :value="group.systemName" class="mt-1" /><span>{{ group.friendlyName }} <span class="font-normal text-slate-500">— broad permission</span><small class="block font-normal text-slate-500">{{ group.description }} · {{ group.systemName }}</small></span></label>
            <div class="mt-3 grid gap-3 pl-5 sm:grid-cols-2">
              <label v-for="permission in group.subPermissions" :key="permission.systemName" class="flex items-start gap-2 text-sm"><input v-model="scopes" type="checkbox" :value="permission.systemName" class="mt-1" /><span>{{ permission.friendlyName }}<small class="block text-slate-500">{{ permission.description }} · {{ permission.systemName }}</small></span></label>
            </div>
          </div>
        </fieldset>
        <div class="flex flex-wrap justify-end gap-3"><button type="button" :disabled="busy" class="rounded-lg border border-slate-300 px-4 py-2.5 text-sm font-semibold disabled:opacity-50 dark:border-slate-700" @click="closeModal()">Cancel</button><button type="submit" :disabled="busy || !groups.length" class="rounded-lg bg-brand-700 px-4 py-2.5 text-sm font-semibold text-white disabled:opacity-50">{{ busy ? 'Working…' : 'Generate API key' }}</button></div>
      </form>
      </dialog>
      <dialog v-if="revokeTarget" ref="revokeDialog" aria-labelledby="revoke-key-title" aria-describedby="revoke-key-description" class="m-auto w-[calc(100%-2rem)] max-w-md rounded-xl border border-slate-200 bg-white p-0 text-slate-900 shadow-xl backdrop:bg-slate-950/60 dark:border-slate-700 dark:bg-[#15201e] dark:text-white" @cancel.prevent="closeRevokeDialog()" @click="revokeBackdropClick">
        <div class="space-y-4 p-5 sm:p-6">
          <div class="flex items-start justify-between gap-4">
            <h4 id="revoke-key-title" class="text-lg font-semibold">Revoke API key?</h4>
            <button type="button" :disabled="busy" aria-label="Close" class="rounded px-2 py-1 text-xl text-slate-500 hover:bg-slate-100 disabled:opacity-50 dark:hover:bg-slate-800" @click="closeRevokeDialog()">×</button>
          </div>
          <p id="revoke-key-description" class="break-words text-sm text-slate-600 dark:text-slate-300">Revoke <strong>{{ revokeTarget.label || revokeTarget.clientId }}</strong>? This action cannot be undone.</p>
          <p v-if="revokeError" role="alert" class="rounded-lg bg-rose-50 p-3 text-sm text-rose-700">{{ revokeError }}</p>
          <div class="flex flex-wrap justify-end gap-3">
            <button type="button" autofocus :disabled="busy" class="rounded-lg border border-slate-300 px-4 py-2.5 text-sm font-semibold disabled:opacity-50 dark:border-slate-700" @click="closeRevokeDialog()">Cancel</button>
            <button type="button" :disabled="busy" class="rounded-lg bg-rose-700 px-4 py-2.5 text-sm font-semibold text-white hover:bg-rose-800 disabled:opacity-50" @click="confirmRevoke">{{ busy ? 'Revoking…' : 'Revoke key' }}</button>
          </div>
        </div>
      </dialog>
    </Teleport>
  </section>
</template>
