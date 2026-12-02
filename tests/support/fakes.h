#ifndef TESTS_SUPPORT_FAKES_H
#define TESTS_SUPPORT_FAKES_H

// Dobles de prueba de los puertos y de las vistas. Cada uno implementa la misma
// interfaz que el adaptador o el widget real (polimorfismo), y por eso los
// casos de uso y los presenters se prueban sin base de datos, sin disco y sin
// ventanas.

#include "application/inventory/registration/ports/contractgenerator.h"
#include "application/common/ports/filestorage.h"
#include "application/finance/ports/expensereceiptgenerator.h"
#include "application/finance/ports/operationalexpenserepository.h"
#include "application/inventory/maintenance/ports/maintenancereceiptgenerator.h"
#include "application/inventory/maintenance/ports/maintenancerepository.h"
#include "application/inventory/ports/inventoryreader.h"
#include "application/auth/ports/passwordhasher.h"
#include "application/inventory/registration/ports/referencedatareader.h"
#include "application/auth/ports/userdirectory.h"
#include "application/inventory/registration/ports/vehiclerecordreader.h"
#include "application/inventory/registration/ports/vehiclerepository.h"
#include "domain/inventory/model/vehicle.h"
#include "presentation/finance/ifinanceview.h"
#include "presentation/inventory/iinventoryview.h"
#include "presentation/inventory/maintenance/imaintenancehistoryview.h"
#include "presentation/login/iloginview.h"
#include "presentation/common/tasks/taskrunner.h"

#include <QMap>
#include <QStringList>

#include <algorithm>
#include <functional>

namespace fakes {

// Corre el trabajo y la entrega en el momento, en el mismo hilo.
class InlineTaskRunner final : public presentation::TaskRunner
{
public:
    int submitted = 0;

protected:
    void submit(std::function<void()> work, std::function<void()> done) override
    {
        ++submitted;
        work();
        done();
    }
};

// Guarda las tareas y las corre cuando la prueba lo pide, en el orden que
// quiera: sirve para probar respuestas que llegan tarde o desordenadas.
class DeferredTaskRunner final : public presentation::TaskRunner
{
public:
    QList<std::function<void()>> works;
    QList<std::function<void()>> dones;

    // Corre la tarea `index` completa (trabajo y entrega).
    void finish(int index)
    {
        works.at(index)();
        dones.at(index)();
    }

protected:
    void submit(std::function<void()> work, std::function<void()> done) override
    {
        works << std::move(work);
        dones << std::move(done);
    }
};

class FakeInventoryReader final : public application::InventoryReader
{
public:
    QList<application::InventoryItemDto> items;
    QString failWith;
    QList<application::InventoryFilterDto> filters;

    QList<application::InventoryItemDto> search(const application::InventoryFilterDto &filter,
                                                QString *error) override
    {
        filters << filter;
        if (!failWith.isEmpty()) {
            if (error)
                *error = failWith;
            return {};
        }
        return items;
    }
};

class FakeInventoryView final : public presentation::IInventoryView
{
public:
    application::InventoryFilterDto currentFilter;
    QList<application::InventoryItemDto> shown;
    QStringList messages;
    QList<int> scrolledTo;

    application::InventoryFilterDto filter() const override { return currentFilter; }
    void showVehicles(const QList<application::InventoryItemDto> &vehicles) override { shown = vehicles; }
    void showInventoryMessage(const QString &message) override { messages << message; }
    void scrollToFolio(int folio) override { scrolledTo << folio; }
};

// Hash instantáneo y legible: "plain:<contraseña>".
class FakePasswordHasher final : public application::PasswordHasher
{
public:
    QString hash(const QString &plainPassword) const override
    {
        return QStringLiteral("plain:") + plainPassword;
    }
    bool verify(const QString &plainPassword, const QString &storedHash) const override
    {
        return storedHash == hash(plainPassword);
    }
};

class InMemoryUserDirectory final : public application::UserDirectory
{
public:
    QMap<QString, application::UserRecordDto> users;
    QString failWith; // si no está vacío, la consulta "falla" con este error
    int lookups = 0;
    int successfulLogins = 0;

