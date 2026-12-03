<script setup lang="ts">
import {
  Check,
  ChevronLeft,
  ChevronRight,
  Pencil,
  Plus,
  Power,
  RefreshCw,
  Search,
  Trash2,
  X,
} from '@lucide/vue'
import {
  extractErrorMessage,
  formatShortDate,
  type RoleRecord,
  type UserGroupRecord,
  type UserRecord,
} from '../../../features/user-management/types'

definePageMeta({ layout: 'admin-ledger' })
useHead({ title: 'Users' })

const request = useRequestFetch()

const users = ref<UserRecord[]>([])
const roles = ref<RoleRecord[]>([])
const groups = ref<UserGroupRecord[]>([])

const loading = ref(true)
const saving = ref(false)
const error = ref('')
const notice = ref('')

// Filters & pagination
const search = ref('')
const roleFilter = ref('')
const statusFilter = ref('')
const pageNo = ref(1)
const pageSize = ref(20)
const pagination = reactive({
  totalCount: 0,
  totalPages: 0,
  lowerBound: 0,
  upperBound: 0,
})

// Slide-over drawer for Create / Edit user
const drawerOpen = ref(false)
const editingUser = ref<UserRecord | null>(null)
const drawerError = ref('')
const form = reactive({
  firstName: '',
  lastName: '',
  email: '',
  username: '',
  phoneNumber: '',
  country: '',
  password: '',
  isActive: true,
  userGroupIds: [] as string[],
  roleIds: [] as string[],
})

// Delete confirmation modal
const deletingUser = ref<UserRecord | null>(null)
const deleteError = ref('')

const activeCount = computed(() =>
  users.value.filter((u) => u.isActive && !u.isLockedOut).length,
)

const inactiveOrLockedCount = computed(() =>
  users.value.filter((u) => !u.isActive || u.isLockedOut).length,
)

const withDirectRolesCount = computed(() =>
  users.value.filter((u) => (u.roles || []).length > 0).length,
)

function initialsFor(user: UserRecord) {
  const parts = [user.firstName, user.lastName].filter(Boolean)
  if (parts.length) {
    return parts.map((p) => p.charAt(0).toUpperCase()).join('').slice(0, 2)
  }
  return (user.email || 'U').slice(0, 2).toUpperCase()
}

function statusMeta(user: UserRecord) {
  if (user.isLockedOut) {
    return {
      label: 'Locked',
      cls: 'bg-rose-50 text-rose-700 dark:bg-rose-950/40 dark:text-rose-300',
    }
  }
  if (user.isActive) {
    return {
      label: 'Active',
      cls: 'bg-emerald-50 text-emerald-700 dark:bg-emerald-950/40 dark:text-emerald-300',
    }
  }
  return {
    label: 'Inactive',
    cls: 'bg-slate-100 text-slate-600 dark:bg-slate-800 dark:text-slate-300',
  }
}

function showNotice(msg: string) {
  notice.value = msg
  setTimeout(() => {
    if (notice.value === msg) notice.value = ''
  }, 4500)
}

let loadSeq = 0
async function loadUsers() {
  const current = ++loadSeq
  loading.value = true
  error.value = ''
  try {
    const query: Record<string, any> = {
      pageNo: pageNo.value,
      pageSize: pageSize.value,
    }
    if (search.value.trim()) query.query = search.value.trim()
    if (roleFilter.value) query.roleId = roleFilter.value
    if (statusFilter.value) query.status = statusFilter.value

    const res = await request<{
      data: UserRecord[]
      totalCount: number
      totalPages: number
      lowerBound: number
      upperBound: number
    }>('/api/user-management/users', { query })

    if (current !== loadSeq) return
    users.value = res?.data || []
    pagination.totalCount = res?.totalCount ?? users.value.length
    pagination.totalPages = res?.totalPages ?? 1
    pagination.lowerBound = res?.lowerBound ?? 0
    pagination.upperBound = res?.upperBound ?? 0
  } catch (e: any) {
    if (current === loadSeq) {
      error.value = extractErrorMessage(e, 'Unable to load users.')
    }
  } finally {
    if (current === loadSeq) loading.value = false
  }
}

