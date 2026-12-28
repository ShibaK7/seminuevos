#include "saledetailsview.h"
#include "adapters/contract/paymentnotetemplate.h"
#include "adapters/contract/promissorynoteprinter.h"
#include "application/commercial/services/refinancingcalculator.h"
#include "domain/common/value_objects/enums.h"
#include "presentation/commercial/registration/extrapaymentdialog.h"
#include "presentation/common/forms/formsupport.h"
#include "ui_saledetailsview.h"

#include <QCompleter>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDesktopServices>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFileDialog>
#include <QHeaderView>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QStringListModel>
#include <QTextEdit>
#include <QtMath>
#include <QUrl>

#include <algorithm>

SaleDetailsView::SaleDetailsView(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::SaleDetailsView)
{
    ui->setupUi(this);
    ui->dateEdit->setCalendarPopup(true);

    const auto setField = [](QWidget *widget, const QString &field) {
        widget->setProperty("field", field);
    };
    setField(ui->vehicleCombo, QStringLiteral("vehicle"));
    setField(ui->sellerBox, QStringLiteral("vendor"));
    setField(ui->buyerEdit, QStringLiteral("buyer.fullName"));
    setField(ui->residenceEdit, QStringLiteral("buyer.streetAddress"));
    setField(ui->suburbEdit, QStringLiteral("buyer.suburb"));
    setField(ui->localityEdit, QStringLiteral("buyer.locality"));
    setField(ui->stateEdit, QStringLiteral("buyer.state"));
    setField(ui->zipCodeEdit, QStringLiteral("buyer.postalCode"));
    setField(ui->phoneEdit, QStringLiteral("buyer.phone"));
    setField(ui->emailEdit, QStringLiteral("buyer.email"));
    setField(ui->identificationEdit, QStringLiteral("buyer.nationalId"));
    setField(ui->gNameEdit, QStringLiteral("guarantor.fullName"));
    setField(ui->gIdentificationEdit, QStringLiteral("guarantor.nationalId"));
    setField(ui->gResidenceEdit, QStringLiteral("guarantor.streetAddress"));
    setField(ui->gSuburbEdit, QStringLiteral("guarantor.suburb"));
    setField(ui->gLocalityEdit, QStringLiteral("guarantor.locality"));
    setField(ui->gStateEdit, QStringLiteral("guarantor.state"));
    setField(ui->gZipCodeEdit, QStringLiteral("guarantor.postalCode"));
    setField(ui->gTelephoneEdit, QStringLiteral("guarantor.phone"));
    setField(ui->gEmailEdit, QStringLiteral("guarantor.email"));
    setField(ui->downPaymentMethodCombo, QStringLiteral("downPaymentMethod"));
    formsupport::addFieldErrorLabels(this);

    for (QFrame *card : {ui->saleDetailsCard, ui->guarantorCard, ui->costCard, ui->financingCard, ui->refinancingCard, ui->paymentsCard}) {
        card->setObjectName(QStringLiteral("cardPanel"));
        formsupport::applyFloatingShadow(card);
    }

    ui->guarantorCard->setVisible(false);
    ui->financingCard->setVisible(false);
    ui->refinancingCard->setVisible(false);
    ui->paymentsCard->setVisible(false);
    ui->addExtraPaymentButton->setVisible(false);
    ui->ivaInterestDebtSpin->setVisible(false);

    for (QDoubleSpinBox *spin : {ui->subtotalSpin, ui->ivaSpin, ui->totalSpin, ui->maintenanceSpin,
                                 ui->salePriceSpin, ui->depositSpin, ui->financingSpin,
                                 ui->finalPriceSpin}) {
        spin->setDecimals(2);
        spin->setMaximum(9999999999.99);
        spin->setLocale(QLocale(QLocale::Spanish, QLocale::Mexico));
    }
    ui->salePriceSpin->setReadOnly(true);
    ui->finalPriceSpin->setReadOnly(true);
    ui->ivaSpin->setReadOnly(true);
    ui->totalSpin->setReadOnly(true);
    ui->monthsSpin->setMinimum(0);
    ui->monthsSpin->setMaximum(600);
    ui->interestRateSpin->setDecimals(2);
    ui->interestRateSpin->setRange(0.0, 1000.0);
    ui->interestRateSpin->setValue(3.0);
    for (QDoubleSpinBox *spin : {ui->paymentsMadeSpin, ui->debtSpin,
                                 ui->refinancingAmountSpin, ui->refinancingTotalAmpuntSpin,
                                 ui->refinancingInterestRateSpin}) {
        spin->setDecimals(2);
        spin->setMaximum(9999999999.99);
        spin->setLocale(QLocale(QLocale::Spanish, QLocale::Mexico));
    }
    ui->paymentsMadeSpin->setReadOnly(true);
    ui->debtSpin->setReadOnly(true);
    ui->refinancingTotalAmpuntSpin->setReadOnly(true);
    ui->refinancingCard->setVisible(false);

    auto *projectionModel = new QStandardItemModel(this);
    projectionModel->setHorizontalHeaderLabels({QStringLiteral("No."),
                                                 QStringLiteral("Fecha de pago"),
                                                 QStringLiteral("Saldo insoluto"),
                                                 QStringLiteral("Amortización"),
                                                 QStringLiteral("Interés"),
                                                 QStringLiteral("IVA de intereses"),
                                                 QStringLiteral("Pago mensual"),
                                                 QStringLiteral("Saldo")});
    ui->paymentsTable->setModel(projectionModel);
    ui->paymentsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    ui->paymentsTable->horizontalHeader()->setStretchLastSection(true);
    ui->paymentsTable->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    ui->paymentsTable->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    ui->paymentsTable->setTextElideMode(Qt::ElideNone);
    ui->paymentsTable->verticalHeader()->setVisible(false);
    ui->paymentsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui->printButton->setEnabled(false);
    ui->addExtraPaymentButton->setVisible(false);

    ui->dateEdit->setMaximumDate(QDate::currentDate());
    ui->dateEdit->setDate(QDate::currentDate());

    for (domain::PaymentType value : domain::allPaymentTypes())
        ui->paymentTypeCombo->addItem(domain::displayLabel(value), static_cast<int>(value));

    for (domain::PaymentMethod value : domain::allPaymentMethods())
        ui->paymentMethodCombo->addItem(domain::displayLabel(value), static_cast<int>(value));
    // Cómo se pagó el enganche: decide si entra a Caja Chica o a Banco. Sin
    // elegir hasta que el usuario lo diga.
    for (domain::PaymentMethod value : domain::allPaymentMethods())
        ui->downPaymentMethodCombo->addItem(domain::displayLabel(value), static_cast<int>(value));
    ui->downPaymentMethodCombo->setCurrentIndex(-1);

    ui->vehicleCombo->clear();
    ui->vehicleCombo->setEditable(true);
    ui->vehicleCombo->setInsertPolicy(QComboBox::NoInsert);
    if (ui->vehicleCombo->lineEdit()) {
        ui->vehicleCombo->lineEdit()->setPlaceholderText(QStringLiteral("Busca un vehículo por marca, modelo, placa o VIN"));
        ui->vehicleCombo->lineEdit()->installEventFilter(this);
    }
    ui->vehicleCombo->installEventFilter(this);
    ui->vehicleCombo->setCurrentIndex(-1);
    auto *vehicleModel = new QStringListModel(this);
    auto *vehicleCompleter = new QCompleter(vehicleModel, this);
    vehicleCompleter->setCaseSensitivity(Qt::CaseInsensitive);
    vehicleCompleter->setFilterMode(Qt::MatchContains);
    vehicleCompleter->setCompletionMode(QCompleter::PopupCompletion);
    vehicleCompleter->popup()->setProperty("class", QStringLiteral("autocomplete-popup"));
    vehicleCompleter->popup()->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    ui->vehicleCombo->setCompleter(vehicleCompleter);

    ui->sellerBox->setEditable(true);
    ui->sellerBox->setInsertPolicy(QComboBox::NoInsert);
    ui->sellerBox->setPlaceholderText(QStringLiteral("Busca un vendedor"));
    ui->sellerBox->installEventFilter(this);
    ui->sellerBox->lineEdit()->setPlaceholderText(QStringLiteral("Busca un vendedor"));
    auto *vendorModel = new QStringListModel(this);
    auto *vendorCompleter = new QCompleter(vendorModel, this);
    vendorCompleter->setCaseSensitivity(Qt::CaseInsensitive);
    vendorCompleter->setFilterMode(Qt::MatchContains);
    vendorCompleter->setCompletionMode(QCompleter::PopupCompletion);
    vendorCompleter->popup()->setProperty("class", QStringLiteral("autocomplete-popup"));
    vendorCompleter->popup()->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    ui->sellerBox->setCompleter(vendorCompleter);
    connect(ui->sellerBox->lineEdit(), &QLineEdit::textEdited, this,
            [this](const QString &text) {
                m_vendorId = -1;
                m_vendorDropdownRequested = false;
                emit vendorSearchRequested(text.trimmed());
            });
    connect(vendorCompleter, qOverload<const QString &>(&QCompleter::activated), this,
            [this](const QString &text) { selectVendor(text); });
    connect(ui->sellerBox, qOverload<int>(&QComboBox::activated), this,
            [this](int index) {
                if (index >= 0 && index < m_vendorMatches.size()) {
                    const auto &vendor = m_vendorMatches.at(index);
                    selectVendor(QStringLiteral("%1 (%2)").arg(vendor.displayName, vendor.username));
                }
            });
    connect(ui->vehicleCombo->lineEdit(), &QLineEdit::textEdited, this,
            [this](const QString &text) {
                resetVehicleSelection();
                m_vehicleDropdownRequested = false;
                const QString query = text.trimmed();
                if (query.isEmpty()) {
                    ui->vehicleCombo->setCurrentIndex(-1);
                    emit vehicleSearchRequested(QString());
                    return;
                }
                emit vehicleSearchRequested(query);
            });
    connect(vehicleCompleter, qOverload<const QString &>(&QCompleter::activated), this,
            [this](const QString &text) { selectVehicle(text); });
    connect(ui->vehicleCombo, qOverload<int>(&QComboBox::activated), this,
            [this](int index) {
                if (index >= 0 && index < m_vehicleMatches.size())
                    applyVehicle(m_vehicleMatches.at(index));
            });

    connect(ui->paymentTypeCombo, &QComboBox::currentIndexChanged, this,
            &SaleDetailsView::onPaymentTypeChanged);
    connect(ui->calculateProjectionButton, &QPushButton::clicked, this,
            &SaleDetailsView::calculatePaymentProjection);
        connect(ui->printButton, &QPushButton::clicked, this,
            &SaleDetailsView::printProjectedPromissoryNotes);
    connect(ui->depositSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this](double deposit) {
                const QSignalBlocker blocker(ui->financingSpin);
                ui->financingSpin->setValue(qMax(0.0, ui->salePriceSpin->value() - deposit));
                updateDepositLabel();
                invalidatePaymentProjection();
            });
    connect(ui->financingSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this](double financed) {
                const QSignalBlocker blocker(ui->depositSpin);
                ui->depositSpin->setValue(qMax(0.0, ui->salePriceSpin->value() - financed));
                updateDepositLabel();
                invalidatePaymentProjection();
            });
    connect(ui->ivaCheckBox, &QCheckBox::toggled, this, [this] {
        recalculateCostTotals();
    });
    connect(ui->subtotalSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this] { recalculateCostTotals(); });
    connect(ui->maintenanceCheckBox, &QCheckBox::toggled, this, [this] {
        recalculateCostTotals();
    });
    connect(ui->maintenanceSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this] { recalculateCostTotals(); });
    connect(ui->monthsSpin, qOverload<int>(&QSpinBox::valueChanged), this,
            [this] { invalidatePaymentProjection(); });
    connect(ui->interestRateSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this] { invalidatePaymentProjection(); });
        connect(ui->refinancingAmountSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this] { invalidatePaymentProjection(); });
        connect(ui->refinancingInterestRateSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this] { invalidatePaymentProjection(); });
        connect(ui->refinancingMonthsSpin, qOverload<int>(&QSpinBox::valueChanged), this,
            [this] { invalidatePaymentProjection(); });
    connect(ui->dateEdit, &QDateEdit::dateChanged, this,
            [this] { invalidatePaymentProjection(); });

    const auto configureLookup = [this](QLineEdit *edit, bool guarantor,
                                         QList<QCompleter *> &completers) {
        auto *model = new QStringListModel(this);
        auto *completer = new QCompleter(model, this);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
        completer->setFilterMode(Qt::MatchContains);
        completer->setCompletionMode(QCompleter::PopupCompletion);
        completer->popup()->setProperty("class", QStringLiteral("autocomplete-popup"));
        completer->popup()->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        edit->setCompleter(completer);
        completers << completer;
        connect(edit, &QLineEdit::textEdited, this, [this, guarantor](const QString &text) {
            if (guarantor)
                m_guarantorCounterpartyId = -1;
            else
                m_buyerCounterpartyId = -1;
            emit counterpartySearchRequested(text.trimmed(), guarantor);
        });
        connect(completer, qOverload<const QString &>(&QCompleter::activated), this,
                [this, guarantor](const QString &text) { selectCounterparty(text, guarantor); });
    };
    configureLookup(ui->buyerEdit, false, m_buyerCompleters);
    configureLookup(ui->identificationEdit, false, m_buyerCompleters);
    configureLookup(ui->gNameEdit, true, m_guarantorCompleters);
    configureLookup(ui->gIdentificationEdit, true, m_guarantorCompleters);
    emit vehicleSearchRequested(QString());
}

