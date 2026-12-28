#include "adapters/persistence/commercial/sqlcommercial.h"

#include "adapters/persistence/connectionpool.h"
#include "application/commercial/partialpaymentallocation.h"

#include <QtGlobal>

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>

namespace {

enum Column {
    ColFolio = 0,
    ColSaleDate,
    ColBuyerName,
    ColModel,
    ColYearModel,
    ColPaymentType,
    ColTotalAmount,
    ColStatus,
    ColPaidAmount,
    ColBalanceDue,
};

enum DetailsColumn {
    DetailsFolio = 0,
    DetailsSaleDate,
    DetailsBuyerName,
    DetailsVehicleName,
    DetailsTotalAmount,
    DetailsDownPayment,
    DetailsAmountToFinance,
    DetailsPaidAmount,
    DetailsCapitalPaid,
    DetailsInterestPaid,
    DetailsInterestIvaPaid,
    DetailsAdditionalInterestPaid,
    DetailsBalanceDue,
    DetailsPaidInstallments,
    DetailsExpectedInstallments,
    DetailsOriginalDueAmount,
    DetailsBuyerAddress,
    DetailsBuyerPopulation,
    DetailsGuarantorName,
    DetailsGuarantorAddress,
    DetailsGuarantorPopulation,
    DetailsGuarantorPhone,
    DetailsVehicleAcquired,
};

enum PaymentColumn {
    PaymentFolio = 0,
    PaymentInstallment,
    PaymentMethod,
    PaymentScheduledDate,
    PaymentPaidDate,
    PaymentExpectedAmount,
    PaymentAmount,
    PaymentCapital,
    PaymentInterest,
    PaymentRemainingBalance,
    PaymentPartial,
    PaymentWaived,
    PaymentNotes,
    PaymentSaleFolio,
    PaymentLateFee,
    PaymentStatus,
    PaymentReferenceNumber,
    PaymentInterestIva,
    PaymentExtraordinary,
};

enum RegistrationDetailsColumn {
    RegistrationFolio = 0,
    RegistrationSaleDate,
    RegistrationPaymentType,
    RegistrationPaymentMethod,
    RegistrationSubtotal,
    RegistrationIva,
    RegistrationTotal,
    RegistrationObservations,
    RegistrationVehicleFolio,
    RegistrationVehicleBrand,
    RegistrationVehicleModel,
    RegistrationVehicleYear,
    RegistrationVehiclePrice,
    RegistrationVehicleSerial,
    RegistrationVehicleMotor,
    RegistrationVehiclePlates,
    RegistrationVehicleColor,
    RegistrationVendorName,
    RegistrationVendorUsername,
    RegistrationVendorId,
    RegistrationBuyerId,
    RegistrationBuyerName,
    RegistrationBuyerNationalId,
    RegistrationBuyerAddress,
    RegistrationBuyerSuburb,
    RegistrationBuyerLocality,
    RegistrationBuyerState,
    RegistrationBuyerPostalCode,
    RegistrationBuyerPhone,
    RegistrationBuyerEmail,
    RegistrationDownPayment,
    RegistrationAmountToFinance,
    RegistrationInterestRate,
    RegistrationMonthsTerm,
    RegistrationMonthlyPayment,
    RegistrationFinalPrice,
    RegistrationGuarantorId,
    RegistrationGuarantorName,
    RegistrationGuarantorNationalId,
    RegistrationGuarantorAddress,
    RegistrationGuarantorSuburb,
    RegistrationGuarantorLocality,
    RegistrationGuarantorState,
    RegistrationGuarantorPostalCode,
    RegistrationGuarantorPhone,
    RegistrationGuarantorEmail,
    RegistrationVehicleAcquisitionType,
    RegistrationVehicleMaintenanceCost,
    RegistrationDownPaymentMethod,
};

constexpr auto kSalesSelect = R"SQL(
SELECT s.folio,
       s.sale_date,
       buyer.full_name,
       v.model,
       v.year_model,
       s.payment_type,
       s.total_amount,
       s.status,
       CASE
           WHEN s.payment_type = 'Contado' AND s.status = 'Pago Completo'
               THEN s.total_amount
           ELSE COALESCE(fin.down_payment, 0) + COALESCE(payments.paid_amount, 0)
       END AS paid_amount,
       COALESCE(fin.final_calculated_price, s.total_amount) - CASE
           WHEN s.payment_type = 'Contado' AND s.status = 'Pago Completo'
               THEN s.total_amount
           ELSE COALESCE(fin.down_payment, 0) + COALESCE(payments.paid_amount, 0)
       END AS balance_due
  FROM sales s
  JOIN vehicles v ON v.folio = s.vehicle_folio
  JOIN counterparties buyer ON buyer.id = s.buyer_id
  LEFT JOIN sale_financing fin ON fin.sale_folio = s.folio AND fin.is_current
  LEFT JOIN LATERAL (
      SELECT SUM(payment.paid_amount) AS paid_amount
        FROM sale_payments payment
       WHERE payment.financing_id = fin.financing_id
  ) payments ON TRUE
)SQL";

constexpr auto kSaleDetailsSelect = R"SQL(
SELECT s.folio,
       s.sale_date,
       buyer.full_name,
       concat_ws(' ', brand.name, v.model) AS vehicle_name,
       COALESCE(fin.final_calculated_price, s.total_amount) AS total_amount,
       COALESCE(fin.down_payment, 0) AS down_payment,
       COALESCE(fin.amount_to_finance, 0) AS amount_to_finance,
       COALESCE(payments.paid_amount, 0) AS paid_amount,
       COALESCE(payments.capital_paid, 0) AS capital_paid,
       COALESCE(payments.interest_paid, 0) AS interest_paid,
       COALESCE(payments.interest_iva_paid, 0) AS interest_iva_paid,
       COALESCE(payments.additional_interest_paid, 0) AS additional_interest_paid,
       COALESCE(fin.final_calculated_price, s.total_amount)
           - COALESCE(fin.down_payment, 0)
           - COALESCE(payments.paid_amount, 0) AS balance_due,
       COALESCE(payments.paid_installments, 0) AS paid_installments,
       COALESCE(fin.months_term, 0) AS expected_installments,
       COALESCE(fin.final_calculated_price, s.total_amount)
           - COALESCE(fin.down_payment, 0) AS original_due_amount,
       concat_ws(', ', NULLIF(buyer.street_address, ''), NULLIF(buyer.suburb, ''),
                 CASE WHEN NULLIF(buyer.postal_code, '') IS NOT NULL
                      THEN 'C.P. ' || buyer.postal_code END) AS buyer_address,
       concat_ws(', ', NULLIF(buyer.locality, ''), NULLIF(buyer.state, ''))
           AS buyer_population,
       COALESCE(guarantor.full_name, '') AS guarantor_name,
       concat_ws(', ', NULLIF(guarantor.street_address, ''),
                 NULLIF(guarantor.suburb, ''),
                 CASE WHEN NULLIF(guarantor.postal_code, '') IS NOT NULL
                      THEN 'C.P. ' || guarantor.postal_code END) AS guarantor_address,
       concat_ws(', ', NULLIF(guarantor.locality, ''), NULLIF(guarantor.state, ''))
           AS guarantor_population,
       COALESCE(guarantor.phone, '') AS guarantor_phone,
       EXISTS (SELECT 1 FROM vehicle_acquisitions acq
                WHERE acq.vehicle_folio = s.vehicle_folio) AS vehicle_acquired
  FROM sales s
  JOIN vehicles v ON v.folio = s.vehicle_folio
  LEFT JOIN brands_cat brand ON brand.id = v.brand_id
  JOIN counterparties buyer ON buyer.id = s.buyer_id
  LEFT JOIN sale_financing fin ON fin.sale_folio = s.folio AND fin.is_current
  LEFT JOIN counterparties guarantor ON guarantor.id = fin.aval_id
  LEFT JOIN LATERAL (
    SELECT SUM(payment.paid_amount) FILTER (
               WHERE payment.paid_amount <> 0
                 AND payment.paid_date IS NOT NULL
           ) AS paid_amount,
           SUM(payment.capital_allocation) FILTER (
               WHERE payment.paid_amount <> 0
                 AND payment.paid_date IS NOT NULL
           ) AS capital_paid,
           SUM(payment.interest_allocation) FILTER (
               WHERE payment.paid_amount <> 0
                 AND payment.paid_date IS NOT NULL
           ) AS interest_paid,
           SUM(payment.interest_iva_allocation) FILTER (
               WHERE payment.paid_amount <> 0
                 AND payment.paid_date IS NOT NULL
           ) AS interest_iva_paid,
           SUM(payment.late_fee) FILTER (
               WHERE payment.paid_amount <> 0
                 AND payment.paid_date IS NOT NULL
                 AND payment.is_waived IS NOT TRUE
           ) AS additional_interest_paid,
           COUNT(*) FILTER (
               WHERE payment.paid_amount <> 0
                 AND payment.paid_date IS NOT NULL
           ) AS paid_installments
        FROM sale_payments payment
            WHERE payment.financing_id = fin.financing_id
    ) payments ON TRUE
 WHERE s.folio = :folio
)SQL";

constexpr auto kSalePaymentsSelect = R"SQL(
SELECT id,
       installment_number,
       payment_method,
       scheduled_date,
       paid_date,
       expected_amount,
       paid_amount,
       capital_allocation,
       interest_allocation,
       remaining_balance,
       is_partial,
       is_waived,
       notes,
       fin.sale_folio,
       late_fee,
       sale_payments.status,
       reference_number,
       interest_iva_allocation,
       is_extraordinary
  FROM sale_payments
  JOIN sale_financing fin USING (financing_id)
  WHERE fin.sale_folio = :folio
  ORDER BY 
    CASE WHEN sale_payments.status = 'Refinanciado' THEN 1 ELSE 0 END, id, scheduled_date;
)SQL";

constexpr auto kNextUnpaidPaymentSelect = R"SQL(
SELECT id, fin.sale_folio, installment_number, scheduled_date, expected_amount,
       capital_allocation, interest_allocation, remaining_balance,
       EXISTS (SELECT 1
                 FROM sales s
                 JOIN vehicle_acquisitions acq ON acq.vehicle_folio = s.vehicle_folio
                WHERE s.folio = fin.sale_folio) AS vehicle_acquired
  FROM sale_payments
 JOIN sale_financing fin USING (financing_id)
 WHERE fin.sale_folio = :sale_folio AND fin.is_current
   AND paid_date IS NULL
   AND paid_amount = 0
 ORDER BY installment_number, id
 LIMIT 1
)SQL";

