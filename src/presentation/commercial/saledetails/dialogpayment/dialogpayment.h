#ifndef PRESENTATION_COMMERCIAL_SALEDETAILS_DIALOGPAYMENT_H
#define PRESENTATION_COMMERCIAL_SALEDETAILS_DIALOGPAYMENT_H

#include "application/commercial/dto/commercialdtos.h"

#include <QDialog>

namespace Ui {
class DialogPayment;
}

class DialogPayment final : public QDialog
{
    Q_OBJECT

public:
    explicit DialogPayment(const application::CommercialPaymentDto &payment,
                           int paymentNumber, bool canWaiveInterest,
                           QWidget *parent = nullptr);
    ~DialogPayment() override;

    void showSaveError(const QString &message);
    void saveReceiptFromDatabase(int saleFolio, int installmentNumber);
    void finishSave();

public slots:
    void reject() override;

signals:
    void submitted(const application::CommercialPaymentDto &payment);

private:
    bool validate();
    void updateLateInterestVisibility();
    void updateLateFeeFromRate();
    void updateRateFromLateFee();
    void updateReceivedAmount(bool resetValue = false);
    void updateWaiver();
    void submit();
    bool confirmDiscard();

    Ui::DialogPayment *ui;
    application::CommercialPaymentDto m_payment;
    const bool m_canWaiveInterest;
    double m_waivedInterestAmount = 0.0;
    bool m_updatingLateInterest = false;
    bool m_discardConfirmed = false;
};

#endif // PRESENTATION_COMMERCIAL_SALEDETAILS_DIALOGPAYMENT_H
