-- Optional synthetic fixtures ONLY for the explicitly requested existing tenant.
-- No real identity/health data, passwords or users are created. Reruns preserve edits.
-- Apply after migration 063. New demo employees intentionally have no payroll
-- status yet; assign one from the tenant's payroll-setup status catalog.
BEGIN;
DO $$ BEGIN
 IF NOT EXISTS(SELECT 1 FROM tenants WHERE id='c6988bed-87d6-4058-ab95-5a833c27d513' AND is_deleted=false AND is_active=true) THEN
  RAISE EXCEPTION 'Create/activate the requested tenant before seeding employee fixtures';
 END IF;
 IF NOT EXISTS(SELECT 1 FROM core_accounting_units WHERE tenant_id='c6988bed-87d6-4058-ab95-5a833c27d513' AND is_deleted=false AND is_active=true) THEN
  RAISE EXCEPTION 'Create an active accounting unit before seeding employee fixtures';
 END IF;
 IF NOT EXISTS(SELECT 1 FROM users WHERE tenant_id='c6988bed-87d6-4058-ab95-5a833c27d513' AND is_deleted=false AND is_active=true) THEN
  RAISE EXCEPTION 'An active tenant user is required for the department audit field';
 END IF;
END $$;

INSERT INTO core_departments (tenant_id,accounting_unit_id,name,created_by_user_id)
SELECT 'c6988bed-87d6-4058-ab95-5a833c27d513',u.id,'Finance',
       (SELECT id FROM users WHERE tenant_id=u.tenant_id AND is_deleted=false AND is_active=true ORDER BY is_tenant_admin_user DESC,created_at,id LIMIT 1)
FROM core_accounting_units u
WHERE u.tenant_id='c6988bed-87d6-4058-ab95-5a833c27d513' AND u.is_deleted=false AND u.is_active=true
ORDER BY u.created_at,u.id LIMIT 1
ON CONFLICT DO NOTHING;
INSERT INTO pay_employee_categories (tenant_id,accounting_unit_id,name)
SELECT 'c6988bed-87d6-4058-ab95-5a833c27d513',u.id,'Permanent'
FROM core_accounting_units u
WHERE u.tenant_id='c6988bed-87d6-4058-ab95-5a833c27d513' AND u.is_deleted=false AND u.is_active=true
ORDER BY u.created_at,u.id LIMIT 1
ON CONFLICT DO NOTHING;
INSERT INTO pay_employee_ranks (tenant_id,accounting_unit_id,name)
SELECT 'c6988bed-87d6-4058-ab95-5a833c27d513',u.id,'Staff'
FROM core_accounting_units u
WHERE u.tenant_id='c6988bed-87d6-4058-ab95-5a833c27d513' AND u.is_deleted=false AND u.is_active=true
ORDER BY u.created_at,u.id LIMIT 1
ON CONFLICT DO NOTHING;
INSERT INTO pay_salary_grades (tenant_id,accounting_unit_id,name)
SELECT 'c6988bed-87d6-4058-ab95-5a833c27d513',u.id,'General'
FROM core_accounting_units u
WHERE u.tenant_id='c6988bed-87d6-4058-ab95-5a833c27d513' AND u.is_deleted=false AND u.is_active=true
ORDER BY u.created_at,u.id LIMIT 1
ON CONFLICT DO NOTHING;
INSERT INTO pay_salary_notches (tenant_id,accounting_unit_id,salary_grade_id,notch,salary)
SELECT 'c6988bed-87d6-4058-ab95-5a833c27d513',u.id,g.id,'Step 1',0
FROM core_accounting_units u
JOIN pay_salary_grades g ON g.tenant_id=u.tenant_id AND g.accounting_unit_id=u.id AND g.name='General' AND g.is_deleted=false
WHERE u.tenant_id='c6988bed-87d6-4058-ab95-5a833c27d513' AND u.is_deleted=false AND u.is_active=true
ORDER BY u.created_at,u.id LIMIT 1
ON CONFLICT DO NOTHING;

INSERT INTO hr_employee_biodata
 (id,tenant_id,accounting_unit_id,employee_identifier,first_name,other_name,last_name,title,gender,status,
  department_id,department_name,category_id,category_name,date_appointed,
  salary_grade_id,salary_grade_name,salary_notch_id,salary_notch_name,rank_id,rank_name,
  date_of_birth,nationality,city_or_location,company_email,languages,interests,leave_days_entitled)
SELECT
 v.id,'c6988bed-87d6-4058-ab95-5a833c27d513',u.id,v.employee_identifier,v.first_name,'',v.last_name,v.title,v.gender,NULL::uuid,
 d.id,'Finance',c.id,'Permanent',v.date_appointed,
 g.id,'General',n.id,'Step 1',r.id,'Staff',v.date_of_birth,'Ghanaian',v.city,'', '["English","Twi"]','["Reading"]',24
FROM (VALUES
 ('e0190000-0000-4000-8000-000000000001'::uuid,'DEMO-EMP-001','Ama','Mensah','Ms','Female','2024-01-15'::date,'1992-03-12'::date,'Accra'),
 ('e0190000-0000-4000-8000-000000000002'::uuid,'DEMO-EMP-002','Kojo','Owusu','Mr','Male','2023-06-01'::date,'1989-07-22'::date,'Accra'),
 ('e0190000-0000-4000-8000-000000000003'::uuid,'DEMO-EMP-003','Abena','Boateng','Ms','Female','2024-04-08'::date,'1994-11-04'::date,'Tema'),
 ('e0190000-0000-4000-8000-000000000004'::uuid,'DEMO-EMP-004','Kofi','Asare','Mr','Male','2025-02-03'::date,'1996-05-18'::date,'Accra'),
 ('e0190000-0000-4000-8000-000000000005'::uuid,'DEMO-EMP-005','Akosua','Adjei','Ms','Female','2024-09-02'::date,'1991-09-30'::date,'Accra')
) AS v(id,employee_identifier,first_name,last_name,title,gender,date_appointed,date_of_birth,city)
JOIN core_accounting_units u ON u.tenant_id='c6988bed-87d6-4058-ab95-5a833c27d513' AND u.is_deleted=false AND u.is_active=true
JOIN core_departments d ON d.tenant_id=u.tenant_id AND d.accounting_unit_id=u.id AND d.name='Finance' AND d.is_deleted=false
JOIN pay_employee_categories c ON c.tenant_id=u.tenant_id AND c.accounting_unit_id=u.id AND c.name='Permanent' AND c.is_deleted=false
JOIN pay_salary_grades g ON g.tenant_id=u.tenant_id AND g.accounting_unit_id=u.id AND g.name='General' AND g.is_deleted=false
JOIN pay_salary_notches n ON n.tenant_id=u.tenant_id AND n.accounting_unit_id=u.id AND n.salary_grade_id=g.id AND n.notch='Step 1' AND n.is_deleted=false
JOIN pay_employee_ranks r ON r.tenant_id=u.tenant_id AND r.accounting_unit_id=u.id AND r.name='Staff' AND r.is_deleted=false
ORDER BY u.created_at,u.id,v.id LIMIT 5
ON CONFLICT DO NOTHING;
COMMIT;