constexpr auto kSaleRegistrationDetailsSelect = R"SQL(
SELECT s.folio, s.sale_date, s.payment_type, s.payment_method,
       s.subtotal, s.iva, s.total_amount, s.observations,
       v.folio, COALESCE(brand.name, ''), v.model, v.year_model,
       COALESCE(acq.sale_price, csg.sale_price, 0),
       v.serial_number, v.motor_number, v.plates, v.color,
       vendor.display_name, vendor.username, vendor.id,
       buyer.id, buyer.full_name, buyer.national_id, buyer.street_address,
       buyer.suburb, buyer.locality, buyer.state, buyer.postal_code,
       buyer.phone, buyer.email,
       fin.down_payment, fin.amount_to_finance, fin.interest_rate,
       fin.months_term, fin.monthly_payment, fin.final_calculated_price,
       guarantor.id, guarantor.full_name, guarantor.national_id,
       guarantor.street_address, guarantor.suburb, guarantor.locality,
    guarantor.state, guarantor.postal_code, guarantor.phone, guarantor.email,
    CASE WHEN acq.vehicle_folio IS NOT NULL THEN 'Adquisición' ELSE 'Consignación' END,
    COALESCE(acq.maintenance_cost, csg.maintenance_cost, 0),
    fin.down_payment_method
  FROM sales s
  JOIN vehicles v ON v.folio = s.vehicle_folio
  JOIN users vendor ON vendor.id = s.vendor_id
  JOIN counterparties buyer ON buyer.id = s.buyer_id
  LEFT JOIN brands_cat brand ON brand.id = v.brand_id
  LEFT JOIN vehicle_acquisitions acq ON acq.vehicle_folio = v.folio
  LEFT JOIN vehicle_consignments csg ON csg.vehicle_folio = v.folio
  LEFT JOIN sale_financing fin ON fin.sale_folio = s.folio AND fin.is_current
  LEFT JOIN counterparties guarantor ON guarantor.id = fin.aval_id
 WHERE s.folio = :folio
)SQL";

QVariant nullIfEmpty(const QString &value)
{
    const QString trimmed = value.trimmed();
    return trimmed.isEmpty() ? QVariant() : QVariant(trimmed);
}

bool nextReceiptInstallmentNumber(QSqlDatabase &db, int saleFolio,
                                  int *receiptSaleFolio, int *number,
                                  QString *failure)
{
    if (!receiptSaleFolio || !number || !failure)
        return false;
    *receiptSaleFolio = 0;
    *number = 0;
    QSqlQuery sale(db);
    if (!sale.prepare(QStringLiteral(
            "SELECT s.folio FROM sales s JOIN sale_financing fin ON fin.sale_folio = s.folio AND fin.is_current WHERE s.folio = :sale_folio FOR UPDATE OF s, fin"))) {
        *failure = sale.lastError().text();
        return false;
    }
    sale.bindValue(QStringLiteral(":sale_folio"), saleFolio);
    if (!sale.exec()) {
        *failure = sale.lastError().text();
        return false;
    }
    if (!sale.next()) {
        *failure = QStringLiteral("No se encontró la venta para registrar el recibo.");
        return false;
    }
    *receiptSaleFolio = sale.value(0).toInt();
    sale.finish();

    QSqlQuery clearPendingNumbers(db);
    if (!clearPendingNumbers.prepare(QStringLiteral(
            "UPDATE sale_payments SET installment_number = NULL "
            "WHERE financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) "
            "AND (paid_date IS NULL OR paid_amount = 0)"))) {
        *failure = clearPendingNumbers.lastError().text();
        return false;
    }
    clearPendingNumbers.bindValue(QStringLiteral(":sale_folio"), saleFolio);
    if (!clearPendingNumbers.exec()) {
        *failure = clearPendingNumbers.lastError().text();
        return false;
    }
    clearPendingNumbers.finish();

    QSqlQuery existingNumbers(db);
    if (!existingNumbers.prepare(QStringLiteral(
            "SELECT COUNT(*), COUNT(installment_number), "
            "COALESCE(MIN(installment_number), 0), "
            "COALESCE(MAX(installment_number), 0) "
            "FROM sale_payments WHERE financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) "
            "AND paid_date IS NOT NULL AND paid_amount <> 0"))) {
        *failure = existingNumbers.lastError().text();
        return false;
    }
    existingNumbers.bindValue(QStringLiteral(":sale_folio"), saleFolio);
    if (!existingNumbers.exec()) {
        *failure = existingNumbers.lastError().text();
        return false;
    }
    if (!existingNumbers.next()) {
        *failure = QStringLiteral("No se pudo determinar el número del recibo.");
        return false;
    }
    const int recordedCount = existingNumbers.value(0).toInt();
    const int numberedCount = existingNumbers.value(1).toInt();
    const int firstNumber = existingNumbers.value(2).toInt();
    const int lastNumber = existingNumbers.value(3).toInt();
    existingNumbers.finish();

    if (recordedCount > 0
        && (numberedCount != recordedCount || firstNumber != 1
            || lastNumber != recordedCount)) {
        QSqlQuery clearRecordedNumbers(db);
        if (!clearRecordedNumbers.prepare(QStringLiteral(
                "UPDATE sale_payments SET installment_number = NULL "
                "WHERE financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) "
                "AND paid_date IS NOT NULL AND paid_amount <> 0"))) {
            *failure = clearRecordedNumbers.lastError().text();
            return false;
        }
        clearRecordedNumbers.bindValue(QStringLiteral(":sale_folio"), saleFolio);
        if (!clearRecordedNumbers.exec()) {
            *failure = clearRecordedNumbers.lastError().text();
            return false;
        }
        clearRecordedNumbers.finish();

        QSqlQuery renumberRecorded(db);
        if (!renumberRecorded.prepare(QStringLiteral(
                "WITH numbered_payments AS ("
                "    SELECT id, ROW_NUMBER() OVER (ORDER BY paid_date, id) AS number "
                "    FROM sale_payments "
                "    WHERE financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) "
                "      AND paid_date IS NOT NULL AND paid_amount <> 0"
                ") "
                "UPDATE sale_payments AS payment "
                "SET installment_number = numbered_payments.number "
                "FROM numbered_payments "
                "WHERE payment.id = numbered_payments.id"))) {
            *failure = renumberRecorded.lastError().text();
            return false;
        }
        renumberRecorded.bindValue(QStringLiteral(":sale_folio"), saleFolio);
        if (!renumberRecorded.exec()) {
            *failure = renumberRecorded.lastError().text();
            return false;
        }
        renumberRecorded.finish();
    }

    *number = recordedCount + 1;
    return true;
}

