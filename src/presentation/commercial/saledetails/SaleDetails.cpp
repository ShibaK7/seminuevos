#include "presentation/commercial/saledetails/SaleDetails.h"
#include "ui_SaleDetails.h"

#include "presentation/commercial/saledetails/dialogpayment/dialogpayment.h"
#include "presentation/commercial/saledetails/dialogpayment/extraordinarypaymentdialog.h"
#include "presentation/commercial/saledetails/saledetailspresenter.h"
#include "presentation/common/forms/formsupport.h"

#include <QAction>
#include <QComboBox>
#include <QFrame>
#include <QHeaderView>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QStringList>
#include <QTableWidgetItem>
#include <QtMath>
#include <QLocale>
#include <QWidget>

#include <algorithm>

namespace {

QString money(double amount)
{
    return QLocale(QLocale::Spanish, QLocale::Mexico)
        .toCurrencyString(amount, QStringLiteral("$"), 2);
}

QString displayDate(const QDate &date)
{
    return date.isValid() ? date.toString(QStringLiteral("dd/MM/yyyy")) : QString();
}

bool isRecordedPayment(const application::CommercialPaymentDto &payment)
{
    return payment.paidDate.isValid() && payment.paidAmount != 0.0;
}

bool isRefinancingPayment(const application::CommercialPaymentDto &payment) {
    return payment.status == "Refinanciado";
}

bool hasAppliedCharge(const application::CommercialPaymentDto &payment)
{
    return payment.paidAmount != 0.0;
}

bool scheduledBefore(const application::CommercialPaymentDto &left,
                     const application::CommercialPaymentDto &right)
{
    if (left.scheduledDate.isValid() != right.scheduledDate.isValid())
        return left.scheduledDate.isValid();
    if (left.scheduledDate.isValid() && left.scheduledDate != right.scheduledDate)
        return left.scheduledDate < right.scheduledDate;
    if (left.installmentNumber == 0 && right.installmentNumber != 0)
        return false;
    if (right.installmentNumber == 0 && left.installmentNumber != 0)
        return true;
    if (left.installmentNumber != right.installmentNumber)
        return left.installmentNumber < right.installmentNumber;
    return left.folio < right.folio;
}

const application::CommercialPaymentDto *nextNormalPayment(
    const application::CommercialSaleDetailsDto &details)
{
    const application::CommercialPaymentDto *next = nullptr;
    for (const application::CommercialPaymentDto &payment : details.payments) {
        if (payment.paidDate.isValid() || hasAppliedCharge(payment))
            continue;
        if (!next || scheduledBefore(payment, *next))
            next = &payment;
    }
    return next;
}

int nextPaymentNumber(const application::CommercialSaleDetailsDto &details)
{
    return static_cast<int>(std::count_if(
               details.payments.cbegin(), details.payments.cend(),
               isRecordedPayment))
           + 1;
}

enum PaymentFilterState {
    FilterAll = 0,
    FilterPending,
    FilterPartial,
    FilterPaid,
    FilterEarly,
};

int paymentFilterState(const application::CommercialPaymentDto &payment)
{
    if (payment.status == QStringLiteral("Adelantado"))
        return FilterEarly;
    if (payment.isPartial || payment.status == QStringLiteral("Parcial"))
        return FilterPartial;
    if (isRecordedPayment(payment) || payment.status == QStringLiteral("Pagado"))
        return FilterPaid;
    return FilterPending;
}

enum PaymentColumn {
    ColLetter = 0,
    ColStatus,
    ColPaymentMethod,
    ColScheduledDate,
    ColPaidDate,
    ColMonthlyPayment,
    ColSaldoInsoluto,
    ColExpectedAmount,
    ColCapital,
    ColInterest,
    ColInterestVat,
    ColAdditionalInterest,
    ColBalance,
    ColNotes,
};

int visibleColumn(PaymentColumn column, bool showInterestVat)
{
    return !showInterestVat && column > ColInterest ? column - 1 : column;
}

} // namespace

