#include "application/commercial/services/commercialservice.h"
#include "adapters/contract/promissorynoteprinter.h"
#include "presentation/commercial/commercialmainview.h"
#include "presentation/commercial/commercialpresenter.h"
#include "presentation/commercial/saledetails/dialogpayment/dialogpayment.h"
#include "presentation/commercial/saledetails/dialogpayment/extraordinarypaymentdialog.h"
#include "presentation/commercial/saledetails/SaleDetails.h"
#include "presentation/commercial/saledetails/saledetailspresenter.h"
#include "presentation/commercial/registration/saledetailsview.h"
#include "presentation/commercial/registration/salepaymentconditions.h"
#include "presentation/commercial/registration/salewizardview.h"
#include "presentation/common/components/outlinebutton.h"
#include "presentation/shell/mainwindow.h"
#include "presentation/common/tasks/taskrunner.h"

#include <QComboBox>
#include <QCheckBox>
#include <QDateEdit>
#include <QDoubleSpinBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QApplication>
#include <QDialog>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QMenu>
#include <QPushButton>
#include <QTimer>
#include <QTemporaryDir>
#include <QTableWidget>
#include <QTableView>
#include <QHeaderView>
#include <QStackedWidget>
#include <algorithm>
#include <QTemporaryDir>
#include <QtTest>

namespace {

class InlineTaskRunner final : public presentation::TaskRunner
{
protected:
    void submit(std::function<void()> work, std::function<void()> done) override
    {
        work();
        done();
    }
};

class FakeCommercialReader final : public application::CommercialReader,
                                   public application::CommercialPaymentWriter
{
public:
    application::CommercialFilterDto lastFilter;
    application::CommercialSaleDetailsDto details;
    application::CommercialSaleRegistrationDetailsDto registrationDetails;
    application::CommercialPaymentLookupResultDto nextPayment;
    int registrationDetailReads = 0;
    int waiverUpdates = 0;
    int paymentStatusUpdates = 0;
    int lastStatusSaleFolio = -1;
    QDate lastStatusUpdateDate;
    bool paymentStatusUpdateResult = true;
    int nextPaymentReads = 0;
    int paymentWrites = 0;
    int extraordinaryPaymentWrites = 0;
    int databaseSaleFolio = -1;
    int databaseInstallmentNumber = -1;
    int lastPaymentFolio = -1;
    bool lastWaiverValue = false;
    int refinancingWrites = 0;
    application::SaleRefinancingDto lastRefinancing;
    application::CommercialPaymentDto lastRecordedPayment;
    application::CommercialExtraordinaryPaymentDto lastExtraordinaryPayment;

    QList<application::CommercialSaleDto> search(
        const application::CommercialFilterDto &filter, QString *) override
    {
        lastFilter = filter;
        application::CommercialSaleDto sale;
        sale.folio = 42;
        sale.saleDate = QDate(2026, 6, 12);
        sale.buyerName = QStringLiteral("Ana López");
        sale.model = QStringLiteral("Versa");
        sale.yearModel = 2022;
        sale.paymentType = QStringLiteral("Contado");
        sale.totalAmount = 250000.0;
        sale.status = QStringLiteral("Pago Completo");
        sale.paidAmount = 200000.0;
        sale.balanceDue = 50000.0;
        return {sale};
    }

    application::CommercialSaleDetailsDto saleDetails(int, QString *) override
    {
        return details;
    }

    bool updatePaymentStatusesForSchedule(int saleFolio, const QDate &currentDate,
                                          QString *error) override
    {
        ++paymentStatusUpdates;
        lastStatusSaleFolio = saleFolio;
        lastStatusUpdateDate = currentDate;
        if (!paymentStatusUpdateResult) {
            if (error)
                *error = QStringLiteral("No se pudieron actualizar los estatus de pago.");
            return false;
        }

        for (application::CommercialPaymentDto &payment : details.payments) {
            if (payment.saleFolio == saleFolio
                && payment.scheduledDate < currentDate
                && !payment.paidDate.isValid()
                && payment.paidAmount == 0.0
                && (payment.status == QStringLiteral("Pendiente")
                    || payment.status == QStringLiteral("Atrasado"))) {
                payment.status = QStringLiteral("Atrasado");
            }
        }
        if (error)
            error->clear();
        return true;
    }

    application::CommercialPaymentLookupResultDto nextUnpaidPayment(int saleFolio) override
    {
        ++nextPaymentReads;
        if (nextPayment.payment.saleFolio != saleFolio)
            return {};
        return nextPayment;
    }

    application::CommercialSaleRegistrationDetailsDto saleRegistrationDetails(
        int, QString *) override
    {
        ++registrationDetailReads;
        return registrationDetails;
    }

    bool updatePaymentWaiver(int paymentFolio, bool waived, domain::UserRole role,
                             QString *error) override
    {
        if (role != domain::UserRole::Admin) {
            if (error)
                *error = QStringLiteral("Solo un Administrador puede modificar condonaciones.");
            return false;
        }
        ++waiverUpdates;
        lastPaymentFolio = paymentFolio;
        lastWaiverValue = waived;
        return true;
    }

    bool recordPayment(const application::CommercialPaymentDto &payment,
                       domain::UserRole,
                       int *saleFolio,
                       int *installmentNumber,
                       QString *error) override
    {
        ++paymentWrites;
        lastRecordedPayment = payment;
        if (saleFolio)
            *saleFolio = databaseSaleFolio > 0 ? databaseSaleFolio : payment.saleFolio;
        if (installmentNumber) {
            *installmentNumber = databaseInstallmentNumber > 0
                                     ? databaseInstallmentNumber
                                     : payment.installmentNumber;
        }
        if (error)
            error->clear();
        return true;
    }

    bool recordExtraordinaryPayment(
        const application::CommercialExtraordinaryPaymentDto &payment,
        int *saleFolio,
        int *installmentNumber,
        QString *error) override
    {
        ++extraordinaryPaymentWrites;
        lastExtraordinaryPayment = payment;
        if (saleFolio)
            *saleFolio = databaseSaleFolio > 0
                             ? databaseSaleFolio : payment.payment.saleFolio;
        if (installmentNumber) {
            *installmentNumber = databaseInstallmentNumber > 0
                                     ? databaseInstallmentNumber
                                     : payment.payment.installmentNumber;
        }
        if (error)
            error->clear();
        return true;
    }

    bool refinanceSale(const application::SaleRefinancingDto &refinancing,
                       QString *error) override
    {
        ++refinancingWrites;
        lastRefinancing = refinancing;
        if (error)
            error->clear();
        return true;
    }
};

void schedulePaymentReceiptSave(const QString &outputPath, bool confirm = true,
                                const QString &expectedInitialFileName = {})
{
    QTimer::singleShot(0, qApp, [outputPath, confirm, expectedInitialFileName] {
        auto *confirmation =
            qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!confirmation)
            return;

        if (!confirm) {
            for (QAbstractButton *button : confirmation->buttons()) {
                if (button->text() == QStringLiteral("Cancelar")) {
                    button->click();
                    return;
                }
            }
            return;
        }

        QAbstractButton *continueButton = nullptr;
        for (QAbstractButton *button : confirmation->buttons()) {
            if (button->text() == QStringLiteral("Continuar")) {
                continueButton = button;
                break;
            }
        }
        if (!continueButton)
            return;

        QTimer::singleShot(0, qApp, [outputPath, expectedInitialFileName] {
            QFileDialog *fileDialog = nullptr;
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                if (widget->objectName() == QStringLiteral("paymentReceiptFileDialog")) {
                    fileDialog = qobject_cast<QFileDialog *>(widget);
                    break;
                }
            }
            if (!fileDialog)
                return;
            QTimer::singleShot(5000, fileDialog, [fileDialog] {
                fileDialog->reject();
            });
            if (!expectedInitialFileName.isEmpty()) {
                const QStringList selectedFiles = fileDialog->selectedFiles();
                QVERIFY(!selectedFiles.isEmpty());
                QCOMPARE(QFileInfo(selectedFiles.constFirst()).fileName(),
                         expectedInitialFileName);
            }
            fileDialog->selectFile(outputPath);
            auto *buttons = fileDialog->findChild<QDialogButtonBox *>();
            if (buttons && buttons->button(QDialogButtonBox::Save))
                buttons->button(QDialogButtonBox::Save)->click();
        });
        continueButton->click();
    });
}

} // namespace

class TstCommercialView : public QObject
{
    Q_OBJECT

private slots:
    void extraordinaryPaymentDialogValidatesZeroAmount()
    {
        application::CommercialPaymentDto payment;
        payment.folio = 17;
        payment.saleFolio = 42;
        ExtraordinaryPaymentDialog dialog(payment, 3, 1000.0);

        auto *amount = dialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("extraordinaryReceivedAmount"));
        auto *date = dialog.findChild<QDateEdit *>(
            QStringLiteral("extraordinaryPaidDate"));
        auto *saleFolio = dialog.findChild<QLineEdit *>(
            QStringLiteral("extraordinarySaleFolio"));
        auto *receiptNumber = dialog.findChild<QLineEdit *>(
            QStringLiteral("extraordinaryReceiptNumber"));
        auto *paymentType = dialog.findChild<QLineEdit *>(
            QStringLiteral("extraordinaryPaymentType"));
        auto *method = dialog.findChild<QComboBox *>(
            QStringLiteral("extraordinaryPaymentMethod"));
        auto *referenceLabel = dialog.findChild<QLabel *>(
            QStringLiteral("extraordinaryReferenceNumberLabel"));
        auto *reference = dialog.findChild<QLineEdit *>(
            QStringLiteral("extraordinaryReferenceNumber"));
        auto *validation = dialog.findChild<QLabel *>(
            QStringLiteral("extraordinaryReceivedAmountError"));
        QVERIFY(amount);
        QVERIFY(date);
        QVERIFY(saleFolio);
        QVERIFY(receiptNumber);
        QVERIFY(paymentType);
        QVERIFY(method);
        QVERIFY(referenceLabel);
        QVERIFY(reference);
        QVERIFY(validation);
        QCOMPARE(saleFolio->text(), QStringLiteral("42"));
        QCOMPARE(receiptNumber->text(), QStringLiteral("3"));
        QCOMPARE(paymentType->text(), QStringLiteral("Pago a Capital Extraordinario"));
        QVERIFY(saleFolio->isReadOnly());
        QVERIFY(receiptNumber->isReadOnly());
        QVERIFY(paymentType->isReadOnly());
        QCOMPARE(method->currentText(), QStringLiteral("Efectivo"));
        QVERIFY(referenceLabel->isHidden());
        QVERIFY(reference->isHidden());
        method->setCurrentText(QStringLiteral("Transferencia"));
        QVERIFY(!referenceLabel->isHidden());
        QVERIFY(!reference->isHidden());
        reference->setText(QStringLiteral("TR-123"));
        method->setCurrentText(QStringLiteral("Efectivo"));
        QVERIFY(referenceLabel->isHidden());
        QVERIFY(reference->isHidden());
        QVERIFY(reference->text().isEmpty());
        method->setCurrentText(QStringLiteral("Transferencia"));
        reference->setText(QStringLiteral("TR-123"));
        QCOMPARE(amount->value(), 0.0);
        QCOMPARE(amount->maximum(), 1000.0);
        QCOMPARE(date->date(), QDate::currentDate());
        QCOMPARE(date->minimumDate(), QDate::currentDate().addMonths(-3));
        QCOMPARE(date->maximumDate(), QDate::currentDate());

        QPushButton *acceptButton = nullptr;
        for (QPushButton *button : dialog.findChildren<QPushButton *>()) {
            if (button->text() == QStringLiteral("Aceptar")) {
                acceptButton = button;
                break;
            }
        }
        QVERIFY(acceptButton);
        acceptButton->click();
        QCOMPARE(validation->text(),
                 QStringLiteral("El monto recibido debe ser mayor a cero."));
        QVERIFY(!validation->isHidden());