    std::optional<application::UserRecordDto> findByUsername(const QString &username,
                                                             QString *error) override
    {
        ++lookups;
        if (!failWith.isEmpty()) {
            if (error)
                *error = failWith;
            return std::nullopt;
        }
        if (!users.contains(username))
            return std::nullopt;
        return users.value(username);
    }

    bool recordSuccessfulLogin(int, QString *error) override
    {
        ++successfulLogins;
        if (error)
            error->clear();
        return true;
    }
};

class InMemoryVehicleRepository final : public application::VehicleRepository
{
public:
    QStringList existingSerialNumbers;
    bool failNextAdd = false;
    bool duplicateOnAdd = false;
    // Si tiene valor, add() responde que Cantidad Banco no alcanza y solo
    // tiene eso (centésimos).
    std::optional<qint64> insufficientOnAdd;
    int adds = 0;
    int nextFolio = 100;

    // update(): lo que responde (por omisión, que guardó) y lo que recibió.
    UpdateOutcome updateOutcome = [] {
        UpdateOutcome outcome;
        outcome.ok = true;
        return outcome;
    }();
    int updates = 0;
    int updatedFolio = -1;
    QString updatedVersion;
    Expected updatedExpected;
    QString updatedSerialNumber;
    QString updatedInvoicePath;
    QList<domain::VehicleImage> updatedImages;
    QList<domain::VehicleDocument> updatedDocuments;

    // VIN de unidades ya guardadas, con su folio: al corregir una unidad, el
    // suyo no cuenta como de otra. Los de existingSerialNumbers son de
    // unidades que no importan aquí (siempre de otra).
    QMap<QString, int> serialFolios;

    bool serialNumberExists(const QString &serialNumber, QString *) override
    {
        return existingSerialNumbers.contains(serialNumber) || serialFolios.contains(serialNumber);
    }
    bool serialNumberExistsElsewhere(const QString &serialNumber, int folio, QString *) override
    {
        if (existingSerialNumbers.contains(serialNumber))
            return true;
        return serialFolios.contains(serialNumber) && serialFolios.value(serialNumber) != folio;
    }
    UpdateOutcome update(domain::Vehicle &vehicle, const Expected &expected) override
    {
        ++updates;
        updatedFolio = vehicle.folio();
        updatedVersion = expected.vehicleVersion;
        updatedExpected = expected;
        updatedSerialNumber = vehicle.serialNumber();
        updatedInvoicePath = vehicle.invoiceFilePath();
        updatedImages = vehicle.images();
        updatedDocuments = vehicle.documents();
        return updateOutcome;
    }
    SaveOutcome add(domain::Vehicle &vehicle) override
    {
        ++adds;
        SaveOutcome outcome;
        if (duplicateOnAdd) {
            outcome.duplicateSerialNumber = true;
            outcome.errorMessage = QStringLiteral("duplicate key vehicles_serial_number_key");
            return outcome;
        }
        if (failNextAdd) {
            outcome.errorMessage = QStringLiteral("server closed the connection");
            return outcome;
        }
        if (insufficientOnAdd) {
            outcome.insufficientFunds = true;
            outcome.fundsAccount = domain::CashAccount::Bank;
            outcome.availableHundredths = *insufficientOnAdd;
            return outcome;
        }
        outcome.ok = true;
        outcome.folio = nextFolio++;
        vehicle.assignFolio(outcome.folio);
        return outcome;
    }
};

// Almacén falso: anota lo que se guarda y lo que se borra. failAtStore = n
// hace fallar la n-ésima copia (1 = la primera).
class FakeFileStorage final : public application::FileStorage
{
public:
    QStringList stored;
    QStringList removed;
    int failAtStore = 0;

