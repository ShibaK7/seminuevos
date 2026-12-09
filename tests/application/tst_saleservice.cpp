#include "application/commercial/sales/services/saleservice.h"
#include "application/commercial/services/refinancingcalculator.h"
#include "application/inventory/registration/ports/referencedatareader.h"

#include <QtTest>

namespace {

class FakeSaleRepository final : public application::SaleRepository
{
public:
    QList<application::SaleVehicleOptionDto> searchAvailableVehicles(const QString &text,
                                                                       QString *error) override
    {
        lastVehicleQuery = text;
        if (error)
            error->clear();
        return vehicleResults;
    }

    QList<application::SaleVendorOptionDto> searchVendors(const QString &text,
                                                           QString *error) override
    {
        ++vendorSearchCalls;
        lastVendorQuery = text;
        if (error)
            error->clear();
        return vendorResults;
    }

    application::SaleRegistrationResultDto registerSale(
        const application::SaleRegistrationDto &sale) override
    {
        ++registerCalls;
        lastSale = sale;
        application::SaleRegistrationResultDto result;
        result.status = application::SaleRegistrationResultDto::Status::Registered;
        result.saleFolio = 91;
        return result;
    }

    QString lastVehicleQuery;
    QString lastVendorQuery;
    QList<application::SaleVehicleOptionDto> vehicleResults;
    QList<application::SaleVendorOptionDto> vendorResults;
    application::SaleRegistrationDto lastSale;
    int registerCalls = 0;
    int vendorSearchCalls = 0;
};

class FakeCounterpartyDirectory final : public application::CounterpartyDirectory
{
public:
    QList<application::CounterpartyDto> search(const QString &query, QString *error) override
    {
        lastQuery = query;
        if (error)
            error->clear();
        return results;
    }

    application::CounterpartyUpdateResultDto update(
        const application::CounterpartyDto &counterparty) override
    {
        ++updateCalls;
        lastUpdated = counterparty;
        return {updateSucceeds, {}, updateSucceeds ? QString() : QStringLiteral("update failed")};
    }

    QString lastQuery;
    QList<application::CounterpartyDto> results;
    application::CounterpartyDto lastUpdated;
    int updateCalls = 0;
    bool updateSucceeds = true;
};

class FakeReferenceDataReader final : public application::ReferenceDataReader
{
public:
    QList<application::CatalogOptionDto> vehicleCategories(QString *error) override
    {
        clearError(error);
        return {};
    }
    QList<application::CatalogOptionDto> brands(QString *error) override
    {
        clearError(error);
        return {};
    }
    QList<application::CatalogOptionDto> fuelTypes(QString *error) override
    {
        clearError(error);
        return {};
    }
    QList<application::ChecklistItemDto> conditionChecklist(QString *error) override
    {
        clearError(error);
        return {};
    }
    domain::CashLimitTerms cashLimitTerms(QString *error) override
    {
        ++umaReads;
        if (error)
            *error = readError;
        return {umaValue.value_or(0.0), umaMultiple};
    }
    QMap<domain::CashAccount, qint64> cashAvailable(QString *) override { return {}; }
    QList<application::CatalogOptionDto> maintenanceTypes(QString *error) override
    {
        clearError(error);
        return {};
    }

