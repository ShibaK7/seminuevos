#include "application/inventory/maintenance/services/maintenanceservice.h"

#include "domain/common/value_objects/moneyamount.h"
#include "domain/finance/rules/cashflowrules.h"
#include "domain/finance/rules/cashmovementpolicy.h"
#include "domain/inventory/model/maintenancerecord.h"
#include "domain/inventory/rules/vehiclerecordaccess.h"

namespace application {

namespace {

bool canUseHistory(domain::UserRole role)
{
    return domain::VehicleRecordAccess(role).canSeeMaintenanceHistory();
}

} // namespace

MaintenanceService::MaintenanceService(MaintenanceRepository &maintenances,
                                       ReferenceDataReader &referenceData,
                                       MaintenanceReceiptGenerator &receipts)
    : m_maintenances(maintenances)
    , m_referenceData(referenceData)
    , m_receipts(receipts)
{
}

MaintenanceFormLookupsResult MaintenanceService::formLookups(domain::UserRole role) const
{
    using Status = MaintenanceFormLookupsResult::Status;
    MaintenanceFormLookupsResult result;
    if (!canUseHistory(role)) {
        result.status = Status::Denied;
        return result;
    }

    QString error;
    result.maintenanceTypes = m_referenceData.maintenanceTypes(&error);
    if (!error.isEmpty()) {
        result.status = Status::Failed;
        result.maintenanceTypes.clear();
        result.errorMessage = error;
        return result;
    }
    result.status = Status::Loaded;
    return result;
}

MaintenanceHistoryResult MaintenanceService::history(int folio, domain::UserRole role) const
{
    using Status = MaintenanceHistoryResult::Status;
    MaintenanceHistoryResult result;
    if (!canUseHistory(role)) {
        result.status = Status::Denied;
        return result;
    }

    QString error;
    result.items = m_maintenances.listForVehicle(folio, &error);
    if (!error.isEmpty()) {
        result.status = Status::Failed;
        result.items.clear();
        result.errorMessage = error;
        return result;
    }
    result.status = Status::Loaded;
    return result;
}

MaintenanceAddResult MaintenanceService::add(const NewMaintenanceDto &maintenance,
                                             domain::UserRole role) const
{
    using Status = MaintenanceAddResult::Status;
    MaintenanceAddResult result;
    if (!canUseHistory(role)) {
        result.status = Status::Denied;
        return result;
    }

    const domain::MaintenanceRecord record(maintenance.vehicleFolio, maintenance.date,
                                           maintenance.maintenanceTypeId.value_or(-1),
                                           maintenance.cost, maintenance.paymentMethod,
                                           maintenance.description);
    const domain::ValidationResult validation = record.validate();
    if (!validation.isValid()) {
        result.status = Status::Rejected;
        result.validation = validation;
        return result;
    }

    // Antes de tocar la base: la cuenta del método de pago debe alcanzar para
    // el costo. Es solo para marcarlo en el formulario; el adaptador lo vuelve
    // a comprobar al guardar, por si otra sesión gastó ese dinero mientras
    // tanto. Los saldos llegan por el mismo puerto que usa el alta de
    // unidades: una cuenta sin saldo inicial tiene $0.00.
    QString cashError;
    const QMap<domain::CashAccount, qint64> available = m_referenceData.cashAvailable(&cashError);
    if (!cashError.isEmpty()) {
        result.status = Status::Failed;
        result.errorMessage = QStringLiteral("No se pudieron leer los saldos: %1").arg(cashError);
        return result;
    }
    for (const domain::CashMovement &movement : domain::CashFlowRules::forMaintenance(
             *record.paymentMethod(), *domain::MoneyAmount::toCents(record.cost()), QString(),
             QDate())) {
        const auto balance = available.constFind(movement.account());
        if (balance != available.cend() && -movement.hundredths() > *balance) {
            result.status = Status::Rejected;
            result.validation.addError(QStringLiteral("paymentMethod"),
                                       domain::CashMovementPolicy::insufficientFundsMessage(
                                           movement.account(), *balance));
            return result;
        }
    }

    const MaintenanceRepository::AddOutcome outcome = m_maintenances.add(record);
    if (outcome.insufficientFunds) {
        result.status = Status::Rejected;
        result.validation.addError(QStringLiteral("paymentMethod"),
                                   domain::CashMovementPolicy::insufficientFundsMessage(
                                       outcome.fundsAccount, outcome.availableHundredths));
        return result;
    }
    if (!outcome.ok) {
        result.status = Status::Failed;
        result.errorMessage = outcome.errorMessage;
        return result;
    }
    result.status = Status::Saved;
    result.id = outcome.id;
    result.maintenanceCostTotal = outcome.maintenanceCostTotal;
    return result;
}

MaintenanceDescriptionUpdateResult MaintenanceService::updateDescription(
    int id, const QString &description, domain::UserRole role) const
{
    using Status = MaintenanceDescriptionUpdateResult::Status;
    MaintenanceDescriptionUpdateResult result;
    if (!canUseHistory(role)) {
        result.status = Status::Denied;
        return result;
    }

    const domain::ValidationResult validation =
        domain::MaintenanceRecord::validateDescription(description);
    if (!validation.isValid()) {
        result.status = Status::Rejected;
        result.validation = validation;
        return result;
    }

    QString error;
    if (!m_maintenances.updateDescription(id, description.trimmed(), &error)) {
        result.status = Status::Failed;
        result.errorMessage = error;
        return result;
    }
    result.status = Status::Updated;
    return result;
}

MaintenanceReceiptGenerator::Outcome MaintenanceService::generateReceipt(
    const MaintenanceItemDto &maintenance, const QString &outputPath, domain::UserRole role) const
{
    if (!canUseHistory(role)) {
        MaintenanceReceiptGenerator::Outcome denied;
        denied.errorMessage = QStringLiteral("Tu rol no puede imprimir recibos de mantenimiento.");
        return denied;
    }
    return m_receipts.generate(maintenance, outputPath);
}

MaintenanceReceiptMarkResult MaintenanceService::markReceiptPrinted(int id,
                                                                   domain::UserRole role) const
{
    using Status = MaintenanceReceiptMarkResult::Status;
    MaintenanceReceiptMarkResult result;
    if (!canUseHistory(role)) {
        result.status = Status::Denied;
        return result;
    }
    QString error;
    if (!m_maintenances.markReceiptPrinted(id, &error)) {
        result.status = Status::Failed;
        result.errorMessage = error;
        return result;
    }
    result.status = Status::Marked;
    return result;
}

} // namespace application
