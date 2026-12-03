<script setup lang="ts">
import {
  Check,
  ChevronDown,
  ChevronRight,
  Lock,
  Pencil,
  Plus,
  RefreshCw,
  Search,
  ShieldCheck,
  Trash2,
  X,
} from '@lucide/vue'
import {
  extractErrorMessage,
  type PermissionGroup,
  type RoleRecord,
} from '../../../features/user-management/types'

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'Roles & Permissions' })

const request = useRequestFetch()

const permissionGroups = ref<PermissionGroup[]>([])
const roles = ref<RoleRecord[]>([])
const loading = ref(true)
const saving = ref(false)
const error = ref('')
const notice = ref('')

const roleSearch = ref('')
const permissionSearch = ref('')
const selectedRoleId = ref<string | null>(null)
const draftPermissions = ref<string[]>([])
const collapsedModules = ref(new Set<string>())

// Slide-over drawer state for Create / Edit role
const drawerOpen = ref(false)
const editingRole = ref<RoleRecord | null>(null)
const drawerError = ref('')
const drawerSearch = ref('')
const form = reactive({
  name: '',
  description: '',
  permissions: [] as string[],
})

// Delete confirmation modal
const deletingRole = ref<RoleRecord | null>(null)
const deleteError = ref('')

const allPermissionNames = computed(() =>
  permissionGroups.value.flatMap((g) => g.subPermissions.map((p) => p.systemName)),
)

const selectedRole = computed(() =>
  roles.value.find((r) => r.id === selectedRoleId.value) ?? null,
)

const filteredRoles = computed(() => {
  const q = roleSearch.value.trim().toLowerCase()
  if (!q) return roles.value
  return roles.value.filter(
    (r) =>
      r.name.toLowerCase().includes(q) ||
      (r.description || '').toLowerCase().includes(q),
  )
})

const filteredModules = computed(() => {
  const q = permissionSearch.value.trim().toLowerCase()
  if (!q) return permissionGroups.value
  return permissionGroups.value
    .map((group) => {
      const groupMatches =
        group.friendlyName.toLowerCase().includes(q) ||
        group.description.toLowerCase().includes(q)
      if (groupMatches) return group
      const subs = group.subPermissions.filter(
        (p) =>
          p.friendlyName.toLowerCase().includes(q) ||
          p.systemName.toLowerCase().includes(q) ||
          p.description.toLowerCase().includes(q),
      )
      return { ...group, subPermissions: subs }
    })
    .filter((group) => group.subPermissions.length > 0)
})

const drawerFilteredModules = computed(() => {
  const q = drawerSearch.value.trim().toLowerCase()
  if (!q) return permissionGroups.value
  return permissionGroups.value
    .map((group) => {
      const groupMatches = group.friendlyName.toLowerCase().includes(q)
      if (groupMatches) return group
      const subs = group.subPermissions.filter(
        (p) =>
          p.friendlyName.toLowerCase().includes(q) ||
          p.systemName.toLowerCase().includes(q),
      )
      return { ...group, subPermissions: subs }
    })
    .filter((group) => group.subPermissions.length > 0)
})

const isWildcardDraft = computed(() => draftPermissions.value.includes('*'))

const isMatrixDirty = computed(() => {
  if (!selectedRole.value) return false
  const orig = [...new Set(selectedRole.value.permissions || [])].sort()
  const curr = [...new Set(draftPermissions.value)].sort()
  if (orig.length !== curr.length) return true
  return orig.some((v, idx) => v !== curr[idx])
})

function hasDraftPermission(systemName: string) {
  return isWildcardDraft.value || draftPermissions.value.includes(systemName)
}

function moduleSelectedCount(group: PermissionGroup) {
  if (isWildcardDraft.value) return group.subPermissions.length
  return group.subPermissions.filter((p) => draftPermissions.value.includes(p.systemName)).length
}

function togglePermission(systemName: string) {
  if (isWildcardDraft.value) {
    // Switching from wildcard to granular: expand all except toggled permission
    draftPermissions.value = allPermissionNames.value.filter((name) => name !== systemName)
    return
  }
  if (draftPermissions.value.includes(systemName)) {
    draftPermissions.value = draftPermissions.value.filter((p) => p !== systemName)
  } else {
    draftPermissions.value = [...draftPermissions.value, systemName]
  }
}

