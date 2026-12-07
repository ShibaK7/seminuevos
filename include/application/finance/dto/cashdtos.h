#ifndef APPLICATION_FINANCE_DTO_CASHDTOS_H
#define APPLICATION_FINANCE_DTO_CASHDTOS_H

#include "domain/common/value_objects/validationresult.h"
#include "domain/finance/value_objects/cashmovement.h"

#include <QDate>
#include <QDateTime>
#include <QList>
#include <QString>

#include <optional>

namespace application {

// El saldo vigente de una cuenta, en centésimos.
struct CashBalanceDto
{
    domain::CashAccount account = domain::CashAccount::PettyCash;
    qint64 hundredths = 0;
    // Si ya se capturó su saldo inicial.
    bool opened = false;
    // La de su último movimiento; inválida si nunca se movió.
    QDateTime updatedAt;
};

// Un renglón de la bitácora, como se lista en Configuraciones.
struct CashMovementDto
{
    int id = -1;
    domain::CashAccount account = domain::CashAccount::PettyCash;
    // Con signo: positivo entró, negativo salió.
    qint64 hundredths = 0;
    domain::CashMovementKind kind = domain::CashMovementKind::Opening;
    QString concept;
    QDate date;
    QDateTime createdAt;
    // Quien lo hizo: quien lo capturó en Configuraciones o quien tenía la
    // sesión cuando una operación lo causó. Vacío en movimientos de antes de
    // que se anotara.
    QString userName;
};

// Los saldos (siempre los tres, en el orden de pantalla) y los movimientos
// más recientes.
struct CashOverviewResult
{
    enum class Status { Loaded, Denied, Failed };
    Status status = Status::Failed;
    QList<CashBalanceDto> balances;
    QList<CashMovementDto> movements;
    QString errorMessage; // en Failed
};

// Los saldos iniciales, que se capturan una sola vez por cuenta. Solo traen
// monto las cuentas que se abren ahora (las que seguían sin saldo inicial).
struct OpeningBalancesDto
{
    std::optional<qint64> pettyCashHundredths;
    std::optional<qint64> bankHundredths;
    std::optional<qint64> safeHundredths;
};

// El saldo inicial capturado para `account`; ninguno si no se abre ahora.
inline std::optional<qint64> openingOf(const OpeningBalancesDto &openings, domain::CashAccount account)
{
    switch (account) {
    case domain::CashAccount::PettyCash:
        return openings.pettyCashHundredths;
    case domain::CashAccount::Bank:
        return openings.bankHundredths;
    case domain::CashAccount::Safe:
        return openings.safeHundredths;
    }
    return std::nullopt;
}

// Ingreso a Caja Fuerte desde Caja Chica o Cantidad Banco.
struct SafeDepositDto
{
    domain::CashAccount source = domain::CashAccount::PettyCash;
    qint64 hundredths = 0;
};

// Salida de Caja Fuerte: cuándo salió, el concepto, cuánto y a dónde va.
struct SafeWithdrawalDto
{
    QDate date;
    QString concept;
    qint64 hundredths = 0;
    // Caja Chica o Cantidad Banco si el dinero regresa a ellas; ninguna si
    // sale del negocio (salida extraordinaria).
    std::optional<domain::CashAccount> destination;
};

struct CashWriteResult
{
    enum class Status {
        Saved,
        Rejected, // un campo no pasa (incluida la falta de saldo); ver validation
        Denied,   // el rol, o la cuenta ya no es Administrador activo
        Conflict, // los saldos iniciales ya se habían capturado
        Failed,   // falló la base
    };
    Status status = Status::Failed;
    domain::ValidationResult validation;
    QString errorMessage;
};

} // namespace application

#endif // APPLICATION_FINANCE_DTO_CASHDTOS_H
