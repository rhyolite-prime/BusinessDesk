import type { Content, TableCell, TDocumentDefinitions } from 'pdfmake/interfaces'
import { formatMetric, moneyText, type AnnualReportDocument, type MetricKind } from './annual-report'

/** RGB hex without the leading hash, as pdfmake expects. */
const ink = (color: string, fallback = '176B53') => (/^#[0-9a-fA-F]{6}$/.test(color) ? color.slice(1) : fallback)

function statementRows(doc: AnnualReportDocument, rows: { label: string; indent: number; style: string; current: bigint; prior: bigint }[]): TableCell[][] {
  return rows.map((row): TableCell[] => {
    const strong = row.style === 'subtotal' || row.style === 'total'
    const amount = (value: bigint): TableCell => ({
      text: moneyText(value, doc.decimals),
      alignment: 'right',
      bold: strong,
      fontSize: row.style === 'total' ? 9.5 : 9,
      margin: [4, 2, 4, 2],
    })
    if (row.style === 'heading') {
      const heading: TableCell = {
        text: row.label.toUpperCase(),
        colSpan: 3,
        bold: true,
        fontSize: 9,
        color: `#${ink(doc.accentColor)}`,
        margin: [0, 10, 0, 3],
      }
      return [heading, { text: '' }, { text: '' }]
    }
    return [
      {
        text: row.label,
        fontSize: 9,
        margin: [Math.min(4, row.indent) * 12 + (row.indent ? 6 : 0), 2, 8, 2],
        bold: strong,
      },
      amount(row.current),
      amount(row.prior),
    ]
  })
}

/** One printable annual report: cover, highlights, statements, notes, approval. */
export function annualReportPdfDefinition(doc: AnnualReportDocument): TDocumentDefinitions {
  const accent = ink(doc.accentColor)
  const content: Content[] = []
  const currencyNote = `All amounts in ${doc.currencyCode}, presented to ${doc.decimals} decimal place${doc.decimals === 1 ? '' : 's'}.`
  content.push({
    table: { widths: ['*'], body: [[{
      stack: [
        { text: doc.cover.kicker.toUpperCase(), color: '#ffffff', fontSize: 10, characterSpacing: 1.5, margin: [0, 0, 0, 14] },
        { text: doc.companyName, color: '#ffffff', fontSize: 26, bold: true, margin: [0, 0, 0, 6] },
        { text: doc.title, color: '#ffffff', fontSize: 15, margin: [0, 0, 0, 16] },
        { canvas: [{ type: 'line', x1: 0, y1: 0, x2: 455, y2: 0, lineWidth: 1, lineColor: '#ffffff' }] },
        { text: doc.cover.tagline, color: '#ffffff', fontSize: 11, margin: [0, 12, 0, 4] },
        { text: doc.periodLabel, color: '#ffffff', fontSize: 10 },
      ],
      fillColor: `#${accent}`,
      margin: [26, 30, 26, 30],
    }]] },
    layout: 'noBorders',
    margin: [0, 0, 0, 20],
  } as Content)
  if (doc.cover.summary) content.push({ text: doc.cover.summary, fontSize: 10, lineHeight: 1.35, margin: [0, 0, 0, 16] })
  if (doc.cover.facts.length) {
    content.push({
      table: {
        widths: ['*', '*'],
        body: Array.from({ length: Math.ceil(doc.cover.facts.length / 2) }, (_, row) => [0, 1].map((column): TableCell => {
          const fact = doc.cover.facts[row * 2 + column]
          return fact
            ? { stack: [{ text: fact.label.toUpperCase(), fontSize: 7, color: '#6b7a76' }, { text: fact.value, fontSize: 9.5, margin: [0, 2, 0, 6] }], margin: [0, 2, 10, 2] }
            : { text: '' }
        })),
      },
      layout: 'noBorders',
      margin: [0, 0, 0, 6],
    })
  }
  content.push({ text: currencyNote, fontSize: 8, color: '#6b7a76', margin: [0, 8, 0, 0] })
  if (doc.highlights.length) {
    content.push({ text: 'Performance highlights', fontSize: 13, bold: true, color: `#${accent}`, margin: [0, 24, 0, 8] , pageBreak: 'before' } as Content)
    content.push({
      table: {
        widths: Array.from({ length: Math.min(3, doc.highlights.length) }, () => '*'),
        body: Array.from({ length: Math.ceil(doc.highlights.length / Math.min(3, doc.highlights.length)) }, (_, row) =>
          Array.from({ length: Math.min(3, doc.highlights.length) }, (_, column): TableCell => {
            const highlight = doc.highlights[row * Math.min(3, doc.highlights.length) + column]
            if (!highlight) return { text: '' }
            return {
              stack: [
                { text: highlight.label, fontSize: 8, color: '#6b7a76' },
                { text: highlight.value, fontSize: 13, bold: true, color: `#${accent}`, margin: [0, 3, 0, 1] },
                { text: `Prior year ${highlight.prior}`, fontSize: 7.5, color: '#8a9793' },
              ],
              margin: [8, 8, 8, 8],
              fillColor: '#f4f8f7',
            }
          }),
        ),
      },
      layout: { hLineWidth: () => 0, vLineWidth: () => 0, paddingLeft: () => 0, paddingRight: () => 0 },
      margin: [0, 0, 0, 4],
    })
  }
  for (const section of doc.sections) {
    content.push({ text: section.title, fontSize: 13.5, bold: true, color: `#${accent}`, margin: [0, 22, 0, 2], pageBreak: 'before', id: `section-${section.key}` } as Content)
    if ('subtitle' in section && section.subtitle)
      content.push({ text: section.subtitle, fontSize: 9, color: '#6b7a76', margin: [0, 0, 0, 8] })
    else content.push({ text: '', margin: [0, 0, 0, 6] })
    if (section.kind === 'narrative') {
      for (const paragraph of section.paragraphs)
        content.push({ text: paragraph, fontSize: 9.5, lineHeight: 1.4, alignment: 'justify', margin: [0, 0, 0, 8] })
    } else if (section.kind === 'statement' || section.kind === 'cash-flow') {
      content.push({
        table: {
          headerRows: 1,
          widths: ['*', 92, 92],
          body: [
            [
              { text: '', border: [false, false, false, true] },
              { text: `${doc.periodLabel.split(' to ')[1] || ''}`.trim() || 'This year', alignment: 'right', bold: true, fontSize: 8.5, border: [false, false, false, true] },
              { text: 'Prior year', alignment: 'right', bold: true, fontSize: 8.5, border: [false, false, false, true] },
            ],
            ...statementRows(doc, section.rows),
          ],
        },
        layout: {
          hLineWidth: (line: number) => (line === 1 ? 0.8 : 0),
          vLineWidth: () => 0,
          hLineColor: () => `#${accent}`,
          paddingBottom: () => 2,
        },
        margin: [0, 0, 0, 4],
      })
      content.push({ text: currencyNote, fontSize: 7.5, color: '#8a9793', margin: [0, 6, 0, 0] })
    } else if (section.kind === 'table') {
      const header: TableCell[] = section.columns.map((column) => ({
        text: column.label,
        bold: true,
        fontSize: 8.5,
        alignment: column.align === 'right' ? 'right' : 'left',
        margin: [0, 2, 6, 2],
      }))
      const body: TableCell[][] = [
        header,
        ...section.rows.map((row) =>
          row.cells.map((cell, index): TableCell => ({
            text: cell.text,
            fontSize: 9,
            bold: cell.bold || section.columns[index]?.bold === true,
            alignment: section.columns[index]?.align === 'right' ? 'right' : 'left',
            margin: [0, 2, 6, 2],
          })),
        ),
      ]
      const definition: Content = {
        table: { headerRows: 1, widths: section.columns.map(() => 'auto'), body },
        layout: {
          hLineWidth: (line: number) => (line === 1 ? 0.8 : 0.25),
          vLineWidth: () => 0,
          hLineColor: (line: number) => (line === 1 ? `#${accent}` : '#dfe6e3'),
          paddingBottom: () => 2,
        },
        margin: [0, 0, 0, 4],
      }
      content.push(definition)
      if (section.footer) content.push({ text: section.footer, fontSize: 8, color: '#8a9793', margin: [0, 6, 0, 0] })
    } else if (section.kind === 'notes') {
      for (const note of section.notes) {
        content.push({ text: `${note.number}. ${note.title}`, bold: true, fontSize: 10, margin: [0, 8, 0, 3] })
        for (const paragraph of note.paragraphs)
          content.push({ text: paragraph, fontSize: 9, lineHeight: 1.4, alignment: 'justify', margin: [0, 0, 0, 6] })
      }
    } else {
      for (const paragraph of section.paragraphs)
        content.push({ text: paragraph, fontSize: 9.5, lineHeight: 1.4, margin: [0, 0, 0, 10] })
      content.push({
        table: {
          widths: ['*', 200],
          body: section.lines.map((line) => [
            { text: line.label, fontSize: 9.5, margin: [0, 10, 0, 2] },
            { text: line.value, fontSize: 9.5, margin: [0, 10, 0, 2] },
          ]),
        },
        layout: { hLineWidth: () => 0, vLineWidth: () => 0 },
        margin: [0, 12, 0, 0],
      })
    }
  }
  return {
    info: { title: `${doc.companyName} — ${doc.title}`, author: doc.companyName, creator: 'BusinessDesk' },
    pageSize: 'A4',
    pageMargins: [46, 104, 46, 62],
    defaultStyle: { font: 'Roboto', fontSize: 9, color: '172321' },
    header: (page: number) => page === 1
      ? { text: '' }
      : {
          margin: [46, 28, 46, 0],
          stack: [
            { text: doc.companyName, bold: true, fontSize: 9, color: `#${accent}` },
            { text: doc.title, fontSize: 8, color: '#52625e' },
            { canvas: [{ type: 'line', x1: 0, y1: 6, x2: 503, y2: 6, lineWidth: 0.7, lineColor: `#${accent}` }] },
          ],
        },
    footer: (page: number, pages: number) => ({
      margin: [46, 8, 46, 0],
      stack: [
        { canvas: [{ type: 'line', x1: 0, y1: 0, x2: 503, y2: 0, lineWidth: 0.6, lineColor: '#c9d4d1' }] },
        {
          margin: [0, 6, 0, 0],
          fontSize: 7,
          color: '#6b7a76',
          columns: [
            { text: `${doc.classificationName} · ${doc.templateName} v${doc.templateVersion}` },
            { text: `Generated ${doc.generatedAt.slice(0, 10)} · BusinessDesk`, alignment: 'right' },
          ],
        },
      ],
    }),
    content,
  }
}

export async function createAnnualReportPdf(doc: AnnualReportDocument): Promise<Uint8Array> {
  const [{ default: pdfMake }, { default: fonts }] = await Promise.all([
    import('pdfmake/build/pdfmake'),
    import('pdfmake/build/vfs_fonts'),
  ])
  const vfs = { ...fonts } as unknown as Record<string, string>
  const definition = annualReportPdfDefinition(doc)
  const reportFonts = {
    Roboto: {
      normal: 'Roboto-Regular.ttf',
      bold: 'Roboto-Medium.ttf',
      italics: 'Roboto-Italic.ttf',
      bolditalics: 'Roboto-MediumItalic.ttf',
    },
    ...pdfMake.fonts,
  }
  return new Promise((resolve) =>
    pdfMake.createPdf(definition, undefined, reportFonts, vfs).getBuffer((buffer: Uint8Array | ArrayBuffer) =>
      resolve(buffer instanceof Uint8Array ? buffer : new Uint8Array(buffer)),
    ),
  )
}

export async function createAnnualReportWord(doc: AnnualReportDocument): Promise<Blob> {
  const { Document, Packer, Paragraph, TextRun, Header, Footer, PageNumber, AlignmentType, Table, TableRow, TableCell, WidthType, BorderStyle, PageBreak } = await import('docx')
  const accent = ink(doc.accentColor)
  const text = (value: string, options: { bold?: boolean; size?: number; color?: string; alignment?: (typeof AlignmentType)[keyof typeof AlignmentType]; indent?: number } = {}) =>
    new Paragraph({
      alignment: options.alignment,
      indent: options.indent ? { left: Math.min(options.indent, 4) * 240 } : undefined,
      spacing: { after: 120 },
      children: [new TextRun({ text: value, bold: options.bold, size: options.size ?? 19, color: options.color ?? '172321' })],
    })
  const children: (InstanceType<typeof Paragraph> | InstanceType<typeof Table>)[] = [
    text(doc.cover.kicker.toUpperCase(), { size: 20, color: accent, bold: true }),
    text(doc.companyName, { size: 44, bold: true }),
    text(doc.title, { size: 28, color: accent }),
    text(doc.periodLabel, { size: 20 }),
    new Paragraph({ children: [new PageBreak()] }),
    text('Performance highlights', { size: 26, bold: true, color: accent }),
    new Table({
      width: { size: 100, type: WidthType.PERCENTAGE },
      borders: { top: { style: BorderStyle.NONE }, bottom: { style: BorderStyle.NONE }, left: { style: BorderStyle.NONE }, right: { style: BorderStyle.NONE }, insideHorizontal: { style: BorderStyle.SINGLE, size: 2, color: 'dfe7e5' }, insideVertical: { style: BorderStyle.SINGLE, size: 2, color: 'dfe7e5' } },
      rows: Array.from({ length: Math.ceil(doc.highlights.length / 2) }, (_, row) =>
        new TableRow({
          children: [0, 1].map((column) => {
            const highlight = doc.highlights[row * 2 + column]
            return new TableCell({
              children: highlight
                ? [text(highlight.label, { size: 16, color: '6b7a76' }), text(highlight.value, { size: 24, bold: true, color: accent }), text(`Prior year ${highlight.prior}`, { size: 14, color: '8a9793' })]
                : [text('')],
            })
          }),
        }),
      ),
    }),
  ]
  for (const section of doc.sections) {
    children.push(new Paragraph({ children: [new PageBreak()] }))
    children.push(text(section.title, { size: 28, bold: true, color: accent }))
    if ('subtitle' in section && section.subtitle) children.push(text(section.subtitle, { size: 18, color: '6b7a76' }))
    if (section.kind === 'narrative') {
      for (const paragraph of section.paragraphs) children.push(text(paragraph, { alignment: AlignmentType.JUSTIFIED }))
    } else if (section.kind === 'statement' || section.kind === 'cash-flow') {
      children.push(
        new Table({
          width: { size: 100, type: WidthType.PERCENTAGE },
          borders: { top: { style: BorderStyle.NONE }, bottom: { style: BorderStyle.NONE }, left: { style: BorderStyle.NONE }, right: { style: BorderStyle.NONE }, insideHorizontal: { style: BorderStyle.NONE }, insideVertical: { style: BorderStyle.NONE } },
          rows: [
            new TableRow({
              tableHeader: true,
              children: [
                new TableCell({ children: [text('', { bold: true })], width: { size: 62, type: WidthType.PERCENTAGE } }),
                new TableCell({ children: [text('This year', { bold: true, alignment: AlignmentType.RIGHT })], width: { size: 19, type: WidthType.PERCENTAGE } }),
                new TableCell({ children: [text('Prior year', { bold: true, alignment: AlignmentType.RIGHT })], width: { size: 19, type: WidthType.PERCENTAGE } }),
              ],
            }),
            ...section.rows.map((row) => new TableRow({
              children: [
                new TableCell({ children: [text(row.label, { bold: row.style !== 'normal', indent: row.indent })] }),
                new TableCell({ children: [text(moneyText(row.current, doc.decimals), { bold: row.style !== 'normal', alignment: AlignmentType.RIGHT })] }),
                new TableCell({ children: [text(moneyText(row.prior, doc.decimals), { bold: row.style !== 'normal', alignment: AlignmentType.RIGHT })] }),
              ],
            })),
          ],
        }),
      )
      children.push(text(`All amounts in ${doc.currencyCode}.`, { size: 14, color: '8a9793' }))
    } else if (section.kind === 'table') {
      children.push(
        new Table({
          width: { size: 100, type: WidthType.PERCENTAGE },
          borders: { top: { style: BorderStyle.NONE }, bottom: { style: BorderStyle.NONE }, left: { style: BorderStyle.NONE }, right: { style: BorderStyle.NONE }, insideHorizontal: { style: BorderStyle.NONE }, insideVertical: { style: BorderStyle.NONE } },
          rows: [
            new TableRow({
              tableHeader: true,
              children: section.columns.map((column) => new TableCell({
                children: [text(column.label, { bold: true, size: 17, alignment: column.align === 'right' ? AlignmentType.RIGHT : AlignmentType.LEFT })],
              })),
            }),
            ...section.rows.map((row) => new TableRow({
              children: row.cells.map((cell, index) => new TableCell({
                children: [text(cell.text, {
                  bold: cell.bold || section.columns[index]?.bold === true,
                  size: 18,
                  alignment: section.columns[index]?.align === 'right' ? AlignmentType.RIGHT : AlignmentType.LEFT,
                })],
              })),
            })),
          ],
        }),
      )
      if (section.footer) children.push(text(section.footer, { size: 14, color: '8a9793' }))
    } else if (section.kind === 'notes') {
      for (const note of section.notes) {
        children.push(text(`${note.number}. ${note.title}`, { bold: true, size: 20 }))
        for (const paragraph of note.paragraphs) children.push(text(paragraph, { alignment: AlignmentType.JUSTIFIED }))
      }
    } else {
      for (const paragraph of section.paragraphs) children.push(text(paragraph))
      for (const line of section.lines) children.push(text(`${line.label}: ${line.value}`, { indent: 1 }))
    }
  }
  const document = new Document({
    creator: 'BusinessDesk',
    title: `${doc.companyName} — ${doc.title}`,
    sections: [{
      properties: { page: { size: { width: 11906, height: 16838 }, margin: { top: 1400, bottom: 1000, left: 1000, right: 1000, header: 500, footer: 500 } } },
      headers: {
        default: new Header({
          children: [new Paragraph({ children: [new TextRun({ text: `${doc.companyName} · ${doc.title}`, bold: true, color: accent, size: 16 })] })],
        }),
      },
      footers: {
        default: new Footer({
          children: [new Paragraph({
            children: [
              new TextRun({ text: `${doc.classificationName} · ${doc.templateName} v${doc.templateVersion} · Page `, size: 14 }),
              new TextRun({ children: [PageNumber.CURRENT], size: 14 }),
              new TextRun({ text: ' of ', size: 14 }),
              new TextRun({ children: [PageNumber.TOTAL_PAGES], size: 14 }),
            ],
          })],
        }),
      },
      children,
    }],
  })
  return Packer.toBlob(document)
}

export async function createAnnualReportExcel(doc: AnnualReportDocument): Promise<Blob> {
  const { default: ExcelJS } = await import('exceljs')
  const book = new ExcelJS.Workbook()
  book.creator = 'BusinessDesk'
  const sheet = book.addWorksheet('Annual report', { pageSetup: { paperSize: 9, orientation: 'portrait', fitToPage: true, fitToWidth: 1, fitToHeight: 0 } })
  sheet.columns = [{ width: 54 }, { width: 20 }, { width: 20 }]
  const title = (value: string, size = 12) => {
    const row = sheet.addRow([value])
    sheet.mergeCells(row.number, 1, row.number, 3)
    row.font = { bold: true, size, color: { argb: `FF${ink(doc.accentColor)}` } }
    return row
  }
  const heading = (value: string) => {
    const row = title(value, 14)
    row.alignment = { vertical: 'middle' }
    sheet.addRow([])
  }
  title(doc.cover.kicker.toUpperCase(), 10)
  title(doc.companyName, 18)
  title(doc.title, 13)
  title(doc.periodLabel, 11)
  sheet.addRow([])
  if (doc.cover.summary) {
    const row = sheet.addRow([doc.cover.summary])
    sheet.mergeCells(row.number, 1, row.number, 3)
    row.alignment = { wrapText: true }
  }
  for (const fact of doc.cover.facts) {
    const row = sheet.addRow([fact.label, fact.value])
    row.font = { size: 10 }
  }
  sheet.addRow([])
  heading('Performance highlights')
  sheet.addRow(['Metric', 'This year', 'Prior year']).font = { bold: true }
  for (const highlight of doc.highlights) sheet.addRow([highlight.label, highlight.value, highlight.prior])
  for (const section of doc.sections) {
    heading(section.title)
    if ('subtitle' in section && section.subtitle) sheet.addRow([section.subtitle]).font = { italic: true, size: 10 }
    if (section.kind === 'narrative') {
      for (const paragraph of section.paragraphs) {
        const row = sheet.addRow([paragraph])
        sheet.mergeCells(row.number, 1, row.number, 3)
        row.alignment = { wrapText: true, vertical: 'top' }
      }
    } else if (section.kind === 'statement' || section.kind === 'cash-flow') {
      sheet.addRow(['', 'This year', 'Prior year']).font = { bold: true }
      for (const row of section.rows) {
        const line = sheet.addRow([`${row.style === 'heading' ? '' : '    '.repeat(Math.min(row.indent, 4))}${row.label}`, moneyText(row.current, doc.decimals), moneyText(row.prior, doc.decimals)])
        line.font = { bold: row.style === 'subtotal' || row.style === 'total' }
        line.getCell(2).alignment = { horizontal: 'right' }
        line.getCell(3).alignment = { horizontal: 'right' }
      }
      sheet.addRow([`All amounts in ${doc.currencyCode}.`]).font = { italic: true, size: 9 }
    } else if (section.kind === 'table') {
      sheet.addRow(section.columns.map((column) => column.label)).font = { bold: true }
      for (const row of section.rows) {
        const line = sheet.addRow(row.cells.map((cell) => cell.text))
        line.font = { bold: row.cells.some((cell) => cell.bold) }
        row.cells.forEach((cell, index) => {
          if (section.columns[index]?.align === 'right') line.getCell(index + 1).alignment = { horizontal: 'right' }
        })
      }
      if (section.footer) sheet.addRow([section.footer]).font = { italic: true, size: 9 }
    } else if (section.kind === 'notes') {
      for (const note of section.notes) {
        sheet.addRow([`${note.number}. ${note.title}`]).font = { bold: true }
        for (const paragraph of note.paragraphs) {
          const row = sheet.addRow([paragraph])
          sheet.mergeCells(row.number, 1, row.number, 3)
          row.alignment = { wrapText: true, vertical: 'top' }
        }
      }
    } else {
      for (const paragraph of section.paragraphs) {
        const row = sheet.addRow([paragraph])
        sheet.mergeCells(row.number, 1, row.number, 3)
        row.alignment = { wrapText: true }
      }
      for (const line of section.lines) sheet.addRow([line.label, line.value])
    }
  }
  sheet.headerFooter = { oddHeader: `&C${doc.companyName} — ${doc.title}`, oddFooter: `&L${doc.templateName} v${doc.templateVersion}&RPage &P of &N` }
  return new Blob([new Uint8Array(await book.xlsx.writeBuffer())], { type: 'application/vnd.openxmlformats-officedocument.spreadsheetml.sheet' })
}

/** A one-line summary used in the page header of the Annual Reports screen. */
export function annualReportSummary(doc: AnnualReportDocument): { label: string; value: string; kind: MetricKind }[] {
  return [
    { label: 'Revenue', value: formatMetric(doc.metrics.revenue.current, 'money', doc.decimals), kind: 'money' },
    { label: 'Profit for the year', value: formatMetric(doc.metrics.profitForYear.current, 'money', doc.decimals), kind: 'money' },
    { label: 'Total assets', value: formatMetric(doc.metrics.totalAssets.current, 'money', doc.decimals), kind: 'money' },
  ]
}
