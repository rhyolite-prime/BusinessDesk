<script setup lang="ts">
import type { PermissionGroup } from '../features/user-management/types'

type Key = { id: string; clientId: string; label: string | null; scopes: string[]; isActive: boolean; createdAt: string | null; lastUsedAt: string | null }
type KeyData = { keys: Key[]; permissionGroups: PermissionGroup[] }
const keys = ref<Key[]>([])
const groups = ref<PermissionGroup[]>([])
const loading = ref(true), busy = ref(false), error = ref('')
const label = ref(''), scopes = ref<string[]>([])
const created = ref<(Key & { clientSecret: string }) | null>(null)
const copied = ref('')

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
  if (!label.value.trim() || !scopes.value.length) { error.value = 'Enter a label and select at least one scope.'; return }
  busy.value = true; error.value = ''
  try {
    const key = await $fetch<Key & { clientSecret: string }>('/api/account/api-keys', { method: 'POST', body: { label: label.value.trim(), scopes: scopes.value } })
    created.value = key; const { clientSecret: _secret, ...publicKey } = key; keys.value = [publicKey, ...keys.value]; label.value = ''; scopes.value = []; copied.value = ''
  } catch (e: any) { error.value = e?.data?.statusMessage || 'Could not generate the key. Check the list before retrying.' }
  finally { busy.value = false }
}
async function revoke(key: Key) {
  if (busy.value || !window.confirm(`Revoke "${key.label || key.clientId}"? This cannot be undone.`)) return
  busy.value = true; error.value = ''
  try {
    await $fetch(`/api/account/api-keys/${encodeURIComponent(key.id)}/revoke`, { method: 'POST' })
    key.isActive = false
  } catch (e: any) { error.value = e?.data?.statusMessage || 'Could not revoke the key.' }
  finally { busy.value = false }
}
async function copy(value: string, name: string) {
  try { await navigator.clipboard.writeText(value); copied.value = `${name} copied.` }
  catch { copied.value = 'Copy failed. Select and copy the value manually.' }
}
onMounted(load)
</script>

<template>
  <section class="space-y-6" aria-label="API keys">
    <div>
      <h3 class="text-lg font-semibold">API keys</h3>
      <p class="mt-1 text-sm text-slate-500">Create credentials with only the permissions an integration needs. Tenant administrators can generate and revoke keys.</p>
      <p class="mt-2 rounded-lg bg-amber-50 p-3 text-xs text-amber-900">Key authentication is not yet supported by the API. These credentials cannot be used to access endpoints until an authentication integration is added.</p>
    </div>
    <p v-if="error" role="alert" class="rounded-lg bg-rose-50 p-3 text-sm text-rose-700">{{ error }} <button v-if="!groups.length" type="button" class="underline" @click="load">Retry</button></p>
    <p v-if="loading" class="text-sm text-slate-500">Loading API keys…</p>
    <template v-else>
      <div v-if="created" class="space-y-3 rounded-xl border border-amber-300 bg-amber-50 p-4 text-slate-900" role="status">
        <h4 class="font-semibold">Save your credentials now</h4>
        <p class="text-sm">The client secret will not be shown again. Store it securely.</p>
        <div v-for="item in [{ name: 'Client ID', value: created.clientId }, { name: 'Client secret', value: created.clientSecret }]" :key="item.name" class="space-y-1">
          <div class="text-xs font-semibold">{{ item.name }}</div>
          <div class="flex flex-wrap items-center gap-2"><code class="break-all rounded bg-white p-2 text-xs">{{ item.value }}</code><button type="button" class="text-xs font-semibold underline" @click="copy(item.value, item.name)">Copy</button></div>
        </div>
        <p v-if="copied" class="text-xs">{{ copied }}</p>
        <button type="button" class="text-xs font-semibold underline" @click="created = null">I have saved these credentials</button>
      </div>
      <form class="space-y-4 rounded-xl border border-slate-200 p-4 dark:border-slate-700" @submit.prevent="generate">
        <div><h4 class="font-semibold">Generate a key</h4><p class="mt-1 text-xs text-slate-500">Choose individual permissions. Broad group permissions are separate scopes.</p></div>
        <label class="block text-sm font-medium">Label <input v-model="label" maxlength="100" required placeholder="e.g. Accounting integration" class="mt-1 block w-full rounded-lg border border-slate-300 bg-transparent px-3 py-2 text-sm dark:border-slate-700" /></label>
        <fieldset class="space-y-3"><legend class="mb-2 text-sm font-medium">Scopes <span class="text-slate-500">({{ scopes.length }} selected)</span></legend>
          <div v-for="group in groups" :key="group.systemName" class="rounded-lg border border-slate-200 p-3 dark:border-slate-700">
            <label class="flex items-start gap-2 text-sm font-semibold"><input v-model="scopes" type="checkbox" :value="group.systemName" class="mt-1" /><span>{{ group.friendlyName }} <span class="font-normal text-slate-500">— broad permission</span><small class="block font-normal text-slate-500">{{ group.description }} · {{ group.systemName }}</small></span></label>
            <div class="mt-3 grid gap-3 pl-5 sm:grid-cols-2">
              <label v-for="permission in group.subPermissions" :key="permission.systemName" class="flex items-start gap-2 text-sm"><input v-model="scopes" type="checkbox" :value="permission.systemName" class="mt-1" /><span>{{ permission.friendlyName }}<small class="block text-slate-500">{{ permission.description }} · {{ permission.systemName }}</small></span></label>
            </div>
          </div>
        </fieldset>
        <button type="submit" :disabled="busy || !groups.length || !!created" class="rounded-lg bg-brand-700 px-4 py-2.5 text-sm font-semibold text-white disabled:opacity-50">{{ busy ? 'Working…' : 'Generate API key' }}</button>
      </form>
      <div class="space-y-3"><h4 class="font-semibold">Existing keys</h4><p v-if="!keys.length" class="text-sm text-slate-500">No API keys yet.</p>
        <article v-for="key in keys" :key="key.id" class="rounded-xl border border-slate-200 p-4 dark:border-slate-700">
          <div class="flex flex-wrap items-start justify-between gap-3"><div><h5 class="text-sm font-semibold">{{ key.label || 'Unlabeled key' }} <span class="ml-2 text-xs font-normal text-slate-500">{{ key.isActive ? 'Active' : 'Revoked' }}</span></h5><p class="mt-1 break-all font-mono text-xs text-slate-500">{{ key.clientId }}</p></div><button v-if="key.isActive" type="button" :disabled="busy" class="text-xs font-semibold text-rose-700 underline disabled:opacity-50" @click="revoke(key)">Revoke</button></div>
          <p class="mt-2 text-xs text-slate-500">Created: {{ key.createdAt || 'Unknown' }} · Last used: {{ key.lastUsedAt || 'Never' }}</p><p class="mt-2 break-words text-xs">Scopes: {{ key.scopes.join(', ') || 'None' }}</p>
        </article>
      </div>
    </template>
  </section>
</template>