SaleDetailsView::~SaleDetailsView()
{
    delete ui;
}

bool SaleDetailsView::eventFilter(QObject *watched, QEvent *event)
{
    // Vehicle ComboBox dropdown
    if (watched == ui->vehicleCombo
        && event->type() == QEvent::MouseButtonPress
        && ui->vehicleCombo->lineEdit()->text().trimmed().isEmpty()) {

        m_vehicleDropdownRequested = true;
        emit vehicleSearchRequested(QString());
    }

    // Vehicle search input
    if (watched == ui->vehicleCombo->lineEdit()) {

        if (event->type() == QEvent::FocusIn
            && ui->vehicleCombo->lineEdit()->text().trimmed().isEmpty()) {

            m_vehicleDropdownRequested = true;
            emit vehicleSearchRequested(QString());

        } else if (event->type() == QEvent::MouseButtonPress
                   && ui->vehicleCombo->lineEdit()->text().trimmed().isEmpty()
                   && !m_vehicleMatches.isEmpty()) {

            auto *completer = ui->vehicleCombo->completer();
            completer->setCompletionPrefix(QString());
            completer->complete();
        }
    }

    // Vendor ComboBox dropdown
    if (watched == ui->sellerBox
        && event->type() == QEvent::MouseButtonPress) {

        m_vendorDropdownRequested = true;
        emit vendorSearchRequested(QString());
    }

    // Vendor search input
    if (watched == ui->sellerBox->lineEdit()
        && event->type() == QEvent::FocusIn
        && ui->sellerBox->lineEdit()->text().trimmed().isEmpty()) {

        m_vendorDropdownRequested = true;
        emit vendorSearchRequested(QString());
    }

    return QWidget::eventFilter(watched, event);
}

domain::PaymentType SaleDetailsView::selectedPaymentType() const
{
    return static_cast<domain::PaymentType>(ui->paymentTypeCombo->currentData().toInt());
}