function toggleModule(group: PermissionGroup) {
  const names = group.subPermissions.map((p) => p.systemName)
  const allSelected = names.every((name) => hasDraftPermission(name))
  if (isWildcardDraft.value) {
    draftPermissions.value = allPermissionNames.value.filter((name) => !names.includes(name))
    return
  }
  if (allSelected) {
    draftPermissions.value = draftPermissions.value.filter((p) => !names.includes(p))
  } else {
    const next = new Set(draftPermissions.value)
    names.forEach((n) => next.add(n))
    draftPermissions.value = Array.from(next)
  }
}

function selectAllDraft() {
  draftPermissions.value = [...allPermissionNames.value]
}

function clearAllDraft() {
  draftPermissions.value = []
}

function discardMatrixChanges() {
  if (selectedRole.value) {
    draftPermissions.value = [...(selectedRole.value.permissions || [])]
  }
}

function selectRole(role: RoleRecord) {
  selectedRoleId.value = role.id
  draftPermissions.value = [...(role.permissions || [])]
  notice.value = ''
}

function toggleModuleCollapse(systemName: string) {
  const next = new Set(collapsedModules.value)
  if (next.has(systemName)) next.delete(systemName)
  else next.add(systemName)
  collapsedModules.value = next
}

function countRolePermissions(role: RoleRecord) {
  if ((role.permissions || []).includes('*')) return allPermissionNames.value.length || 1
  return (role.permissions || []).length
}

function showNotice(msg: string) {
  notice.value = msg
  setTimeout(() => {
    if (notice.value === msg) notice.value = ''
  }, 4500)
}

async function loadData(preserveId?: string | null) {
  loading.value = true
  error.value = ''
  try {
    const [permsRes, rolesRes] = await Promise.all([
      request<{ data: PermissionGroup[] }>('/api/user-management/permissions'),
      request<{ data: RoleRecord[] }>('/api/user-management/roles', {
        query: { pageSize: 200 },
      }),
    ])
    permissionGroups.value = permsRes?.data || []
    roles.value = rolesRes?.data || []

    const targetId = preserveId ?? selectedRoleId.value
    const found = targetId ? roles.value.find((r) => r.id === targetId) : null
    const nextSelected = found ?? roles.value[0] ?? null
    if (nextSelected) {
      selectedRoleId.value = nextSelected.id
      draftPermissions.value = [...(nextSelected.permissions || [])]
    } else {
      selectedRoleId.value = null
      draftPermissions.value = []
    }
  } catch (e: any) {
    error.value = extractErrorMessage(e, 'Unable to load roles and permissions.')
  } finally {
    loading.value = false
  }
}

async function saveMatrixPermissions() {
  if (!selectedRole.value || saving.value) return
  saving.value = true
  error.value = ''
  try {
    const updated = await request<RoleRecord>(`/api/user-management/roles/${selectedRole.value.id}`, {
      method: 'PUT',
      body: { permissions: draftPermissions.value },
    })
    await loadData(updated?.id || selectedRole.value.id)
    showNotice(`Updated permissions for "${selectedRole.value?.name || 'role'}".`)
  } catch (e: any) {
    error.value = extractErrorMessage(e, 'Failed to save role permissions.')
  } finally {
    saving.value = false
  }
}

function openDrawer(role?: RoleRecord | null) {
  drawerError.value = ''
  drawerSearch.value = ''
  if (role) {
    editingRole.value = role
    form.name = role.name
    form.description = role.description || ''
    form.permissions = role.permissions?.includes('*')
      ? [...allPermissionNames.value]
      : [...(role.permissions || [])]
  } else {
    editingRole.value = null
    form.name = ''
    form.description = ''
    form.permissions = []
  }
  drawerOpen.value = true
}

function toggleDrawerPermission(systemName: string) {
  if (form.permissions.includes(systemName)) {
    form.permissions = form.permissions.filter((p) => p !== systemName)
  } else {
    form.permissions = [...form.permissions, systemName]
  }
}

