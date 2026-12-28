#include "application/commercial/services/refinancingcalculator.h"

#include <QtMath>

namespace application {
namespace {

constexpr double kLateFeeRate = 0.05;

qint64 toCents(double amount)
{
    return qRound64(amount * 100.0);
}

double fromCents(qint64 amount)
{
    return amount / 100.0;
}

bool isRefinanced(const SaleInstallmentDto &payment)
{
    return payment.status.compare(
               QStringLiteral("Refinanciado"),
               Qt::CaseInsensitive
               ) == 0;
}

bool hasPayment(const SaleInstallmentDto &payment,
                const QDate &asOfDate)
{
    return payment.paidAmount > 0.0
           && payment.paidDate.isValid()
           && payment.paidDate <= asOfDate;
}

bool isFullyPaid(const SaleInstallmentDto &payment)
{
    return payment.status.compare(
               QStringLiteral("Pagado"),
               Qt::CaseInsensitive
               ) == 0
           || (payment.expectedAmount > 0.0
               && toCents(payment.paidAmount)
                      >= toCents(payment.expectedAmount));
}

bool isOverdue(const SaleInstallmentDto &payment,
               const QDate &asOfDate)
{
    return payment.dueDate.isValid()
    && payment.dueDate < asOfDate;
}

} // namespace

RefinancingBalanceDto calculateRefinancingBalance(
    const SaleFinancingDto &financing,
    const QDate &asOfDate)
{
    RefinancingBalanceDto result;

    result.principalOutstanding = financing.amountToFinance;

    if (!asOfDate.isValid()) {
        result.totalDebt = result.principalOutstanding;
        return result;
    }

    qint64 principalOutstanding =
        toCents(financing.amountToFinance);

    qint64 paymentsMade = 0;
    qint64 unpaidOrdinaryInterest = 0;
    qint64 unpaidInterestIva = 0;
    qint64 lateInterest = 0;

    const SaleInstallmentDto *lastPayment = nullptr;

    // 1. Identify the last effective payment.
    for (const SaleInstallmentDto &payment : financing.installments) {

        if (isRefinanced(payment)
            || !hasPayment(payment, asOfDate)) {
            continue;
        }

        paymentsMade += toCents(payment.paidAmount);

        if (!lastPayment
            || payment.paidDate > lastPayment->paidDate
            || (payment.paidDate == lastPayment->paidDate
                && payment.number > lastPayment->number)) {

            lastPayment = &payment;
        }
    }

    // 2. Determine outstanding principal.
    if (lastPayment) {
        principalOutstanding = qMax<qint64>(
            0,
            toCents(lastPayment->remainingBalance)
            );
    }

    // 3. Calculate outstanding overdue charges.
    for (const SaleInstallmentDto &payment : financing.installments) {

        if (isRefinanced(payment)
            || !isOverdue(payment, asOfDate)
            || isFullyPaid(payment)) {
            continue;
        }

        unpaidOrdinaryInterest += qMax<qint64>(
            0,
            toCents(payment.interestAllocation)
            );

        unpaidInterestIva += qMax<qint64>(
            0,
            toCents(payment.interestIvaAllocation)
            );

        if (!payment.isWaived) {
            lateInterest += toCents(
                qMax(0.0, payment.expectedAmount)
                * kLateFeeRate
                );
        }
    }

    // 4. Populate refinancing balance.
    result.paymentsMade = fromCents(paymentsMade);

    result.principalOutstanding =
        fromCents(principalOutstanding);

    result.unpaidOrdinaryInterest =
        fromCents(unpaidOrdinaryInterest);

    result.unpaidInterestIva =
        fromCents(unpaidInterestIva);

    result.lateInterest =
        fromCents(lateInterest);

    // 5. Calculate total refinancing amount.
    result.totalDebt = fromCents(
        principalOutstanding
        + unpaidOrdinaryInterest
        + unpaidInterestIva
        + lateInterest
        );

    return result;
}

} // namespace application