void SaleDetailsView::onPaymentTypeChanged()
{
    const domain::PaymentType type = selectedPaymentType();
    const bool isCredit = type == domain::PaymentType::Credito;

    ui->guarantorCard->setVisible(isCredit);
    ui->financingCard->setVisible(isCredit);
    ui->paymentsCard->setVisible(isCredit);
    ui->printButton->setVisible(isCredit);
    ui->addExtraPaymentButton->setVisible(false);
    if (!isCredit)
        ui->printButton->setEnabled(false);
    if (isCredit) {
        ui->rightFormBottomVerticalSpacer->changeSize(20, 0, QSizePolicy::Ignored, QSizePolicy::Minimum);
        if (m_vehicleFolio > 0 && !m_financingInitialized) {
           initializeFinancingDefaults();
        }
    } else {
        ui->rightFormBottomVerticalSpacer->changeSize(20, 40, QSizePolicy::Expanding, QSizePolicy::Expanding);
    }
    ui->rightFormsLayout->invalidate();
}

void SaleDetailsView::initializeFinancingDefaults()
{
    const double salePrice = ui->totalSpin->value();
    ui->salePriceSpin->setValue(salePrice);
    ui->depositSpin->setMaximum(salePrice);
    ui->financingSpin->setMaximum(salePrice);
    {
        const QSignalBlocker depositBlocker(ui->depositSpin);
        const QSignalBlocker financingBlocker(ui->financingSpin);
        ui->depositSpin->setValue(qRound64(salePrice * 50.0) / 100.0);
        ui->financingSpin->setValue(salePrice - ui->depositSpin->value());
    }
    updateDepositLabel();
    ui->monthsSpin->setValue(12);
    ui->finalPriceSpin->setValue(0.0);
    ui->paymentsTable->model()->removeRows(0, ui->paymentsTable->model()->rowCount());
    m_projectionInstallments.clear();
    m_financingInitialized = true;
}

void SaleDetailsView::invalidatePaymentProjection()
{
    if (!m_refinancingMode)
        ui->finalPriceSpin->setValue(0.0);
    ui->refinancingTotalAmpuntSpin->setValue(0.0);
    ui->printButton->setEnabled(false);
    ui->addExtraPaymentButton->setVisible(false);
    if (ui->paymentsTable->model())
        ui->paymentsTable->model()->removeRows(0, ui->paymentsTable->model()->rowCount());
    m_projectionInstallments.clear();
    if (m_refinancingMode)
        emit refinancingProjectionReady(false);
}

void SaleDetailsView::calculatePaymentProjection()
{
    if (!m_refinancingMode)
        m_extraPaymentCommitments.clear();
    rebuildPaymentProjection();
}

void SaleDetailsView::rebuildPaymentProjection()
{
    const int months = m_refinancingMode ? ui->refinancingMonthsSpin->value()
                                         : ui->monthsSpin->value();
    const double principal = m_refinancingMode ? ui->refinancingAmountSpin->value()
                                               : ui->financingSpin->value();
    const double ratePercent = m_refinancingMode ? ui->refinancingInterestRateSpin->value()
                                                 : ui->interestRateSpin->value();
    const double monthlyRate = ratePercent / 100.0;
    auto *model = qobject_cast<QStandardItemModel *>(ui->paymentsTable->model());
    model->removeRows(0, model->rowCount());
    const bool includeInterestIva = m_selectedVehicle.acquisitionType
                                    == domain::AcquisitionType::Adquisicion;
    QStringList headers{QStringLiteral("No."), QStringLiteral("Fecha de pago"),
                        QStringLiteral("Saldo insoluto"), QStringLiteral("Amortización"),
                        QStringLiteral("Interés")};
    if (includeInterestIva)
        headers << QStringLiteral("IVA de intereses");
    headers << QStringLiteral("Pago mensual") << QStringLiteral("Saldo");
    model->setColumnCount(headers.size());
    model->setHorizontalHeaderLabels(headers);
    ui->paymentsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    ui->paymentsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    ui->paymentsTable->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    ui->paymentsTable->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    ui->paymentsTable->setTextElideMode(Qt::ElideNone);
    m_projectionInstallments.clear();

    if (months <= 0 || principal <= 0.0) {
        if (!m_refinancingMode)
            ui->finalPriceSpin->setValue(0.0);
        ui->printButton->setEnabled(false);
        ui->addExtraPaymentButton->setVisible(false);
        ui->calculateProjectionButton->setToolTip(
            QStringLiteral("Captura un monto financiado y un plazo mayor que cero."));
        if (m_refinancingMode)
            emit refinancingProjectionReady(false);
        return;
    }

    ui->calculateProjectionButton->setToolTip(QString());
    struct ProjectionEvent {
        QDate date;
        bool extraordinary = false;
        double amount = 0.0;
    };
    const QDate firstDueDate = (m_refinancingMode ? QDate::currentDate() : ui->dateEdit->date())
                                   .addMonths(1);
    QList<ProjectionEvent> events;
    for (int month = 0; month < months; ++month)
        events << ProjectionEvent{firstDueDate.addMonths(month), false, 0.0};
    if (!m_refinancingMode) {
        for (const application::SaleInstallmentDto &commitment : m_extraPaymentCommitments)
            events << ProjectionEvent{commitment.dueDate, true, commitment.expectedAmount};
    }
    std::stable_sort(events.begin(), events.end(), [](const ProjectionEvent &left,
                                                       const ProjectionEvent &right) {
        if (left.date != right.date)
            return left.date < right.date;
        return !left.extraordinary && right.extraordinary;
    });

    double balance = principal;
    double installmentTotal = 0.0;
    int regularPaymentsRemaining = months;
    int displayNumber = 0;
    const QLocale locale(QLocale::Spanish, QLocale::Mexico);

    for (const ProjectionEvent &event : events) {
        const double openingBalance = balance;
        double capital = 0.0;
        double interest = 0.0;
        double interestIva = 0.0;
        double payment = 0.0;

        if (event.extraordinary) {
            if (qRound64(event.amount * 100.0) > qRound64(balance * 100.0)) {
                model->removeRows(0, model->rowCount());
                m_projectionInstallments.clear();
                ui->finalPriceSpin->setValue(0.0);
                ui->refinancingTotalAmpuntSpin->setValue(0.0);
                ui->printButton->setEnabled(false);
                ui->addExtraPaymentButton->setVisible(false);
                if (m_refinancingMode)
                    emit refinancingProjectionReady(false);
                ui->calculateProjectionButton->setToolTip(
                    QStringLiteral("Un pago extraordinario no puede superar el capital insoluto en su fecha compromiso."));
                return;
            }
            capital = event.amount;
            payment = event.amount;
        } else {
            interest = qRound64(balance * monthlyRate * 100.0) / 100.0;
            capital = regularPaymentsRemaining == 1
                          ? balance
                          : qMin(balance, qRound64((balance / regularPaymentsRemaining) * 100.0) / 100.0);
            interestIva = includeInterestIva
                              ? qRound64(interest * 0.16 * 100.0) / 100.0
                              : 0.0;
            payment = qRound64((capital + interest + interestIva) * 100.0) / 100.0;
            --regularPaymentsRemaining;
        }

        balance = qMax(0.0, qRound64((balance - capital) * 100.0) / 100.0);
        installmentTotal += payment;

        QList<QString> values = {
            QString::number(++displayNumber),
            event.date.toString(QStringLiteral("dd/MM/yyyy")),
            locale.toCurrencyString(openingBalance),
            locale.toCurrencyString(capital),
            locale.toCurrencyString(interest)
        };
        if (includeInterestIva)
            values << locale.toCurrencyString(interestIva);
        values << locale.toCurrencyString(payment) << locale.toCurrencyString(balance);
        QList<QStandardItem *> row;
        for (const QString &value : values)
            row << new QStandardItem(value);
        if (event.extraordinary) {
            for (QStandardItem *item : row)
                item->setBackground(QColor(QStringLiteral("#eef6ff")));
            row.first()->setToolTip(QStringLiteral("Abono extraordinario a capital; no genera intereses."));
        }
        const int paymentColumn = includeInterestIva ? 6 : 5;
        auto *monthlyPaymentItem = row.at(paymentColumn);
        monthlyPaymentItem->setForeground(QColor(QStringLiteral("#1769aa")));
        QFont monthlyPaymentFont = monthlyPaymentItem->font();
        monthlyPaymentFont.setBold(true);
        monthlyPaymentItem->setFont(monthlyPaymentFont);
        model->appendRow(row);
        ui->paymentsTable->resizeColumnToContents(0);

        application::SaleInstallmentDto installment;
        installment.number = displayNumber;
        installment.dueDate = event.date;
        installment.expectedAmount = payment;
        installment.capitalAllocation = capital;
        installment.interestAllocation = interest;
        installment.interestIvaAllocation = interestIva;
        installment.remainingBalance = balance;
        installment.isExtraordinary = event.extraordinary;
        m_projectionInstallments << installment;
    }

    if (m_refinancingMode) {
        ui->refinancingTotalAmpuntSpin->setValue(installmentTotal);
        emit refinancingProjectionReady(!m_projectionInstallments.isEmpty());
    } else {
        ui->finalPriceSpin->setValue(ui->depositSpin->value() + installmentTotal);
    }
    ui->printButton->setEnabled(!m_projectionInstallments.isEmpty());
    ui->addExtraPaymentButton->setVisible(
        !m_refinancingMode && selectedPaymentType() == domain::PaymentType::Credito
        && !m_projectionInstallments.isEmpty());
}

