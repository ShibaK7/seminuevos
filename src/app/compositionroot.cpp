#include "app/compositionroot.h"

#include "adapters/persistence/connectionpool.h"
#include "adapters/persistence/auth/devseeder.h"
#include "adapters/persistence/auth/sqluserdirectory.h"
#include "adapters/persistence/commercial/sqlcommercial.h"
#include "adapters/persistence/commercial/sqlsalerepository.h"
#include "adapters/persistence/finance/sqloperationalexpenserepository.h"
#include "adapters/persistence/common/sqlcounterpartydirectory.h"
#include "adapters/persistence/inventory/sqlinventoryreader.h"
#include "adapters/persistence/inventory/sqlmaintenancerepository.h"
#include "adapters/persistence/inventory/sqlreferencedatareader.h"
#include "adapters/persistence/inventory/sqlvehiclerecordreader.h"
#include "adapters/persistence/inventory/sqlvehiclerepository.h"
#include "adapters/persistence/schemaupgrade.h"
#include "adapters/storage/localfilestorage.h"
#include "adapters/contract/paymentnotetemplate.h"
#include "adapters/contract/paymentreceipttemplate.h"
#include "application/auth/services/authenticationservice.h"
#include "application/commercial/sales/services/saleservice.h"
#include "application/commercial/services/commercialservice.h"
#include "application/common/services/counterpartylookupservice.h"
#include "application/finance/services/operationalexpenseservice.h"
#include "application/inventory/maintenance/services/maintenanceservice.h"
#include "application/inventory/registration/services/vehiclerecordservice.h"
#include "application/inventory/registration/services/vehicleregistrationservice.h"
#include "application/inventory/services/inventoryservice.h"
#include "domain/finance/rules/financeaccess.h"
#include "presentation/commercial/commercialmainview.h"
#include "presentation/commercial/commercialpresenter.h"
#include "presentation/commercial/registration/saledetailspresenter.h"
#include "presentation/commercial/registration/saledetailsview.h"
#include "presentation/commercial/registration/salewizardview.h"
#include "presentation/commercial/saledetails/SaleDetails.h"
#include "presentation/commercial/saledetails/saledetailspresenter.h"
#include "presentation/finance/financepresenter.h"
#include "presentation/finance/financeview.h"
#include "presentation/inventory/inventorypresenter.h"
#include "presentation/inventory/inventoryview.h"
#include "presentation/inventory/maintenance/maintenancehistorypresenter.h"
#include "presentation/inventory/maintenance/maintenancehistorytablewidget.h"
#include "presentation/inventory/record/vehiclerecordpresenter.h"
#include "presentation/inventory/record/vehiclerecordview.h"
#include "presentation/inventory/registration/steps/conditions/vehicleconditionsview.h"
#include "presentation/inventory/registration/steps/details/vehicledetailsview.h"
#include "presentation/inventory/registration/steps/files/vehiclefilesview.h"
#include "presentation/inventory/registration/vehiclewizardpresenter.h"
#include "presentation/inventory/registration/vehiclewizardview.h"
#include "presentation/login/loginpresenter.h"
#include "presentation/login/loginwindow.h"
#include "presentation/shell/mainwindow.h"

// Configuraciones (US-07.1).
#include "adapters/persistence/finance/sqlcashledger.h"
#include "adapters/persistence/settings/sqlsettingsrepository.h"
#include "adapters/persistence/settings/sqluseraccountrepository.h"
#include "application/finance/services/cashledgerservice.h"
#include "application/settings/services/systemsettingsservice.h"
#include "application/settings/services/useradministrationservice.h"
#include "domain/settings/rules/settingsaccess.h"
#include "presentation/settings/cashbalancespresenter.h"
#include "presentation/settings/cashbalanceswidget.h"
#include "presentation/settings/settingsview.h"
#include "presentation/settings/systemsettingspresenter.h"
#include "presentation/settings/systemsettingswidget.h"
#include "presentation/settings/usermanagementpresenter.h"
#include "presentation/settings/usermanagementwidget.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGraphicsOpacityEffect>
#include <QMessageBox>
#include <QPropertyAnimation>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTextStream>