function toggleDrawerModule(group: PermissionGroup) {
  const names = group.subPermissions.map((p) => p.systemName)
  const allSelected = names.every((n) => form.permissions.includes(n))
  if (allSelected) {
    form.permissions = form.permissions.filter((p) => !names.includes(p))
  } else {
    const next = new Set(form.permissions)
    names.forEach((n) => next.add(n))
    form.permissions = Array.from(next)
  }
}

async function submitDrawer() {
  if (saving.value) return
  const trimmedName = form.name.trim()
  if (!trimmedName) {
    drawerError.value = 'Role name is required.'
    return
  }
  saving.value = true
  drawerError.value = ''
  try {
    const body = {
      name: trimmedName,
      description: form.description.trim(),
      permissions: form.permissions,
    }
    if (editingRole.value) {
      const updated = await request<RoleRecord>(`/api/user-management/roles/${editingRole.value.id}`, {
        method: 'PUT',
        body,
      })
      drawerOpen.value = false
      await loadData(updated?.id || editingRole.value.id)
      showNotice(`Role "${trimmedName}" updated.`)
    } else {
      const created = await request<RoleRecord>('/api/user-management/roles', {
        method: 'POST',
        body,
      })
      drawerOpen.value = false
      await loadData(created?.id)
      showNotice(`Role "${trimmedName}" created.`)
    }
  } catch (e: any) {
    drawerError.value = extractErrorMessage(e, 'Unable to save role.')
  } finally {
    saving.value = false
  }
}

function promptDelete(role: RoleRecord) {
  deleteError.value = ''
  deletingRole.value = role
}

async function confirmDelete() {
  if (!deletingRole.value || saving.value) return
  saving.value = true
  deleteError.value = ''
  try {
    const removedName = deletingRole.value.name
    await request(`/api/user-management/roles/${deletingRole.value.id}`, { method: 'DELETE' })
    const wasSelected = selectedRoleId.value === deletingRole.value.id
    deletingRole.value = null
    await loadData(wasSelected ? null : selectedRoleId.value)
    showNotice(`Role "${removedName}" deleted.`)
  } catch (e: any) {
    deleteError.value = extractErrorMessage(e, 'Unable to delete role.')
  } finally {
    saving.value = false
  }
}

onMounted(() => loadData())
</script>