SaleDetails::SaleDetails(domain::UserRole role, QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::SaleDetails)
    , m_role(role)
{
    ui->setupUi(this);
    for (QFrame *card : {ui->paymentsCard, ui->saleCard, ui->paymentScheduleCard}) {
        card->setObjectName(QStringLiteral("cardPanel"));
        formsupport::applyFloatingShadow(card);
    }

    ui->saleFolioValue->setText(QStringLiteral("—"));
    ui->vehicleValue->setText(QStringLiteral("—"));
    ui->saleDateValue->setText(QStringLiteral("—"));
    ui->buyerValue->setText(QStringLiteral("—"));
    ui->errorLabel->hide();

    const bool isAdministrator = m_role == domain::UserRole::Admin;
    // El rol de la sesión controla la disponibilidad de las opciones administrativas.
    ui->updateFinancingButton->setVisible(isAdministrator);
    ui->paymentsTable->setColumnCount(11);
    /*QPalette palete = ui->paymentsTable->palette();
    palete.setColor(QPalette::Base, QColor("#f9f9f9"));          // Fila normal
    palete.setColor(QPalette::AlternateBase, QColor("#e0f2fe")); // Fila alterna
    palete.setColor(QPalette::Highlight, QColor("#3b82f6"));     // Fondo seleccionado
    palete.setColor(QPalette::HighlightedText, QColor("#ffffff")); // Texto seleccionado
    ui->paymentsTable->setPalette(palete);*/
    ui->paymentsTable->setProperty("class", QStringLiteral("data-table"));
    ui->paymentsTable->verticalHeader()->setVisible(false);
    ui->paymentsTable->setAlternatingRowColors(true);
    ui->paymentsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->paymentsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    ui->paymentsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui->paymentsTable->setSortingEnabled(false);
    ui->paymentsTable->setWordWrap(true);
    ui->paymentsFilterCombo->setProperty("class", QStringLiteral("filterCombo"));
    ui->paymentsFilterCombo->addItem(QStringLiteral("Todos"), FilterAll);
    ui->paymentsFilterCombo->addItem(QStringLiteral("Pendiente"), FilterPending);
    ui->paymentsFilterCombo->addItem(QStringLiteral("Parcial"), FilterPartial);
    ui->paymentsFilterCombo->addItem(QStringLiteral("Pagado"), FilterPaid);
    ui->paymentsFilterCombo->addItem(QStringLiteral("Adelantado"), FilterEarly);
    auto *header = ui->paymentsTable->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::ResizeToContents);
    header->setStretchLastSection(true);

    ui->addPaymentButton->setIcon(QIcon(QStringLiteral(":/icons/plus.png")));
    ui->printButton->setIcon(QIcon(QStringLiteral(":/icons/printer.png")));
    ui->paymentsTable->setContextMenuPolicy(Qt::CustomContextMenu);

    connect(ui->backButton, &QPushButton::clicked, this, &SaleDetails::returnToCommercial);
    connect(ui->detailsCompleteButton, &QPushButton::clicked,
            this, &SaleDetails::onFullDetailsRequested);
    connect(ui->updateFinancingButton, &QPushButton::clicked,
            this, &SaleDetails::onUpdateFinancingRequested);
    connect(ui->addPaymentButton, &QPushButton::clicked,
            this, &SaleDetails::onAddPaymentRequested);
    connect(ui->printButton, &QPushButton::clicked, this, &SaleDetails::onPrintRequested);
    connect(ui->paymentsFilterCombo, &QComboBox::currentIndexChanged,
            this, &SaleDetails::applyPaymentFilter);
    connect(ui->paymentsTable, &QTableWidget::itemDoubleClicked,
            this, [this](QTableWidgetItem *item) {
                if (item)
                    onPaymentRowDoubleClicked(item->row());
            });
    connect(ui->paymentsTable, &QTableWidget::customContextMenuRequested,
            this, [this, isAdministrator](const QPoint &position) {
                const int row = ui->paymentsTable->rowAt(position.y());
                if (row < 0)
                    return;
                const QTableWidgetItem *letter = ui->paymentsTable->item(row, ColLetter);
                if (!letter)
                    return;

                const int paymentFolio = letter->data(Qt::UserRole).toInt();
                const auto payment = std::find_if(
                    m_saleDetails.payments.cbegin(), m_saleDetails.payments.cend(),
                    [paymentFolio](const application::CommercialPaymentDto &item) {
                        return item.folio == paymentFolio;
                    });
                if (payment == m_saleDetails.payments.cend())
                    return;

                QMenu menu(this);
                QAction *waivedAction = nullptr;
                if (isAdministrator) {
                    waivedAction = menu.addAction(QStringLiteral("Condonado"));
                    waivedAction->setCheckable(true);
                    waivedAction->setChecked(payment->waived);
                }
                QAction *receiptAction = nullptr;
                if (isRecordedPayment(*payment)) {
                    receiptAction = menu.addAction(QStringLiteral("Guardar recibo de cobro"));
                    const application::CommercialPaymentDto receiptPayment = *payment;
                    connect(receiptAction, &QAction::triggered, this,
                            [this, receiptPayment] {
                                emit paymentReceiptRequested(receiptPayment);
                            });
                }
                if (menu.actions().isEmpty())
                    return;
                menu.exec(ui->paymentsTable->viewport()->mapToGlobal(position));
                if (waivedAction && waivedAction->isChecked() != payment->waived)
                    emit paymentWaiverChanged(paymentFolio, waivedAction->isChecked());
            });
}

