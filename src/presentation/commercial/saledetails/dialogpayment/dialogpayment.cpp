#include "presentation/commercial/saledetails/dialogpayment/dialogpayment.h"

#include "adapters/contract/paymentreceipttemplate.h"
#include "application/commercial/partialpaymentallocation.h"
#include "ui_dialogpayment.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDoubleSpinBox>
#include <QDir>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QSignalBlocker>
#include <cmath>

namespace {

QString money(double amount)
{
    return QLocale(QLocale::Spanish, QLocale::Mexico)
        .toCurrencyString(amount, QStringLiteral("$"), 2);
}

} // namespace

DialogPayment::DialogPayment(const application::CommercialPaymentDto &payment,
                             int paymentNumber, bool canWaiveInterest, QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::DialogPayment)
    , m_payment(payment)
    , m_canWaiveInterest(canWaiveInterest)
{
    ui->setupUi(this);
    setObjectName(QStringLiteral("dialogPayment"));
    setModal(true);
    ui->dialogTitle->hide();
    const QLocale moneyLocale(QLocale::Spanish, QLocale::Mexico);
    ui->lateRateEdit->setRange(0.0, 100.0);
    ui->lateRateEdit->setDecimals(2);
    ui->lateRateEdit->setSingleStep(0.25);
    ui->lateRateEdit->setSuffix(QStringLiteral(" %"));
    ui->lateRateEdit->setValue(5.0);
    ui->lateInterestEdit->setRange(0.0, m_payment.expectedAmount);
    ui->lateInterestEdit->setDecimals(2);
    ui->lateInterestEdit->setSingleStep(0.01);
    ui->lateInterestEdit->setPrefix(QStringLiteral("$ "));
    ui->lateInterestEdit->setLocale(moneyLocale);
    ui->expectedAmountEdit->setRange(0.0, 9999999999.99);
    ui->expectedAmountEdit->setDecimals(2);
    ui->expectedAmountEdit->setButtonSymbols(QAbstractSpinBox::NoButtons);
    ui->expectedAmountEdit->setPrefix(QStringLiteral("$ "));
    ui->expectedAmountEdit->setLocale(moneyLocale);
    ui->expectedAmountEdit->setReadOnly(true);
    ui->receivedAmountEdit->setRange(0.0, 9999999999.99);
    ui->receivedAmountEdit->setDecimals(2);
    ui->receivedAmountEdit->setSingleStep(0.01);
    ui->receivedAmountEdit->setPrefix(QStringLiteral("$ "));
    ui->receivedAmountEdit->setLocale(moneyLocale);

    ui->saleFolioEdit->setText(QString::number(payment.saleFolio));
    ui->letterEdit->setText(QString::number(paymentNumber));
    ui->scheduledDateEdit->setDisplayFormat(QStringLiteral("dd/MM/yyyy"));
    ui->scheduledDateEdit->setCalendarPopup(true);
    ui->scheduledDateEdit->setReadOnly(true);
    ui->scheduledDateEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    if (payment.scheduledDate.isValid())
        ui->scheduledDateEdit->setDate(payment.scheduledDate);

    const QDate today = QDate::currentDate();
    ui->paidDateEdit->setDisplayFormat(QStringLiteral("dd/MM/yyyy"));
    ui->paidDateEdit->setCalendarPopup(true);
    ui->paidDateEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    ui->paidDateEdit->setDateRange(today.addMonths(-3), today);
    ui->paidDateEdit->setDate(today);

    ui->expectedAmountEdit->setValue(m_payment.expectedAmount);
    ui->paymentMethodCombo->setCurrentIndex(0);
    ui->referenceNumberEdit->setText(payment.referenceNumber);
    const bool isTransfer = ui->paymentMethodCombo->currentText()
                            == QStringLiteral("Transferencia");
    ui->referenceNumberLabel->setVisible(isTransfer);
    ui->referenceNumberEdit->setVisible(isTransfer);
    ui->referenceNumberEdit->setEnabled(isTransfer);
    ui->waiveInterestCheck->setVisible(canWaiveInterest);
    ui->waiveInterestCheck->setChecked(payment.waived);
    m_waivedInterestAmount = payment.waived ? payment.lateFee : 0.0;
    ui->acceptPaymentButton->setProperty("class", QStringLiteral("primary"));
    ui->cancelPaymentButton->setProperty("class", QStringLiteral("secondary"));
    ui->paymentTypeCombo->setCurrentIndex(payment.isPartial ? 1 : 0);
    updateLateInterestVisibility();
    const bool late = payment.scheduledDate.isValid()
                      && ui->paidDateEdit->date() > payment.scheduledDate;
    if (late && payment.lateFee > 0.0) {
        ui->lateInterestEdit->setValue(payment.lateFee);
        updateRateFromLateFee();
    } else {
        updateLateFeeFromRate();
    }
    if (payment.waived && canWaiveInterest)
        updateWaiver();
    updateReceivedAmount(ui->paymentTypeCombo->currentIndex() == 0);

    connect(ui->paidDateEdit, &QDateEdit::dateChanged,
            this, [this] {
                updateLateInterestVisibility();
            });
    connect(ui->paymentMethodCombo, &QComboBox::currentTextChanged,
            this, [this](const QString &paymentMethod) {
                const bool isTransfer = paymentMethod == QStringLiteral("Transferencia");
                ui->referenceNumberLabel->setVisible(isTransfer);
                ui->referenceNumberEdit->setVisible(isTransfer);
                ui->referenceNumberEdit->setEnabled(isTransfer);
                ui->saveErrorLabel->clear();
                adjustSize();
            });
    connect(ui->paymentTypeCombo, &QComboBox::currentIndexChanged,
            this, [this](int paymentTypeIndex) {
                if (paymentTypeIndex == 1) {
                    ui->receivedAmountEdit->setReadOnly(false);
                    ui->receivedAmountEdit->setValue(0.0);
                } else {
                    updateReceivedAmount(true);
                }
            });
    connect(ui->lateRateEdit, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, &DialogPayment::updateLateFeeFromRate);
    connect(ui->lateInterestEdit, qOverload<double>(&QDoubleSpinBox::valueChanged),
            this, &DialogPayment::updateRateFromLateFee);
    connect(ui->waiveInterestCheck, &QCheckBox::toggled,
            this, &DialogPayment::updateWaiver);
    connect(ui->acceptPaymentButton, &QPushButton::clicked,
            this, &DialogPayment::submit);
    connect(ui->cancelPaymentButton, &QPushButton::clicked,
            this, &DialogPayment::reject);
    adjustSize();
}

