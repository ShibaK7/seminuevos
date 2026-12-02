#include "presentation/commercial/saledetails/dialogpayment/extraordinarypaymentdialog.h"

#include <QDateEdit>
#include <QDoubleSpinBox>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

QString money(double amount)
{
    return QLocale(QLocale::Spanish, QLocale::Mexico)
        .toCurrencyString(amount, QStringLiteral("$"), 2);
}

QLineEdit *readOnlyField(const QString &text, QWidget *parent)
{
    auto *field = new QLineEdit(text, parent);
    field->setReadOnly(true);
    return field;
}

} // namespace

ExtraordinaryPaymentDialog::ExtraordinaryPaymentDialog(
    const application::CommercialPaymentDto &payment, int displayNumber,
    double outstandingBalance, QWidget *parent)
    : QDialog(parent)
    , m_payment(payment)
    , m_displayNumber(displayNumber)
    , m_outstandingBalance(outstandingBalance)
{
    setObjectName(QStringLiteral("extraordinaryPaymentDialog"));
    setWindowTitle(QStringLiteral("Pago a Capital Extraordinario"));
    setModal(true);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 14, 14, 12);
    layout->setSpacing(8);

    auto *folioRow = new QHBoxLayout;
    folioRow->setSpacing(7);
    folioRow->addWidget(new QLabel(QStringLiteral("Folio:"), this));
    auto *folioField = readOnlyField(QString::number(payment.saleFolio), this);
    folioField->setObjectName(QStringLiteral("extraordinarySaleFolio"));
    folioRow->addWidget(folioField, 2);
    folioRow->addWidget(new QLabel(QStringLiteral("No:"), this));
    auto *numberField = readOnlyField(QString::number(displayNumber), this);
    numberField->setObjectName(QStringLiteral("extraordinaryReceiptNumber"));
    folioRow->addWidget(numberField, 1);
    layout->addLayout(folioRow);

    auto *typeRow = new QHBoxLayout;
    typeRow->addWidget(new QLabel(QStringLiteral("Tipo de pago:"), this));
    auto *typeField = readOnlyField(
        QStringLiteral("Pago a Capital Extraordinario"), this);
    typeField->setObjectName(QStringLiteral("extraordinaryPaymentType"));
    typeRow->addWidget(typeField, 1);
    layout->addLayout(typeRow);

    auto *dateRow = new QHBoxLayout;
    dateRow->addWidget(new QLabel(QStringLiteral("Fecha de pago:"), this));
    m_paidDateEdit = new QDateEdit(this);
    m_paidDateEdit->setObjectName(QStringLiteral("extraordinaryPaidDate"));
    m_paidDateEdit->setDisplayFormat(QStringLiteral("dd/MM/yyyy"));
    m_paidDateEdit->setCalendarPopup(true);
    m_paidDateEdit->setDateRange(QDate::currentDate().addMonths(-3),
                                 QDate::currentDate());
    m_paidDateEdit->setDate(QDate::currentDate());
    dateRow->addWidget(m_paidDateEdit, 1);
    layout->addLayout(dateRow);

    auto *amountRow = new QHBoxLayout;
    amountRow->addWidget(new QLabel(QStringLiteral("Monto recibido:"), this));
    m_receivedAmountEdit = new QDoubleSpinBox(this);
    m_receivedAmountEdit->setObjectName(QStringLiteral("extraordinaryReceivedAmount"));
    m_receivedAmountEdit->setRange(0.0, qMax(0.0, outstandingBalance));
    m_receivedAmountEdit->setDecimals(2);
    m_receivedAmountEdit->setSingleStep(0.01);
    m_receivedAmountEdit->setButtonSymbols(QAbstractSpinBox::NoButtons);
    m_receivedAmountEdit->setPrefix(QStringLiteral("$ "));
    m_receivedAmountEdit->setLocale(QLocale(QLocale::Spanish, QLocale::Mexico));
    m_receivedAmountEdit->setValue(0.0);
    amountRow->addWidget(m_receivedAmountEdit, 1);
    layout->addLayout(amountRow);

    m_receivedAmountError = new QLabel(this);
    m_receivedAmountError->setObjectName(QStringLiteral("extraordinaryReceivedAmountError"));
    m_receivedAmountError->setStyleSheet(QStringLiteral("color: #c62828;"));
    m_receivedAmountError->setWordWrap(true);
    m_receivedAmountError->hide();
    layout->addWidget(m_receivedAmountError);
    connect(m_receivedAmountEdit, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, [this](double amount) {
                if (amount > 0.0 && amount <= m_outstandingBalance)
                    m_receivedAmountError->hide();
                else if (amount > m_outstandingBalance)
                    m_receivedAmountError->setText(
                        QStringLiteral(
                            "El monto recibido no puede ser mayor al saldo insoluto disponible."));
                else
                    m_receivedAmountError->hide();
            });

    auto *paymentMethodRow = new QHBoxLayout;
    paymentMethodRow->addWidget(new QLabel(QStringLiteral("Forma de pago:"), this));
    m_paymentMethodCombo = new QComboBox(this);
    m_paymentMethodCombo->setObjectName(QStringLiteral("extraordinaryPaymentMethod"));
    m_paymentMethodCombo->addItems(
        {QStringLiteral("Efectivo"), QStringLiteral("Transferencia")});
    paymentMethodRow->addWidget(m_paymentMethodCombo, 1);
    layout->addLayout(paymentMethodRow);

    auto *referenceRow = new QHBoxLayout;
    m_referenceNumberLabel = new QLabel(QStringLiteral("Número de referencia:"), this);
    m_referenceNumberLabel->setObjectName(
        QStringLiteral("extraordinaryReferenceNumberLabel"));
    m_referenceNumberEdit = new QLineEdit(this);
    m_referenceNumberEdit->setObjectName(QStringLiteral("extraordinaryReferenceNumber"));
    m_referenceNumberEdit->setMaxLength(100);
    referenceRow->addWidget(m_referenceNumberLabel);
    referenceRow->addWidget(m_referenceNumberEdit, 1);
    layout->addLayout(referenceRow);
    connect(m_paymentMethodCombo, &QComboBox::currentTextChanged,
            this, &ExtraordinaryPaymentDialog::updateReferenceVisibility);
    connect(m_referenceNumberEdit, &QLineEdit::textChanged,
            this, [this] {
                if (m_paymentMethodCombo->currentText() == QStringLiteral("Transferencia")
                    && !m_referenceNumberEdit->text().trimmed().isEmpty()) {
                    if (m_saveError)
                        m_saveError->hide();
                }
            });
    updateReferenceVisibility();

    m_saveError = new QLabel(this);
    m_saveError->setStyleSheet(QStringLiteral("color: #c62828;"));
    m_saveError->setWordWrap(true);
    m_saveError->hide();
    layout->addWidget(m_saveError);

    auto *buttonRow = new QHBoxLayout;
    buttonRow->addStretch();
    m_acceptButton = new QPushButton(QStringLiteral("Aceptar"), this);
    m_acceptButton->setProperty("class", QStringLiteral("primary"));
    m_cancelButton = new QPushButton(QStringLiteral("Cancelar"), this);
    m_cancelButton->setProperty("class", QStringLiteral("secondary"));
    buttonRow->addWidget(m_acceptButton);
    buttonRow->addWidget(m_cancelButton);
    layout->addLayout(buttonRow);

    connect(m_acceptButton, &QPushButton::clicked,
            this, &ExtraordinaryPaymentDialog::submit);
    connect(m_cancelButton, &QPushButton::clicked,
            this, &ExtraordinaryPaymentDialog::reject);
    adjustSize();
}

