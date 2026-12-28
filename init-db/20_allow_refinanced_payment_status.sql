-- Add the terminal status used for projections replaced by a refinancing.
-- Run once on existing databases; fresh databases get this from 00_schema.sql.
BEGIN;
ALTER TABLE sale_payments
    DROP CONSTRAINT IF EXISTS sale_payments_status_check;
ALTER TABLE sale_payments
    ADD CONSTRAINT sale_payments_status_check
    CHECK (status IN ('Pendiente', 'Pagado', 'Parcial', 'Atrasado', 'Adelantado', 'Refinanciado'));
COMMIT;