DialogPayment::~DialogPayment()
{
    delete ui;
}

void DialogPayment::updateLateInterestVisibility()
{
    const bool late = m_payment.scheduledDate.isValid()
                      && ui->paidDateEdit->date() > m_payment.scheduledDate;
    if (!late && m_canWaiveInterest && ui->waiveInterestCheck->isChecked()) {
        const QSignalBlocker blocker(ui->waiveInterestCheck);
        ui->waiveInterestCheck->setChecked(false);
    }
    ui->waiveInterestCheck->setVisible(m_canWaiveInterest && late);
    ui->lateRateLabel->setVisible(late);
    ui->lateRateEdit->setVisible(late);
    ui->lateRateError->setVisible(late && !ui->lateRateError->text().isEmpty());
    ui->lateInterestLabel->setVisible(late);
    ui->lateInterestEdit->setVisible(late);
    ui->lateInterestError->setVisible(
        late && !ui->lateInterestError->text().isEmpty());
    if (!late) {
        ui->lateRateError->clear();
        ui->lateInterestError->clear();
        m_updatingLateInterest = true;
        ui->lateInterestEdit->setValue(0.0);
        m_updatingLateInterest = false;
    } else if (ui->lateInterestEdit->value() == 0.0) {
        updateLateFeeFromRate();
    }
    updateReceivedAmount(ui->paymentTypeCombo->currentIndex() == 0);
    adjustSize();
}

void DialogPayment::updateLateFeeFromRate()
{
    if (m_updatingLateInterest)
        return;

    const bool late = m_payment.scheduledDate.isValid()
                      && ui->paidDateEdit->date() > m_payment.scheduledDate;
    if (!late) {
        m_updatingLateInterest = true;
        ui->lateInterestEdit->setValue(0.0);
        m_updatingLateInterest = false;
        updateReceivedAmount(ui->paymentTypeCombo->currentIndex() == 0);
        return;
    }

    m_updatingLateInterest = true;
    ui->lateInterestEdit->setValue(
        m_payment.expectedAmount * ui->lateRateEdit->value() / 100.0);
    m_updatingLateInterest = false;
    updateReceivedAmount(ui->paymentTypeCombo->currentIndex() == 0);
}

