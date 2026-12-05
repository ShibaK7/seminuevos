#include "application/commercial/services/commercialservice.h"

#include <QSet>
#include <QtMath>

namespace application {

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
    result.sale = m_reader.saleDetails(folio, &result.errorMessage);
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
