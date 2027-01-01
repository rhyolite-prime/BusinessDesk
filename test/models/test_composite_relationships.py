"""No external dependencies: regeneration regression + checked-in model checks."""
import importlib.util
import re
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('repair', ROOT / 'scripts/fix_generated_composite_relationships.py')
repair = importlib.util.module_from_spec(spec)
spec.loader.exec_module(repair)


def fixture(folder):
    for model in sorted({r[0] for r in repair.RELATIONS}):
        h, cc = '', ''
        for cls, method, target, table, foreign in repair.RELATIONS:
            if cls != model:
                continue
            h += f'    {target} getTenant(const DbClientPtr &clientPtr) const;\n'
            h += f'    void getTenant(const DbClientPtr &clientPtr,\n        const std::function<void({target})> &rcb, const ExceptionCallback &ecb) const;\n'
            # Mimic generated per-column tenant helpers as well as real ID helpers.
            for name, field in [('getTenant', 'tenantId_'), (method, foreign)]:
                cc += f'''{target} {model}::{name}(const DbClientPtr &clientPtr) const {{
    static const std::string sql = "select * from {table} where id = $1";
    binder << *{field} << Mode::Blocking;
}}
void {model}::{name}(const DbClientPtr &clientPtr,
    const std::function<void({target})> &rcb, const ExceptionCallback &ecb) const
{{
    static const std::string sql = "select * from {table} where id = $1";
    *clientPtr << sql << *{field} >> rcb >> ecb;
}}
'''
        # Genuine tenant relationships, if a future generator adds them, must survive.
        h += '    Tenants getTenant(const DbClientPtr &clientPtr) const;\n'
        cc += f'''Tenants {model}::getTenant(const DbClientPtr &clientPtr) const {{
    static const std::string sql = "select * from tenants where id = $1";
}}
'''
        (folder / f'{model}.h').write_text(h)
        (folder / f'{model}.cc').write_text(cc)


