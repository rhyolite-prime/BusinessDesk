<script setup lang="ts">
import {
  Check,
  ChevronDown,
  ChevronRight,
  Layers,
  Pencil,
  Plus,
  RefreshCw,
  Search,
  ShieldCheck,
  Trash2,
  UserPlus,
  Users,
  X,
} from '@lucide/vue'
import {
  extractErrorMessage,
  type PermissionGroup,
  type RoleRecord,
  type UserGroupRecord,
} from '../../../features/user-management/types'

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'User Groups' })

const request = useRequestFetch()

const groups = ref<UserGroupRecord[]>([])
const roles = ref<RoleRecord[]>([])
const permissionGroups = ref<PermissionGroup[]>([])

const loading = ref(true)
const saving = ref(false)
const error = ref('')
const notice = ref('')
const search = ref('')

// Create / Edit drawer
const formDrawerOpen = ref(false)
const editingGroup = ref<UserGroupRecord | null>(null)
const formError = ref('')
const form = reactive({
  title: '',
  description: '',
  parentId: '',
  roleIds: [] as string[],
})

// Assign Roles drawer
const assignDrawerGroup = ref<UserGroupRecord | null>(null)
const assignRoleIds = ref<string[]>([])
const assignSearch = ref('')
const assignError = ref('')

// Combined Matrix / By Role drawer
const matrixDrawerGroup = ref<UserGroupRecord | null>(null)
const matrixTab = ref<'matrix' | 'by-role'>('matrix')
const matrixSearch = ref('')
const expandedRoleIds = ref(new Set<string>())

// Delete confirmation modal
const deletingGroup = ref<UserGroupRecord | null>(null)
const deleteError = ref('')

const allPermissionNames = computed(() =>
  permissionGroups.value.flatMap((g) => g.subPermissions.map((p) => p.systemName)),
)

const groupNameMap = computed(() => new Map(groups.value.map((g) => [g.id, g.title])))

const childCountMap = computed(() => {
  const counts = new Map<string, number>()
  for (const g of groups.value) {
    if (g.parentId) counts.set(g.parentId, (counts.get(g.parentId) || 0) + 1)
  }
  return counts
})

const filteredGroups = computed(() => {
  const q = search.value.trim().toLowerCase()
  if (!q) return groups.value
  return groups.value.filter(
    (g) =>
      g.title.toLowerCase().includes(q) ||
      (g.description || '').toLowerCase().includes(q) ||
      (g.roles || []).some((r) => r.name.toLowerCase().includes(q)),
  )
})

const totalActiveMembers = computed(() =>
  groups.value.reduce((acc, g) => acc + (g.activeUsers || 0), 0),
)

const totalBlockedMembers = computed(() =>
  groups.value.reduce((acc, g) => acc + (g.blockedUsers || 0), 0),
)

const uniqueAssignedRolesCount = computed(() => {
  const ids = new Set<string>()
  groups.value.forEach((g) => (g.roles || []).forEach((r) => ids.add(r.id)))
  return ids.size
})

// Exclude self and descendants from Parent Group dropdown
const availableParentGroups = computed(() => {
  if (!editingGroup.value) return groups.value
  const selfId = editingGroup.value.id
  const childrenByParent = new Map<string, string[]>()
  for (const g of groups.value) {
    if (g.parentId) {
      const list = childrenByParent.get(g.parentId) || []
      list.push(g.id)
      childrenByParent.set(g.parentId, list)
    }
  }
  const excluded = new Set<string>([selfId])
  const queue = [selfId]
  while (queue.length) {
    const curr = queue.shift()!
    for (const childId of childrenByParent.get(curr) || []) {
      if (!excluded.has(childId)) {
        excluded.add(childId)
        queue.push(childId)
      }
    }
  }
  return groups.value.filter((g) => !excluded.has(g.id))
})

const filteredAssignableRoles = computed(() => {
  const q = assignSearch.value.trim().toLowerCase()
  if (!q) return roles.value
  return roles.value.filter(
    (r) =>
      r.name.toLowerCase().includes(q) ||
      (r.description || '').toLowerCase().includes(q),
  )
})

const assignPreviewPermissionCount = computed(() => {
  const selected = roles.value.filter((r) => assignRoleIds.value.includes(r.id))
  const perms = new Set<string>()
  for (const r of selected) {
    if ((r.permissions || []).includes('*')) return allPermissionNames.value.length || 1
    for (const p of r.permissions || []) perms.add(p)
  }
  return perms.size
})

// Matrix drawer computations
const matrixGroupRoles = computed(() => {
  if (!matrixDrawerGroup.value) return []
  return (matrixDrawerGroup.value.roles || []).map((gr) => {
    const full = roles.value.find((r) => r.id === gr.id)
    return {
      id: gr.id,
      name: full?.name || gr.name,
      description: full?.description || gr.description || '',
      permissions: full?.permissions || gr.permissions || [],
    }
  })
})

const matrixGrantingRolesMap = computed(() => {
  const map = new Map<string, string[]>()
  for (const r of matrixGroupRoles.value) {
    const granted = (r.permissions || []).includes('*')
      ? allPermissionNames.value
      : (r.permissions || [])
    for (const perm of granted) {
      const list = map.get(perm) || []
      list.push(r.name)
      map.set(perm, list)
    }
  }
  return map
})

