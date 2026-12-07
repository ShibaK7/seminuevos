#include "application/commercial/services/commercialservice.h"

#include <cmath>
#include <QStringList>

#include <QSet>
#include <QtMath>

namespace application {
namespace {

bool validMoney(double amount)
{
    if (!std::isfinite(amount) || amount > 9999999999.99)
        return false;
    return std::abs(amount * 100.0 - std::round(amount * 100.0)) < 0.001;
}

} // namespace

CommercialService::CommercialService(CommercialReader &reader, CommercialPaymentWriter &writer)
    : m_reader(reader)
    , m_writer(writer)
{
}

CommercialResultDto CommercialService::search(const CommercialFilterDto &filter) const
{
    CommercialResultDto result;
    result.sales = m_reader.search(filter, &result.errorMessage);
    return result;
}

CommercialSaleDetailsResultDto CommercialService::saleDetails(int folio) const
{
    CommercialSaleDetailsResultDto result;
    if (folio > 0
        && !m_writer.updatePaymentStatusesForSchedule(
            folio, QDate::currentDate(), &result.errorMessage)) {
        return result;
    }
    result.sale = m_reader.saleDetails(folio, &result.errorMessage);
    return result;
}

CommercialPaymentLookupResultDto CommercialService::nextUnpaidPayment(int saleFolio) const
{
    CommercialPaymentLookupResultDto result;
    if (saleFolio <= 0) {
        result.errorMessage = QStringLiteral("El folio de venta no es válido.");
        return result;
    }

    result = m_reader.nextUnpaidPayment(saleFolio);
    result.found = result.found && result.errorMessage.isEmpty()
                   && result.payment.folio > 0;
    return result;
}

CommercialSaleRegistrationDetailsResultDto CommercialService::saleRegistrationDetails(
    int folio) const
{
    CommercialSaleRegistrationDetailsResultDto result;
    result.sale = m_reader.saleRegistrationDetails(folio, &result.errorMessage);
    return result;
}

CommercialWriteResultDto CommercialService::updatePaymentWaiver(
    int paymentFolio, bool waived, domain::UserRole role) const
{
    CommercialWriteResultDto result;
    if (role != domain::UserRole::Admin) {
        result.errorMessage = QStringLiteral("Solo un Administrador puede modificar condonaciones.");
        return result;
    }

    result.ok = m_writer.updatePaymentWaiver(
        paymentFolio, waived, role, &result.errorMessage);
    return result;
}

CommercialWriteResultDto CommercialService::recordPayment(
    const CommercialPaymentDto &payment, domain::UserRole role) const
{
    CommercialWriteResultDto result;
    const QDate today = QDate::currentDate();
    const QStringList validStatuses = {
        QStringLiteral("Pendiente"), QStringLiteral("Pagado"),
        QStringLiteral("Parcial"), QStringLiteral("Atrasado")
    };

    if (payment.folio <= 0 || payment.saleFolio <= 0) {
        result.errorMessage = QStringLiteral("No se identificó correctamente la cuota de pago.");
    } else if (!payment.paidDate.isValid()
               || payment.paidDate < today.addMonths(-3) || payment.paidDate > today) {
        result.errorMessage = QStringLiteral("La fecha de pago debe estar entre hoy y los últimos tres meses.");
    } else if (!validMoney(payment.paidAmount) || payment.paidAmount <= 0.0) {
        result.errorMessage = QStringLiteral(
            "El monto pagado debe ser mayor que cero y tener hasta dos decimales.");
    } else if (!validMoney(payment.lateFee) || payment.lateFee < 0.0) {
        result.errorMessage = QStringLiteral(
            "El recargo debe ser mayor o igual a cero y tener hasta dos decimales.");
    } else if (payment.paymentMethod.trimmed().size() > 30) {
        result.errorMessage = QStringLiteral("La forma de pago no puede exceder 30 caracteres.");
    } else if (!validStatuses.contains(payment.status)) {
        result.errorMessage = QStringLiteral("Selecciona un estado de pago válido.");
    } else if (payment.referenceNumber.trimmed().size() > 100) {
        result.errorMessage = QStringLiteral("La referencia no puede exceder 100 caracteres.");
    }

    if (!result.errorMessage.isEmpty())
        return result;

    result.ok = m_writer.recordPayment(payment, role, &result.saleFolio,
                                       &result.installmentNumber, &result.errorMessage);
    return result;
}

CommercialWriteResultDto CommercialService::recordExtraordinaryPayment(
    const CommercialExtraordinaryPaymentDto &payment) const
{
    CommercialWriteResultDto result;
    const QDate today = QDate::currentDate();
    if (payment.payment.folio <= 0 || payment.payment.saleFolio <= 0) {
        result.errorMessage = QStringLiteral("No se identificó correctamente la mensualidad.");
    } else if (!payment.paidDate.isValid()
               || payment.paidDate < today.addMonths(-3) || payment.paidDate > today) {
        result.errorMessage = QStringLiteral(
            "La fecha de pago debe estar entre hoy y los últimos tres meses.");
    } else if (!validMoney(payment.paidAmount) || payment.paidAmount <= 0.0) {
        result.errorMessage = QStringLiteral(
            "El monto recibido debe ser mayor a cero y tener hasta dos decimales.");
    } else if (!validMoney(payment.outstandingBalance)
               || payment.outstandingBalance <= 0.0
               || payment.paidAmount > payment.outstandingBalance) {
        result.errorMessage = QStringLiteral(
            "El saldo insoluto debe ser válido y cubrir el monto recibido.");
    } else if (payment.paymentMethod != QStringLiteral("Efectivo")
               && payment.paymentMethod != QStringLiteral("Transferencia")) {
        result.errorMessage = QStringLiteral("Selecciona una forma de pago válida.");
    } else if (payment.paymentMethod == QStringLiteral("Transferencia")
               && payment.referenceNumber.trimmed().isEmpty()) {
        result.errorMessage = QStringLiteral(
            "El número de referencia es obligatorio para pagos por transferencia.");
    } else if (payment.referenceNumber.trimmed().size() > 100) {
        result.errorMessage = QStringLiteral(
            "El número de referencia no puede exceder 100 caracteres.");
    } else {
        result.ok = m_writer.recordExtraordinaryPayment(
            payment, &result.saleFolio, &result.installmentNumber,
            &result.errorMessage);
    }
    return result;
}

CommercialWriteResultDto CommercialService::refinanceSale(
    const SaleRefinancingDto &refinancing, domain::UserRole role) const
{
    CommercialWriteResultDto result;
    if (role != domain::UserRole::Admin) {
        result.errorMessage = QStringLiteral("Solo un Administrador puede refinanciar una venta.");
        return result;
    }
    if (refinancing.saleFolio <= 0 || !refinancing.refinancingDate.isValid()
        || !qIsFinite(refinancing.paymentsMade) || refinancing.paymentsMade < 0.0
        || !qIsFinite(refinancing.refinancingAmount) || refinancing.refinancingAmount <= 0.0
        || !qIsFinite(refinancing.interestRatePercent) || refinancing.interestRatePercent < 0.0
        || refinancing.monthsTerm <= 0
        || refinancing.installments.size() != refinancing.monthsTerm) {
        result.errorMessage = QStringLiteral("Revisa el importe, la tasa, el plazo y la proyección del refinanciamiento.");
        return result;
    }

    QSet<int> installmentNumbers;
    double installmentsTotal = 0.0;
    for (const SaleInstallmentDto &installment : refinancing.installments) {
        if (installment.number <= 0 || installmentNumbers.contains(installment.number)
            || !installment.dueDate.isValid() || !qIsFinite(installment.expectedAmount)
            || installment.expectedAmount < 0.0 || !qIsFinite(installment.capitalAllocation)
            || installment.capitalAllocation < 0.0 || !qIsFinite(installment.interestAllocation)
            || installment.interestAllocation < 0.0 || !qIsFinite(installment.remainingBalance)
            || installment.remainingBalance < 0.0) {
            result.errorMessage = QStringLiteral("La nueva proyección contiene pagos inválidos.");
            return result;
        }
        installmentNumbers.insert(installment.number);
        installmentsTotal += installment.expectedAmount;
    }
    if (qAbs(installmentsTotal + refinancing.paymentsMade - refinancing.finalCalculatedPrice) > 0.01) {
        result.errorMessage = QStringLiteral("El total del refinanciamiento no coincide con los pagos calculados.");
        return result;
    }

    result.ok = m_writer.refinanceSale(refinancing, &result.errorMessage);
    return result;
}

} // namespace application