    Stored store(const QString &vehicleKey, const QString &sourcePath, Kind) override
    {
        Stored result;
        if (failAtStore > 0 && stored.size() + 1 == failAtStore) {
            result.errorMessage = QStringLiteral("disco lleno");
            return result;
        }
        result.ok = true;
        result.relativePath = QStringLiteral("vehicles/%1/%2").arg(vehicleKey, sourcePath);
        stored << result.relativePath;
        return result;
    }
    bool remove(const QString &relativePath) override
    {
        removed << relativePath;
        return true;
    }
    // La raíz del almacén, que absolutePath() antepone. Vacía, devuelve la
    // ruta tal cual.
    QString root;
    QString absolutePath(const QString &relativePath) const override
    {
        return root.isEmpty() ? relativePath : root + QLatin1Char('/') + relativePath;
    }

    // Lo que inspect() responde por ruta. Sin entrada, el archivo "existe",
    // se abre y su contenido es PNG.
    QMap<QString, domain::FileFacts> facts;
    QString temporaryError; // si no está vacío, copyToTemporary() falla así
    QStringList temporaryCopies;

    domain::FileFacts inspect(const QString &sourcePath) const override
    {
        if (facts.contains(sourcePath))
            return facts.value(sourcePath);
        domain::FileFacts file;
        file.fileName = sourcePath.section(QLatin1Char('/'), -1);
        file.suffix = file.fileName.section(QLatin1Char('.'), -1);
        file.isReadableFile = true;
        file.size = 100;
        file.opened = true;
        file.contentTypes << QStringLiteral("image/png");
        return file;
    }
    QByteArray read(const QString &sourcePath) const override { return sourcePath.toUtf8(); }
    QByteArray readThumbnail(const QString &imagePath, int, int) const override
    {
        return QByteArray("miniatura:") + imagePath.toUtf8();
    }
    application::TemporaryFileDto copyToTemporary(const QString &sourcePath,
                                                  const QString &fileName) override
    {
        application::TemporaryFileDto result;
        if (!temporaryError.isEmpty()) {
            result.errorMessage = temporaryError;
            return result;
        }
        temporaryCopies << sourcePath;
        result.ok = true;
        result.path = QStringLiteral("/tmp/") + fileName;
        return result;
    }
};

class FakeReferenceDataReader final : public application::ReferenceDataReader
{
public:
    std::optional<double> uma = 117.31;
    // El tope de efectivo en UMA que fijó el Administrador.
    int umaMultiple = domain::CashLimitTerms::kLegalUmaMultiple;
    // Si no está vacío, el checklist "falla" con este error.
    QString checklistError;

    QList<application::CatalogOptionDto> vehicleCategories(QString *) override
    {
        return {{1, QStringLiteral("Automóvil"), -1}, {5, QStringLiteral("Sedán"), 1}};
    }
    QList<application::CatalogOptionDto> brands(QString *) override
    {
        return {{3, QStringLiteral("Nissan"), -1}};
    }
    QList<application::CatalogOptionDto> fuelTypes(QString *) override
    {
        return {{1, QStringLiteral("Gasolina"), -1}};
    }
    QList<application::ChecklistItemDto> conditionChecklist(QString *error) override
    {
        if (!checklistError.isEmpty()) {
            if (error)
                *error = checklistError;
            return {};
        }
        return {{7, QStringLiteral("Exterior"), QStringLiteral("Llantas")}};
    }
    domain::CashLimitTerms cashLimitTerms(QString *) override
    {
        return {uma.value_or(0.0), umaMultiple};
    }
    // Lo que hay en cada cuenta de dinero; vacío por omisión (no se revisa).
    QMap<domain::CashAccount, qint64> cash;
    QMap<domain::CashAccount, qint64> cashAvailable(QString *) override
    {
        return cash;
    }
    // Si no está vacío, el catálogo de mantenimientos "falla" con este error.
    QString maintenanceTypesError;
    QList<application::CatalogOptionDto> maintenanceTypes(QString *error) override
    {
        if (!maintenanceTypesError.isEmpty()) {
            if (error)
                *error = maintenanceTypesError;
            return {};
        }
        return {{1, QStringLiteral("Mecánica"), -1}, {5, QStringLiteral("Llantas"), -1}};
    }
};

// Los expedientes "guardados", por folio. Un folio que no está no existe;
// failWith hace fallar la lectura con ese error.
class FakeVehicleRecordReader final : public application::VehicleRecordReader
{
public:
    QMap<int, application::VehicleRecordDto> records;
    QString failWith;
    QList<int> reads;