SaleDetails::~SaleDetails()
{
    delete m_presenter;
    delete ui;
}

void SaleDetails::bind(presentation::CommercialSaleDetailsPresenter &presenter)
{
    m_presenter = &presenter;
    connect(this, &SaleDetails::fullDetailsRequested,
            &presenter, &presentation::CommercialSaleDetailsPresenter::loadFullDetails);
    connect(this, &SaleDetails::paymentWaiverChanged,
            &presenter, &presentation::CommercialSaleDetailsPresenter::setPaymentWaived);
    connect(this, &SaleDetails::paymentEntryRequested,
            &presenter, &presentation::CommercialSaleDetailsPresenter::loadNextPaymentEntry);
    connect(this, &SaleDetails::paymentEntrySubmitted,
            &presenter, &presentation::CommercialSaleDetailsPresenter::recordPayment);
}

void SaleDetails::requestFullDetails()
{
    emit fullDetailsRequested();
}

void SaleDetails::reload()
{
    if (m_presenter)
        m_presenter->load();
}

void SaleDetails::showSaleDetails(const application::CommercialSaleDetailsDto &details)
{
    m_saleDetails = details;
    const bool showInterestVat = details.vehicleAcquired;
    QStringList paymentHeaders = {
        QStringLiteral("No"), QStringLiteral("Estatus"),
        QStringLiteral("Forma de pago"),
        QStringLiteral("Fecha programada"), QStringLiteral("Fecha de pago"),
        QStringLiteral("Cobro Realizado"), QStringLiteral("Saldo Insoluto"),
        QStringLiteral("Monto esperado"),
        QStringLiteral("Abono al capital"),
        QStringLiteral("Pago de intereses")
    };
    if (showInterestVat)
        paymentHeaders << QStringLiteral("IVA de intereses");
    paymentHeaders << QStringLiteral("Interes adicional")
                   << QStringLiteral("Saldo")
                   << QStringLiteral("Notas");
    ui->paymentsTable->setColumnCount(paymentHeaders.size());
    ui->paymentsTable->setHorizontalHeaderLabels(paymentHeaders);

    ui->saleFolioValue->setText(QString::number(details.folio));
    ui->vehicleValue->setText(details.vehicleName);
    ui->saleDateValue->setText(displayDate(details.saleDate));
    ui->buyerValue->setText(details.buyerName);

    ui->totalValue->setText(money(details.totalAmount));
    ui->downPaymentValue->setText(money(details.downPayment));
    ui->amountToFinanceValue->setText(money(details.amountToFinance));
    ui->paidValue->setText(money(details.paidAmount));
    ui->capitalPaidValue->setText(money(details.capitalPaid));
    ui->interestPaidValue->setText(money(details.interestPaid));
    ui->ivaInterestPaidValue->setText(money(details.interestIvaPaid));
    ui->extraInterestPaidValue->setText(money(details.additionalInterestPaid));
    ui->originalDueValue->setText(money(details.originalDueAmount));
    ui->balanceDueValue->setText(money(details.balanceDue));
    const auto realizedPaymentCount = std::count_if(
        details.payments.cbegin(), details.payments.cend(), isRecordedPayment);
    const qsizetype remainingPaymentCount = details.payments.size() - realizedPaymentCount;
    ui->paymentsTitle->setText(
        QStringLiteral("Pagos realizados (%1) | Restantes (%2)")
            .arg(realizedPaymentCount)
            .arg(remainingPaymentCount));

    QList<application::CommercialPaymentDto> sortedPayments = details.payments;
    //std::stable_sort(sortedPayments.begin(), sortedPayments.end(), scheduledBefore);
    ui->updateFinancingButton->setVisible(
        m_role == domain::UserRole::Admin && details.expectedInstallments > 0
        && details.balanceDue > 0.0);

    ui->paymentsTable->setRowCount(sortedPayments.size());
    // Cada saldo insoluto parte del saldo final de la fila anterior; el cargo
    // tardío capitalizado sólo se suma en la fila del pago parcial atrasado.
    double outstandingBalance = details.amountToFinance;
    bool hasRecalculatedAfterLatePayment = false;
    for (qsizetype row = 0; row < sortedPayments.size(); ++row) {
        const application::CommercialPaymentDto &payment = sortedPayments.at(row);
        const auto setText = [this, row](int column, const QString &text) {
            ui->paymentsTable->setItem(row, column, new QTableWidgetItem(text));
        };
        const bool isRefinancing = isRefinancingPayment(payment);
        const bool paymentAlreadyDated = payment.paidDate.isValid();
        const bool latePartialPayment =
            payment.isPartial && payment.scheduledDate.isValid()
            && paymentAlreadyDated && payment.paidDate > payment.scheduledDate;
        const double capitalizedLateFee = latePartialPayment ? payment.lateFee : 0.0;
        const double displayedOutstandingBalance = paymentAlreadyDated
            ? qMax(0.0, payment.remainingBalance + payment.capitalAllocation
                            - capitalizedLateFee)
            : hasRecalculatedAfterLatePayment
                ? qMax(0.0, payment.remainingBalance + payment.capitalAllocation)
            : outstandingBalance;
        setText(ColLetter, isRecordedPayment(payment)
                               ? QString::number(payment.installmentNumber)
                               : QString());
        ui->paymentsTable->item(row, ColLetter)->setData(Qt::UserRole, payment.folio);
        ui->paymentsTable->item(row, ColLetter)->setData(
            Qt::UserRole + 1, displayedOutstandingBalance);
        ui->paymentsTable->item(row, ColLetter)->setData(
            Qt::UserRole + 2, paymentFilterState(payment));
        setText(ColStatus, payment.isExtraordinary
                       ? QStringLiteral("Extraordinario · %1").arg(payment.status)
                       : payment.status);
        setText(ColPaymentMethod, payment.paymentMethod);
        setText(ColScheduledDate, displayDate(payment.scheduledDate));
        setText(ColPaidDate, displayDate(payment.paidDate));
        setText(ColMonthlyPayment, money(payment.paidAmount));
        setText(ColSaldoInsoluto, money(displayedOutstandingBalance));
        outstandingBalance = qMax(
            0.0, qRound64((outstandingBalance - payment.capitalAllocation
                           + capitalizedLateFee) * 100.0) / 100.0);
        setText(ColExpectedAmount, money(payment.expectedAmount));
        setText(ColCapital, money(payment.capitalAllocation));
        setText(ColInterest, money(payment.interestAllocation));
        if (showInterestVat)
            setText(ColInterestVat,
                    money(payment.hasInterestIvaAllocation
                              ? payment.interestIvaAllocation
                              : qRound64(payment.interestAllocation * 0.16 * 100.0)
                                    / 100.0));
        setText(visibleColumn(ColAdditionalInterest, showInterestVat), money(payment.lateFee));
        setText(visibleColumn(ColBalance, showInterestVat), money(payment.remainingBalance));
        auto *notes = new QTableWidgetItem(payment.notes);
        notes->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        ui->paymentsTable->setItem(
            row, visibleColumn(ColNotes, showInterestVat), notes);
        hasRecalculatedAfterLatePayment =
            hasRecalculatedAfterLatePayment || latePartialPayment;

        if (isRefinancing) {
            for (int column = 0; column < ui->paymentsTable->columnCount(); ++column) {
                auto *item = ui->paymentsTable->item(row, column);
                if (!item)
                    continue;
                item->setBackground(QColor("#FDECEC"));
                //item->setForeground(QColor("#B91C1C"));
                item->setFlags(item->flags()
                               & ~Qt::ItemIsEnabled
                               & ~Qt::ItemIsSelectable
                               & ~Qt::ItemIsEditable);
            }
        }
    }
    ui->paymentsTable->resizeRowsToContents();
    applyPaymentFilter();

    ui->errorLabel->clear();
    ui->errorLabel->hide();
}

