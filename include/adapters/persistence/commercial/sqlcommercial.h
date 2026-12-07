#ifndef ADAPTERS_PERSISTENCE_COMMERCIAL_SQLCOMMERCIAL_H
#define ADAPTERS_PERSISTENCE_COMMERCIAL_SQLCOMMERCIAL_H

#include "application/commercial/ports/commercialreader.h"
#include "application/commercial/ports/commercialpaymentwriter.h"

class ConnectionPool;

class SqlCommercial final : public application::CommercialReader,
                            public application::CommercialPaymentWriter
{
public:
    explicit SqlCommercial(ConnectionPool &pool);

    QList<application::CommercialSaleDto> search(
        const application::CommercialFilterDto &filter, QString *error) override;
    application::CommercialSaleDetailsDto saleDetails(int folio, QString *error) override;
    application::CommercialPaymentLookupResultDto nextUnpaidPayment(
        int saleFolio) override;
    application::CommercialSaleRegistrationDetailsDto saleRegistrationDetails(
        int folio, QString *error) override;
    bool updatePaymentWaiver(int paymentFolio, bool waived, domain::UserRole role,
                             QString *error) override;
    bool updatePaymentStatusesForSchedule(int saleFolio, const QDate &currentDate,
                                          QString *error) override;
    bool recordPayment(const application::CommercialPaymentDto &payment,
                       domain::UserRole role,
                       int *saleFolio,
                       int *installmentNumber,
                       QString *error) override;
    bool recordExtraordinaryPayment(
        const application::CommercialExtraordinaryPaymentDto &payment,
        int *saleFolio,
        int *installmentNumber,
        QString *error) override;
    bool refinanceSale(const application::SaleRefinancingDto &refinancing,
                       QString *error) override;

private:
    ConnectionPool &m_pool;
};

#endif // ADAPTERS_PERSISTENCE_COMMERCIAL_SQLCOMMERCIAL_H