    std::optional<application::VehicleRecordDto> findByFolio(int folio, QString *error) override
    {
        reads << folio;
        if (!failWith.isEmpty()) {
            if (error)
                *error = failWith;
            return std::nullopt;
        }
        if (!records.contains(folio))
            return std::nullopt;
        return records.value(folio);
    }
};

class FakeContractGenerator final : public application::ContractGenerator
{
public:
    QList<domain::ContractData> generated;
    Outcome generate(const domain::ContractData &contract, const QString &) override
    {
        generated << contract;
        return {true, QString()};
    }
};

class FakeLoginView final : public presentation::ILoginView
{
public:
    QList<bool> busyChanges;
    QStringList errors;

    void setBusy(bool busy) override { busyChanges.append(busy); }
    void showLoginError(const QString &message) override { errors.append(message); }
};

// El historial "guardado", por folio. Cada alta recibe un id nuevo y suma su
// costo al total de su folio, como la subtabla de la operación; un folio sin
// total en `totals` es una unidad sin ese renglón. failWith hace fallar las
// dos operaciones con ese error.
class InMemoryMaintenanceRepository final : public application::MaintenanceRepository
{
public:
    QMap<int, QList<application::MaintenanceItemDto>> byFolio;
    QMap<int, double> totals;
    QString failWith;
    int nextId = 100;
    QList<domain::MaintenanceRecord> added;

    QList<application::MaintenanceItemDto> listForVehicle(int folio, QString *error) override
    {
        if (!failWith.isEmpty()) {
            if (error)
                *error = failWith;
            return {};
        }
        return byFolio.value(folio);
    }

    // Simula que la cuenta se quedó sin saldo al guardar (otra sesión lo
    // gastó después de la revisión del servicio).
    std::optional<qint64> insufficientAvailable;

    AddOutcome add(const domain::MaintenanceRecord &record) override
    {
        AddOutcome outcome;
        if (!failWith.isEmpty()) {
            outcome.errorMessage = failWith;
            return outcome;
        }
        if (insufficientAvailable) {
            outcome.insufficientFunds = true;
            outcome.fundsAccount = domain::accountFor(*record.paymentMethod());
            outcome.availableHundredths = *insufficientAvailable;
            return outcome;
        }
        added << record;
        application::MaintenanceItemDto item;
        item.id = nextId++;
        item.date = record.date();
        item.typeName = QStringLiteral("Tipo %1").arg(record.typeId());
        item.cost = record.cost().toDouble();
        item.paymentMethod = record.paymentMethod();
        item.description = record.description();
        byFolio[record.vehicleFolio()].prepend(item);
        if (totals.contains(record.vehicleFolio())) {
            totals[record.vehicleFolio()] += item.cost;
            outcome.maintenanceCostTotal = totals.value(record.vehicleFolio());
        }
        outcome.ok = true;
        outcome.id = item.id;
        return outcome;
    }

    bool updateDescription(int id, const QString &description, QString *error) override
    {
        if (failWith.isEmpty()) {
            for (auto &items : byFolio) {
                for (application::MaintenanceItemDto &item : items) {
                    if (item.id == id) {
                        item.description = description;
                        return true;
                    }
                }
            }
        }
        if (error)
            *error = failWith.isEmpty() ? QStringLiteral("no existe") : failWith;
        return false;
    }

