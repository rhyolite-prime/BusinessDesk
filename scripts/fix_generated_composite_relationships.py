#!/usr/bin/env python3
"""Repair Drogon per-column helpers for known tenant-scoped composite FKs.

Run after `drogon_ctl create model models`. No schema/constraint changes.
Unknown generated SQL fails explicitly rather than silently rewriting it.
"""
import argparse
import re
from pathlib import Path

# (model, relationship method, target model, target table, local member)
# Drogon's PostgreSQL FK autodetection emits one helper for every column in a
# composite FK.  The tenant_id helper is bogus; the related-ID helper must use
# both parts of the composite key.  Keep the method names here in sync with the
# checked-in models and the regeneration regression fixtures; the shape-based
# pass below still repairs a helper whose generated name differs, because the
# parent table and the bound member are read from the generated body.
RELATIONS = (
    ('GlPaymentVouchers', 'getSupplier', 'CoreSuppliers', 'core_suppliers', 'supplierId_'),
    ('GlPaymentVouchers', 'getEmployee', 'HrEmployeeBiodata', 'hr_employee_biodata', 'employeeId_'),
    ('GlImprests', 'getEmployee', 'HrEmployeeBiodata', 'hr_employee_biodata', 'employeeId_'),
    ('HrEmployeeBiodata', 'getDepartment', 'CoreDepartments', 'core_departments', 'departmentId_'),
    ('HrEmployeeBiodata', 'getCategory', 'PayEmployeeCategories', 'pay_employee_categories', 'categoryId_'),
    ('HrEmployeeBiodata', 'getSalaryGrade', 'PaySalaryGrades', 'pay_salary_grades', 'salaryGradeId_'),
    ('HrEmployeeBiodata', 'getSalaryNotch', 'PaySalaryNotches', 'pay_salary_notches', 'salaryNotchId_'),
    ('HrEmployeeBiodata', 'getRank', 'PayEmployeeRanks', 'pay_employee_ranks', 'rankId_'),
    ('HrEmployeeBiodata', 'getStatus', 'PayEmployeeStatuses', 'pay_employee_statuses', 'status_'),
    # Salary increment history (migration 066).
    ('PaySalaryIncrementHistory', 'getEmployee', 'HrEmployeeBiodata', 'hr_employee_biodata', 'employeeId_'),
    ('PaySalaryIncrementHistory', 'getSalaryInfo', 'PayEmployeeSalaryInfo', 'pay_employee_salary_info', 'salaryInfoId_'),
    ('PaySalaryIncrementHistory', 'getBatch', 'PaySalaryIncrementBatches', 'pay_salary_increment_batches', 'batchId_'),
    # Payroll run-time tables (migration 067).  pay_process_runs references
    # itself through previous_run_id, so its own type is also a composite parent.
    ('PayProcessRuns', 'getSchedule', 'PayProcessSchedules', 'pay_process_schedules', 'scheduleId_'),
    ('PayProcessRuns', 'getPreviousRun', 'PayProcessRuns', 'pay_process_runs', 'previousRunId_'),
    ('PayProcessSchedules', 'getLastRun', 'PayProcessRuns', 'pay_process_runs', 'lastRunId_'),
    ('PayMonthlyResults', 'getEmployee', 'HrEmployeeBiodata', 'hr_employee_biodata', 'employeeId_'),
    ('PayMonthlyResults', 'getProcessRun', 'PayProcessRuns', 'pay_process_runs', 'processRunId_'),
    ('PayMonthlyResults', 'getFloatTransaction', 'PayFloatTransactions', 'pay_float_transactions', 'floatTransactionId_'),
    ('PayFloatTransactions', 'getFloatAccount', 'PayFloatAccounts', 'pay_float_accounts', 'floatAccountId_'),
    ('PayFloatTransactions', 'getProcessRun', 'PayProcessRuns', 'pay_process_runs', 'processRunId_'),
    # Payroll monthly ledger and posted-month archive tables (migration 068).
    ('PayMonthlyLedger', 'getEmployee', 'HrEmployeeBiodata', 'hr_employee_biodata', 'employeeId_'),
    ('PayMonthlyLedger', 'getProcessRun', 'PayProcessRuns', 'pay_process_runs', 'processRunId_'),
    ('PayMonthlyResultsHist', 'getEmployee', 'HrEmployeeBiodata', 'hr_employee_biodata', 'employeeId_'),
    ('PayMonthlyResultsHist', 'getProcessRun', 'PayProcessRuns', 'pay_process_runs', 'processRunId_'),
    ('PayMonthlyLedgerHist', 'getEmployee', 'HrEmployeeBiodata', 'hr_employee_biodata', 'employeeId_'),
    ('PayMonthlyLedgerHist', 'getProcessRun', 'PayProcessRuns', 'pay_process_runs', 'processRunId_'),
)


def _tenant_scoped_sql(table: str) -> str:
    return f'select * from {table} where tenant_id = $1 and id = $2 and is_deleted = false'