void SaleDetailsView::printProjectedPromissoryNotes()
{
    const application::SaleRegistrationDto sale = registrationForm();
    const application::SaleVehicleOptionDto vehicle = selectedVehicle();
    QString vehicleName = QStringLiteral("Vehículo");
    QStringList vehicleNameParts;
    if (!vehicle.brandName.trimmed().isEmpty())
        vehicleNameParts << vehicle.brandName.trimmed();
    if (!vehicle.model.trimmed().isEmpty())
        vehicleNameParts << vehicle.model.trimmed();
    if (vehicle.yearModel > 0)
        vehicleNameParts << QString::number(vehicle.yearModel);
    if (!vehicleNameParts.isEmpty())
        vehicleName = vehicleNameParts.join(QLatin1Char(' '));
    vehicleName.replace(QRegularExpression(QStringLiteral("[/:*?\"<>|]")), QStringLiteral("-"));
    const QString defaultFileName = QStringLiteral("%1 - %2 - Pagarés.pdf")
                                        .arg(vehicleName, sale.saleDate.toString(QStringLiteral("dd-MM-yyyy")));
    const QString outputPath = QFileDialog::getSaveFileName(
        this, QStringLiteral("Guardar pagarés"), defaultFileName,
        QStringLiteral("PDF (*.pdf)"));
    if (outputPath.isEmpty())
        return;

    PromissoryNotePrinter printer;
    const PromissoryNotePrinter::Outcome outcome = printer.generatePdf(sale, outputPath);

    if (!outcome.ok) {
        QMessageBox::warning(this, QStringLiteral("Pagarés"), outcome.errorMessage);
        return;
    }

    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(outputPath))) {
        QMessageBox::warning(this, QStringLiteral("Pagarés"),
                             QStringLiteral("Se generó el PDF, pero no se pudo abrir automáticamente."));
    }
}

void SaleDetailsView::setCounterpartyMatches(
    bool guarantor, const QList<application::CounterpartyDto> &matches)
{
    QList<QCompleter *> &completers = guarantor ? m_guarantorCompleters : m_buyerCompleters;
    if (guarantor)
        m_guarantorMatches = matches;
    else
        m_buyerMatches = matches;

    QStringList labels;
    for (const application::CounterpartyDto &person : matches)
        labels << QStringLiteral("%1 — %2").arg(person.fullName, person.nationalId);

    for (QCompleter *completer : completers) {
        auto *model = qobject_cast<QStringListModel *>(completer->model());
        if (!model) {
            model = new QStringListModel(completer);
            completer->setModel(model);
        }
        model->setStringList(labels);
        if (completer->widget()) {
            auto *edit = qobject_cast<QLineEdit *>(completer->widget());
            if (edit && edit->hasFocus()) {
                completer->setCompletionPrefix(edit->text());
                completer->complete();
            }
        }
    }
}

void SaleDetailsView::showCounterpartySearchError(bool guarantor, const QString &message)
{
    const QString tooltip = message.isEmpty()
                                ? QString()
                                : QStringLiteral("No se pudo buscar la persona: %1").arg(message);
    if (guarantor) {
        ui->gNameEdit->setToolTip(tooltip);
        ui->gIdentificationEdit->setToolTip(tooltip);
    } else {
        ui->buyerEdit->setToolTip(tooltip);
        ui->identificationEdit->setToolTip(tooltip);
    }
}

void SaleDetailsView::setVehicleMatches(const QList<application::SaleVehicleOptionDto> &matches)
{
    const QString query = ui->vehicleCombo->lineEdit()->text();
    const bool showAll = m_vehicleDropdownRequested;

    m_vehicleMatches = matches;

    QStringList labels;

    for (const auto &vehicle : matches) {
        labels << QStringLiteral("%1 %2 %3 — Folio %4")
                      .arg(vehicle.brandName.isEmpty()
                               ? QStringLiteral("Vehículo")
                               : vehicle.brandName)
                      .arg(vehicle.model)
                      .arg(vehicle.yearModel > 0
                               ? QString::number(vehicle.yearModel)
                               : QString())
                      .arg(vehicle.folio);
    }

    auto *completer = ui->vehicleCombo->completer();

    auto *model = qobject_cast<QStringListModel *>(
        completer->model());

    if (!model) {
        model = new QStringListModel(completer);
        completer->setModel(model);
    }

    model->setStringList(labels);

    ui->vehicleCombo->clear();
    ui->vehicleCombo->addItems(labels);
    ui->vehicleCombo->setCurrentIndex(-1);
    ui->vehicleCombo->lineEdit()->setText(query);

    if (ui->vehicleCombo->lineEdit()->hasFocus()
        && !labels.isEmpty()) {

        completer->setCompletionPrefix(
            showAll ? QString() : query);

        completer->complete();
    }

    m_vehicleDropdownRequested = false;
}

void SaleDetailsView::showVehicleSearchError(const QString &message)
{
    ui->vehicleCombo->setToolTip(message.isEmpty()
                                    ? QString()
                                    : QStringLiteral("No se pudo buscar el vehículo: %1").arg(message));
}

void SaleDetailsView::setVendorMatches(const QList<application::SaleVendorOptionDto> &matches)
{
    const QString query = ui->sellerBox->lineEdit()->text();
    const bool showAll = m_vendorDropdownRequested;
    m_vendorMatches = matches;
    QStringList labels;
    for (const auto &vendor : matches)
        labels << QStringLiteral("%1 (%2)").arg(vendor.displayName, vendor.username);

    auto *model = qobject_cast<QStringListModel *>(ui->sellerBox->completer()->model());
    if (!model) {
        model = new QStringListModel(ui->sellerBox->completer());
        ui->sellerBox->completer()->setModel(model);
    }
    model->setStringList(labels);
    ui->sellerBox->clear();
    for (qsizetype i = 0; i < matches.size(); ++i)
        ui->sellerBox->addItem(labels.at(i), matches.at(i).id);
    ui->sellerBox->setCurrentIndex(-1);
    ui->sellerBox->lineEdit()->setText(query);
    if (ui->sellerBox->lineEdit()->hasFocus() && !labels.isEmpty()) {
        auto *completer = ui->sellerBox->completer();
        completer->setCompletionPrefix(showAll ? QString() : query);
        completer->complete();
    }
    m_vendorDropdownRequested = false;
}

void SaleDetailsView::showVendorSearchError(const QString &message)
{
    ui->sellerBox->setToolTip(message.isEmpty()
                                  ? QString()
                                  : QStringLiteral("No se pudo buscar el vendedor: %1").arg(message));
}