namespace {

// Como la aplicación no termina sola al ocultarse la última ventana (ver
// main.cpp), hay que atender a quien cierra el login sin llegar a entrar: sin
// esto el proceso quedaría vivo y sin ventanas.
class LoginCloseWatcher : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Close)
            QCoreApplication::quit();
        return QObject::eventFilter(watched, event);
    }
};

// La hoja global se aplica al mostrar la ventana principal y no antes: su
// regla genérica QWidget { background-color: #FFFFFF } pisaría el fondo del
// login, que trae su propio estilo.
void applyGlobalStyle()
{
    QFont globalFont = QApplication::font();
    globalFont.setStyleHint(QFont::SansSerif);
    globalFont.setFamilies({"Open Sans", "Segoe UI", "Roboto", "Arial"});
    globalFont.setPointSize(15);
    QApplication::setFont(globalFont);

    QFile styleFile(QStringLiteral(":/styles/global-style-clean.qss"));
    if (styleFile.open(QFile::ReadOnly | QFile::Text)) {
        QTextStream stream(&styleFile);
        qApp->setStyleSheet(stream.readAll());
    } else {
        qWarning() << "No se pudo abrir la hoja de estilos:" << styleFile.fileName();
    }
}

bool ensureExtraordinaryPaymentStatus(QSqlDatabase &db, QString *error)
{
    if (!error)
        return false;
    error->clear();

        QSqlQuery constraint(db);
        if (!constraint.exec(QStringLiteral(
            "SELECT EXISTS ("
            "SELECT 1 FROM pg_constraint "
            "WHERE conrelid = to_regclass('sale_payments') "
            "AND contype = 'c' "
            "AND pg_get_constraintdef(oid) LIKE '%Adelantado%' "
            "AND pg_get_constraintdef(oid) LIKE '%Refinanciado%')"))) {
        *error = constraint.lastError().text();
        return false;
    }
    if (!constraint.next()) {
        *error = QStringLiteral("No se pudo verificar el estado de pago extraordinario.");
        return false;
    }
    const bool statusAllowed = constraint.value(0).toBool();
    constraint.finish();
    if (statusAllowed)
        return true;

    if (!db.transaction()) {
        *error = db.lastError().text();
        return false;
    }
    QSqlQuery migration(db);
    if (!migration.exec(QStringLiteral(
            "ALTER TABLE sale_payments "
            "DROP CONSTRAINT IF EXISTS sale_payments_status_check"))) {
        *error = migration.lastError().text();
    } else if (!migration.exec(QStringLiteral(
                   "ALTER TABLE sale_payments "
                   "ADD CONSTRAINT sale_payments_status_check "
                   "CHECK (status IN ('Pendiente', 'Pagado', 'Parcial', "
                   "'Atrasado', 'Adelantado', 'Refinanciado'))"))) {
        *error = migration.lastError().text();
    }
    migration.finish();
    if (!error->isEmpty()) {
        db.rollback();
        return false;
    }
    if (!db.commit()) {
        *error = db.lastError().text();
        db.rollback();
        return false;
    }
    return true;
}

bool ensureInterestIvaAllocation(QSqlDatabase &db, QString *error)
{
    if (!error)
        return false;
    error->clear();
    QSqlQuery migration(db);
    if (!migration.exec(QStringLiteral(
            "ALTER TABLE sale_payments "
            "ADD COLUMN IF NOT EXISTS interest_iva_allocation NUMERIC(12, 2)"))) {
        *error = migration.lastError().text();
        return false;
    }
    return true;
}

// Desvanece un widget. Al terminar le quita el efecto: mientras está puesto,
// Qt dibuja la ventana entera de forma indirecta en cada repintado.
QPropertyAnimation *fade(QWidget *widget, qreal from, qreal to)
{
    auto *effect = new QGraphicsOpacityEffect(widget);
    widget->setGraphicsEffect(effect);
    auto *animation = new QPropertyAnimation(effect, "opacity", widget);
    animation->setDuration(500);
    animation->setStartValue(from);
    animation->setEndValue(to);
    QObject::connect(animation, &QPropertyAnimation::finished, widget,
                     [widget] { widget->setGraphicsEffect(nullptr); });
    animation->start(QAbstractAnimation::DeleteWhenStopped);
    return animation;
}

} // namespace

