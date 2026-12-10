#ifndef APPLICATION_COMMERCIAL_PARTIALPAYMENTALLOCATION_H
#define APPLICATION_COMMERCIAL_PARTIALPAYMENTALLOCATION_H

#include <QList>
#include <QString>

namespace application {

struct ProportionalPartialPaymentAllocation
{
    double paidCapital = 0.0;
    double paidInterest = 0.0;
    double paidInterestIva = 0.0;
    double remainingExpectedAmount = 0.0;
    double remainingCapital = 0.0;
    double remainingInterest = 0.0;
    double remainingInterestIva = 0.0;
    double remainingBalance = 0.0;
    double remainderRemainingBalance = 0.0;
};

bool allocateProportionalPartialPayment(
    double expectedAmount, double paidAmount, double capitalAllocation,
    double interestAllocation, double remainingBalance,
    ProportionalPartialPaymentAllocation *allocation, QString *error = nullptr);

// Incluye el IVA de intereses como un tercer componente de distribución.
bool allocateProportionalPartialPayment(
    double expectedAmount, double paidAmount, double capitalAllocation,
    double interestAllocation, double remainingBalance, bool includeInterestIva,
    ProportionalPartialPaymentAllocation *allocation, QString *error = nullptr);

// Saldo insoluto tras el pago parcial tardío:
//   saldo previo al pago - capital abonado + cargo por atraso
// El cargo por atraso se incorpora una sola vez.
bool latePartialRemainingBalance(double balanceBeforePayment,
                                 double paidCapital, double lateFee,
                                 double *result, QString *error = nullptr);

struct RecordedAdvanceCapital
{
    int paymentId = 0;
    double capitalAllocation = 0.0;
};

// Descuenta una sola vez cada abono extraordinario ya registrado.
bool latePartialBalanceIncludingAdvances(
    double balanceBeforePayment, double paidCapital, double lateFee,
    const QList<RecordedAdvanceCapital> &advances, double *result,
    QString *error = nullptr);

// Importes recalculados de una mensualidad futura. La fecha y la folio se conservan.
struct RecalculatedInstallment
{
    double expectedAmount = 0.0;
    double capitalAllocation = 0.0;
    double interestAllocation = 0.0;
    double interestIvaAllocation = 0.0;
    double remainingBalance = 0.0;
};

// Recalcula cuotas pendientes: amortiza el saldo entre los pagos restantes,
// calcula intereses sobre saldo e IVA opcional. Importes redondeados a centavos.
bool recalculateRemainingInstallments(
    double principal, int installmentCount, double monthlyInterestRatePercent,
    bool includeInterestIva, QList<RecalculatedInstallment> *installments,
    QString *error = nullptr,
    const QList<double> &principalReductions = {});

} // namespace application

#endif // APPLICATION_COMMERCIAL_PARTIALPAYMENTALLOCATION_H
