#include "application/commercial/partialpaymentallocation.h"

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
    if (!allocation) {
        if (error)
            *error = QStringLiteral("No se recibió dónde guardar la distribución del pago.");
        return false;
    }

    qint64 expectedCents = 0;
    qint64 paidCents = 0;
    qint64 capitalCents = 0;
    qint64 interestCents = 0;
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

    const qint64 pendingCents = capitalCents + interestCents;
    if (pendingCents <= 0) {
        if (error)
            *error = QStringLiteral(
                "La mensualidad no tiene capital ni intereses pendientes para distribuir.");
        return false;
    }
    if (paidCents <= 0 || paidCents > expectedCents || paidCents > pendingCents) {
        if (error)
            *error = QStringLiteral(
                "El monto recibido debe ser mayor a cero y no exceder el saldo pendiente de la mensualidad.");
        return false;
    }

    const qint64 paidCapitalCents =
        roundedProductRatio(paidCents, capitalCents, pendingCents);
    const qint64 paidInterestCents = paidCents - paidCapitalCents;
    const qint64 remainingCapitalCents = capitalCents - paidCapitalCents;
    const qint64 remainingInterestCents = interestCents - paidInterestCents;
    const qint64 remainingExpectedCents = expectedCents - paidCents;
    const qint64 updatedBalanceCents = remainingBalanceCents + remainingCapitalCents;

    if (paidCapitalCents < 0 || paidCapitalCents > capitalCents
        || paidInterestCents < 0 || paidInterestCents > interestCents
        || remainingCapitalCents < 0 || remainingInterestCents < 0
        || remainingExpectedCents < 0
        || remainingBalanceCents > kMaximumMoneyCents - remainingCapitalCents) {
        if (error)
            *error = QStringLiteral(
                "La distribución del pago produciría un saldo inválido para la mensualidad.");
        return false;
    }

    allocation->paidCapital = fromCents(paidCapitalCents);
    allocation->paidInterest = fromCents(paidInterestCents);
    allocation->remainingExpectedAmount = fromCents(remainingExpectedCents);
    allocation->remainingCapital = fromCents(remainingCapitalCents);
    allocation->remainingInterest = fromCents(remainingInterestCents);
    allocation->remainingBalance = fromCents(updatedBalanceCents);
    allocation->remainderRemainingBalance =
        fromCents(updatedBalanceCents - remainingCapitalCents);
    if (error)
        error->clear();
    return true;
}

} // namespace application
