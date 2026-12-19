import { matchAlgorithmValues, type MatchAlgorithm } from './types'

export interface MatchRuleDefinition {
  value: MatchAlgorithm
  label: string
  description: string
}

/** The labels are deliberately plain-language; the values stay stable in API payloads. */
export const matchRules: MatchRuleDefinition[] = [
  { value: 'exact', label: 'Exact match', description: 'Characters, case and spacing must match exactly.' },
  { value: 'startsWith', label: 'Starts with', description: 'The left value starts with the right value.' },
  { value: 'endsWith', label: 'Ends with', description: 'The left value ends with the right value.' },
  { value: 'contains', label: 'Contains', description: 'The left value contains the right value.' },
  { value: 'doesNotContain', label: 'Does not contain', description: 'The left value must not contain the right value.' },
  { value: 'equalsIgnoreCase', label: 'Equals (case insensitive)', description: 'Ignore letter case, but keep all other characters.' },
  { value: 'normalized', label: 'Normalised match', description: 'Ignore accents, punctuation and repeated spacing.' },
  { value: 'tokenBased', label: 'Token-based match', description: 'Match the same words in any order.' },
  { value: 'wordSimilarity', label: 'Word similarity', description: 'Allow small spelling differences (80% or higher).' },
]

export function isMatchAlgorithm(value: unknown): value is MatchAlgorithm {
  return typeof value === 'string' && (matchAlgorithmValues as readonly string[]).includes(value)
}

export function algorithmLabel(value: MatchAlgorithm) {
  return matchRules.find(rule => rule.value === value)?.label || value
}

export function normalizeMatchText(value: unknown): string {
  return String(value ?? '')
    .normalize('NFKD')
    .replace(/[\u0300-\u036f]/g, '')
    .toLocaleLowerCase()
    .replace(/[^\p{L}\p{N}]+/gu, ' ')
    .trim()
    .replace(/\s+/g, ' ')
}

function tokens(value: unknown): string[] {
  const normalized = normalizeMatchText(value)
  return normalized ? normalized.split(' ') : []
}

function levenshteinSimilarity(left: string, right: string): number {
  if (left === right) return 1
  if (!left.length || !right.length) return 0
  // Long identifiers are usually more reliable as exact/token matches. Keep
  // fuzzy comparison bounded so a large workbook cannot cause a CPU spike.
  const a = left.slice(0, 160)
  const b = right.slice(0, 160)
  let previous = Array.from({ length: b.length + 1 }, (_, index) => index)
  for (let i = 1; i <= a.length; i++) {
    const current = [i]
    for (let j = 1; j <= b.length; j++) {
      current[j] = Math.min(
        current[j - 1] + 1,
        previous[j] + 1,
        previous[j - 1] + (a[i - 1] === b[j - 1] ? 0 : 1),
      )
    }
    previous = current
  }
  return 1 - previous[b.length] / Math.max(a.length, b.length)
}

export interface ValueMatch {
  matched: boolean
  score: number
}

/**
 * Evaluate one field pair. Directional rules intentionally use the left value
 * as the subject; the UI labels make that direction explicit.
 */
export function matchValues(leftValue: unknown, rightValue: unknown, algorithm: MatchAlgorithm): ValueMatch {
  const left = String(leftValue ?? '')
  const right = String(rightValue ?? '')
  if (algorithm === 'doesNotContain') {
    const matched = left.length > 0 && right.length > 0 && !left.includes(right)
    return { matched, score: matched ? 100 : 0 }
  }
  if (!left.length || !right.length) return { matched: false, score: 0 }

  switch (algorithm) {
    case 'exact':
      return { matched: left === right, score: left === right ? 100 : 0 }
    case 'startsWith': {
      const matched = left.startsWith(right)
      return { matched, score: matched ? 100 : 0 }
    }
    case 'endsWith': {
      const matched = left.endsWith(right)
      return { matched, score: matched ? 100 : 0 }
    }
    case 'contains': {
      const matched = left.includes(right)
      return { matched, score: matched ? 100 : 0 }
    }
    case 'equalsIgnoreCase': {
      const matched = left.toLocaleLowerCase() === right.toLocaleLowerCase()
      return { matched, score: matched ? 100 : 0 }
    }
    case 'normalized': {
      const a = normalizeMatchText(left)
      const b = normalizeMatchText(right)
      const matched = Boolean(a && b && a === b)
      return { matched, score: matched ? 100 : 0 }
    }
    case 'tokenBased': {
      const a = [...new Set(tokens(left))].sort()
      const b = [...new Set(tokens(right))].sort()
      const matched = a.length > 0 && a.length === b.length && a.every((token, index) => token === b[index])
      const union = new Set([...a, ...b])
      const intersection = a.filter(token => b.includes(token)).length
      return { matched, score: union.size ? Math.round(intersection / union.size * 100) : 0 }
    }
    case 'wordSimilarity': {
      const a = tokens(left)
      const b = tokens(right)
      if (!a.length || !b.length) return { matched: false, score: 0 }
      const best = (source: string[], candidates: string[]) => source.reduce((total, token) => {
        const score = candidates.reduce((bestScore, candidate) => Math.max(bestScore, levenshteinSimilarity(token, candidate)), 0)
        return total + score
      }, 0) / source.length
      const score = Math.round((best(a, b) + best(b, a)) / 2 * 100)
      return { matched: score >= 80, score }
    }
    default:
      return { matched: false, score: 0 }
  }
}

export function normalizedHeader(value: string): string {
  return normalizeMatchText(value)
}