// Pago parcial posterior a la fecha programada. Registra el abono en la fila original,
// capitaliza el remanente y el cargo por atraso en `remaining_balance`, y reparte ese
// saldo entre las mensualidades futuras pendientes. No inserta filas nuevas.
bool recordLatePartialPayment(QSqlDatabase &db,
                              const application::CommercialPaymentDto &payment,
                              domain::UserRole role, int *receiptSaleFolio,
                              int *receiptInstallmentNumber,
                              QString *failure)
{
    if (!failure || !receiptSaleFolio || !receiptInstallmentNumber)
        return false;
    *receiptSaleFolio = 0;
    *receiptInstallmentNumber = 0;
    if (!db.transaction()) {
        *failure = db.lastError().text();
        return false;
    }

    const auto fail = [&db, failure](const QString &message) {
        *failure = message;
        db.rollback();
        return false;
    };
    int installmentNumber = 0;
    if (!nextReceiptInstallmentNumber(db, payment.saleFolio, receiptSaleFolio,
                                      &installmentNumber, failure)) {
        db.rollback();
        return false;
    }
    const QString unavailable = QStringLiteral(
        "La cuota ya fue registrada o dejó de estar disponible. Actualiza el detalle e inténtalo nuevamente.");

    QSqlQuery currentPayment(db);
    if (!currentPayment.prepare(QStringLiteral(
            "SELECT scheduled_date, expected_amount, capital_allocation, "
            "interest_allocation, remaining_balance FROM sale_payments "
            "WHERE id = :id AND financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) "
            "AND paid_date IS NULL AND paid_amount = 0 FOR UPDATE"))) {
        return fail(currentPayment.lastError().text());
    }
    currentPayment.bindValue(QStringLiteral(":id"), payment.folio);
    currentPayment.bindValue(QStringLiteral(":sale_folio"), payment.saleFolio);
    if (!currentPayment.exec())
        return fail(currentPayment.lastError().text());
    if (!currentPayment.next())
        return fail(unavailable);

    const QDate scheduledDate = currentPayment.value(0).toDate();
    const double expectedAmount = currentPayment.value(1).toDouble();
    const double capitalAllocation = currentPayment.value(2).toDouble();
    const double interestAllocation = currentPayment.value(3).toDouble();
    const double remainingBalance = currentPayment.value(4).toDouble();
    currentPayment.finish();

    if (scheduledDate != payment.scheduledDate) {
        return fail(QStringLiteral(
            "La fecha programada de la cuota cambió. Actualiza el detalle e inténtalo nuevamente."));
    }
    if (!(payment.paidDate > scheduledDate))
        return fail(unavailable);

    QSqlQuery financing(db);
    if (!financing.prepare(QStringLiteral(
            "SELECT fin.interest_rate, EXISTS (SELECT 1 FROM sales s "
            "JOIN vehicle_acquisitions acq ON acq.vehicle_folio = s.vehicle_folio "
            "WHERE s.folio = fin.sale_folio) FROM sale_financing fin "
            "WHERE fin.sale_folio = :sale_folio AND fin.is_current"))) {
        return fail(financing.lastError().text());
    }
    financing.bindValue(QStringLiteral(":sale_folio"), payment.saleFolio);
    if (!financing.exec())
        return fail(financing.lastError().text());
    if (!financing.next())
        return fail(QStringLiteral("No se encontró el financiamiento de la venta."));
    const double interestRatePercent = financing.value(0).toDouble();
    const bool includeInterestIva = financing.value(1).toBool();
    financing.finish();

    application::ProportionalPartialPaymentAllocation allocation;
    QString allocationError;
    if (!application::allocateProportionalPartialPayment(
            expectedAmount, payment.paidAmount, capitalAllocation,
            interestAllocation, remainingBalance, includeInterestIva,
            &allocation, &allocationError)) {
        return fail(QStringLiteral("No se pudo distribuir el pago parcial: %1")
                        .arg(allocationError));
    }

    // Los abonos de todos los pagos extraordinarios registrados se incorporan
    // una sola vez al saldo inicial, sin depender de su posición o fecha.
    // El texto de notas también identifica estos pagos en datos previos a la
    // normalización del estado Adelantado.
    QSqlQuery outstandingAdvances(db);
    if (!outstandingAdvances.prepare(QStringLiteral(
            "SELECT id, capital_allocation "
            "FROM sale_payments "
            "WHERE financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) "
            "AND (UPPER(BTRIM(status)) = 'ADELANTADO' "
            "OR notes = 'Pago a Capital Extraordinario') "
            "ORDER BY id FOR UPDATE"))) {
        return fail(outstandingAdvances.lastError().text());
    }
    outstandingAdvances.bindValue(QStringLiteral(":sale_folio"), payment.saleFolio);
    if (!outstandingAdvances.exec())
        return fail(outstandingAdvances.lastError().text());
    QList<application::RecordedAdvanceCapital> advances;
    while (outstandingAdvances.next()) {
        application::RecordedAdvanceCapital advance;
        advance.paymentId = outstandingAdvances.value(0).toInt();
        advance.capitalAllocation = outstandingAdvances.value(1).toDouble();
        advances << advance;
    }
    outstandingAdvances.finish();

    double outstandingBalance = 0.0;
    QString balanceError;
    if (!application::latePartialBalanceIncludingAdvances(
            remainingBalance + capitalAllocation, allocation.paidCapital,
            payment.lateFee, advances, &outstandingBalance, &balanceError)) {
        return fail(QStringLiteral("No se pudo actualizar el saldo insoluto: %1")
                        .arg(balanceError));
    }

    QSqlQuery futurePayments(db);
    if (!futurePayments.prepare(QStringLiteral(
            "SELECT id, expected_amount FROM sale_payments "
            "WHERE financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) AND id <> :id AND paid_date IS NULL "
            "AND paid_amount = 0 AND (scheduled_date > :scheduled_date "
            "OR (scheduled_date = :scheduled_date AND id > :id)) "
            "ORDER BY scheduled_date, id FOR UPDATE"))) {
        return fail(futurePayments.lastError().text());
    }
    futurePayments.bindValue(QStringLiteral(":sale_folio"), payment.saleFolio);
    futurePayments.bindValue(QStringLiteral(":id"), payment.folio);
    futurePayments.bindValue(QStringLiteral(":scheduled_date"), scheduledDate);
    if (!futurePayments.exec())
        return fail(futurePayments.lastError().text());
    QList<int> futureIds;
    qint64 oldFutureExpectedCents = 0;
    while (futurePayments.next()) {
        futureIds << futurePayments.value(0).toInt();
        oldFutureExpectedCents += qRound64(futurePayments.value(1).toDouble() * 100.0);
    }
    futurePayments.finish();

    QList<application::RecalculatedInstallment> recalculated;
    if (!futureIds.isEmpty() && outstandingBalance > 0.0) {
        QString recalculationError;
        if (!application::recalculateRemainingInstallments(
                outstandingBalance, futureIds.size(), interestRatePercent,
                includeInterestIva, &recalculated, &recalculationError)) {
            return fail(recalculationError);
        }
    }

    qint64 newFutureExpectedCents = 0;
    for (const application::RecalculatedInstallment &installment : recalculated)
        newFutureExpectedCents += qRound64(installment.expectedAmount * 100.0);
    const double finalPriceDelta = recalculated.isEmpty()
                                       ? 0.0
                                       : static_cast<double>(newFutureExpectedCents - oldFutureExpectedCents) / 100.0;

    QSqlQuery update(db);
    if (!update.prepare(QStringLiteral(
            "UPDATE sale_payments "
            "SET paid_date = :paid_date, paid_amount = :paid_amount, "
            "late_fee = :late_fee, payment_method = :payment_method, "
            "status = 'Parcial', is_partial = TRUE, "
            "capital_allocation = :capital_allocation, "
            "interest_allocation = :interest_allocation, "
            "interest_iva_allocation = :interest_iva_allocation, "
            "remaining_balance = :remaining_balance, "
            "is_waived = CASE WHEN :can_update_waiver "
            "THEN :is_waived ELSE is_waived END, "
            "reference_number = :reference_number, notes = :notes, "
            "installment_number = :installment_number "
            "WHERE id = :id AND financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) "
            "AND paid_date IS NULL AND paid_amount = 0"))) {
        return fail(update.lastError().text());
    }
    update.bindValue(QStringLiteral(":paid_date"), payment.paidDate);
    update.bindValue(QStringLiteral(":paid_amount"), payment.paidAmount);
    update.bindValue(QStringLiteral(":late_fee"), payment.lateFee);
    update.bindValue(QStringLiteral(":payment_method"), nullIfEmpty(payment.paymentMethod));
    update.bindValue(QStringLiteral(":capital_allocation"), allocation.paidCapital);
    update.bindValue(QStringLiteral(":interest_allocation"), allocation.paidInterest);
    update.bindValue(QStringLiteral(":interest_iva_allocation"),
                     includeInterestIva ? QVariant(allocation.paidInterestIva) : QVariant());
    update.bindValue(QStringLiteral(":remaining_balance"), outstandingBalance);
    update.bindValue(QStringLiteral(":can_update_waiver"),
                     role == domain::UserRole::Admin);
    update.bindValue(QStringLiteral(":is_waived"), payment.waived);
    update.bindValue(QStringLiteral(":reference_number"),
                     nullIfEmpty(payment.referenceNumber));
    update.bindValue(QStringLiteral(":notes"), nullIfEmpty(payment.notes));
    update.bindValue(QStringLiteral(":installment_number"), installmentNumber);
    update.bindValue(QStringLiteral(":id"), payment.folio);
    update.bindValue(QStringLiteral(":sale_folio"), payment.saleFolio);
    if (!update.exec())
        return fail(update.lastError().text());
    if (update.numRowsAffected() != 1)
        return fail(unavailable);

    if (!recalculated.isEmpty()) {
        QSqlQuery future(db);
        if (!future.prepare(QStringLiteral(
                "UPDATE sale_payments "
                "SET expected_amount = :expected_amount, "
                "capital_allocation = :capital_allocation, "
                "interest_allocation = :interest_allocation, "
                "interest_iva_allocation = :interest_iva_allocation, "
                "remaining_balance = :remaining_balance "
                "WHERE id = :id AND financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) "
                "AND paid_date IS NULL AND paid_amount = 0"))) {
            return fail(future.lastError().text());
        }
        for (qsizetype index = 0; index < recalculated.size(); ++index) {
            const application::RecalculatedInstallment &installment =
                recalculated.at(index);
            future.bindValue(QStringLiteral(":expected_amount"),
                             installment.expectedAmount);
            future.bindValue(QStringLiteral(":capital_allocation"),
                             installment.capitalAllocation);
            future.bindValue(QStringLiteral(":interest_allocation"),
                             installment.interestAllocation);
            future.bindValue(QStringLiteral(":interest_iva_allocation"),
                             includeInterestIva
                                 ? QVariant(installment.interestIvaAllocation)
                                 : QVariant());
            future.bindValue(QStringLiteral(":remaining_balance"),
                             installment.remainingBalance);
            future.bindValue(QStringLiteral(":id"), futureIds.at(index));
            future.bindValue(QStringLiteral(":sale_folio"), payment.saleFolio);
            if (!future.exec())
                return fail(future.lastError().text());
            if (future.numRowsAffected() != 1)
                return fail(unavailable);
        }
    }

    // El saldo por cobrar se calcula como precio final - enganche - pagos.
    // Ajustar el precio final sólo por la variación de las mensualidades
    // recalculadas evita duplicar los remanentes de pagos anticipados.
    QSqlQuery updateFinancing(db);
    if (!updateFinancing.prepare(QStringLiteral(
            "UPDATE sale_financing fin "
            "SET final_calculated_price = fin.final_calculated_price + :delta "
            "WHERE fin.sale_folio = :sale_folio AND fin.is_current"))) {
        return fail(updateFinancing.lastError().text());
    }
    updateFinancing.bindValue(QStringLiteral(":delta"), finalPriceDelta);
    updateFinancing.bindValue(QStringLiteral(":sale_folio"), payment.saleFolio);
    if (!updateFinancing.exec())
        return fail(updateFinancing.lastError().text());

    if (!db.commit())
        return fail(db.lastError().text());
    *receiptInstallmentNumber = installmentNumber;
    return true;
}

} // namespace

SqlCommercial::SqlCommercial(ConnectionPool &pool)
    : m_pool(pool)
{
}

