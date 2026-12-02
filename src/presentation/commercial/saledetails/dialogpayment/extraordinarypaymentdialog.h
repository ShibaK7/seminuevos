#ifndef PRESENTATION_COMMERCIAL_SALEDETAILS_DIALOGPAYMENT_EXTRAORDINARYPAYMENTDIALOG_H
#define PRESENTATION_COMMERCIAL_SALEDETAILS_DIALOGPAYMENT_EXTRAORDINARYPAYMENTDIALOG_H

#include "application/commercial/dto/commercialdtos.h"

#include <QDialog>

class QDoubleSpinBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QDateEdit;
class QPushButton;

class ExtraordinaryPaymentDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit ExtraordinaryPaymentDialog(
        const application::CommercialPaymentDto &payment, int displayNumber,
        double outstandingBalance, QWidget *parent = nullptr);

    void showSaveError(const QString &message);
    void finishSave();

public slots:
    void reject() override;

signals:
    void submitted(const application::CommercialExtraordinaryPaymentDto &payment);

private:
    void submit();

    application::CommercialPaymentDto m_payment;
    const int m_displayNumber;
    const double m_outstandingBalance;
    QDateEdit *m_paidDateEdit = nullptr;
    QDoubleSpinBox *m_receivedAmountEdit = nullptr;
    QComboBox *m_paymentMethodCombo = nullptr;
    QLabel *m_referenceNumberLabel = nullptr;
    QLineEdit *m_referenceNumberEdit = nullptr;
    QLabel *m_receivedAmountError = nullptr;
    QLabel *m_saveError = nullptr;
    QPushButton *m_acceptButton = nullptr;
    QPushButton *m_cancelButton = nullptr;
    void updateReferenceVisibility();
};

#endif // PRESENTATION_COMMERCIAL_SALEDETAILS_DIALOGPAYMENT_EXTRAORDINARYPAYMENTDIALOG_H