def _repair_helper(block: str, model: str, method: str, table: str,
                   member: str) -> str:
    """Makes one generated relationship helper tenant-scoped."""
    sql = _tenant_scoped_sql(table)
    guard = f'if (!tenantId_ || !{member})'
    if sql in block and guard in block:
        if (block.count(sql) != 1 or block.count(guard) != 1
                or block.count(f'<< *tenantId_ << *{member}') != 1
                or block.index(guard) > block.index(sql)):
            raise ValueError(f'{model}::{method}: invalid repaired query/bindings/guard')
        return block
    old_sql = f'select * from {table} where id = $1'
    if block.count(old_sql) != 1:
        raise ValueError(f'{model}::{method}: unrecognized generated query; review composite FK handling')
    block = block.replace(old_sql, sql)
    if block.startswith('void '):
        old_bind = f'<< *{member}'
        if block.count(old_bind) != 1:
            raise ValueError(f'{model}::{method}: unexpected async binding')
        block = block.replace(old_bind, f'<< *tenantId_ << *{member}')
        check = f'    {guard}\n    {{\n        ecb(UnexpectedRows("Relationship is not set"));\n        return;\n    }}\n'
    else:
        old_bind = f'binder << *{member}'
        if block.count(old_bind) != 1:
            raise ValueError(f'{model}::{method}: unexpected sync binding')
        block = block.replace(old_bind, f'binder << *tenantId_ << *{member}')
        check = f'    {guard}\n        throw UnexpectedRows("Relationship is not set");\n'
    # Insert after the function body opening, not the callback's braces.
    opening = block.index('{') + 1
    return block[:opening] + '\n' + check + block[opening:]


def repair(model_dir: Path) -> int:
    changes = {}
    for model in sorted({r[0] for r in RELATIONS}):
        header_path = model_dir / f'{model}.h'
        source_path = model_dir / f'{model}.cc'
        # Tables added by a migration may not have checked-in models yet; the
        # repair only applies to models that exist.
        if not header_path.is_file() or not source_path.is_file():
            continue
        header, source = header_path.read_text(), source_path.read_text()
        old_header, old_source = header, source
        parents = {r[2] for r in RELATIONS if r[0] == model}
        tables = {r[3] for r in RELATIONS if r[0] == model}

        def is_bogus_tenant_helper(block: str, return_type: str) -> bool:
            # Drogon names every composite-FK helper getTenant(...), so the
            # blocking helpers differ only by return type while the callback
            # helpers all return void and name the parent in their callback
            # parameter.  Match on those two facts only: a genuine
            # Tenants getTenant(...) is unrelated and must survive, even when
            # the model is one of its own composite parents.
            if return_type in parents:
                return True
            if return_type != 'void':
                return False
            callback = re.search(r'std::function<void\(\s*(\w+)\s*\)>', block)
            if callback is not None:
                return callback.group(1) in parents
            # A partially repaired header may already be clean while the source
            # still holds the definition; the generated single-key query
            # identifies it then.
            return any(f'select * from {table} where id = $1' in block
                       for table in tables)

        def remove_declaration(match):
            if is_bogus_tenant_helper(match[0], match[1]):
                return ''
            return match[0]

        # The declaration regex stops at its own semicolon, so adjacent
        # generated declarations are not consumed accidentally.
        header = re.sub(r'^    (\w+) getTenant\(.*?;\n', remove_declaration,
                        header, flags=re.M | re.S)

        def remove_definition(match):
            if is_bogus_tenant_helper(match[0], match[1]):
                return ''
            return match[0]

        # Generated functions close at column zero (nested branches/lambdas do
        # not).  Remove both blocking and callback forms of the bogus helpers.
        source = re.sub(r'^(\w+) ' + model + r'::getTenant\(.*?^}\n\n?',
                        remove_definition, source, flags=re.M | re.S)

        for cls, method, target, table, foreign in RELATIONS:
            if cls != model:
                continue
            pattern = r'^(?:' + target + r'|void) ' + model + r'::' + method + r'\(.*?^}\n'
            matches = list(re.finditer(pattern, source, flags=re.M | re.S))
            # Hand-synchronized models may intentionally omit navigation
            # helpers.  Orphaned getTenant definitions have already been
            # removed above; do not make repair fail merely because the named
            # helpers are absent.  A partial pair is still unsafe and must fail.
            if not matches:
                continue
            if len(matches) != 2:
                raise ValueError(f'{model}::{method}: expected sync + async helpers, found {len(matches)}')

            def fix(match, table=table, member=foreign, method=method):
                return _repair_helper(match[0], model, method, table, member)

            source = re.sub(pattern, fix, source, flags=re.M | re.S)

        # Shape pass: repair any leftover helper that still queries a known
        # composite parent by id alone, even when the generator named it
        # differently from the table above.  The bound member comes from the
        # generated body, so a renamed helper is still made tenant-scoped.
        for table in sorted(tables):
            if not any(f'select * from {table} where id = $1' in block
                       for block in re.findall(r'^\w+ ' + model + r'::get\w+\(.*?^}\n',
                                               source, flags=re.M | re.S)):
                continue

            def fix_unnamed(match, table=table):
                block = match[0]
                if f'select * from {table} where id = $1' not in block:
                    return block
                bound = re.search(r'<<\s*\*(\w+)', block)
                if bound is None:
                    raise ValueError(
                        f'{model}::{match[2]}: unrecognized generated query; review composite FK handling')
                return _repair_helper(block, model, match[2], table, bound.group(1))

            source = re.sub(r'^(\w+) ' + model + r'::(get\w+)\(.*?^}\n',
                            fix_unnamed, source, flags=re.M | re.S)

        if header != old_header:
            changes[header_path] = header
        if source != old_source:
            changes[source_path] = source
    # Validate every model before writing anything (all-or-nothing for validation errors).
    for path, content in changes.items():
        path.write_text(content)
    return len(changes)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('model_dir', nargs='?', type=Path, default=Path(__file__).resolve().parents[1] / 'models')
    args = parser.parse_args()
    print(f'Repaired {repair(args.model_dir)} generated model files.')
