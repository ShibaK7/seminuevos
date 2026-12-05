#include "application/commercial/services/refinancingcalculator.h"

#include <QtMath>

namespace application {
namespace {

bool isRefinanced(const SaleInstallmentDto &payment)
{
    return payment.status.compare(QStringLiteral("Refinanciado"), Qt::CaseInsensitive) == 0;
}

bool hasPayment(const SaleInstallmentDto &payment)
{
    return payment.paidAmount > 0.0 || payment.paidDate.isValid()
           || payment.status.compare(QStringLiteral("Pagado"), Qt::CaseInsensitive) == 0;
}

bool isFullyPaid(const SaleInstallmentDto &payment)
{
    return payment.status.compare(QStringLiteral("Pagado"), Qt::CaseInsensitive) == 0
           || (payment.expectedAmount > 0.0
               && payment.paidAmount + 0.005 >= payment.expectedAmount);
}

} // namespace

RefinancingBalanceDto calculateRefinancingBalance(const SaleFinancingDto &financing,
                                                  const QDate &asOfDate)
{
    RefinancingBalanceDto result;
    result.principalOutstanding = financing.amountToFinance;
    if (!asOfDate.isValid()) {
        result.totalDebt = result.principalOutstanding;
        return result;
    }

    const SaleInstallmentDto *lastPayment = nullptr;
    for (const SaleInstallmentDto &payment : financing.installments) {
        if (hasPayment(payment)) {
            result.paymentsMade += payment.paidAmount;
            if (!lastPayment || payment.dueDate > lastPayment->dueDate
                || (payment.dueDate == lastPayment->dueDate && payment.number > lastPayment->number)) {
                lastPayment = &payment;
            }
        }
    }
    result.paymentsMade += financing.downPayment;

    QDate lastPaidDate;
    if (lastPayment) {
        result.principalOutstanding = qMax(0.0, lastPayment->remainingBalance);
        lastPaidDate = lastPayment->dueDate;
    }

    for (const SaleInstallmentDto &payment : financing.installments) {
        if (isRefinanced(payment) || !payment.dueDate.isValid()
            || payment.dueDate > asOfDate || payment.dueDate <= lastPaidDate
            || isFullyPaid(payment)) {
            continue;
        }

        const double interestDue = qMax(0.0, payment.interestAllocation);
        result.unpaidOrdinaryInterest += interestDue;
        result.lateInterest += interestDue * 0.05;
    }

    result.unpaidOrdinaryInterest = qRound64(result.unpaidOrdinaryInterest * 100.0) / 100.0;
    result.lateInterest = qRound64(result.lateInterest * 100.0) / 100.0;
    result.totalDebt = qRound64((result.principalOutstanding
                                 + result.unpaidOrdinaryInterest + result.lateInterest) * 100.0)
                       / 100.0;
    return result;
}

} // namespace application
