import {
  createError,
  getQuery,
  getRouterParam,
  readBody,
  setHeader,
  type H3Event,
} from "h3";
import { requireBusinessDeskSession } from "./auth";
import { checkAuthOrigin } from "../../layers/shared/server/utils/tenant-auth";
import { headUuid } from "./account-head-api";
export async function budgetRequest(
  event: H3Event,
  method: "GET" | "POST" | "PUT" | "DELETE",
  mode: "list" | "detail" | "options" | "submit" | "approve" | "reject" | "close" = "list",
) {
  setHeader(event, "Cache-Control", "no-store");
  if (method !== "GET") checkAuthOrigin(event);
  const { accessToken } = await requireBusinessDeskSession(event);
  const id = getRouterParam(event, "id"),
    query = getQuery(event);
  const body =
    method === "POST" || method === "PUT" ? await readBody(event) : undefined;
  const action = ["submit", "approve", "reject", "close"].includes(mode);
  const unit = action ? query.accountingUnitId : body?.accountingUnitId ?? query.accountingUnitId;
  if (
    !headUuid(unit) ||
    ((mode === "detail" || action) && !headUuid(id)) ||
    (query.accountingUnitId !== undefined && query.accountingUnitId !== unit)
  )
    throw createError({
      statusCode: 400,
      statusMessage: "Valid accounting unit and record IDs are required.",
    });
  const config = useRuntimeConfig(event),
    base = String(
      config.ledgerApiBaseUrl || config.authApiBaseUrl || "",
    ).replace(/\/$/, "");
  if (!base)
    throw createError({
      statusCode: 503,
      statusMessage: "Budget API is not configured.",
    });
  try {
    const r = await $fetch<{
      success: boolean;
      result: any;
      error?: { code: string };
    }>(
      `${base}/api/v1/ledger/budgets${mode === "options" ? "/options" : mode === "detail" ? `/${id}` : action ? `/${id}/${mode}` : ""}`,
      {
        method,
        body,
        query: { accountingUnitId: unit },
        retry: 0,
        timeout: 15000,
        headers: { authorization: `Bearer ${accessToken}` },
      },
    );
    if (!r.success) {
      const codes: Record<string, number> = {
        validation_error: 400,
        unauthorized: 401,
        forbidden: 403,
        not_found: 404,
        conflict: 409,
      };
      throw createError({ statusCode: codes[r.error?.code || ""] || 503, data: { code: r.error?.code } });
    }
    return r.result;
  } catch (e: any) {
    const status = e?.response?.status || e?.statusCode;
    const code = e?.data?.error?.code || e?.response?._data?.error?.code || e?.data?.code;
    if (code === "schema_not_ready") throw createError({
      statusCode: 503,
      statusMessage: "Budget database upgrade required. Apply migrations 011_budgets.sql, 048_budget_approval.sql, 049_budgets_cost_center.sql and 050_budget_schedule_index.sql to the backend database. If they are already applied, verify they ran against the same database and schema (search_path) the backend uses.",
    });
    const messages: Record<number, string> = {
      400: "Invalid budget/workflow input. Check the GL, month range, monthly amounts, and any required rejection reason.",
      401: "Sign in again to continue.",
      403: "An administrator is required to approve, reject, or close. The preparer cannot approve their own budget.",
      404: "The budget or active accounting unit is no longer available.",
      409: "The budget is no longer in the expected workflow state, or a duplicate schedule/live composite reference prevents this change.",
    };
    throw createError({
      statusCode: messages[status] ? status : 503,
      statusMessage:
        messages[status] || "Budget service unavailable. Please retry.",
    });
  }
}
