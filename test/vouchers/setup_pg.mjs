import '../suppliers/setup_pg.mjs'
import { createRequire } from 'node:module'
import { readFileSync } from 'node:fs'
const require = createRequire((process.env.SUPPLIERS_PG_DEPS || '/tmp/supplier-tools') + '/package.json')
const { Client } = require('pg'), db = new Client({ connectionString: process.env.SUPPLIERS_TEST_DATABASE_URL })
await db.connect()
try {
  await db.query('SET search_path TO suppliers_test')
  // The shared supplier fixture uses a minimal users table. Migration 043
  // orders administrators by this production column when seeding numbers.
  await db.query('ALTER TABLE users ADD COLUMN created_at timestamptz NOT NULL DEFAULT now()')
  for (const suffix of ['.sql', '.down.sql', '.sql']) await db.query(readFileSync(new URL('../../database/migrations/017_supplier_voucher_posting' + suffix, import.meta.url), 'utf8'))
  await db.query(readFileSync(new URL('../../database/migrations/019_employee_biodata.sql', import.meta.url), 'utf8'))
  for (const suffix of ['.sql', '.down.sql', '.sql']) await db.query(readFileSync(new URL('../../database/migrations/020_customer_receipts' + suffix, import.meta.url), 'utf8'))
  await db.query(readFileSync(new URL('../../database/migrations/021_customer_legacy_fields.sql', import.meta.url), 'utf8'))
  for (const suffix of ['.sql', '.down.sql', '.sql']) await db.query(readFileSync(new URL('../../database/migrations/022_customer_groups' + suffix, import.meta.url), 'utf8'))
  for (const suffix of ['.sql', '.down.sql', '.sql']) await db.query(readFileSync(new URL('../../database/migrations/023_drop_customer_supplier_rates' + suffix, import.meta.url), 'utf8'))
  for (const suffix of ['.sql', '.down.sql', '.sql']) await db.query(readFileSync(new URL('../../database/migrations/043_customer_receipt_system_number' + suffix, import.meta.url), 'utf8'))
  for (const suffix of ['.sql', '.down.sql', '.sql']) await db.query(readFileSync(new URL('../../database/migrations/044_voucher_source_voucher_id' + suffix, import.meta.url), 'utf8'))
  for (const suffix of ['.sql', '.down.sql', '.sql']) await db.query(readFileSync(new URL('../../database/migrations/055_voucher_withholding_tax_type' + suffix, import.meta.url), 'utf8'))
} finally { await db.end() }
