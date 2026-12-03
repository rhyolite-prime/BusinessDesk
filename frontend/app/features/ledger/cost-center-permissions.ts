/**
 * Checks whether a user is allowed to perform transactions with a given cost center / organizational unit.
 * If allowedUserIds is empty or not configured, the cost center is unrestricted (any user can transact).
 * If allowedUserIds has items, the user must be explicitly listed.
 */
export function isCostCenterAllowed(
  costCenter: { id?: string; name?: string; allowedUserIds?: string[] } | null | undefined,
  userId: string | null | undefined,
): boolean {
  if (!costCenter) return false
  if (!costCenter.allowedUserIds || !Array.isArray(costCenter.allowedUserIds) || costCenter.allowedUserIds.length === 0) {
    return true
  }
  if (!userId) return false
  return costCenter.allowedUserIds.includes(userId)
}
