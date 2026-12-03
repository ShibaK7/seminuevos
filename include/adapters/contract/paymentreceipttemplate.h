#ifndef ADAPTERS_CONTRACT_PAYMENTRECEIPTTEMPLATE_H
#define ADAPTERS_CONTRACT_PAYMENTRECEIPTTEMPLATE_H

#include "application/commercial/dto/commercialdtos.h"

#include <QString>

class PaymentReceiptTemplate
{
public:
    static QString fillTemplate(const application::CommercialPaymentDto &payment,
                                QString *error);
    static QString suggestedFileName(const application::CommercialPaymentDto &payment);
    static QString suggestedFileName(const QString &saleFolio,
                                     const QString &installmentNumber);
    static bool writePdf(const QString &html, const QString &outputPath, QString *error);
};

#endif // ADAPTERS_CONTRACT_PAYMENTRECEIPTTEMPLATE_H