void SaleDetails::showSaleDetailsError(const QString &message)
{
    ui->errorLabel->setText(QStringLiteral("No se pudo cargar el detalle de la venta: %1")
                                .arg(message));
    ui->errorLabel->show();
}

void SaleDetails::applyPaymentFilter()
{
    const int filter = ui->paymentsFilterCombo->currentData().toInt();
    for (int row = 0; row < ui->paymentsTable->rowCount(); ++row) {
        const QTableWidgetItem *letter = ui->paymentsTable->item(row, ColLetter);
        const int state = letter ? letter->data(Qt::UserRole + 2).toInt() : FilterPending;
        ui->paymentsTable->setRowHidden(row, filter != FilterAll && state != filter);
    }
}

void SaleDetails::showNextPaymentEntry(
    const application::CommercialPaymentLookupResultDto &result)
{
    if (!result.found) {
        QMessageBox::information(this, QStringLiteral("Agregar pago"),
                                 QStringLiteral("No hay cuotas pendientes de pago para esta venta."));
        return;
    }

    bool paymentFoundInTable = false;
    for (int row = 0; row < ui->paymentsTable->rowCount(); ++row) {
        const QTableWidgetItem *letter = ui->paymentsTable->item(row, ColLetter);
        if (letter && letter->data(Qt::UserRole).toInt() == result.payment.folio) {
            paymentFoundInTable = true;
            break;
        }
    }
    if (!paymentFoundInTable) {
        showSaleDetailsError(
            QStringLiteral("No se encontró la mensualidad pendiente en la tabla. Actualiza el detalle e inténtalo nuevamente."));
        return;
    }

    openPaymentDialog(result.payment, nextPaymentNumber(m_saleDetails));
}

