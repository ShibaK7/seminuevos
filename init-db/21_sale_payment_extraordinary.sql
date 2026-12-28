-- Distinguish committed extraordinary principal payments from ordinary monthly installments.
ALTER TABLE sale_payments
    ADD COLUMN IF NOT EXISTS is_extraordinary BOOLEAN NOT NULL DEFAULT FALSE;