void ExtraordinaryPaymentDialog::submit()
{
    m_receivedAmountError->hide();
    m_saveError->hide();
    const double amount = m_receivedAmountEdit->value();
    if (amount <= 0.0) {
        m_receivedAmountError->setText(
            QStringLiteral("El monto recibido debe ser mayor a cero."));
        m_receivedAmountError->show();
        return;
    }
    if (amount > m_outstandingBalance) {
        m_receivedAmountError->setText(
            QStringLiteral(
                "El monto recibido no puede ser mayor al saldo insoluto disponible."));
        m_receivedAmountError->show();
        return;
    }

    const QDate today = QDate::currentDate();
    const QDate paidDate = m_paidDateEdit->date();
    if (paidDate < today.addMonths(-3) || paidDate > today) {
        m_saveError->setText(
            QStringLiteral("La fecha de pago debe estar entre hoy y los últimos tres meses."));
        m_saveError->show();
        return;
    }
    const QString paymentMethod = m_paymentMethodCombo->currentText();
    const QString referenceNumber = m_referenceNumberEdit->text().trimmed();
    if (paymentMethod == QStringLiteral("Transferencia") && referenceNumber.isEmpty()) {
        m_saveError->setText(
            QStringLiteral("El número de referencia es obligatorio para pagos por transferencia."));
        m_saveError->show();
        return;
    }

    QMessageBox confirmation(this);
    confirmation.setWindowTitle(QStringLiteral("Confirmar pago"));
    confirmation.setIcon(QMessageBox::Question);
    confirmation.setText(
        QStringLiteral("Se registrará un pago a capital extraordinario por %1. ¿Desea continuar?")
            .arg(money(amount)));
    QPushButton *yesButton = confirmation.addButton(
        QStringLiteral("Sí"), QMessageBox::YesRole);
    confirmation.addButton(QStringLiteral("No"), QMessageBox::NoRole);
    confirmation.exec();
    if (confirmation.clickedButton() != yesButton)
        return;

    application::CommercialExtraordinaryPaymentDto submitted;
    submitted.payment = m_payment;
    submitted.payment.installmentNumber = m_displayNumber;
    submitted.paidDate = paidDate;
    submitted.paidAmount = amount;
    submitted.displayNumber = m_displayNumber;
    submitted.paymentMethod = paymentMethod;
    submitted.referenceNumber = paymentMethod == QStringLiteral("Transferencia")
                                    ? referenceNumber : QString();
    m_acceptButton->setEnabled(false);
    m_cancelButton->setEnabled(false);
    emit this->submitted(submitted);
}

void ExtraordinaryPaymentDialog::updateReferenceVisibility()
{
    const bool isTransfer =
        m_paymentMethodCombo->currentText() == QStringLiteral("Transferencia");
    m_referenceNumberLabel->setVisible(isTransfer);
    m_referenceNumberEdit->setVisible(isTransfer);
    if (!isTransfer) {
        m_referenceNumberEdit->clear();
        if (m_saveError)
            m_saveError->hide();
    }
    adjustSize();
}

void ExtraordinaryPaymentDialog::showSaveError(const QString &message)
{
    m_acceptButton->setEnabled(true);
    m_cancelButton->setEnabled(true);
    m_saveError->setText(message);
    m_saveError->show();
}

void ExtraordinaryPaymentDialog::finishSave()
{
    QDialog::accept();
}

void ExtraordinaryPaymentDialog::reject()
{
    const QMessageBox::StandardButton answer = QMessageBox::question(
        this, QStringLiteral("Cancelar pago"),
        QStringLiteral("¿Está seguro de que desea cancelar el registro del pago extraordinario?"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer == QMessageBox::Yes)
        QDialog::reject();
}
