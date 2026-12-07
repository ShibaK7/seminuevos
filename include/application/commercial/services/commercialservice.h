#ifndef APPLICATION_COMMERCIAL_SERVICES_COMMERCIALSERVICE_H
#define APPLICATION_COMMERCIAL_SERVICES_COMMERCIALSERVICE_H

#include "application/commercial/dto/commercialdtos.h"
#include "application/commercial/ports/commercialpaymentwriter.h"
#include "application/commercial/ports/commercialreader.h"

namespace application {

class CommercialService final
{
public:
    CommercialService(CommercialReader &reader, CommercialPaymentWriter &writer);

    CommercialResultDto search(const CommercialFilterDto &filter) const;
    CommercialSaleDetailsResultDto saleDetails(int folio) const;
    CommercialPaymentLookupResultDto nextUnpaidPayment(int saleFolio) const;
    CommercialSaleRegistrationDetailsResultDto saleRegistrationDetails(int folio) const;
    CommercialWriteResultDto updatePaymentWaiver(int paymentFolio, bool waived,
                                                  domain::UserRole role) const;
    CommercialWriteResultDto recordPayment(const CommercialPaymentDto &payment,
                                            domain::UserRole role) const;
    CommercialWriteResultDto recordExtraordinaryPayment(
        const CommercialExtraordinaryPaymentDto &payment) const;
    CommercialWriteResultDto refinanceSale(const SaleRefinancingDto &refinancing,
                                            domain::UserRole role) const;

private:
    CommercialReader &m_reader;
    CommercialPaymentWriter &m_writer;
};

} // namespace application

#endif // APPLICATION_COMMERCIAL_SERVICES_COMMERCIALSERVICE_H