QList<domain::ValidationError> SaleDetailsView::showSaleValidationErrors(
    const QList<domain::ValidationError> &errors)
{
    return formsupport::showFieldErrors(this, errors);
}

bool SaleDetailsView::focusSaleField(const QString &field)
{
    return formsupport::focusField(this, field);
}

void SaleDetailsView::setCurrentUser(const application::SessionDto &session)
{
    m_currentUser = session;
    m_hasCurrentUser = true;
    m_vendorId = session.userId;
    const QString display = QStringLiteral("%1 (%2)").arg(session.displayName, session.username);
    ui->sellerBox->clear();
    ui->sellerBox->addItem(display, session.userId);
    ui->sellerBox->setCurrentIndex(0);
    emit vendorSearchRequested(QString());
}

void SaleDetailsView::resetForm()
{
    m_buyerCounterpartyId = -1;
    m_guarantorCounterpartyId = -1;
    m_vehicleFolio = -1;
    m_vendorId = m_hasCurrentUser ? m_currentUser.userId : -1;
    m_vendorDropdownRequested = false;
    m_financingInitialized = false;
    m_projectionInstallments.clear();
    m_extraPaymentCommitments.clear();
    m_vehicleMatches.clear();
    m_vendorMatches.clear();
    m_buyerMatches.clear();
    m_guarantorMatches.clear();

    ui->vehicleCombo->clear();
    ui->vehicleCombo->setCurrentIndex(-1);
    ui->vehicleCombo->lineEdit()->setText(QString());
    ui->vehicleCombo->setToolTip(QString());

    ui->sellerBox->clear();
    if (m_hasCurrentUser) {
        const QString display = QStringLiteral("%1 (%2)").arg(m_currentUser.displayName,
                                                              m_currentUser.username);
        ui->sellerBox->addItem(display, m_currentUser.userId);
        ui->sellerBox->setCurrentIndex(0);
    }
    ui->sellerBox->setToolTip(QString());

    ui->buyerEdit->clear();
    ui->identificationEdit->clear();
    ui->residenceEdit->clear();
    ui->suburbEdit->clear();
    ui->localityEdit->clear();
    ui->stateEdit->clear();
    ui->zipCodeEdit->clear();
    ui->phoneEdit->clear();
    ui->emailEdit->clear();
    ui->updateBuyerRecordCheck->setChecked(false);

    ui->gNameEdit->clear();
    ui->gIdentificationEdit->clear();
    ui->gResidenceEdit->clear();
    ui->gSuburbEdit->clear();
    ui->gLocalityEdit->clear();
    ui->gStateEdit->clear();
    ui->gZipCodeEdit->clear();
    ui->gTelephoneEdit->clear();
    ui->gEmailEdit->clear();
    ui->updateGuarantorRecordCheck->setChecked(false);

    ui->guarantorCard->setVisible(false);
    ui->financingCard->setVisible(false);
    ui->paymentsCard->setVisible(false);
    ui->rightFormBottomVerticalSpacer->changeSize(20, 40, QSizePolicy::Ignored, QSizePolicy::Expanding);
    ui->rightFormsLayout->invalidate();

    ui->paymentTypeCombo->setCurrentIndex(0);
    ui->paymentMethodCombo->setCurrentIndex(-1);
    ui->downPaymentMethodCombo->setCurrentIndex(-1);
    ui->printButton->setEnabled(false);
    ui->observationsTextEdit->clear();
    ui->dateEdit->setDate(QDate::currentDate());
    ui->subtotalSpin->setValue(0.0);
    ui->ivaSpin->setValue(0.0);
    ui->totalSpin->setValue(0.0);
    ui->ivaCheckBox->setChecked(false);
    ui->maintenanceCheckBox->setChecked(false);
    ui->maintenanceSpin->setValue(0.0);
    ui->salePriceSpin->setValue(0.0);
    ui->depositSpin->setValue(0.0);
    ui->financingSpin->setValue(0.0);
    ui->monthsSpin->setValue(0);
    ui->interestRateSpin->setValue(3.0);
    ui->finalPriceSpin->setValue(0.0);
    ui->calculateProjectionButton->setToolTip(QString());
    if (ui->paymentsTable->model())
        ui->paymentsTable->model()->removeRows(0, ui->paymentsTable->model()->rowCount());
    updateDepositLabel();

    m_vehicleDropdownRequested = false;

    emit vendorSearchRequested(QString());
    emit vehicleSearchRequested(QString());
}

