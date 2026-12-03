BEGIN;

ALTER TABLE sale_payments
    DROP CONSTRAINT IF EXISTS sale_payments_status_check;

ALTER TABLE sale_payments
    ADD CONSTRAINT sale_payments_status_check
    CHECK (status IN ('Pendiente', 'Pagado', 'Parcial', 'Atrasado', 'Adelantado'));

COMMIT;