CompositionRoot::CompositionRoot()
    : m_settings(loadAppSettings())
    , m_pool(m_settings.database)
{
}

CompositionRoot::~CompositionRoot() = default;

bool CompositionRoot::start()
{
    ConnectionPool &pool = m_pool;
    // Todavía no hay ventana: comprobar la base aquí no congela nada. En
    // cuanto termina el arranque, el SQL en el hilo de la interfaz vuelve a
    // estar prohibido (ConnectionPool::acquire lo revisa en Debug).
    pool.setGuiThreadAllowed(true);

    // Antes de mostrar el login se comprueba que la base responda, para avisar
    // con claridad en vez de abrir una app rota. El esquema y los catálogos los
    // crean los scripts de init-db/ cuando Docker arranca con el volumen vacío
    // (docker compose down -v && docker compose up -d los regenera).
    {
        ConnectionPool::Handle handle = pool.acquire();
        QSqlDatabase &db = handle.database();
        if (!db.isOpen()) {
            QMessageBox::critical(nullptr, QStringLiteral("Error de conexión"),
                QStringLiteral("No se pudo conectar con la base de datos. %1"
                               "Verifica que el contenedor de PostgreSQL esté corriendo "
                               "(docker compose up -d) y que el archivo .env tenga los "
                               "datos correctos.").arg(db.lastError().text()));
            return false;
        }

        // Una base creada antes de la última versión del esquema se pone al
        // día aquí (hoy, users.active): sin esto el login fallaría.
        const SchemaUpgrade::Result upgrade = SchemaUpgrade::run(db);
        if (!upgrade.ok) {
            QMessageBox::critical(nullptr, QStringLiteral("Error al actualizar la base"),
                QStringLiteral("No se pudo poner al día el esquema de la base de datos: %1")
                    .arg(upgrade.errorMessage));
            return false;
        }

        QString migrationError;
        if (!ensureExtraordinaryPaymentStatus(db, &migrationError)) {
            QMessageBox::critical(
                nullptr, QStringLiteral("Error de base de datos"),
                QStringLiteral("No se pudo habilitar el estado de pagos extraordinarios. %1")
                    .arg(migrationError));
            return false;
        }
        if (!ensureInterestIvaAllocation(db, &migrationError)) {
            QMessageBox::critical(
                nullptr, QStringLiteral("Error de base de datos"),
                QStringLiteral("No se pudo habilitar el registro del IVA de intereses. %1")
                    .arg(migrationError));
            return false;
        }
        /*if (!ensureExtraordinaryProjectionColumn(db, &migrationError)) {
            QMessageBox::critical(
                nullptr, QStringLiteral("Error de base de datos"),
                QStringLiteral("No se pudo habilitar el tipo de cuota extraordinaria. %1")
                    .arg(migrationError));
            return false;
        }*/

        if (m_settings.seedTestUsers) {
            const DevSeeder::Result seed = DevSeeder::run(db, m_hasher);
            if (!seed.ok) {
                QMessageBox::critical(nullptr, QStringLiteral("Error al crear usuarios de prueba"),
                                      seed.errorMessage);
                return false;
            }
        }
    }
    pool.setGuiThreadAllowed(false);

    m_users = std::make_unique<SqlUserDirectory>(pool);
    m_auth = std::make_unique<application::AuthenticationService>(*m_users, m_hasher);

    m_vehicles = std::make_unique<SqlVehicleRepository>(pool);
    m_files = std::make_unique<LocalFileStorage>(m_settings.storageRoot);
    m_referenceData = std::make_unique<SqlReferenceDataReader>(pool);
    m_registration = std::make_unique<application::VehicleRegistrationService>(
        *m_vehicles, *m_files, *m_referenceData, m_contracts);
    m_inventoryReader = std::make_unique<SqlInventoryReader>(pool);
    m_inventory = std::make_unique<application::InventoryService>(*m_inventoryReader, *m_files);
    m_counterparties = std::make_unique<SqlCounterpartyDirectory>(pool);
    m_saleRepository = std::make_unique<SqlSaleRepository>(pool);
    m_counterpartyLookup =
        std::make_unique<application::CounterpartyLookupService>(*m_counterparties);
    m_saleService = std::make_unique<application::SaleService>(
        *m_saleRepository, *m_counterparties, m_referenceData.get());
    m_recordReader = std::make_unique<SqlVehicleRecordReader>(pool);
    m_records = std::make_unique<application::VehicleRecordService>(
        *m_recordReader, *m_vehicles, *m_files, *m_referenceData);
    m_maintenanceRepository = std::make_unique<SqlMaintenanceRepository>(pool);
    m_maintenance = std::make_unique<application::MaintenanceService>(
        *m_maintenanceRepository, *m_referenceData, m_receipts);
    m_commercialReader = std::make_unique<SqlCommercial>(pool);
    m_commercial = std::make_unique<application::CommercialService>(*m_commercialReader, *m_commercialReader);
    m_expenseRepository = std::make_unique<SqlOperationalExpenseRepository>(pool);
    m_settingsRepository = std::make_unique<SqlSettingsRepository>(pool);
    m_systemSettings = std::make_unique<application::SystemSettingsService>(*m_settingsRepository);
    m_userAccounts = std::make_unique<SqlUserAccountRepository>(pool);
    m_userAdministration =
        std::make_unique<application::UserAdministrationService>(*m_userAccounts, m_hasher);
    m_cashLedger = std::make_unique<SqlCashLedger>(pool);
    m_cashLedgerService = std::make_unique<application::CashLedgerService>(*m_cashLedger);
    m_expenses = std::make_unique<application::OperationalExpenseService>(
        *m_expenseRepository, *m_cashLedger, m_expenseReceipts);

    m_login = std::make_unique<LoginWindow>();
    m_login->installEventFilter(new LoginCloseWatcher(m_login.get()));
    m_loginPresenter = new presentation::LoginPresenter(*m_login, *m_auth, m_runner, this);

    connect(m_login.get(), &LoginWindow::loginRequested, m_loginPresenter,
            &presentation::LoginPresenter::login);
    connect(m_loginPresenter, &presentation::LoginPresenter::authenticated, this,
            &CompositionRoot::showMain);

    m_login->show();
    return true;
}