async function loadMetadata() {
  try {
    const [rolesRes, groupsRes] = await Promise.all([
      request<{ data: RoleRecord[] }>('/api/user-management/roles', { query: { pageSize: 200 } }),
      request<{ data: UserGroupRecord[] }>('/api/user-management/user-groups', { query: { pageSize: 200 } }),
    ])
    roles.value = rolesRes?.data || []
    groups.value = groupsRes?.data || []
  } catch {
    // Non-blocking if user only has users.view permission
  }
}

async function refreshAll() {
  await Promise.all([loadMetadata(), loadUsers()])
}

let searchTimer: ReturnType<typeof setTimeout> | null = null
watch(search, () => {
  if (searchTimer) clearTimeout(searchTimer)
  searchTimer = setTimeout(() => {
    pageNo.value = 1
    loadUsers()
  }, 250)
})

watch([roleFilter, statusFilter], () => {
  pageNo.value = 1
  loadUsers()
})

function openDrawer(user?: UserRecord | null) {
  drawerError.value = ''
  if (user) {
    editingUser.value = user
    form.firstName = user.firstName || ''
    form.lastName = user.lastName || ''
    form.email = user.email || ''
    form.username = user.username || ''
    form.phoneNumber = user.phoneNumber || ''
    form.country = user.country || ''
    form.password = ''
    form.isActive = user.isActive ?? true
    form.userGroupIds = [...(user.userGroupIds || [])]
    form.roleIds = [...(user.roleIds || [])]
  } else {
    editingUser.value = null
    form.firstName = ''
    form.lastName = ''
    form.email = ''
    form.username = ''
    form.phoneNumber = ''
    form.country = ''
    form.password = ''
    form.isActive = true
    form.userGroupIds = []
    form.roleIds = []
  }
  drawerOpen.value = true
}

function toggleListId(list: string[], id: string) {
  return list.includes(id) ? list.filter((x) => x !== id) : [...list, id]
}

async function submitDrawer() {
  if (saving.value) return
  const email = form.email.trim()
  if (!email) {
    drawerError.value = 'Email is required.'
    return
  }
  if (!editingUser.value && form.password.length < 8) {
    drawerError.value = 'Initial password must be at least 8 characters.'
    return
  }
  if (editingUser.value && form.password && form.password.length < 8) {
    drawerError.value = 'New password must be at least 8 characters.'
    return
  }

  saving.value = true
  drawerError.value = ''
  try {
    const body: Record<string, any> = {
      firstName: form.firstName.trim(),
      lastName: form.lastName.trim(),
      email,
      phoneNumber: form.phoneNumber.trim(),
      country: form.country.trim(),
      isActive: form.isActive,
      userGroupIds: form.userGroupIds,
      roleIds: form.roleIds,
    }
    if (form.username.trim()) {
      body.username = form.username.trim()
    }
    if (form.password) {
      body.password = form.password
    }

    if (editingUser.value) {
      await request(`/api/user-management/users/${editingUser.value.id}`, {
        method: 'PUT',
        body,
      })
      drawerOpen.value = false
      await loadUsers()
      showNotice(`Updated account for "${email}".`)
    } else {
      await request('/api/user-management/users', {
        method: 'POST',
        body,
      })
      drawerOpen.value = false
      await loadUsers()
      showNotice(`Created user "${email}".`)
    }
  } catch (e: any) {
    drawerError.value = extractErrorMessage(e, 'Unable to save user.')
  } finally {
    saving.value = false
  }
}

async function toggleUserActive(user: UserRecord) {
  if (saving.value) return
  saving.value = true
  error.value = ''
  try {
    await request(`/api/user-management/users/${user.id}`, {
      method: 'PUT',
      body: { isActive: !user.isActive },
    })
    await loadUsers()
    showNotice(`${user.fullName || user.email} is now ${!user.isActive ? 'active' : 'inactive'}.`)
  } catch (e: any) {
    error.value = extractErrorMessage(e, 'Unable to update user status.')
  } finally {
    saving.value = false
  }
}

function promptDelete(user: UserRecord) {
  deleteError.value = ''
  deletingUser.value = user
}