    std::optional<double> umaValue = 117.31;
    int umaMultiple = domain::CashLimitTerms::kLegalUmaMultiple;
    QString readError;
    int umaReads = 0;

private:
    static void clearError(QString *error)
    {
        if (error)
            error->clear();
    }
};

application::SaleRegistrationDto validCashSale()
{
    application::SaleRegistrationDto sale;
    sale.vehicleFolio = 12;
    sale.vendorId = 3;
    sale.saleDate = QDate(2026, 10, 22);
    sale.buyer.fullName = QStringLiteral("Comprador Ejemplo");
    sale.buyer.streetAddress = QStringLiteral("Av. Ejemplo 123");
    sale.buyer.suburb = QStringLiteral("Centro");
    sale.buyer.locality = QStringLiteral("Monterrey");
    sale.buyer.state = QStringLiteral("Nuevo León");
    sale.buyer.postalCode = QStringLiteral("64000");
    sale.buyer.phone = QStringLiteral("8180000000");
    sale.buyer.email = QStringLiteral("comprador@example.com");
    sale.paymentType = domain::PaymentType::Contado;
    sale.paymentMethod = domain::PaymentMethod::Transferencia;
    sale.subtotal = 100000.0;
    sale.iva = 16000.0;
    sale.totalAmount = 116000.0;
    sale.observations = QStringLiteral("Venta de prueba");
    return sale;
}

// Una venta a crédito completa: enganche por transferencia y dos cuotas sin
// interés que cuadran con el precio.
application::SaleRegistrationDto validCreditSale(double total = 116000.0, double downPayment = 16000.0)
{
    application::SaleRegistrationDto sale = validCashSale();
    sale.paymentType = domain::PaymentType::Credito;
    sale.paymentMethod.reset();
    sale.subtotal = total;
    sale.iva = 0.0;
    sale.totalAmount = total;
    sale.buyer.nationalId = QStringLiteral("BUYER-CREDIT");
    application::SaleBuyerDto guarantor = sale.buyer;
    guarantor.fullName = QStringLiteral("Aval Ejemplo");
    guarantor.nationalId = QStringLiteral("AVAL-CREDIT");

    application::SaleFinancingDto financing;
    financing.downPayment = downPayment;
    financing.downPaymentMethod = domain::PaymentMethod::Transferencia;
    financing.amountToFinance = total - downPayment;
    financing.interestRatePercent = 0.0;
    financing.monthsTerm = 2;
    financing.monthlyPayment = (total - downPayment) / 2.0;
    financing.finalPrice = total;
    financing.guarantor = guarantor;
    for (int number = 1; number <= 2; ++number) {
        application::SaleInstallmentDto installment;
        installment.number = number;
        installment.dueDate = sale.saleDate.addMonths(number);
        installment.expectedAmount = financing.monthlyPayment;
        installment.capitalAllocation = financing.monthlyPayment;
        installment.remainingBalance = financing.monthlyPayment * (2 - number);
        financing.installments << installment;
    }
    sale.financing = financing;
    return sale;
}

} // namespace

class TstSaleService : public QObject
{
    Q_OBJECT

private slots:
    void searchWaitsForThreeCharacters()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        application::SaleService service(repository, counterparties);

        QVERIFY(service.searchAvailableVehicles(QStringLiteral("  ab ")).vehicles.isEmpty());
        QVERIFY(repository.lastVehicleQuery.isEmpty());
        QVERIFY(service.searchVendors(QStringLiteral("xy")).vendors.isEmpty());
        QVERIFY(repository.lastVendorQuery.isEmpty());

        (void)service.searchAvailableVehicles(QStringLiteral("  civic "));
        QCOMPARE(repository.lastVehicleQuery, QStringLiteral("civic"));
        (void)service.searchVendors(QStringLiteral("  Ana "));
        QCOMPARE(repository.lastVendorQuery, QStringLiteral("Ana"));