void CompositionRoot::showMain(const application::SessionDto &session)
{
    QPropertyAnimation *fadeOut = fade(m_login.get(), 1.0, 0.0);
    connect(fadeOut, &QPropertyAnimation::finished, this, [this, session] {
        m_login->hide();
        applyGlobalStyle();

        auto *mainWindow = new MainWindow();
        mainWindow->setAttribute(Qt::WA_DeleteOnClose);
        connect(mainWindow, &QObject::destroyed, qApp, &QCoreApplication::quit);
        mainWindow->setSession(session);

        connect(mainWindow, &MainWindow::saleRefinancingRequested, this,
                [this, mainWindow, role = session.role](
                    const application::SaleRefinancingDto &refinancing) {
                    mainWindow->setSaleRefinancingSaving(true);
                    const application::CommercialService *service = m_commercial.get();
                    m_runner.run(mainWindow,
                                 [service, refinancing, role] {
                                     return service->refinanceSale(refinancing, role);
                                 },
                                 [mainWindow](const application::CommercialWriteResultDto &result) {
                                     mainWindow->finishSaleRefinancing(result);
                                 });
                });

        auto &saleDetails = mainWindow->saleWizardView().detailsView();
        auto &saleWizard = mainWindow->saleWizardView();
        auto *salePresenter = new presentation::SaleDetailsPresenter(
            saleDetails, *m_counterpartyLookup, m_runner, mainWindow, m_saleService.get());
        connect(&saleDetails, &SaleDetailsView::counterpartySearchRequested, salePresenter,
                &presentation::SaleDetailsPresenter::searchCounterparty);
        connect(&saleDetails, &SaleDetailsView::vehicleSearchRequested, salePresenter,
                &presentation::SaleDetailsPresenter::searchVehicle);
        connect(&saleDetails, &SaleDetailsView::vendorSearchRequested, salePresenter,
                &presentation::SaleDetailsPresenter::searchVendors);
        saleDetails.setCurrentUser(session);
        connect(&saleWizard, &SaleWizardView::saveSaleRequested, salePresenter,
                [salePresenter, &saleDetails] { salePresenter->registerSale(saleDetails.registrationForm()); });
        connect(salePresenter, &presentation::SaleDetailsPresenter::saleRegistrationStarted,
                &saleWizard, [&saleWizard] { saleWizard.setSaving(true); });
        connect(salePresenter, &presentation::SaleDetailsPresenter::saleRegistrationFinished,
                &saleWizard, [&saleWizard](bool success, int folio, const QString &message) {
                    saleWizard.setSaving(false);
                    saleWizard.showSaveResult(success, folio, message);
                });

        auto *inventory = new presentation::InventoryPresenter(
            mainWindow->inventoryView(), *m_inventory, m_runner, mainWindow);
        mainWindow->bindInventory(*inventory);
        inventory->reload();

        auto *commercial = new presentation::CommercialPresenter(
            mainWindow->commercialView(), *m_commercial, m_runner, mainWindow);
        mainWindow->bindCommercial(*commercial);
        commercial->reload();

        // Finanzas solo existe para el Administrador: sin el menú no se llega
        // a la página, y el servicio vuelve a exigir el rol en cada operación.
        const bool financeAvailable = domain::FinanceAccess(session.role).canUseFinance();
        mainWindow->setFinanceAvailable(financeAvailable);
        if (financeAvailable) {
            auto *finance = new presentation::FinancePresenter(
                mainWindow->financeView(), *m_expenses, m_runner, session.role, mainWindow);
            mainWindow->bindFinance(*finance);
            finance->reload();
        }

        mainWindow->setSaleDetailsFactory([this, role = session.role](QWidget *parent, int folio) {
            auto *view = new SaleDetails(role, parent);
            connect(view, &SaleDetails::paymentPrintRequested, this,
                    [this, parent](const application::CommercialSaleDetailsDto &sale,
                                   const application::CommercialPaymentDto &payment) {
                        savePaymentNote(parent, sale, payment);
                    });
            connect(view, &SaleDetails::paymentReceiptRequested, this,
                    [this, parent](const application::CommercialPaymentDto &payment) {
                        savePaymentReceipt(parent, payment);
                    });
            connect(view, &SaleDetails::extraordinaryPaymentReceiptRequested, this,
                    [this, parent](const application::CommercialPaymentDto &payment) {
                        saveExtraordinaryPaymentReceipt(parent, payment);
                    });
            auto *presenter = new presentation::CommercialSaleDetailsPresenter(
                *view, *m_commercial, m_runner, folio, role, view);
            view->bind(*presenter);
            presenter->load();
            return view;
        });

        mainWindow->setWizardFactory([this](QWidget *parent) {
            auto *view = new VehicleWizardView(parent);
            auto *presenter = new presentation::VehicleWizardPresenter(
                *view, view->detailsView(), view->conditionsView(), view->filesView(),
                *m_registration, m_runner, m_settings.wizardFreeNavigation, view);
            view->bind(*presenter);
            presenter->start();
            return view;
        });

        mainWindow->setRecordFactory([this, role = session.role](QWidget *parent, int folio) {
            auto *view = new VehicleRecordView(parent);
            auto *presenter = new presentation::VehicleRecordPresenter(
                *view, view->detailsView(), view->conditionsView(), view->filesView(),
                *m_registration, *m_records, m_runner, folio, role, view);
            view->bind(*presenter);
            MaintenanceHistoryTableWidget &history = view->detailsView().maintenanceHistory();
            auto *maintenance = new presentation::MaintenanceHistoryPresenter(
                history, *m_maintenance, m_runner, folio, role, presenter);
            history.bind(*maintenance);
            connect(maintenance, &presentation::MaintenanceHistoryPresenter::maintenanceCostChanged,
                    presenter, &presentation::VehicleRecordPresenter::showMaintenanceCost);
            presenter->start();
            maintenance->start();
            return view;
        });

        // Configuraciones (US-07.1), solo para quien la puede ver: sin la
        // página, el menú no muestra el módulo. Los presenters son hijos de
        // la página y mueren antes que sus vistas.
        if (domain::SettingsAccess(session.role).canOpenSettings()) {
            auto *settingsPage = new SettingsView(mainWindow);
            auto *parameters = new presentation::SystemSettingsPresenter(
                settingsPage->systemSettings(), *m_systemSettings, m_runner, session,
                settingsPage);
            auto *balances = new presentation::CashBalancesPresenter(
                settingsPage->cashBalances(), *m_cashLedgerService, m_runner, session, settingsPage);
            auto *users = new presentation::UserManagementPresenter(
                settingsPage->userManagement(), *m_userAdministration, m_runner, session,
                settingsPage);
            settingsPage->bind(*parameters, *balances, *users);
            mainWindow->setSettingsPage(settingsPage);
            parameters->start();
            balances->start();
            users->start();
        }
        m_main = mainWindow;

        mainWindow->showMaximized();
        fade(mainWindow, 0.0, 1.0);
    });
}