void DialogPayment::updateRateFromLateFee()
{
    if (m_updatingLateInterest || m_payment.expectedAmount <= 0.0)
        return;

    m_updatingLateInterest = true;
    ui->lateRateEdit->setValue(
        ui->lateInterestEdit->value() / m_payment.expectedAmount * 100.0);
    m_updatingLateInterest = false;
    updateReceivedAmount(ui->paymentTypeCombo->currentIndex() == 0);
}

void DialogPayment::updateReceivedAmount(bool resetValue)
{
    const bool waived = m_canWaiveInterest
                            ? ui->waiveInterestCheck->isChecked()
                            : m_payment.waived;
    const double lateFee = waived ? 0.0 : ui->lateInterestEdit->value();
    const double suggestedAmount = m_payment.expectedAmount + lateFee;
    const bool partialPayment = ui->paymentTypeCombo->currentIndex() == 1;
    ui->receivedAmountEdit->setReadOnly(!partialPayment);
    if (resetValue)
        ui->receivedAmountEdit->setValue(suggestedAmount);
}

void DialogPayment::updateWaiver()
{
    const bool waived = ui->waiveInterestCheck->isChecked();
    if (waived) {
        m_waivedInterestAmount = ui->lateInterestEdit->value();
    } else if (!waived && m_waivedInterestAmount > 0.0) {
        ui->lateInterestEdit->setValue(m_waivedInterestAmount);
    }
    if (waived) {
        ui->lateRateError->clear();
        ui->lateInterestError->clear();
    }
    updateReceivedAmount(ui->paymentTypeCombo->currentIndex() == 0);
    adjustSize();
}

bool DialogPayment::validate()
{
    ui->expectedAmountError->clear();
    ui->lateRateError->clear();
    ui->lateInterestError->clear();
    ui->receivedAmountError->clear();
    ui->saveErrorLabel->clear();

    bool valid = true;
    if (m_payment.expectedAmount <= 0.0 || !std::isfinite(m_payment.expectedAmount)) {
        ui->expectedAmountError->setText(
            QStringLiteral("No se encontró un monto esperado válido para esta mensualidad."));
        valid = false;
    }
    if (ui->paymentTypeCombo->currentIndex() < 0) {
        ui->saveErrorLabel->setText(QStringLiteral("Selecciona el tipo de pago."));
        valid = false;
    }
    if (ui->paymentMethodCombo->currentText() == QStringLiteral("Transferencia")
        && ui->referenceNumberEdit->text().trimmed().isEmpty()) {
        ui->saveErrorLabel->setText(
            QStringLiteral("Ingresa el número de referencia para pagos por transferencia."));
        valid = false;
    }

    const double receivedAmount = ui->receivedAmountEdit->value();
    if (!std::isfinite(receivedAmount) || receivedAmount <= 0.0) {
        ui->receivedAmountError->setText(
            QStringLiteral("Ingresa un monto recibido mayor a cero con hasta dos decimales."));
        valid = false;
    } else if (ui->paymentTypeCombo->currentIndex() == 1
               && receivedAmount > ui->expectedAmountEdit->value()) {
        ui->receivedAmountError->setText(
            QStringLiteral("El monto recibido no puede ser mayor al pago esperado."));
        valid = false;
    }

    const bool partialPayment = ui->paymentTypeCombo->currentIndex() == 1;
    const bool latePartialPayment =
        partialPayment && ui->paidDateEdit->date() > ui->scheduledDateEdit->date();
    const bool earlyAcquisitionPartialPayment =
        partialPayment && m_payment.vehicleAcquired
        && ui->scheduledDateEdit->date() > ui->paidDateEdit->date();
    const bool includeInterestIva = m_payment.vehicleAcquired
                                    && (latePartialPayment
                                        || earlyAcquisitionPartialPayment);
    if (partialPayment && receivedAmount > 0.0) {
        application::ProportionalPartialPaymentAllocation allocation;
        QString allocationError;
        if (!application::allocateProportionalPartialPayment(
                m_payment.expectedAmount, receivedAmount, m_payment.capitalAllocation,
                m_payment.interestAllocation, m_payment.remainingBalance,
                includeInterestIva,
                &allocation, &allocationError)) {
            ui->receivedAmountError->setText(allocationError);
            valid = false;
        } else if (latePartialPayment) {
            const bool waived = m_canWaiveInterest
                                    ? ui->waiveInterestCheck->isChecked()
                                    : m_payment.waived;
            const double lateFee = waived ? 0.0 : ui->lateInterestEdit->value();
            double remainingBalance = 0.0;
            QString balanceError;
            if (!application::latePartialRemainingBalance(
                    m_payment.remainingBalance + m_payment.capitalAllocation,
                    allocation.paidCapital,
                    lateFee, &remainingBalance, &balanceError)) {
                ui->receivedAmountError->setText(balanceError);
                valid = false;
            }
        }
    }

    const bool late = m_payment.scheduledDate.isValid()
                      && ui->paidDateEdit->date() > m_payment.scheduledDate;
    if (late) {
        const bool waived = m_canWaiveInterest
                                ? ui->waiveInterestCheck->isChecked()
                                : m_payment.waived;
        const double rate = ui->lateRateEdit->value();
        if (!std::isfinite(rate) || rate > 100.0 || (!waived && rate < 1.0)) {
            ui->lateRateError->setText(
                QStringLiteral("La tasa debe estar entre 1% y 100%."));
            valid = false;
        }

        const double lateFee = ui->lateInterestEdit->value();
        if (!std::isfinite(lateFee)
            || (!waived && lateFee < m_payment.expectedAmount * 0.01)) {
            ui->lateInterestError->setText(
                QStringLiteral("Los intereses tardíos deben ser al menos el 1% del pago esperado."));
            valid = false;
        } else if (lateFee > m_payment.expectedAmount) {
            ui->lateInterestError->setText(
                QStringLiteral("Los intereses tardíos no pueden superar el 100% del pago esperado."));
            valid = false;
        }
    }
    return valid;
}

