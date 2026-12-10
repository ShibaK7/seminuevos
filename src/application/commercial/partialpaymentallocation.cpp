#include "application/commercial/partialpaymentallocation.h"

#include <cmath>
#include <QSet>
#include <QtGlobal>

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

bool latePartialRemainingBalance(double balanceBeforePayment,
                                 double paidCapital, double lateFee,
                                 double *result, QString *error)
{
    if (!result) {
        if (error)
            *error = QStringLiteral("No se recibió dónde guardar el saldo insoluto.");
        return false;
    }

    qint64 balanceCents = 0;
    qint64 paidCapitalCents = 0;
    qint64 lateFeeCents = 0;
    if (!toCents(balanceBeforePayment, &balanceCents)
        || !toCents(paidCapital, &paidCapitalCents)
        || !toCents(lateFee, &lateFeeCents)
        || paidCapitalCents > balanceCents
        || balanceCents - paidCapitalCents > kMaximumMoneyCents - lateFeeCents) {
        if (error)
            *error = QStringLiteral(
                "Los importes del saldo insoluto deben ser válidos y tener hasta dos decimales.");
        return false;
    }

    *result = fromCents(balanceCents - paidCapitalCents + lateFeeCents);
    if (error)
        error->clear();
    return true;
}

bool latePartialBalanceIncludingAdvances(
    double balanceBeforePayment, double paidCapital, double lateFee,
    const QList<RecordedAdvanceCapital> &advances, double *result,
    QString *error)
{
    if (!result) {
        if (error)
            *error = QStringLiteral(
                "No se recibió dónde guardar el saldo insoluto.");
        return false;
    }

    double balanceAfterPartial = 0.0;
    if (!latePartialRemainingBalance(balanceBeforePayment, paidCapital, lateFee,
                                     &balanceAfterPartial, error)) {
        return false;
    }

    qint64 balanceCents = 0;
    if (!toCents(balanceAfterPartial, &balanceCents)) {
        if (error)
            *error = QStringLiteral("El saldo insoluto calculado no es válido.");
        return false;
    }

    qint64 advancesCents = 0;
    QSet<int> countedPaymentIds;
    for (const RecordedAdvanceCapital &advance : advances) {
        if (advance.paymentId <= 0) {
            if (error)
                *error = QStringLiteral(
                    "Se encontró un pago extraordinario sin folio válido.");
            return false;
        }
        if (countedPaymentIds.contains(advance.paymentId))
            continue;

        qint64 capitalCents = 0;
        if (!toCents(advance.capitalAllocation, &capitalCents)
            || advancesCents > kMaximumMoneyCents - capitalCents) {
            if (error)
                *error = QStringLiteral(
                    "El abono extraordinario a capital no es válido.");
            return false;
        }
        countedPaymentIds.insert(advance.paymentId);
        advancesCents += capitalCents;
    }

    if (advancesCents > balanceCents) {
        if (error)
            *error = QStringLiteral(
                "Los pagos extraordinarios pendientes de incorporar exceden el saldo insoluto calculado.");
        return false;
    }

    *result = fromCents(balanceCents - advancesCents);
    if (error)
        error->clear();
    return true;
}

bool recalculateRemainingInstallments(
    double principal, int installmentCount, double monthlyInterestRatePercent,
    bool includeInterestIva, QList<RecalculatedInstallment> *installments,
    QString *error, const QList<double> &principalReductions)
{
    if (!installments || installmentCount <= 0 || !std::isfinite(principal)
        || principal <= 0.0
        || principal > static_cast<double>(kMaximumMoneyCents) / 100.0
        || !std::isfinite(monthlyInterestRatePercent)
        || monthlyInterestRatePercent < 0.0 || monthlyInterestRatePercent > 1000.0
        || (!principalReductions.isEmpty()
            && principalReductions.size() != installmentCount)) {
        if (error)
            *error = QStringLiteral(
                "No se pudo recalcular el calendario: el saldo, el plazo o la tasa no son válidos.");
        return false;
    }

    qint64 principalCents = 0;
    if (!toCents(principal, &principalCents)) {
        if (error)
            *error = QStringLiteral(
                "No se pudo recalcular el calendario: el saldo debe tener hasta dos decimales.");
        return false;
    }

    qint64 balanceCents = principalCents;
    QList<RecalculatedInstallment> result;
    result.reserve(installmentCount);
    for (int month = 1; month <= installmentCount; ++month) {
        if (!principalReductions.isEmpty()) {
            qint64 reductionCents = 0;
            if (!toCents(principalReductions.at(month - 1), &reductionCents)
                || reductionCents > balanceCents) {
                if (error)
                    *error = QStringLiteral(
                        "El abono adelantado excede el saldo insoluto de la mensualidad.");
                return false;
            }
            balanceCents -= reductionCents;
        }

        const int paymentsRemaining = installmentCount - month + 1;
        const qint64 capitalCents = month == installmentCount
            ? balanceCents
            : qMin(balanceCents,
                   (balanceCents + paymentsRemaining / 2) / paymentsRemaining);
        const qint64 interestCents = qRound64(
            static_cast<double>(balanceCents) * monthlyInterestRatePercent / 100.0);
        const qint64 interestIvaCents = includeInterestIva
            ? qRound64(static_cast<double>(interestCents) * 0.16)
            : 0;
        const qint64 paymentCents = capitalCents + interestCents + interestIvaCents;
        balanceCents -= capitalCents;

        RecalculatedInstallment installment;
        installment.expectedAmount = fromCents(paymentCents);
        installment.capitalAllocation = fromCents(capitalCents);
        installment.interestAllocation = fromCents(interestCents);
        installment.interestIvaAllocation = fromCents(interestIvaCents);
        installment.remainingBalance = fromCents(balanceCents);
        result << installment;
    }

    *installments = result;
    if (error)
        error->clear();
    return true;
}

} // namespace application
