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

// Saldo insoluto que debe quedar en la cuota atrasada tras abonar parcialmente:
//   saldo insoluto previo + esperado no cubierto + cargo por atraso
// El esperado no cubierto incluye capital, interés y su IVA; el cargo por atraso
// se incorpora una sola vez.
bool latePartialRemainingBalance(double remainingBalanceBeforePayment,
                                 double unpaidExpectedAmount, double lateFee,
                                 double *result, QString *error = nullptr);

// Importes recalculados de una mensualidad futura. La fecha y la folio se conservan.
struct RecalculatedInstallment
{
    double expectedAmount = 0.0;
    double capitalAllocation = 0.0;
    double interestAllocation = 0.0;
    double remainingBalance = 0.0;
};

// Replica la proyección original de Commercial Registration: capital constante
// redondeado, interés sobre saldo, IVA opcional sobre intereses y última cuota
// absorbente. Todos los importes se redondean a centavos en cada paso.
bool recalculateRemainingInstallments(
    double principal, int installmentCount, double monthlyInterestRatePercent,
    bool includeInterestIva, QList<RecalculatedInstallment> *installments,
    QString *error = nullptr);

} // namespace application

#endif // APPLICATION_COMMERCIAL_PARTIALPAYMENTALLOCATION_H