void CompositionRoot::savePaymentNote(
    QWidget *parent, const application::CommercialSaleDetailsDto &sale,
    const application::CommercialPaymentDto &payment)
{
    QString error;
    const QString html = PaymentNoteTemplate::fillTemplate(sale, payment, &error);
    if (html.isEmpty()) {
        QMessageBox::warning(parent, QStringLiteral("Guardar pagaré"), error);
        return;
    }

    QString outputPath = QFileDialog::getSaveFileName(
        parent, QStringLiteral("Guardar pagaré"),
        PaymentNoteTemplate::suggestedFileName(payment),
        QStringLiteral("Documento PDF (*.pdf)"));
    if (outputPath.isEmpty())
        return;
    if (QFileInfo(outputPath).suffix().isEmpty())
        outputPath += QStringLiteral(".pdf");
    if (!PaymentNoteTemplate::writePdf(html, outputPath, &error))
        QMessageBox::warning(parent, QStringLiteral("Guardar pagaré"), error);
}

void CompositionRoot::savePaymentReceipt(
    QWidget *parent, const application::CommercialPaymentDto &payment)
{
    QString error;
    const QString html = PaymentReceiptTemplate::fillTemplate(payment, &error);
    if (html.isEmpty()) {
        QMessageBox::warning(parent, QStringLiteral("Guardar recibo de cobro"), error);
        return;
    }

    QString outputPath = QFileDialog::getSaveFileName(
        parent, QStringLiteral("Guardar recibo de cobro"),
        PaymentReceiptTemplate::suggestedFileName(payment),
        QStringLiteral("Documento PDF (*.pdf)"));
    if (outputPath.isEmpty())
        return;
    if (QFileInfo(outputPath).suffix().isEmpty())
        outputPath += QStringLiteral(".pdf");
    if (!PaymentReceiptTemplate::writePdf(html, outputPath, &error))
        QMessageBox::warning(parent, QStringLiteral("Guardar recibo de cobro"), error);
}

