#ifndef PRESENTATION_COMMERCIAL_SALEDETAILS_ISALEDETAILSVIEW_H
#define PRESENTATION_COMMERCIAL_SALEDETAILS_ISALEDETAILSVIEW_H

#include "application/commercial/dto/commercialdtos.h"

#include <QString>

namespace presentation {

class ICommercialSaleDetailsView
{
public:
    virtual ~ICommercialSaleDetailsView() = default;

    virtual void showSaleDetails(const application::CommercialSaleDetailsDto &details) = 0;
    virtual void showNextPaymentEntry(
        const application::CommercialPaymentLookupResultDto &result) = 0;
    virtual void paymentEntrySaved(int saleFolio, int installmentNumber) = 0;
    virtual void extraordinaryPaymentSaved(
        const application::CommercialPaymentDto &payment) = 0;
    virtual void showPaymentEntrySaveError(const QString &message) = 0;
    virtual void showFullSaleDetails(
        const application::CommercialSaleRegistrationDetailsDto &details) = 0;
    virtual void showSaleDetailsError(const QString &message) = 0;

protected:
    ICommercialSaleDetailsView() = default;
    ICommercialSaleDetailsView(const ICommercialSaleDetailsView &) = default;
    ICommercialSaleDetailsView &operator=(const ICommercialSaleDetailsView &) = default;
};

} // namespace presentation

#endif // PRESENTATION_COMMERCIAL_SALEDETAILS_ISALEDETAILSVIEW_H