    bool markReceiptPrinted(int id, QString *error) override
    {
        if (failWith.isEmpty()) {
            for (auto &items : byFolio) {
                for (application::MaintenanceItemDto &item : items) {
                    if (item.id == id) {
                        item.receiptPrinted = true;
                        markedPrinted << id;
                        return true;
                    }
                }
            }
        }
        if (error)
            *error = failWith.isEmpty() ? QStringLiteral("no existe") : failWith;
        return false;
    }
    QList<int> markedPrinted;
};

// Anota cada recibo que se le pidió; failWith lo hace fallar con ese error.
class FakeMaintenanceReceiptGenerator final : public application::MaintenanceReceiptGenerator
{
public:
    QList<application::MaintenanceItemDto> generated;
    QStringList paths;
    QString failWith;

    Outcome generate(const application::MaintenanceItemDto &maintenance,
                     const QString &outputPath) override
    {
        Outcome outcome;
        if (!failWith.isEmpty()) {
            outcome.errorMessage = failWith;
            return outcome;
        }
        generated << maintenance;
        paths << outputPath;
        outcome.ok = true;
        return outcome;
    }
};

// Anota lo que el presenter le pidió al historial y a su formulario de alta.
class FakeMaintenanceHistoryView final : public presentation::IMaintenanceHistoryView
{
public:
    QList<bool> busyChanges;
    QList<QList<application::CatalogOptionDto>> openedForms;
    QStringList warnings;
    QList<QList<application::MaintenanceItemDto>> shownHistories;
    QList<int> checkedReceipts;
    QList<bool> formBusyChanges;
    QList<QList<domain::ValidationError>> formErrors;
    int formsClosed = 0;
    // El renglón "seleccionado" y la ruta que "elige" el usuario (vacía es
    // cancelar).
    int selectedId = -1;
    QString receiptPath = QStringLiteral("C:/recibos/recibo.pdf");
    QStringList suggestedReceiptNames;
    QStringList openedDocuments;
    // Lo que "contesta" el usuario a "¿Desea actualizar el campo Descripción?".
    bool acceptDescriptionUpdate = true;
    int descriptionConfirmations = 0;
    QStringList informations;

    void setBusy(bool busy) override { busyChanges.append(busy); }
    void showMaintenances(const QList<application::MaintenanceItemDto> &items) override
    {
        shownHistories.append(items);
    }
    void checkReceipt(int maintenanceId) override { checkedReceipts.append(maintenanceId); }
    int selectedMaintenanceId() override { return selectedId; }
    QString askReceiptPath(const QString &suggestedName) override
    {
        suggestedReceiptNames << suggestedName;
        return receiptPath;
    }
    void openDocument(const QString &path) override { openedDocuments << path; }
    void showWarning(const QString &title, const QString &) override { warnings.append(title); }
    void showInformation(const QString &message) override { informations.append(message); }
    bool confirmDescriptionUpdate() override
    {
        ++descriptionConfirmations;
        return acceptDescriptionUpdate;
    }
    void askNewMaintenance(const QList<application::CatalogOptionDto> &maintenanceTypes) override
    {
        openedForms.append(maintenanceTypes);
    }
    void setMaintenanceFormBusy(bool busy) override { formBusyChanges.append(busy); }
    void showMaintenanceFormErrors(const QList<domain::ValidationError> &errors) override
    {
        formErrors.append(errors);
    }
    void closeMaintenanceForm() override { ++formsClosed; }
};

// Los gastos "guardados". Cada alta recibe el folio siguiente y la
// descripción de su tipo, como el INSERT real. failWith hace fallar todas las
// operaciones con ese error.
class InMemoryOperationalExpenseRepository final : public application::OperationalExpenseRepository
{
public:
    QList<application::ExpenseTypeOptionDto> types;
    QList<application::OperationalExpenseItemDto> items;
    QList<domain::OperationalExpense> added;
    QString failWith;
    int nextFolio = 1;