void SaleDetailsView::showSavedSale(
    const application::CommercialSaleRegistrationDetailsDto &details)
{
    m_savedSaleDetails = details;
    m_refinancingMode = false;
    const application::SaleRegistrationDto &sale = details.registration;
    const application::SaleBuyerDto &buyer = sale.buyer;
    const QSignalBlocker paymentTypeBlocker(ui->paymentTypeCombo);

    m_financingInitialized = true;
    ui->folioEdit->setText(QString::number(details.folio));
    ui->dateEdit->setDate(sale.saleDate);
    m_vehicleFolio = details.vehicle.folio;
    m_selectedVehicle = details.vehicle;
    ui->vehicleCombo->clear();
    const QString vehicleLabel = QStringLiteral("%1 %2 %3 — Folio %4")
                                     .arg(details.vehicle.brandName.isEmpty()
                                              ? QStringLiteral("Vehículo")
                                              : details.vehicle.brandName)
                                     .arg(details.vehicle.model)
                                     .arg(details.vehicle.yearModel > 0
                                              ? QString::number(details.vehicle.yearModel)
                                              : QString())
                                     .arg(details.vehicle.folio);
    ui->vehicleCombo->addItem(vehicleLabel);
    ui->vehicleCombo->setCurrentIndex(0);

    ui->sellerBox->clear();
    const QString vendorLabel = details.vendor.username.isEmpty()
                                    ? details.vendor.displayName
                                    : QStringLiteral("%1 (%2)")
                                          .arg(details.vendor.displayName, details.vendor.username);
    ui->sellerBox->addItem(vendorLabel, details.vendor.id);
    ui->sellerBox->setCurrentIndex(0);
    m_vendorId = details.vendor.id;

    m_buyerCounterpartyId = buyer.counterpartyId;
    ui->buyerEdit->setText(buyer.fullName);
    ui->identificationEdit->setText(buyer.nationalId);
    ui->residenceEdit->setText(buyer.streetAddress);
    ui->suburbEdit->setText(buyer.suburb);
    ui->localityEdit->setText(buyer.locality);
    ui->stateEdit->setText(buyer.state);
    ui->zipCodeEdit->setText(buyer.postalCode);
    ui->phoneEdit->setText(buyer.phone);
    ui->emailEdit->setText(buyer.email);
    ui->updateBuyerRecordCheck->setChecked(false);
    ui->updateBuyerRecordCheck->hide();

    ui->paymentTypeCombo->setCurrentIndex(
        ui->paymentTypeCombo->findData(static_cast<int>(sale.paymentType)));
    onPaymentTypeChanged();
    ui->paymentMethodCombo->setCurrentIndex(-1);
    if (sale.paymentMethod) {
        ui->paymentMethodCombo->setCurrentIndex(
            ui->paymentMethodCombo->findData(static_cast<int>(*sale.paymentMethod)));
    } else if (sale.paymentType == domain::PaymentType::Credito) {
        ui->paymentMethodCombo->addItem(QStringLiteral("Financiamiento"));
        ui->paymentMethodCombo->setCurrentIndex(ui->paymentMethodCombo->count() - 1);
    }

    const QSignalBlocker subtotalBlocker(ui->subtotalSpin);
    ui->subtotalSpin->setValue(details.vehicle.salePrice);
    ui->ivaSpin->setValue(sale.iva);
    ui->totalSpin->setValue(sale.totalAmount);
    ui->salePriceSpin->setValue(sale.totalAmount);
    ui->maintenanceSpin->setValue(details.vehicle.maintenanceCost);
    const QSignalBlocker ivaCheckBlocker(ui->ivaCheckBox);
    const QSignalBlocker maintenanceCheckBlocker(ui->maintenanceCheckBox);
    ui->maintenanceCheckBox->setChecked(
        qAbs(sale.subtotal - details.vehicle.salePrice - details.vehicle.maintenanceCost) < 0.01);
    ui->ivaCheckBox->setChecked(sale.iva > 0.0);
    updateDepositLabel();
    ui->observationsTextEdit->setPlainText(sale.observations);
    ui->updateGuarantorRecordCheck->setChecked(false);
    ui->updateGuarantorRecordCheck->hide();
    m_projectionInstallments.clear();
    ui->paymentsTable->model()->removeRows(0, ui->paymentsTable->model()->rowCount());

    if (sale.financing) {
        const application::SaleFinancingDto &financing = *sale.financing;
        m_financingInitialized = true;
        ui->depositSpin->setValue(financing.downPayment);
        ui->downPaymentMethodCombo->setCurrentIndex(
            financing.downPaymentMethod
                ? ui->downPaymentMethodCombo->findData(static_cast<int>(*financing.downPaymentMethod))
                : -1);
        ui->financingSpin->setValue(financing.amountToFinance);
        ui->interestRateSpin->setValue(financing.interestRatePercent);
        ui->monthsSpin->setValue(financing.monthsTerm);
        ui->finalPriceSpin->setValue(financing.finalPrice);
        if (financing.guarantor) {
            const application::SaleBuyerDto &guarantor = *financing.guarantor;
            m_guarantorCounterpartyId = guarantor.counterpartyId;
            ui->gNameEdit->setText(guarantor.fullName);
            ui->gIdentificationEdit->setText(guarantor.nationalId);
            ui->gResidenceEdit->setText(guarantor.streetAddress);
            ui->gSuburbEdit->setText(guarantor.suburb);
            ui->gLocalityEdit->setText(guarantor.locality);
            ui->gStateEdit->setText(guarantor.state);
            ui->gZipCodeEdit->setText(guarantor.postalCode);
            ui->gTelephoneEdit->setText(guarantor.phone);
            ui->gEmailEdit->setText(guarantor.email);
        }

        auto *model = qobject_cast<QStandardItemModel *>(ui->paymentsTable->model());
        const bool includeInterestIva = details.vehicle.acquisitionType
                                        == domain::AcquisitionType::Adquisicion;
        QStringList headers{QStringLiteral("No."), QStringLiteral("Fecha de pago"),
                            QStringLiteral("Saldo insoluto"), QStringLiteral("Amortización"),
                            QStringLiteral("Interés")};
        if (includeInterestIva)
            headers << QStringLiteral("IVA de intereses");
        headers << QStringLiteral("Pago mensual") << QStringLiteral("Saldo");
        model->setColumnCount(headers.size());
        model->setHorizontalHeaderLabels(headers);
        ui->paymentsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        ui->paymentsTable->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        ui->paymentsTable->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        ui->paymentsTable->setTextElideMode(Qt::ElideNone);
        double openingBalance = financing.amountToFinance;
        const QLocale locale(QLocale::Spanish, QLocale::Mexico);
        for (const application::SaleInstallmentDto &installment : financing.installments) {
            QList<QString> values = {
                QString::number(installment.number),
                installment.dueDate.toString(QStringLiteral("dd/MM/yyyy")),
                locale.toCurrencyString(openingBalance),
                locale.toCurrencyString(installment.capitalAllocation),
                locale.toCurrencyString(installment.interestAllocation)
            };
            if (includeInterestIva) {
                const double interestIva =
                    qRound64(installment.interestAllocation * 0.16 * 100.0) / 100.0;
                values << locale.toCurrencyString(interestIva);
            }
            values << locale.toCurrencyString(installment.expectedAmount)
                   << locale.toCurrencyString(installment.remainingBalance);
            QList<QStandardItem *> row;
            for (const QString &value : values) {
                auto *item = new QStandardItem(value);
                item->setEditable(false);
                row << item;
            }
            const int paymentColumn = includeInterestIva ? 6 : 5;
            auto *monthlyPaymentItem = row.at(paymentColumn);
            monthlyPaymentItem->setForeground(QColor(QStringLiteral("#1769aa")));
            QFont monthlyPaymentFont = monthlyPaymentItem->font();
            monthlyPaymentFont.setBold(true);
            monthlyPaymentItem->setFont(monthlyPaymentFont);
            model->appendRow(row);
            ui->paymentsTable->resizeColumnToContents(0);
            m_projectionInstallments << installment;
            openingBalance = installment.remainingBalance;
        }
    } else {
        m_financingInitialized = false;
        ui->depositSpin->setValue(0.0);
        ui->financingSpin->setValue(0.0);
        ui->monthsSpin->setValue(0);
        ui->finalPriceSpin->setValue(0.0);
    }

    for (QLineEdit *edit : findChildren<QLineEdit *>())
        edit->setReadOnly(true);
    for (QTextEdit *edit : findChildren<QTextEdit *>())
        edit->setReadOnly(true);
    for (QAbstractSpinBox *spin : findChildren<QAbstractSpinBox *>())
        spin->setReadOnly(true);
    for (QComboBox *combo : findChildren<QComboBox *>())
        combo->setEnabled(false);
    for (QCheckBox *check : findChildren<QCheckBox *>())
        check->setEnabled(false);
    ui->calculateProjectionButton->hide();
    ui->printButton->hide();
    ui->addExtraPaymentButton->hide();
    ui->paymentsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
}

void SaleDetailsView::beginRefinancingMode()
{
    if (!m_savedSaleDetails.registration.financing)
        return;

    m_refinancingMode = true;
    const application::SaleFinancingDto &financing =
        *m_savedSaleDetails.registration.financing;
    const application::RefinancingBalanceDto balance =
        application::calculateRefinancingBalance(financing, QDate::currentDate());

    bool isFiscal = financing.installments.first().interestIvaAllocation > 0.0;

    ui->costCard->setVisible(false);
    ui->financingCard->setVisible(true);
    ui->refinancingCard->setVisible(true);
    ui->paymentsCard->setVisible(true);
    ui->paymentsMadeSpin->setValue(balance.paymentsMade);
    ui->debtSpin->setValue(balance.principalOutstanding);
    ui->interestDebtSpin->setValue(balance.unpaidOrdinaryInterest);
    if (isFiscal) {
        ui->interestDebtLabel->setText("Adeudo intereses + iva:");
        ui->ivaInterestDebtSpin->setVisible(true);
        ui->ivaInterestDebtSpin->setValue(balance.unpaidInterestIva);
    }
    ui->lateInterestDebtSpin->setValue(balance.lateInterest);
    ui->refinancingAmountSpin->setReadOnly(false);
    ui->refinancingAmountSpin->setValue(balance.totalDebt);
    ui->refinancingAmountSpin->setMaximum(9999999999.99);
    ui->refinancingInterestRateSpin->setReadOnly(false);
    ui->refinancingInterestRateSpin->setRange(0.0, 1000.0);
    ui->refinancingInterestRateSpin->setDecimals(2);
    ui->refinancingInterestRateSpin->setValue(3.0);
    ui->refinancingMonthsSpin->setReadOnly(false);
    ui->refinancingMonthsSpin->setRange(1, 600);
    ui->refinancingMonthsSpin->setValue(qMax(1, financing.monthsTerm));
    ui->refinancingTotalAmpuntSpin->setReadOnly(true);
    ui->refinancingTotalAmpuntSpin->setValue(0.0);
    ui->calculateProjectionButton->show();
    ui->calculateProjectionButton->setEnabled(true);
    ui->printButton->show();
    ui->printButton->setEnabled(false);
    ui->addExtraPaymentButton->hide();
    ui->paymentsTable->model()->removeRows(0, ui->paymentsTable->model()->rowCount());
    m_projectionInstallments.clear();
    ui->refinancingTotalAmpuntSpin->setValue(0.0);
    emit refinancingProjectionReady(false);
}