<template>
  <div class="space-y-6">
    <!-- Header -->
    <header class="flex flex-col justify-between gap-4 sm:flex-row sm:items-end">
      <div>
        <div class="mb-2 text-xs font-medium text-slate-400">
          General Ledger <span class="mx-1 text-slate-300">/</span> User Management <span class="mx-1 text-slate-300">/</span> Roles
        </div>
        <h1 class="text-[26px] font-semibold tracking-tight text-slate-900 dark:text-white sm:text-[30px]">
          Roles &amp; Permissions
        </h1>
        <p class="mt-1.5 max-w-2xl text-sm text-slate-500 dark:text-slate-400">
          Define system roles and configure granular module permissions across your workspace.
        </p>
      </div>
      <div class="flex items-center gap-2.5">
        <button
          type="button"
          :disabled="loading || saving"
          class="inline-flex h-10 items-center justify-center gap-1.5 rounded-lg border border-slate-200 bg-white px-3.5 text-xs font-semibold text-slate-700 hover:bg-slate-50 disabled:opacity-40 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-200"
          @click="loadData()"
        >
          <RefreshCw :size="14" :class="{ 'animate-spin': loading }" />
          Refresh
        </button>
        <button
          type="button"
          :disabled="loading || saving"
          class="inline-flex h-10 items-center justify-center gap-2 rounded-lg bg-brand-700 px-4 text-xs font-semibold text-white shadow-sm shadow-brand-900/15 hover:bg-brand-800 disabled:opacity-40"
          @click="openDrawer()"
        >
          <Plus :size="15" />
          Create Role
        </button>
      </div>
    </header>

    <!-- Alerts -->
    <p v-if="error" role="alert" class="rounded-lg border border-rose-200 bg-rose-50 px-4 py-3 text-xs font-medium text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300">
      {{ error }}
    </p>
    <p v-if="notice" role="status" class="rounded-lg border border-emerald-200 bg-emerald-50 px-4 py-3 text-xs font-medium text-emerald-800 dark:border-emerald-900 dark:bg-emerald-950/30 dark:text-emerald-300">
      {{ notice }}
    </p>

    <!-- Master-Detail Layout -->
    <div class="grid gap-6 lg:grid-cols-12">
      <!-- Left: System Roles list -->
      <aside class="lg:col-span-4">
        <section class="overflow-hidden rounded-xl border border-slate-200/80 bg-white shadow-sm dark:border-slate-800 dark:bg-[#15201e]">
          <div class="flex items-center justify-between border-b border-slate-100 px-5 py-4 dark:border-slate-800">
            <div class="flex items-center gap-2">
              <ShieldCheck :size="16" class="text-brand-600" />
              <h2 class="text-sm font-semibold text-slate-900 dark:text-white">System Roles</h2>
            </div>
            <span class="rounded-full bg-slate-100 px-2.5 py-0.5 text-[11px] font-semibold tabular-nums text-slate-600 dark:bg-slate-800 dark:text-slate-300">
              {{ roles.length }}
            </span>
          </div>

          <div class="border-b border-slate-100 p-3.5 dark:border-slate-800">
            <div class="relative">
              <Search :size="14" class="absolute left-3 top-1/2 -translate-y-1/2 text-slate-400" />
              <input
                v-model="roleSearch"
                type="search"
                aria-label="Search roles"
                placeholder="Search roles…"
                class="h-9 w-full rounded-lg border border-slate-200 bg-white pl-9 pr-3 text-xs outline-none focus:border-brand-500 focus:ring-2 focus:ring-brand-100 dark:border-slate-700 dark:bg-slate-900 dark:focus:ring-brand-900/30"
              />
            </div>
          </div>

          <div v-if="loading" class="p-8 text-center text-xs text-slate-400">
            Loading roles…
          </div>

          <div v-else-if="!filteredRoles.length" class="p-8 text-center">
            <p class="text-sm font-semibold text-slate-700 dark:text-slate-200">No roles found</p>
            <p class="mt-1 text-xs text-slate-400">Create a new system role to configure permissions.</p>
          </div>

          <ul v-else class="max-h-[640px] divide-y divide-slate-100 overflow-y-auto dark:divide-slate-800">
            <li
              v-for="role in filteredRoles"
              :key="role.id"
              class="group relative cursor-pointer transition-colors"
              :class="role.id === selectedRoleId
                ? 'bg-brand-50/70 dark:bg-brand-900/20'
                : 'hover:bg-slate-50/80 dark:hover:bg-slate-900/40'"
              @click="selectRole(role)"
            >
              <div
                v-if="role.id === selectedRoleId"
                class="absolute inset-y-0 left-0 w-1 bg-brand-600"
              />
              <div class="flex items-start justify-between gap-3 px-5 py-3.5">
                <div class="min-w-0 flex-1">
                  <div class="flex items-center gap-2">
                    <span class="truncate text-xs font-semibold text-slate-900 dark:text-white">
                      {{ role.name }}
                    </span>
                    <span
                      v-if="(role.permissions || []).includes('*')"
                      class="rounded bg-amber-100 px-1.5 py-0.5 text-[10px] font-semibold text-amber-800 dark:bg-amber-950/60 dark:text-amber-300"
                    >
                      All
                    </span>
                  </div>
                  <p class="mt-1 line-clamp-2 text-[11px] leading-relaxed text-slate-500 dark:text-slate-400">
                    {{ role.description || 'No description provided.' }}
                  </p>
                  <div class="mt-2 flex items-center gap-2">
                    <span class="inline-flex items-center rounded-md bg-slate-100 px-2 py-0.5 text-[10px] font-medium tabular-nums text-slate-600 dark:bg-slate-800 dark:text-slate-300">
                      {{ countRolePermissions(role) }} permissions
                    </span>
                  </div>
                </div>
                <div class="flex shrink-0 items-center gap-1 opacity-75 group-hover:opacity-100" @click.stop>
                  <button
                    type="button"
                    :aria-label="`Edit ${role.name}`"
                    title="Edit role"
                    class="rounded-md p-1.5 text-slate-400 hover:bg-white hover:text-slate-700 dark:hover:bg-slate-800 dark:hover:text-slate-200"
                    @click="openDrawer(role)"
                  >
                    <Pencil :size="13" />
                  </button>
                  <button
                    type="button"
                    :aria-label="`Delete ${role.name}`"
                    title="Delete role"
                    class="rounded-md p-1.5 text-slate-400 hover:bg-rose-50 hover:text-rose-600 dark:hover:bg-rose-950/30"
                    @click="promptDelete(role)"
                  >
                    <Trash2 :size="13" />
                  </button>
                </div>
              </div>
            </li>
          </ul>
        </section>
      </aside>

      <!-- Right: Permission Matrix -->
      <main class="lg:col-span-8">
        <section class="overflow-hidden rounded-xl border border-slate-200/80 bg-white shadow-sm dark:border-slate-800 dark:bg-[#15201e]">
          <template v-if="selectedRole">
            <!-- Selected Role Header -->
            <div class="flex flex-wrap items-start justify-between gap-4 border-b border-slate-100 px-6 py-5 dark:border-slate-800">
              <div class="min-w-0 flex-1">
                <div class="flex flex-wrap items-center gap-2.5">
                  <h2 class="text-base font-semibold text-slate-900 dark:text-white">
                    {{ selectedRole.name }}
                  </h2>
                  <span class="rounded-full bg-brand-50 px-2.5 py-0.5 text-[11px] font-semibold tabular-nums text-brand-700 dark:bg-brand-900/40 dark:text-brand-300">
                    {{ isWildcardDraft ? allPermissionNames.length : draftPermissions.length }} / {{ allPermissionNames.length }} enabled
                  </span>
                  <span
                    v-if="isMatrixDirty"
                    class="rounded-full bg-amber-50 px-2.5 py-0.5 text-[11px] font-semibold text-amber-700 dark:bg-amber-950/40 dark:text-amber-300"
                  >
                    Unsaved changes
                  </span>
                </div>
                <p class="mt-1 text-xs text-slate-500 dark:text-slate-400">
                  {{ selectedRole.description || 'Toggle individual permissions or entire modules below.' }}
                </p>
              </div>
              <div class="flex flex-wrap items-center gap-2">
                <button
                  type="button"
                  :disabled="saving"
                  class="rounded-lg border border-slate-200 px-3 py-1.5 text-xs font-medium text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800"
                  @click="selectAllDraft"
                >
                  Select All
                </button>
                <button
                  type="button"
                  :disabled="saving"
                  class="rounded-lg border border-slate-200 px-3 py-1.5 text-xs font-medium text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800"
                  @click="clearAllDraft"
                >
                  Clear All
                </button>
                <button
                  v-if="isMatrixDirty"
                  type="button"
                  :disabled="saving"
                  class="rounded-lg border border-slate-200 px-3 py-1.5 text-xs font-medium text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300"
                  @click="discardMatrixChanges"
                >
                  Discard
                </button>
                <button
                  type="button"
                  :disabled="!isMatrixDirty || saving"
                  class="inline-flex items-center gap-1.5 rounded-lg bg-brand-700 px-3.5 py-1.5 text-xs font-semibold text-white shadow-sm hover:bg-brand-800 disabled:cursor-not-allowed disabled:opacity-40"
                  @click="saveMatrixPermissions"
                >
                  <Check :size="14" />
                  {{ saving ? 'Saving…' : 'Save Permissions' }}
                </button>
              </div>
            </div>

            <!-- Wildcard banner -->
            <div
              v-if="isWildcardDraft"
              class="flex items-center gap-2.5 border-b border-amber-100 bg-amber-50/70 px-6 py-3 text-xs text-amber-800 dark:border-amber-900/40 dark:bg-amber-950/20 dark:text-amber-300"
            >
              <Lock :size="14" class="shrink-0" />
              <span>
                <strong>Full Administrative Access (<code>*</code>)</strong> — this role grants all current and future permissions. Uncheck any permission below to switch to granular selection.
              </span>
            </div>

            <!-- Filter Bar -->
            <div class="border-b border-slate-100 px-6 py-3.5 dark:border-slate-800">
              <div class="relative max-w-md">
                <Search :size="14" class="absolute left-3 top-1/2 -translate-y-1/2 text-slate-400" />
                <input
                  v-model="permissionSearch"
                  type="search"
                  aria-label="Search modules or permissions"
                  placeholder="Search modules or permissions…"
                  class="h-9 w-full rounded-lg border border-slate-200 bg-white pl-9 pr-3 text-xs outline-none focus:border-brand-500 focus:ring-2 focus:ring-brand-100 dark:border-slate-700 dark:bg-slate-900 dark:focus:ring-brand-900/30"
                />
              </div>
            </div>

            <!-- Module Accordions & Checkboxes -->
            <div class="divide-y divide-slate-100 dark:divide-slate-800">
              <div
                v-for="group in filteredModules"
                :key="group.systemName"
                class="px-6 py-4"
              >
                <div class="flex items-center justify-between gap-3">
                  <button
                    type="button"
                    class="flex min-w-0 flex-1 items-center gap-2.5 text-left"
                    @click="toggleModuleCollapse(group.systemName)"
                  >
                    <ChevronRight
                      v-if="collapsedModules.has(group.systemName)"
                      :size="15"
                      class="shrink-0 text-slate-400"
                    />
                    <ChevronDown v-else :size="15" class="shrink-0 text-slate-400" />
                    <div class="min-w-0">
                      <div class="flex items-center gap-2">
                        <h3 class="text-xs font-semibold text-slate-900 dark:text-white">
                          {{ group.friendlyName }}
                        </h3>
                        <span class="rounded-full bg-slate-100 px-2 py-0.5 text-[10px] font-semibold tabular-nums text-slate-600 dark:bg-slate-800 dark:text-slate-300">
                          {{ moduleSelectedCount(group) }} / {{ group.subPermissions.length }}
                        </span>
                      </div>
                      <p class="mt-0.5 text-[11px] text-slate-400">
                        {{ group.description }}
                      </p>
                    </div>
                  </button>
                  <button
                    type="button"
                    class="shrink-0 text-[11px] font-semibold text-brand-700 hover:underline dark:text-brand-300"
                    @click="toggleModule(group)"
                  >
                    {{ moduleSelectedCount(group) === group.subPermissions.length ? 'Deselect module' : 'Select module' }}
                  </button>
                </div>

                <div
                  v-if="!collapsedModules.has(group.systemName)"
                  class="mt-3.5 grid gap-2.5 sm:grid-cols-2"
                >
                  <label
                    v-for="perm in group.subPermissions"
                    :key="perm.systemName"
                    class="flex cursor-pointer items-start gap-3 rounded-lg border p-3 transition-colors"
                    :class="hasDraftPermission(perm.systemName)
                      ? 'border-brand-200 bg-brand-50/40 dark:border-brand-800 dark:bg-brand-950/20'
                      : 'border-slate-200/80 bg-white hover:border-slate-300 dark:border-slate-800 dark:bg-slate-900/30'"
                  >
                    <input
                      type="checkbox"
                      :checked="hasDraftPermission(perm.systemName)"
                      class="mt-0.5 h-4 w-4 rounded border-slate-300 text-brand-600 focus:ring-brand-500"
                      @change="togglePermission(perm.systemName)"
                    />
                    <div class="min-w-0 flex-1">
                      <div class="flex flex-wrap items-center gap-1.5">
                        <span class="text-xs font-medium text-slate-800 dark:text-slate-100">
                          {{ perm.friendlyName }}
                        </span>
                      </div>
                      <p class="mt-0.5 text-[11px] leading-snug text-slate-400">
                        {{ perm.description }}
                      </p>
                      <code class="mt-1 inline-block rounded bg-slate-100 px-1.5 py-0.5 text-[10px] text-slate-500 dark:bg-slate-800 dark:text-slate-400">
                        {{ perm.systemName }}
                      </code>
                    </div>
                  </label>
                </div>
              </div>

              <div v-if="!filteredModules.length" class="p-10 text-center text-xs text-slate-400">
                No permissions matched "{{ permissionSearch }}".
              </div>
            </div>
          </template>

          <div v-else class="p-12 text-center">
            <ShieldCheck :size="28" class="mx-auto text-slate-300" />
            <p class="mt-3 text-sm font-semibold text-slate-700 dark:text-slate-200">
              {{ loading ? 'Loading permission matrix…' : 'Select a role to view permissions' }}
            </p>
            <p class="mt-1 text-xs text-slate-400">
              Choose a role on the left or create a new system role.
            </p>
          </div>
        </section>
      </main>
    </div>

    <!-- Modal: Create / Edit System Role -->
    <div
      v-if="drawerOpen"
      class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4 backdrop-blur-sm"
      @click.self="!saving && (drawerOpen = false)"
      @keydown.esc="!saving && (drawerOpen = false)"
    >
      <section
        role="dialog"
        aria-modal="true"
        aria-labelledby="role-drawer-title"
        class="flex max-h-[90vh] w-full max-w-2xl flex-col overflow-hidden rounded-2xl border border-slate-200 bg-white shadow-2xl dark:border-slate-700 dark:bg-[#172321]"
      >
        <div class="flex items-start justify-between border-b border-slate-100 px-6 py-5 dark:border-slate-800">
          <div>
            <h2 id="role-drawer-title" class="text-base font-semibold text-slate-900 dark:text-white">
              {{ editingRole ? 'Edit System Role' : 'Create New System Role' }}
            </h2>
            <p class="mt-1 text-xs text-slate-500 dark:text-slate-400">
              Configure the role name, description, and assigned module permissions.
            </p>
          </div>
          <button
            type="button"
            aria-label="Close modal"
            :disabled="saving"
            class="rounded-lg p-1.5 text-slate-400 hover:bg-slate-100 dark:hover:bg-slate-800"
            @click="drawerOpen = false"
          >
            <X :size="18" />
          </button>
        </div>

        <form class="flex flex-1 flex-col overflow-hidden" @submit.prevent="submitDrawer">
          <div class="flex-1 space-y-5 overflow-y-auto px-6 py-5">
            <div>
              <label class="block text-xs font-semibold text-slate-700 dark:text-slate-200">
                Role Name <span class="text-rose-500">*</span>
              </label>
              <input
                v-model="form.name"
                required
                maxlength="120"
                placeholder="e.g. Senior Accountant"
                class="mt-1.5 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-sm outline-none focus:border-brand-500 focus:ring-2 focus:ring-brand-100 dark:border-slate-700"
              />
            </div>

            <div>
              <label class="block text-xs font-semibold text-slate-700 dark:text-slate-200">
                Description
              </label>
              <textarea
                v-model="form.description"
                rows="3"
                maxlength="500"
                placeholder="Describe responsibilities and scope for this role…"
                class="mt-1.5 w-full rounded-lg border border-slate-200 bg-transparent p-3 text-sm outline-none focus:border-brand-500 focus:ring-2 focus:ring-brand-100 dark:border-slate-700"
              />
            </div>

            <div class="space-y-3">
              <div class="flex items-center justify-between">
                <span class="text-xs font-semibold text-slate-700 dark:text-slate-200">
                  Permissions ({{ form.permissions.length }} selected)
                </span>
                <div class="flex items-center gap-3">
                  <button
                    type="button"
                    class="text-[11px] font-semibold text-brand-700 hover:underline dark:text-brand-300"
                    @click="form.permissions = [...allPermissionNames]"
                  >
                    Select All
                  </button>
                  <button
                    type="button"
                    class="text-[11px] font-medium text-slate-500 hover:underline"
                    @click="form.permissions = []"
                  >
                    Clear
                  </button>
                </div>
              </div>

              <div class="relative">
                <Search :size="14" class="absolute left-3 top-1/2 -translate-y-1/2 text-slate-400" />
                <input
                  v-model="drawerSearch"
                  type="search"
                  placeholder="Filter permissions…"
                  class="h-9 w-full rounded-lg border border-slate-200 bg-white pl-9 pr-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900"
                />
              </div>

              <div class="space-y-3">
                <div
                  v-for="group in drawerFilteredModules"
                  :key="group.systemName"
                  class="rounded-lg border border-slate-200/80 p-3 dark:border-slate-800"
                >
                  <div class="flex items-center justify-between gap-2">
                    <span class="text-xs font-semibold text-slate-800 dark:text-slate-100">
                      {{ group.friendlyName }}
                    </span>
                    <button
                      type="button"
                      class="text-[11px] font-semibold text-brand-700 hover:underline dark:text-brand-300"
                      @click="toggleDrawerModule(group)"
                    >
                      {{ group.subPermissions.every((p) => form.permissions.includes(p.systemName)) ? 'Uncheck' : 'Check all' }}
                    </button>
                  </div>
                  <div class="mt-2 grid gap-1.5">
                    <label
                      v-for="perm in group.subPermissions"
                      :key="perm.systemName"
                      class="flex cursor-pointer items-center gap-2 rounded px-1.5 py-1 text-xs hover:bg-slate-50 dark:hover:bg-slate-900/40"
                    >
                      <input
                        type="checkbox"
                        :checked="form.permissions.includes(perm.systemName)"
                        class="h-3.5 w-3.5 rounded border-slate-300 text-brand-600 focus:ring-brand-500"
                        @change="toggleDrawerPermission(perm.systemName)"
                      />
                      <span class="flex-1 text-slate-700 dark:text-slate-200">{{ perm.friendlyName }}</span>
                      <code class="text-[10px] text-slate-400">{{ perm.systemName }}</code>
                    </label>
                  </div>
                </div>
              </div>
            </div>

            <p v-if="drawerError" role="alert" class="rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-xs text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300">
              {{ drawerError }}
            </p>
          </div>

          <div class="flex items-center justify-end gap-3 border-t border-slate-100 px-6 py-4 dark:border-slate-800">
            <button
              type="button"
              :disabled="saving"
              class="rounded-lg border border-slate-200 px-4 py-2 text-xs font-semibold text-slate-600 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300"
              @click="drawerOpen = false"
            >
              Cancel
            </button>
            <button
              type="submit"
              :disabled="saving"
              class="inline-flex items-center gap-1.5 rounded-lg bg-brand-700 px-4 py-2 text-xs font-semibold text-white shadow-sm hover:bg-brand-800 disabled:opacity-40"
            >
              <Check :size="14" />
              {{ saving ? 'Saving…' : (editingRole ? 'Save Changes' : 'Create Role') }}
            </button>
          </div>
        </form>
      </section>
    </div>

    <!-- Delete Confirmation Modal -->
    <div v-if="deletingRole" class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4 backdrop-blur-sm">
      <section
        role="dialog"
        aria-modal="true"
        aria-labelledby="delete-role-title"
        class="w-full max-w-md rounded-2xl border border-slate-200 bg-white p-6 shadow-xl dark:border-slate-700 dark:bg-[#172321]"
      >
        <h2 id="delete-role-title" class="text-base font-semibold text-slate-900 dark:text-white">
          Delete role "{{ deletingRole.name }}"?
        </h2>
        <p class="mt-2 text-xs leading-relaxed text-slate-500 dark:text-slate-400">
          This permanently deletes the role. Roles currently assigned to users or user groups cannot be deleted until unassigned.
        </p>
        <p v-if="deleteError" role="alert" class="mt-3 rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-xs text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300">
          {{ deleteError }}
        </p>
        <div class="mt-5 flex justify-end gap-3">
          <button
            type="button"
            :disabled="saving"
            class="rounded-lg border border-slate-200 px-4 py-2 text-xs font-semibold text-slate-600 dark:border-slate-700 dark:text-slate-300"
            @click="deletingRole = null"
          >
            Cancel
          </button>
          <button
            type="button"
            :disabled="saving"
            class="rounded-lg bg-rose-600 px-4 py-2 text-xs font-semibold text-white hover:bg-rose-700 disabled:opacity-40"
            @click="confirmDelete"
          >
            {{ saving ? 'Deleting…' : 'Delete Role' }}
          </button>
        </div>
      </section>
    </div>
  </div>
</template>