void DialogPayment::submit()
{
    if (!validate())
        return;

    const bool waived = m_canWaiveInterest
                            ? ui->waiveInterestCheck->isChecked()
                            : m_payment.waived;
    const double lateFee = waived ? 0.0 : ui->lateInterestEdit->value();
    const double receivedAmount = ui->receivedAmountEdit->value();

    application::CommercialPaymentDto payment = m_payment;
    payment.paidDate = ui->paidDateEdit->date();
    payment.installmentNumber = 0;
    payment.lateFee = lateFee;
    payment.paidAmount = receivedAmount;
    payment.isPartial = ui->paymentTypeCombo->currentIndex() == 1;
    payment.status = payment.isPartial ? QStringLiteral("Parcial")
                                       : QStringLiteral("Pagado");
    payment.paymentMethod = ui->paymentMethodCombo->currentText();
    payment.referenceNumber = ui->referenceNumberEdit->text().trimmed();
    payment.waived = waived;
    if (payment.isPartial) {
        const bool earlyAcquisitionPartialPayment =
            payment.vehicleAcquired && payment.scheduledDate > payment.paidDate;
        const bool latePartialPayment = payment.paidDate > payment.scheduledDate;
        const bool includeInterestIva = payment.vehicleAcquired
                                        && (earlyAcquisitionPartialPayment
                                            || latePartialPayment);
        application::ProportionalPartialPaymentAllocation allocation;
        QString allocationError;
        if (!application::allocateProportionalPartialPayment(
                payment.expectedAmount, receivedAmount, payment.capitalAllocation,
                payment.interestAllocation, payment.remainingBalance,
                includeInterestIva,
                &allocation, &allocationError)) {
            ui->receivedAmountError->setText(allocationError);
            return;
        }
        payment.capitalAllocation = allocation.paidCapital;
        payment.interestAllocation = allocation.paidInterest;
        payment.remainingBalance = allocation.remainingBalance;
        if (payment.paidDate > ui->scheduledDateEdit->date()) {
            double remainingBalance = 0.0;
            QString balanceError;
            if (!application::latePartialRemainingBalance(
                    m_payment.remainingBalance + m_payment.capitalAllocation,
                    allocation.paidCapital,
                    payment.lateFee, &remainingBalance, &balanceError)) {
                ui->receivedAmountError->setText(balanceError);
                return;
            }
            payment.remainingBalance = remainingBalance;
        }
    }
    payment.notes.clear();
    if (payment.isPartial) {
        payment.notes = QStringLiteral("Pago parcial");
    } else if (ui->scheduledDateEdit->date() > ui->paidDateEdit->date()) {
        payment.notes = QStringLiteral("Pago completo");
    }
    if (!ui->waiveInterestCheck->isHidden()) {
        const QString lateInterestNote = waived
            ? QStringLiteral("Intereses adicionales condonados por pago tardio: %1")
            : QStringLiteral("Intereses adicionales por pago tardio: %1");
        if (!payment.notes.isEmpty())
            payment.notes += QLatin1Char('\n');
        payment.notes += lateInterestNote.arg(money(ui->lateInterestEdit->value()));
    }

    QMessageBox confirmation(this);
    confirmation.setWindowTitle(QStringLiteral("Confirmar pago"));
    confirmation.setIcon(QMessageBox::Question);
    confirmation.setText(QStringLiteral("Se registrará el pago por %1. ¿Deseas continuar?")
                             .arg(money(receivedAmount)));
    QPushButton *continueButton =
        confirmation.addButton(QStringLiteral("Continuar"), QMessageBox::AcceptRole);
    confirmation.addButton(QStringLiteral("Cancelar"), QMessageBox::RejectRole);
    confirmation.exec();
    if (confirmation.clickedButton() != continueButton)
        return;

    m_payment = payment;
    ui->acceptPaymentButton->setEnabled(false);
    ui->cancelPaymentButton->setEnabled(false);
    emit submitted(m_payment);
}