async function confirmDelete() {
  if (!deletingUser.value || saving.value) return
  saving.value = true
  deleteError.value = ''
  try {
    const name = deletingUser.value.fullName || deletingUser.value.email
    await request(`/api/user-management/users/${deletingUser.value.id}`, { method: 'DELETE' })
    deletingUser.value = null
    await loadUsers()
    showNotice(`Deleted user "${name}".`)
  } catch (e: any) {
    deleteError.value = extractErrorMessage(e, 'Unable to delete user.')
  } finally {
    saving.value = false
  }
}

function prevPage() {
  if (pageNo.value > 1) {
    pageNo.value -= 1
    loadUsers()
  }
}

function nextPage() {
  if (pageNo.value < pagination.totalPages) {
    pageNo.value += 1
    loadUsers()
  }
}

onMounted(refreshAll)
onUnmounted(() => {
  loadSeq++
  if (searchTimer) clearTimeout(searchTimer)
})
</script>

<template>
  <div class="space-y-6">
    <!-- Header -->
    <header class="flex flex-col justify-between gap-4 sm:flex-row sm:items-end">
      <div>
        <div class="mb-2 text-xs font-medium text-slate-400">
          General Ledger <span class="mx-1 text-slate-300">/</span> User Management <span class="mx-1 text-slate-300">/</span> Users
        </div>
        <h1 class="text-[26px] font-semibold tracking-tight text-slate-900 dark:text-white sm:text-[30px]">
          Users
        </h1>
        <p class="mt-1.5 max-w-2xl text-sm text-slate-500 dark:text-slate-400">
          Manage staff accounts, assign user groups and direct roles, and control access status.
        </p>
      </div>
      <div class="flex items-center gap-2.5">
        <button
          type="button"
          :disabled="loading || saving"
          class="inline-flex h-10 items-center justify-center gap-1.5 rounded-lg border border-slate-200 bg-white px-3.5 text-xs font-semibold text-slate-700 hover:bg-slate-50 disabled:opacity-40 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-200"
          @click="refreshAll"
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
          Create New User
        </button>
      </div>
    </header>

    <!-- Summary KPI Cards -->
    <section class="grid gap-3 sm:grid-cols-2 lg:grid-cols-4">
      <div
        v-for="stat in [
          { label: 'Total Users', value: pagination.totalCount },
          { label: 'Active (Current Page)', value: activeCount },
          { label: 'Inactive / Locked', value: inactiveOrLockedCount },
          { label: 'With Direct Roles', value: withDirectRolesCount },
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

    <!-- Users Table Card -->
    <section class="overflow-hidden rounded-xl border border-slate-200/80 bg-white shadow-sm dark:border-slate-800 dark:bg-[#15201e]">
      <!-- Filters -->
      <div class="flex flex-wrap items-center justify-between gap-3 border-b border-slate-100 p-4 sm:px-5 dark:border-slate-800">
        <div class="flex flex-1 flex-wrap items-center gap-3">
          <div class="relative w-full sm:max-w-[320px]">
            <Search :size="15" class="absolute left-3 top-1/2 -translate-y-1/2 text-slate-400" />
            <input
              v-model="search"
              type="search"
              aria-label="Search users"
              placeholder="Search by name, email, or username…"
              class="h-10 w-full rounded-lg border border-slate-200 bg-white pl-9 pr-3 text-xs outline-none focus:border-brand-500 focus:ring-2 focus:ring-brand-100 dark:border-slate-700 dark:bg-slate-900 dark:focus:ring-brand-900/30"
            />
          </div>

          <select
            v-model="roleFilter"
            aria-label="Filter by role"
            class="h-10 rounded-lg border border-slate-200 bg-white px-3 text-xs text-slate-700 outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-200"
          >
            <option value="">All Roles</option>
            <option v-for="role in roles" :key="role.id" :value="role.id">
              {{ role.name }}
            </option>
          </select>

          <select
            v-model="statusFilter"
            aria-label="Filter by status"
            class="h-10 rounded-lg border border-slate-200 bg-white px-3 text-xs text-slate-700 outline-none focus:border-brand-500 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-200"
          >
            <option value="">All Statuses</option>
            <option value="active">Active</option>
            <option value="inactive">Inactive</option>
            <option value="locked">Locked</option>
          </select>
        </div>
      </div>

      <!-- Table -->
      <div class="overflow-x-auto">
        <table class="w-full min-w-[900px] text-left">
          <thead class="bg-slate-50/70 text-[10px] font-semibold uppercase tracking-[0.1em] text-slate-400 dark:bg-slate-900/50">
            <tr>
              <th class="px-5 py-3">User</th>
              <th class="px-4 py-3">User Groups</th>
              <th class="px-4 py-3">Direct Roles</th>
              <th class="px-4 py-3">Status</th>
              <th class="px-4 py-3">Last Active</th>
              <th class="px-5 py-3 text-right">Actions</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-slate-100 dark:divide-slate-800">
            <tr v-if="loading">
              <td colspan="6" role="status" class="p-10 text-center text-xs text-slate-400">
                Loading users…
              </td>
            </tr>

            <tr
              v-for="user in loading ? [] : users"
              :key="user.id"
              class="hover:bg-slate-50/70 dark:hover:bg-slate-900/40"
            >
              <td class="px-5 py-3.5">
                <div class="flex items-center gap-3">
                  <span class="flex h-9 w-9 shrink-0 items-center justify-center rounded-full bg-brand-100 text-xs font-bold text-brand-800 dark:bg-brand-900/50 dark:text-brand-200">
                    {{ initialsFor(user) }}
                  </span>
                  <div class="min-w-0">
                    <div class="flex items-center gap-2">
                      <span class="truncate text-xs font-semibold text-slate-900 dark:text-white">
                        {{ user.fullName?.trim() || user.email }}
                      </span>
                      <span
                        v-if="user.username"
                        class="rounded bg-slate-100 px-1.5 py-0.5 text-[10px] font-medium text-slate-500 dark:bg-slate-800 dark:text-slate-400"
                      >
                        @{{ user.username }}
                      </span>
                    </div>
                    <p class="mt-0.5 truncate text-[11px] text-slate-500 dark:text-slate-400">
                      {{ user.email }}
                    </p>
                  </div>
                </div>
              </td>

              <td class="px-4 py-3.5">
                <div class="flex flex-wrap gap-1.5">
                  <span
                    v-for="group in user.userGroups || []"
                    :key="group.id"
                    class="inline-flex items-center rounded-md bg-emerald-50 px-2 py-0.5 text-[11px] font-medium text-emerald-700 dark:bg-emerald-950/40 dark:text-emerald-300"
                  >
                    {{ group.title }}
                  </span>
                  <span v-if="!(user.userGroups || []).length" class="text-[11px] text-slate-400">
                    —
                  </span>
                </div>
              </td>

              <td class="px-4 py-3.5">
                <div class="flex flex-wrap gap-1.5">
                  <span
                    v-for="role in user.roles || []"
                    :key="role.id"
                    class="inline-flex items-center rounded-md bg-brand-50 px-2 py-0.5 text-[11px] font-medium text-brand-700 dark:bg-brand-900/30 dark:text-brand-300"
                  >
                    {{ role.name }}
                  </span>
                  <span v-if="!(user.roles || []).length" class="text-[11px] text-slate-400">
                    —
                  </span>
                </div>
              </td>

              <td class="px-4 py-3.5">
                <span
                  class="inline-flex items-center rounded-full px-2.5 py-0.5 text-[11px] font-semibold"
                  :class="statusMeta(user).cls"
                >
                  {{ statusMeta(user).label }}
                </span>
              </td>

              <td class="px-4 py-3.5 text-xs text-slate-500 dark:text-slate-400">
                {{ formatShortDate(user.lastActive) }}
              </td>

              <td class="whitespace-nowrap px-5 py-3.5 text-right">
                <div class="inline-flex items-center gap-1">
                  <button
                    type="button"
                    :disabled="saving"
                    :title="user.isActive ? 'Deactivate user' : 'Activate user'"
                    :aria-label="`${user.isActive ? 'Deactivate' : 'Activate'} ${user.email}`"
                    class="rounded-md p-1.5 text-slate-400 hover:bg-slate-100 hover:text-slate-700 dark:hover:bg-slate-800"
                    @click="toggleUserActive(user)"
                  >
                    <Power :size="14" :class="user.isActive ? 'text-emerald-600' : 'text-slate-400'" />
                  </button>
                  <button
                    type="button"
                    :disabled="saving"
                    :aria-label="`Edit ${user.email}`"
                    title="Edit user"
                    class="rounded-md p-1.5 text-slate-400 hover:bg-slate-100 hover:text-slate-700 dark:hover:bg-slate-800"
                    @click="openDrawer(user)"
                  >
                    <Pencil :size="14" />
                  </button>
                  <button
                    type="button"
                    :disabled="saving"
                    :aria-label="`Delete ${user.email}`"
                    title="Delete user"
                    class="rounded-md p-1.5 text-slate-400 hover:bg-rose-50 hover:text-rose-600 dark:hover:bg-rose-950/30"
                    @click="promptDelete(user)"
                  >
                    <Trash2 :size="14" />
                  </button>
                </div>
              </td>
            </tr>

            <tr v-if="!loading && !users.length">
              <td colspan="6" class="p-10 text-center">
                <p class="text-sm font-semibold text-slate-700 dark:text-slate-200">
                  No users found
                </p>
                <p class="mt-1 text-xs text-slate-400">
                  Adjust your filters or create a new user account.
                </p>
              </td>
            </tr>
          </tbody>
        </table>
      </div>

      <!-- Pagination Footer -->
      <footer class="flex flex-wrap items-center justify-between gap-3 border-t border-slate-100 px-5 py-3 text-xs text-slate-500 dark:border-slate-800">
        <span class="tabular-nums">
          Showing {{ pagination.lowerBound }}–{{ pagination.upperBound }} of {{ pagination.totalCount }} users
        </span>
        <div class="flex items-center gap-2">
          <button
            type="button"
            :disabled="pageNo <= 1 || loading"
            class="inline-flex h-8 items-center gap-1 rounded-lg border border-slate-200 px-2.5 text-xs font-medium disabled:opacity-40 dark:border-slate-700"
            @click="prevPage"
          >
            <ChevronLeft :size="14" />
            Prev
          </button>
          <span class="px-2 text-xs tabular-nums">
            Page {{ pageNo }} of {{ Math.max(pagination.totalPages, 1) }}
          </span>
          <button
            type="button"
            :disabled="pageNo >= pagination.totalPages || loading"
            class="inline-flex h-8 items-center gap-1 rounded-lg border border-slate-200 px-2.5 text-xs font-medium disabled:opacity-40 dark:border-slate-700"
            @click="nextPage"
          >
            Next
            <ChevronRight :size="14" />
          </button>
        </div>
      </footer>
    </section>

    <!-- Modal: Create / Edit User -->
    <div
      v-if="drawerOpen"
      class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4 backdrop-blur-sm"
      @click.self="!saving && (drawerOpen = false)"
      @keydown.esc="!saving && (drawerOpen = false)"
    >
      <section
        role="dialog"
        aria-modal="true"
        aria-labelledby="user-drawer-title"
        class="flex max-h-[90vh] w-full max-w-2xl flex-col overflow-hidden rounded-2xl border border-slate-200 bg-white shadow-2xl dark:border-slate-700 dark:bg-[#172321]"
      >
        <div class="flex items-start justify-between border-b border-slate-100 px-6 py-5 dark:border-slate-800">
          <div>
            <h2 id="user-drawer-title" class="text-base font-semibold text-slate-900 dark:text-white">
              {{ editingUser ? 'Edit User Account' : 'Create New User' }}
            </h2>
            <p class="mt-1 text-xs text-slate-500 dark:text-slate-400">
              Enter account details and assign user groups or direct roles.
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
            <div class="grid gap-4 sm:grid-cols-2">
              <div>
                <label class="block text-xs font-semibold text-slate-700 dark:text-slate-200">
                  First Name
                </label>
                <input
                  v-model="form.firstName"
                  maxlength="100"
                  placeholder="Ama"
                  class="mt-1.5 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-sm outline-none focus:border-brand-500 dark:border-slate-700"
                />
              </div>
              <div>
                <label class="block text-xs font-semibold text-slate-700 dark:text-slate-200">
                  Last Name
                </label>
                <input
                  v-model="form.lastName"
                  maxlength="100"
                  placeholder="Mensah"
                  class="mt-1.5 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-sm outline-none focus:border-brand-500 dark:border-slate-700"
                />
              </div>
            </div>

            <div>
              <label class="block text-xs font-semibold text-slate-700 dark:text-slate-200">
                Email Address <span class="text-rose-500">*</span>
              </label>
              <input
                v-model="form.email"
                type="email"
                required
                maxlength="255"
                placeholder="ama.mensah@company.com"
                class="mt-1.5 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-sm outline-none focus:border-brand-500 dark:border-slate-700"
              />
            </div>

            <div>
              <label class="block text-xs font-semibold text-slate-700 dark:text-slate-200">
                Username <span class="font-normal text-slate-400">(optional)</span>
              </label>
              <input
                v-model="form.username"
                maxlength="100"
                placeholder="Leave blank to auto-generate from first & last name"
                class="mt-1.5 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-sm outline-none focus:border-brand-500 dark:border-slate-700"
              />
            </div>

            <div class="grid gap-4 sm:grid-cols-2">
              <div>
                <label class="block text-xs font-semibold text-slate-700 dark:text-slate-200">
                  Phone Number
                </label>
                <input
                  v-model="form.phoneNumber"
                  maxlength="255"
                  placeholder="+233 24 000 0000"
                  class="mt-1.5 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-sm outline-none focus:border-brand-500 dark:border-slate-700"
                />
              </div>
              <div>
                <label class="block text-xs font-semibold text-slate-700 dark:text-slate-200">
                  Country
                </label>
                <input
                  v-model="form.country"
                  maxlength="255"
                  placeholder="Ghana"
                  class="mt-1.5 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-sm outline-none focus:border-brand-500 dark:border-slate-700"
                />
              </div>
            </div>

            <div>
              <label class="block text-xs font-semibold text-slate-700 dark:text-slate-200">
                {{ editingUser ? 'Reset Password (optional)' : 'Initial Password' }}
                <span v-if="!editingUser" class="text-rose-500">*</span>
              </label>
              <input
                v-model="form.password"
                type="password"
                :required="!editingUser"
                minlength="8"
                maxlength="72"
                :placeholder="editingUser ? 'Leave blank to keep current password' : 'Minimum 8 characters'"
                class="mt-1.5 h-10 w-full rounded-lg border border-slate-200 bg-transparent px-3 text-sm outline-none focus:border-brand-500 dark:border-slate-700"
              />
            </div>

            <label class="flex cursor-pointer items-center justify-between rounded-xl border border-slate-200 px-4 py-3 dark:border-slate-800">
              <div>
                <p class="text-xs font-semibold text-slate-800 dark:text-slate-100">Account Active</p>
                <p class="text-[11px] text-slate-400">Allow this user to sign in to the workspace.</p>
              </div>
              <input
                v-model="form.isActive"
                type="checkbox"
                class="h-4 w-4 rounded border-slate-300 text-brand-600 focus:ring-brand-500"
              />
            </label>

            <!-- User Groups -->
            <div>
              <span class="block text-xs font-semibold text-slate-700 dark:text-slate-200">
                User Groups ({{ form.userGroupIds.length }} selected)
              </span>
              <div class="mt-2 grid gap-2 sm:grid-cols-2">
                <label
                  v-for="group in groups"
                  :key="group.id"
                  class="flex cursor-pointer items-center gap-2.5 rounded-lg border px-3 py-2 text-xs transition-colors"
                  :class="form.userGroupIds.includes(group.id)
                    ? 'border-brand-300 bg-brand-50/50 dark:border-brand-800 dark:bg-brand-950/20'
                    : 'border-slate-200 dark:border-slate-800'"
                >
                  <input
                    type="checkbox"
                    :checked="form.userGroupIds.includes(group.id)"
                    class="h-3.5 w-3.5 rounded border-slate-300 text-brand-600 focus:ring-brand-500"
                    @change="form.userGroupIds = toggleListId(form.userGroupIds, group.id)"
                  />
                  <span class="truncate font-medium text-slate-800 dark:text-slate-100">{{ group.title }}</span>
                </label>
              </div>
              <p v-if="!groups.length" class="mt-1 text-[11px] italic text-slate-400">
                No user groups configured.
              </p>
            </div>

            <!-- Direct Roles -->
            <div>
              <span class="block text-xs font-semibold text-slate-700 dark:text-slate-200">
                Direct Roles ({{ form.roleIds.length }} selected)
              </span>
              <div class="mt-2 grid gap-2 sm:grid-cols-2">
                <label
                  v-for="role in roles"
                  :key="role.id"
                  class="flex cursor-pointer items-center gap-2.5 rounded-lg border px-3 py-2 text-xs transition-colors"
                  :class="form.roleIds.includes(role.id)
                    ? 'border-brand-300 bg-brand-50/50 dark:border-brand-800 dark:bg-brand-950/20'
                    : 'border-slate-200 dark:border-slate-800'"
                >
                  <input
                    type="checkbox"
                    :checked="form.roleIds.includes(role.id)"
                    class="h-3.5 w-3.5 rounded border-slate-300 text-brand-600 focus:ring-brand-500"
                    @change="form.roleIds = toggleListId(form.roleIds, role.id)"
                  />
                  <span class="truncate font-medium text-slate-800 dark:text-slate-100">{{ role.name }}</span>
                </label>
              </div>
              <p v-if="!roles.length" class="mt-1 text-[11px] italic text-slate-400">
                No roles configured.
              </p>
            </div>

            <p v-if="drawerError" role="alert" class="rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-xs text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300">
              {{ drawerError }}
            </p>
          </div>

          <div class="flex items-center justify-end gap-3 border-t border-slate-100 px-6 py-4 dark:border-slate-800">
            <button
              type="button"
              :disabled="saving"
              class="rounded-lg border border-slate-200 px-4 py-2 text-xs font-semibold text-slate-600 dark:border-slate-700 dark:text-slate-300"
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
              {{ saving ? 'Saving…' : (editingUser ? 'Save Changes' : 'Create User') }}
            </button>
          </div>
        </form>
      </section>
    </div>

    <!-- Delete Confirmation Modal -->
    <div v-if="deletingUser" class="fixed inset-0 z-[70] flex items-center justify-center bg-slate-950/40 p-4 backdrop-blur-sm">
      <section
        role="dialog"
        aria-modal="true"
        aria-labelledby="delete-user-title"
        class="w-full max-w-md rounded-2xl border border-slate-200 bg-white p-6 shadow-xl dark:border-slate-700 dark:bg-[#172321]"
      >
        <h2 id="delete-user-title" class="text-base font-semibold text-slate-900 dark:text-white">
          Delete user "{{ deletingUser.fullName?.trim() || deletingUser.email }}"?
        </h2>
        <p class="mt-2 text-xs leading-relaxed text-slate-500 dark:text-slate-400">
          This soft-deletes and locks the account so the user can no longer sign in while preserving audit trails.
        </p>
        <p v-if="deleteError" role="alert" class="mt-3 rounded-lg border border-rose-200 bg-rose-50 px-3 py-2 text-xs text-rose-700 dark:border-rose-900 dark:bg-rose-950/30 dark:text-rose-300">
          {{ deleteError }}
        </p>
        <div class="mt-5 flex justify-end gap-3">
          <button
            type="button"
            :disabled="saving"
            class="rounded-lg border border-slate-200 px-4 py-2 text-xs font-semibold text-slate-600 dark:border-slate-700 dark:text-slate-300"
            @click="deletingUser = null"
          >
            Cancel
          </button>
          <button
            type="button"
            :disabled="saving"
            class="rounded-lg bg-rose-600 px-4 py-2 text-xs font-semibold text-white hover:bg-rose-700 disabled:opacity-40"
            @click="confirmDelete"
          >
            {{ saving ? 'Deleting…' : 'Delete User' }}
          </button>
        </div>
      </section>
    </div>
  </div>
</template>