void SaleDetails::openPaymentDialog(
    const application::CommercialPaymentDto &payment, int paymentNumber)
{
    DialogPayment dialog(payment, paymentNumber, m_role == domain::UserRole::Admin, this);
    m_paymentDialog = &dialog;
    connect(&dialog, &DialogPayment::submitted,
            this, &SaleDetails::paymentEntrySubmitted);
    dialog.exec();
    m_paymentDialog = nullptr;
}

void SaleDetails::paymentEntrySaved(int saleFolio, int installmentNumber)
{
    if (m_paymentDialog)
        m_paymentDialog->saveReceiptFromDatabase(saleFolio, installmentNumber);
}

void SaleDetails::extraordinaryPaymentSaved(
    const application::CommercialPaymentDto &payment)
{
    if (m_extraordinaryPaymentDialog)
        m_extraordinaryPaymentDialog->finishSave();
    emit extraordinaryPaymentReceiptRequested(payment);
}

void SaleDetails::showPaymentEntrySaveError(const QString &message)
{
    if (m_extraordinaryPaymentDialog)
        m_extraordinaryPaymentDialog->showSaveError(message);
    else if (m_paymentDialog)
        m_paymentDialog->showSaveError(message);
    else
        showSaleDetailsError(message);
}

void SaleDetails::showFullSaleDetails(
    const application::CommercialSaleRegistrationDetailsDto &details)
{
    emit fullSaleDetailsLoaded(details);
}

void SaleDetails::onFullDetailsRequested()
{
    emit fullDetailsRequested();
}

void SaleDetails::onUpdateFinancingRequested()
{
    emit refinancingRequested();
}