const filteredMatrixModules = computed(() => {
  const q = matrixSearch.value.trim().toLowerCase()
  if (!q) return permissionGroups.value
  return permissionGroups.value
    .map((group) => {
      if (group.friendlyName.toLowerCase().includes(q)) return group
      const subs = group.subPermissions.filter(
        (p) =>
          p.friendlyName.toLowerCase().includes(q) ||
          p.systemName.toLowerCase().includes(q),
      )
      return { ...group, subPermissions: subs }
    })
    .filter((group) => group.subPermissions.length > 0)
})

function rolePermCount(role: { permissions?: string[] }) {
  if ((role.permissions || []).includes('*')) return allPermissionNames.value.length || 1
  return (role.permissions || []).length
}

function showNotice(msg: string) {
  notice.value = msg
  setTimeout(() => {
    if (notice.value === msg) notice.value = ''
  }, 4500)
}

async function loadData() {
  loading.value = true
  error.value = ''
  try {
    const [groupsRes, rolesRes, permsRes] = await Promise.all([
      request<{ data: UserGroupRecord[] }>('/api/user-management/user-groups', { query: { pageSize: 200 } }),
      request<{ data: RoleRecord[] }>('/api/user-management/roles', { query: { pageSize: 200 } }),
      request<{ data: PermissionGroup[] }>('/api/user-management/permissions'),
    ])
    groups.value = groupsRes?.data || []
    roles.value = rolesRes?.data || []
    permissionGroups.value = permsRes?.data || []
  } catch (e: any) {
    error.value = extractErrorMessage(e, 'Unable to load user groups.')
  } finally {
    loading.value = false
  }
}

function openFormDrawer(group?: UserGroupRecord | null) {
  formError.value = ''
  if (group) {
    editingGroup.value = group
    form.title = group.title
    form.description = group.description || ''
    form.parentId = group.parentId || ''
    form.roleIds = (group.roles || []).map((r) => r.id)
  } else {
    editingGroup.value = null
    form.title = ''
    form.description = ''
    form.parentId = ''
    form.roleIds = []
  }
  formDrawerOpen.value = true
}

function toggleFormRole(roleId: string) {
  if (form.roleIds.includes(roleId)) {
    form.roleIds = form.roleIds.filter((id) => id !== roleId)
  } else {
    form.roleIds = [...form.roleIds, roleId]
  }
}

async function submitGroupForm() {
  if (saving.value) return
  const title = form.title.trim()
  if (!title) {
    formError.value = 'Group title is required.'
    return
  }
  saving.value = true
  formError.value = ''
  try {
    const body = {
      title,
      description: form.description.trim(),
      parentId: form.parentId || null,
      roleIds: form.roleIds,
    }
    if (editingGroup.value) {
      await request(`/api/user-management/user-groups/${editingGroup.value.id}`, {
        method: 'PUT',
        body,
      })
      formDrawerOpen.value = false
      await loadData()
      showNotice(`User group "${title}" updated.`)
    } else {
      await request('/api/user-management/user-groups', {
        method: 'POST',
        body,
      })
      formDrawerOpen.value = false
      await loadData()
      showNotice(`User group "${title}" created.`)
    }
  } catch (e: any) {
    formError.value = extractErrorMessage(e, 'Unable to save user group.')
  } finally {
    saving.value = false
  }
}

function openAssignRoles(group: UserGroupRecord) {
  assignError.value = ''
  assignSearch.value = ''
  assignDrawerGroup.value = group
  assignRoleIds.value = (group.roles || []).map((r) => r.id)
}

function toggleAssignRole(roleId: string) {
  if (assignRoleIds.value.includes(roleId)) {
    assignRoleIds.value = assignRoleIds.value.filter((id) => id !== roleId)
  } else {
    assignRoleIds.value = [...assignRoleIds.value, roleId]
  }
}

async function saveAssignedRoles() {
  if (!assignDrawerGroup.value || saving.value) return
  saving.value = true
  assignError.value = ''
  try {
    const groupTitle = assignDrawerGroup.value.title
    await request(`/api/user-management/user-groups/${assignDrawerGroup.value.id}`, {
      method: 'PUT',
      body: { roleIds: assignRoleIds.value },
    })
    assignDrawerGroup.value = null
    await loadData()
    showNotice(`Updated roles assigned to "${groupTitle}".`)
  } catch (e: any) {
    assignError.value = extractErrorMessage(e, 'Unable to update assigned roles.')
  } finally {
    saving.value = false
  }
}

function openPermissionMatrix(group: UserGroupRecord, tab: 'matrix' | 'by-role' = 'matrix') {
  matrixDrawerGroup.value = group
  matrixTab.value = tab
  matrixSearch.value = ''
  expandedRoleIds.value = new Set((group.roles || []).map((r) => r.id))
}

function toggleExpandedRole(roleId: string) {
  const next = new Set(expandedRoleIds.value)
  if (next.has(roleId)) next.delete(roleId)
  else next.add(roleId)
  expandedRoleIds.value = next
}

function promptDelete(group: UserGroupRecord) {
  deleteError.value = ''
  deletingGroup.value = group
}

