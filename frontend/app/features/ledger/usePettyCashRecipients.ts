import type { LedgerPettyCashRecipient } from './setup-data'

export interface PettyCashRecipient extends LedgerPettyCashRecipient {
  accountingUnitId?: string
  version?: number
}

const EMAIL = /^[^\s@]+@[^\s@]+\.[^\s@]+$/

/**
 * Petty cash recipients for the selected business.
 *
 * The directory is unit-scoped server-side: names, phone numbers and emails are
 * checked against the live rows, and a recipient still referenced by a draft
 * petty cash batch cannot be deleted. Errors from the service are surfaced
 * verbatim so the accountant sees which rule blocked the change.
 */
export function usePettyCashRecipients() {
  const request = useRequestFetch()
  const unit = useState<string>('ledger-accounting-unit', () => '')
  const { user } = useBusinessDeskAuth()
  const recipients = ref<PettyCashRecipient[]>([])
  const loading = ref(false)
  const saving = ref(false)
  const error = ref('')
  let generation = 0

  const identity = () =>
    `${user.value?.accountId}/${user.value?.username}/${unit.value}`

  function sort(rows: PettyCashRecipient[]) {
    return [...rows].sort((a, b) => a.recipient.localeCompare(b.recipient))
  }

  async function load() {
    const current = ++generation
    const who = identity()
    const selected = unit.value
    recipients.value = []
    error.value = ''
    if (!selected) return
    loading.value = true
    try {
      const result = await request<{ data: PettyCashRecipient[] }>(
        '/api/ledger/petty-cash-recipients',
        { query: { accountingUnitId: selected } },
      )
      if (current === generation && who === identity())
        recipients.value = sort(result?.data || [])
    } catch (e: any) {
      if (current === generation && who === identity())
        error.value =
          e?.data?.statusMessage || e?.statusMessage || 'Unable to load petty cash recipients.'
    } finally {
      if (current === generation) loading.value = false
    }
  }

  /** Rejects locally only on shape; uniqueness is the service's decision. */
  function validate(input: { recipient: string; phoneNo: string; email: string }) {
    const recipient = input.recipient.trim()
    const phoneNo = input.phoneNo.trim()
    const email = input.email.trim().toLowerCase()
    if (!recipient || !phoneNo || !email)
      return { error: 'Enter the recipient name, phone number, and email address.' }
    if (recipient.length > 200)
      return { error: 'Keep the recipient name to 200 characters or fewer.' }
    if (!/^[0-9+().\-\s]{6,80}$/.test(phoneNo) || (phoneNo.match(/\d/g) || []).length < 7)
      return { error: 'Enter a valid phone number of 6–80 characters.' }
    if (!EMAIL.test(email) || email.length > 254)
      return { error: 'Enter a valid email address.' }
    return { recipient, phoneNo, email }
  }

  async function save(input: {
    id?: string | null
    recipient: string
    phoneNo: string
    email: string
    version?: number
  }) {
    const checked = validate(input)
    if ('error' in checked) throw new Error(checked.error)
    const selected = unit.value
    if (!selected) throw new Error('Select a business before adding a recipient.')
    saving.value = true
    error.value = ''
    try {
      const body = {
        accountingUnitId: selected,
        recipient: checked.recipient,
        phoneNo: checked.phoneNo,
        email: checked.email,
      }
      const saved = input.id
        ? await request<PettyCashRecipient>(
            `/api/ledger/petty-cash-recipients/${encodeURIComponent(input.id)}`,
            {
              method: 'PUT',
              query: { accountingUnitId: selected },
              body: { ...body, version: input.version ?? 1 },
            },
          )
        : await request<PettyCashRecipient>('/api/ledger/petty-cash-recipients', {
            method: 'POST',
            body,
          })
      const others = recipients.value.filter(
        (item) => item.id !== saved.id && item.id !== input.id,
      )
      recipients.value = sort([...others, saved])
      return saved
    } catch (e: any) {
      error.value =
        e?.data?.statusMessage || e?.statusMessage || 'The recipient could not be saved.'
      throw e
    } finally {
      saving.value = false
    }
  }

  async function remove(id: string, version = 1) {
    const selected = unit.value
    if (!selected || !id) return false
    saving.value = true
    error.value = ''
    try {
      await request<{ id: string }>(
        `/api/ledger/petty-cash-recipients/${encodeURIComponent(id)}`,
        {
          method: 'DELETE',
          query: { accountingUnitId: selected },
          body: { accountingUnitId: selected, version },
        },
      )
      recipients.value = recipients.value.filter((item) => item.id !== id)
      return true
    } catch (e: any) {
      error.value =
        e?.data?.statusMessage || e?.statusMessage || 'The recipient could not be deleted.'
      throw e
    } finally {
      saving.value = false
    }
  }

  onMounted(load)
  watch(identity, load)
  onUnmounted(() => {
    generation++
  })

  return { recipients, loading, saving, error, load, save, remove, unit }
}