application::SaleRefinancingDto SaleDetailsView::refinancingForm() const
{
    application::SaleRefinancingDto refinancing;
    refinancing.saleFolio = m_savedSaleDetails.folio;
    refinancing.refinancingDate = QDate::currentDate();
    refinancing.paymentsMade = ui->paymentsMadeSpin->value();
    refinancing.refinancingAmount = ui->refinancingAmountSpin->value();
    refinancing.interestRatePercent = ui->refinancingInterestRateSpin->value();
    refinancing.monthsTerm = ui->refinancingMonthsSpin->value();
    refinancing.monthlyPayment = m_projectionInstallments.isEmpty()
                                     ? 0.0
                                     : m_projectionInstallments.first().expectedAmount;
    refinancing.installments = m_projectionInstallments;
    refinancing.finalCalculatedPrice = refinancing.paymentsMade
                                       + ui->refinancingTotalAmpuntSpin->value();
    return refinancing;
}

void SaleDetailsView::selectVendor(const QString &displayText)
{
    for (const auto &vendor : m_vendorMatches) {
        const QString label = QStringLiteral("%1 (%2)").arg(vendor.displayName, vendor.username);
        if (label == displayText) {
            m_vendorId = vendor.id;
            ui->sellerBox->setCurrentText(label);
            return;
        }
    }
    if (ui->sellerBox->currentIndex() >= 0)
        m_vendorId = ui->sellerBox->currentData().toInt();
}

int SaleDetailsView::selectedVehicleFolio() const
{
    return m_vehicleFolio;
}

application::SaleVehicleOptionDto SaleDetailsView::selectedVehicle() const
{
    return m_selectedVehicle;
}

application::SaleRegistrationDto SaleDetailsView::registrationForm() const
{
    application::SaleRegistrationDto sale;
    sale.vehicleFolio = m_vehicleFolio;
    sale.vendorId = m_vendorId;
    sale.saleDate = ui->dateEdit->date();
    sale.paymentType = selectedPaymentType();
    sale.subtotal = ui->subtotalSpin->value()
                    + (ui->maintenanceCheckBox->isChecked()
                           ? ui->maintenanceSpin->value() : 0.0);
    sale.iva = ui->ivaSpin->value();
    sale.totalAmount = ui->totalSpin->value();
    sale.observations = ui->observationsTextEdit->toPlainText().trimmed();
    sale.updateBuyerRecord = shouldUpdateCounterparty(false);
    sale.updateGuarantorRecord = shouldUpdateCounterparty(true);

    const application::CounterpartyDto buyer = counterpartyForm(false);
    sale.buyer.counterpartyId = buyer.id;
    sale.buyer.fullName = buyer.fullName;
    sale.buyer.nationalId = buyer.nationalId;
    sale.buyer.streetAddress = buyer.streetAddress;
    sale.buyer.suburb = buyer.suburb;
    sale.buyer.locality = buyer.locality;
    sale.buyer.state = buyer.state;
    sale.buyer.postalCode = buyer.postalCode;
    sale.buyer.phone = buyer.phone;
    sale.buyer.email = buyer.email;

    if (sale.paymentType == domain::PaymentType::Contado) {
        if (ui->paymentMethodCombo->currentIndex() >= 0)
            sale.paymentMethod = static_cast<domain::PaymentMethod>(ui->paymentMethodCombo->currentData().toInt());
    } else {
        application::SaleFinancingDto financing;
        financing.downPayment = ui->depositSpin->value();
        if (ui->downPaymentMethodCombo->currentIndex() >= 0)
            financing.downPaymentMethod =
                static_cast<domain::PaymentMethod>(ui->downPaymentMethodCombo->currentData().toInt());
        financing.amountToFinance = ui->financingSpin->value();
        financing.interestRatePercent = ui->interestRateSpin->value();
        financing.monthsTerm = ui->monthsSpin->value();
        financing.monthlyPayment = 0.0;
        double projectedTotal = 0.0;
        for (const application::SaleInstallmentDto &installment : m_projectionInstallments) {
            projectedTotal += installment.expectedAmount;
            if (!installment.isExtraordinary && financing.monthlyPayment == 0.0)
                financing.monthlyPayment = installment.expectedAmount;
        }
        financing.finalPrice = financing.downPayment + projectedTotal;
        financing.installments = m_projectionInstallments;

        const application::CounterpartyDto guarantor = counterpartyForm(true);
        if (guarantor.id > 0 || !guarantor.fullName.trimmed().isEmpty()) {
            application::SaleBuyerDto guarantorDto;
            guarantorDto.counterpartyId = guarantor.id;
            guarantorDto.fullName = guarantor.fullName;
            guarantorDto.nationalId = guarantor.nationalId;
            guarantorDto.streetAddress = guarantor.streetAddress;
            guarantorDto.suburb = guarantor.suburb;
            guarantorDto.locality = guarantor.locality;
            guarantorDto.state = guarantor.state;
            guarantorDto.postalCode = guarantor.postalCode;
            guarantorDto.phone = guarantor.phone;
            guarantorDto.email = guarantor.email;
            financing.guarantor = guarantorDto;
        }
        sale.financing = financing;
    }
    return sale;
}

application::CounterpartyDto SaleDetailsView::counterpartyForm(bool guarantor) const
{
    application::CounterpartyDto person;
    person.id = guarantor ? m_guarantorCounterpartyId : m_buyerCounterpartyId;
    if (guarantor) {
        person.fullName = ui->gNameEdit->text();
        person.nationalId = ui->gIdentificationEdit->text();
        person.streetAddress = ui->gResidenceEdit->text();
        person.suburb = ui->gSuburbEdit->text();
        person.locality = ui->gLocalityEdit->text();
        person.state = ui->gStateEdit->text();
        person.postalCode = ui->gZipCodeEdit->text();
        person.phone = ui->gTelephoneEdit->text();
        person.email = ui->gEmailEdit->text();
    } else {
        person.fullName = ui->buyerEdit->text().section(" —", 0, 0);
        qDebug() << "Buyer Name: " << person.fullName;
        person.nationalId = ui->identificationEdit->text();
        person.streetAddress = ui->residenceEdit->text();
        person.suburb = ui->suburbEdit->text();
        person.locality = ui->localityEdit->text();
        person.state = ui->stateEdit->text();
        person.postalCode = ui->zipCodeEdit->text();
        person.phone = ui->phoneEdit->text();
        person.email = ui->emailEdit->text();
    }
    return person;
}

bool SaleDetailsView::shouldUpdateCounterparty(bool guarantor) const
{
    return guarantor ? ui->updateGuarantorRecordCheck->isChecked()
                     : ui->updateBuyerRecordCheck->isChecked();
}

void SaleDetailsView::applyCounterparty(const application::CounterpartyDto &person, bool guarantor)
{
    if (guarantor) {
        m_guarantorCounterpartyId = person.id;
        ui->gNameEdit->setText(person.fullName);
        ui->gIdentificationEdit->setText(person.nationalId);
        ui->gResidenceEdit->setText(person.streetAddress);
        ui->gSuburbEdit->setText(person.suburb);
        ui->gLocalityEdit->setText(person.locality);
        ui->gStateEdit->setText(person.state);
        ui->gZipCodeEdit->setText(person.postalCode);
        ui->gTelephoneEdit->setText(person.phone);
        ui->gEmailEdit->setText(person.email);
    } else {
        m_buyerCounterpartyId = person.id;
        ui->buyerEdit->setText(person.fullName);
        ui->identificationEdit->setText(person.nationalId);
        ui->residenceEdit->setText(person.streetAddress);
        ui->suburbEdit->setText(person.suburb);
        ui->localityEdit->setText(person.locality);
        ui->stateEdit->setText(person.state);
        ui->zipCodeEdit->setText(person.postalCode);
        ui->phoneEdit->setText(person.phone);
        ui->emailEdit->setText(person.email);
    }
    emit counterpartySelected(person.id, guarantor);
}

