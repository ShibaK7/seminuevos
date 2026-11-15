#ifndef APPLICATION_COMMERCIAL_PARTIALPAYMENTALLOCATION_H
#define APPLICATION_COMMERCIAL_PARTIALPAYMENTALLOCATION_H

#include <QString>

namespace application {

struct ProportionalPartialPaymentAllocation
{
    double paidCapital = 0.0;
    double paidInterest = 0.0;
    double remainingExpectedAmount = 0.0;
    double remainingCapital = 0.0;
    double remainingInterest = 0.0;
    double remainingBalance = 0.0;
    double remainderRemainingBalance = 0.0;
};

bool allocateProportionalPartialPayment(
    double expectedAmount, double paidAmount, double capitalAllocation,
    double interestAllocation, double remainingBalance,
    ProportionalPartialPaymentAllocation *allocation, QString *error = nullptr);

} // namespace application

#endif // APPLICATION_COMMERCIAL_PARTIALPAYMENTALLOCATION_H
