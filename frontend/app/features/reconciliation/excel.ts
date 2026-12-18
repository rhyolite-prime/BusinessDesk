import ExcelJS from 'exceljs'
import type { PreviewRecord } from './types'

const MAX_ROWS = 100_000
const MAX_COLUMNS = 256

function columnLabel(index: number): string {
  let value = index + 1
  let label = ''
  while (value > 0) {
    value--
    label = String.fromCharCode(65 + (value % 26)) + label
    value = Math.floor(value / 26)
  }
  return label
}

function cellText(value: unknown): string {
  if (value === null || value === undefined) return ''
  if (value instanceof Date) {
    return Number.isNaN(value.getTime()) ? '' : value.toISOString().slice(0, 10)
  }
  if (typeof value !== 'object') return String(value)
  const cell = value as Record<string, unknown>
  if (Array.isArray(cell.richText)) {
    return cell.richText.map(part => String((part as { text?: unknown })?.text ?? '')).join('')
  }
  if ('text' in cell) return cellText(cell.text)
  if ('formula' in cell) return cellText(cell.result)
  if ('error' in cell) return String(cell.error)
  if ('hyperlink' in cell) return cellText(cell.text)
  return String(value)
}

function uniqueHeaders(values: string[]): string[] {
  const seen = new Map<string, number>()
  return values.map((value, index) => {
    const base = value.trim() || `Column ${columnLabel(index)}`
    const count = (seen.get(base) || 0) + 1
    seen.set(base, count)
    return count === 1 ? base : `${base} (${count})`
  })
}

export interface ParsedExcel {
  fileName: string
  sheetName: string
  headers: string[]
  records: PreviewRecord[]
  totalRows: number
}

/**
 * Read the first worksheet in the browser for an immediate preview. The same
 * file is uploaded again when the job starts; Drogon performs the authoritative
 * full-file parse and reconciliation on the backend.
 */
export async function parseExcelFile(file: File): Promise<ParsedExcel> {
  if (!/\.(xlsx|xlsm)$/i.test(file.name)) {
    throw new Error('Choose an Excel .xlsx or .xlsm workbook.')
  }
  if (file.size > 20 * 1024 * 1024) {
    throw new Error('Each workbook must be 20 MB or smaller.')
  }

  const workbook = new ExcelJS.Workbook()
  await workbook.xlsx.load(await file.arrayBuffer())
  const sheet = workbook.worksheets[0]
  if (!sheet) throw new Error('The workbook does not contain a worksheet.')
  if (sheet.rowCount > MAX_ROWS) {
    throw new Error(`This workbook has more than ${MAX_ROWS.toLocaleString()} rows. Split it into smaller files.`)
  }

  const rows: Array<{ rowNumber: number; values: string[] }> = []
  const rowCount = Math.min(sheet.rowCount, MAX_ROWS)
  for (let rowNumber = 1; rowNumber <= rowCount; rowNumber++) {
    const row = sheet.getRow(rowNumber)
    const columnCount = Math.min(Math.max(sheet.columnCount, row.cellCount), MAX_COLUMNS)
    const values: string[] = []
    let hasValue = false
    for (let column = 1; column <= columnCount; column++) {
      const text = cellText(row.getCell(column).value).trim()
      values.push(text)
      if (text) hasValue = true
    }
    if (hasValue) rows.push({ rowNumber, values })
  }

  const headerIndex = rows.findIndex(row => row.values.some(value => value.length > 0))
  if (headerIndex < 0) throw new Error('The first worksheet is empty.')
  const headerRow = rows[headerIndex]
  const columnCount = Math.min(
    Math.max(sheet.columnCount, ...rows.map(row => row.values.length)),
    MAX_COLUMNS,
  )
  const rawHeaders = Array.from({ length: columnCount }, (_, index) => headerRow.values[index] || '')
  const headers = uniqueHeaders(rawHeaders)
  const dataRows = rows.slice(headerIndex + 1)
  const records = dataRows.slice(0, 10).map(row => ({
    rowNumber: row.rowNumber,
    values: Object.fromEntries(headers.map((header, index) => [header, row.values[index] || ''])),
  }))

  return {
    fileName: file.name,
    sheetName: sheet.name,
    headers,
    records,
    totalRows: dataRows.length,
  }
}