    QList<application::ExpenseTypeOptionDto> expenseTypes(QString *error) override
    {
        if (!failWith.isEmpty()) {
            if (error)
                *error = failWith;
            return {};
        }
        return types;
    }

    // El último filtro con que se leyó y cuántas veces se leyó.
    application::OperationalExpenseFilterDto lastFilter;
    int listCalls = 0;
    QList<application::OperationalExpenseItemDto> list(
        const application::OperationalExpenseFilterDto &filter, QString *error) override
    {
        lastFilter = filter;
        ++listCalls;
        if (!failWith.isEmpty()) {
            if (error)
                *error = failWith;
            return {};
        }
        QList<application::OperationalExpenseItemDto> matching;
        for (const application::OperationalExpenseItemDto &item : items) {
            if ((!filter.month || item.date.month() == *filter.month)
                && (!filter.year || item.date.year() == *filter.year))
                matching << item;
        }
        return matching;
    }

    double totalBetween(const QDate &from, const QDate &to, QString *error) override
    {
        if (!failWith.isEmpty()) {
            if (error)
                *error = failWith;
            return 0.0;
        }
        double total = 0.0;
        for (const application::OperationalExpenseItemDto &item : items) {
            if (item.date >= from && item.date < to)
                total += item.total;
        }
        return total;
    }

    // Como el SELECT DISTINCT: los años de los gastos guardados, del más
    // reciente al más viejo. failYearsWith hace fallar solo esta lectura.
    QString failYearsWith;
    QList<int> expenseYears(QString *error) override
    {
        const QString failure = failWith.isEmpty() ? failYearsWith : failWith;
        if (!failure.isEmpty()) {
            if (error)
                *error = failure;
            return {};
        }
        QList<int> years;
        for (const application::OperationalExpenseItemDto &item : items) {
            if (!years.contains(item.date.year()))
                years << item.date.year();
        }
        std::sort(years.begin(), years.end(), std::greater<int>());
        return years;
    }

    // Simula que la cuenta se quedó sin saldo al guardar (otra sesión lo
    // gastó después de la revisión del servicio).
    std::optional<qint64> insufficientAvailable;

    AddOutcome add(const domain::OperationalExpense &expense) override
    {
        AddOutcome outcome;
        if (!failWith.isEmpty()) {
            outcome.errorMessage = failWith;
            return outcome;
        }
        if (insufficientAvailable) {
            outcome.insufficientFunds = true;
            outcome.fundsAccount = domain::accountFor(*expense.paymentMethod());
            outcome.availableHundredths = *insufficientAvailable;
            return outcome;
        }
        added << expense;
        application::OperationalExpenseItemDto item;
        item.folio = nextFolio++;
        item.date = expense.date();
        for (const application::ExpenseTypeOptionDto &type : types) {
            if (type.id == expense.typeId()) {
                item.typeName = type.name;
                item.description = type.description;
            }
        }
        item.hasInvoice = expense.hasInvoice();
        item.invoiceNumber = expense.invoiceNumber();
        item.subtotal = expense.amounts()->subtotal().toDouble();
        item.iva = expense.amounts()->iva().toDouble();
        item.total = expense.amounts()->total().toDouble();
        item.paymentMethod = expense.paymentMethod();
        items.prepend(item);
        outcome.ok = true;
        outcome.folio = item.folio;
        return outcome;
    }

    bool updateInvoice(int folio, bool hasInvoice, const QString &invoiceNumber,
                       QString *error) override
    {
        if (failWith.isEmpty()) {
            for (application::OperationalExpenseItemDto &item : items) {
                if (item.folio == folio) {
                    item.hasInvoice = hasInvoice;
                    item.invoiceNumber = invoiceNumber;
                    ++invoiceUpdates;
                    return true;
                }
            }
        }
        if (error)
            *error = failWith.isEmpty() ? QStringLiteral("no existe") : failWith;
        return false;
    }
    int invoiceUpdates = 0;
};

// Anota cada recibo de gasto que se le pidió; failWith lo hace fallar.
class FakeExpenseReceiptGenerator final : public application::ExpenseReceiptGenerator
{
public:
    QList<application::OperationalExpenseItemDto> generated;
    QStringList paths;
    QString failWith;