        amount->setValue(10.0);
        QVERIFY(validation->isHidden());
    }

    void extraordinaryPaymentServiceValidatesBeforeWriting()
    {
        FakeCommercialReader reader;
        application::CommercialService service(reader, reader);
        application::CommercialExtraordinaryPaymentDto payment;
        payment.payment.folio = 17;
        payment.payment.saleFolio = 42;
        payment.paidDate = QDate::currentDate();
        payment.outstandingBalance = 1000.0;
        payment.paidAmount = 0.0;
        payment.paymentMethod = QStringLiteral("Efectivo");

        QVERIFY(!service.recordExtraordinaryPayment(payment).ok);
        QCOMPARE(reader.extraordinaryPaymentWrites, 0);

        payment.paidAmount = 1.251;
        QVERIFY(!service.recordExtraordinaryPayment(payment).ok);
        QCOMPARE(reader.extraordinaryPaymentWrites, 0);

        payment.paidAmount = 1.25;
        payment.outstandingBalance = 0.0;
        QVERIFY(!service.recordExtraordinaryPayment(payment).ok);
        QCOMPARE(reader.extraordinaryPaymentWrites, 0);
        payment.outstandingBalance = 1.0;
        QVERIFY(!service.recordExtraordinaryPayment(payment).ok);
        QCOMPARE(reader.extraordinaryPaymentWrites, 0);

        payment.outstandingBalance = 1000.0;
        payment.paidAmount = 1.25;
        reader.databaseSaleFolio = 142;
        reader.databaseInstallmentNumber = 9;
        const auto firstSavedPayment = service.recordExtraordinaryPayment(payment);
        QVERIFY(firstSavedPayment.ok);
        QCOMPARE(firstSavedPayment.saleFolio, 142);
        QCOMPARE(firstSavedPayment.installmentNumber, 9);
        QCOMPARE(reader.extraordinaryPaymentWrites, 1);
        payment.paymentMethod = QStringLiteral("Transferencia");
        payment.referenceNumber.clear();
        QVERIFY(!service.recordExtraordinaryPayment(payment).ok);
        QCOMPARE(reader.extraordinaryPaymentWrites, 1);
        payment.referenceNumber = QStringLiteral("TR-123");
        QVERIFY(service.recordExtraordinaryPayment(payment).ok);
        QCOMPARE(reader.extraordinaryPaymentWrites, 2);
        QCOMPARE(reader.lastExtraordinaryPayment.paymentMethod,
                 QStringLiteral("Transferencia"));
        QCOMPARE(reader.lastExtraordinaryPayment.referenceNumber,
                 QStringLiteral("TR-123"));
        payment.paymentMethod = QStringLiteral("Efectivo");
        payment.referenceNumber.clear();
        QVERIFY(service.recordExtraordinaryPayment(payment).ok);
        QCOMPARE(reader.lastExtraordinaryPayment.paymentMethod,
                 QStringLiteral("Efectivo"));
        QVERIFY(reader.lastExtraordinaryPayment.referenceNumber.isEmpty());
    }

    void dialogPaymentValidatesAndEmitsPaymentFields()
    {
        application::CommercialPaymentDto payment;
        payment.folio = 550;
        payment.saleFolio = 123;
        payment.installmentNumber = 4;
        payment.scheduledDate = QDate::currentDate().addDays(-1);
        payment.expectedAmount = 2500.0;
        payment.capitalAllocation = 2300.0;
        payment.interestAllocation = 200.0;

        DialogPayment dialog(payment, 4, true);
        dialog.show();
        QApplication::processEvents();
        QCOMPARE(dialog.minimumWidth(), 540);
        QCOMPARE(dialog.maximumWidth(), 560);
        QVERIFY(dialog.width() >= 540);
        QVERIFY(dialog.width() <= 560);
        auto *expectedAmountField = dialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("expectedAmountEdit"));
        auto *expectedAmountErrorLabel = dialog.findChild<QLabel *>(
            QStringLiteral("expectedAmountError"));
        auto *lateRateField = dialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("lateRateEdit"));
        auto *lateRateErrorLabel = dialog.findChild<QLabel *>(
            QStringLiteral("lateRateError"));
        auto *lateInterestField = dialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("lateInterestEdit"));
        auto *lateInterestErrorLabel = dialog.findChild<QLabel *>(
            QStringLiteral("lateInterestError"));
        auto *fieldsLayout = dialog.findChild<QGridLayout *>(
            QStringLiteral("fieldsLayout"));
        QVERIFY(expectedAmountField && expectedAmountErrorLabel && lateRateField
                && lateRateErrorLabel && lateInterestField && lateInterestErrorLabel
                && fieldsLayout);
        QVERIFY(expectedAmountField->width() >= 90);
        QVERIFY(lateRateField->width() >= 90);
        QVERIFY(lateInterestField->width() >= 90);
        for (int row = 0; row < fieldsLayout->rowCount(); ++row) {
            QCOMPARE(fieldsLayout->rowMinimumHeight(row), 0);
            QCOMPARE(fieldsLayout->rowStretch(row), 0);
        }
        const auto rowOf = [fieldsLayout](const QWidget *widget) {
            int row = -1;
            int column = -1;
            int rowSpan = 0;
            int columnSpan = 0;
            fieldsLayout->getItemPosition(fieldsLayout->indexOf(widget),
                                          &row, &column, &rowSpan, &columnSpan);
            return row;
        };
        QCOMPARE(rowOf(expectedAmountErrorLabel), rowOf(expectedAmountField) + 1);
        QCOMPARE(rowOf(lateRateErrorLabel), rowOf(lateRateField) + 1);
        QCOMPARE(rowOf(lateInterestErrorLabel), rowOf(lateInterestField) + 1);
        auto *scheduledDateLabel = dialog.findChild<QLabel *>(
            QStringLiteral("scheduledDateLabel"));
        auto *paidDateLabel = dialog.findChild<QLabel *>(
            QStringLiteral("paidDateLabel"));
        QVERIFY(scheduledDateLabel && paidDateLabel);
        QCOMPARE(rowOf(scheduledDateLabel), rowOf(paidDateLabel));
        auto *receivedAmount = dialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("receivedAmountEdit"));
        auto *receivedAmountError = dialog.findChild<QLabel *>(
            QStringLiteral("receivedAmountError"));
        auto *waiveInterest = dialog.findChild<QCheckBox *>(
            QStringLiteral("waiveInterestCheck"));
        QVERIFY(receivedAmount && receivedAmountError && waiveInterest);
        QCOMPARE(receivedAmount->value(), 2625.0);
        waiveInterest->click();
        QCOMPARE(receivedAmount->value(), 2500.0);
        waiveInterest->click();
        QCOMPARE(receivedAmount->value(), 2625.0);
        const int waiverIndex = fieldsLayout->indexOf(waiveInterest);
        QVERIFY(fieldsLayout->itemAt(waiverIndex)->alignment().testFlag(Qt::AlignRight));
        QCOMPARE(dialog.findChild<QLineEdit *>(QStringLiteral("saleFolioEdit"))->text(),
                 QStringLiteral("123"));
        QCOMPARE(dialog.findChild<QLineEdit *>(QStringLiteral("letterEdit"))->text(),
                 QStringLiteral("4"));
        QCOMPARE(expectedAmountField->value(), 2500.0);
        QVERIFY(expectedAmountField->isReadOnly());
        auto *scheduledDate = dialog.findChild<QDateEdit *>(
            QStringLiteral("scheduledDateEdit"));
        QVERIFY(scheduledDate);
        QCOMPARE(scheduledDate->date(), payment.scheduledDate);
        QVERIFY(scheduledDate->isReadOnly());
        QVERIFY(scheduledDate->minimumWidth() >= 220);
        QVERIFY(scheduledDate->maximumWidth() > scheduledDate->minimumWidth());
        auto *paidDate = dialog.findChild<QDateEdit *>(QStringLiteral("paidDateEdit"));
        QVERIFY(paidDate);
        QCOMPARE(paidDate->minimumDate(), QDate::currentDate().addMonths(-3));
        QCOMPARE(paidDate->maximumDate(), QDate::currentDate());
        QVERIFY(paidDate->calendarPopup());
        QVERIFY(paidDate->minimumWidth() >= 220);
        QVERIFY(paidDate->maximumWidth() > paidDate->minimumWidth());
        QVERIFY(paidDate->width() >= 220);
        const auto positionOf = [fieldsLayout](const QWidget *widget) {
            int row = -1;
            int column = -1;
            int rowSpan = 0;
            int columnSpan = 0;
            fieldsLayout->getItemPosition(fieldsLayout->indexOf(widget),
                                          &row, &column, &rowSpan, &columnSpan);
            return qMakePair(row, column);
        };
        QCOMPARE(positionOf(scheduledDateLabel).first,
                 positionOf(paidDateLabel).first);
        QCOMPARE(positionOf(scheduledDate).first,
                 positionOf(scheduledDateLabel).first + 1);
        QCOMPARE(positionOf(paidDate).first, positionOf(scheduledDate).first);
        QCOMPARE(positionOf(scheduledDateLabel).second, 0);
        QCOMPARE(positionOf(paidDateLabel).second, 2);
        QCOMPARE(positionOf(scheduledDate).second, 0);
        QCOMPARE(positionOf(paidDate).second, 2);
        QCOMPARE(positionOf(expectedAmountField).second, 1);
        QVERIFY(scheduledDate->width() >= 220);
        QVERIFY(paidDate->width() >= 220);
        QVERIFY(scheduledDate->geometry().right() <= paidDate->geometry().left());
        QVERIFY(paidDate->geometry().right() < dialog.width());
        const QWidget *dateWidgets[] = {
            scheduledDateLabel, paidDateLabel, scheduledDate, paidDate
        };
        for (const QWidget *dateWidget : dateWidgets) {
            int row = -1;
            int column = -1;
            int rowSpan = 0;
            int columnSpan = 0;
            fieldsLayout->getItemPosition(fieldsLayout->indexOf(dateWidget),
                                          &row, &column, &rowSpan, &columnSpan);
            QCOMPARE(columnSpan, 2);
        }

        auto *accept = dialog.findChild<QPushButton *>(QStringLiteral("acceptPaymentButton"));
        auto *rate = dialog.findChild<QDoubleSpinBox *>(QStringLiteral("lateRateEdit"));
        auto *lateInterest = dialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("lateInterestEdit"));
        auto *paymentType = dialog.findChild<QComboBox *>(
            QStringLiteral("paymentTypeCombo"));
        QVERIFY(accept && rate && lateInterest && paymentType);
        QCOMPARE(paymentType->count(), 2);
        QCOMPARE(paymentType->currentText(), QStringLiteral("Mensualidad Completa"));
        QVERIFY(receivedAmount->isEnabled());
        QVERIFY(receivedAmount->isReadOnly());
        QCOMPARE(rate->value(), 5.0);
        QCOMPARE(rate->maximum(), 100.0);
        QCOMPARE(lateInterest->value(), 125.0);
        QCOMPARE(lateInterest->maximum(), 2500.0);
        rate->setValue(7.0);
        QCOMPARE(lateInterest->value(), 175.0);
        QCOMPARE(receivedAmount->value(), 2675.0);
        rate->setValue(5.0);
        QVERIFY(dialog.findChild<QCheckBox *>(
                    QStringLiteral("waiveInterestCheck"))->isVisible());

        DialogPayment overLimitDialog(payment, 4, true);
        auto *overLimitLateInterest = overLimitDialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("lateInterestEdit"));
        auto *overLimitAccept = overLimitDialog.findChild<QPushButton *>(
            QStringLiteral("acceptPaymentButton"));
        auto *overLimitError = overLimitDialog.findChild<QLabel *>(
            QStringLiteral("lateInterestError"));
        QVERIFY(overLimitLateInterest && overLimitAccept && overLimitError);
        overLimitLateInterest->setMaximum(9999999999.99);
        overLimitLateInterest->setValue(2532.01);
        int overLimitSubmissions = 0;
        connect(&overLimitDialog, &DialogPayment::submitted, &overLimitDialog,
                [&overLimitSubmissions] {
                    ++overLimitSubmissions;
                });
        overLimitAccept->click();
        QCOMPARE(overLimitSubmissions, 0);
        QCOMPARE(overLimitError->text(),
                 QStringLiteral("Los intereses tardíos no pueden superar el 100% del pago esperado."));

        application::CommercialPaymentDto submittedPayment;
        int submissions = 0;
        connect(&dialog, &DialogPayment::submitted, &dialog,
                [&submittedPayment, &submissions](
                    const application::CommercialPaymentDto &value) {
                    submittedPayment = value;
                    ++submissions;
                });
        paymentType->setCurrentText(QStringLiteral("Mensualidad Parcial"));
        QVERIFY(receivedAmount->isEnabled());
        QVERIFY(!receivedAmount->isReadOnly());
        receivedAmount->setValue(0.0);
        accept->click();

        QCOMPARE(submissions, 0);
        QVERIFY(!receivedAmountError->text().isEmpty());
        receivedAmount->setValue(2600.0);
        accept->click();

        QCOMPARE(submissions, 0);
        QCOMPARE(receivedAmountError->text(),
                 QStringLiteral("El monto recibido no puede ser mayor al pago esperado."));
        receivedAmount->setValue(2500.0);
        accept->click();

        QCOMPARE(submissions, 1);
        QCOMPARE(submittedPayment.folio, 550);
        QCOMPARE(submittedPayment.saleFolio, 123);
        QCOMPARE(submittedPayment.installmentNumber, 4);
        QCOMPARE(submittedPayment.paidAmount, 2500.0);
        QCOMPARE(submittedPayment.lateFee, 125.0);
        QVERIFY(submittedPayment.isPartial);
        QCOMPARE(submittedPayment.status, QStringLiteral("Parcial"));
        QCOMPARE(submittedPayment.interestAllocation, 200.0);
        QCOMPARE(submittedPayment.notes,
                 QStringLiteral("Intereses adicionales por pago tardio: %1")
                     .arg(QLocale(QLocale::Spanish, QLocale::Mexico)
                              .toCurrencyString(125.0, QStringLiteral("$"), 2)));
        QCOMPARE(submittedPayment.paymentMethod, QStringLiteral("Efectivo"));
        QVERIFY(submittedPayment.referenceNumber.isEmpty());
        QVERIFY(!accept->isEnabled());

        FakeCommercialReader reader;
        application::CommercialService service(reader, reader);
        const auto saved = service.recordPayment(
            submittedPayment, domain::UserRole::Admin);
        QVERIFY(saved.ok);
        QCOMPARE(reader.paymentWrites, 1);
        QCOMPARE(reader.lastRecordedPayment.paymentMethod, QStringLiteral("Efectivo"));
        QCOMPARE(reader.lastRecordedPayment.folio, 550);
        QCOMPARE(reader.lastRecordedPayment.saleFolio, 123);
        QCOMPARE(reader.lastRecordedPayment.installmentNumber, 4);
    }

    void dialogPaymentEnablesReferenceOnlyForTransfers()
    {
        application::CommercialPaymentDto payment;
        payment.folio = 550;
        payment.saleFolio = 123;
        payment.installmentNumber = 4;
        payment.scheduledDate = QDate::currentDate();
        payment.expectedAmount = 2500.0;
        payment.capitalAllocation = 2300.0;
        payment.interestAllocation = 200.0;
        payment.paymentMethod = QStringLiteral("Transferencia");

        DialogPayment dialog(payment, 4, false);
        auto *method = dialog.findChild<QComboBox *>(
            QStringLiteral("paymentMethodCombo"));
        auto *reference = dialog.findChild<QLineEdit *>(
            QStringLiteral("referenceNumberEdit"));
        auto *referenceLabel = dialog.findChild<QLabel *>(
            QStringLiteral("referenceNumberLabel"));
        QVERIFY(method && reference && referenceLabel);
        QCOMPARE(method->count(), 2);
        QCOMPARE(method->itemText(0), QStringLiteral("Efectivo"));
        QCOMPARE(method->itemText(1), QStringLiteral("Transferencia"));
        QCOMPARE(method->currentText(), QStringLiteral("Efectivo"));
        QVERIFY(!reference->isEnabled());
        QVERIFY(reference->isHidden());
        QVERIFY(referenceLabel->isHidden());

        method->setCurrentText(QStringLiteral("Transferencia"));
        QVERIFY(reference->isEnabled());
        QVERIFY(!reference->isHidden());
        QVERIFY(!referenceLabel->isHidden());
        dialog.findChild<QDoubleSpinBox *>(QStringLiteral("receivedAmountEdit"))
            ->setValue(2500.0);

        application::CommercialPaymentDto submittedPayment;
        int submissions = 0;
        connect(&dialog, &DialogPayment::submitted, &dialog,
                [&submittedPayment, &submissions](
                    const application::CommercialPaymentDto &value) {
                    submittedPayment = value;
                    ++submissions;
                });
        auto *saveButton = dialog.findChild<QPushButton *>(
            QStringLiteral("acceptPaymentButton"));
        auto *saveError = dialog.findChild<QLabel *>(QStringLiteral("saveErrorLabel"));
        QVERIFY(saveButton && saveError);
        saveButton->click();
        QCOMPARE(submissions, 0);
        QCOMPARE(saveError->text(),
                 QStringLiteral("Ingresa el número de referencia para pagos por transferencia."));

        reference->setText(QStringLiteral("TRX-12345"));
        QTemporaryDir receiptDirectory;
        QVERIFY(receiptDirectory.isValid());
        schedulePaymentReceiptSave(
            receiptDirectory.filePath(QStringLiteral("transfer-payment.pdf")));
        saveButton->click();
        QCOMPARE(submissions, 1);
        QCOMPARE(submittedPayment.paymentMethod, QStringLiteral("Transferencia"));
        QCOMPARE(submittedPayment.referenceNumber, QStringLiteral("TRX-12345"));

        method->setCurrentText(QStringLiteral("Efectivo"));
        QVERIFY(!reference->isEnabled());
        QVERIFY(reference->isHidden());
        QVERIFY(referenceLabel->isHidden());
    }

    void dialogPaymentExpectedAmountKeepsCents()
    {
        application::CommercialPaymentDto payment;
        payment.folio = 550;
        payment.saleFolio = 123;
        payment.installmentNumber = 4;
        payment.scheduledDate = QDate::currentDate();
        payment.expectedAmount = 1300.09;
        payment.capitalAllocation = 1234.56;
        payment.interestAllocation = 12.34;

        DialogPayment dialog(payment, 4, false);
        auto *expectedAmount = dialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("expectedAmountEdit"));
        auto *receivedAmount = dialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("receivedAmountEdit"));
        QVERIFY(expectedAmount && receivedAmount);
        QCOMPARE(expectedAmount->decimals(), 2);
        QCOMPARE(expectedAmount->value(), 1300.09);
        QVERIFY(expectedAmount->text().endsWith(QStringLiteral(".09")));
        QCOMPARE(receivedAmount->value(), 1300.09);
        QVERIFY(receivedAmount->text().endsWith(QStringLiteral(".09")));
        QVERIFY(receivedAmount->isReadOnly());

        dialog.findChild<QComboBox *>(QStringLiteral("paymentTypeCombo"))
            ->setCurrentIndex(1);
        QVERIFY(!receivedAmount->isReadOnly());
        QCOMPARE(receivedAmount->value(), 0.0);
    }

    void dialogPaymentLateFeeSectionOnlyShowsAfterScheduledDate()
    {
        application::CommercialPaymentDto payment;
        payment.folio = 550;
        payment.saleFolio = 123;
        payment.installmentNumber = 4;
        payment.scheduledDate = QDate::currentDate().addDays(-1);
        payment.expectedAmount = 2500.0;
        payment.capitalAllocation = 2300.0;
        payment.interestAllocation = 200.0;

        DialogPayment dialog(payment, 4, true);
        auto *paidDate = dialog.findChild<QDateEdit *>(
            QStringLiteral("paidDateEdit"));
        auto *lateRateLabel = dialog.findChild<QLabel *>(
            QStringLiteral("lateRateLabel"));
        auto *lateRate = dialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("lateRateEdit"));
        auto *lateInterestLabel = dialog.findChild<QLabel *>(
            QStringLiteral("lateInterestLabel"));
        auto *lateInterest = dialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("lateInterestEdit"));
        auto *waiveInterest = dialog.findChild<QCheckBox *>(
            QStringLiteral("waiveInterestCheck"));
        QVERIFY(paidDate && lateRateLabel && lateRate && lateInterestLabel
                && lateInterest && waiveInterest);
        QVERIFY(paidDate->calendarPopup());
        QVERIFY(!lateRateLabel->isHidden());
        QVERIFY(!lateRate->isHidden());
        QVERIFY(!lateInterestLabel->isHidden());
        QVERIFY(!lateInterest->isHidden());
        QVERIFY(!waiveInterest->isHidden());
        QCOMPARE(dialog.findChild<QDoubleSpinBox *>(
                     QStringLiteral("receivedAmountEdit"))->value(),
                 2625.0);

        paidDate->setDate(payment.scheduledDate);
        QVERIFY(lateRateLabel->isHidden());
        QVERIFY(waiveInterest->isHidden());
        QCOMPARE(dialog.findChild<QDoubleSpinBox *>(
                     QStringLiteral("receivedAmountEdit"))->value(),
                 2500.0);
        paidDate->setDate(payment.scheduledDate.addDays(-1));
        QVERIFY(lateRateLabel->isHidden());
        QCOMPARE(dialog.findChild<QDoubleSpinBox *>(
                     QStringLiteral("receivedAmountEdit"))->value(),
                 2500.0);

        application::CommercialPaymentDto futurePayment = payment;
        futurePayment.scheduledDate = QDate::currentDate().addDays(1);
        DialogPayment earlyDialog(futurePayment, 4, true);
        auto *earlyPaidDate = earlyDialog.findChild<QDateEdit *>(
            QStringLiteral("paidDateEdit"));
        auto *earlyReceivedAmount = earlyDialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("receivedAmountEdit"));
        auto *earlyPaymentType = earlyDialog.findChild<QComboBox *>(
            QStringLiteral("paymentTypeCombo"));
        QVERIFY(earlyPaidDate && earlyReceivedAmount && earlyPaymentType);
        QVERIFY(earlyPaidDate->date() < futurePayment.scheduledDate);
        QCOMPARE(earlyReceivedAmount->value(), 2500.0);
        QVERIFY(earlyReceivedAmount->isReadOnly());
        earlyPaymentType->setCurrentIndex(1);
        QVERIFY(earlyReceivedAmount->isEnabled());
        QVERIFY(!earlyReceivedAmount->isReadOnly());
        QCOMPARE(earlyReceivedAmount->value(), 0.0);

        DialogPayment sellerDialog(payment, 4, false);
        QVERIFY(!sellerDialog.findChild<QLabel *>(
                     QStringLiteral("lateRateLabel"))->isHidden());
        QVERIFY(!sellerDialog.findChild<QLabel *>(
                     QStringLiteral("lateInterestLabel"))->isHidden());
        QVERIFY(sellerDialog.findChild<QCheckBox *>(
                    QStringLiteral("waiveInterestCheck"))->isHidden());
    }

    void partialPaymentAmountIsUnchangedWhenPaidDateChanges()
    {
        application::CommercialPaymentDto payment;
        payment.folio = 550;
        payment.saleFolio = 123;
        payment.installmentNumber = 4;
        payment.scheduledDate = QDate::currentDate().addDays(-1);
        payment.expectedAmount = 2500.0;
        payment.capitalAllocation = 2300.0;
        payment.interestAllocation = 200.0;
        payment.isPartial = true;

        DialogPayment dialog(payment, 4, true);
        auto *paidDate = dialog.findChild<QDateEdit *>(
            QStringLiteral("paidDateEdit"));
        auto *receivedAmount = dialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("receivedAmountEdit"));
        QVERIFY(paidDate && receivedAmount);
        QCOMPARE(receivedAmount->value(), 0.0);

        receivedAmount->setValue(1234.56);
        paidDate->setDate(payment.scheduledDate);
        QCOMPARE(receivedAmount->value(), 1234.56);
        paidDate->setDate(payment.scheduledDate.addDays(-1));
        QCOMPARE(receivedAmount->value(), 1234.56);
    }

    void addPaymentButtonShowsPendingDialog()
    {
        application::CommercialSaleDetailsDto details;
        details.folio = 123;
        SaleDetails view(domain::UserRole::Admin);
        view.showSaleDetails(details);
        auto *addButton = view.findChild<QPushButton *>(QStringLiteral("addPaymentButton"));
        QVERIFY(addButton);
        QCOMPARE(addButton->text(), QStringLiteral("Agregar Pago Extraordinario"));
        bool pendingDialogShown = false;
        QTimer::singleShot(0, &view, [&pendingDialogShown] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QCOMPARE(dialog->windowTitle(),
                     QStringLiteral("Agregar Pago Extraordinario"));
            QCOMPARE(dialog->findChild<QLabel *>()->text(),
                     QStringLiteral("Funcionalidad pendiente."));
            pendingDialogShown = true;
            dialog->accept();
        });
        view.findChild<QPushButton *>(QStringLiteral("addPaymentButton"))->click();
        QVERIFY(pendingDialogShown);
    }

    void paymentFilterOnlyHidesNonmatchingRows()
    {
        application::CommercialSaleDetailsDto details;
        details.folio = 123;

        application::CommercialPaymentDto pending;
        pending.folio = 1001;
        pending.saleFolio = details.folio;
        pending.scheduledDate = QDate(2026, 1, 1);
        pending.expectedAmount = 1000.0;
        pending.status = QStringLiteral("Pendiente");

        application::CommercialPaymentDto partial = pending;
        partial.folio = 1002;
        partial.scheduledDate = QDate(2026, 2, 1);
        partial.status = QStringLiteral("Parcial");
        partial.isPartial = true;
        partial.paidDate = QDate(2026, 2, 2);
        partial.paidAmount = 400.0;
        partial.remainingBalance = 600.0;

        application::CommercialPaymentDto paid = pending;
        paid.folio = 1003;
        paid.scheduledDate = QDate(2026, 3, 1);
        paid.status = QStringLiteral("Pagado");
        paid.paidDate = QDate(2026, 3, 1);
        paid.paidAmount = 1000.0;

        application::CommercialPaymentDto early = pending;
        early.folio = 1004;
        early.scheduledDate = QDate(2026, 4, 1);
        early.status = QStringLiteral("Adelantado");
        early.paidDate = QDate(2026, 3, 25);
        early.paidAmount = 500.0;

        details.payments << pending << partial << paid << early;
        SaleDetails view(domain::UserRole::Admin);
        view.showSaleDetails(details);

        auto *filter = view.findChild<QComboBox *>(
            QStringLiteral("paymentsFilterCombo"));
        auto *table = view.findChild<QTableWidget *>(
            QStringLiteral("paymentsTable"));
        QVERIFY(filter);
        QVERIFY(table);
        QCOMPARE(filter->count(), 5);
        QCOMPARE(filter->itemText(0), QStringLiteral("Todos"));
        QCOMPARE(filter->itemText(1), QStringLiteral("Pendiente"));
        QCOMPARE(filter->itemText(2), QStringLiteral("Parcial"));
        QCOMPARE(filter->itemText(3), QStringLiteral("Pagado"));
        QCOMPARE(filter->itemText(4), QStringLiteral("Adelantado"));
        QCOMPARE(filter->currentIndex(), 0);
        QCOMPARE(table->rowCount(), 4);

        QVector<QStringList> originalValues(table->rowCount());
        for (int row = 0; row < table->rowCount(); ++row) {
            QVERIFY(!table->isRowHidden(row));
            for (int column = 0; column < table->columnCount(); ++column) {
                const QTableWidgetItem *item = table->item(row, column);
                originalValues[row] << (item ? item->text() : QString());
            }
        }

        const QList<int> expectedFolios = {1001, 1002, 1003, 1004};
        for (int filterIndex = 1; filterIndex < filter->count(); ++filterIndex) {
            filter->setCurrentIndex(filterIndex);
            int visibleRows = 0;
            for (int row = 0; row < table->rowCount(); ++row) {
                const QTableWidgetItem *letter = table->item(row, 0);
                QVERIFY(letter);
                const bool shouldBeVisible =
                    letter->data(Qt::UserRole).toInt() == expectedFolios.at(filterIndex - 1);
                QCOMPARE(table->isRowHidden(row), !shouldBeVisible);
                visibleRows += shouldBeVisible ? 1 : 0;
                for (int column = 0; column < table->columnCount(); ++column) {
                    const QTableWidgetItem *item = table->item(row, column);
                    QCOMPARE(item ? item->text() : QString(),
                             originalValues.at(row).at(column));
                }
            }
            QCOMPARE(visibleRows, 1);
        }

        filter->setCurrentIndex(0);
        for (int row = 0; row < table->rowCount(); ++row)
            QVERIFY(!table->isRowHidden(row));
    }

    void doubleClickingPaymentRowOpensPaymentDialogOrWarnsIfPaid()
    {
        application::CommercialSaleDetailsDto details;
        details.folio = 123;
        application::CommercialPaymentDto pendingPayment;
        pendingPayment.folio = 1233;
        pendingPayment.saleFolio = details.folio;
        pendingPayment.installmentNumber = 3;
        pendingPayment.scheduledDate = QDate(2026, 3, 1);
        pendingPayment.expectedAmount = 27500.0;
        pendingPayment.capitalAllocation = 25000.0;
        pendingPayment.interestAllocation = 2500.0;

        application::CommercialPaymentDto paidPayment = pendingPayment;
        paidPayment.folio = 1234;
        paidPayment.installmentNumber = 1;
        paidPayment.scheduledDate = QDate(2026, 4, 1);
        paidPayment.paidDate = QDate(2026, 4, 2);
        paidPayment.paidAmount = 27500.0;

        application::CommercialPaymentDto laterPayment = pendingPayment;
        laterPayment.folio = 1235;
        laterPayment.installmentNumber = 3;
        laterPayment.scheduledDate = QDate(2026, 5, 1);
        details.payments << laterPayment << paidPayment << pendingPayment;

        SaleDetails view(domain::UserRole::Admin);
        view.showSaleDetails(details);
        auto *table = view.findChild<QTableWidget *>(QStringLiteral("paymentsTable"));
        QVERIFY(table);
        QCOMPARE(table->rowCount(), 3);
        QCOMPARE(table->horizontalHeaderItem(5)->text(),
                 QStringLiteral("Cobro Realizado"));

        bool pendingDialogShown = false;
        bool paymentSubmitted = false;
        application::CommercialPaymentDto submittedPayment;
        QTimer::singleShot(0, &view, [&view, &pendingDialogShown, &paymentSubmitted,
                                      &submittedPayment] {
            auto *dialog = view.findChild<DialogPayment *>(
                QStringLiteral("dialogPayment"));
            QVERIFY(dialog);
            connect(dialog, &DialogPayment::submitted, &view,
                    [&paymentSubmitted, &submittedPayment, dialog](
                        const application::CommercialPaymentDto &payment) {
                        paymentSubmitted = true;
                        submittedPayment = payment;
                        dialog->finishSave();
                    });
            QCOMPARE(dialog->findChild<QLineEdit *>(
                         QStringLiteral("letterEdit"))->text(),
                     QStringLiteral("2"));
            QCOMPARE(dialog->findChild<QDateEdit *>(
                         QStringLiteral("scheduledDateEdit"))->date(),
                     QDate(2026, 3, 1));
            QCOMPARE(dialog->findChild<QDoubleSpinBox *>(
                         QStringLiteral("expectedAmountEdit"))->value(),
                     27500.0);
            QCOMPARE(dialog->findChild<QLineEdit *>(
                         QStringLiteral("letterEdit"))->text(),
                     QStringLiteral("2"));
            QCOMPARE(dialog->findChild<QLineEdit *>(
                         QStringLiteral("saleFolioEdit"))->text(),
                     QStringLiteral("123"));
            QVERIFY(dialog->findChild<QDoubleSpinBox *>(
                        QStringLiteral("receivedAmountEdit"))->isReadOnly());
            pendingDialogShown = true;
            QTemporaryDir receiptDirectory;
            QVERIFY(receiptDirectory.isValid());
            schedulePaymentReceiptSave(receiptDirectory.filePath(
                QStringLiteral("double-click-payment-receipt.pdf")));
            dialog->findChild<QPushButton *>(
                QStringLiteral("acceptPaymentButton"))->click();
        });
        emit table->itemDoubleClicked(table->item(0, 0));
        QVERIFY(pendingDialogShown);
        QVERIFY(paymentSubmitted);
        QCOMPARE(submittedPayment.folio, 1233);
        QCOMPARE(submittedPayment.saleFolio, 123);
        QCOMPARE(submittedPayment.installmentNumber, 0);
        QCOMPARE(submittedPayment.expectedAmount, 27500.0);
        QCOMPARE(submittedPayment.capitalAllocation, 25000.0);

        bool paidWarningShown = false;
        QTimer::singleShot(0, &view, [&paidWarningShown] {
            auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(warning);
            QCOMPARE(warning->text(), QStringLiteral("Este pago ya fue registrado"));
            paidWarningShown = true;
            warning->accept();
        });
        emit table->itemDoubleClicked(table->item(1, 0));
        QVERIFY(paidWarningShown);

        bool laterPaymentWarningShown = false;
        QTimer::singleShot(0, &view, [&laterPaymentWarningShown] {
            auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(warning);
            QCOMPARE(warning->text(),
                     QStringLiteral(
                         "Para poder registrar el pago normal, se debe realizar el pago sobre la mensualidad pendiente más próxima"));
            laterPaymentWarningShown = true;
            warning->accept();
        });
        emit table->itemDoubleClicked(table->item(2, 0));
        QVERIFY(laterPaymentWarningShown);

        application::CommercialSaleDetailsDto refreshedDetails = details;
        refreshedDetails.payments[2].paidDate = QDate(2026, 3, 2);
        refreshedDetails.payments[2].paidAmount = 27500.0;
        view.showSaleDetails(refreshedDetails);

        bool nextPendingDialogShown = false;
        QTimer::singleShot(0, &view, [&view, &nextPendingDialogShown] {
            auto *dialog = view.findChild<DialogPayment *>(
                QStringLiteral("dialogPayment"));
            QVERIFY(dialog);
            QCOMPARE(dialog->findChild<QDateEdit *>(
                         QStringLiteral("scheduledDateEdit"))->date(),
                     QDate(2026, 5, 1));
            nextPendingDialogShown = true;
            dialog->finishSave();
        });
        emit table->itemDoubleClicked(table->item(2, 0));
        QVERIFY(nextPendingDialogShown);

        for (application::CommercialPaymentDto &payment : refreshedDetails.payments) {
            if (!payment.paidDate.isValid()) {
                payment.paidDate = QDate(2026, 5, 2);
                payment.paidAmount = 27500.0;
            }
        }
        view.showSaleDetails(refreshedDetails);

        bool noPendingWarningShown = false;
        QTimer::singleShot(0, &view, [&noPendingWarningShown] {
            auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(warning);
            QCOMPARE(warning->text(), QStringLiteral("Este pago ya fue registrado"));
            noPendingWarningShown = true;
            warning->accept();
        });
        emit table->itemDoubleClicked(table->item(2, 0));
        QVERIFY(noPendingWarningShown);
    }

    void extraordinaryPaymentRejectsPaidInstallment()
    {
        application::CommercialSaleDetailsDto details;
        details.folio = 123;
        application::CommercialPaymentDto payment;
        payment.folio = 1234;
        payment.saleFolio = details.folio;
        payment.installmentNumber = 1;
        payment.scheduledDate = QDate(2026, 4, 1);
        payment.paidDate = QDate(2026, 4, 2);
        payment.paidAmount = 27500.0;
        details.payments << payment;

        SaleDetails view(domain::UserRole::Admin);
        view.showSaleDetails(details);
        auto *table = view.findChild<QTableWidget *>(QStringLiteral("paymentsTable"));
        auto *addButton = view.findChild<QPushButton *>(
            QStringLiteral("addPaymentButton"));
        QVERIFY(table);
        QVERIFY(addButton);
        table->setCurrentCell(0, 0);

        bool warningShown = false;
        QTimer::singleShot(0, &view, [&warningShown] {
            auto *warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(warning);
            QCOMPARE(warning->text(),
                     QStringLiteral(
                         "La mensualidad seleccionada ya se encuentra pagada. No es posible agregar un pago extraordinario"));
            warningShown = true;
            warning->accept();
        });
        addButton->click();
        QVERIFY(warningShown);
    }

    void paymentServiceRejectsInvalidAmountsBeforePersistence()
    {
        FakeCommercialReader reader;
        application::CommercialService service(reader, reader);
        application::CommercialPaymentDto payment;
        payment.folio = 550;
        payment.saleFolio = 123;
        payment.installmentNumber = 4;
        payment.paidDate = QDate::currentDate();
        payment.paymentMethod = QStringLiteral("Efectivo");
        payment.status = QStringLiteral("Pagado");
        payment.paidAmount = 0.0;

        const auto zeroAmount = service.recordPayment(payment, domain::UserRole::Admin);
        QVERIFY(!zeroAmount.ok);
        QVERIFY(!zeroAmount.errorMessage.isEmpty());
        QCOMPARE(reader.paymentWrites, 0);

        payment.paidAmount = 100.0;
        payment.lateFee = -0.01;
        const auto negativeLateFee = service.recordPayment(payment, domain::UserRole::Admin);
        QVERIFY(!negativeLateFee.ok);
        QCOMPARE(reader.paymentWrites, 0);

        payment.lateFee = 0.0;
        payment.paidAmount = 100.001;
        const auto excessiveDecimals = service.recordPayment(payment, domain::UserRole::Admin);
        QVERIFY(!excessiveDecimals.ok);
        QCOMPARE(reader.paymentWrites, 0);
    }

    void cancellingPaymentConfirmationDoesNotSubmit()
    {
        application::CommercialPaymentDto payment;
        payment.folio = 550;
        payment.saleFolio = 123;
        payment.installmentNumber = 4;
        payment.scheduledDate = QDate::currentDate();
        payment.expectedAmount = 2500.0;
        payment.capitalAllocation = 2300.0;
        payment.interestAllocation = 200.0;

        DialogPayment dialog(payment, 4, false);
        int submissions = 0;
        connect(&dialog, &DialogPayment::submitted, &dialog,
                [&submissions] { ++submissions; });
        schedulePaymentReceiptSave(QString(), false);
        dialog.findChild<QPushButton *>(QStringLiteral("acceptPaymentButton"))->click();

        QCOMPARE(submissions, 0);
        QVERIFY(dialog.findChild<QPushButton *>(
                    QStringLiteral("acceptPaymentButton"))->isEnabled());
    }

    void dialogPaymentStoresCompleteNoteWithoutChangingInterestAllocation()
    {
        application::CommercialPaymentDto payment;
        payment.folio = 550;
        payment.saleFolio = 123;
        payment.installmentNumber = 4;
        payment.scheduledDate = QDate::currentDate().addDays(1);
        payment.expectedAmount = 2500.0;
        payment.capitalAllocation = 2300.0;
        payment.interestAllocation = 200.0;

        DialogPayment dialog(payment, 4, false);
        application::CommercialPaymentDto submittedPayment;
        connect(&dialog, &DialogPayment::submitted, &dialog,
                [&submittedPayment, &dialog](
                    const application::CommercialPaymentDto &value) {
                    submittedPayment = value;
                    dialog.saveReceiptFromDatabase(456, 19);
                });
        QTemporaryDir receiptDirectory;
        QVERIFY(receiptDirectory.isValid());
        const QString receiptPath =
            receiptDirectory.filePath(QStringLiteral("complete-payment.pdf"));
        schedulePaymentReceiptSave(receiptPath, true,
                                   QStringLiteral("recibo_de_pago_456_19.pdf"));
        dialog.findChild<QPushButton *>(QStringLiteral("acceptPaymentButton"))->click();

        QVERIFY(QFileInfo::exists(receiptPath));
        QCOMPARE(submittedPayment.status, QStringLiteral("Pagado"));
        QCOMPARE(submittedPayment.notes, QStringLiteral("Pago completo"));
        QCOMPARE(submittedPayment.interestAllocation, 200.0);
    }

    void dialogPaymentStoresPartialNoteForEarlyPayment()
    {
        application::CommercialPaymentDto payment;
        payment.folio = 550;
        payment.saleFolio = 123;
        payment.installmentNumber = 4;
        payment.scheduledDate = QDate::currentDate().addDays(1);
        payment.expectedAmount = 14000.0;
        payment.capitalAllocation = 10500.0;
        payment.interestAllocation = 3500.0;
        payment.remainingBalance = 89500.0;

        DialogPayment dialog(payment, 4, false);
        auto *paymentType = dialog.findChild<QComboBox *>(
            QStringLiteral("paymentTypeCombo"));
        auto *receivedAmount = dialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("receivedAmountEdit"));
        QVERIFY(paymentType && receivedAmount);
        paymentType->setCurrentIndex(1);
        receivedAmount->setValue(5000.0);

        application::CommercialPaymentDto submittedPayment;
        connect(&dialog, &DialogPayment::submitted, &dialog,
                [&submittedPayment](const application::CommercialPaymentDto &value) {
                    submittedPayment = value;
                });
        QTemporaryDir receiptDirectory;
        QVERIFY(receiptDirectory.isValid());
        schedulePaymentReceiptSave(
            receiptDirectory.filePath(QStringLiteral("partial-early-payment.pdf")));
        dialog.findChild<QPushButton *>(QStringLiteral("acceptPaymentButton"))->click();

        QVERIFY(submittedPayment.isPartial);
        QCOMPARE(submittedPayment.notes, QStringLiteral("Pago parcial"));
        QCOMPARE(submittedPayment.capitalAllocation, 3750.0);
        QCOMPARE(submittedPayment.interestAllocation, 1250.0);
        QCOMPARE(submittedPayment.remainingBalance, 96250.0);
    }

    void latePartialPaymentDistributesProportionallyAndIncludesLateFee()
    {
        application::CommercialPaymentDto payment;
        payment.folio = 550;
        payment.saleFolio = 123;
        payment.installmentNumber = 4;
        payment.scheduledDate = QDate::currentDate().addDays(-1);
        payment.expectedAmount = 14000.0;
        payment.capitalAllocation = 10500.0;
        payment.interestAllocation = 3500.0;
        payment.remainingBalance = 89500.0;

        DialogPayment dialog(payment, 4, false);
        dialog.findChild<QComboBox *>(QStringLiteral("paymentTypeCombo"))
            ->setCurrentIndex(1);
        dialog.findChild<QDoubleSpinBox *>(QStringLiteral("receivedAmountEdit"))
            ->setValue(5000.0);

        application::CommercialPaymentDto submittedPayment;
        connect(&dialog, &DialogPayment::submitted, &dialog,
                [&submittedPayment](const application::CommercialPaymentDto &value) {
                    submittedPayment = value;
                });
        QTemporaryDir receiptDirectory;
        QVERIFY(receiptDirectory.isValid());
        schedulePaymentReceiptSave(
            receiptDirectory.filePath(QStringLiteral("partial-late-payment.pdf")));
        dialog.findChild<QPushButton *>(QStringLiteral("acceptPaymentButton"))->click();

        QCOMPARE(submittedPayment.status, QStringLiteral("Parcial"));
        QVERIFY(submittedPayment.isPartial);
        QCOMPARE(submittedPayment.paidAmount, 5000.0);
        QCOMPARE(submittedPayment.capitalAllocation, 3750.0);
        QCOMPARE(submittedPayment.interestAllocation, 1250.0);
        QCOMPARE(submittedPayment.lateFee, 700.0);
        QCOMPARE(submittedPayment.remainingBalance, 96950.0);
        QVERIFY(submittedPayment.notes.contains(QStringLiteral("Pago parcial")));
    }

    void waivedLatePartialPaymentDoesNotCapitalizeLateFee()
    {
        application::CommercialPaymentDto payment;
        payment.folio = 550;
        payment.saleFolio = 123;
        payment.installmentNumber = 4;
        payment.scheduledDate = QDate::currentDate().addDays(-1);
        payment.expectedAmount = 14000.0;
        payment.capitalAllocation = 10500.0;
        payment.interestAllocation = 3500.0;
        payment.remainingBalance = 89500.0;

        DialogPayment dialog(payment, 4, true);
        dialog.show();
        dialog.findChild<QCheckBox *>(QStringLiteral("waiveInterestCheck"))->click();
        dialog.findChild<QComboBox *>(QStringLiteral("paymentTypeCombo"))
            ->setCurrentIndex(1);
        dialog.findChild<QDoubleSpinBox *>(QStringLiteral("receivedAmountEdit"))
            ->setValue(5000.0);

        application::CommercialPaymentDto submittedPayment;
        connect(&dialog, &DialogPayment::submitted, &dialog,
                [&submittedPayment](const application::CommercialPaymentDto &value) {
                    submittedPayment = value;
                });
        QTemporaryDir receiptDirectory;
        QVERIFY(receiptDirectory.isValid());
        schedulePaymentReceiptSave(
            receiptDirectory.filePath(QStringLiteral("partial-late-waived.pdf")));
        dialog.findChild<QPushButton *>(QStringLiteral("acceptPaymentButton"))->click();

        QVERIFY(submittedPayment.waived);
        QCOMPARE(submittedPayment.lateFee, 0.0);
        QCOMPARE(submittedPayment.capitalAllocation, 3750.0);
        QCOMPARE(submittedPayment.interestAllocation, 1250.0);
        QCOMPARE(submittedPayment.remainingBalance, 96250.0);
    }

    void partialPaymentWaiverTogglePreservesReceivedAmount()
    {
        application::CommercialPaymentDto payment;
        payment.folio = 550;
        payment.saleFolio = 123;
        payment.installmentNumber = 4;
        payment.scheduledDate = QDate::currentDate().addDays(-1);
        payment.expectedAmount = 2500.0;
        payment.capitalAllocation = 2300.0;
        payment.interestAllocation = 200.0;

        DialogPayment dialog(payment, 4, true);
        auto *paymentType = dialog.findChild<QComboBox *>(
            QStringLiteral("paymentTypeCombo"));
        auto *receivedAmount = dialog.findChild<QDoubleSpinBox *>(
            QStringLiteral("receivedAmountEdit"));
        auto *waiveInterest = dialog.findChild<QCheckBox *>(
            QStringLiteral("waiveInterestCheck"));
        QVERIFY(paymentType && receivedAmount && waiveInterest);

        paymentType->setCurrentIndex(1);
        receivedAmount->setValue(1234.56);
        waiveInterest->setChecked(true);
        QCOMPARE(receivedAmount->value(), 1234.56);
        waiveInterest->setChecked(false);
        QCOMPARE(receivedAmount->value(), 1234.56);
    }

    void dialogPaymentWaivesLateInterestAndStoresNote()
    {
        application::CommercialPaymentDto payment;
        payment.folio = 550;
        payment.saleFolio = 123;
        payment.installmentNumber = 4;
        payment.scheduledDate = QDate::currentDate().addDays(-1);
        payment.expectedAmount = 2500.0;
        payment.capitalAllocation = 2300.0;
        payment.interestAllocation = 200.0;
        payment.notes = QStringLiteral("Nota existente");

        DialogPayment dialog(payment, 4, true);
        dialog.show();
        auto *waive = dialog.findChild<QCheckBox *>(
            QStringLiteral("waiveInterestCheck"));
        QVERIFY(waive && waive->isVisible());
        waive->click();
        QVERIFY(dialog.findChild<QDoubleSpinBox *>(
                    QStringLiteral("lateRateEdit"))->isVisible());
        dialog.findChild<QDoubleSpinBox *>(QStringLiteral("receivedAmountEdit"))
            ->setValue(2500.0);

        application::CommercialPaymentDto submittedPayment;
        connect(&dialog, &DialogPayment::submitted, &dialog,
                [&submittedPayment](const application::CommercialPaymentDto &value) {
                    submittedPayment = value;
                });
        QTemporaryDir receiptDirectory;
        QVERIFY(receiptDirectory.isValid());
        schedulePaymentReceiptSave(
            receiptDirectory.filePath(QStringLiteral("waived-payment.pdf")));
        dialog.findChild<QPushButton *>(QStringLiteral("acceptPaymentButton"))->click();
        QVERIFY(submittedPayment.waived);
        QCOMPARE(submittedPayment.lateFee, 0.0);
        QCOMPARE(submittedPayment.paidAmount, 2500.0);
        QCOMPARE(submittedPayment.notes,
                 QStringLiteral("Intereses adicionales condonados por pago tardio: %1")
                     .arg(QLocale(QLocale::Spanish, QLocale::Mexico)
                              .toCurrencyString(125.0, QStringLiteral("$"), 2)));
        QCOMPARE(submittedPayment.interestAllocation, 200.0);
    }

    void dialogPaymentCancelRequiresConfirmationWithoutSaving()
    {
        application::CommercialPaymentDto payment;
        payment.folio = 550;
        payment.saleFolio = 123;
        payment.installmentNumber = 4;
        payment.scheduledDate = QDate::currentDate();
        payment.expectedAmount = 2500.0;
        payment.capitalAllocation = 2300.0;
        payment.interestAllocation = 200.0;
        payment.notes = QStringLiteral("Notas previas");

        DialogPayment dialog(payment, 1, false);
        bool submitted = false;
        connect(&dialog, &DialogPayment::submitted, &dialog,
                [&submitted] { submitted = true; });
        QTimer::singleShot(0, &dialog, [] {
            auto *confirmation =
                qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(confirmation);
            confirmation->buttons().first()->click();
        });
        dialog.findChild<QPushButton *>(QStringLiteral("cancelPaymentButton"))->click();
        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Rejected));
        QVERIFY(!submitted);
        QVERIFY(dialog.findChild<QCheckBox *>(
                    QStringLiteral("waiveInterestCheck"))->isHidden());
    }

    void loadsSalesIntoTheRequestedColumns()
    {
        CommercialMainView view;
        FakeCommercialReader reader;
        application::CommercialService service(reader, reader);
        InlineTaskRunner runner;
        presentation::CommercialPresenter presenter(view, service, runner);
        view.bind(presenter);

        presenter.reload();

        auto *table = view.findChild<QTableWidget *>(QStringLiteral("tableWidget"));
        QVERIFY(table);
        QCOMPARE(table->columnCount(), 8);
        QCOMPARE(table->horizontalHeaderItem(0)->text(), QStringLiteral("Folio"));
        QCOMPARE(table->horizontalHeaderItem(1)->text(), QStringLiteral("Fecha de Venta"));
        QCOMPARE(table->horizontalHeaderItem(2)->text(), QStringLiteral("Comprador"));
        QCOMPARE(table->horizontalHeaderItem(3)->text(), QStringLiteral("Vehículo (Modelo/Año)"));
        QCOMPARE(table->horizontalHeaderItem(4)->text(), QStringLiteral("Tipo de Pago"));
        QCOMPARE(table->horizontalHeaderItem(5)->text(), QStringLiteral("Monto Total"));
        QCOMPARE(table->horizontalHeaderItem(6)->text(), QStringLiteral("Utilidad"));
        QCOMPARE(table->horizontalHeaderItem(7)->text(), QStringLiteral("Estado"));

        QCOMPARE(table->rowCount(), 1);
        QCOMPARE(table->item(0, 0)->text(), QStringLiteral("42"));
        QCOMPARE(table->item(0, 1)->text(), QStringLiteral("12/06/2026"));
        QCOMPARE(table->item(0, 2)->text(), QStringLiteral("Ana López"));
        QCOMPARE(table->item(0, 3)->text(), QStringLiteral("Versa/2022"));
        QCOMPARE(table->item(0, 4)->text(), QStringLiteral("Contado"));
        QCOMPARE(table->item(0, 5)->data(Qt::UserRole).toDouble(), 250000.0);
        QCOMPARE(table->item(0, 7)->text(), QStringLiteral("Pago Completo"));
        QCOMPARE(table->item(0, 6)->text(), QStringLiteral("TBD"));

        QVERIFY(!reader.lastFilter.month);
        QVERIFY(!reader.lastFilter.year);
        QVERIFY(reader.lastFilter.paymentType.isEmpty());
    }

    void collectionsTabShowsCollectionColumnsAndSearchesByBuyer()
    {
        CommercialMainView view;
        FakeCommercialReader reader;
        application::CommercialService service(reader, reader);
        InlineTaskRunner runner;
        presentation::CommercialPresenter presenter(view, service, runner);
        view.bind(presenter);
        view.show();

        auto *table = view.findChild<QTableWidget *>(QStringLiteral("tableWidget"));
        auto *search = view.findChild<QLineEdit *>(QStringLiteral("searchBox"));
        auto *newSale = view.findChild<QPushButton *>(QStringLiteral("newSaleButton"));
        auto *paymentType = view.findChild<QComboBox *>(QStringLiteral("ComboPaymentType"));
        auto *paymentLabel = view.findChild<QLabel *>(QStringLiteral("label_3"));
        auto *collectionsTab = view.findChild<QPushButton *>(QStringLiteral("collectionsTab"));
        auto *salesTab = view.findChild<QPushButton *>(QStringLiteral("salesTab"));
        QVERIFY(table && search && newSale && paymentType && paymentLabel
                && collectionsTab && salesTab);
        QVERIFY(qobject_cast<OutlineButton *>(newSale));
        QCOMPARE(newSale->property("title").toString(), QStringLiteral("Nueva Venta"));
        QCOMPARE(qobject_cast<OutlineButton *>(newSale)->leadingIcon(),
                 QStringLiteral(":/icons/plus.png"));

        collectionsTab->click();
        QVERIFY(reader.lastFilter.collectionsMode);
        QVERIFY(search->isVisible());
        QVERIFY(newSale->isHidden());
        QVERIFY(paymentType->isHidden());
        QVERIFY(!paymentType->isEnabled());
        QVERIFY(paymentLabel->isHidden());
        QCOMPARE(table->columnCount(), 7);
        QCOMPARE(table->horizontalHeaderItem(0)->text(), QStringLiteral("Folio"));
        QCOMPARE(table->horizontalHeaderItem(1)->text(), QStringLiteral("Fecha de Venta"));
        QCOMPARE(table->horizontalHeaderItem(2)->text(), QStringLiteral("Comprador"));
        QCOMPARE(table->horizontalHeaderItem(3)->text(), QStringLiteral("Vehículo (Modelo/Año)"));
        QCOMPARE(table->horizontalHeaderItem(4)->text(), QStringLiteral("Total"));
        QCOMPARE(table->horizontalHeaderItem(5)->text(), QStringLiteral("Pagos"));
        QCOMPARE(table->horizontalHeaderItem(6)->text(), QStringLiteral("Adeudo"));
        QCOMPARE(table->item(0, 4)->data(Qt::UserRole).toDouble(), 250000.0);
        QCOMPARE(table->item(0, 5)->data(Qt::UserRole).toDouble(), 200000.0);
        QCOMPARE(table->item(0, 6)->data(Qt::UserRole).toDouble(), 50000.0);
        int requestedFolio = -1;
        connect(&view, &CommercialMainView::saleDetailsRequested, &view,
                [&requestedFolio](int folio) { requestedFolio = folio; });
        emit table->cellClicked(0, 0);
        QCOMPARE(requestedFolio, 42);

        search->setText(QStringLiteral("Ana"));
        QTRY_COMPARE(reader.lastFilter.searchText, QStringLiteral("Ana"));
        QVERIFY(reader.lastFilter.collectionsMode);

        salesTab->click();
        QVERIFY(!reader.lastFilter.collectionsMode);
        QVERIFY(reader.lastFilter.searchText.isEmpty());
        QVERIFY(search->isHidden());
        QVERIFY(newSale->isVisible());
        QVERIFY(paymentType->isVisible());
        QVERIFY(paymentType->isEnabled());
        QVERIFY(paymentLabel->isVisible());
        QCOMPARE(table->columnCount(), 8);

        view.findChild<QComboBox *>(QStringLiteral("ComboMonth"))->setCurrentIndex(3);
        view.findChild<QComboBox *>(QStringLiteral("ComboYear"))->setCurrentIndex(1);
        paymentType->setCurrentIndex(2);
        QCOMPARE(reader.lastFilter.month, std::optional(3));
        QCOMPARE(reader.lastFilter.year, std::optional(QDate::currentDate().year()));
        QCOMPARE(reader.lastFilter.paymentType, QStringLiteral("Crédito"));
    }

    void cancellingANewSaleReturnsToCommercialView()
    {
        MainWindow window;
        auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("mainContentStack"));
        auto *newSaleButton = window.findChild<QPushButton *>(QStringLiteral("newSaleButton"));
        auto *cancelButton = window.findChild<QPushButton *>(QStringLiteral("cancelButton"));
        QWidget *saleWizard = window.findChild<QWidget *>(QStringLiteral("commercialPage"));
        QVERIFY(stack && newSaleButton && cancelButton && saleWizard);

        newSaleButton->click();
        QTRY_COMPARE(stack->currentWidget(), saleWizard);

        QTimer::singleShot(0, [] {
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                auto *dialog = qobject_cast<QMessageBox *>(widget);
                if (!dialog)
                    continue;
                for (QAbstractButton *button : dialog->buttons()) {
                    if (button->text() == QStringLiteral("Sí")) {
                        button->click();
                        return;
                    }
                }
            }
        });
        cancelButton->click();

        QCOMPARE(stack->currentWidget(), &window.commercialView());
    }

    void saleCostsAndFinancingProjectionFollowVehicleType()
    {
        SaleDetailsView form;
        application::SaleVehicleOptionDto acquisition;
        acquisition.folio = 71;
        acquisition.acquisitionType = domain::AcquisitionType::Adquisicion;
        acquisition.salePrice = 200000.0;
        acquisition.maintenanceCost = 1200.0;
        form.setVehicleMatches({acquisition});

        auto *vehicleCombo = form.findChild<QComboBox *>(QStringLiteral("vehicleCombo"));
        auto *ivaCheck = form.findChild<QCheckBox *>(QStringLiteral("ivaCheckBox"));
        auto *maintenanceCheck = form.findChild<QCheckBox *>(QStringLiteral("maintenanceCheckBox"));
        auto *iva = form.findChild<QDoubleSpinBox *>(QStringLiteral("ivaSpin"));
        auto *subtotal = form.findChild<QDoubleSpinBox *>(QStringLiteral("subtotalSpin"));
        auto *total = form.findChild<QDoubleSpinBox *>(QStringLiteral("totalSpin"));
        auto *paymentType = form.findChild<QComboBox *>(QStringLiteral("paymentTypeCombo"));
        auto *deposit = form.findChild<QDoubleSpinBox *>(QStringLiteral("depositSpin"));
        auto *financed = form.findChild<QDoubleSpinBox *>(QStringLiteral("financingSpin"));
        auto *rate = form.findChild<QDoubleSpinBox *>(QStringLiteral("interestRateSpin"));
        auto *months = form.findChild<QSpinBox *>(QStringLiteral("monthsSpin"));
        auto *date = form.findChild<QDateEdit *>(QStringLiteral("dateEdit"));
        auto *depositLabel = form.findChild<QLabel *>(QStringLiteral("depositLabel"));
        auto *table = form.findChild<QTableView *>(QStringLiteral("paymentsTable"));
        auto *printNotesButton = form.findChild<QPushButton *>(QStringLiteral("printButton"));
        QVERIFY(vehicleCombo && ivaCheck && maintenanceCheck && iva && subtotal && total && paymentType
            && deposit && financed && rate && months && date && depositLabel && table
            && printNotesButton);
        QVERIFY(date->calendarPopup());

        vehicleCombo->setCurrentIndex(0);
        QVERIFY(QMetaObject::invokeMethod(vehicleCombo, "activated", Qt::DirectConnection,
                                          Q_ARG(int, 0)));
        QVERIFY(ivaCheck->isChecked());
        QVERIFY(maintenanceCheck->isChecked());
        QCOMPARE(iva->value(), 32000.0);
        QCOMPARE(total->value(), 233200.0);
        QVERIFY(!subtotal->isReadOnly());
        subtotal->setValue(210000.0);
        QCOMPARE(iva->value(), 33600.0);
        QCOMPARE(total->value(), 244800.0);
        subtotal->setValue(200000.0);

        paymentType->setCurrentIndex(
            paymentType->findData(static_cast<int>(domain::PaymentType::Credito)));
        QVERIFY(!printNotesButton->isHidden());
        QVERIFY(!printNotesButton->isEnabled());
        QCOMPARE(rate->value(), 3.0);
        QCOMPARE(deposit->value(), 116600.0);
        QCOMPARE(depositLabel->text(), QStringLiteral("Enganche (50%):"));
        deposit->setValue(100000.0);
        QCOMPARE(depositLabel->text(), QStringLiteral("Enganche (42.88%):"));

        financed->setValue(120000.0);
        months->setValue(12);
        date->setDate(QDate(2026, 6, 15));
        form.findChild<QPushButton *>(QStringLiteral("calculateProjectionButton"))->click();
        QVERIFY(printNotesButton->isEnabled());
        QCOMPARE(table->model()->rowCount(), 12);
        QCOMPARE(table->model()->columnCount(), 8);
        const QLocale locale(QLocale::Spanish, QLocale::Mexico);
        QCOMPARE(table->model()->index(0, 2).data().toString(), locale.toCurrencyString(120000.0));
        QCOMPARE(table->model()->index(0, 3).data().toString(), locale.toCurrencyString(10000.0));
        QCOMPARE(table->model()->index(0, 4).data().toString(), locale.toCurrencyString(3600.0));
        QCOMPARE(table->model()->index(0, 5).data().toString(), locale.toCurrencyString(576.0));
        QCOMPARE(table->model()->index(0, 6).data().toString(), locale.toCurrencyString(14176.0));
        QCOMPARE(table->model()->index(0, 7).data().toString(), locale.toCurrencyString(110000.0));
        QCOMPARE(table->model()->index(1, 4).data().toString(), locale.toCurrencyString(3300.0));
        QCOMPARE(table->model()->index(1, 5).data().toString(), locale.toCurrencyString(528.0));
        QCOMPARE(table->model()->index(1, 6).data().toString(), locale.toCurrencyString(13828.0));
        QCOMPARE(table->model()->index(0, 6).data(Qt::ForegroundRole).value<QBrush>().color(),
                 QColor(QStringLiteral("#1769aa")));
        QVERIFY(table->model()->index(0, 6).data(Qt::FontRole).value<QFont>().bold());

        application::SaleVehicleOptionDto consignment = acquisition;
        consignment.folio = 72;
        consignment.acquisitionType = domain::AcquisitionType::Consignacion;
        form.setVehicleMatches({consignment});
        vehicleCombo->setCurrentIndex(0);
        QVERIFY(QMetaObject::invokeMethod(vehicleCombo, "activated", Qt::DirectConnection,
                                          Q_ARG(int, 0)));
        QVERIFY(!ivaCheck->isChecked());
        QVERIFY(maintenanceCheck->isChecked());
        QCOMPARE(iva->value(), 0.0);
        QCOMPARE(total->value(), 201200.0);
        financed->setValue(120000.0);
        form.findChild<QPushButton *>(QStringLiteral("calculateProjectionButton"))->click();
        QCOMPARE(table->model()->columnCount(), 7);
        QCOMPARE(table->model()->index(0, 5).data().toString(), locale.toCurrencyString(13600.0));
        QCOMPARE(table->model()->index(0, 5).data(Qt::ForegroundRole).value<QBrush>().color(),
                 QColor(QStringLiteral("#1769aa")));
        QVERIFY(printNotesButton->isEnabled());
    }

    void committedExtraPaymentIsOrderedAndReamortizesRemainingSchedule()
    {
        SaleDetailsView form;
        application::SaleVehicleOptionDto vehicle;
        vehicle.folio = 91;
        vehicle.acquisitionType = domain::AcquisitionType::Consignacion;
        vehicle.salePrice = 120000.0;
        form.setVehicleMatches({vehicle});

        auto *vehicleCombo = form.findChild<QComboBox *>(QStringLiteral("vehicleCombo"));
        auto *paymentType = form.findChild<QComboBox *>(QStringLiteral("paymentTypeCombo"));
        auto *financed = form.findChild<QDoubleSpinBox *>(QStringLiteral("financingSpin"));
        auto *months = form.findChild<QSpinBox *>(QStringLiteral("monthsSpin"));
        auto *date = form.findChild<QDateEdit *>(QStringLiteral("dateEdit"));
        auto *calculate = form.findChild<QPushButton *>(QStringLiteral("calculateProjectionButton"));
        auto *addExtra = form.findChild<QPushButton *>(QStringLiteral("addExtraPaymentButton"));
        auto *table = form.findChild<QTableView *>(QStringLiteral("paymentsTable"));
        QVERIFY(vehicleCombo && paymentType && financed && months && date && calculate
                && addExtra && table);

        vehicleCombo->setCurrentIndex(0);
        QVERIFY(QMetaObject::invokeMethod(vehicleCombo, "activated", Qt::DirectConnection,
                                          Q_ARG(int, 0)));
        paymentType->setCurrentIndex(
            paymentType->findData(static_cast<int>(domain::PaymentType::Credito)));
        financed->setValue(120000.0);
        months->setValue(12);
        date->setDate(QDate(2026, 6, 15));
        QVERIFY(addExtra->isHidden());
        calculate->click();
        QCOMPARE(table->model()->rowCount(), 12);
        QVERIFY(!addExtra->isHidden());

        QTimer::singleShot(0, [] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            auto *dateEdit = dialog->findChild<QDateEdit *>(QStringLiteral("extraPaymentDateEdit"));
            auto *amountEdit = dialog->findChild<QDoubleSpinBox *>(
                QStringLiteral("extraPaymentAmountSpin"));
            auto *accept = dialog->findChild<QPushButton *>(QStringLiteral("acceptPaymentButton"));
            if (!dateEdit || !amountEdit || !accept)
                return;
            dateEdit->setDate(QDate(2026, 12, 1));
            amountEdit->setValue(5000.0);
            accept->click();
        });
        addExtra->click();

        QCOMPARE(table->model()->rowCount(), 13);
        const QLocale locale(QLocale::Spanish, QLocale::Mexico);
        QCOMPARE(table->model()->index(4, 0).data().toInt(), 5);
        QCOMPARE(table->model()->index(4, 1).data().toString(), QStringLiteral("15/11/2026"));
        QCOMPARE(table->model()->index(5, 0).data().toInt(), 6);
        QCOMPARE(table->model()->index(5, 1).data().toString(), QStringLiteral("01/12/2026"));
        QCOMPARE(table->model()->index(5, 2).data().toString(), locale.toCurrencyString(70000.0));
        QCOMPARE(table->model()->index(5, 3).data().toString(), locale.toCurrencyString(5000.0));
        QCOMPARE(table->model()->index(5, 4).data().toString(), locale.toCurrencyString(0.0));
        QCOMPARE(table->model()->index(5, 5).data().toString(), locale.toCurrencyString(5000.0));
        QCOMPARE(table->model()->index(5, 6).data().toString(), locale.toCurrencyString(65000.0));
        QCOMPARE(table->model()->index(6, 0).data().toInt(), 7);
        QCOMPARE(table->model()->index(6, 2).data().toString(), locale.toCurrencyString(65000.0));
        QCOMPARE(table->model()->index(6, 3).data().toString(), locale.toCurrencyString(9285.71));

        const application::SaleRegistrationDto registration = form.registrationForm();
        QVERIFY(registration.financing);
        QCOMPARE(registration.financing->monthsTerm, 12);
        QCOMPARE(registration.financing->installments.size(), 13);
        QVERIFY(registration.financing->installments.at(5).isExtraordinary);
        QCOMPARE(registration.financing->installments.at(5).interestAllocation, 0.0);
        QCOMPARE(registration.financing->installments.at(5).capitalAllocation, 5000.0);
        QCOMPARE(registration.financing->installments.at(6).capitalAllocation, 9285.71);

        calculate->click();
        QCOMPARE(table->model()->rowCount(), 12);
        const application::SaleRegistrationDto freshRegistration = form.registrationForm();
        QVERIFY(freshRegistration.financing);
        QCOMPARE(freshRegistration.financing->installments.size(), 12);
        QVERIFY(std::none_of(freshRegistration.financing->installments.cbegin(),
                             freshRegistration.financing->installments.cend(),
                             [](const application::SaleInstallmentDto &payment) {
                                 return payment.isExtraordinary;
                             }));
    }

    void promissoryNoteDocumentContainsOneCompletedNotePerProjection()
    {
        application::SaleRegistrationDto sale;
        sale.saleDate = QDate(2026, 11, 23);
        sale.buyer.fullName = QStringLiteral("María Pérez");
        sale.buyer.streetAddress = QStringLiteral("Calle Norte 12");
        sale.buyer.suburb = QStringLiteral("Centro");
        sale.buyer.locality = QStringLiteral("Martínez de la Torre");
        sale.buyer.state = QStringLiteral("Veracruz");
        sale.buyer.postalCode = QStringLiteral("93600");
        sale.buyer.phone = QStringLiteral("2321234567");

        application::SaleFinancingDto financing;
        financing.monthsTerm = 2;
        application::SaleBuyerDto guarantor;
        guarantor.fullName = QStringLiteral("Juan Aval");
        guarantor.streetAddress = QStringLiteral("Av. Central 45");
        guarantor.suburb = QStringLiteral("Reforma");
        guarantor.locality = QStringLiteral("Martínez de la Torre");
        guarantor.state = QStringLiteral("Veracruz");
        guarantor.postalCode = QStringLiteral("93600");
        guarantor.phone = QStringLiteral("2327654321");
        financing.guarantor = guarantor;

        application::SaleInstallmentDto first;
        first.number = 1;
        first.dueDate = QDate(2026, 12, 23);
        first.expectedAmount = 13125.0;
        financing.installments << first;
        application::SaleInstallmentDto second;
        second.number = 2;
        second.dueDate = QDate(2027, 1, 23);
        second.expectedAmount = 13125.0;
        financing.installments << second;
        sale.financing = financing;

        QString error;
        const QStringList htmls = PromissoryNotePrinter::renderHtml(sale, &error);
        const QString html = htmls.at(0);

        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(!html.isEmpty());
        QCOMPARE(html.count(QStringLiteral("PAGARÉ")), 4); // note + aval heading per page
        QVERIFY(html.contains(QStringLiteral("1/2")));
        QVERIFY(html.contains(QStringLiteral("2/2")));
        QVERIFY(html.contains(QStringLiteral("$13,125.00")));
        QVERIFY(html.contains(QStringLiteral("TRECE MIL CIENTO VEINTICINCO PESOS 00/100 M.N.")));
        QVERIFY(html.contains(QStringLiteral("23/12/2026")));
        QVERIFY(html.contains(QStringLiteral("23/01/2027")));
        QVERIFY(html.contains(QStringLiteral("María Pérez")));
        QVERIFY(html.contains(QStringLiteral("Calle Norte 12, Centro")));
        QVERIFY(html.contains(QStringLiteral("Juan Aval")));
        QVERIFY(html.contains(QStringLiteral("2327654321")));
        QVERIFY(!html.contains(QStringLiteral("{{")));

        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString pdfPath = tempDir.filePath(QStringLiteral("pagares.pdf"));
        const auto generated = PromissoryNotePrinter().generatePdf(sale, pdfPath);
        QVERIFY2(generated.ok, qPrintable(generated.errorMessage));
        QFile pdf(pdfPath);
        QVERIFY(pdf.open(QIODevice::ReadOnly));
        QCOMPARE(pdf.read(4), QByteArray("%PDF"));
    }

    void creditContractPaymentConditionsSpellOutDeposit()
    {
        application::SaleRegistrationDto sale;
        sale.paymentType = domain::PaymentType::Credito;
        application::SaleFinancingDto financing;
        financing.downPayment = 200000.0;
        financing.amountToFinance = 300000.0;
        financing.monthsTerm = 24;
        financing.interestRatePercent = 3.0;
        sale.financing = financing;

        QCOMPARE(presentation::salePaymentConditions(sale),
                 QStringLiteral("ENGANCHE POR $200,000.00 (DOSCIENTOS MIL PESOS 00/100 M.N.) "
                                "Y EL RESTO A 24 MESES CON UNA TASA DE INTERÉS DEL 3% "
                                "SOBRE SALDOS INSOLUTOS."));
    }

    void cashContractPaymentConditionsUseSelectedMethod()
    {
        application::SaleRegistrationDto sale;
        sale.paymentType = domain::PaymentType::Contado;
        sale.paymentMethod = domain::PaymentMethod::Efectivo;
        QCOMPARE(presentation::salePaymentConditions(sale),
                 QStringLiteral("PAGO DE CONTADO (EFECTIVO) EN UNA SOLA EXHIBICIÓN."));

        sale.paymentMethod = domain::PaymentMethod::Transferencia;
        QCOMPARE(presentation::salePaymentConditions(sale),
                 QStringLiteral("PAGO DE CONTADO (TRANSFERENCIA) EN UNA SOLA EXHIBICIÓN."));
    }

    void salesTabFolioRequestsFullSaleDetails()
    {
        CommercialMainView view;
        FakeCommercialReader reader;
        application::CommercialService service(reader, reader);
        InlineTaskRunner runner;
        presentation::CommercialPresenter presenter(view, service, runner);
        view.bind(presenter);
        application::CommercialSaleDto sale;
        sale.folio = 123;
        sale.saleDate = QDate(2026, 6, 12);
        view.showSales({sale});
        auto *table = view.findChild<QTableWidget *>(QStringLiteral("tableWidget"));
        QVERIFY(table);
        QVERIFY(table->verticalHeader()->isHidden());
        QCOMPARE(table->item(0, 0)->foreground().color(), QColor(QStringLiteral("#1769aa")));
        QVERIFY(table->item(0, 0)->font().underline());

        int requestedFolio = -1;
        connect(&view, &CommercialMainView::fullSaleDetailsRequested, &view,
                [&requestedFolio](int folio) { requestedFolio = folio; });
        emit table->cellClicked(0, 0);
        QCOMPARE(requestedFolio, 123);

        auto *collectionsTab = view.findChild<QPushButton *>(QStringLiteral("collectionsTab"));
        QVERIFY(collectionsTab);
        collectionsTab->click();
        connect(&view, &CommercialMainView::saleDetailsRequested, &view,
                [&requestedFolio](int folio) { requestedFolio = folio; });
        requestedFolio = -1;
        emit table->cellClicked(0, 0);
        QCOMPARE(requestedFolio, 123);
    }

    void saleDetailsShowsDatabaseDataAndRestrictsAdminControls()
    {
        application::CommercialSaleDetailsDto details;
        details.folio = 123;
        details.saleDate = QDate(2026, 1, 1);
        details.buyerName = QStringLiteral("Sebastian Hernandez Rojas");
        details.vehicleName = QStringLiteral("Seat Peugeot 208 Allure");
        details.totalAmount = 250000.0;
        details.downPayment = 100000.0;
        details.amountToFinance = 150000.0;
        details.paidAmount = 182500.0;
        details.capitalPaid = 75000.0;
        details.interestPaid = 7500.0;
        details.originalDueAmount = 150000.0;
        details.balanceDue = 67500.0;
        details.paidInstallments = 3;
        details.expectedInstallments = 6;

        application::CommercialPaymentDto payment;
        payment.folio = 1232;
        payment.saleFolio = 123;
        payment.installmentNumber = 2;
        payment.status = QStringLiteral("Pagado");
        payment.paymentMethod = QStringLiteral("Efectivo");
        payment.scheduledDate = QDate(2026, 2, 1);
        payment.paidDate = QDate(2026, 2, 3);
        payment.expectedAmount = 27500.0;
        payment.paidAmount = 27500.0;
        payment.capitalAllocation = 25000.0;
        payment.interestAllocation = 2500.0;
        payment.lateFee = 126.6;
        payment.remainingBalance = 137500.0;
        payment.waived = true;
        payment.notes = QStringLiteral("Pago recibido");
        application::CommercialPaymentDto pendingPayment;
        pendingPayment.folio = 1233;
        pendingPayment.saleFolio = 123;
        pendingPayment.installmentNumber = 3;
        pendingPayment.status = QStringLiteral("Pendiente");
        pendingPayment.scheduledDate = QDate::currentDate().addDays(-1);
        pendingPayment.expectedAmount = 27500.0;
        details.payments << pendingPayment;
        details.payments << payment;
        application::CommercialPaymentDto nextYearPayment;
        nextYearPayment.folio = 1234;
        nextYearPayment.saleFolio = 123;
        nextYearPayment.installmentNumber = 4;
        nextYearPayment.status = QStringLiteral("Pendiente");
        nextYearPayment.scheduledDate = QDate::currentDate().addDays(1);
        nextYearPayment.notes = QStringLiteral("Cuota siguiente");
        details.payments << nextYearPayment;
        application::CommercialPaymentDto partialPayment;
        partialPayment.folio = 1235;
        partialPayment.saleFolio = 123;
        partialPayment.installmentNumber = 5;
        partialPayment.status = QStringLiteral("Parcial");
        partialPayment.scheduledDate = QDate::currentDate().addDays(2);
        partialPayment.paidDate = QDate::currentDate();
        partialPayment.expectedAmount = 14000.0;
        partialPayment.paidAmount = 5000.0;
        partialPayment.isPartial = true;
        details.payments << partialPayment;
        application::CommercialPaymentDto remainderPayment;
        remainderPayment.folio = 1236;
        remainderPayment.saleFolio = 123;
        remainderPayment.status = QStringLiteral("Pendiente");
        remainderPayment.scheduledDate = partialPayment.scheduledDate;
        remainderPayment.expectedAmount = 9000.0;
        details.payments << remainderPayment;

        FakeCommercialReader reader;
        reader.details = details;
        application::CommercialService service(reader, reader);
        InlineTaskRunner runner;
        SaleDetails administrator(domain::UserRole::Admin);
        presentation::CommercialSaleDetailsPresenter presenter(
            administrator, service, runner, details.folio, domain::UserRole::Admin);
        administrator.bind(presenter);
        presenter.load();
        auto *adminTable = administrator.findChild<QTableWidget *>(QStringLiteral("paymentsTable"));
        QVERIFY(adminTable);
        QCOMPARE(adminTable->columnCount(), 13);
        const QStringList paymentHeaders = {
            QStringLiteral("No"), QStringLiteral("Estatus"),
            QStringLiteral("Forma de pago"),
            QStringLiteral("Fecha programada"), QStringLiteral("Fecha de pago"),
            QStringLiteral("Cobro Realizado"), QStringLiteral("Saldo Insoluto"),
            QStringLiteral("Monto esperado"),
            QStringLiteral("Abono al capital"),
            QStringLiteral("Pago de intereses"), QStringLiteral("Interes adicional"),
            QStringLiteral("Saldo"),
            QStringLiteral("Notas")
        };
        for (int column = 0; column < paymentHeaders.size(); ++column)
            QCOMPARE(adminTable->horizontalHeaderItem(column)->text(), paymentHeaders.at(column));
        auto *paymentsHeader = adminTable->horizontalHeader();
        QVERIFY(paymentsHeader->stretchLastSection());
        for (int column = 0; column < adminTable->columnCount() - 1; ++column)
            QCOMPARE(paymentsHeader->sectionResizeMode(column),
                     QHeaderView::ResizeToContents);
        QCOMPARE(reader.paymentStatusUpdates, 1);
        QCOMPARE(reader.lastStatusSaleFolio, details.folio);
        QCOMPARE(reader.lastStatusUpdateDate, QDate::currentDate());
        auto *updateFinancingButton =
            administrator.findChild<QWidget *>(QStringLiteral("updateFinancingButton"));
        QVERIFY(updateFinancingButton);
        QVERIFY(!updateFinancingButton->isHidden());
        QCOMPARE(administrator.findChild<QLabel *>(QStringLiteral("paymentsTitle"))->text(),
                 QStringLiteral("Pagos realizados (2) | Restantes (3)"));
        QCOMPARE(administrator.findChild<QLabel *>(QStringLiteral("vehicleValue"))->text(),
                 QStringLiteral("Seat Peugeot 208 Allure"));
        const QLocale mx(QLocale::Spanish, QLocale::Mexico);
        QCOMPARE(administrator.findChild<QLabel *>(QStringLiteral("totalValue"))->text(),
                 mx.toCurrencyString(details.totalAmount, QStringLiteral("$"), 2));
        QCOMPARE(administrator.findChild<QLabel *>(QStringLiteral("downPaymentValue"))->text(),
                 mx.toCurrencyString(details.downPayment, QStringLiteral("$"), 2));
        QCOMPARE(administrator.findChild<QLabel *>(QStringLiteral("amountToFinanceValue"))->text(),
                 mx.toCurrencyString(details.amountToFinance, QStringLiteral("$"), 2));
        QCOMPARE(administrator.findChild<QLabel *>(QStringLiteral("paidValue"))->text(),
                 mx.toCurrencyString(details.paidAmount, QStringLiteral("$"), 2));
        QCOMPARE(administrator.findChild<QLabel *>(QStringLiteral("capitalPaidValue"))->text(),
                 mx.toCurrencyString(details.capitalPaid, QStringLiteral("$"), 2));
        QCOMPARE(administrator.findChild<QLabel *>(QStringLiteral("interestPaidValue"))->text(),
                 mx.toCurrencyString(details.interestPaid, QStringLiteral("$"), 2));
        QCOMPARE(administrator.findChild<QLabel *>(QStringLiteral("originalDueValue"))->text(),
                 mx.toCurrencyString(details.originalDueAmount, QStringLiteral("$"), 2));
        QCOMPARE(administrator.findChild<QLabel *>(QStringLiteral("balanceDueValue"))->text(),
                 mx.toCurrencyString(details.balanceDue, QStringLiteral("$"), 2));
        QCOMPARE(adminTable->rowCount(), 5);
        QCOMPARE(adminTable->item(0, 0)->text(), QStringLiteral("1"));
        QCOMPARE(adminTable->item(0, 1)->text(), QStringLiteral("Pagado"));
        QCOMPARE(adminTable->item(0, 2)->text(), QStringLiteral("Efectivo"));
        QCOMPARE(adminTable->item(0, 3)->text(), QStringLiteral("01/02/2026"));
        QCOMPARE(adminTable->item(0, 6)->text(),
                 mx.toCurrencyString(details.amountToFinance, QStringLiteral("$"), 2));
        QCOMPARE(adminTable->item(0, 7)->text(),
                 mx.toCurrencyString(27500.0, QStringLiteral("$"), 2));
        QCOMPARE(adminTable->item(0, 9)->text(),
                 mx.toCurrencyString(2500.0, QStringLiteral("$"), 2));
        QCOMPARE(adminTable->item(0, 10)->text(),
                 mx.toCurrencyString(126.6, QStringLiteral("$"), 2));
        QCOMPARE(details.payments.at(1).interestAllocation, 2500.0);
        QCOMPARE(adminTable->item(0, 0)->data(Qt::UserRole).toInt(), 1232);
        QCOMPARE(adminTable->item(0, 12)->text(), QStringLiteral("Pago recibido"));
        QCOMPARE(adminTable->item(1, 6)->text(),
                 mx.toCurrencyString(details.amountToFinance - payment.capitalAllocation,
                                     QStringLiteral("$"), 2));
        QCOMPARE(adminTable->item(2, 6)->text(),
                 mx.toCurrencyString(details.amountToFinance - payment.capitalAllocation,
                                     QStringLiteral("$"), 2));
        QCOMPARE(adminTable->item(1, 0)->text(), QStringLiteral("2"));
        QCOMPARE(adminTable->item(1, 0)->data(Qt::UserRole).toInt(), 1233);
        QCOMPARE(adminTable->item(1, 1)->text(), QStringLiteral("Atrasado"));
        QCOMPARE(adminTable->item(1, 3)->text(),
                 QDate::currentDate().addDays(-1).toString(QStringLiteral("dd/MM/yyyy")));
        QCOMPARE(adminTable->item(2, 0)->text(), QStringLiteral("3"));
        QCOMPARE(adminTable->item(2, 0)->data(Qt::UserRole).toInt(), 1234);
        QCOMPARE(adminTable->item(2, 1)->text(), QStringLiteral("Pendiente"));
        QCOMPARE(adminTable->item(2, 3)->text(),
                 QDate::currentDate().addDays(1).toString(QStringLiteral("dd/MM/yyyy")));
        QCOMPARE(adminTable->item(2, 12)->text(), QStringLiteral("Cuota siguiente"));
        QCOMPARE(adminTable->item(3, 1)->text(), QStringLiteral("Parcial"));
        QCOMPARE(adminTable->item(3, 0)->data(Qt::UserRole).toInt(), 1235);
        QCOMPARE(adminTable->item(4, 1)->text(), QStringLiteral("Pendiente"));
        QCOMPARE(adminTable->item(4, 0)->data(Qt::UserRole).toInt(), 1236);

        auto *printButton = administrator.findChild<QPushButton *>(QStringLiteral("printButton"));
        QVERIFY(printButton);
        bool printRequested = false;
        int printedPaymentFolio = -1;
        connect(&administrator, &SaleDetails::paymentPrintRequested, &administrator,
                [&printRequested, &printedPaymentFolio](
                    const application::CommercialSaleDetailsDto &printedSale,
                    const application::CommercialPaymentDto &printedPayment) {
                    printRequested = true;
                    printedPaymentFolio = printedPayment.folio;
                    QCOMPARE(printedSale.folio, 123);
                    QCOMPARE(printedPayment.saleFolio, printedSale.folio);
                });
        adminTable->selectRow(0);
        printButton->click();
        QVERIFY(printRequested);
        QCOMPARE(printedPaymentFolio, 1232);

        printRequested = false;
        printedPaymentFolio = -1;
        adminTable->selectRow(1);
        printButton->click();
        QVERIFY(printRequested);
        QCOMPARE(printedPaymentFolio, 1233);

        bool waiverMenuShown = false;
        bool receiptRequested = false;
        connect(&administrator, &SaleDetails::paymentReceiptRequested, &administrator,
                [&receiptRequested](const application::CommercialPaymentDto &printedPayment) {
                    receiptRequested = true;
                    QCOMPARE(printedPayment.folio, 1232);
                });
        const QPoint rowPoint = adminTable->visualItemRect(adminTable->item(0, 0)).center();
        QTimer::singleShot(0, &administrator, [&waiverMenuShown] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            QVERIFY(menu);
            QCOMPARE(menu->actions().size(), 2);
            QCOMPARE(menu->actions().first()->text(), QStringLiteral("Condonado"));
            QVERIFY(menu->actions().first()->isChecked());
            QCOMPARE(menu->actions().last()->text(), QStringLiteral("Guardar recibo de cobro"));
            menu->actions().first()->setChecked(false);
            waiverMenuShown = true;
            menu->actions().last()->trigger();
            menu->close();
        });
        emit adminTable->customContextMenuRequested(rowPoint);
        QVERIFY(waiverMenuShown);
        QVERIFY(receiptRequested);
        QCOMPARE(reader.waiverUpdates, 1);
        QCOMPARE(reader.lastPaymentFolio, 1232);
        QVERIFY(!reader.lastWaiverValue);

        SaleDetails seller(domain::UserRole::SalesAgent);
        seller.showSaleDetails(details);
        auto *sellerTable = seller.findChild<QTableWidget *>(QStringLiteral("paymentsTable"));
        QVERIFY(sellerTable);
        QCOMPARE(sellerTable->columnCount(), 13);
        auto *sellerUpdateFinancingButton =
            seller.findChild<QWidget *>(QStringLiteral("updateFinancingButton"));
        QVERIFY(sellerUpdateFinancingButton);
        QVERIFY(sellerUpdateFinancingButton->isHidden());
    }

    void paymentTableShowsSequentialOutstandingBalance()
    {
        application::CommercialSaleDetailsDto details;
        details.folio = 321;
        details.amountToFinance = 100000.0;

        const QList<QPair<int, double>> capitalByInstallment = {
            {1, 5000.0}, {2, 6000.0}, {3, 4000.0}, {4, 5500.0}};
        for (const auto &[installment, capital] : capitalByInstallment) {
            application::CommercialPaymentDto payment;
            payment.folio = 900 + installment;
            payment.saleFolio = details.folio;
            payment.installmentNumber = installment;
            payment.scheduledDate = QDate(2026, 1, 1).addMonths(installment - 1);
            payment.capitalAllocation = capital;
            if (installment == 2) {
                payment.paidDate = payment.scheduledDate.addDays(1);
                payment.isPartial = true;
                payment.lateFee = 494.24;
                payment.remainingBalance = 89494.24;
            } else if (installment == 3) {
                payment.remainingBalance = 85494.24;
            }
            details.payments << payment;
        }

        SaleDetails view(domain::UserRole::Admin);
        view.showSaleDetails(details);
        auto *table = view.findChild<QTableWidget *>(QStringLiteral("paymentsTable"));
        QVERIFY(table);
        QCOMPARE(table->horizontalHeaderItem(6)->text(),
                 QStringLiteral("Saldo Insoluto"));

        const QLocale mx(QLocale::Spanish, QLocale::Mexico);
        const double expectedBalances[] = {100000.0, 95000.0, 89494.24, 85494.24};
        for (int row = 0; row < table->rowCount(); ++row) {
            QCOMPARE(table->item(row, 6)->text(),
                     mx.toCurrencyString(expectedBalances[row], QStringLiteral("$"), 2));
        }
    }

    void paymentRowsWithPaidDatesKeepPersistedAmountsVisible()
    {
        application::CommercialSaleDetailsDto details;
        details.amountToFinance = 100000.0;

        application::CommercialPaymentDto pending;
        pending.folio = 901;
        pending.saleFolio = 321;
        pending.installmentNumber = 1;
        pending.scheduledDate = QDate(2026, 1, 1);
        pending.capitalAllocation = 5000.0;
        pending.status = QStringLiteral("Pendiente");
        details.payments << pending;

        application::CommercialPaymentDto paid;
        paid.folio = 902;
        paid.saleFolio = 321;
        paid.installmentNumber = 1;
        paid.scheduledDate = QDate(2026, 2, 1);
        paid.paidDate = QDate(2026, 2, 2);
        paid.expectedAmount = 8000.0;
        paid.paidAmount = 8000.0;
        paid.capitalAllocation = 6000.0;
        paid.interestAllocation = 2000.0;
        paid.remainingBalance = 20000.0;
        paid.status = QStringLiteral("Atrasado");
        details.payments << paid;

        SaleDetails view(domain::UserRole::Admin);
        view.showSaleDetails(details);
        auto *table = view.findChild<QTableWidget *>(QStringLiteral("paymentsTable"));
        QVERIFY(table);
        QCOMPARE(table->rowCount(), 2);
        QCOMPARE(table->item(0, 0)->text(), QString());
        QCOMPARE(table->item(1, 0)->text(), QStringLiteral("1"));

        const QLocale mx(QLocale::Spanish, QLocale::Mexico);
        QCOMPARE(table->item(1, 1)->text(), QStringLiteral("Atrasado"));
        QCOMPARE(table->item(1, 4)->text(), QStringLiteral("02/02/2026"));
        QCOMPARE(table->item(1, 5)->text(),
                 mx.toCurrencyString(8000.0, QStringLiteral("$"), 2));
        QCOMPARE(table->item(1, 6)->text(),
                 mx.toCurrencyString(26000.0, QStringLiteral("$"), 2));
        QCOMPARE(table->item(1, 7)->text(),
                 mx.toCurrencyString(8000.0, QStringLiteral("$"), 2));
        QCOMPARE(table->item(1, 8)->text(),
                 mx.toCurrencyString(6000.0, QStringLiteral("$"), 2));
        QCOMPARE(table->item(1, 9)->text(),
                 mx.toCurrencyString(2000.0, QStringLiteral("$"), 2));
    }

    void paymentTableShowsInterestVatOnlyForAcquiredVehiclesAndWrapsNotes()
    {
        application::CommercialSaleDetailsDto acquiredSale;
        acquiredSale.vehicleAcquired = true;
        application::CommercialPaymentDto payment;
        payment.folio = 880;
        payment.saleFolio = 123;
        payment.installmentNumber = 1;
        payment.scheduledDate = QDate::currentDate().addDays(1);
        payment.paidDate = QDate::currentDate();
        payment.status = QStringLiteral("Parcial");
        payment.interestAllocation = 200.0;
        payment.interestIvaAllocation = 19.25;
        payment.hasInterestIvaAllocation = true;
        payment.notes = QStringLiteral(
            "Nota de prueba suficientemente larga para que el contenido necesite "
            "ocupar más de una línea en la última columna de notas.");
        acquiredSale.payments << payment;
        application::CommercialPaymentDto remainder = payment;
        remainder.folio = 881;
        remainder.installmentNumber = 0;
        remainder.paidDate = {};
        remainder.status = QStringLiteral("Pendiente");
        acquiredSale.payments << remainder;

        SaleDetails acquiredView(domain::UserRole::Admin);
        acquiredView.resize(1000, 700);
        acquiredView.showSaleDetails(acquiredSale);
        auto *acquiredTable = acquiredView.findChild<QTableWidget *>(
            QStringLiteral("paymentsTable"));
        QVERIFY(acquiredTable);
        QCOMPARE(acquiredTable->rowCount(), 2);
        QCOMPARE(acquiredTable->columnCount(), 14);
        QCOMPARE(acquiredTable->horizontalHeaderItem(10)->text(),
                 QStringLiteral("IVA de intereses"));
        const QLocale mx(QLocale::Spanish, QLocale::Mexico);
        QCOMPARE(acquiredTable->item(0, 10)->text(),
                 mx.toCurrencyString(19.25, QStringLiteral("$"), 2));
        QCOMPARE(acquiredTable->item(0, 13)->text(), payment.notes);
        QCOMPARE(acquiredTable->item(0, 0)->data(Qt::UserRole).toInt(), 880);
        QCOMPARE(acquiredTable->item(1, 0)->data(Qt::UserRole).toInt(), 881);
        QVERIFY(acquiredTable->wordWrap());
        acquiredView.show();
        QCoreApplication::processEvents();
        acquiredTable->resizeRowsToContents();
        QVERIFY(acquiredTable->rowHeight(0) > acquiredTable->verticalHeader()->defaultSectionSize());

        application::CommercialSaleDetailsDto consignedSale;
        consignedSale.vehicleAcquired = false;
        consignedSale.payments << payment;
        SaleDetails consignedView(domain::UserRole::Admin);
        consignedView.showSaleDetails(consignedSale);
        auto *consignedTable = consignedView.findChild<QTableWidget *>(
            QStringLiteral("paymentsTable"));
        QVERIFY(consignedTable);
        QCOMPARE(consignedTable->columnCount(), 13);
        QCOMPARE(consignedTable->horizontalHeaderItem(10)->text(),
                 QStringLiteral("Interes adicional"));
    }

    void paymentTableUsesRecalculatedBalanceAfterLatePartialAndAdvance()
    {
        application::CommercialSaleDetailsDto sale;
        sale.vehicleAcquired = true;
        sale.amountToFinance = 20000.0;

        application::CommercialPaymentDto latePartial;
        latePartial.folio = 1;
        latePartial.installmentNumber = 2;
        latePartial.scheduledDate = QDate(2026, 1, 1);
        latePartial.paidDate = QDate(2026, 1, 2);
        latePartial.paidAmount = 100.0;
        latePartial.capitalAllocation = 100.0;
        latePartial.remainingBalance = 19900.0;
        latePartial.lateFee = 50.0;
        latePartial.isPartial = true;
        latePartial.status = QStringLiteral("Parcial");
        sale.payments << latePartial;

        application::CommercialPaymentDto advance;
        advance.folio = 2;
        advance.installmentNumber = 3;
        advance.scheduledDate = QDate(2026, 2, 1);
        advance.paidDate = QDate(2026, 1, 2);
        advance.paidAmount = 2000.0;
        advance.capitalAllocation = 2000.0;
        advance.status = QStringLiteral("Adelantado");
        sale.payments << advance;

        application::CommercialPaymentDto recalculated;
        recalculated.folio = 3;
        recalculated.scheduledDate = QDate(2026, 3, 1);
        recalculated.capitalAllocation = 13472.55;
        recalculated.interestAllocation = 404.18;
        recalculated.interestIvaAllocation = 64.67;
        recalculated.hasInterestIvaAllocation = true;
        recalculated.expectedAmount = 13941.40;
        recalculated.remainingBalance = 0.0;
        recalculated.status = QStringLiteral("Pendiente");
        sale.payments << recalculated;

        SaleDetails view(domain::UserRole::Admin);
        view.showSaleDetails(sale);
        auto *table = view.findChild<QTableWidget *>(QStringLiteral("paymentsTable"));
        QVERIFY(table);
        QCOMPARE(table->rowCount(), 3);

        const QLocale mx(QLocale::Spanish, QLocale::Mexico);
        QCOMPARE(table->item(2, 6)->text(),
                 mx.toCurrencyString(13472.55, QStringLiteral("$"), 2));
        QCOMPARE(table->item(2, 7)->text(),
                 mx.toCurrencyString(13941.40, QStringLiteral("$"), 2));
        QCOMPARE(table->item(2, 8)->text(),
                 mx.toCurrencyString(13472.55, QStringLiteral("$"), 2));
        QCOMPARE(table->item(2, 9)->text(),
                 mx.toCurrencyString(404.18, QStringLiteral("$"), 2));
        QCOMPARE(table->item(2, 10)->text(),
                 mx.toCurrencyString(64.67, QStringLiteral("$"), 2));
        QCOMPARE(table->item(2, 0)->data(Qt::UserRole + 1).toDouble(), 13472.55);
    }

    void paymentTableCanPrintNotesAndReceipts()
    {
        application::CommercialSaleDetailsDto details;
        details.folio = 77;

        application::CommercialPaymentDto paid;
        paid.folio = 7701;
        paid.saleFolio = details.folio;
        paid.installmentNumber = 1;
        paid.scheduledDate = QDate::currentDate().addDays(-30);
        paid.paidDate = QDate::currentDate().addDays(-29);
        paid.paidAmount = 1200.0;
        paid.status = QStringLiteral("Pagado");

        application::CommercialPaymentDto pending;
        pending.folio = 7702;
        pending.saleFolio = details.folio;
        pending.installmentNumber = 2;
        pending.scheduledDate = QDate::currentDate().addDays(30);
        pending.expectedAmount = 1200.0;
        pending.status = QStringLiteral("Pendiente");
        details.payments = {paid, pending};

        SaleDetails view(domain::UserRole::SalesAgent);
        view.showSaleDetails(details);
        auto *table = view.findChild<QTableWidget *>(QStringLiteral("paymentsTable"));
        QVERIFY(table);

        bool noteRequested = false;
        connect(&view, &SaleDetails::paymentPrintRequested, &view,
                [&noteRequested, &details](const application::CommercialSaleDetailsDto &sale,
                                           const application::CommercialPaymentDto &payment) {
                    noteRequested = true;
                    QCOMPARE(sale.folio, details.folio);
                    QCOMPARE(payment.folio, 7702);
                });
        table->selectRow(1);
        view.findChild<QPushButton *>(QStringLiteral("printButton"))->click();
        QVERIFY(noteRequested);

        bool receiptRequested = false;
        connect(&view, &SaleDetails::paymentReceiptRequested, &view,
                [&receiptRequested](const application::CommercialPaymentDto &payment) {
                    receiptRequested = true;
                    QCOMPARE(payment.folio, 7701);
                });
        bool receiptMenuShown = false;
        const QPoint rowPoint = table->visualItemRect(table->item(0, 0)).center();
        QTimer::singleShot(0, &view, [&receiptMenuShown] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            QVERIFY(menu);
            QCOMPARE(menu->actions().size(), 1);
            QCOMPARE(menu->actions().first()->text(),
                     QStringLiteral("Guardar recibo de cobro"));
            receiptMenuShown = true;
            menu->actions().first()->trigger();
            menu->close();
        });
        emit table->customContextMenuRequested(rowPoint);
        QVERIFY(receiptMenuShown);
        QVERIFY(receiptRequested);
    }

    void paymentWaiverRequiresAdministratorRole()
    {
        FakeCommercialReader reader;
        application::CommercialService service(reader, reader);
        const auto denied = service.updatePaymentWaiver(7, true, domain::UserRole::SalesAgent);
        QVERIFY(!denied.ok);
        QCOMPARE(reader.waiverUpdates, 0);

        const auto allowed = service.updatePaymentWaiver(7, true, domain::UserRole::Admin);
        QVERIFY(allowed.ok);
        QCOMPARE(reader.waiverUpdates, 1);
        QCOMPARE(reader.lastPaymentFolio, 7);
        QVERIFY(reader.lastWaiverValue);
    }

    void commercialServiceRestrictsRefinancingToAdministrator()
    {
        FakeCommercialReader reader;
        application::CommercialService service(reader, reader);
        application::SaleRefinancingDto refinancing;
        refinancing.saleFolio = 42;
        refinancing.refinancingDate = QDate(2026, 11, 23);
        refinancing.paymentsMade = 77000.0;
        refinancing.refinancingAmount = 89450.0;
        refinancing.interestRatePercent = 3.0;
        refinancing.monthsTerm = 1;
        refinancing.monthlyPayment = 92134.0;
        refinancing.finalCalculatedPrice = 169134.0;
        application::SaleInstallmentDto installment;
        installment.number = 1;
        installment.dueDate = QDate(2026, 12, 23);
        installment.expectedAmount = 92134.0;
        installment.capitalAllocation = 89450.0;
        installment.interestAllocation = 2683.5;
        installment.remainingBalance = 0.0;
        refinancing.installments << installment;

        const auto denied = service.refinanceSale(refinancing, domain::UserRole::SalesAgent);
        QVERIFY(!denied.ok);

        const auto allowed = service.refinanceSale(refinancing, domain::UserRole::Admin);
        QVERIFY(allowed.ok);
        QCOMPARE(reader.lastRefinancing.saleFolio, 42);
        QCOMPARE(reader.lastRefinancing.installments.size(), 1);
    }

    void refinancingModeCalculatesDebtAndClearsOldProjection()
    {
        application::CommercialSaleRegistrationDetailsDto sale;
        sale.folio = 88;
        sale.registration.saleDate = QDate(2026, 1, 1);
        sale.registration.paymentType = domain::PaymentType::Credito;
        sale.registration.buyer.fullName = QStringLiteral("Compradora");
        sale.registration.buyer.nationalId = QStringLiteral("BUYER-88");
        sale.registration.buyer.streetAddress = QStringLiteral("Calle 1");
        sale.vehicle.folio = 15;
        sale.vehicle.brandName = QStringLiteral("Marca");
        sale.vehicle.model = QStringLiteral("Modelo");
        sale.vehicle.yearModel = 2024;

        application::SaleFinancingDto financing;
        financing.downPayment = 25000.0;
        financing.amountToFinance = 120000.0;
        financing.monthsTerm = 12;
        financing.finalPrice = 175000.0;
        for (int month = 1; month <= 12; ++month) {
            application::SaleInstallmentDto installment;
            installment.number = month;
            installment.dueDate = QDate::currentDate().addDays((month - 7) * 30);
            installment.expectedAmount = 13000.0;
            installment.interestAllocation = 3000.0;
            installment.remainingBalance = month <= 4 ? 120000.0 - month * 10000.0
                                                       : 80000.0 - (month - 4) * 10000.0;
            if (month <= 4) {
                installment.status = QStringLiteral("Pagado");
                installment.paidAmount = 13000.0;
                installment.paidDate = installment.dueDate;
            } else {
                installment.status = QStringLiteral("Pendiente");
            }
            financing.installments << installment;
        }
        sale.registration.financing = financing;

        SaleDetailsView form;
        form.showSavedSale(sale);
        auto *table = form.findChild<QTableView *>(QStringLiteral("paymentsTable"));
        QVERIFY(table);
        QCOMPARE(table->model()->rowCount(), 12);

        form.beginRefinancingMode();
        QCOMPARE(table->model()->rowCount(), 0);
        QCOMPARE(form.findChild<QDoubleSpinBox *>(QStringLiteral("finalPriceSpin"))->value(),
             175000.0);
        QCOMPARE(form.findChild<QDoubleSpinBox *>(QStringLiteral("paymentsMadeSpin"))->value(),
                 77000.0);
        QCOMPARE(form.findChild<QDoubleSpinBox *>(QStringLiteral("debtSpin"))->value(),
                 89450.0);
        QCOMPARE(form.findChild<QDoubleSpinBox *>(QStringLiteral("refinancingAmountSpin"))->value(),
                 89450.0);
        QCOMPARE(form.findChild<QDoubleSpinBox *>(QStringLiteral("refinancingInterestRateSpin"))->value(),
                 3.0);
        QCOMPARE(form.findChild<QDoubleSpinBox *>(
                 QStringLiteral("refinancingTotalAmpuntSpin"))->value(), 0.0);

        form.findChild<QSpinBox *>(QStringLiteral("refinancingMonthsSpin"))->setValue(2);
        form.findChild<QPushButton *>(QStringLiteral("calculateProjectionButton"))->click();
        QCOMPARE(table->model()->rowCount(), 2);
        QVERIFY(form.findChild<QDoubleSpinBox *>(
                QStringLiteral("refinancingTotalAmpuntSpin"))->value() > 0.0);
        QCOMPARE(form.findChild<QDoubleSpinBox *>(QStringLiteral("finalPriceSpin"))->value(),
             175000.0);
        const application::SaleRefinancingDto request = form.refinancingForm();
        QCOMPARE(request.saleFolio, 88);
        QCOMPARE(request.installments.size(), 2);
        QCOMPARE(request.refinancingAmount, 89450.0);
        QCOMPARE(request.paymentsMade, 77000.0);
    }

    void completeDetailsButtonShowsSavedSaleReadOnly()
    {
        application::CommercialSaleRegistrationDetailsDto saved;
        saved.folio = 456;
        saved.registration.vehicleFolio = 75;
        saved.registration.saleDate = QDate(2026, 8, 14);
        saved.registration.paymentType = domain::PaymentType::Credito;
        saved.registration.subtotal = 200000.0;
        saved.registration.iva = 32000.0;
        saved.registration.totalAmount = 232000.0;
        saved.registration.observations = QStringLiteral("Operación de prueba");
        saved.registration.buyer.fullName = QStringLiteral("María Pérez");
        saved.registration.buyer.nationalId = QStringLiteral("INE-123");
        saved.registration.buyer.streetAddress = QStringLiteral("Calle Norte 12");
        saved.registration.buyer.phone = QStringLiteral("5551234567");
        saved.vehicle.folio = 75;
        saved.vehicle.brandName = QStringLiteral("Nissan");
        saved.vehicle.model = QStringLiteral("Versa");
        saved.vehicle.yearModel = 2024;
        saved.vendor.displayName = QStringLiteral("Vendedor Uno");
        saved.vendor.username = QStringLiteral("vendedor");
        application::SaleFinancingDto financing;
        financing.downPayment = 50000.0;
        financing.amountToFinance = 182000.0;
        financing.interestRatePercent = 8.5;
        financing.monthsTerm = 12;
        financing.finalPrice = 250000.0;
        application::SaleBuyerDto guarantor;
        guarantor.fullName = QStringLiteral("Aval de Prueba");
        guarantor.nationalId = QStringLiteral("AVAL-456");
        financing.guarantor = guarantor;
        application::SaleInstallmentDto installment;
        installment.number = 1;
        installment.dueDate = QDate(2026, 9, 14);
        installment.expectedAmount = 18000.0;
        financing.installments << installment;
        saved.registration.financing = financing;

        FakeCommercialReader reader;
        reader.registrationDetails = saved;
        application::CommercialService service(reader, reader);
        InlineTaskRunner runner;
        MainWindow window;
        window.setSaleDetailsFactory([&service, &runner](QWidget *parent, int folio) {
            auto *summary = new SaleDetails(domain::UserRole::SalesAgent, parent);
            auto *presenter = new presentation::CommercialSaleDetailsPresenter(
                *summary, service, runner, folio, domain::UserRole::SalesAgent, summary);
            summary->bind(*presenter);
            presenter->load();
            return summary;
        });
        auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("mainContentStack"));
        QVERIFY(stack);
        emit window.commercialView().fullSaleDetailsRequested(saved.folio);

        QTRY_COMPARE(reader.registrationDetailReads, 1);
        auto *fullDetailsPage = stack->currentWidget();
        QCOMPARE(fullDetailsPage->objectName(), QStringLiteral("fullSaleDetailsPage"));
        auto *summary = stack->findChild<SaleDetails *>();
        QVERIFY(summary);
        auto *form = fullDetailsPage->findChild<SaleDetailsView *>(
            QStringLiteral("fullSaleDetailsView"));
        QVERIFY(form);
        auto *goBackButton = fullDetailsPage->findChild<QPushButton *>(
            QStringLiteral("goBackButton"));
        QVERIFY(goBackButton && !goBackButton->isHidden());
        QVERIFY(fullDetailsPage->findChild<QPushButton *>(QStringLiteral("cancelButton"))->isHidden());
        QVERIFY(fullDetailsPage->findChild<QPushButton *>(QStringLiteral("saveButton"))->isHidden());
        auto *reprintButton = fullDetailsPage->findChild<QPushButton *>(
            QStringLiteral("printContractButton"));
        QVERIFY(reprintButton && !reprintButton->isHidden() && reprintButton->isEnabled());
        QCOMPARE(reprintButton->text(), QStringLiteral("Reimprimir contrato"));
        QCOMPARE(form->findChild<QLineEdit *>(QStringLiteral("folioEdit"))->text(),
                 QStringLiteral("456"));
        QCOMPARE(form->findChild<QLineEdit *>(QStringLiteral("buyerEdit"))->text(),
                 QStringLiteral("María Pérez"));
        QCOMPARE(form->findChild<QLineEdit *>(QStringLiteral("gNameEdit"))->text(),
                 QStringLiteral("Aval de Prueba"));
        QCOMPARE(form->findChild<QDateEdit *>(QStringLiteral("dateEdit"))->date(),
                 QDate(2026, 8, 14));
        QCOMPARE(form->findChild<QDoubleSpinBox *>(QStringLiteral("totalSpin"))->value(),
                 232000.0);
        QCOMPARE(form->findChild<QTableView *>(QStringLiteral("paymentsTable"))->model()->rowCount(),
                 1);
        QVERIFY(form->findChild<QLineEdit *>(QStringLiteral("buyerEdit"))->isReadOnly());
        QVERIFY(form->findChild<QDateEdit *>(QStringLiteral("dateEdit"))->isReadOnly());
        QVERIFY(form->findChild<QDoubleSpinBox *>(QStringLiteral("totalSpin"))->isReadOnly());
        QVERIFY(!form->findChild<QComboBox *>(QStringLiteral("paymentTypeCombo"))->isEnabled());
        QVERIFY(form->findChild<QPushButton *>(
                     QStringLiteral("calculateProjectionButton"))->isHidden());

        goBackButton->click();
        QTRY_COMPARE(stack->currentWidget(),
                     static_cast<QWidget *>(&window.commercialView()));
        QTRY_VERIFY(!stack->findChild<SaleDetails *>());
    }

    void fullDetailsFromSaleSummaryReturnsToCommercial()
    {
        FakeCommercialReader reader;
        application::CommercialService service(reader, reader);
        InlineTaskRunner runner;
        MainWindow window;
        window.setSaleDetailsFactory([&service, &runner](QWidget *parent, int folio) {
            auto *summary = new SaleDetails(domain::UserRole::SalesAgent, parent);
            auto *presenter = new presentation::CommercialSaleDetailsPresenter(
                *summary, service, runner, folio, domain::UserRole::SalesAgent, summary);
            summary->bind(*presenter);
            presenter->load();
            return summary;
        });
        auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("mainContentStack"));
        QVERIFY(stack);

        emit window.commercialView().saleDetailsRequested(42);
        QTRY_VERIFY(qobject_cast<SaleDetails *>(stack->currentWidget()));
        auto *summary = qobject_cast<SaleDetails *>(stack->currentWidget());
        QVERIFY(summary);
        application::CommercialSaleRegistrationDetailsDto saved;
        saved.folio = 42;
        emit summary->fullSaleDetailsLoaded(saved);

        QTRY_COMPARE(stack->currentWidget()->objectName(),
                     QStringLiteral("fullSaleDetailsPage"));
        auto *goBackButton = stack->currentWidget()->findChild<QPushButton *>(
            QStringLiteral("goBackButton"));
        QVERIFY(goBackButton);
        goBackButton->click();
        QTRY_COMPARE(stack->currentWidget(), static_cast<QWidget *>(&window.commercialView()));
        QTRY_VERIFY(!stack->findChild<SaleDetails *>());
    }

    void collectionFolioOpensSaleDetailsAndBackReturnsToCommercial()
    {
        MainWindow window;
        int openedFolio = -1;
        window.setSaleDetailsFactory([&openedFolio](QWidget *parent, int folio) {
            openedFolio = folio;
            return new SaleDetails(domain::UserRole::Admin, parent);
        });

        auto *stack = window.findChild<QStackedWidget *>(QStringLiteral("mainContentStack"));
        QVERIFY(stack);
        CommercialMainView &commercial = window.commercialView();
        stack->setCurrentWidget(&commercial);

        emit commercial.saleDetailsRequested(42);
        QTRY_VERIFY(stack->currentWidget() != &commercial);
        QCOMPARE(openedFolio, 42);
        auto *details = qobject_cast<SaleDetails *>(stack->currentWidget());
        QVERIFY(details);

        auto *back = details->findChild<QPushButton *>(QStringLiteral("backButton"));
        QVERIFY(back);
        back->click();
        QTRY_COMPARE(stack->currentWidget(), static_cast<QWidget *>(&commercial));
    }
};

QTEST_MAIN(TstCommercialView)
#include "tst_commercialview.moc"
