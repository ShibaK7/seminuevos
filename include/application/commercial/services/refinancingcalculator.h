#ifndef APPLICATION_COMMERCIAL_SERVICES_REFINANCINGCALCULATOR_H
#define APPLICATION_COMMERCIAL_SERVICES_REFINANCINGCALCULATOR_H

#include "application/commercial/sales/dto/saledtos.h"

namespace application {

struct RefinancingBalanceDto
{
    double principalOutstanding = 0.0;
    double paymentsMade = 0.0;
    double unpaidOrdinaryInterest = 0.0;
    double unpaidInterestIva = 0.0;
    double lateInterest = 0.0;
    double totalDebt = 0.0;
};

// Calculates what is due at refinancing from the existing schedule and paid
// records. Refinanced schedule rows are historical and do not accrue again.
RefinancingBalanceDto calculateRefinancingBalance(const SaleFinancingDto &financing,
                                                  const QDate &asOfDate);

} // namespace application

#endif // APPLICATION_COMMERCIAL_SERVICES_REFINANCINGCALCULATOR_H
