#ifndef APP_COMPOSITIONROOT_H
#define APP_COMPOSITIONROOT_H

#include "adapters/contract/pdfcontractgenerator.h"
#include "adapters/contract/pdfexpensereceiptgenerator.h"
#include "adapters/contract/pdfmaintenancereceiptgenerator.h"
#include "adapters/persistence/connectionpool.h"
#include "adapters/security/pbkdf2passwordhasher.h"
#include "app/appsettings.h"
#include "application/auth/dto/authdtos.h"
#include "application/commercial/dto/commercialdtos.h"
#include "presentation/common/tasks/pooledtaskrunner.h"

#include <QObject>
#include <QPointer>

#include <memory>

class LoginWindow;
class MainWindow;
class LocalFileStorage;
class SqlInventoryReader;
class SqlCashLedger;
class SqlCommercial;
class SqlMaintenanceRepository;
class SqlOperationalExpenseRepository;
class SqlReferenceDataReader;
class SqlCounterpartyDirectory;
class SqlSaleRepository;
class SqlSettingsRepository;
class SqlUserAccountRepository;
class SqlUserDirectory;
class SqlVehicleRecordReader;
class SqlVehicleRepository;
class QWidget;

namespace application {
class AuthenticationService;
class CashLedgerService;
class CommercialService;
class CounterpartyLookupService;
class InventoryService;
class MaintenanceService;
class OperationalExpenseService;
class SaleService;
class SystemSettingsService;
class UserAdministrationService;
class VehicleRecordService;
class VehicleRegistrationService;
}
namespace presentation {
class LoginPresenter;
}

// Raíz de composición: el único lugar que conoce todas las capas. Crea los
// adaptadores, los inyecta en los casos de uso, arma los presenters con sus
// vistas y decide qué ventana se ve. Antes todo esto vivía en lambdas
// anidadas de main.cpp.
//
// El orden de los miembros es el orden de vida: lo que se declara al final se
// destruye primero. El TaskRunner va al final para que, al cerrar, espere las
// tareas en curso antes de que se destruyan los servicios que usan.
class CompositionRoot final : public QObject
{
    Q_OBJECT

public:
    CompositionRoot();
    ~CompositionRoot() override;

    // Comprueba la base, siembra usuarios de prueba si el .env lo pide y
    // muestra el inicio de sesión. Devuelve false si la app no puede arrancar
    // (el usuario ya vio por qué).
    bool start();

private:
    void showMain(const application::SessionDto &session);
    void savePaymentNote(QWidget *parent,
                         const application::CommercialSaleDetailsDto &sale,
                         const application::CommercialPaymentDto &payment);
    void savePaymentReceipt(QWidget *parent,
                            const application::CommercialPaymentDto &payment);
    void saveExtraordinaryPaymentReceipt(
        QWidget *parent, const application::CommercialPaymentDto &payment);

    AppSettings m_settings;
    ConnectionPool m_pool;
    Pbkdf2PasswordHasher m_hasher;
    std::unique_ptr<SqlUserDirectory> m_users;
    std::unique_ptr<application::AuthenticationService> m_auth;
    std::unique_ptr<SqlVehicleRepository> m_vehicles;
    std::unique_ptr<LocalFileStorage> m_files;
    std::unique_ptr<SqlReferenceDataReader> m_referenceData;
    PdfContractGenerator m_contracts;
    std::unique_ptr<application::VehicleRegistrationService> m_registration;
    std::unique_ptr<SqlInventoryReader> m_inventoryReader;
    std::unique_ptr<application::InventoryService> m_inventory;
    std::unique_ptr<SqlCounterpartyDirectory> m_counterparties;
    std::unique_ptr<SqlSaleRepository> m_saleRepository;
    std::unique_ptr<application::CounterpartyLookupService> m_counterpartyLookup;
    std::unique_ptr<application::SaleService> m_saleService;
    std::unique_ptr<SqlVehicleRecordReader> m_recordReader;
    std::unique_ptr<application::VehicleRecordService> m_records;
    std::unique_ptr<SqlMaintenanceRepository> m_maintenanceRepository;
    PdfMaintenanceReceiptGenerator m_receipts;
    std::unique_ptr<application::MaintenanceService> m_maintenance;
    std::unique_ptr<SqlCommercial> m_commercialReader;
    std::unique_ptr<application::CommercialService> m_commercial;
    std::unique_ptr<SqlOperationalExpenseRepository> m_expenseRepository;
    PdfExpenseReceiptGenerator m_expenseReceipts;
    // Configuraciones (US-07.1): los parámetros del negocio y las cuentas.
    std::unique_ptr<SqlSettingsRepository> m_settingsRepository;
    std::unique_ptr<application::SystemSettingsService> m_systemSettings;
    std::unique_ptr<SqlUserAccountRepository> m_userAccounts;
    std::unique_ptr<application::UserAdministrationService> m_userAdministration;
    // Los saldos de Caja Chica, Cantidad Banco y Caja Fuerte.
    std::unique_ptr<SqlCashLedger> m_cashLedger;
    std::unique_ptr<application::CashLedgerService> m_cashLedgerService;
    // Después de m_cashLedger: lo usa, así que se destruye antes.
    std::unique_ptr<application::OperationalExpenseService> m_expenses;
    std::unique_ptr<LoginWindow> m_login;
    presentation::LoginPresenter *m_loginPresenter = nullptr;
    QPointer<MainWindow> m_main;
    presentation::PooledTaskRunner m_runner;
};

#endif // APP_COMPOSITIONROOT_H
