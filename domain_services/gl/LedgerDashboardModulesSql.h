#pragma once

#include <string>

namespace business_desk::domain_services {

// A second projection for the redesigned ledger overview. It deliberately uses
// the same tenant, unit and dimensional parameters as the original dashboard,
// but returns module-level aggregates instead of exposing paged module rows.
// The detail and history capabilities are selected from PostgreSQL catalogs by
// the service because the base ledger schema predates some of these columns.
inline std::string dashboardModulesSql(const std::string &budgetDetailsLive,
                                       const std::string &voucherLinesLive,
                                       bool reconciliationHistoryPresent = false,
                                       bool reconciliationHistoryUnit = false) {
  std::string sql = R"SQL(
WITH RECURSIVE p AS (
  SELECT ($3::jsonb->>'dateFrom')::date AS date_from,
    ($3::jsonb->>'dateTo')::date AS date_to,
    $4::uuid AS dashboard_user_id,
    $3::jsonb->>'costCenterId' AS center_filter,
    NULLIF(NULLIF($3::jsonb->>'costCenterId','unassigned'),'')::uuid AS center_id,
    ($3::jsonb->>'includeChildCostCenters')::boolean AS include_children,
    NULLIF($3::jsonb->>'currencyId','')::uuid AS currency_id,
    $3::jsonb->>'source' AS source,
    $3::jsonb->>'status' AS status
), center_scope AS (
  SELECT c.id FROM core_cost_centers c CROSS JOIN p
  WHERE c.tenant_id=$1 AND c.is_deleted=false AND c.id=p.center_id
  UNION
  SELECT c.id FROM core_cost_centers c
  JOIN center_scope parent ON c.parent_id=parent.id CROSS JOIN p
  WHERE c.tenant_id=$1 AND c.is_deleted=false AND p.include_children
), scoped_lines AS MATERIALIZED (
  SELECT l.tenant_id,l.accounting_unit_id,l.journal_batch_id,l.account_id,
    l.account_name,l.organization_unit_id,l.currency_id,l.transaction_date,
    l.debit_amount,l.credit_amount,l.base_debit_amount,l.base_credit_amount,
    l.is_opening_balance,b.status AS batch_status,
    b.is_opening_balance AS batch_opening,b.transaction_source,
    b.batch_number,b.batch_date,b.batch_description,
    a.account_number AS live_account_number,
    a.account_name AS live_account_name,
    COALESCE(a.standard_account_type,l.standard_account_type) AS account_type
  FROM gl_journal_lines l
  JOIN gl_journal_batches b
    ON b.id=l.journal_batch_id AND b.tenant_id=l.tenant_id
   AND b.accounting_unit_id=l.accounting_unit_id
  LEFT JOIN gl_accounts a ON a.id=l.account_id AND a.tenant_id=l.tenant_id
    AND a.accounting_unit_id=l.accounting_unit_id AND a.is_deleted=false
  CROSS JOIN p
  WHERE l.tenant_id=$1 AND l.accounting_unit_id=$2 AND l.is_deleted=false
    AND b.is_deleted=false AND l.transaction_date<=p.date_to
    AND (p.source='' OR b.transaction_source=p.source)
    AND (p.currency_id IS NULL OR l.currency_id=p.currency_id)
    AND (p.center_filter='' OR
      (p.center_filter='unassigned' AND l.organization_unit_id IS NULL) OR
      l.organization_unit_id IN(SELECT id FROM center_scope))
), period_lines AS (
  SELECT s.* FROM scoped_lines s CROSS JOIN p
  WHERE s.transaction_date BETWEEN p.date_from AND p.date_to
), period_posted AS (
  SELECT s.* FROM period_lines s WHERE s.batch_status='posted'
),
-- Budget comparison follows FinancialReportService: approved/closed schedules,
-- revised monthly amounts, complete calendar months and overlapping schedules.
budget_headers AS (
  SELECT b.id,b.tenant_id,b.accounting_unit_id,b.account_id,b.account_name,
    b.begin_date,b.end_date,b.status,b.cost_center_id
  FROM gl_budgets b CROSS JOIN p
  WHERE b.tenant_id=$1 AND b.accounting_unit_id=$2 AND b.is_deleted=false
    AND b.begin_date<=p.date_to AND b.end_date>=p.date_from
    AND (p.center_filter='' OR
      (p.center_filter='unassigned' AND b.cost_center_id IS NULL) OR
      b.cost_center_id IN(SELECT id FROM center_scope))
), budget_lines AS (
  SELECT h.id AS budget_id,h.account_id,h.account_name,h.status,
    d.year,d.month,d.budget_amount,d.revised_amount,
    a.account_number,a.account_name AS live_account_name,
    a.standard_account_type
  FROM budget_headers h
  JOIN gl_budget_details d ON d.budget_id=h.id AND d.tenant_id=$1
    AND d.accounting_unit_id=$2 __BUDGET_DETAILS_LIVE__
  LEFT JOIN gl_accounts a ON a.id=h.account_id AND a.tenant_id=$1
    AND a.accounting_unit_id=$2
  CROSS JOIN p
  WHERE h.status IN ('approved','closed')
    AND make_date(d.year,d.month,1)>=date_trunc('month',p.date_from)::date
    AND make_date(d.year,d.month,1)<=p.date_to
), budget_by_account AS (
  SELECT account_id,
    max(COALESCE(account_number,'')) AS account_number,
    max(COALESCE(live_account_name,account_name,'')) AS account_name,
    round(sum(revised_amount),6) AS budget,
    round(sum(budget_amount),6) AS original
  FROM budget_lines WHERE standard_account_type=4 GROUP BY account_id
), actual_by_account AS (
  SELECT account_id,
    max(COALESCE(live_account_number,'')) AS account_number,
    max(COALESCE(live_account_name,account_name,'')) AS account_name,
    round(sum(base_debit_amount-base_credit_amount),6) AS actual
  FROM period_posted
  WHERE account_type=4 AND NOT is_opening_balance AND NOT batch_opening
  GROUP BY account_id
), budget_totals AS (
  SELECT
    COALESCE((SELECT sum(budget) FROM budget_by_account),0) AS budget,
    COALESCE((SELECT sum(actual) FROM actual_by_account),0) AS actual,
    (SELECT count(*) FROM budget_headers WHERE status IN ('approved','closed')) AS schedule_count,
    (SELECT count(*) FROM budget_headers WHERE status='submitted') AS pending_approval_count,
    (SELECT count(*) FROM budget_headers WHERE status='draft') AS draft_count
),
-- Voucher gross/net values saved by SupplierVoucherService are calculation
-- amounts in the unit base currency. The original foreign amount/rate remains
-- on the voucher; do not multiply these values by the rate a second time.
voucher_rows AS (
  SELECT v.id,v.tenant_id,v.accounting_unit_id,v.batch_number,v.voucher_type,
    v.voucher_entry_date,v.status,v.is_posted,v.gross_amount,v.net_amount,v.currency_id,
    v.currency_code,v.created_at,
    COALESCE(v.supplier_name,v.employee_name,v.customer_name,'') AS payee
  FROM gl_payment_vouchers v CROSS JOIN p
  WHERE v.tenant_id=$1 AND v.accounting_unit_id=$2 AND v.is_deleted=false
    AND v.voucher_entry_date BETWEEN p.date_from AND p.date_to
    AND (p.currency_id IS NULL OR v.currency_id=p.currency_id)
    AND (p.source='' OR EXISTS(
      SELECT 1 FROM gl_journal_batches jb
      WHERE jb.id=v.journal_batch_id AND jb.tenant_id=v.tenant_id
        AND jb.accounting_unit_id=v.accounting_unit_id
        AND jb.transaction_source=p.source) OR (v.journal_batch_id IS NULL AND (
      (p.source='supplier_payment' AND v.voucher_type='supplier-payment') OR
      (p.source='employee_payment' AND v.voucher_type='employee-payment') OR
      (p.source='customer_receipt' AND v.voucher_type='customer-receipt'))))
    AND (p.center_filter='' OR EXISTS(
      SELECT 1 FROM gl_payment_voucher_lines vl
      WHERE vl.payment_voucher_id=v.id AND vl.tenant_id=v.tenant_id
        AND vl.accounting_unit_id=v.accounting_unit_id __VOUCHER_LINES_LIVE__
        AND ((p.center_filter='unassigned' AND vl.organization_unit_id IS NULL)
          OR vl.organization_unit_id IN(SELECT id FROM center_scope))))
), voucher_summary AS (
  SELECT count(*) AS count,
    count(*) FILTER(WHERE status='posted' AND is_posted) AS posted_count,
    count(*) FILTER(WHERE status='pending_approval') AS pending_approval_count,
    count(*) FILTER(WHERE status='draft') AS draft_count,
    round(COALESCE(sum(gross_amount) FILTER(WHERE status='posted' AND is_posted),0),6) AS posted_value,
    round(COALESCE(sum(gross_amount) FILTER(WHERE status='pending_approval'),0),6) AS pending_value
  FROM voucher_rows
),
-- Petty cash workflow counts come from the register. Spend comes from the
-- posted journal lines linked to those batches, preserving posting rounding.
petty_batches AS (
  SELECT t.id,t.tenant_id,t.accounting_unit_id,t.journal_batch_id,
    t.batch_number,t.batch_date,t.status,t.is_posted,t.total_amount,t.currency_id,t.currency_code
  FROM gl_petty_cash_transactions t CROSS JOIN p
  WHERE t.tenant_id=$1 AND t.accounting_unit_id=$2 AND t.is_deleted=false
    AND t.batch_date BETWEEN p.date_from AND p.date_to
    AND (p.currency_id IS NULL OR t.currency_id=p.currency_id)
    AND (p.source='' OR EXISTS(
      SELECT 1 FROM gl_journal_batches jb
      WHERE jb.id=t.journal_batch_id AND jb.tenant_id=t.tenant_id
        AND jb.accounting_unit_id=t.accounting_unit_id
        AND jb.transaction_source=p.source) OR (t.journal_batch_id IS NULL AND p.source='petty_cash'))
    AND (p.center_filter='' OR EXISTS(
      SELECT 1 FROM gl_petty_cash_transaction_lines pl
      WHERE pl.petty_cash_transaction_id=t.id AND pl.tenant_id=t.tenant_id
        AND pl.accounting_unit_id=t.accounting_unit_id
        AND ((p.center_filter='unassigned' AND pl.organization_unit_id IS NULL)
          OR pl.organization_unit_id IN(SELECT id FROM center_scope))))
),
-- The explicit join below is kept separate from petty_batches so a draft
-- batch with no journal cannot contribute to spend.
petty_posted_lines AS (
  SELECT s.account_id,
    max(COALESCE(s.live_account_number,'')) AS account_number,
    max(COALESCE(s.live_account_name,s.account_name,'')) AS account_name,
    sum(s.base_debit_amount) AS amount
  FROM period_posted s
  JOIN petty_batches t ON t.journal_batch_id=s.journal_batch_id
    AND t.tenant_id=s.tenant_id AND t.accounting_unit_id=s.accounting_unit_id
  WHERE t.is_posted AND s.base_debit_amount>0 AND EXISTS(
    SELECT 1 FROM gl_petty_cash_transaction_lines pl
    WHERE pl.petty_cash_transaction_id=t.id AND pl.tenant_id=s.tenant_id
      AND pl.accounting_unit_id=s.accounting_unit_id
      AND pl.expense_account_id=s.account_id)
  GROUP BY s.account_id
), petty_summary AS (
  SELECT
    (SELECT count(*) FROM petty_batches) AS batch_count,
    (SELECT count(*) FROM petty_batches WHERE status='posted' AND is_posted) AS posted_batch_count,
    (SELECT count(*) FROM petty_batches WHERE status='draft') AS draft_count,
    (SELECT count(*) FROM petty_batches WHERE status='pending_approval') AS pending_approval_count,
    (SELECT count(*) FROM petty_batches WHERE status='approved') AS approved_count,
    (SELECT round(COALESCE(sum(amount),0),6) FROM petty_posted_lines) AS spend
),
-- Imprest is an as-of position through dateTo. Balances remain in their
-- recorded currency; the UI shows a currency breakdown instead of inventing a
-- common conversion for businesses whose base currency is not GHS.
imprest_rows AS (
  SELECT i.id,i.imprest_number,i.employee_name,i.imprest_category_name,
    i.disbursement_date,i.expected_retirement_date,i.status,i.posted_to_gl,
    i.amount,i.balance,i.currency_id,i.currency_code,i.organization_unit_id,
    -- Match the imprest register: dated, non-reversed settlements reduce the
    -- advance. This reconstructs an as-of balance instead of using today's
    -- stored balance for an earlier dashboard period.
    GREATEST(i.amount
      - COALESCE((SELECT sum(r.amount_retired) FROM gl_imprest_retirements r
        WHERE r.imprest_id=i.id AND r.tenant_id=i.tenant_id
          AND r.accounting_unit_id=i.accounting_unit_id AND r.is_deleted=false
          AND r.status<>'reversed' AND r.retirement_date<=p.date_to),0)
      - COALESCE((SELECT sum(r.amount) FROM gl_imprest_refunds r
        WHERE r.imprest_id=i.id AND r.tenant_id=i.tenant_id
          AND r.accounting_unit_id=i.accounting_unit_id AND r.is_deleted=false
          AND r.status<>'reversed' AND r.refund_date<=p.date_to),0)
      - COALESCE((SELECT sum(w.amount) FROM gl_imprest_write_offs w
        WHERE w.imprest_id=i.id AND w.tenant_id=i.tenant_id
          AND w.accounting_unit_id=i.accounting_unit_id AND w.is_deleted=false
          AND w.status<>'reversed' AND w.write_off_date<=p.date_to),0),0) AS as_of_balance
  FROM gl_imprests i CROSS JOIN p
  WHERE i.tenant_id=$1 AND i.accounting_unit_id=$2 AND i.is_deleted=false
    AND i.disbursement_date<=p.date_to
    AND (p.currency_id IS NULL OR i.currency_id=p.currency_id)
    AND (p.center_filter='' OR
      (p.center_filter='unassigned' AND i.organization_unit_id IS NULL) OR
      i.organization_unit_id IN(SELECT id FROM center_scope))
    AND (p.source='' OR EXISTS(
      SELECT 1 FROM gl_journal_batches jb
      WHERE jb.id=i.journal_batch_id AND jb.tenant_id=i.tenant_id
        AND jb.accounting_unit_id=i.accounting_unit_id
        AND jb.transaction_source=p.source) OR (i.journal_batch_id IS NULL AND p.source IN ('imprest','accountable_imprest')))
), open_imprests AS (
  SELECT i.*,p.date_to FROM imprest_rows i CROSS JOIN p
  WHERE i.posted_to_gl AND i.as_of_balance>0 AND i.status<>'reversed'
), imprest_summary AS (
  SELECT
    (SELECT count(*) FROM open_imprests) AS open_count,
    (SELECT count(*) FROM open_imprests WHERE expected_retirement_date<date_to) AS overdue_count,
    (SELECT count(*) FROM imprest_rows i CROSS JOIN p
      WHERE i.disbursement_date>=p.date_from AND i.status='pending_approval') AS pending_approval_count,
    (SELECT count(*) FROM imprest_rows i CROSS JOIN p
      WHERE i.disbursement_date>=p.date_from AND i.status='draft') AS draft_count
), imprest_currency AS (
  SELECT currency_code,round(sum(as_of_balance),6) AS balance,count(*) AS count
  FROM open_imprests GROUP BY currency_code
),
-- Bank-statement reconciliation is distinct from saved Excel comparison
-- activities. These are the live statement lines and their match statuses.
bank_statements AS (
  SELECT h.id,h.tenant_id,h.accounting_unit_id,h.statement_number,
    h.statement_start_date,h.statement_end_date,h.status,h.statement_closing_balance,
    ba.currency_id,cc.code AS currency_code,
    ba.account_number,ba.bank_name
  FROM gl_bank_reconciliations h
  JOIN gl_bank_accounts ba ON ba.id=h.bank_account_id AND ba.tenant_id=h.tenant_id
    AND ba.accounting_unit_id=h.accounting_unit_id AND ba.is_deleted=false
  JOIN core_currencies cc ON cc.id=ba.currency_id AND cc.is_deleted=false
  CROSS JOIN p
  WHERE h.tenant_id=$1 AND h.accounting_unit_id=$2
    AND h.statement_end_date BETWEEN p.date_from AND p.date_to
    AND (p.currency_id IS NULL OR ba.currency_id=p.currency_id)
    AND ((p.center_filter='' AND p.source='') OR EXISTS(
      SELECT 1 FROM gl_bank_reconciliation_lines rl
      JOIN gl_journal_lines jl ON jl.id=rl.matched_journal_line_id
        AND jl.tenant_id=rl.tenant_id AND jl.accounting_unit_id=rl.accounting_unit_id
      JOIN gl_journal_batches jb ON jb.id=jl.journal_batch_id
        AND jb.tenant_id=jl.tenant_id AND jb.accounting_unit_id=jl.accounting_unit_id
      WHERE rl.reconciliation_id=h.id AND rl.tenant_id=h.tenant_id
        AND rl.accounting_unit_id=h.accounting_unit_id
        AND (p.center_filter='' OR
          (p.center_filter='unassigned' AND jl.organization_unit_id IS NULL) OR
          jl.organization_unit_id IN(SELECT id FROM center_scope))
        AND (p.source='' OR jb.transaction_source=p.source)))
), bank_lines AS (
  SELECT rl.reconciliation_id,rl.match_status
  FROM bank_statements h
  JOIN gl_bank_reconciliation_lines rl ON rl.reconciliation_id=h.id
    AND rl.tenant_id=h.tenant_id AND rl.accounting_unit_id=h.accounting_unit_id
), bank_summary AS (
  SELECT
    (SELECT count(*) FROM bank_statements) AS statements,
    (SELECT count(*) FROM bank_statements WHERE status='reconciled') AS reconciled,
    (SELECT count(*) FROM bank_statements WHERE status='pending_approval') AS pending_approval_count,
    (SELECT count(*) FROM bank_lines) AS lines,
    (SELECT count(*) FROM bank_lines WHERE match_status='matched') AS matched,
    (SELECT count(*) FROM bank_lines WHERE match_status='unmatched') AS unmatched,
    (SELECT count(*) FROM bank_lines WHERE match_status='suggested') AS suggested,
    (SELECT count(*) FROM bank_lines WHERE match_status='ignored') AS ignored
)
__SAVED_RECONCILIATION_CTE__,
-- A compact action queue includes pending journals and module workflow records.
-- It is separate from the original journal-only pendingApprovalCount field.
journal_approval_items AS (
  SELECT DISTINCT s.journal_batch_id,s.batch_number,s.batch_description,
    s.batch_date,s.batch_status,s.tenant_id,s.accounting_unit_id
  FROM period_lines s WHERE s.batch_status='pending_approval'
), approval_items AS (
  SELECT 'journal' AS module,j.journal_batch_id::text AS id,j.batch_number AS number,
    COALESCE(j.batch_description,'') AS title,j.batch_date AS date,j.batch_status AS status,
    COALESCE((SELECT round(sum(s.base_debit_amount),6)::text FROM period_lines s
      WHERE s.journal_batch_id=j.journal_batch_id),'0') AS amount,
    COALESCE((SELECT c.code FROM core_accounting_units u
      JOIN core_currencies c ON c.id=u.base_currency_id
      WHERE u.tenant_id=j.tenant_id AND u.id=j.accounting_unit_id),'' ) AS currency,
    '/ledger/journals' AS route
  FROM journal_approval_items j
  UNION ALL
  SELECT 'voucher',v.id::text,v.batch_number,v.payee,v.voucher_entry_date,v.status,
    round(v.gross_amount,6)::text,
    COALESCE((SELECT c.code FROM core_accounting_units u
      JOIN core_currencies c ON c.id=u.base_currency_id
      WHERE u.tenant_id=v.tenant_id AND u.id=v.accounting_unit_id),''),
    '/ledger/vouchers/history'
  FROM voucher_rows v WHERE v.status='pending_approval'
  UNION ALL
  SELECT 'budget',h.id::text,h.id::text,COALESCE(h.account_name,'Budget'),
    h.begin_date,h.status,
    round(COALESCE((SELECT sum(d.revised_amount) FROM gl_budget_details d
      WHERE d.budget_id=h.id AND d.tenant_id=$1 AND d.accounting_unit_id=$2
        __BUDGET_DETAILS_LIVE__),0),6)::text,
    COALESCE((SELECT c.code FROM core_accounting_units u
      JOIN core_currencies c ON c.id=u.base_currency_id
      WHERE u.tenant_id=h.tenant_id AND u.id=h.accounting_unit_id),''),
    '/ledger/budgets'
  FROM budget_headers h WHERE h.status='submitted'
  UNION ALL
  SELECT 'imprest',i.id::text,i.imprest_number,COALESCE(i.employee_name,''),
    i.disbursement_date,i.status,round(i.balance,6)::text,i.currency_code,
    '/ledger/imprests'
  FROM imprest_rows i CROSS JOIN p
  WHERE i.status='pending_approval' AND i.disbursement_date>=p.date_from
  UNION ALL
  SELECT 'petty_cash',t.id::text,t.batch_number,t.batch_number,t.batch_date,t.status,
    round(t.total_amount,6)::text,t.currency_code,'/ledger/petty-cash'
  FROM petty_batches t WHERE t.status IN ('pending_approval','approved')
  UNION ALL
  SELECT 'reconciliation',h.id::text,h.statement_number,h.statement_number,
    h.statement_end_date,h.status,round(h.statement_closing_balance,6)::text,
    h.currency_code,'/ledger/reconciliation/history'
  FROM bank_statements h WHERE h.status='pending_approval'
), monthly_actual AS (
  SELECT date_trunc('month',transaction_date)::date AS month,
    round(sum(base_credit_amount-base_debit_amount) FILTER(
      WHERE account_type=3 AND NOT is_opening_balance AND NOT batch_opening),6) AS revenue,
    round(sum(base_debit_amount-base_credit_amount) FILTER(
      WHERE account_type=4 AND NOT is_opening_balance AND NOT batch_opening),6) AS expenditure
  FROM period_posted GROUP BY 1
), monthly_budget AS (
  SELECT make_date(year,month,1) AS month,round(sum(revised_amount),6) AS budget
  FROM budget_lines WHERE standard_account_type=4 GROUP BY 1
), months AS (
  SELECT generate_series(date_trunc('month',p.date_from)::date,
    date_trunc('month',p.date_to)::date,interval '1 month')::date AS month
  FROM p
)
SELECT jsonb_build_object(
  'budget',(
    SELECT jsonb_build_object(
      'budget',round(bt.budget,6)::text,'actual',round(bt.actual,6)::text,
      'variance',round(bt.budget-bt.actual,6)::text,
      'scheduleCount',bt.schedule_count,'pendingApprovalCount',bt.pending_approval_count,
      'draftCount',bt.draft_count,
      'rows',COALESCE((
        SELECT jsonb_agg(jsonb_build_object(
          'accountId',r.account_id,'accountNumber',r.account_number,
          'accountName',r.account_name,'budget',r.budget,'actual',r.actual,
          'variance',r.variance) ORDER BY r.sort_value DESC,r.account_name)
        FROM (
          SELECT u.account_id,
            COALESCE(b.account_number,a.account_number,'') AS account_number,
            COALESCE(NULLIF(b.account_name,''),NULLIF(a.account_name,''),
              COALESCE(g.account_name,'Unavailable account')) AS account_name,
            round(COALESCE(b.budget,0),6) AS budget,
            round(COALESCE(a.actual,0),6) AS actual,
            round(COALESCE(b.budget,0)-COALESCE(a.actual,0),6) AS variance,
            COALESCE(b.budget,0)+COALESCE(a.actual,0) AS sort_value
          FROM (SELECT account_id FROM budget_by_account
                UNION SELECT account_id FROM actual_by_account) u
          LEFT JOIN budget_by_account b ON b.account_id=u.account_id
          LEFT JOIN actual_by_account a ON a.account_id=u.account_id
          LEFT JOIN gl_accounts g ON g.id=u.account_id AND g.tenant_id=$1
            AND g.accounting_unit_id=$2 AND g.is_deleted=false
          ORDER BY sort_value DESC,account_name LIMIT 6
        ) r
      ),'[]'::jsonb))
    FROM budget_totals bt),
  'vouchers',(
    SELECT jsonb_build_object(
      'count',vs.count,'postedCount',vs.posted_count,
      'pendingApprovalCount',vs.pending_approval_count,'draftCount',vs.draft_count,
      'postedValue',vs.posted_value::text,'pendingValue',vs.pending_value::text,
      'byType',COALESCE((
        SELECT jsonb_agg(jsonb_build_object(
          'type',v.voucher_type,
          'label',CASE v.voucher_type WHEN 'supplier-payment' THEN 'Supplier payments'
            WHEN 'employee-payment' THEN 'Employee payments'
            WHEN 'customer-receipt' THEN 'Customer receipts' ELSE v.voucher_type END,
          'count',v.count,'postedValue',v.posted_value::text)
          ORDER BY v.posted_value DESC,v.voucher_type)
        FROM (
          SELECT voucher_type,count(*) AS count,
            round(COALESCE(sum(gross_amount) FILTER(WHERE status='posted' AND is_posted),0),6) AS posted_value
          FROM voucher_rows GROUP BY voucher_type
        ) v
      ),'[]'::jsonb),
      'recent',COALESCE((
        SELECT jsonb_agg(jsonb_build_object(
          'id',v.id,'number',v.batch_number,'type',v.voucher_type,'payee',v.payee,
          'date',v.voucher_entry_date,'status',v.status,
          'amount',round(v.gross_amount,6)::text)
          ORDER BY v.voucher_entry_date DESC,v.created_at DESC,v.id DESC)
        FROM (SELECT * FROM voucher_rows ORDER BY voucher_entry_date DESC,created_at DESC,id DESC LIMIT 5) v
      ),'[]'::jsonb))
    FROM voucher_summary vs),
  'imprest',(
    SELECT jsonb_build_object(
      'openCount',im.open_count,'overdueCount',im.overdue_count,
      'pendingApprovalCount',im.pending_approval_count,'draftCount',im.draft_count,
      'byCurrency',COALESCE((
        SELECT jsonb_agg(jsonb_build_object(
          'currency',i.currency_code,'balance',i.balance::text,'count',i.count)
          ORDER BY i.balance DESC,i.currency_code)
        FROM imprest_currency i
      ),'[]'::jsonb),
      'rows',COALESCE((
        SELECT jsonb_agg(jsonb_build_object(
          'id',i.id,'number',i.imprest_number,'employee',COALESCE(i.employee_name,''),
          'category',COALESCE(i.imprest_category_name,''),'expectedDate',i.expected_retirement_date,
          'daysOverdue',GREATEST(i.date_to-i.expected_retirement_date,0),
          'balance',round(i.as_of_balance,6)::text,'currency',i.currency_code,'status',i.status)
          ORDER BY (i.expected_retirement_date<i.date_to) DESC,
            i.expected_retirement_date,i.imprest_number)
        FROM (
          SELECT * FROM open_imprests
          ORDER BY (expected_retirement_date<date_to) DESC,
            expected_retirement_date,imprest_number LIMIT 5
        ) i
      ),'[]'::jsonb))
    FROM imprest_summary im),
  'pettyCash',(
    SELECT jsonb_build_object(
      'spend',ps.spend::text,'batchCount',ps.batch_count,
      'postedBatchCount',ps.posted_batch_count,'draftCount',ps.draft_count,
      'pendingApprovalCount',ps.pending_approval_count,'approvedCount',ps.approved_count,
      'byAccount',COALESCE((
        SELECT jsonb_agg(jsonb_build_object(
          'accountId',a.account_id,'accountNumber',a.account_number,
          'accountName',a.account_name,'amount',round(a.amount,6)::text)
          ORDER BY a.amount DESC,a.account_name)
        FROM (SELECT * FROM petty_posted_lines ORDER BY amount DESC,account_name LIMIT 5) a
      ),'[]'::jsonb))
    FROM petty_summary ps),
  'reconciliation',(
    SELECT jsonb_build_object(
      'source','bank','statements',bs.statements,'reconciled',bs.reconciled,
      'pendingApprovalCount',bs.pending_approval_count,'lines',bs.lines,
      'matched',bs.matched,'unmatched',bs.unmatched,'suggested',bs.suggested,
      'ignored',bs.ignored,
      'latest',(SELECT jsonb_build_object(
        'id',h.id,'name',h.statement_number,'status',h.status,
        'endDate',h.statement_end_date,
        'matched',(SELECT count(*) FROM bank_lines bl
          WHERE bl.reconciliation_id=h.id AND bl.match_status='matched'),
        'unmatched',(SELECT count(*) FROM bank_lines bl
          WHERE bl.reconciliation_id=h.id AND bl.match_status='unmatched'),
        'suggested',(SELECT count(*) FROM bank_lines bl
          WHERE bl.reconciliation_id=h.id AND bl.match_status='suggested'))
        FROM bank_statements h ORDER BY h.statement_end_date DESC,h.id DESC LIMIT 1))
    FROM bank_summary bs),
  'reconciliationHistory',COALESCE((
    SELECT jsonb_build_object(
      'count',hs.count,'differenceCount',hs.difference_count,
      'latest',CASE WHEN hs.latest_id IS NOT NULL THEN jsonb_build_object(
        'id',hs.latest_id,'name',hs.latest_name,'createdAt',hs.latest_created_at,
        'mode',hs.latest_mode,'matched',hs.latest_matched,'leftOnly',hs.latest_left_only,
        'rightOnly',hs.latest_right_only,'ambiguous',hs.latest_ambiguous) ELSE NULL END)
    FROM (SELECT * FROM saved_reconciliation LIMIT 1) hs
  ),'{"count":0,"differenceCount":0,"latest":null}'::jsonb),
  'approvalCount',(SELECT count(*) FROM approval_items),
  'approvalItems',COALESCE((
    SELECT jsonb_agg(jsonb_build_object(
      'module',a.module,'id',a.id,'number',a.number,'title',a.title,
      'date',a.date,'status',a.status,'amount',a.amount,
      'currency',a.currency,'route',a.route)
      ORDER BY a.date,a.module,a.id)
    FROM (SELECT * FROM approval_items ORDER BY date,module,id LIMIT 12) a
  ),'[]'::jsonb),
  'monthlyTrend',COALESCE((
    SELECT jsonb_agg(jsonb_build_object(
      'month',m.month,
      'revenue',round(COALESCE(ma.revenue,0),6)::text,
      'expenditure',round(COALESCE(ma.expenditure,0),6)::text,
      'net',round(COALESCE(ma.revenue,0)-COALESCE(ma.expenditure,0),6)::text,
      'budget',round(COALESCE(mb.budget,0),6)::text)
      ORDER BY m.month)
    FROM months m
    LEFT JOIN monthly_actual ma ON ma.month=m.month
    LEFT JOIN monthly_budget mb ON mb.month=m.month
  ),'[]'::jsonb)
)::text AS snapshot
)SQL";
  const auto replace = [&sql](const std::string &token, const std::string &value) {
    size_t at = 0;
    while ((at = sql.find(token, at)) != std::string::npos) {
      sql.replace(at, token.size(), value);
      at += value.size();
    }
  };
  replace("__BUDGET_DETAILS_LIVE__", budgetDetailsLive);
  replace("__VOUCHER_LINES_LIVE__", voucherLinesLive);
  std::string historyCte = R"SQL(, saved_reconciliation AS (
  SELECT 0::bigint AS count,0::bigint AS difference_count,
    NULL::uuid AS latest_id,NULL::varchar AS latest_name,NULL::varchar AS latest_mode,
    NULL::timestamptz AS latest_created_at,NULL::bigint AS latest_matched,
    NULL::bigint AS latest_left_only,NULL::bigint AS latest_right_only,
    NULL::bigint AS latest_ambiguous
))SQL";
  if (reconciliationHistoryPresent) {
    const std::string unitFilter = reconciliationHistoryUnit
        ? " AND (h.accounting_unit_id=$2 OR h.accounting_unit_id IS NULL)" : "";
    historyCte = R"SQL(, saved_reconciliation_rows AS (
  SELECT h.id,h.activity_name,h.mode,h.created_at,
    COALESCE((h.summary->>'matched')::bigint,0) AS matched,
    COALESCE((h.summary->>'leftOnly')::bigint,0) AS left_only,
    COALESCE((h.summary->>'rightOnly')::bigint,0) AS right_only,
    COALESCE((h.summary->>'ambiguous')::bigint,0) AS ambiguous
  FROM gl_reconciliation_history h CROSS JOIN p
  WHERE h.tenant_id=$1 AND h.created_by_user_id=$4::uuid)SQL" + unitFilter + R"SQL(
    AND (h.created_at AT TIME ZONE 'UTC')::date BETWEEN p.date_from AND p.date_to
), saved_reconciliation_latest AS (
  SELECT * FROM saved_reconciliation_rows ORDER BY created_at DESC,id DESC LIMIT 1
), saved_reconciliation AS (
  SELECT count(*)::bigint AS count,
    COALESCE(sum(left_only+right_only+ambiguous),0)::bigint AS difference_count,
    (SELECT id FROM saved_reconciliation_latest) AS latest_id,
    (SELECT activity_name FROM saved_reconciliation_latest) AS latest_name,
    (SELECT mode FROM saved_reconciliation_latest) AS latest_mode,
    (SELECT created_at FROM saved_reconciliation_latest) AS latest_created_at,
    (SELECT matched FROM saved_reconciliation_latest) AS latest_matched,
    (SELECT left_only FROM saved_reconciliation_latest) AS latest_left_only,
    (SELECT right_only FROM saved_reconciliation_latest) AS latest_right_only,
    (SELECT ambiguous FROM saved_reconciliation_latest) AS latest_ambiguous
  FROM saved_reconciliation_rows
))SQL";
  }
  replace("__SAVED_RECONCILIATION_CTE__", historyCte);
  return sql;
}

} // namespace business_desk::domain_services