async function confirmDelete() {
  if (!deletingGroup.value || saving.value) return
  saving.value = true
  deleteError.value = ''
  try {
    const title = deletingGroup.value.title
    await request(`/api/user-management/user-groups/${deletingGroup.value.id}`, { method: 'DELETE' })
    deletingGroup.value = null
    await loadData()
    showNotice(`User group "${title}" deleted.`)
  } catch (e: any) {
    deleteError.value = extractErrorMessage(e, 'Unable to delete user group.')
  } finally {
    saving.value = false
  }
}

onMounted(loadData)
</script>

<template>
  <div class="space-y-6">
    <!-- Header -->
    <header class="flex flex-col justify-between gap-4 sm:flex-row sm:items-end">
      <div>
        <div class="mb-2 text-xs font-medium text-slate-400">
          General Ledger <span class="mx-1 text-slate-300">/</span> User Management <span class="mx-1 text-slate-300">/</span> User Groups
        </div>
        <h1 class="text-[26px] font-semibold tracking-tight text-slate-900 dark:text-white sm:text-[30px]">
          User Groups
        </h1>
        <p class="mt-1.5 max-w-2xl text-sm text-slate-500 dark:text-slate-400">
          Organize staff into functional teams, assign multiple roles, and inspect effective combined permissions.
        </p>
      </div>
      <div class="flex items-center gap-2.5">
        <button
          type="button"
          :disabled="loading || saving"
          class="inline-flex h-10 items-center justify-center gap-1.5 rounded-lg border border-slate-200 bg-white px-3.5 text-xs font-semibold text-slate-700 hover:bg-slate-50 disabled:opacity-40 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-200"
          @click="loadData"
        >
          <RefreshCw :size="14" :class="{ 'animate-spin': loading }" />
          Refresh
        </button>
        <button
          type="button"
          :disabled="loading || saving"
          class="inline-flex h-10 items-center justify-center gap-2 rounded-lg bg-brand-700 px-4 text-xs font-semibold text-white shadow-sm shadow-brand-900/15 hover:bg-brand-800 disabled:opacity-40"
          @click="openFormDrawer()"
        >
          <Plus :size="15" />
          New User Group
        </button>
      </div>
    </header>

    <!-- Summary KPI Cards -->
    <section class="grid gap-3 sm:grid-cols-2 lg:grid-cols-4">
      <div
        v-for="stat in [
          { label: 'Total Groups', value: groups.length },
          { label: 'Active Members', value: totalActiveMembers },
          { label: 'Inactive / Blocked', value: totalBlockedMembers },
          { label: 'Roles Assigned', value: uniqueAssignedRolesCount },
        ]"
        :key="stat.label"
        class="rounded-xl border border-slate-200/80 bg-white px-5 py-4 dark:border-slate-800 dark:bg-[#15201e]"
      >
        <p class="text-[11px] font-medium text-slate-500">{{ stat.label }}</p>
        <p class="mt-2 text-2xl font-semibold tabular-nums tracking-tight text-slate-900 dark:text-white">
          {{ stat.value }}
        </p>
      </div>
    </section>

    <p v-if="error" role="alert" class="rounded-lg border border-rose-200 bg-rose-50 px-4 py-3 text-xs font-medium text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300">
      {{ error }}
    </p>
    <p v-if="notice" role="status" class="rounded-lg border border-emerald-200 bg-emerald-50 px-4 py-3 text-xs font-medium text-emerald-800 dark:border-emerald-900 dark:bg-emerald-950/30 dark:text-emerald-300">
      {{ notice }}
    </p>

    <!-- Groups Table Card -->
    <section class="overflow-hidden rounded-xl border border-slate-200/80 bg-white shadow-sm dark:border-slate-800 dark:bg-[#15201e]">
      <div class="flex flex-wrap items-center justify-between gap-3 border-b border-slate-100 p-4 sm:px-5 dark:border-slate-800">
        <div class="relative w-full sm:max-w-[360px]">
          <Search :size="15" class="absolute left-3 top-1/2 -translate-y-1/2 text-slate-400" />
          <input
            v-model="search"
            type="search"
            aria-label="Search user groups"
            placeholder="Search groups, descriptions, or roles…"
            class="h-10 w-full rounded-lg border border-slate-200 bg-white pl-9 pr-3 text-xs outline-none focus:border-brand-500 focus:ring-2 focus:ring-brand-100 dark:border-slate-700 dark:bg-slate-900 dark:focus:ring-brand-900/30"
          />
        </div>
        <span class="text-xs text-slate-400 tabular-nums">
          {{ filteredGroups.length }} of {{ groups.length }} groups
        </span>
      </div>

      <div class="overflow-x-auto">
        <table class="w-full min-w-[820px] text-left">
          <thead class="bg-slate-50/70 text-[10px] font-semibold uppercase tracking-[0.1em] text-slate-400 dark:bg-slate-900/50">
            <tr>
              <th class="px-5 py-3">User Group</th>
              <th class="px-4 py-3">Assigned Roles</th>
              <th class="px-4 py-3">Combined Permissions</th>
              <th class="px-4 py-3">Members</th>
              <th class="px-5 py-3 text-right">Actions</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-slate-100 dark:divide-slate-800">
            <tr v-if="loading">
              <td colspan="5" role="status" class="p-10 text-center text-xs text-slate-400">
                Loading user groups…
              </td>
            </tr>

            <tr
              v-for="group in loading ? [] : filteredGroups"
              :key="group.id"
              class="hover:bg-slate-50/70 dark:hover:bg-slate-900/40"
            >
              <td class="px-5 py-4 align-top">
                <div class="flex items-start gap-3">
                  <span class="mt-0.5 flex h-8 w-8 shrink-0 items-center justify-center rounded-lg bg-brand-50 text-xs font-bold text-brand-700 dark:bg-brand-900/30 dark:text-brand-300">
                    <Layers :size="15" />
                  </span>
                  <div class="min-w-0">
                    <div class="flex flex-wrap items-center gap-2">
                      <span class="text-xs font-semibold text-slate-900 dark:text-white">
                        {{ group.title }}
                      </span>
                      <span
                        v-if="group.parentId"
                        class="rounded bg-slate-100 px-2 py-0.5 text-[10px] font-medium text-slate-600 dark:bg-slate-800 dark:text-slate-300"
                      >
                        Parent: {{ groupNameMap.get(group.parentId) || 'Group' }}
                      </span>
                    </div>
                    <p class="mt-1 max-w-md text-[11px] leading-relaxed text-slate-500 dark:text-slate-400">
                      {{ group.description || 'No description provided.' }}
                    </p>
                  </div>
                </div>
              </td>

              <td class="px-4 py-4 align-top">
                <div class="flex flex-wrap items-center gap-1.5">
                  <span
                    v-for="role in group.roles || []"
                    :key="role.id"
                    class="inline-flex items-center rounded-md bg-brand-50 px-2 py-0.5 text-[11px] font-medium text-brand-700 dark:bg-brand-900/30 dark:text-brand-300"
                  >
                    {{ role.name }}
                  </span>
                  <span
                    v-if="!(group.roles || []).length"
                    class="text-[11px] italic text-slate-400"
                  >
                    No roles assigned
                  </span>
                  <button
                    type="button"
                    class="inline-flex items-center gap-1 rounded-md border border-dashed border-slate-300 px-2 py-0.5 text-[10px] font-semibold text-slate-600 hover:border-brand-500 hover:text-brand-700 dark:border-slate-700 dark:text-slate-300"
                    @click="openAssignRoles(group)"
                  >
                    <UserPlus :size="11" />
                    Assign
                  </button>
                </div>
              </td>

              <td class="px-4 py-4 align-top">
                <button
                  type="button"
                  class="inline-flex items-center gap-1.5 rounded-lg border border-slate-200 bg-slate-50 px-2.5 py-1 text-[11px] font-semibold text-slate-700 hover:border-brand-400 hover:bg-brand-50 hover:text-brand-700 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-200"
                  @click="openPermissionMatrix(group, 'matrix')"
                >
                  <ShieldCheck :size="13" class="text-brand-600" />
                  <span class="tabular-nums">{{ group.permissionCount || 0 }}</span> permissions
                </button>
              </td>

              <td class="px-4 py-4 align-top">
                <div class="flex items-center gap-2 text-xs">
                  <span class="inline-flex items-center gap-1 rounded-full bg-emerald-50 px-2 py-0.5 text-[11px] font-medium tabular-nums text-emerald-700 dark:bg-emerald-950/40 dark:text-emerald-300">
                    <Users :size="11" />
                    {{ group.activeUsers || 0 }} active
                  </span>
                  <span
                    v-if="group.blockedUsers"
                    class="inline-flex items-center rounded-full bg-slate-100 px-2 py-0.5 text-[11px] font-medium tabular-nums text-slate-600 dark:bg-slate-800 dark:text-slate-300"
                  >
                    {{ group.blockedUsers }} inactive
                  </span>
                </div>
              </td>

              <td class="whitespace-nowrap px-5 py-4 text-right align-top">
                <div class="inline-flex items-center gap-1">
                  <button
                    type="button"
                    title="Inspect permission matrix"
                    :aria-label="`Inspect permissions for ${group.title}`"
                    class="rounded-md p-1.5 text-slate-400 hover:bg-brand-50 hover:text-brand-700 dark:hover:bg-brand-900/30"
                    @click="openPermissionMatrix(group, 'matrix')"
                  >
                    <ShieldCheck :size="14" />
                  </button>
                  <button
                    type="button"
                    title="Edit user group"
                    :aria-label="`Edit ${group.title}`"
                    class="rounded-md p-1.5 text-slate-400 hover:bg-slate-100 hover:text-slate-700 dark:hover:bg-slate-800"
                    @click="openFormDrawer(group)"
                  >
                    <Pencil :size="14" />
                  </button>
                  <button
                    type="button"
                    :disabled="(childCountMap.get(group.id) || 0) > 0"
                    :title="(childCountMap.get(group.id) || 0) > 0 ? 'Delete child groups first' : 'Delete user group'"
                    :aria-label="`Delete ${group.title}`"
                    class="rounded-md p-1.5 text-slate-400 hover:bg-rose-50 hover:text-rose-600 disabled:cursor-not-allowed disabled:opacity-30 dark:hover:bg-rose-950/30"
                    @click="promptDelete(group)"
                  >
                    <Trash2 :size="14" />
                  </button>
                </div>
              </td>
            </tr>

            <tr v-if="!loading && !filteredGroups.length">
              <td colspan="5" class="p-10 text-center">
                <p class="text-sm font-semibold text-slate-700 dark:text-slate-200">
                  No user groups found
                </p>
                <p class="mt-1 text-xs text-slate-400">
                  Create a user group to bundle system roles for your teams.
                </p>
              </td>
            </tr>
          </tbody>
        </table>
      </div>
    </section>

    <!-- Modal 1: Create / Edit User Group -->
    <div
      v-if="formDrawerOpen"
      class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4 backdrop-blur-sm"
      @click.self="!saving && (formDrawerOpen = false)"
      @keydown.esc="!saving && (formDrawerOpen = false)"
    >
      <section
        role="dialog"
        aria-modal="true"
        aria-labelledby="group-drawer-title"
        class="flex max-h-[90vh] w-full max-w-2xl flex-col overflow-hidden rounded-2xl border border-slate-200 bg-white shadow-2xl dark:border-slate-700 dark:bg-[#172321]"
      >
        <div class="flex items-start justify-between border-b border-slate-100 px-6 py-5 dark:border-slate-800">
          <div>
            <h2 id="group-drawer-title" class="text-base font-semibold text-slate-900 dark:text-white">
              {{ editingGroup ? 'Edit User Group' : 'Create New User Group' }}
            </h2>
            <p class="mt-1 text-xs text-slate-500 dark:text-slate-400">
              Define team details, optional parent group, and assigned system roles.
            </p>
          </div>
          <button
            type="button"
            aria-label="Close modal"
            :disabled="saving"
            class="rounded-lg p-1.5 text-slate-400 hover:bg-slate-100 dark:hover:bg-slate-800"
            @click="formDrawerOpen = false"
          >
            <X :size="18" />
          </button>
        </div>

        <form class="flex flex-1 flex-col overflow-hidden" @submit.prevent="submitGroupForm">
          <div class="flex-1 space-y-5 overflow-y-auto px-6 py-5">
            <div>
              <label class="block text-xs font-semibold text-slate-700 dark:text-slate-200">
                Group Title <span class="text-rose-500">*</span>
              </label>
              <input
                v-model="form.title"
                required
                maxlength="120"
                placeholder="e.g. Finance Approvers"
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
                maxlength="1000"
                placeholder="Summarize the responsibilities of users in this group…"
                class="mt-1.5 w-full rounded-lg border border-slate-200 bg-transparent p-3 text-sm outline-none focus:border-brand-500 focus:ring-2 focus:ring-brand-100 dark:border-slate-700"
              />
            </div>

            <div>
              <label class="block text-xs font-semibold text-slate-700 dark:text-slate-200">
                Parent Group (optional)
              </label>
              <select
                v-model="form.parentId"
                class="mt-1.5 h-10 w-full rounded-lg border border-slate-200 bg-white px-3 text-sm outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900"
              >
                <option value="">Top level (no parent group)</option>
                <option v-for="parent in availableParentGroups" :key="parent.id" :value="parent.id">
                  {{ parent.title }}
                </option>
              </select>
            </div>

            <div>
              <div class="flex items-center justify-between">
                <span class="text-xs font-semibold text-slate-700 dark:text-slate-200">
                  Assign System Roles ({{ form.roleIds.length }} selected)
                </span>
              </div>
              <div class="mt-2 space-y-2">
                <label
                  v-for="role in roles"
                  :key="role.id"
                  class="flex cursor-pointer items-start gap-3 rounded-lg border p-3 transition-colors"
                  :class="form.roleIds.includes(role.id)
                    ? 'border-brand-300 bg-brand-50/50 dark:border-brand-800 dark:bg-brand-950/20'
                    : 'border-slate-200 hover:border-slate-300 dark:border-slate-800'"
                >
                  <input
                    type="checkbox"
                    :checked="form.roleIds.includes(role.id)"
                    class="mt-0.5 h-4 w-4 rounded border-slate-300 text-brand-600 focus:ring-brand-500"
                    @change="toggleFormRole(role.id)"
                  />
                  <div class="min-w-0 flex-1">
                    <div class="flex items-center justify-between gap-2">
                      <span class="text-xs font-semibold text-slate-800 dark:text-slate-100">
                        {{ role.name }}
                      </span>
                      <span class="rounded bg-slate-100 px-2 py-0.5 text-[10px] font-medium tabular-nums text-slate-600 dark:bg-slate-800 dark:text-slate-300">
                        {{ rolePermCount(role) }} perms
                      </span>
                    </div>
                    <p class="mt-0.5 text-[11px] text-slate-400">
                      {{ role.description || 'No description' }}
                    </p>
                  </div>
                </label>
                <p v-if="!roles.length" class="text-xs italic text-slate-400">
                  No roles exist yet. Create roles first under User Management → Roles.
                </p>
              </div>
            </div>

            <p v-if="formError" role="alert" class="rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-xs text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300">
              {{ formError }}
            </p>
          </div>

          <div class="flex items-center justify-end gap-3 border-t border-slate-100 px-6 py-4 dark:border-slate-800">
            <button
              type="button"
              :disabled="saving"
              class="rounded-lg border border-slate-200 px-4 py-2 text-xs font-semibold text-slate-600 dark:border-slate-700 dark:text-slate-300"
              @click="formDrawerOpen = false"
            >
              Cancel
            </button>
            <button
              type="submit"
              :disabled="saving"
              class="inline-flex items-center gap-1.5 rounded-lg bg-brand-700 px-4 py-2 text-xs font-semibold text-white shadow-sm hover:bg-brand-800 disabled:opacity-40"
            >
              <Check :size="14" />
              {{ saving ? 'Saving…' : (editingGroup ? 'Save Changes' : 'Create Group') }}
            </button>
          </div>
        </form>
      </section>
    </div>

    <!-- Modal 2: Assign Roles to Group -->
    <div
      v-if="assignDrawerGroup"
      class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4 backdrop-blur-sm"
      @click.self="!saving && (assignDrawerGroup = null)"
      @keydown.esc="!saving && (assignDrawerGroup = null)"
    >
      <section
        role="dialog"
        aria-modal="true"
        aria-labelledby="assign-roles-title"
        class="flex max-h-[90vh] w-full max-w-2xl flex-col overflow-hidden rounded-2xl border border-slate-200 bg-white shadow-2xl dark:border-slate-700 dark:bg-[#172321]"
      >
        <div class="flex items-start justify-between border-b border-slate-100 px-6 py-5 dark:border-slate-800">
          <div>
            <h2 id="assign-roles-title" class="text-base font-semibold text-slate-900 dark:text-white">
              Assign Roles — {{ assignDrawerGroup.title }}
            </h2>
            <p class="mt-1 text-xs text-slate-500 dark:text-slate-400">
              Select the roles to include in this user group. Members inherit the union of all assigned roles.
            </p>
          </div>
          <button
            type="button"
            aria-label="Close modal"
            :disabled="saving"
            class="rounded-lg p-1.5 text-slate-400 hover:bg-slate-100 dark:hover:bg-slate-800"
            @click="assignDrawerGroup = null"
          >
            <X :size="18" />
          </button>
        </div>

        <div class="flex-1 space-y-4 overflow-y-auto px-6 py-5">
          <div class="flex items-center justify-between rounded-xl border border-brand-200 bg-brand-50/60 px-4 py-3 dark:border-brand-900 dark:bg-brand-950/20">
            <div>
              <p class="text-xs font-semibold text-brand-900 dark:text-brand-200">
                Combined Permission Preview
              </p>
              <p class="text-[11px] text-brand-700 dark:text-brand-300">
                {{ assignRoleIds.length }} roles selected
              </p>
            </div>
            <span class="rounded-full bg-white px-3 py-1 text-xs font-bold tabular-nums text-brand-700 shadow-xs dark:bg-slate-900 dark:text-brand-300">
              {{ assignPreviewPermissionCount }} permissions
            </span>
          </div>

          <div class="relative">
            <Search :size="14" class="absolute left-3 top-1/2 -translate-y-1/2 text-slate-400" />
            <input
              v-model="assignSearch"
              type="search"
              placeholder="Search roles…"
              class="h-9 w-full rounded-lg border border-slate-200 bg-white pl-9 pr-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900"
            />
          </div>

          <div class="space-y-2.5">
            <label
              v-for="role in filteredAssignableRoles"
              :key="role.id"
              class="flex cursor-pointer items-start gap-3 rounded-xl border p-3.5 transition-colors"
              :class="assignRoleIds.includes(role.id)
                ? 'border-brand-300 bg-brand-50/50 dark:border-brand-800 dark:bg-brand-950/20'
                : 'border-slate-200 hover:border-slate-300 dark:border-slate-800'"
            >
              <input
                type="checkbox"
                :checked="assignRoleIds.includes(role.id)"
                class="mt-0.5 h-4 w-4 rounded border-slate-300 text-brand-600 focus:ring-brand-500"
                @change="toggleAssignRole(role.id)"
              />
              <div class="min-w-0 flex-1">
                <div class="flex items-center justify-between gap-2">
                  <span class="text-xs font-semibold text-slate-900 dark:text-white">{{ role.name }}</span>
                  <span class="rounded-md bg-slate-100 px-2 py-0.5 text-[10px] font-semibold tabular-nums text-slate-600 dark:bg-slate-800 dark:text-slate-300">
                    {{ rolePermCount(role) }} perms
                  </span>
                </div>
                <p class="mt-1 text-[11px] text-slate-500 dark:text-slate-400">
                  {{ role.description || 'No description provided.' }}
                </p>
              </div>
            </label>
          </div>

          <p v-if="assignError" role="alert" class="rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-xs text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300">
            {{ assignError }}
          </p>
        </div>

        <div class="flex items-center justify-end gap-3 border-t border-slate-100 px-6 py-4 dark:border-slate-800">
          <button
            type="button"
            :disabled="saving"
            class="rounded-lg border border-slate-200 px-4 py-2 text-xs font-semibold text-slate-600 dark:border-slate-700 dark:text-slate-300"
            @click="assignDrawerGroup = null"
          >
            Cancel
          </button>
          <button
            type="button"
            :disabled="saving"
            class="inline-flex items-center gap-1.5 rounded-lg bg-brand-700 px-4 py-2 text-xs font-semibold text-white shadow-sm hover:bg-brand-800 disabled:opacity-40"
            @click="saveAssignedRoles"
          >
            <Check :size="14" />
            {{ saving ? 'Saving…' : 'Save Assigned Roles' }}
          </button>
        </div>
      </section>
    </div>

    <!-- Modal 3: Combined Permission Matrix & Permissions by Role -->
    <div
      v-if="matrixDrawerGroup"
      class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4 backdrop-blur-sm"
      @click.self="matrixDrawerGroup = null"
      @keydown.esc="matrixDrawerGroup = null"
    >
      <section
        role="dialog"
        aria-modal="true"
        aria-labelledby="matrix-drawer-title"
        class="flex max-h-[90vh] w-full max-w-3xl flex-col overflow-hidden rounded-2xl border border-slate-200 bg-white shadow-2xl dark:border-slate-700 dark:bg-[#172321]"
      >
        <div class="flex items-start justify-between border-b border-slate-100 px-6 py-5 dark:border-slate-800">
          <div>
            <h2 id="matrix-drawer-title" class="text-base font-semibold text-slate-900 dark:text-white">
              {{ matrixDrawerGroup.title }} — Effective Permissions
            </h2>
            <p class="mt-1 text-xs text-slate-500 dark:text-slate-400">
              Combined from {{ matrixGroupRoles.length }} assigned roles ({{ matrixGrantingRolesMap.size }} unique permissions).
            </p>
          </div>
          <button
            type="button"
            aria-label="Close modal"
            class="rounded-lg p-1.5 text-slate-400 hover:bg-slate-100 dark:hover:bg-slate-800"
            @click="matrixDrawerGroup = null"
          >
            <X :size="18" />
          </button>
        </div>

        <!-- Tabs -->
        <div class="flex items-center justify-between gap-4 border-b border-slate-100 px-6 pt-3 dark:border-slate-800">
          <div class="flex gap-5">
            <button
              type="button"
              class="border-b-2 pb-3 text-xs font-semibold transition-colors"
              :class="matrixTab === 'matrix'
                ? 'border-brand-600 text-brand-700 dark:text-brand-300'
                : 'border-transparent text-slate-500 hover:text-slate-700'"
              @click="matrixTab = 'matrix'"
            >
              Combined Permission Matrix
            </button>
            <button
              type="button"
              class="border-b-2 pb-3 text-xs font-semibold transition-colors"
              :class="matrixTab === 'by-role'
                ? 'border-brand-600 text-brand-700 dark:text-brand-300'
                : 'border-transparent text-slate-500 hover:text-slate-700'"
              @click="matrixTab = 'by-role'"
            >
              Permissions by Role ({{ matrixGroupRoles.length }})
            </button>
          </div>
        </div>

        <div class="flex-1 overflow-y-auto px-6 py-5">
          <!-- Tab 1: Combined Matrix -->
          <div v-if="matrixTab === 'matrix'" class="space-y-4">
            <div class="relative">
              <Search :size="14" class="absolute left-3 top-1/2 -translate-y-1/2 text-slate-400" />
              <input
                v-model="matrixSearch"
                type="search"
                placeholder="Filter modules or permissions…"
                class="h-9 w-full rounded-lg border border-slate-200 bg-white pl-9 pr-3 text-xs outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900"
              />
            </div>

            <div
              v-for="mod in filteredMatrixModules"
              :key="mod.systemName"
              class="overflow-hidden rounded-xl border border-slate-200/80 dark:border-slate-800"
            >
              <div class="flex items-center justify-between bg-slate-50/70 px-4 py-3 dark:bg-slate-900/50">
                <span class="text-xs font-semibold text-slate-800 dark:text-slate-100">
                  {{ mod.friendlyName }}
                </span>
                <span class="text-[11px] font-semibold tabular-nums text-slate-500">
                  {{ mod.subPermissions.filter((p) => matrixGrantingRolesMap.has(p.systemName)).length }} / {{ mod.subPermissions.length }}
                </span>
              </div>
              <div class="divide-y divide-slate-100 dark:divide-slate-800">
                <div
                  v-for="perm in mod.subPermissions"
                  :key="perm.systemName"
                  class="flex items-center justify-between gap-3 px-4 py-2.5"
                >
                  <div class="flex items-center gap-2.5">
                    <span
                      class="flex h-5 w-5 shrink-0 items-center justify-center rounded-full"
                      :class="matrixGrantingRolesMap.has(perm.systemName)
                        ? 'bg-emerald-100 text-emerald-700 dark:bg-emerald-950/60 dark:text-emerald-300'
                        : 'bg-slate-100 text-slate-300 dark:bg-slate-800 dark:text-slate-600'"
                    >
                      <Check :size="12" />
                    </span>
                    <div>
                      <p class="text-xs font-medium text-slate-800 dark:text-slate-100">
                        {{ perm.friendlyName }}
                      </p>
                      <code class="text-[10px] text-slate-400">{{ perm.systemName }}</code>
                    </div>
                  </div>
                  <div class="flex flex-wrap justify-end gap-1">
                    <span
                      v-for="roleName in matrixGrantingRolesMap.get(perm.systemName) || []"
                      :key="roleName"
                      class="rounded bg-brand-50 px-2 py-0.5 text-[10px] font-medium text-brand-700 dark:bg-brand-900/30 dark:text-brand-300"
                    >
                      {{ roleName }}
                    </span>
                    <span
                      v-if="!matrixGrantingRolesMap.has(perm.systemName)"
                      class="text-[10px] text-slate-400"
                    >
                      Not granted
                    </span>
                  </div>
                </div>
              </div>
            </div>
          </div>

          <!-- Tab 2: Permissions by Role -->
          <div v-else class="space-y-3">
            <div
              v-if="!matrixGroupRoles.length"
              class="rounded-xl border border-dashed border-slate-200 p-8 text-center text-xs text-slate-400 dark:border-slate-800"
            >
              No roles are currently assigned to this user group.
            </div>

            <div
              v-for="role in matrixGroupRoles"
              :key="role.id"
              class="overflow-hidden rounded-xl border border-slate-200/80 dark:border-slate-800"
            >
              <button
                type="button"
                class="flex w-full items-center justify-between bg-slate-50/70 px-4 py-3.5 text-left dark:bg-slate-900/50"
                @click="toggleExpandedRole(role.id)"
              >
                <div class="flex items-center gap-2.5">
                  <ChevronDown v-if="expandedRoleIds.has(role.id)" :size="15" class="text-slate-400" />
                  <ChevronRight v-else :size="15" class="text-slate-400" />
                  <div>
                    <p class="text-xs font-semibold text-slate-900 dark:text-white">{{ role.name }}</p>
                    <p class="text-[11px] text-slate-500">{{ role.description || 'No description' }}</p>
                  </div>
                </div>
                <span class="rounded-full bg-brand-50 px-2.5 py-0.5 text-[11px] font-semibold tabular-nums text-brand-700 dark:bg-brand-900/40 dark:text-brand-300">
                  {{ rolePermCount(role) }} perms
                </span>
              </button>

              <div v-if="expandedRoleIds.has(role.id)" class="flex flex-wrap gap-1.5 p-4">
                <span
                  v-for="perm in (role.permissions || []).includes('*') ? allPermissionNames : (role.permissions || [])"
                  :key="perm"
                  class="rounded-md border border-slate-200 bg-white px-2 py-1 text-[11px] text-slate-700 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-200"
                >
                  {{ perm }}
                </span>
                <span
                  v-if="!(role.permissions || []).length"
                  class="text-xs italic text-slate-400"
                >
                  No permissions configured on this role.
                </span>
              </div>
            </div>
          </div>
        </div>

        <div class="flex items-center justify-between border-t border-slate-100 px-6 py-4 dark:border-slate-800">
          <button
            type="button"
            class="inline-flex items-center gap-1.5 text-xs font-semibold text-brand-700 hover:underline dark:text-brand-300"
            @click="() => { const g = matrixDrawerGroup!; matrixDrawerGroup = null; openAssignRoles(g) }"
          >
            <UserPlus :size="14" />
            Modify Assigned Roles
          </button>
          <button
            type="button"
            class="rounded-lg border border-slate-200 px-4 py-2 text-xs font-semibold text-slate-700 dark:border-slate-700 dark:text-slate-200"
            @click="matrixDrawerGroup = null"
          >
            Close
          </button>
        </div>
      </section>
    </div>

    <!-- Delete Confirmation Modal -->
    <div v-if="deletingGroup" class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4 backdrop-blur-sm">
      <section
        role="dialog"
        aria-modal="true"
        aria-labelledby="delete-group-title"
        class="w-full max-w-md rounded-2xl border border-slate-200 bg-white p-6 shadow-xl dark:border-slate-700 dark:bg-[#172321]"
      >
        <h2 id="delete-group-title" class="text-base font-semibold text-slate-900 dark:text-white">
          Delete user group "{{ deletingGroup.title }}"?
        </h2>
        <p class="mt-2 text-xs leading-relaxed text-slate-500 dark:text-slate-400">
          This archives the user group. Groups with child groups cannot be deleted until child groups are removed or reassigned.
        </p>
        <p v-if="deleteError" role="alert" class="mt-3 rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-xs text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300">
          {{ deleteError }}
        </p>
        <div class="mt-5 flex justify-end gap-3">
          <button
            type="button"
            :disabled="saving"
            class="rounded-lg border border-slate-200 px-4 py-2 text-xs font-semibold text-slate-600 dark:border-slate-700 dark:text-slate-300"
            @click="deletingGroup = null"
          >
            Cancel
          </button>
          <button
            type="button"
            :disabled="saving"
            class="rounded-lg bg-rose-600 px-4 py-2 text-xs font-semibold text-white hover:bg-rose-700 disabled:opacity-40"
            @click="confirmDelete"
          >
            {{ saving ? 'Deleting…' : 'Delete Group' }}
          </button>
        </div>
      </section>
    </div>
  </div>
</template>