QList<application::CommercialSaleDto> SqlCommercial::search(
    const application::CommercialFilterDto &filter, QString *error)
{
    QList<application::CommercialSaleDto> rows;
    QString failure;
    {
        ConnectionPool::Handle handle = m_pool.acquire();
        QSqlDatabase &db = handle.database();
        QSqlQuery query(db);

        if (!db.isOpen()) {
            failure = db.lastError().text();
        } else {
            QString sql = QString::fromLatin1(kSalesSelect);
            QStringList clauses;
            if (filter.month)
                clauses << QStringLiteral("EXTRACT(MONTH FROM s.sale_date) = :month");
            if (filter.year)
                clauses << QStringLiteral("EXTRACT(YEAR FROM s.sale_date) = :year");
            if (!filter.collectionsMode && !filter.paymentType.isEmpty())
                clauses << QStringLiteral("s.payment_type = :payment_type");
            if (!filter.searchText.trimmed().isEmpty() && filter.collectionsMode)
                clauses << QStringLiteral("buyer.full_name ILIKE :search_buyer");
            else if (!filter.searchText.trimmed().isEmpty())
                clauses << QStringLiteral(
                    "(CAST(s.folio AS TEXT) ILIKE :search_folio "
                    "OR buyer.full_name ILIKE :search_buyer "
                    "OR v.model ILIKE :search_model)");

            if (filter.collectionsMode)
                clauses << QStringLiteral("s.status IN ('Por Cobrar', 'Atrasado')");

            if (!clauses.isEmpty())
                sql += QStringLiteral("\n WHERE ") + clauses.join(QStringLiteral("\n   AND "));
            sql += QStringLiteral("\n ORDER BY s.sale_date DESC, s.folio DESC");

            if (!query.prepare(sql)) {
                failure = query.lastError().text();
            } else {
                if (filter.month)
                    query.bindValue(QStringLiteral(":month"), *filter.month);
                if (filter.year)
                    query.bindValue(QStringLiteral(":year"), *filter.year);
                if (!filter.collectionsMode && !filter.paymentType.isEmpty())
                    query.bindValue(QStringLiteral(":payment_type"), filter.paymentType);
                if (!filter.searchText.trimmed().isEmpty()) {
                    const QString pattern = QLatin1Char('%') + filter.searchText.trimmed()
                    + QLatin1Char('%');
                    query.bindValue(QStringLiteral(":search_buyer"), pattern);
                    if (!filter.collectionsMode) {
                        query.bindValue(QStringLiteral(":search_folio"), pattern);
                        query.bindValue(QStringLiteral(":search_model"), pattern);
                    }
                }

                if (!query.exec()) {
                    failure = query.lastError().text();
                } else {
                    while (query.next()) {
                        application::CommercialSaleDto sale;
                        sale.folio = query.value(ColFolio).toInt();
                        sale.saleDate = query.value(ColSaleDate).toDate();
                        sale.buyerName = query.value(ColBuyerName).toString();
                        sale.model = query.value(ColModel).toString();
                        sale.yearModel = query.value(ColYearModel).toInt();
                        sale.paymentType = query.value(ColPaymentType).toString();
                        sale.totalAmount = query.value(ColTotalAmount).toDouble();
                        sale.status = query.value(ColStatus).toString();
                        sale.paidAmount = query.value(ColPaidAmount).toDouble();
                        sale.balanceDue = query.value(ColBalanceDue).toDouble();
                        rows << sale;
                    }
                }
            }
        }
    }

    if (!failure.isEmpty()) {
        m_pool.discardThreadConnection();
        if (error)
            *error = failure;
    } else if (error) {
        error->clear();
    }
    return rows;
}

application::CommercialSaleDetailsDto SqlCommercial::saleDetails(int folio, QString *error)
{
    application::CommercialSaleDetailsDto sale;
    QString failure;
    {
        ConnectionPool::Handle handle = m_pool.acquire();
        QSqlDatabase &db = handle.database();
        if (!db.isOpen()) {
            failure = db.lastError().text();
        } else {
            QSqlQuery detailsQuery(db);
            if (!detailsQuery.prepare(QString::fromLatin1(kSaleDetailsSelect))) {
                failure = detailsQuery.lastError().text();
            } else {
                detailsQuery.bindValue(QStringLiteral(":folio"), folio);
                if (!detailsQuery.exec()) {
                    failure = detailsQuery.lastError().text();
                } else if (!detailsQuery.next()) {
                    failure = QStringLiteral("No existe una venta con folio %1.").arg(folio);
                } else {
                    sale.folio = detailsQuery.value(DetailsFolio).toInt();
                    sale.saleDate = detailsQuery.value(DetailsSaleDate).toDate();
                    sale.buyerName = detailsQuery.value(DetailsBuyerName).toString();
                    sale.vehicleName = detailsQuery.value(DetailsVehicleName).toString();
                    sale.totalAmount = detailsQuery.value(DetailsTotalAmount).toDouble();
                    sale.downPayment = detailsQuery.value(DetailsDownPayment).toDouble();
                    sale.amountToFinance = detailsQuery.value(DetailsAmountToFinance).toDouble();
                    sale.paidAmount = detailsQuery.value(DetailsPaidAmount).toDouble();
                    sale.capitalPaid = detailsQuery.value(DetailsCapitalPaid).toDouble();
                    sale.interestPaid = detailsQuery.value(DetailsInterestPaid).toDouble();
                    sale.interestIvaPaid = detailsQuery.value(DetailsInterestIvaPaid).toDouble();
                    sale.additionalInterestPaid = detailsQuery.value(DetailsAdditionalInterestPaid).toDouble();
                    sale.balanceDue = detailsQuery.value(DetailsBalanceDue).toDouble();
                    sale.paidInstallments =
                        detailsQuery.value(DetailsPaidInstallments).toInt();
                    sale.expectedInstallments =
                        detailsQuery.value(DetailsExpectedInstallments).toInt();
                    sale.originalDueAmount =
                        detailsQuery.value(DetailsOriginalDueAmount).toDouble();
                    sale.buyerAddress =
                        detailsQuery.value(DetailsBuyerAddress).toString();
                    sale.buyerPopulation =
                        detailsQuery.value(DetailsBuyerPopulation).toString();
                    sale.guarantorName =
                        detailsQuery.value(DetailsGuarantorName).toString();
                    sale.guarantorAddress =
                        detailsQuery.value(DetailsGuarantorAddress).toString();
                    sale.guarantorPopulation =
                        detailsQuery.value(DetailsGuarantorPopulation).toString();
                    sale.guarantorPhone =
                        detailsQuery.value(DetailsGuarantorPhone).toString();
                    sale.vehicleAcquired =
                        detailsQuery.value(DetailsVehicleAcquired).toBool();

                    QSqlQuery paymentsQuery(db);
                    if (!paymentsQuery.prepare(QString::fromLatin1(kSalePaymentsSelect))) {
                        failure = paymentsQuery.lastError().text();
                    } else {
                        paymentsQuery.bindValue(QStringLiteral(":folio"), folio);
                        if (!paymentsQuery.exec())
                            failure = paymentsQuery.lastError().text();
                        while (failure.isEmpty() && paymentsQuery.next()) {
                            application::CommercialPaymentDto payment;
                            payment.folio = paymentsQuery.value(PaymentFolio).toInt();
                            payment.saleFolio =
                                paymentsQuery.value(PaymentSaleFolio).toInt();
                            payment.lateFee = paymentsQuery.value(PaymentLateFee).toDouble();
                            payment.status = paymentsQuery.value(PaymentStatus).toString();
                            payment.referenceNumber =
                                paymentsQuery.value(PaymentReferenceNumber).toString();
                            payment.installmentNumber =
                                paymentsQuery.value(PaymentInstallment).toInt();
                            payment.paymentMethod = paymentsQuery.value(PaymentMethod).toString();
                            payment.scheduledDate =
                                paymentsQuery.value(PaymentScheduledDate).toDate();
                            payment.paidDate = paymentsQuery.value(PaymentPaidDate).toDate();
                            payment.expectedAmount =
                                paymentsQuery.value(PaymentExpectedAmount).toDouble();
                            payment.paidAmount = paymentsQuery.value(PaymentAmount).toDouble();
                            payment.capitalAllocation =
                                paymentsQuery.value(PaymentCapital).toDouble();
                            payment.interestAllocation =
                                paymentsQuery.value(PaymentInterest).toDouble();
                            payment.hasInterestIvaAllocation =
                                !paymentsQuery.value(PaymentInterestIva).isNull();
                            payment.interestIvaAllocation =
                                paymentsQuery.value(PaymentInterestIva).toDouble();
                            payment.isExtraordinary =
                                paymentsQuery.value(PaymentExtraordinary).toBool();
                            payment.remainingBalance =
                                paymentsQuery.value(PaymentRemainingBalance).toDouble();
                            payment.vehicleAcquired = sale.vehicleAcquired;
                            payment.isPartial =
                                paymentsQuery.value(PaymentPartial).toBool();
                            payment.waived = paymentsQuery.value(PaymentWaived).toBool();
                            payment.notes = paymentsQuery.value(PaymentNotes).toString();
                            payment.lateFee = paymentsQuery.value(PaymentLateFee).toDouble();
                            payment.status = paymentsQuery.value(PaymentStatus).toString();
                            sale.payments << payment;
                        }
                    }
                }
            }
        }
    }

    if (!failure.isEmpty()) {
        m_pool.discardThreadConnection();
        if (error)
            *error = failure;
    } else if (error) {
        error->clear();
    }
    return sale;
}

application::CommercialPaymentLookupResultDto SqlCommercial::nextUnpaidPayment(int saleFolio)
{
    application::CommercialPaymentLookupResultDto result;
    QString failure;
    {
        ConnectionPool::Handle handle = m_pool.acquire();
        QSqlDatabase &db = handle.database();
        if (!db.isOpen()) {
            failure = db.lastError().text();
        } else {
            QSqlQuery query(db);
            if (!query.prepare(QString::fromLatin1(kNextUnpaidPaymentSelect))) {
                failure = query.lastError().text();
            } else {
                query.bindValue(QStringLiteral(":sale_folio"), saleFolio);
                if (!query.exec()) {
                    failure = query.lastError().text();
                } else if (query.next()) {
                    result.found = true;
                    result.payment.folio = query.value(0).toInt();
                    result.payment.saleFolio = query.value(1).toInt();
                    result.payment.installmentNumber = query.value(2).toInt();
                    result.payment.scheduledDate = query.value(3).toDate();
                    result.payment.expectedAmount = query.value(4).toDouble();
                    result.payment.capitalAllocation = query.value(5).toDouble();
                    result.payment.interestAllocation = query.value(6).toDouble();
                    result.payment.remainingBalance = query.value(7).toDouble();
                    result.payment.vehicleAcquired = query.value(8).toBool();
                }
            }
        }
    }

    if (!failure.isEmpty()) {
        m_pool.discardThreadConnection();
        result.errorMessage = failure;
        result.found = false;
    }
    return result;
}

