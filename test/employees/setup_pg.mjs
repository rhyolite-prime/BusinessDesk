import {createRequire} from 'node:module'
import {readFileSync} from 'node:fs'
import assert from 'node:assert/strict'
const require=createRequire((process.env.EMPLOYEE_TEST_DEPS||'/tmp/employee-tools')+'/package.json'),{Client}=require('pg')
const db=new Client({connectionString:process.env.EMPLOYEE_TEST_DATABASE_URL});await db.connect()
const tenant='c6988bed-87d6-4058-ab95-5a833c27d513'
const other='10000000-0000-4000-8000-000000000002'
const unit='30000000-0000-4000-8000-000000000001'
const otherUnit='30000000-0000-4000-8000-000000000002'
const secondUnit='30000000-0000-4000-8000-000000000003'
try {
 await db.query(`DROP SCHEMA IF EXISTS employees_test CASCADE;CREATE SCHEMA employees_test;SET search_path TO employees_test;
 CREATE TABLE tenants(id uuid PRIMARY KEY,tenancy_name text NOT NULL,name text NOT NULL,require_two_factor_auth boolean NOT NULL DEFAULT false,is_deleted boolean NOT NULL DEFAULT false,is_active boolean NOT NULL DEFAULT true);
 CREATE TABLE users(id uuid PRIMARY KEY,tenant_id uuid REFERENCES tenants(id),is_tenant_admin_user boolean NOT NULL DEFAULT false,is_host_admin_user boolean NOT NULL DEFAULT false,is_deleted boolean NOT NULL DEFAULT false,is_active boolean NOT NULL DEFAULT true,is_locked_out boolean NOT NULL DEFAULT false,created_at timestamptz NOT NULL DEFAULT now());
 CREATE TABLE gl_payment_vouchers(id uuid PRIMARY KEY,tenant_id uuid REFERENCES tenants(id),employee_id uuid,is_deleted boolean NOT NULL DEFAULT false);
 CREATE TABLE gl_imprests(id uuid PRIMARY KEY,tenant_id uuid REFERENCES tenants(id),employee_id uuid,is_deleted boolean NOT NULL DEFAULT false);
 CREATE TABLE core_tenant_reset_registry(table_name text PRIMARY KEY,module text NOT NULL);`)
 for(const suffix of ['.sql','.down.sql','.sql'])await db.query(readFileSync(new URL('../../database/migrations/019_employee_biodata'+suffix,import.meta.url),'utf8'))
 const seed=readFileSync(new URL('../../database/seeds/002_employee_biodata_demo.sql',import.meta.url),'utf8')
 await assert.rejects(db.query(seed));await db.query('ROLLBACK')
 await db.query(`INSERT INTO tenants(id,tenancy_name,name) VALUES('${tenant}','acme','Acme'),('${other}','other','Other');
 INSERT INTO users(id,tenant_id,is_tenant_admin_user) VALUES('20000000-0000-4000-8000-000000000001','${tenant}',true),('20000000-0000-4000-8000-000000000002','${other}',true),('20000000-0000-4000-8000-000000000003','${tenant}',false);
 CREATE TABLE core_accounting_units(id uuid PRIMARY KEY,tenant_id uuid NOT NULL,code text NOT NULL DEFAULT '',name text NOT NULL DEFAULT '',is_active boolean NOT NULL DEFAULT true,is_deleted boolean NOT NULL DEFAULT false,created_at timestamptz NOT NULL DEFAULT now(),UNIQUE(tenant_id,id));
 CREATE TABLE core_system_numbers(
  id uuid PRIMARY KEY DEFAULT gen_random_uuid(),tenant_id uuid REFERENCES tenants(id),source_template_id uuid REFERENCES core_system_numbers(id),module_id integer NOT NULL,item_name varchar(100) NOT NULL,key varchar(100) NOT NULL,prefix varchar(100) NOT NULL DEFAULT '',suffix varchar(100) NOT NULL DEFAULT '',format_pattern varchar(50) NOT NULL DEFAULT '{PREFIX}{NO}{SUFFIX}',padding integer NOT NULL DEFAULT 0,last_no integer NOT NULL DEFAULT 0,created_by_user_id uuid NOT NULL REFERENCES users(id),last_modified_at timestamptz,last_modified_by_user_id uuid REFERENCES users(id),is_deleted boolean NOT NULL DEFAULT false,deleted_at timestamptz,deleted_by_user_id uuid REFERENCES users(id));
 CREATE UNIQUE INDEX uq_system_numbers_host_key ON core_system_numbers(module_id,lower(key)) WHERE tenant_id IS NULL AND is_deleted=false;
 CREATE UNIQUE INDEX uq_system_numbers_tenant_key ON core_system_numbers(tenant_id,module_id,lower(key)) WHERE tenant_id IS NOT NULL AND is_deleted=false;
 CREATE UNIQUE INDEX uq_system_numbers_copy ON core_system_numbers(tenant_id,source_template_id) WHERE tenant_id IS NOT NULL;
 CREATE TABLE core_unit_system_counters(id uuid PRIMARY KEY DEFAULT gen_random_uuid(),tenant_id uuid NOT NULL,accounting_unit_id uuid NOT NULL,system_number_id uuid NOT NULL,last_no integer NOT NULL DEFAULT 0,created_at timestamptz NOT NULL DEFAULT now(),created_by uuid,updated_at timestamptz NOT NULL DEFAULT now(),updated_by uuid,UNIQUE(tenant_id,accounting_unit_id,system_number_id));
 CREATE TABLE core_departments(id uuid PRIMARY KEY DEFAULT gen_random_uuid(),tenant_id uuid NOT NULL,accounting_unit_id uuid NOT NULL,parent_id uuid,name varchar(160) NOT NULL,allowed_user_ids jsonb NOT NULL DEFAULT '[]',created_by_user_id uuid NOT NULL,is_deleted boolean NOT NULL DEFAULT false,UNIQUE(tenant_id,id));
 CREATE UNIQUE INDEX uq_departments_live_name ON core_departments(tenant_id,accounting_unit_id,lower(name)) WHERE is_deleted=false;
 CREATE TABLE pay_employee_categories(id uuid PRIMARY KEY DEFAULT gen_random_uuid(),tenant_id uuid NOT NULL,accounting_unit_id uuid NOT NULL,name varchar(160) NOT NULL,is_deleted boolean NOT NULL DEFAULT false,UNIQUE(tenant_id,id));
 CREATE UNIQUE INDEX uq_categories_live_name ON pay_employee_categories(tenant_id,accounting_unit_id,lower(name)) WHERE is_deleted=false;
 CREATE TABLE pay_employee_ranks(id uuid PRIMARY KEY DEFAULT gen_random_uuid(),tenant_id uuid NOT NULL,accounting_unit_id uuid NOT NULL,name varchar(160) NOT NULL,is_deleted boolean NOT NULL DEFAULT false,UNIQUE(tenant_id,id));
 CREATE UNIQUE INDEX uq_ranks_live_name ON pay_employee_ranks(tenant_id,accounting_unit_id,lower(name)) WHERE is_deleted=false;
 CREATE TABLE pay_employee_statuses(id uuid PRIMARY KEY DEFAULT gen_random_uuid(),tenant_id uuid NOT NULL,accounting_unit_id uuid NOT NULL,name varchar(160) NOT NULL,is_default boolean NOT NULL DEFAULT false,is_deleted boolean NOT NULL DEFAULT false,UNIQUE(tenant_id,id));
 CREATE UNIQUE INDEX uq_statuses_live_name ON pay_employee_statuses(tenant_id,accounting_unit_id,lower(name)) WHERE is_deleted=false;
 CREATE TABLE pay_salary_grades(id uuid PRIMARY KEY DEFAULT gen_random_uuid(),tenant_id uuid NOT NULL,accounting_unit_id uuid NOT NULL,name varchar(160) NOT NULL,is_deleted boolean NOT NULL DEFAULT false,UNIQUE(tenant_id,id),UNIQUE(tenant_id,accounting_unit_id,id));
 CREATE UNIQUE INDEX uq_grades_live_name ON pay_salary_grades(tenant_id,accounting_unit_id,lower(name)) WHERE is_deleted=false;
 CREATE TABLE pay_salary_notches(id uuid PRIMARY KEY DEFAULT gen_random_uuid(),tenant_id uuid NOT NULL,accounting_unit_id uuid NOT NULL,salary_grade_id uuid NOT NULL,notch varchar(80) NOT NULL,salary numeric(18,4) NOT NULL DEFAULT 0,is_deleted boolean NOT NULL DEFAULT false,UNIQUE(tenant_id,id));
 CREATE UNIQUE INDEX uq_notches_live_name ON pay_salary_notches(tenant_id,accounting_unit_id,salary_grade_id,lower(notch)) WHERE is_deleted=false;
 CREATE TABLE user_accounting_units(tenant_id uuid NOT NULL,accounting_unit_id uuid NOT NULL,user_id uuid NOT NULL);
 ALTER TABLE hr_employee_biodata ADD COLUMN accounting_unit_id uuid;
 INSERT INTO core_accounting_units(id,tenant_id,code,name) VALUES('${unit}','${tenant}','MAIN','Main'),('${secondUnit}','${tenant}','SECOND','Second'),('${otherUnit}','${other}','OTHER','Other');
 ALTER TABLE hr_employee_biodata ALTER COLUMN accounting_unit_id SET NOT NULL;
 DROP INDEX IF EXISTS uq_employee_identifier;
 CREATE UNIQUE INDEX uq_employee_identifier ON hr_employee_biodata(tenant_id,accounting_unit_id,lower(btrim(employee_identifier)));`)
 // Pre-existing administrator configuration must survive both directions of
 // the migration; only tenant copies inserted by 063 are owned by its rollback.
 await db.query(`INSERT INTO core_system_numbers
  (id,tenant_id,source_template_id,module_id,item_name,key,prefix,suffix,format_pattern,padding,last_no,created_by_user_id)
  VALUES('90000000-0000-4000-8000-000000000001',NULL,NULL,9,'Employee ID','employee-id','PRE-','','{PREFIX}{NO}{SUFFIX}',0,0,'20000000-0000-4000-8000-000000000001'),
  ('90000000-0000-4000-8000-000000000002','${tenant}','90000000-0000-4000-8000-000000000001',9,'Employee ID','employee-id','TEN-','','{PREFIX}{NO}{SUFFIX}',0,0,'20000000-0000-4000-8000-000000000001')`)
 await db.query(`INSERT INTO core_unit_system_counters
  (tenant_id,accounting_unit_id,system_number_id,last_no) VALUES
  ('${tenant}','${unit}','90000000-0000-4000-8000-000000000001',41),
  ('${tenant}','${unit}','90000000-0000-4000-8000-000000000002',42),
  ('${other}','${otherUnit}','90000000-0000-4000-8000-000000000001',43)`)
 // An archived copy of the same host template must be revived, not hidden by
 // the tenant/source uniqueness index. Its custom format and counter survive.
 await db.query(`INSERT INTO core_system_numbers
  (id,tenant_id,source_template_id,module_id,item_name,key,prefix,suffix,format_pattern,padding,last_no,created_by_user_id,is_deleted,deleted_at,deleted_by_user_id,last_modified_at,last_modified_by_user_id)
  VALUES('90000000-0000-4000-8000-000000000003','${other}','90000000-0000-4000-8000-000000000001',9,'Employee ID','employee-id','ARCH-','','{PREFIX}{NO}{SUFFIX}',0,7,'20000000-0000-4000-8000-000000000002',true,'2026-01-01T00:00:00Z','20000000-0000-4000-8000-000000000002','2026-01-02T00:00:00Z','20000000-0000-4000-8000-000000000002')`)
 await db.query(`INSERT INTO core_unit_system_counters
  (tenant_id,accounting_unit_id,system_number_id,last_no) VALUES
  ('${other}','${otherUnit}','90000000-0000-4000-8000-000000000003',44)`)
 // A legacy row proves that its integer status is archived, nulled, and restored
 // by the down migration before the forward migration is applied again.
 await db.query(`INSERT INTO hr_employee_biodata(id,tenant_id,accounting_unit_id,employee_identifier,first_name,last_name,status,date_appointed,date_of_birth) VALUES('e0190000-0000-4000-8000-000000000099','${tenant}','${unit}','LEGACY-1','Legacy','Employee',7,'2024-01-01','1990-01-01')`)
 const forward=readFileSync(new URL('../../database/migrations/063_employee_biodata_payroll_setup.sql',import.meta.url),'utf8')
 const backward=readFileSync(new URL('../../database/migrations/063_employee_biodata_payroll_setup.down.sql',import.meta.url),'utf8')
 const optionalForward=readFileSync(new URL('../../database/migrations/064_employee_biodata_optional_classifications.sql',import.meta.url),'utf8')
 const optionalBackward=readFileSync(new URL('../../database/migrations/064_employee_biodata_optional_classifications.down.sql',import.meta.url),'utf8')
 const checkCounter=async(systemNumberId,tenantId,unitId,expected)=>assert.equal((await db.query('SELECT last_no FROM core_unit_system_counters WHERE system_number_id=$1 AND tenant_id=$2 AND accounting_unit_id=$3',[systemNumberId,tenantId,unitId])).rows[0].last_no,expected)
 const checkPreservedCounters=async()=>{
  await checkCounter('90000000-0000-4000-8000-000000000001',tenant,unit,41)
  await checkCounter('90000000-0000-4000-8000-000000000002',tenant,unit,42)
  await checkCounter('90000000-0000-4000-8000-000000000001',other,otherUnit,43)
  await checkCounter('90000000-0000-4000-8000-000000000003',other,otherUnit,44)
 }
 const numberingRow=async()=> (await db.query("SELECT is_deleted,prefix,last_no,deleted_at::text,last_modified_at::text FROM core_system_numbers WHERE id='90000000-0000-4000-8000-000000000003'")).rows[0]
 const checkRevived=async()=>{
  const row=await numberingRow()
  assert.equal(row.is_deleted,false)
  assert.equal(row.prefix,'ARCH-')
  assert.equal(row.last_no,7)
 }
 const checkArchived=async()=>{
  const row=await numberingRow()
  assert.equal(row.is_deleted,true)
  assert.ok(row.deleted_at.startsWith('2026-01-01'))
  assert.ok(row.last_modified_at.startsWith('2026-01-02'))
 }
 await db.query(forward)
 await db.query(optionalForward)
 await checkPreservedCounters()
 assert.equal((await db.query("SELECT prefix FROM core_system_numbers WHERE id='90000000-0000-4000-8000-000000000002'")).rows[0].prefix,'TEN-')
 await checkRevived()
 let row=(await db.query('SELECT status FROM hr_employee_biodata WHERE id=$1',['e0190000-0000-4000-8000-000000000099'])).rows[0]
 assert.equal(row.status,null)
 assert.equal((await db.query('SELECT legacy_status FROM hr_employee_status_archive WHERE employee_id=$1',['e0190000-0000-4000-8000-000000000099'])).rows[0].legacy_status,7)
 await db.query(optionalBackward)
 await db.query(backward)
 await checkPreservedCounters()
 assert.equal((await db.query("SELECT count(*)::int n FROM core_system_numbers WHERE id IN ('90000000-0000-4000-8000-000000000001','90000000-0000-4000-8000-000000000002')")).rows[0].n,2)
 await checkArchived()
 row=(await db.query('SELECT status FROM hr_employee_biodata WHERE id=$1',['e0190000-0000-4000-8000-000000000099'])).rows[0]
 assert.equal(row.status,7)
 await db.query(forward)
 await db.query(optionalForward)
 await checkPreservedCounters()
 await checkRevived()
 assert.equal((await db.query('SELECT legacy_status FROM hr_employee_status_archive WHERE employee_id=$1',['e0190000-0000-4000-8000-000000000099'])).rows[0].legacy_status,7)
 await db.query('DELETE FROM hr_employee_status_archive;DELETE FROM hr_employee_biodata;')
 await db.query(seed);await db.query(seed)
 assert.equal((await db.query('SELECT count(*)::int n FROM hr_employee_biodata')).rows[0].n,5)
 assert.equal((await db.query("SELECT count(*)::int n FROM hr_employee_biodata WHERE tenant_id=$1 AND status IS NULL AND department_id IS NOT NULL AND category_id IS NOT NULL AND salary_grade_id IS NOT NULL AND salary_notch_id IS NOT NULL AND rank_id IS NOT NULL",[tenant])).rows[0].n,5)
 const columns=await db.query("SELECT column_name FROM information_schema.columns WHERE table_schema='employees_test' AND table_name='hr_employee_biodata'")
 for(const name of ['tax_identification_no','national_identification_no','national_health_insurance_no','driver_license_no','driver_license_issue_date','driver_license_expiry_date','identity_type','identity_no'])assert.ok(!columns.rows.some(r=>r.column_name===name),name)
 assert.ok((await db.query("SELECT 1 FROM core_system_numbers WHERE tenant_id=$1 AND module_id=9 AND key='employee-id'",[tenant])).rowCount===1)
 await db.query('UPDATE users SET is_active=false WHERE tenant_id=$1',[tenant])
 await assert.rejects(db.query(seed),/active tenant user/)
 await db.query('ROLLBACK')
 await db.query('UPDATE users SET is_active=true WHERE tenant_id=$1',[tenant])
 assert.equal((await db.query('SELECT count(*)::int n FROM hr_employee_biodata')).rows[0].n,5)
 console.log('Migrations 063/064 up/down/up, legacy status archive, seed guards, and idempotent five-record seed passed')
}finally{await db.end()}