void CompositionRoot::saveExtraordinaryPaymentReceipt(
    QWidget *parent, const application::CommercialPaymentDto &payment)
{
    const QString downloadsDirectory =
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (downloadsDirectory.isEmpty()) {
        QMessageBox::warning(
            parent, QStringLiteral("Guardar recibo"),
            QStringLiteral("El pago quedó registrado, pero no se encontró la carpeta de Descargas."));
        return;
    }

    QString error;
    const QString html = PaymentReceiptTemplate::fillTemplate(payment, &error);
    if (html.isEmpty()) {
        QMessageBox::warning(
            parent, QStringLiteral("Guardar recibo"),
            QStringLiteral("El pago quedó registrado, pero no se pudo generar el recibo: %1")
                .arg(error));
        return;
    }

    QString outputPath = QFileDialog::getSaveFileName(
        parent, QStringLiteral("Guardar comprobante de pago extraordinario"),
        QDir(downloadsDirectory).filePath(
            PaymentReceiptTemplate::suggestedFileName(payment)),
        QStringLiteral("Documento PDF (*.pdf)"));
    if (outputPath.isEmpty())
        return;
    if (QFileInfo(outputPath).suffix().isEmpty())
        outputPath += QStringLiteral(".pdf");
    if (!PaymentReceiptTemplate::writePdf(html, outputPath, &error)) {
        QMessageBox::warning(
            parent, QStringLiteral("Guardar recibo"),
            QStringLiteral("El pago quedó registrado, pero no se pudo guardar el recibo: %1")
                .arg(error));
    }
}