application::CommercialSaleRegistrationDetailsDto SqlCommercial::saleRegistrationDetails(
    int folio, QString *error)
{
    application::CommercialSaleRegistrationDetailsDto result;
    QString failure;
    {
        ConnectionPool::Handle handle = m_pool.acquire();
        QSqlDatabase &db = handle.database();
        if (!db.isOpen()) {
            failure = db.lastError().text();
        } else {
            QSqlQuery saleQuery(db);
            if (!saleQuery.prepare(QString::fromLatin1(kSaleRegistrationDetailsSelect))) {
                failure = saleQuery.lastError().text();
            } else {
                saleQuery.bindValue(QStringLiteral(":folio"), folio);
                if (!saleQuery.exec()) {
                    failure = saleQuery.lastError().text();
                } else if (!saleQuery.next()) {
                    failure = QStringLiteral("No existe una venta con folio %1.").arg(folio);
                } else {
                    const auto paymentType = domain::paymentTypeFromDb(
                        saleQuery.value(RegistrationPaymentType).toString());
                    if (!paymentType) {
                        failure = QStringLiteral("La venta %1 tiene un tipo de pago inválido.")
                                      .arg(folio);
                    } else {
                        result.folio = saleQuery.value(RegistrationFolio).toInt();
                        application::SaleRegistrationDto &registration = result.registration;
                        registration.saleDate = saleQuery.value(RegistrationSaleDate).toDate();
                        registration.paymentType = *paymentType;
                        registration.subtotal = saleQuery.value(RegistrationSubtotal).toDouble();
                        registration.iva = saleQuery.value(RegistrationIva).toDouble();
                        registration.totalAmount = saleQuery.value(RegistrationTotal).toDouble();
                        registration.observations =
                            saleQuery.value(RegistrationObservations).toString();

                        if (*paymentType == domain::PaymentType::Contado
                            && !saleQuery.value(RegistrationPaymentMethod).isNull()
                            && !saleQuery.value(RegistrationPaymentMethod).toString().isEmpty()) {
                            registration.paymentMethod = domain::paymentMethodFromDb(
                                saleQuery.value(RegistrationPaymentMethod).toString());
                            if (!registration.paymentMethod) {
                                failure = QStringLiteral(
                                              "La venta %1 tiene un método de pago inválido.")
                                              .arg(folio);
                            }
                        }

                        result.vehicle.folio = saleQuery.value(RegistrationVehicleFolio).toInt();
                        result.vehicle.brandName =
                            saleQuery.value(RegistrationVehicleBrand).toString();
                        result.vehicle.model = saleQuery.value(RegistrationVehicleModel).toString();
                        result.vehicle.yearModel =
                            saleQuery.value(RegistrationVehicleYear).toInt();
                        result.vehicle.salePrice =
                            saleQuery.value(RegistrationVehiclePrice).toDouble();
                        result.vehicle.serialNumber =
                            saleQuery.value(RegistrationVehicleSerial).toString();
                        result.vehicle.motorNumber =
                            saleQuery.value(RegistrationVehicleMotor).toString();
                        result.vehicle.plates =
                            saleQuery.value(RegistrationVehiclePlates).toString();
                        result.vehicle.color =
                            saleQuery.value(RegistrationVehicleColor).toString();
                        const auto acquisitionType = domain::acquisitionTypeFromDb(
                            saleQuery.value(RegistrationVehicleAcquisitionType).toString());
                        if (acquisitionType)
                            result.vehicle.acquisitionType = *acquisitionType;
                        result.vehicle.maintenanceCost =
                            saleQuery.value(RegistrationVehicleMaintenanceCost).toDouble();

                        result.vendor.displayName =
                            saleQuery.value(RegistrationVendorName).toString();
                        result.vendor.username =
                            saleQuery.value(RegistrationVendorUsername).toString();
                        result.vendor.id = saleQuery.value(RegistrationVendorId).toInt();

                        registration.vehicleFolio = result.vehicle.folio;
                        registration.buyer.counterpartyId =
                            saleQuery.value(RegistrationBuyerId).toInt();
                        registration.buyer.fullName =
                            saleQuery.value(RegistrationBuyerName).toString();
                        registration.buyer.nationalId =
                            saleQuery.value(RegistrationBuyerNationalId).toString();
                        registration.buyer.streetAddress =
                            saleQuery.value(RegistrationBuyerAddress).toString();
                        registration.buyer.suburb =
                            saleQuery.value(RegistrationBuyerSuburb).toString();
                        registration.buyer.locality =
                            saleQuery.value(RegistrationBuyerLocality).toString();
                        registration.buyer.state =
                            saleQuery.value(RegistrationBuyerState).toString();
                        registration.buyer.postalCode =
                            saleQuery.value(RegistrationBuyerPostalCode).toString();
                        registration.buyer.phone =
                            saleQuery.value(RegistrationBuyerPhone).toString();
                        registration.buyer.email =
                            saleQuery.value(RegistrationBuyerEmail).toString();

                        if (!saleQuery.value(RegistrationDownPayment).isNull()) {
                            application::SaleFinancingDto financing;
                            financing.downPayment =
                                saleQuery.value(RegistrationDownPayment).toDouble();
                            financing.downPaymentMethod = domain::paymentMethodFromDb(
                                saleQuery.value(RegistrationDownPaymentMethod).toString());
                            financing.amountToFinance =
                                saleQuery.value(RegistrationAmountToFinance).toDouble();
                            financing.interestRatePercent =
                                saleQuery.value(RegistrationInterestRate).toDouble();
                            financing.monthsTerm =
                                saleQuery.value(RegistrationMonthsTerm).toInt();
                            financing.monthlyPayment =
                                saleQuery.value(RegistrationMonthlyPayment).toDouble();
                            financing.finalPrice =
                                saleQuery.value(RegistrationFinalPrice).toDouble();

                            if (!saleQuery.value(RegistrationGuarantorId).isNull()) {
                                application::SaleBuyerDto guarantor;
                                guarantor.counterpartyId =
                                    saleQuery.value(RegistrationGuarantorId).toInt();
                                guarantor.fullName =
                                    saleQuery.value(RegistrationGuarantorName).toString();
                                guarantor.nationalId =
                                    saleQuery.value(RegistrationGuarantorNationalId).toString();
                                guarantor.streetAddress =
                                    saleQuery.value(RegistrationGuarantorAddress).toString();
                                guarantor.suburb =
                                    saleQuery.value(RegistrationGuarantorSuburb).toString();
                                guarantor.locality =
                                    saleQuery.value(RegistrationGuarantorLocality).toString();
                                guarantor.state =
                                    saleQuery.value(RegistrationGuarantorState).toString();
                                guarantor.postalCode =
                                    saleQuery.value(RegistrationGuarantorPostalCode).toString();
                                guarantor.phone =
                                    saleQuery.value(RegistrationGuarantorPhone).toString();
                                guarantor.email =
                                    saleQuery.value(RegistrationGuarantorEmail).toString();
                                financing.guarantor = guarantor;
                            }

                            QSqlQuery installmentsQuery(db);
                            if (!installmentsQuery.prepare(QStringLiteral(
                                    "SELECT installment_number, scheduled_date, expected_amount, "
                                    "capital_allocation, interest_allocation, remaining_balance, "
                                    "paid_amount, late_fee, paid_date, status, is_extraordinary, interest_iva_allocation "
                                    "FROM sale_payments WHERE financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :folio AND is_current) "
                                    "ORDER BY scheduled_date, id"))) {
                                failure = installmentsQuery.lastError().text();
                            } else {
                                installmentsQuery.bindValue(QStringLiteral(":folio"), folio);
                                if (!installmentsQuery.exec()) {
                                    failure = installmentsQuery.lastError().text();
                                } else {
                                    int displayNumber = 1;
                                    while (installmentsQuery.next()) {
                                        application::SaleInstallmentDto installment;
                                        installment.number = displayNumber++;
                                        installment.dueDate = installmentsQuery.value(1).toDate();
                                        installment.expectedAmount =
                                            installmentsQuery.value(2).toDouble();
                                        installment.capitalAllocation =
                                            installmentsQuery.value(3).toDouble();
                                        installment.interestAllocation =
                                            installmentsQuery.value(4).toDouble();
                                        installment.remainingBalance =
                                            installmentsQuery.value(5).toDouble();
                                        installment.paidAmount = installmentsQuery.value(6).toDouble();
                                        installment.lateFee = installmentsQuery.value(7).toDouble();
                                        installment.paidDate = installmentsQuery.value(8).toDate();
                                        installment.status = installmentsQuery.value(9).toString();
                                        installment.isExtraordinary = installmentsQuery.value(10).toBool();
                                        installment.interestIvaAllocation = installmentsQuery.value(11).toDouble();
                                        financing.installments << installment;
                                    }
                                }
                            }
                            registration.financing = financing;
                        }
                    }
                }
            }
        }
    }

    if (!failure.isEmpty()) {
        m_pool.discardThreadConnection();
        if (error)
            *error = failure;
    } else if (error) {
        error->clear();
    }
    return result;
}

bool SqlCommercial::updatePaymentWaiver(int paymentFolio, bool waived,
                                        domain::UserRole role, QString *error)
{
    if (role != domain::UserRole::Admin) {
        if (error)
            *error = QStringLiteral("Solo un Administrador puede modificar condonaciones.");
        return false;
    }

    QString failure;
    bool updated = false;
    {
        ConnectionPool::Handle handle = m_pool.acquire();
        QSqlDatabase &db = handle.database();
        if (!db.isOpen()) {
            failure = db.lastError().text();
        } else {
            QSqlQuery query(db);
            if (!query.prepare(QStringLiteral(
                    "UPDATE sale_payments SET is_waived = :waived WHERE id = :payment_folio AND financing_id IN (SELECT financing_id FROM sale_financing WHERE is_current)"))) {
                failure = query.lastError().text();
            } else {
                query.bindValue(QStringLiteral(":waived"), waived);
                query.bindValue(QStringLiteral(":payment_folio"), paymentFolio);
                if (!query.exec()) {
                    failure = query.lastError().text();
                } else if (query.numRowsAffected() == 0) {
                    failure = QStringLiteral("No existe un pago con folio %1.").arg(paymentFolio);
                } else {
                    updated = true;
                }
            }
        }
    }

    if (!failure.isEmpty()) {
        m_pool.discardThreadConnection();
        if (error)
            *error = failure;
    } else if (error) {
        error->clear();
    }
    return updated;
}