void SaleDetailsView::selectCounterparty(const QString &displayText, bool guarantor)
{
    const QList<application::CounterpartyDto> &matches = guarantor ? m_guarantorMatches : m_buyerMatches;
    for (const application::CounterpartyDto &person : matches) {
        if (QStringLiteral("%1 — %2").arg(person.fullName, person.nationalId) == displayText) {
            applyCounterparty(person, guarantor);
            return;
        }
    }
}

void SaleDetailsView::resetVehicleSelection()
{
    m_vehicleFolio = -1;
    m_selectedVehicle = application::SaleVehicleOptionDto();
    m_financingInitialized = false;
    m_extraPaymentCommitments.clear();
    {
        const QSignalBlocker ivaBlocker(ui->ivaCheckBox);
        const QSignalBlocker maintenanceBlocker(ui->maintenanceCheckBox);
        const QSignalBlocker maintenanceSpinBlocker(ui->maintenanceSpin);
        ui->ivaCheckBox->setChecked(false);
        ui->maintenanceCheckBox->setChecked(false);
        ui->maintenanceSpin->setValue(0.0);
    }
    for (QDoubleSpinBox *spin : {ui->subtotalSpin, ui->ivaSpin, ui->totalSpin, ui->salePriceSpin,
                                 ui->depositSpin, ui->financingSpin, ui->finalPriceSpin})
        spin->setValue(0.0);
    ui->depositSpin->setMaximum(9999999999.99);
    ui->financingSpin->setMaximum(9999999999.99);
    invalidatePaymentProjection();
    updateDepositLabel();
}

void SaleDetailsView::applyCostCalculations(double vehiclePrice, bool isFinancing)
{
    ui->subtotalSpin->setValue(vehiclePrice);
    recalculateCostTotals();
    if (!isFinancing)
        m_financingInitialized = false;
    if (isFinancing)
        initializeFinancingDefaults();
}

void SaleDetailsView::recalculateCostTotals()
{
    const double vehiclePrice = ui->subtotalSpin->value();
    const double iva = ui->ivaCheckBox->isChecked() ? vehiclePrice * 0.16 : 0.0;
    const double maintenance = ui->maintenanceCheckBox->isChecked()
                                  ? ui->maintenanceSpin->value() : 0.0;
    ui->ivaSpin->setValue(iva);
    ui->totalSpin->setValue(vehiclePrice + iva + maintenance);
    ui->salePriceSpin->setValue(ui->totalSpin->value());
    ui->depositSpin->setMaximum(ui->totalSpin->value());
    ui->financingSpin->setMaximum(ui->totalSpin->value());

    const bool refreshFinancing = m_financingInitialized
                                  && selectedPaymentType() == domain::PaymentType::Credito;
    if (refreshFinancing) {
        const QSignalBlocker depositBlocker(ui->depositSpin);
        const QSignalBlocker financingBlocker(ui->financingSpin);
        const double halfPrice = qRound64(ui->totalSpin->value() * 50.0) / 100.0;
        ui->depositSpin->setValue(halfPrice);
        ui->financingSpin->setValue(ui->totalSpin->value() - halfPrice);
        updateDepositLabel();
        invalidatePaymentProjection();
    } else {
        updateDepositLabel();
    }
}

void SaleDetailsView::updateDepositLabel()
{
    const double salePrice = ui->salePriceSpin->value();
    const double percentage = salePrice > 0.0
                                  ? ui->depositSpin->value() / salePrice * 100.0
                                  : 0.0;
    QString percentText = QString::number(percentage, 'f', 2);
    while (percentText.contains(QLatin1Char('.')) && percentText.endsWith(QLatin1Char('0')))
        percentText.chop(1);
    if (percentText.endsWith(QLatin1Char('.')))
        percentText.chop(1);
    ui->depositLabel->setText(QStringLiteral("Enganche (%1%):").arg(percentText));
}

void SaleDetailsView::applyVehicle(const application::SaleVehicleOptionDto &vehicle)
{
    if (m_vehicleFolio != vehicle.folio)
        m_extraPaymentCommitments.clear();
    m_vehicleFolio = vehicle.folio;
    m_selectedVehicle = vehicle;
    m_financingInitialized = false;
    {
        const QSignalBlocker ivaBlocker(ui->ivaCheckBox);
        const QSignalBlocker maintenanceBlocker(ui->maintenanceCheckBox);
        const QSignalBlocker maintenanceSpinBlocker(ui->maintenanceSpin);
        ui->ivaCheckBox->setChecked(
            vehicle.acquisitionType == domain::AcquisitionType::Adquisicion);
        ui->maintenanceCheckBox->setChecked(true);
        ui->maintenanceSpin->setValue(vehicle.maintenanceCost);
    }
    ui->vehicleCombo->setCurrentText(QStringLiteral("%1 %2 %3 — Folio %4")
                                        .arg(vehicle.brandName.isEmpty() ? QStringLiteral("Vehículo") : vehicle.brandName)
                                        .arg(vehicle.model)
                                        .arg(vehicle.yearModel > 0 ? QString::number(vehicle.yearModel) : QString())
                                        .arg(vehicle.folio));
    applyCostCalculations(vehicle.salePrice, selectedPaymentType() == domain::PaymentType::Credito);
    emit vehicleSelected(vehicle.folio);
}

void SaleDetailsView::selectVehicle(const QString &displayText)
{
    for (const application::SaleVehicleOptionDto &vehicle : std::as_const(m_vehicleMatches)) {
        const QString label = QStringLiteral("%1 %2 %3 — Folio %4")
                                 .arg(vehicle.brandName.isEmpty() ? QStringLiteral("Vehículo") : vehicle.brandName)
                                 .arg(vehicle.model)
                                 .arg(vehicle.yearModel > 0 ? QString::number(vehicle.yearModel) : QString())
                                 .arg(vehicle.folio);
        if (label == displayText) {
            applyVehicle(vehicle);
            return;
        }
    }
}

void SaleDetailsView::on_addExtraPaymentButton_clicked()
{
    if (m_refinancingMode || m_projectionInstallments.isEmpty())
        return;

    QDate firstRegularDate;
    QDate lastRegularDate;
    for (const application::SaleInstallmentDto &installment : m_projectionInstallments) {
        if (installment.isExtraordinary)
            continue;
        if (!firstRegularDate.isValid())
            firstRegularDate = installment.dueDate;
        lastRegularDate = installment.dueDate;
    }
    if (!firstRegularDate.isValid() || !lastRegularDate.isValid())
        return;

    extrapaymentdialog dialog(firstRegularDate, lastRegularDate, this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const QDate commitmentDate = dialog.commitmentDate();
    const double amount = dialog.amount();
    if (amount <= 0.0) {
        QMessageBox::warning(this, QStringLiteral("Pago adicional"),
                             QStringLiteral("El monto del abono debe ser mayor que cero."));
        return;
    }

    double outstandingAtDate = ui->financingSpin->value();
    for (const application::SaleInstallmentDto &installment : m_projectionInstallments) {
        if (installment.dueDate > commitmentDate)
            break;
        outstandingAtDate = installment.remainingBalance;
    }
    if (qRound64(amount * 100.0) > qRound64(outstandingAtDate * 100.0)) {
        QMessageBox::warning(
            this, QStringLiteral("Pago adicional"),
            QStringLiteral("El abono no puede ser mayor que el capital insoluto para esa fecha (%1).")
                .arg(QLocale(QLocale::Spanish, QLocale::Mexico)
                         .toCurrencyString(outstandingAtDate)));
        return;
    }

    application::SaleInstallmentDto commitment;
    commitment.dueDate = commitmentDate;
    commitment.expectedAmount = amount;
    commitment.capitalAllocation = amount;
    commitment.isExtraordinary = true;
    m_extraPaymentCommitments << commitment;
    rebuildPaymentProjection();
}