void DialogPayment::showSaveError(const QString &message)
{
    ui->acceptPaymentButton->setEnabled(true);
    ui->cancelPaymentButton->setEnabled(true);
    ui->saveErrorLabel->setText(message);
}

void DialogPayment::saveReceiptFromDatabase(int saleFolio, int installmentNumber)
{
    if (saleFolio <= 0 || installmentNumber <= 0) {
        QMessageBox::warning(
            this, QStringLiteral("Guardar recibo"),
            QStringLiteral("El pago quedó registrado, pero no se obtuvo su folio desde la base de datos."));
        finishSave();
        return;
    }

    m_payment.saleFolio = saleFolio;
    m_payment.installmentNumber = installmentNumber;
    const QString downloadsDirectory =
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (downloadsDirectory.isEmpty()) {
        QMessageBox::warning(
            this, QStringLiteral("Guardar recibo"),
            QStringLiteral("El pago quedó registrado, pero no se encontró la carpeta de Descargas."));
        finishSave();
        return;
    }

    QFileDialog receiptDialog(this, QStringLiteral("Guardar recibo de cobro"),
                              downloadsDirectory, QStringLiteral("Archivo PDF (*.pdf)"));
    receiptDialog.setObjectName(QStringLiteral("paymentReceiptFileDialog"));
    receiptDialog.setAcceptMode(QFileDialog::AcceptSave);
    receiptDialog.setDefaultSuffix(QStringLiteral("pdf"));
    receiptDialog.setOption(QFileDialog::DontUseNativeDialog,
                            QApplication::platformName() == QStringLiteral("offscreen"));
    receiptDialog.selectFile(PaymentReceiptTemplate::suggestedFileName(
        QString::number(saleFolio), QString::number(installmentNumber)));
    if (receiptDialog.exec() != QDialog::Accepted
        || receiptDialog.selectedFiles().isEmpty()) {
        QMessageBox::information(
            this, QStringLiteral("Guardar recibo"),
            QStringLiteral("El pago quedó registrado, pero no se guardó el recibo."));
        finishSave();
        return;
    }

    const QString outputPath = receiptDialog.selectedFiles().constFirst();
    QString receiptError;
    const QString html = PaymentReceiptTemplate::fillTemplate(m_payment, &receiptError);
    if (html.isEmpty()
        || !PaymentReceiptTemplate::writePdf(html, outputPath, &receiptError)) {
        QMessageBox::warning(
            this, QStringLiteral("Guardar recibo"),
            QStringLiteral("El pago quedó registrado, pero no se pudo guardar el recibo: %1")
                .arg(receiptError));
    }
    finishSave();
}

void DialogPayment::finishSave()
{
    m_discardConfirmed = true;
    QDialog::accept();
}

bool DialogPayment::confirmDiscard()
{
    QMessageBox message(this);
    message.setWindowTitle(QStringLiteral("Cancelar registro de pago"));
    message.setIcon(QMessageBox::Question);
    message.setText(QStringLiteral(
        "¿Estás seguro de cancelar? Se perderá la información capturada."));
    QPushButton *discardButton =
        message.addButton(QStringLiteral("Sí, descartar"), QMessageBox::DestructiveRole);
    message.addButton(QStringLiteral("No, seguir editando"), QMessageBox::RejectRole);
    message.exec();
    return message.clickedButton() == discardButton;
}

void DialogPayment::reject()
{
    if (!m_discardConfirmed && !confirmDiscard())
        return;
    QDialog::reject();
}
