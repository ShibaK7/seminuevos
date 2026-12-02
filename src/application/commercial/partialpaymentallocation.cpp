#include "application/commercial/partialpaymentallocation.h"

#include <QtGlobal>

#include <cmath>

namespace application {
namespace {

constexpr qint64 kMaximumMoneyCents = 999999999999LL;

bool toCents(double amount, qint64 *cents)
{
    if (!std::isfinite(amount) || amount < 0.0
        || amount > static_cast<double>(kMaximumMoneyCents) / 100.0) {
        return false;
    }

    const double scaled = amount * 100.0;
    const double rounded = std::round(scaled);
    if (std::abs(scaled - rounded) > 0.001)
        return false;

    *cents = static_cast<qint64>(rounded);
    return true;
}

double fromCents(qint64 cents)
{
    return static_cast<double>(cents) / 100.0;
}

qint64 roundedProductRatio(qint64 multiplier, qint64 multiplicand, qint64 divisor)
{
    qint64 quotient = 0;
    qint64 remainder = 0;
    for (int bit = 62; bit >= 0; --bit) {
        remainder *= 2;
        if ((multiplier >> bit) & 1)
            remainder += multiplicand;
        quotient *= 2;
        quotient += remainder / divisor;
        remainder %= divisor;
    }

    if (remainder * 2 >= divisor)
        ++quotient;
    return quotient;
}

} // namespace

bool allocateProportionalPartialPayment(
    double expectedAmount, double paidAmount, double capitalAllocation,
    double interestAllocation, double remainingBalance,
    ProportionalPartialPaymentAllocation *allocation, QString *error)
{
    return allocateProportionalPartialPayment(
        expectedAmount, paidAmount, capitalAllocation, interestAllocation,
        remainingBalance, false, allocation, error);
}

bool allocateProportionalPartialPayment(
    double expectedAmount, double paidAmount, double capitalAllocation,
    double interestAllocation, double remainingBalance, bool includeInterestIva,
    ProportionalPartialPaymentAllocation *allocation, QString *error)
{
    if (!allocation) {
        if (error)
            *error = QStringLiteral("No se recibió dónde guardar la distribución del pago.");
        return false;
    }

    qint64 expectedCents = 0;
    qint64 paidCents = 0;
    qint64 capitalCents = 0;
    qint64 interestCents = 0;
    qint64 interestIvaCents = 0;
    qint64 remainingBalanceCents = 0;
    if (!toCents(expectedAmount, &expectedCents)
        || !toCents(paidAmount, &paidCents)
        || !toCents(capitalAllocation, &capitalCents)
        || !toCents(interestAllocation, &interestCents)
        || !toCents(remainingBalance, &remainingBalanceCents)) {
        if (error)
            *error = QStringLiteral(
                "Los importes de la mensualidad deben ser válidos y tener hasta dos decimales.");
        return false;
    }

    const qint64 principalAndInterestCents = capitalCents + interestCents;
    if (includeInterestIva) {
        if (expectedCents < principalAndInterestCents) {
            if (error)
                *error = QStringLiteral(
                    "El monto esperado no cubre el capital y los intereses de la mensualidad.");
            return false;
        }
        interestIvaCents = expectedCents - principalAndInterestCents;
    }

    const qint64 pendingCents = principalAndInterestCents + interestIvaCents;
    if (pendingCents <= 0) {
        if (error)
            *error = QStringLiteral(
                "La mensualidad no tiene componentes pendientes para distribuir.");
        return false;
    }
    if (paidCents <= 0 || paidCents > expectedCents || paidCents > pendingCents) {
        if (error)
            *error = QStringLiteral(
                "El monto recibido debe ser mayor a cero y no exceder el saldo pendiente de la mensualidad.");
        return false;
    }

    qint64 paidCapitalCents = roundedProductRatio(paidCents, capitalCents, pendingCents);
    qint64 paidInterestCents = 0;
    qint64 paidInterestIvaCents = 0;
    if (includeInterestIva) {
        paidCapitalCents = qMin(paidCapitalCents, capitalCents);
        const qint64 remainderAfterCapital = paidCents - paidCapitalCents;
        const qint64 interestAndIvaCents = interestCents + interestIvaCents;
        if (interestAndIvaCents > 0) {
            paidInterestCents = roundedProductRatio(
                remainderAfterCapital, interestCents, interestAndIvaCents);
        }
        paidInterestCents = qMin(paidInterestCents, interestCents);
        paidInterestIvaCents = remainderAfterCapital - paidInterestCents;
        if (paidInterestIvaCents > interestIvaCents) {
            paidInterestCents += paidInterestIvaCents - interestIvaCents;
            paidInterestIvaCents = interestIvaCents;
        }
    } else {
        paidInterestCents = paidCents - paidCapitalCents;
    }

    const qint64 remainingCapitalCents = capitalCents - paidCapitalCents;
    const qint64 remainingInterestCents = interestCents - paidInterestCents;
    const qint64 remainingInterestIvaCents = interestIvaCents - paidInterestIvaCents;
    const qint64 remainingExpectedCents = expectedCents - paidCents;
    const qint64 updatedBalanceCents = remainingBalanceCents + remainingCapitalCents;

    if (paidCapitalCents < 0 || paidCapitalCents > capitalCents
        || paidInterestCents < 0 || paidInterestCents > interestCents
        || paidInterestIvaCents < 0 || paidInterestIvaCents > interestIvaCents
        || remainingCapitalCents < 0 || remainingInterestCents < 0
        || remainingInterestIvaCents < 0
        || remainingExpectedCents < 0
        || remainingBalanceCents > kMaximumMoneyCents - remainingCapitalCents) {
        if (error)
            *error = QStringLiteral(
                "La distribución del pago produciría un saldo inválido para la mensualidad.");
        return false;
    }

    allocation->paidCapital = fromCents(paidCapitalCents);
    allocation->paidInterest = fromCents(paidInterestCents);
    allocation->paidInterestIva = fromCents(paidInterestIvaCents);
    allocation->remainingExpectedAmount = fromCents(remainingExpectedCents);
    allocation->remainingCapital = fromCents(remainingCapitalCents);
    allocation->remainingInterest = fromCents(remainingInterestCents);
    allocation->remainingInterestIva = fromCents(remainingInterestIvaCents);
    allocation->remainingBalance = fromCents(updatedBalanceCents);
    allocation->remainderRemainingBalance =
        fromCents(updatedBalanceCents - remainingCapitalCents);
    if (error)
        error->clear();
    return true;
}

bool latePartialRemainingBalance(double remainingBalanceBeforePayment,
                                 double unpaidExpectedAmount, double lateFee,
                                 double *result, QString *error)
{
    if (!result) {
        if (error)
            *error = QStringLiteral("No se recibió dónde guardar el saldo insoluto.");
        return false;
    }

    qint64 balanceCents = 0;
    qint64 unpaidCents = 0;
    qint64 lateFeeCents = 0;
    if (!toCents(remainingBalanceBeforePayment, &balanceCents)
        || !toCents(unpaidExpectedAmount, &unpaidCents)
        || !toCents(lateFee, &lateFeeCents)
        || balanceCents > kMaximumMoneyCents - unpaidCents
        || balanceCents + unpaidCents > kMaximumMoneyCents - lateFeeCents) {
        if (error)
            *error = QStringLiteral(
                "Los importes del saldo insoluto deben ser válidos y tener hasta dos decimales.");
        return false;
    }

    *result = fromCents(balanceCents + unpaidCents + lateFeeCents);
    if (error)
        error->clear();
    return true;
}

bool recalculateRemainingInstallments(
    double principal, int installmentCount, double monthlyInterestRatePercent,
    bool includeInterestIva, QList<RecalculatedInstallment> *installments,
    QString *error)
{
    if (!installments || installmentCount <= 0 || !std::isfinite(principal)
        || principal <= 0.0
        || principal > static_cast<double>(kMaximumMoneyCents) / 100.0
        || !std::isfinite(monthlyInterestRatePercent)
        || monthlyInterestRatePercent < 0.0 || monthlyInterestRatePercent > 1000.0) {
        if (error)
            *error = QStringLiteral(
                "No se pudo recalcular el calendario: el saldo, el plazo o la tasa no son válidos.");
        return false;
    }

    const double monthlyRate = monthlyInterestRatePercent / 100.0;
    double balance = principal;
    QList<RecalculatedInstallment> result;
    result.reserve(installmentCount);
    for (int month = 1; month <= installmentCount; ++month) {
        const double interest = qRound64(balance * monthlyRate * 100.0) / 100.0;
        const double capital = month == installmentCount
            ? balance
            : qMin(balance, qRound64((principal / installmentCount) * 100.0) / 100.0);
        const double interestIva = includeInterestIva
            ? qRound64(interest * 0.16 * 100.0) / 100.0
            : 0.0;
        const double payment = qRound64((capital + interest + interestIva) * 100.0) / 100.0;
        balance = qMax(0.0, qRound64((balance - capital) * 100.0) / 100.0);

        RecalculatedInstallment installment;
        installment.expectedAmount = payment;
        installment.capitalAllocation = capital;
        installment.interestAllocation = interest;
        installment.remainingBalance = balance;
        result << installment;
    }

    *installments = result;
    if (error)
        error->clear();
    return true;
}

} // namespace application
