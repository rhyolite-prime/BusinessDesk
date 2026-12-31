/**
 * Checks whether a user is allowed to work in a given business (accounting
 * unit). Mirrors the cost-center permission rules exactly:
 * - a business with no allowedUserIds (missing, empty or not an array) is
 *   unrestricted for every user;
 * - a restricted business only accepts users explicitly listed;
 * - no business or no user is rejected.
 */
export function isBusinessAllowed(
  business: { id?: string; name?: string; allowedUserIds?: string[] } | null | undefined,
  userId: string | null | undefined,
): boolean {
  if (!business) return false
  if (
    !business.allowedUserIds ||
    !Array.isArray(business.allowedUserIds) ||
    business.allowedUserIds.length === 0
  ) {
    return true
  }
  if (!userId) return false
  return business.allowedUserIds.includes(userId)
}