        QVERIFY(service.searchCounterparties(QStringLiteral("id")).counterparties.isEmpty());
        QVERIFY(counterparties.lastQuery.isEmpty());
        (void)service.searchCounterparties(QStringLiteral("  Ana "));
        QCOMPARE(counterparties.lastQuery, QStringLiteral("Ana"));
    }

    void vehicleSearchAllowsEmptyQueryForDefaultList()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        application::SaleService service(repository, counterparties);
        repository.vehicleResults << application::SaleVehicleOptionDto{12, QStringLiteral("Toyota"), QStringLiteral("Corolla"), 2022, 320000.0};
        repository.vehicleResults << application::SaleVehicleOptionDto{13, QStringLiteral("Honda"), QStringLiteral("Civic"), 2023, 345000.0};

        const auto result = service.searchAvailableVehicles(QString());

        QCOMPARE(result.vehicles.size(), 2);
        QCOMPARE(repository.lastVehicleQuery, QString());
    }

    void vendorSearchAllowsEmptyQueryForRecentUsers()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        application::SaleService service(repository, counterparties);

        (void)service.searchVendors(QString());

        QCOMPARE(repository.vendorSearchCalls, 1);
        QVERIFY(repository.lastVendorQuery.isEmpty());
    }

    void validCashSaleIsDelegatedWithoutChangingInputs()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        application::SaleService service(repository, counterparties);
        const application::SaleRegistrationDto sale = validCashSale();

        const auto result = service.registerSale(sale);

        QCOMPARE(result.status, application::SaleRegistrationResultDto::Status::Registered);
        QCOMPARE(result.saleFolio, 91);
        QCOMPARE(repository.registerCalls, 1);
        QCOMPARE(repository.lastSale.subtotal, sale.subtotal);
        QCOMPARE(repository.lastSale.iva, sale.iva);
    }

    void cashSaleBelowConfiguredUmaLimitIsAllowed()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        FakeReferenceDataReader referenceData;
        application::SaleService service(repository, counterparties, &referenceData);
        application::SaleRegistrationDto sale = validCashSale();
        sale.buyer.nationalId = QStringLiteral("BUYER-UMA");
        sale.paymentMethod = domain::PaymentMethod::Efectivo;
        sale.totalAmount = 3210.0 * *referenceData.umaValue - 0.01;

        const auto result = service.registerSale(sale);

        QCOMPARE(result.status, application::SaleRegistrationResultDto::Status::Registered);
        QCOMPARE(referenceData.umaReads, 1);
        QCOMPARE(repository.registerCalls, 1);
    }

    void cashSaleAtConfiguredUmaLimitIsRejected()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        FakeReferenceDataReader referenceData;
        application::SaleService service(repository, counterparties, &referenceData);
        application::SaleRegistrationDto sale = validCashSale();
        sale.buyer.nationalId = QStringLiteral("BUYER-UMA");
        sale.paymentMethod = domain::PaymentMethod::Efectivo;
        sale.totalAmount = 3210.0 * *referenceData.umaValue;

        const auto result = service.registerSale(sale);

        QCOMPARE(result.status, application::SaleRegistrationResultDto::Status::Rejected);
        QCOMPARE(result.field, QStringLiteral("paymentMethod"));
        QVERIFY(result.message.contains(QStringLiteral("3,210 UMA")));
        QCOMPARE(repository.registerCalls, 0);
    }

    // El tope que fijó el Administrador en Configuraciones manda: con 1,000
    // UMA, una venta en efectivo por ese monto ya no pasa.
    void cashSaleUsesTheConfiguredMultiple()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        FakeReferenceDataReader referenceData;
        referenceData.umaMultiple = 1000;
        application::SaleService service(repository, counterparties, &referenceData);
        application::SaleRegistrationDto sale = validCashSale();
        sale.buyer.nationalId = QStringLiteral("BUYER-UMA");
        sale.paymentMethod = domain::PaymentMethod::Efectivo;
        sale.totalAmount = 1000.0 * *referenceData.umaValue;

        const auto result = service.registerSale(sale);

        QCOMPARE(result.status, application::SaleRegistrationResultDto::Status::Rejected);
        QCOMPARE(result.field, QStringLiteral("paymentMethod"));
        QVERIFY2(result.message.contains(QStringLiteral("1,000 UMA")), qPrintable(result.message));
        QCOMPARE(repository.registerCalls, 0);
    }

    // El enganche dice cómo se pagó: así entra a Caja Chica o a Banco.
    void creditSaleCarriesTheDownPaymentMethod()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        FakeReferenceDataReader referenceData;
        application::SaleService service(repository, counterparties, &referenceData);

        const auto result = service.registerSale(validCreditSale());

        QCOMPARE(result.status, application::SaleRegistrationResultDto::Status::Registered);
        QCOMPARE(repository.lastSale.financing->downPaymentMethod,
                 std::optional<domain::PaymentMethod>(domain::PaymentMethod::Transferencia));
    }

    void creditSaleNeedsTheDownPaymentMethod()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        FakeReferenceDataReader referenceData;
        application::SaleService service(repository, counterparties, &referenceData);
        application::SaleRegistrationDto sale = validCreditSale();
        sale.financing->downPaymentMethod.reset();

        const auto result = service.registerSale(sale);

        QCOMPARE(result.status, application::SaleRegistrationResultDto::Status::Rejected);
        QCOMPARE(result.field, QStringLiteral("downPaymentMethod"));
        QCOMPARE(repository.registerCalls, 0);
        // La validación del formulario también lo marca en su combo.
        QVERIFY(service.validateSale(sale).fields().contains(QStringLiteral("downPaymentMethod")));
    }

    // Un enganche en efectivo también pasa por el tope de la LFPIORPI.
    void cashDownPaymentUsesTheConfiguredLimit()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        FakeReferenceDataReader referenceData;
        referenceData.umaMultiple = 1000;
        application::SaleService service(repository, counterparties, &referenceData);
        application::SaleRegistrationDto sale = validCreditSale(200000.0, 1000.0 * *referenceData.umaValue);
        sale.financing->downPaymentMethod = domain::PaymentMethod::Efectivo;

        const auto result = service.registerSale(sale);

        QCOMPARE(result.status, application::SaleRegistrationResultDto::Status::Rejected);
        QCOMPARE(result.field, QStringLiteral("downPaymentMethod"));
        QVERIFY2(result.message.contains(QStringLiteral("1,000 UMA")), qPrintable(result.message));
        QCOMPARE(repository.registerCalls, 0);
    }

    void cashSaleIsRejectedWhenUmaIsNotConfigured()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        FakeReferenceDataReader referenceData;
        referenceData.umaValue.reset();
        application::SaleService service(repository, counterparties, &referenceData);
        application::SaleRegistrationDto sale = validCashSale();
        sale.buyer.nationalId = QStringLiteral("BUYER-UMA");
        sale.paymentMethod = domain::PaymentMethod::Efectivo;

        const auto result = service.registerSale(sale);

        QCOMPARE(result.status, application::SaleRegistrationResultDto::Status::Rejected);
        QCOMPARE(result.field, QStringLiteral("paymentMethod"));
        QVERIFY(result.message.contains(QStringLiteral("No hay UMA configurada")));
        QCOMPARE(repository.registerCalls, 0);
    }

    void transferSaleDoesNotRequireUmaConfiguration()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        FakeReferenceDataReader referenceData;
        referenceData.umaValue.reset();
        application::SaleService service(repository, counterparties, &referenceData);
        application::SaleRegistrationDto sale = validCashSale();
        sale.buyer.nationalId = QStringLiteral("BUYER-UMA");
        sale.totalAmount = 10000000.0;

        const auto result = service.registerSale(sale);

        QCOMPARE(result.status, application::SaleRegistrationResultDto::Status::Registered);
        QCOMPARE(referenceData.umaReads, 0);
        QCOMPARE(repository.registerCalls, 1);
    }

    void invalidSaleIsRejectedBeforePersistence()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        application::SaleService service(repository, counterparties);
        application::SaleRegistrationDto sale = validCashSale();
        sale.vehicleFolio = -1;

        const auto result = service.registerSale(sale);

        QCOMPARE(result.status, application::SaleRegistrationResultDto::Status::Rejected);
        QCOMPARE(result.field, QStringLiteral("vehicle"));
        QCOMPARE(repository.registerCalls, 0);
    }

    void duplicateNationalIdForNewBuyerIsRejectedBeforeSaving()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        counterparties.results << application::CounterpartyDto{7,
                                                              QStringLiteral("Ana López"),
                                                              QStringLiteral("ABC123456"),
                                                              QStringLiteral("Av. Central 123"),
                                                              QStringLiteral("Centro"),
                                                              QStringLiteral("Monterrey"),
                                                              QStringLiteral("Nuevo León"),
                                                              QStringLiteral("64000"),
                                                              QStringLiteral("8180000000"),
                                                              QStringLiteral("ana@example.com")};
        application::SaleService service(repository, counterparties);
        application::SaleRegistrationDto sale = validCashSale();
        sale.buyer.nationalId = QStringLiteral("ABC123456");

        const auto result = service.registerSale(sale);

        QCOMPARE(result.status, application::SaleRegistrationResultDto::Status::Rejected);
        QCOMPARE(result.field, QStringLiteral("buyer.nationalId"));
        QCOMPARE(result.message, QStringLiteral("Ya existe una persona registrada con ese número de identificación."));
        QCOMPARE(repository.registerCalls, 0);
    }

    void requiredBuyerAndSaleFieldsAreReportedTogether()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        application::SaleService service(repository, counterparties);
        application::SaleRegistrationDto sale = validCashSale();
        sale.buyer.fullName.clear();
        sale.buyer.locality.clear();
        sale.buyer.phone.clear();
        sale.observations.clear();

        const domain::ValidationResult result = service.validateSale(sale);

        QVERIFY(!result.isValid());
        QVERIFY(result.fields().contains(QStringLiteral("buyer.fullName")));
        QVERIFY(result.fields().contains(QStringLiteral("buyer.locality")));
        QVERIFY(result.fields().contains(QStringLiteral("buyer.phone")));
        QVERIFY(result.fields().contains(QStringLiteral("observations")));
        QVERIFY(!result.fields().contains(QStringLiteral("buyer.nationalId")));
    }

    void creditRequiresCompleteGuarantorDetails()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        application::SaleService service(repository, counterparties);
        application::SaleRegistrationDto sale = validCashSale();
        sale.paymentType = domain::PaymentType::Credito;
        sale.paymentMethod.reset();
        application::SaleFinancingDto financing;
        sale.financing = financing;

        const domain::ValidationResult result = service.validateSale(sale);

        QVERIFY(result.fields().contains(QStringLiteral("guarantor.fullName")));
        QVERIFY(result.fields().contains(QStringLiteral("guarantor.nationalId")));
        QVERIFY(result.fields().contains(QStringLiteral("guarantor.postalCode")));
    }

    void creditRejectsBuyerAsGuarantor()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        application::SaleService service(repository, counterparties);
        application::SaleRegistrationDto sale = validCashSale();
        sale.paymentType = domain::PaymentType::Credito;
        sale.paymentMethod.reset();
        sale.buyer.counterpartyId = 17;

        application::SaleFinancingDto financing;
        application::SaleBuyerDto guarantor = sale.buyer;
        financing.guarantor = guarantor;
        sale.financing = financing;

        const domain::ValidationResult result = service.validateSale(sale);

        QVERIFY(!result.isValid());
        QVERIFY(result.fields().contains(QStringLiteral("guarantor.nationalId")));
        QVERIFY(result.joinedMessages().contains(QStringLiteral("personas distintas")));
        QCOMPARE(repository.registerCalls, 0);
    }

    void creditSaleAcceptsExtraCommitmentsBeyondTheRegularTerm()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        application::SaleService service(repository, counterparties);
        application::SaleRegistrationDto sale = validCashSale();
        sale.buyer.counterpartyId = 10;
        sale.buyer.nationalId = QStringLiteral("BUYER-10");
        sale.paymentType = domain::PaymentType::Credito;
        sale.paymentMethod.reset();
        sale.totalAmount = 100000.0;

        application::SaleFinancingDto financing;
        financing.downPayment = 20000.0;
        financing.downPaymentMethod = domain::PaymentMethod::Transferencia;
        financing.amountToFinance = 80000.0;
        financing.interestRatePercent = 3.0;
        financing.monthsTerm = 2;
        financing.monthlyPayment = 40000.0;
        financing.finalPrice = 105000.0;
        application::SaleBuyerDto guarantor = sale.buyer;
        guarantor.counterpartyId = 11;
        guarantor.fullName = QStringLiteral("Aval Ejemplo");
        guarantor.nationalId = QStringLiteral("GUARANTOR-11");
        financing.guarantor = guarantor;

        application::SaleInstallmentDto first;
        first.number = 1;
        first.dueDate = QDate(2026, 12, 15);
        first.expectedAmount = 40000.0;
        first.capitalAllocation = 40000.0;
        first.remainingBalance = 40000.0;
        financing.installments << first;
        application::SaleInstallmentDto extra;
        extra.number = 2;
        extra.dueDate = QDate(2026, 12, 20);
        extra.expectedAmount = 5000.0;
        extra.capitalAllocation = 5000.0;
        extra.remainingBalance = 35000.0;
        extra.isExtraordinary = true;
        financing.installments << extra;
        application::SaleInstallmentDto second;
        second.number = 3;
        second.dueDate = QDate(2027, 1, 15);
        second.expectedAmount = 40000.0;
        second.capitalAllocation = 35000.0;
        second.interestAllocation = 5000.0;
        second.remainingBalance = 0.0;
        financing.installments << second;
        sale.financing = financing;

        const auto result = service.registerSale(sale);

        QCOMPARE(result.status, application::SaleRegistrationResultDto::Status::Registered);
        QCOMPARE(repository.registerCalls, 1);
        QCOMPARE(repository.lastSale.financing->installments.size(), 3);
        QVERIFY(repository.lastSale.financing->installments.at(1).isExtraordinary);
    }

    void creditRejectsMatchingBuyerAndGuarantorNationalIdsRegardlessOfCase()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        application::SaleService service(repository, counterparties);
        application::SaleRegistrationDto sale = validCashSale();
        sale.paymentType = domain::PaymentType::Credito;
        sale.paymentMethod.reset();
        sale.buyer.nationalId = QStringLiteral("INE-123");

        application::SaleFinancingDto financing;
        application::SaleBuyerDto guarantor = sale.buyer;
        guarantor.counterpartyId = 0;
        guarantor.nationalId = QStringLiteral(" ine-123 ");
        financing.guarantor = guarantor;
        sale.financing = financing;

        const domain::ValidationResult result = service.validateSale(sale);

        QVERIFY(!result.isValid());
        QVERIFY(result.fields().contains(QStringLiteral("guarantor.nationalId")));
    }

    void refinancingBalanceAddsOverdueInterestAndFivePercentLateInterest()
    {
        application::SaleFinancingDto financing;
        financing.downPayment = 25000.0;
        financing.amountToFinance = 120000.0;

        for (int month = 1; month <= 8; ++month) {
            application::SaleInstallmentDto installment;
            installment.number = month;
            installment.dueDate = QDate(2026, 4, 23).addMonths(month - 1);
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

        const application::RefinancingBalanceDto balance =
            application::calculateRefinancingBalance(financing, QDate(2026, 11, 15));

        QCOMPARE(balance.paymentsMade, 77000.0);
        QCOMPARE(balance.principalOutstanding, 80000.0);
        QCOMPARE(balance.unpaidOrdinaryInterest, 9000.0);
        QCOMPARE(balance.lateInterest, 450.0);
        QCOMPARE(balance.totalDebt, 89450.0);
    }

    void creditRequiresGuarantorAndFinancingData()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        application::SaleService service(repository, counterparties);
        application::SaleRegistrationDto sale = validCashSale();
        sale.paymentType = domain::PaymentType::Credito;
        sale.paymentMethod.reset();

        const auto result = service.registerSale(sale);

        QCOMPARE(result.status, application::SaleRegistrationResultDto::Status::Rejected);
        QCOMPARE(result.field, QStringLiteral("guarantor.fullName"));
        QCOMPARE(repository.registerCalls, 0);
    }

    void counterpartyUpdatesRequireAnExistingSelection()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        application::SaleService service(repository, counterparties);
        application::CounterpartyDto person;
        person.fullName = QStringLiteral("Ana López");
        person.nationalId = QStringLiteral("INE-123");

        const auto result = service.updateCounterparty(person);

        QVERIFY(!result.ok);
        QCOMPARE(result.field, QStringLiteral("counterparty"));
        QCOMPARE(counterparties.updateCalls, 0);
    }

    void counterpartyUpdatesAreExplicitAndPreserveSelectedId()
    {
        FakeSaleRepository repository;
        FakeCounterpartyDirectory counterparties;
        application::SaleService service(repository, counterparties);
        application::CounterpartyDto person;
        person.id = 42;
        person.fullName = QStringLiteral("Ana López Actualizada");
        person.nationalId = QStringLiteral("INE-123");

        const auto result = service.updateCounterparty(person);

        QVERIFY(result.ok);
        QCOMPARE(counterparties.updateCalls, 1);
        QCOMPARE(counterparties.lastUpdated.id, 42);
        QCOMPARE(counterparties.lastUpdated.fullName, person.fullName);
    }
};

QTEST_APPLESS_MAIN(TstSaleService)
#include "tst_saleservice.moc"