    Outcome generate(const application::OperationalExpenseItemDto &expense,
                     const QString &outputPath) override
    {
        Outcome outcome;
        if (!failWith.isEmpty()) {
            outcome.errorMessage = failWith;
            return outcome;
        }
        generated << expense;
        paths << outputPath;
        outcome.ok = true;
        return outcome;
    }
};

// Anota lo que el presenter le pidió a la página de Finanzas y a su
// formulario de alta.
class FakeFinanceView final : public presentation::IFinanceView
{
public:
    QList<bool> busyChanges;
    QList<QList<application::OperationalExpenseItemDto>> shownExpenses;
    QStringList warnings;
    QList<int> editedInvoiceNumbers;
    QList<QList<application::ExpenseTypeOptionDto>> openedForms;
    QList<bool> formBusyChanges;
    QList<QList<domain::ValidationError>> formErrors;
    int formsClosed = 0;

    void setBusy(bool busy) override { busyChanges.append(busy); }
    void showExpenses(const QList<application::OperationalExpenseItemDto> &items) override
    {
        shownExpenses.append(items);
    }
    void showWarning(const QString &title, const QString &) override { warnings.append(title); }
    QList<QList<int>> shownYears;
    void showYears(const QList<int> &years) override { shownYears.append(years); }
    QList<QList<application::CashBalanceDto>> shownBalances;
    void showBalances(const QList<application::CashBalanceDto> &balances) override
    {
        shownBalances.append(balances);
    }
    QList<application::MonthlyExpenseSummaryDto> shownSummaries;
    void showMonthlySummary(const application::MonthlyExpenseSummaryDto &summary) override
    {
        shownSummaries.append(summary);
    }
    void editInvoiceNumber(int folio) override { editedInvoiceNumbers.append(folio); }
    // Lo que "contesta" el usuario a cada confirmación de la tabla.
    bool acceptInvoiceUpdate = true;
    bool acceptInvoiceNumberUpdate = true;
    int invoiceConfirmations = 0;
    int invoiceNumberConfirmations = 0;
    bool confirmInvoiceUpdate() override
    {
        ++invoiceConfirmations;
        return acceptInvoiceUpdate;
    }
    bool confirmInvoiceNumberUpdate() override
    {
        ++invoiceNumberConfirmations;
        return acceptInvoiceNumberUpdate;
    }
    // El renglón "seleccionado" y la ruta que "elige" el usuario (vacía es
    // cancelar).
    int selectedFolio = -1;
    QString receiptPath = QStringLiteral("C:/recibos/recibo.pdf");
    QStringList suggestedReceiptNames;
    QStringList openedDocuments;
    int selectedExpenseFolio() override { return selectedFolio; }
    QString askReceiptPath(const QString &suggestedName) override
    {
        suggestedReceiptNames << suggestedName;
        return receiptPath;
    }
    void openDocument(const QString &path) override { openedDocuments << path; }
    // Lo que contesta a "Falta el No. Factura": true es capturarlo.
    bool captureMissingInvoiceNumber = true;
    int missingInvoiceNumberAlerts = 0;
    bool askForMissingInvoiceNumber() override
    {
        ++missingInvoiceNumberAlerts;
        return captureMissingInvoiceNumber;
    }
    void askNewExpense(const QList<application::ExpenseTypeOptionDto> &expenseTypes) override
    {
        openedForms.append(expenseTypes);
    }
    void setExpenseFormBusy(bool busy) override { formBusyChanges.append(busy); }
    void showExpenseFormErrors(const QList<domain::ValidationError> &errors) override
    {
        formErrors.append(errors);
    }
    void closeExpenseForm() override { ++formsClosed; }
};

} // namespace fakes

#endif // TESTS_SUPPORT_FAKES_H