class CompositeRelationshipTests(unittest.TestCase):
    def test_repair_both_sync_and_async_without_removing_real_tenant_relation(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            fixture(folder)
            self.assertEqual(
                repair.repair(folder),
                2 * len({r[0] for r in repair.RELATIONS}),
            )
            for model, method, target, table, field in repair.RELATIONS:
                h, cc = (folder / f'{model}.h').read_text(), (folder / f'{model}.cc').read_text()
                self.assertNotIn(f'{target} getTenant(', h)
                self.assertNotIn(f'{target} {model}::getTenant(', cc)
                self.assertIn('Tenants getTenant(', h)
                self.assertIn(f'Tenants {model}::getTenant(', cc)
                self.assertEqual(cc.count(f'from {table} where tenant_id = $1 and id = $2 and is_deleted = false'), 2)
                self.assertEqual(cc.count(f'if (!tenantId_ || !{field})'), 2)
                self.assertEqual(cc.count(f'<< *tenantId_ << *{field}'), 2)
                self.assertIn('ecb(UnexpectedRows("Relationship is not set"));\n        return;', cc)
            before = {p: p.read_bytes() for p in folder.iterdir()}
            self.assertEqual(repair.repair(folder), 0)
            self.assertEqual(before, {p: p.read_bytes() for p in folder.iterdir()})

    def test_orphaned_definitions_are_removed_with_clean_header_and_no_named_helpers(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            fixture(folder)
            header_path = folder / 'HrEmployeeBiodata.h'
            source_path = folder / 'HrEmployeeBiodata.cc'
            header = header_path.read_text()
            source = source_path.read_text()

            # Simulate a header that was already cleaned and a hand-synchronized
            # source with no named helpers, but with orphaned getTenant bodies.
            header = re.sub(
                r'^    (?:\w+) \w+\(.*?;\n',
                lambda match: match.group(0) if 'Tenants getTenant' in match.group(0) else '',
                header,
                flags=re.M | re.S,
            )
            employee_relations = [r for r in repair.RELATIONS if r[0] == 'HrEmployeeBiodata']
            for _, method, target, _, _ in employee_relations:
                pattern = rf'^(?:{target}|void) HrEmployeeBiodata::{method}\(.*?^}}\n\n?'
                source, count = re.subn(pattern, '', source, flags=re.M | re.S)
                self.assertEqual(count, 2)
            for _, _, _, table, _ in employee_relations:
                source = source.replace(f'select * from {table}', f'SELECT * FROM {table}')
            header_path.write_text(header)
            source_path.write_text(source)

            self.assertGreater(repair.repair(folder), 0)
            repaired_header = header_path.read_text()
            repaired_source = source_path.read_text()
            self.assertIn('Tenants getTenant(', repaired_header)
            self.assertIn('Tenants HrEmployeeBiodata::getTenant(', repaired_source)
            for _, _, target, _, _ in employee_relations:
                self.assertNotIn(f'{target} HrEmployeeBiodata::getTenant(', repaired_source)
                self.assertNotIn(f'std::function<void({target})>', repaired_source)
            before = {p: p.read_bytes() for p in folder.iterdir()}
            self.assertEqual(repair.repair(folder), 0)
            self.assertEqual(before, {p: p.read_bytes() for p in folder.iterdir()})

    def test_unknown_generator_output_fails_before_writing(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            fixture(folder)
            p = folder / 'GlPaymentVouchers.cc'
            p.write_text(p.read_text().replace('select * from core_suppliers', 'SELECT * FROM core_suppliers'))
            before = {p: p.read_bytes() for p in folder.iterdir()}
            with self.assertRaisesRegex(ValueError, 'unrecognized generated query'):
                repair.repair(folder)
            self.assertEqual(before, {p: p.read_bytes() for p in folder.iterdir()})

    def test_checked_in_models_are_already_repaired(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            checked_in = set()
            for model in sorted({r[0] for r in repair.RELATIONS}):
                names = [f'{model}.h', f'{model}.cc']
                if not all((ROOT / 'models' / name).is_file() for name in names):
                    # Models for tables added by a recent migration are checked
                    # in when the generator output is committed; the repair has
                    # to tolerate a repository that has not caught up yet.
                    continue
                for name in names:
                    (folder / name).write_bytes((ROOT / 'models' / name).read_bytes())
                checked_in.add(model)
            self.assertTrue(checked_in, 'no composite-FK model is checked in')
            self.assertEqual(repair.repair(folder), 0)
            for model, method, target, table, field in repair.RELATIONS:
                if model not in checked_in:
                    continue
                h = (folder / f'{model}.h').read_text()
                cc = (folder / f'{model}.cc').read_text()
                self.assertNotIn(f'{target} getTenant(', h)
                self.assertNotIn(f'{target} {model}::getTenant(', cc)
                if f'{model}::{method}(const DbClientPtr &clientPtr) const' not in cc:
                    # Hand-synchronized models may intentionally omit a
                    # navigation helper (the vouchers and imprests no longer
                    # generate one); only a repaired pair is asserted.
                    continue
                self.assertEqual(cc.count(f'from {table} where tenant_id = $1 and id = $2 and is_deleted = false'), 2)
                self.assertEqual(cc.count(f'if (!tenantId_ || !{field})'), 2)
                self.assertEqual(cc.count(f'<< *tenantId_ << *{field}'), 2)

    def test_models_with_several_composite_parents_collapse_to_one_get_tenant(self):
        """The configuration that failed to compile: one getTenant per parent."""
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            fixture(folder)
            repair.repair(folder)
            for model in (
                'PaySalaryIncrementHistory',
                'PayMonthlyResults',
                'PayFloatTransactions',
                'PayProcessRuns',
                'PayMonthlyLedger',
                'PayMonthlyResultsHist',
                'PayMonthlyLedgerHist',
            ):
                header = (folder / f'{model}.h').read_text()
                source = (folder / f'{model}.cc').read_text()
                # Only the genuine tenant relationship survives; the parent
                # helpers differed only by return type and could not compile.
                self.assertEqual(re.findall(r'^    (\w+) getTenant\(', header, re.M), ['Tenants'])
                self.assertEqual(len(re.findall(r'^    void getTenant\(', header, re.M)), 0)
                self.assertEqual(len(re.findall(r'^void ' + model + r'::getTenant\(', source, re.M)), 0)
                self.assertIn(f'Tenants {model}::getTenant(', source)
            # PayProcessRuns references itself through previous_run_id; the
            # genuine helper must survive its own type being a parent.
            source = (folder / 'PayProcessRuns.cc').read_text()
            self.assertNotIn('PayProcessRuns PayProcessRuns::getTenant(', source)
            self.assertIn('from pay_process_runs where tenant_id = $1 and id = $2', source)

    def test_a_renamed_helper_is_still_made_tenant_scoped(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder / 'PayProcessRuns.h').write_text(
                '    PayProcessSchedules getSchedule(const drogon::orm::DbClientPtr &clientPtr) const;\n'
                '    void getSchedule(const drogon::orm::DbClientPtr &clientPtr,\n'
                '        const std::function<void(PayProcessSchedules)> &rcb, const ExceptionCallback &ecb) const;\n'
                '    Tenants getTenant(const drogon::orm::DbClientPtr &clientPtr) const;\n'
            )
            (folder / 'PayProcessRuns.cc').write_text(
                'PayProcessSchedules PayProcessRuns::getRunSchedule(const DbClientPtr &clientPtr) const {\n'
                '    static const std::string sql = "select * from pay_process_schedules where id = $1";\n'
                '    binder << *scheduleId_ << Mode::Blocking;\n'
                '}\n'
                'void PayProcessRuns::getRunSchedule(const DbClientPtr &clientPtr,\n'
                '    const std::function<void(PayProcessSchedules)> &rcb, const ExceptionCallback &ecb) const\n'
                '{\n'
                '    static const std::string sql = "select * from pay_process_schedules where id = $1";\n'
                '    *clientPtr << sql << *scheduleId_ >> rcb >> ecb;\n'
                '}\n'
            )
            self.assertEqual(repair.repair(folder), 1)
            source = (folder / 'PayProcessRuns.cc').read_text()
            self.assertEqual(
                source.count('from pay_process_schedules where tenant_id = $1 and id = $2 and is_deleted = false'),
                2,
            )
            self.assertEqual(source.count('if (!tenantId_ || !scheduleId_)'), 2)
            self.assertEqual(source.count('<< *tenantId_ << *scheduleId_'), 2)
            self.assertEqual(repair.repair(folder), 0)

    def test_employee_status_column_getter_and_relationship_overload_coexist(self):
        header = (ROOT / 'models/HrEmployeeBiodata.h').read_text()
        source = (ROOT / 'models/HrEmployeeBiodata.cc').read_text()
        self.assertIn(
            'const std::shared_ptr<std::string> &getStatus() const noexcept;',
            header,
        )
        self.assertIn(
            'PayEmployeeStatuses getStatus(const drogon::orm::DbClientPtr &clientPtr) const;',
            header,
        )
        self.assertIn(
            'const std::shared_ptr<std::string> &HrEmployeeBiodata::getStatus() const noexcept',
            source,
        )
        self.assertIn(
            'PayEmployeeStatuses HrEmployeeBiodata::getStatus(const DbClientPtr &clientPtr) const',
            source,
        )

    def test_schema_preserves_single_primary_key_and_composite_foreign_keys(self):
        initial = (ROOT / 'database/migrations/001_create_ledger_schema.sql').read_text()
        table = initial.split('CREATE TABLE gl_payment_vouchers (', 1)[1].split('\n);', 1)[0]
        self.assertIn('id uuid PRIMARY KEY DEFAULT gen_random_uuid()', table)
        supplier = (ROOT / 'database/migrations/016_suppliers.sql').read_text()
        employee = (ROOT / 'database/migrations/019_employee_biodata.sql').read_text()
        self.assertIn('FOREIGN KEY(tenant_id,supplier_id) REFERENCES core_suppliers(tenant_id,id)', supplier)
        self.assertIn('FOREIGN KEY(tenant_id,employee_id) REFERENCES hr_employee_biodata(tenant_id,id)', employee)
        setup = (ROOT / 'database/migrations/063_employee_biodata_payroll_setup.sql').read_text()
        for column, table in (
            ('department_id', 'core_departments'),
            ('category_id', 'pay_employee_categories'),
            ('salary_grade_id', 'pay_salary_grades'),
            ('salary_notch_id', 'pay_salary_notches'),
            ('rank_id', 'pay_employee_ranks'),
            ('status', 'pay_employee_statuses'),
        ):
            self.assertRegex(
                setup,
                rf'FOREIGN KEY \(tenant_id, {column}\)\s+'
                rf'REFERENCES {table} \(tenant_id, id\)',
            )
        increments = (ROOT / 'database/migrations/066_payroll_salary_increments.sql').read_text()
        for column, target in (
            ('batch_id', 'pay_salary_increment_batches'),
            ('employee_id', 'hr_employee_biodata'),
            ('salary_info_id', 'pay_employee_salary_info'),
        ):
            self.assertRegex(
                increments,
                rf'FOREIGN KEY \(tenant_id, {column}\)\s+'
                rf'REFERENCES {target} \(tenant_id, id\)',
            )
        run_time = (ROOT / 'database/migrations/067_payroll_processing_float_scheduling.sql').read_text()
        for source_table, column, target in (
            ('pay_process_runs', 'previous_run_id', 'pay_process_runs'),
            ('pay_process_runs', 'schedule_id', 'pay_process_schedules'),
            ('pay_process_schedules', 'last_run_id', 'pay_process_runs'),
            ('pay_monthly_results', 'employee_id', 'hr_employee_biodata'),
            ('pay_monthly_results', 'process_run_id', 'pay_process_runs'),
            ('pay_monthly_results', 'float_transaction_id', 'pay_float_transactions'),
            ('pay_float_transactions', 'float_account_id', 'pay_float_accounts'),
            ('pay_float_transactions', 'process_run_id', 'pay_process_runs'),
        ):
            self.assertRegex(
                run_time,
                rf'FOREIGN KEY \(tenant_id, {column}\)\s+'
                rf'REFERENCES {target} \(tenant_id, id\)',
            )
        monthly_ledger = (ROOT / 'database/migrations/068_payroll_monthly_ledger.sql').read_text()
        for source_table in ('pay_monthly_ledger', 'pay_monthly_results_hist', 'pay_monthly_ledger_hist'):
            table_sql = monthly_ledger.split(f'CREATE TABLE {source_table} (', 1)[1].split('\n);', 1)[0]
            for column, target in (
                ('employee_id', 'hr_employee_biodata'),
                ('process_run_id', 'pay_process_runs'),
            ):
                self.assertRegex(
                    table_sql,
                    rf'FOREIGN KEY \(tenant_id, {column}\)\s+'
                    rf'REFERENCES {target} \(tenant_id, id\)',
                )


if __name__ == '__main__':
    unittest.main()
