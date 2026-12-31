BEGIN;
ALTER TABLE gl_approval_events DROP CONSTRAINT gl_approval_events_action_check;
ALTER TABLE gl_approval_events ADD CONSTRAINT gl_approval_events_action_check
 CHECK (action IN ('submitted','approved','rejected','closed','posted','reversed','voided'));
COMMIT;