void SaleDetails::onAddPaymentRequested()
{
    const int row = ui->paymentsTable->currentRow();
    if (row < 0) {
        QMessageBox::information(this, QStringLiteral("Pago extraordinario"),
                                 QStringLiteral("Selecciona una mensualidad de la tabla."));
        return;
    }

    const QTableWidgetItem *letter = ui->paymentsTable->item(row, ColLetter);
    const int paymentFolio = letter ? letter->data(Qt::UserRole).toInt() : -1;
    const auto selected = std::find_if(
        m_saleDetails.payments.cbegin(), m_saleDetails.payments.cend(),
        [paymentFolio](const application::CommercialPaymentDto &item) {
            return item.folio == paymentFolio;
        });
    if (selected == m_saleDetails.payments.cend()) {
        QMessageBox::warning(this, QStringLiteral("Pago extraordinario"),
                             QStringLiteral("No se encontraron los datos de la mensualidad seleccionada."));
        return;
    }
    if (selected->paidDate.isValid()) {
        QMessageBox::information(this, QStringLiteral("Pago extraordinario"),
                                 QStringLiteral(
                                     "La mensualidad seleccionada ya se encuentra pagada. No es posible agregar un pago extraordinario"));
        return;
    }

    const application::CommercialPaymentDto *latestPending = nullptr;
    for (const application::CommercialPaymentDto &payment : m_saleDetails.payments) {
        if (payment.paidDate.isValid())
            continue;
        if (!latestPending || payment.scheduledDate > latestPending->scheduledDate
            || (payment.scheduledDate == latestPending->scheduledDate
                && payment.folio > latestPending->folio)) {
            latestPending = &payment;
        }
    }
    if (!latestPending) {
        QMessageBox::information(this, QStringLiteral("Pago extraordinario"),
                                 QStringLiteral("No existen mensualidades pendientes elegibles."));
        return;
    }
    if (latestPending->folio != selected->folio) {
        QMessageBox::information(
            this, QStringLiteral("Pago extraordinario"),
            QStringLiteral(
                "Únicamente se permite realizar un pago extraordinario sobre la última mensualidad pendiente."));
        return;
    }

    const double outstandingBalance =
        letter->data(Qt::UserRole + 1).toDouble();
    if (outstandingBalance <= 0.0) {
        QMessageBox::information(this, QStringLiteral("Pago extraordinario"),
                                 QStringLiteral("La mensualidad no tiene saldo insoluto disponible."));
        return;
    }

    ExtraordinaryPaymentDialog dialog(
        *selected, nextPaymentNumber(m_saleDetails), outstandingBalance, this);
    m_extraordinaryPaymentDialog = &dialog;
    connect(&dialog, &ExtraordinaryPaymentDialog::submitted,
            m_presenter, &presentation::CommercialSaleDetailsPresenter::
                              recordExtraordinaryPayment);
    dialog.exec();
    m_extraordinaryPaymentDialog = nullptr;
}

void SaleDetails::onPaymentRowDoubleClicked(int row)
{
    const QTableWidgetItem *letter = ui->paymentsTable->item(row, ColLetter);
    const int paymentFolio = letter ? letter->data(Qt::UserRole).toInt() : -1;
    const auto payment = std::find_if(
        m_saleDetails.payments.cbegin(), m_saleDetails.payments.cend(),
        [paymentFolio](const application::CommercialPaymentDto &item) {
            return item.folio == paymentFolio;
        });
    if (payment == m_saleDetails.payments.cend()) {
        QMessageBox::warning(this, QStringLiteral("Agregar pago"),
                             QStringLiteral("No se encontraron los datos del pago seleccionado."));
        return;
    }
    if (isRecordedPayment(*payment)) {
        QMessageBox::information(this, QStringLiteral("Agregar pago"),
                                 QStringLiteral("Este pago ya fue registrado"));
        return;
    }

    const application::CommercialPaymentDto *next = nextNormalPayment(m_saleDetails);
    if (!next || next->folio != payment->folio) {
        QMessageBox::information(
            this, QStringLiteral("Agregar pago"),
            QStringLiteral(
                "Para poder registrar el pago normal, se debe realizar el pago sobre la mensualidad pendiente más próxima"));
        return;
    }

    application::CommercialPaymentLookupResultDto result;
    result.payment = *payment;
    result.found = true;
    openPaymentDialog(result.payment, nextPaymentNumber(m_saleDetails));
}

void SaleDetails::onPrintRequested()
{
    const int row = ui->paymentsTable->currentRow();
    if (row < 0) {
        QMessageBox::information(this, QStringLiteral("Pago"),
                                 QStringLiteral("Selecciona un pago de la tabla."));
        return;
    }

    const QTableWidgetItem *letter = ui->paymentsTable->item(row, ColLetter);
    const int paymentFolio = letter ? letter->data(Qt::UserRole).toInt() : -1;
    const auto payment = std::find_if(
        m_saleDetails.payments.cbegin(), m_saleDetails.payments.cend(),
        [paymentFolio](const application::CommercialPaymentDto &item) {
            return item.folio == paymentFolio;
        });
    if (payment == m_saleDetails.payments.cend()) {
        QMessageBox::warning(this, QStringLiteral("Guardar pagaré"),
                             QStringLiteral("No se encontraron los datos del pago seleccionado."));
        return;
    }

    emit paymentPrintRequested(m_saleDetails, *payment);
}