bool SqlCommercial::updatePaymentStatusesForSchedule(int saleFolio,
                                                     const QDate &currentDate,
                                                     QString *error)
{
    QString failure;
    bool updated = false;
    {
        ConnectionPool::Handle handle = m_pool.acquire();
        QSqlDatabase &db = handle.database();
        if (!db.isOpen()) {
            failure = db.lastError().text();
        } else {
            QSqlQuery query(db);
            if (!query.prepare(QStringLiteral(
                    "UPDATE sale_payments SET status = 'Atrasado' "
                    "WHERE financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) "
                    "AND scheduled_date < :current_date "
                    "AND paid_date IS NULL AND paid_amount = 0 "
                    "AND status IN ('Pendiente', 'Atrasado')"))) {
                failure = query.lastError().text();
            } else {
                query.bindValue(QStringLiteral(":sale_folio"), saleFolio);
                query.bindValue(QStringLiteral(":current_date"), currentDate);
                if (!query.exec())
                    failure = query.lastError().text();
                else
                    updated = true;
            }
        }
    }

    if (!failure.isEmpty())
        m_pool.discardThreadConnection();
    if (error)
        *error = failure;
    return updated;
}

bool SqlCommercial::recordPayment(const application::CommercialPaymentDto &payment,
                                  domain::UserRole role,
                                  int *receiptSaleFolio,
                                  int *receiptInstallmentNumber,
                                  QString *error)
{
    if (!receiptSaleFolio || !receiptInstallmentNumber) {
        if (error)
            *error = QStringLiteral("No se pudieron devolver los datos asignados al recibo.");
        return false;
    }
    *receiptSaleFolio = 0;
    *receiptInstallmentNumber = 0;
    const bool latePartialPayment =
        payment.isPartial && payment.scheduledDate.isValid()
        && payment.paidDate > payment.scheduledDate;
    if (latePartialPayment) {
        QString failure;
        bool updated = false;
        {
            ConnectionPool::Handle handle = m_pool.acquire();
            QSqlDatabase &db = handle.database();
            if (!db.isOpen())
                failure = db.lastError().text();
            else
                updated = recordLatePartialPayment(
                    db, payment, role, receiptSaleFolio,
                    receiptInstallmentNumber, &failure);
        }
        if (!failure.isEmpty())
            m_pool.discardThreadConnection();
        if (error)
            *error = failure;
        return updated;
    }

    const bool earlyPartialPayment =
        payment.isPartial && payment.scheduledDate.isValid()
        && payment.scheduledDate > payment.paidDate;
    if (earlyPartialPayment) {
        QString failure;
        bool updated = false;
        {
            ConnectionPool::Handle handle = m_pool.acquire();
            QSqlDatabase &db = handle.database();
            int installmentNumber = 0;
            int recordedSaleFolio = 0;
            if (!db.isOpen()) {
                failure = db.lastError().text();
            } else if (!db.transaction()) {
                failure = db.lastError().text();
            } else if (!nextReceiptInstallmentNumber(
                           db, payment.saleFolio, &recordedSaleFolio,
                           &installmentNumber, &failure)) {
                db.rollback();
            } else {
                QSqlQuery currentPayment(db);
                if (!currentPayment.prepare(QStringLiteral(
                        "SELECT scheduled_date, expected_amount, capital_allocation, "
                        "interest_allocation, remaining_balance, EXISTS ("
                        "SELECT 1 FROM sales s "
                        "JOIN vehicle_acquisitions acq ON acq.vehicle_folio = s.vehicle_folio "
                        "WHERE s.folio = (SELECT sale_folio FROM sale_financing WHERE financing_id = sale_payments.financing_id)) "
                        "FROM sale_payments WHERE id = :id AND financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) "
                        "AND paid_date IS NULL AND paid_amount = 0 FOR UPDATE"))) {
                    failure = currentPayment.lastError().text();
                } else {
                    currentPayment.bindValue(QStringLiteral(":id"), payment.folio);
                    currentPayment.bindValue(QStringLiteral(":sale_folio"), payment.saleFolio);
                    if (!currentPayment.exec()) {
                        failure = currentPayment.lastError().text();
                    } else if (!currentPayment.next()) {
                        failure = QStringLiteral(
                            "La cuota ya fue registrada o dejó de estar disponible. Actualiza el detalle e inténtalo nuevamente.");
                    } else {
                        const QDate scheduledDate = currentPayment.value(0).toDate();
                        const double expectedAmount = currentPayment.value(1).toDouble();
                        const double capitalAllocation = currentPayment.value(2).toDouble();
                        const double interestAllocation = currentPayment.value(3).toDouble();
                        const double remainingBalance = currentPayment.value(4).toDouble();
                        const bool vehicleAcquired = currentPayment.value(5).toBool();
                        currentPayment.finish();

                        if (scheduledDate != payment.scheduledDate) {
                            failure = QStringLiteral(
                                "La fecha programada de la cuota cambió. Actualiza el detalle e inténtalo nuevamente.");
                        } else {
                            application::ProportionalPartialPaymentAllocation allocation;
                            if (!application::allocateProportionalPartialPayment(
                                    expectedAmount, payment.paidAmount, capitalAllocation,
                                    interestAllocation, remainingBalance, vehicleAcquired,
                                    &allocation,
                                    &failure)) {
                                if (!failure.isEmpty())
                                    failure = QStringLiteral(
                                                  "No se pudo distribuir el pago parcial: %1")
                                                  .arg(failure);
                            } else {
                                QSqlQuery update(db);
                                if (!update.prepare(QStringLiteral(
                                        "UPDATE sale_payments "
                                        "SET paid_date = :paid_date, paid_amount = :paid_amount, "
                                        "late_fee = :late_fee, payment_method = :payment_method, "
                                        "status = 'Parcial', is_partial = TRUE, "
                                        "capital_allocation = :capital_allocation, "
                                        "interest_allocation = :interest_allocation, "
                                        "remaining_balance = :remaining_balance, "
                                        "is_waived = CASE WHEN :can_update_waiver "
                                        "THEN :is_waived ELSE is_waived END, "
                                        "reference_number = :reference_number, notes = :notes, "
                                        "installment_number = :installment_number "
                                        "WHERE id = :id AND financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) "
                                        "AND paid_date IS NULL AND paid_amount = 0"))) {
                                    failure = update.lastError().text();
                                } else {
                                    update.bindValue(QStringLiteral(":paid_date"),
                                                     payment.paidDate);
                                    update.bindValue(QStringLiteral(":paid_amount"),
                                                     payment.paidAmount);
                                    update.bindValue(QStringLiteral(":late_fee"), payment.lateFee);
                                    update.bindValue(
                                        QStringLiteral(":payment_method"),
                                        payment.paymentMethod.trimmed().isEmpty()
                                            ? QVariant()
                                            : QVariant(payment.paymentMethod.trimmed()));
                                    update.bindValue(QStringLiteral(":capital_allocation"),
                                                     allocation.paidCapital);
                                    update.bindValue(QStringLiteral(":interest_allocation"),
                                                     allocation.paidInterest);
                                    update.bindValue(QStringLiteral(":remaining_balance"),
                                                     allocation.remainingBalance);
                                    update.bindValue(QStringLiteral(":can_update_waiver"),
                                                     role == domain::UserRole::Admin);
                                    update.bindValue(QStringLiteral(":is_waived"), payment.waived);
                                    update.bindValue(
                                        QStringLiteral(":reference_number"),
                                        payment.referenceNumber.trimmed().isEmpty()
                                            ? QVariant()
                                            : QVariant(payment.referenceNumber.trimmed()));
                                    update.bindValue(
                                        QStringLiteral(":notes"),
                                        payment.notes.trimmed().isEmpty()
                                            ? QVariant()
                                            : QVariant(payment.notes.trimmed()));
                                    update.bindValue(QStringLiteral(":installment_number"),
                                                     installmentNumber);
                                    update.bindValue(QStringLiteral(":id"), payment.folio);
                                    update.bindValue(QStringLiteral(":sale_folio"),
                                                     payment.saleFolio);
                                    if (!update.exec()) {
                                        failure = update.lastError().text();
                                    } else if (update.numRowsAffected() != 1) {
                                        failure = QStringLiteral(
                                            "La cuota ya fue registrada o dejó de estar disponible. Actualiza el detalle e inténtalo nuevamente.");
                                    } else {
                                        QSqlQuery remainder(db);
                                        if (!remainder.prepare(QStringLiteral(
                                                "INSERT INTO sale_payments "
                                                "(financing_id, installment_number, scheduled_date, "
                                                "expected_amount, paid_date, paid_amount, "
                                                "capital_allocation, interest_allocation, "
                                                "remaining_balance, late_fee, status, is_partial, "
                                                "is_waived, payment_method, reference_number, notes) "
                                                "VALUES ((SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current), NULL, :scheduled_date, "
                                                ":expected_amount, NULL, 0, :capital_allocation, "
                                                ":interest_allocation, :remaining_balance, 0, "
                                                "'Pendiente', FALSE, FALSE, NULL, NULL, NULL)"))) {
                                            failure = remainder.lastError().text();
                                        } else {
                                            remainder.bindValue(QStringLiteral(":sale_folio"),
                                                                payment.saleFolio);
                                            remainder.bindValue(
                                                QStringLiteral(":scheduled_date"),
                                                payment.scheduledDate);
                                            remainder.bindValue(
                                                QStringLiteral(":expected_amount"),
                                                allocation.remainingExpectedAmount);
                                            remainder.bindValue(
                                                QStringLiteral(":capital_allocation"),
                                                allocation.remainingCapital);
                                            remainder.bindValue(
                                                QStringLiteral(":interest_allocation"),
                                                allocation.remainingInterest);
                                            remainder.bindValue(
                                                QStringLiteral(":remaining_balance"),
                                                allocation.remainderRemainingBalance);
                                            if (!remainder.exec()) {
                                                failure = remainder.lastError().text();
                                            } else {
                                                updated = true;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                if (failure.isEmpty() && !db.commit())
                    failure = db.lastError().text();
                if (!failure.isEmpty()) {
                    db.rollback();
                    updated = false;
                }
                if (updated) {
                    *receiptSaleFolio = recordedSaleFolio;
                    *receiptInstallmentNumber = installmentNumber;
                }
            }
        }

        if (!failure.isEmpty())
            m_pool.discardThreadConnection();
        if (error)
            *error = failure;
        return updated;
    }

    constexpr auto sql = R"SQL(
UPDATE sale_payments
   SET paid_date = :paid_date,
       paid_amount = :paid_amount,
       late_fee = :late_fee,
       payment_method = :payment_method,
       status = :status,
       is_partial = :is_partial,
       capital_allocation = :capital_allocation,
       is_waived = CASE WHEN :can_update_waiver THEN :is_waived ELSE is_waived END,
       reference_number = :reference_number,
       notes = :notes,
       installment_number = :installment_number
 WHERE id = :id
   AND financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current)
   AND paid_date IS NULL
   AND paid_amount = 0
)SQL";

    QString failure;
    bool updated = false;
    {
        ConnectionPool::Handle handle = m_pool.acquire();
        QSqlDatabase &db = handle.database();
        int installmentNumber = 0;
        int recordedSaleFolio = 0;
        if (!db.isOpen()) {
            failure = db.lastError().text();
        } else if (!db.transaction()) {
            failure = db.lastError().text();
        } else if (!nextReceiptInstallmentNumber(
                       db, payment.saleFolio, &recordedSaleFolio,
                       &installmentNumber, &failure)) {
            db.rollback();
        } else {
            QSqlQuery query(db);
            if (!query.prepare(QString::fromLatin1(sql))) {
                failure = query.lastError().text();
            } else {
                query.bindValue(QStringLiteral(":paid_date"), payment.paidDate);
                query.bindValue(QStringLiteral(":paid_amount"), payment.paidAmount);
                query.bindValue(QStringLiteral(":late_fee"), payment.lateFee);
                query.bindValue(QStringLiteral(":payment_method"),
                                payment.paymentMethod.trimmed().isEmpty()
                                    ? QVariant() : QVariant(payment.paymentMethod.trimmed()));
                query.bindValue(QStringLiteral(":status"), payment.status);
                query.bindValue(QStringLiteral(":is_partial"), payment.isPartial);
                query.bindValue(QStringLiteral(":capital_allocation"),
                                payment.capitalAllocation);
                query.bindValue(QStringLiteral(":is_waived"), payment.waived);
                query.bindValue(QStringLiteral(":can_update_waiver"),
                                role == domain::UserRole::Admin);
                query.bindValue(QStringLiteral(":reference_number"),
                                payment.referenceNumber.trimmed().isEmpty()
                                    ? QVariant() : QVariant(payment.referenceNumber.trimmed()));
                query.bindValue(QStringLiteral(":notes"),
                                payment.notes.trimmed().isEmpty()
                                    ? QVariant() : QVariant(payment.notes.trimmed()));
                query.bindValue(QStringLiteral(":id"), payment.folio);
                query.bindValue(QStringLiteral(":sale_folio"), payment.saleFolio);
                query.bindValue(QStringLiteral(":installment_number"), installmentNumber);
                if (!query.exec()) {
                    failure = query.lastError().text();
                } else if (query.numRowsAffected() == 0) {
                    failure = QStringLiteral(
                        "La cuota ya fue registrada o dejó de estar disponible. Actualiza el detalle e inténtalo nuevamente.");
                } else {
                    updated = true;
                }
            }
            if (failure.isEmpty() && !db.commit())
                failure = db.lastError().text();
            if (!failure.isEmpty()) {
                db.rollback();
                updated = false;
            }
            if (updated) {
                *receiptSaleFolio = recordedSaleFolio;
                *receiptInstallmentNumber = installmentNumber;
            }
        }
    }

    if (!failure.isEmpty())
        m_pool.discardThreadConnection();
    if (error)
        *error = failure;
    return updated;
}

bool SqlCommercial::recordExtraordinaryPayment(
    const application::CommercialExtraordinaryPaymentDto &extraordinary,
    int *receiptSaleFolio,
    int *receiptInstallmentNumber,
    QString *error)
{
    if (!receiptSaleFolio || !receiptInstallmentNumber) {
        if (error)
            *error = QStringLiteral("No se pudieron devolver los datos asignados al recibo.");
        return false;
    }
    *receiptSaleFolio = 0;
    *receiptInstallmentNumber = 0;
    const application::CommercialPaymentDto &payment = extraordinary.payment;
    QString failure;
    bool updated = false;
    {
        ConnectionPool::Handle handle = m_pool.acquire();
        QSqlDatabase &db = handle.database();
        int installmentNumber = 0;
        int recordedSaleFolio = 0;
        if (!db.isOpen()) {
            failure = db.lastError().text();
        } else if (!db.transaction()) {
            failure = db.lastError().text();
        } else if (!nextReceiptInstallmentNumber(
                       db, payment.saleFolio, &recordedSaleFolio,
                       &installmentNumber, &failure)) {
            db.rollback();
        } else {
            QSqlQuery financing(db);
            if (!financing.prepare(QStringLiteral(
                    "SELECT fin.interest_rate, "
                    "EXISTS (SELECT 1 FROM vehicle_acquisitions acq "
                    "JOIN sales s ON s.vehicle_folio = acq.vehicle_folio "
                    "WHERE s.folio = fin.sale_folio), "
                    "target_payment.scheduled_date "
                    "FROM sale_payments target_payment "
                    "JOIN sale_financing fin ON fin.financing_id = target_payment.financing_id "
                    "WHERE target_payment.id = :id AND fin.sale_folio = :sale_folio AND fin.is_current "
                    "AND target_payment.paid_date IS NULL AND target_payment.paid_amount = 0 "
                    "FOR UPDATE OF target_payment, fin"))) {
                failure = financing.lastError().text();
            } else {
                financing.bindValue(QStringLiteral(":id"), payment.folio);
                financing.bindValue(QStringLiteral(":sale_folio"), payment.saleFolio);
                if (!financing.exec()) {
                    failure = financing.lastError().text();
                } else if (!financing.next()) {
                    failure = QStringLiteral(
                        "La mensualidad ya fue pagada o dejó de estar disponible. Actualiza el detalle e inténtalo nuevamente.");
                } else {
                    const double monthlyRatePercent = financing.value(0).toDouble();
                    const bool vehicleAcquired = financing.value(1).toBool();
                    const qint64 outstandingCents =
                        qRound64(extraordinary.outstandingBalance * 100.0);
                    const QDate targetScheduledDate = financing.value(2).toDate();
                    financing.finish();

                    QSqlQuery latest(db);
                    if (!latest.prepare(QStringLiteral(
                            "SELECT id FROM sale_payments "
                            "WHERE financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) AND paid_date IS NULL "
                            "ORDER BY scheduled_date DESC, id DESC LIMIT 1"))) {
                        failure = latest.lastError().text();
                    } else {
                        latest.bindValue(QStringLiteral(":sale_folio"), payment.saleFolio);
                        if (!latest.exec()) {
                            failure = latest.lastError().text();
                        } else if (!latest.next()) {
                            failure = QStringLiteral(
                                "No existen mensualidades pendientes elegibles para el pago extraordinario.");
                        } else if (latest.value(0).toInt() != payment.folio) {
                            failure = QStringLiteral(
                                "Únicamente se permite realizar un pago extraordinario sobre la última mensualidad pendiente.");
                        } else {
                            const qint64 receivedCents =
                                qRound64(extraordinary.paidAmount * 100.0);
                            if (outstandingCents <= 0) {
                                failure = QStringLiteral(
                                    "La mensualidad no tiene saldo insoluto disponible.");
                            } else if (receivedCents > outstandingCents) {
                                failure = QStringLiteral(
                                    "El monto recibido no puede ser mayor al saldo insoluto disponible.");
                            } else if (receivedCents <= 0) {
                                failure = QStringLiteral(
                                    "El monto recibido debe ser mayor a cero.");
                            } else {
                                const qint64 remainingCents =
                                    outstandingCents - receivedCents;
                                QSqlQuery update(db);
                                if (!update.prepare(QStringLiteral(
                                        "UPDATE sale_payments "
                                        "SET paid_date = :paid_date, "
                                        "paid_amount = :paid_amount, "
                                        "capital_allocation = :capital_allocation, "
                                        "interest_allocation = 0, "
                                        "remaining_balance = :remaining_balance, "
                                        "status = 'Adelantado', is_partial = :is_partial, "
                                        "payment_method = :payment_method, "
                                        "reference_number = :reference_number, "
                                        "notes = 'Pago a Capital Extraordinario', "
                                        "installment_number = :installment_number "
                                        "WHERE id = :id AND financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) "
                                        "AND paid_date IS NULL AND paid_amount = 0"))) {
                                    failure = update.lastError().text();
                                } else {
                                    update.bindValue(QStringLiteral(":paid_date"),
                                                     extraordinary.paidDate);
                                    update.bindValue(QStringLiteral(":paid_amount"),
                                                     static_cast<double>(receivedCents) / 100.0);
                                    update.bindValue(
                                        QStringLiteral(":capital_allocation"),
                                        static_cast<double>(receivedCents) / 100.0);
                                    update.bindValue(
                                        QStringLiteral(":remaining_balance"),
                                        static_cast<double>(remainingCents) / 100.0);
                                    update.bindValue(QStringLiteral(":is_partial"),
                                                     remainingCents != 0);
                                    update.bindValue(
                                        QStringLiteral(":payment_method"),
                                        extraordinary.paymentMethod);
                                    update.bindValue(
                                        QStringLiteral(":reference_number"),
                                        extraordinary.paymentMethod
                                                == QStringLiteral("Transferencia")
                                            ? QVariant(extraordinary.referenceNumber.trimmed())
                                            : QVariant());
                                    update.bindValue(QStringLiteral(":id"), payment.folio);
                                    update.bindValue(QStringLiteral(":sale_folio"),
                                                     payment.saleFolio);
                                    update.bindValue(QStringLiteral(":installment_number"),
                                                     installmentNumber);
                                    if (!update.exec()) {
                                        failure = update.lastError().text();
                                    } else if (update.numRowsAffected() != 1) {
                                        failure = QStringLiteral(
                                            "La mensualidad ya fue registrada. Actualiza el detalle e inténtalo nuevamente.");
                                    } else if (remainingCents > 0) {
                                        QList<application::RecalculatedInstallment> remainderPlan;
                                        if (!application::recalculateRemainingInstallments(
                                                static_cast<double>(remainingCents) / 100.0,
                                                1, monthlyRatePercent, vehicleAcquired,
                                                &remainderPlan, &failure)) {
                                            failure = QStringLiteral(
                                                          "No se pudo recalcular el saldo posterior al pago extraordinario: %1")
                                                          .arg(failure);
                                        }
                                        if (failure.isEmpty()) {
                                            const application::RecalculatedInstallment
                                                &remainderInstallment = remainderPlan.first();
                                            QSqlQuery remainder(db);
                                            if (!remainder.prepare(QStringLiteral(
                                                    "INSERT INTO sale_payments "
                                                    "(financing_id, installment_number, scheduled_date, "
                                                    "expected_amount, paid_date, paid_amount, "
                                                    "capital_allocation, interest_allocation, "
                                                    "remaining_balance, late_fee, status, is_partial, "
                                                    "is_waived, payment_method, reference_number, notes) "
                                                    "VALUES ((SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current), NULL, :scheduled_date, "
                                                    ":expected_amount, NULL, 0, :capital_allocation, "
                                                    ":interest_allocation, :remaining_balance, 0, "
                                                    "'Pendiente', FALSE, FALSE, NULL, NULL, NULL) "
                                                    "RETURNING id"))) {
                                                failure = remainder.lastError().text();
                                            } else {
                                                remainder.bindValue(
                                                    QStringLiteral(":sale_folio"),
                                                    payment.saleFolio);
                                                remainder.bindValue(
                                                    QStringLiteral(":scheduled_date"),
                                                    targetScheduledDate);
                                                remainder.bindValue(
                                                    QStringLiteral(":expected_amount"),
                                                    remainderInstallment.expectedAmount);
                                                remainder.bindValue(
                                                    QStringLiteral(":capital_allocation"),
                                                    remainderInstallment.capitalAllocation);
                                                remainder.bindValue(
                                                    QStringLiteral(":interest_allocation"),
                                                    remainderInstallment.interestAllocation);
                                                remainder.bindValue(
                                                    QStringLiteral(":remaining_balance"),
                                                    remainderInstallment.remainingBalance);
                                                if (!remainder.exec()) {
                                                    failure = remainder.lastError().text();
                                                } else if (!remainder.next()) {
                                                    failure = QStringLiteral(
                                                        "No se pudo confirmar la mensualidad recalculada del saldo pendiente.");
                                                } else {
                                                    const int remainderId = remainder.value(0).toInt();
                                                    remainder.finish();
                                                    QSqlQuery persistRecalculation(db);
                                                    if (!persistRecalculation.prepare(QStringLiteral(
                                                            "UPDATE sale_payments "
                                                            "SET expected_amount = :expected_amount, "
                                                            "capital_allocation = :capital_allocation, "
                                                            "interest_allocation = :interest_allocation, "
                                                            "remaining_balance = :remaining_balance "
                                                            "WHERE id = :id AND financing_id = (SELECT financing_id FROM sale_financing WHERE sale_folio = :sale_folio AND is_current) "
                                                            "AND paid_date IS NULL AND paid_amount = 0"))) {
                                                        failure = persistRecalculation.lastError().text();
                                                    } else {
                                                        persistRecalculation.bindValue(
                                                            QStringLiteral(":expected_amount"),
                                                            remainderInstallment.expectedAmount);
                                                        persistRecalculation.bindValue(
                                                            QStringLiteral(":capital_allocation"),
                                                            remainderInstallment.capitalAllocation);
                                                        persistRecalculation.bindValue(
                                                            QStringLiteral(":interest_allocation"),
                                                            remainderInstallment.interestAllocation);
                                                        persistRecalculation.bindValue(
                                                            QStringLiteral(":remaining_balance"),
                                                            remainderInstallment.remainingBalance);
                                                        persistRecalculation.bindValue(
                                                            QStringLiteral(":id"), remainderId);
                                                        persistRecalculation.bindValue(
                                                            QStringLiteral(":sale_folio"),
                                                            payment.saleFolio);
                                                        if (!persistRecalculation.exec()) {
                                                            failure = persistRecalculation.lastError().text();
                                                        } else if (persistRecalculation.numRowsAffected()
                                                                   != 1) {
                                                            failure = QStringLiteral(
                                                                "No se pudieron guardar los importes recalculados en la mensualidad pendiente.");
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                    updated = failure.isEmpty();
                                }
                            }
                        }
                    }
                }
            }

            if (failure.isEmpty() && !db.commit())
                failure = db.lastError().text();
            if (!failure.isEmpty()) {
                db.rollback();
                updated = false;
            }
            if (updated) {
                *receiptSaleFolio = recordedSaleFolio;
                *receiptInstallmentNumber = installmentNumber;
            }
        }
    }

    if (!failure.isEmpty())
        m_pool.discardThreadConnection();
    if (error)
        *error = failure;
    return updated;
}

bool SqlCommercial::refinanceSale(const application::SaleRefinancingDto &refinancing,
                                  QString *error)
{
    QString failure;
    bool saved = false;
    {
        ConnectionPool::Handle handle = m_pool.acquire();
        QSqlDatabase &db = handle.database();
        if (!db.isOpen()) {
            failure = db.lastError().text();
        } else if (!db.transaction()) {
            failure = db.lastError().text();
        } else {
            int parentId = 0;
            int newFinancingId = 0;
            {
                QSqlQuery lock(db);
                lock.prepare(QStringLiteral(
                    "SELECT s.folio FROM sales s WHERE s.folio = :sale_folio FOR UPDATE"));
                lock.bindValue(QStringLiteral(":sale_folio"), refinancing.saleFolio);
                if (!lock.exec() || !lock.next())
                    failure = QStringLiteral("No se pudo bloquear la venta.");
            }
            if (failure.isEmpty()) {
                QSqlQuery lock(db);
                lock.prepare(QStringLiteral(
                    "SELECT financing_id, status FROM sale_financing "
                    "WHERE sale_folio = :sale_folio AND is_current FOR UPDATE"));
                lock.bindValue(QStringLiteral(":sale_folio"), refinancing.saleFolio);
                if (!lock.exec())
                    failure = lock.lastError().text();
                else if (!lock.next())
                    failure = QStringLiteral("No existe financiamiento vigente.");
                else if (lock.value(1).toString() == QStringLiteral("Liquidado")
                         || lock.value(1).toString() == QStringLiteral("Cancelado"))
                    failure = QStringLiteral("No se puede refinanciar este financiamiento.");
                else
                    parentId = lock.value(0).toInt();
            }
            if (failure.isEmpty()) {
                QSqlQuery retire(db);
                retire.prepare(QStringLiteral(
                    "UPDATE sale_payments SET status = 'Refinanciado' "
                    "WHERE financing_id = :id AND status IN ('Pendiente', 'Atrasado') "
                    "AND paid_date IS NULL AND paid_amount = 0"));
                retire.bindValue(QStringLiteral(":id"), parentId);
                if (!retire.exec())
                    failure = retire.lastError().text();
            }
            if (failure.isEmpty()) {
                QSqlQuery retire(db);
                retire.prepare(QStringLiteral(
                    "UPDATE sale_financing SET is_current = FALSE, status = 'Refinanciado' "
                    "WHERE financing_id = :id AND is_current"));
                retire.bindValue(QStringLiteral(":id"), parentId);
                if (!retire.exec() || retire.numRowsAffected() != 1)
                    failure = QStringLiteral("No se pudo cerrar el financiamiento anterior.");
            }
            if (failure.isEmpty()) {
                QSqlQuery insert(db);
                insert.prepare(QStringLiteral(
                    "INSERT INTO sale_financing (sale_folio, parent_financing_id, down_payment, "
                    "amount_to_finance, interest_rate, months_term, monthly_payment, "
                    "final_calculated_price, aval_id) "
                    "SELECT sale_folio, financing_id, 0, :amount, :rate, :term, :monthly, "
                    ":price, aval_id FROM sale_financing WHERE financing_id = :parent "
                    "RETURNING financing_id"));
                insert.bindValue(QStringLiteral(":amount"), refinancing.refinancingAmount);
                insert.bindValue(QStringLiteral(":rate"), refinancing.interestRatePercent);
                insert.bindValue(QStringLiteral(":term"), refinancing.monthsTerm);
                insert.bindValue(QStringLiteral(":monthly"), refinancing.monthlyPayment);
                insert.bindValue(QStringLiteral(":price"), refinancing.finalCalculatedPrice);
                insert.bindValue(QStringLiteral(":parent"), parentId);
                if (!insert.exec() || !insert.next())
                    failure = QStringLiteral("No se pudo crear el refinanciamiento: %1").arg(insert.lastError().text());
                else
                    newFinancingId = insert.value(0).toInt();
            }

            for (const application::SaleInstallmentDto &installment : refinancing.installments) {
                if (!failure.isEmpty())
                    break;
                QSqlQuery insert(db);
                insert.prepare(QStringLiteral(
                    "INSERT INTO sale_payments (financing_id, installment_number, scheduled_date, "
                    "expected_amount, capital_allocation, interest_allocation, remaining_balance, "
                    "status) VALUES (:financing_id, NULL, :scheduled_date, :expected_amount, "
                    ":capital_allocation, :interest_allocation, :remaining_balance, 'Pendiente')"));
                insert.bindValue(QStringLiteral(":financing_id"), newFinancingId);
                insert.bindValue(QStringLiteral(":scheduled_date"), installment.dueDate);
                insert.bindValue(QStringLiteral(":expected_amount"), installment.expectedAmount);
                insert.bindValue(QStringLiteral(":capital_allocation"), installment.capitalAllocation);
                insert.bindValue(QStringLiteral(":interest_allocation"), installment.interestAllocation);
                insert.bindValue(QStringLiteral(":remaining_balance"), installment.remainingBalance);
                if (!insert.exec())
                    failure = insert.lastError().text();
            }

            if (failure.isEmpty()) {
                QSqlQuery saleStatus(db);
                saleStatus.prepare(QStringLiteral(
                    "UPDATE sales SET status = 'Por Cobrar' WHERE folio = :sale_folio"));
                saleStatus.bindValue(QStringLiteral(":sale_folio"), refinancing.saleFolio);
                if (!saleStatus.exec())
                    failure = saleStatus.lastError().text();
            }

            if (failure.isEmpty() && !db.commit())
                failure = db.lastError().text();
            if (!failure.isEmpty()) {
                db.rollback();
            } else {
                saved = true;
            }
        }
    }

    if (!failure.isEmpty()) {
        m_pool.discardThreadConnection();
        if (error)
            *error = failure;
    } else if (error) {
        error->clear();
    }
    return saved;
}
