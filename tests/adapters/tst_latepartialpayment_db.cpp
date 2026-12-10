#include "adapters/persistence/commercial/sqlcommercial.h"
#include "adapters/persistence/connectionpool.h"

#include <QFile>
#include <QMap>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTextStream>
#include <QUuid>
#include <QtTest>

#include <memory>

namespace {

QMap<QString, QString> readEnv()
{
    QMap<QString, QString> values;
    QFile file(QStringLiteral(SEMINUEVOS_SOURCE_DIR) + QStringLiteral("/.env"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return values;

    QTextStream stream(&file);
    while (!stream.atEnd()) {
        const QString line = stream.readLine().trimmed();
        const int equals = line.indexOf(QLatin1Char('='));
        if (!line.startsWith(QLatin1Char('#')) && equals > 0)
            values.insert(line.left(equals).trimmed(), line.mid(equals + 1).trimmed());
    }
    return values;
}

bool exec(QSqlDatabase &db, const QString &sql, const QVariantList &values,
          int *insertedId, QString *error)
{
    QSqlQuery query(db);
    if (!query.prepare(sql)) {
        *error = query.lastError().text();
        return false;
    }
    for (qsizetype index = 0; index < values.size(); ++index)
        query.bindValue(index, values.at(index));
    if (!query.exec()) {
        *error = query.lastError().text();
        return false;
    }
    if (insertedId) {
        if (!query.next()) {
            *error = QStringLiteral("La inserción no devolvió un folio.");
            return false;
        }
        *insertedId = query.value(0).toInt();
    }
    return true;
}

struct TestSale
{
    int userId = 0;
    int buyerId = 0;
    int sellerId = 0;
    int vehicleId = 0;
    int saleId = 0;
    int advancePaymentId = 0;
    int targetPaymentId = 0;
    int firstFuturePaymentId = 0;
    int secondFuturePaymentId = 0;
    int paidPaymentId = 0;

    void remove(QSqlDatabase &db)
    {
        QSqlQuery query(db);
        query.prepare(QStringLiteral("DELETE FROM sales WHERE folio = :id"));
        query.bindValue(QStringLiteral(":id"), saleId);
        query.exec();
        query.prepare(QStringLiteral("DELETE FROM vehicles WHERE folio = :id"));
        query.bindValue(QStringLiteral(":id"), vehicleId);
        query.exec();
        query.prepare(QStringLiteral("DELETE FROM counterparties WHERE id IN (:buyer, :seller)"));
        query.bindValue(QStringLiteral(":buyer"), buyerId);
        query.bindValue(QStringLiteral(":seller"), sellerId);
        query.exec();
        query.prepare(QStringLiteral("DELETE FROM users WHERE id = :id"));
        query.bindValue(QStringLiteral(":id"), userId);
        query.exec();
    }
};

} // namespace

class TstLatePartialPaymentDb : public QObject
{
    Q_OBJECT

private:
    DatabaseConfig m_config;
    std::unique_ptr<ConnectionPool> m_pool;

    bool createSale(bool acquired, TestSale *sale, QString *error,
                    int matchingAdvanceCount = 0)
    {
        ConnectionPool::Handle handle(*m_pool);
        QSqlDatabase &db = handle.database();
        if (!db.isOpen()) {
            *error = db.lastError().text();
            return false;
        }

        const QString suffix = QUuid::createUuid().toString(QUuid::WithoutBraces);
        if (!exec(db, QStringLiteral(
                "INSERT INTO users (username, password_hash, display_name, role) "
                "VALUES (:username, 'test', 'Payment test', 'Administrador') RETURNING id"),
                {QStringLiteral("payment-test-") + suffix}, &sale->userId, error)
            || !exec(db, QStringLiteral(
                "INSERT INTO counterparties (full_name) VALUES ('Payment test buyer') RETURNING id"),
                {}, &sale->buyerId, error)
            || !exec(db, QStringLiteral(
                "INSERT INTO counterparties (full_name) VALUES ('Payment test seller') RETURNING id"),
                {}, &sale->sellerId, error)
            || !exec(db, QStringLiteral(
                "INSERT INTO vehicles (acquisition_type, model, year_model, mileage, serial_number) "
                "VALUES (:type, 'Payment test', 2026, 0, :serial) RETURNING folio"),
                {acquired ? QStringLiteral("Adquisición") : QStringLiteral("Consignación"),
                 QStringLiteral("PAYMENT-TEST-") + suffix},
                &sale->vehicleId, error)) {
            sale->remove(db);
            return false;
        }

        if (acquired) {
            if (!exec(db, QStringLiteral(
                    "INSERT INTO vehicle_acquisitions "
                    "(vehicle_folio, seller_id, invoice_type, purchase_price, payment_type, "
                    "payment_method, sale_price) "
                    "VALUES (:vehicle, :seller, 'Facturado', 10000, 'Crédito', 'Efectivo', 10000)"),
                    {sale->vehicleId, sale->sellerId}, nullptr, error)) {
                sale->remove(db);
                return false;
            }
        } else if (!exec(db, QStringLiteral(
                         "INSERT INTO vehicle_consignments "
                         "(vehicle_folio, owner_id, invoice_type, base_price, commission_rate) "
                         "VALUES (:vehicle, :seller, 'No Facturado', 10000, 0)"),
                         {sale->vehicleId, sale->sellerId}, nullptr, error)) {
            sale->remove(db);
            return false;
        }

        if (!exec(db, QStringLiteral(
                "INSERT INTO sales (vehicle_folio, vendor_id, buyer_id, payment_type, "
                "payment_method, subtotal, total_amount, status) "
                "VALUES (:vehicle, :vendor, :buyer, 'Crédito', 'Financiamiento', "
                "10000, 10000, 'Por Cobrar') RETURNING folio"),
                {sale->vehicleId, sale->userId, sale->buyerId}, &sale->saleId, error)
            || !exec(db, QStringLiteral(
                "INSERT INTO sale_financing "
                "(sale_folio, down_payment, amount_to_finance, interest_rate, months_term, "
                "monthly_payment, final_calculated_price) "
                "VALUES (:sale, 0, 10000, 3, 3, 1000, 10000)"),
                {sale->saleId}, nullptr, error)) {
            sale->remove(db);
            return false;
        }

        const QDate today = QDate::currentDate();
        const QDate targetDate = today.addDays(-1);
        const QDate futureDate1 = today.addMonths(1);
        const QDate futureDate2 = today.addMonths(2);
        const QDate advanceDate = today.addMonths(3);
        const double targetExpected = acquired ? 1160.0 : 1000.0;
        const double targetInterest = acquired ? 400.0 : 300.0;
        const double targetIva = acquired ? 60.0 : 0.0;
        if (!exec(db, QStringLiteral(
                "INSERT INTO sale_payments "
                "(sale_folio, installment_number, scheduled_date, expected_amount, paid_date, "
                "paid_amount, capital_allocation, interest_allocation, remaining_balance, "
                "status, notes) "
                "VALUES (:sale, 1, :date, 2000, :paid, 2000, 2000, 0, 8000, "
                "'Adelantado', 'Pago a Capital Extraordinario') RETURNING id"),
                {sale->saleId, advanceDate, today}, &sale->advancePaymentId, error)
            || !exec(db, QStringLiteral(
                "INSERT INTO sale_payments "
                "(sale_folio, scheduled_date, expected_amount, capital_allocation, "
                "interest_allocation, interest_iva_allocation, remaining_balance, status) "
                "VALUES (:sale, :date, :expected, 700, :interest, :iva, 9300, 'Pendiente') "
                "RETURNING id"),
                {sale->saleId, targetDate, targetExpected, targetInterest, targetIva},
                &sale->targetPaymentId, error)
            || !exec(db, QStringLiteral(
                "INSERT INTO sale_payments "
                "(sale_folio, scheduled_date, expected_amount, capital_allocation, "
                "interest_allocation, remaining_balance, status) "
                "VALUES (:sale, :date, 5000, 5000, 0, 5000, 'Pendiente') RETURNING id"),
                {sale->saleId, futureDate1}, &sale->firstFuturePaymentId, error)
            || !exec(db, QStringLiteral(
                "INSERT INTO sale_payments "
                "(sale_folio, scheduled_date, expected_amount, capital_allocation, "
                "interest_allocation, remaining_balance, status) "
                "VALUES (:sale, :date, 5000, 5000, 0, 0, 'Pendiente') RETURNING id"),
                {sale->saleId, futureDate2}, &sale->secondFuturePaymentId, error)
            || !exec(db, QStringLiteral(
                "INSERT INTO sale_payments "
                "(sale_folio, scheduled_date, expected_amount, paid_date, paid_amount, "
                "capital_allocation, interest_allocation, interest_iva_allocation, "
                "remaining_balance, status) "
                "VALUES (:sale, :date, 258.7, :paid, 258.7, 250, 7.5, 1.2, 4750, "
                "'Pagado') RETURNING id"),
                {sale->saleId, futureDate1, today}, &sale->paidPaymentId, error)) {
            sale->remove(db);
            return false;
        }

        for (int index = 0; index < matchingAdvanceCount; ++index) {
            if (!exec(db, QStringLiteral(
                    "INSERT INTO sale_payments "
                    "(sale_folio, scheduled_date, expected_amount, paid_date, paid_amount, "
                    "capital_allocation, interest_allocation, remaining_balance, status) "
                    "VALUES (:sale, :date, 1200, :paid, 1200, 1000, 200, 9000, "
                    "'Adelantado')"),
                    {sale->saleId, futureDate1, today}, nullptr, error)) {
                sale->remove(db);
                return false;
            }
        }
        return true;
    }

    QList<double> paymentAmounts(int paymentId)
    {
        ConnectionPool::Handle handle(*m_pool);
        QSqlQuery query(handle.database());
        query.prepare(QStringLiteral(
            "SELECT expected_amount, capital_allocation, interest_allocation, "
            "interest_iva_allocation, remaining_balance "
            "FROM sale_payments WHERE id = :id"));
        query.bindValue(QStringLiteral(":id"), paymentId);
        if (!query.exec() || !query.next())
            return {};
        return {query.value(0).toDouble(), query.value(1).toDouble(),
                query.value(2).toDouble(), query.value(3).toDouble(),
                query.value(4).toDouble()};
    }

private slots:
    void initTestCase()
    {
        const QMap<QString, QString> env = readEnv();
        m_config.hostName = env.value(QStringLiteral("POSTGRES_HOST"), QStringLiteral("localhost"));
        m_config.port = env.value(QStringLiteral("POSTGRES_PORT"), QStringLiteral("5432")).toInt();
        m_config.databaseName = env.value(QStringLiteral("POSTGRES_DB"), QStringLiteral("seminuevos"));
        m_config.userName = env.value(QStringLiteral("POSTGRES_USER"), QStringLiteral("seminuevos_app"));
        m_config.password = env.value(QStringLiteral("POSTGRES_PASSWORD"));
        m_pool = std::make_unique<ConnectionPool>(m_config);
        m_pool->setGuiThreadAllowed(true);
        ConnectionPool::Handle handle(*m_pool);
        if (!handle.database().isOpen())
            QSKIP("PostgreSQL no está disponible.");
    }

    void ignoresDifferentDateAdvanceForAcquisition()
    {
        verifyLatePartialRecalculation(true, 0);
    }

    void ignoresDifferentDateAdvanceForConsignment()
    {
        verifyLatePartialRecalculation(false, 0);
    }

    void appliesOneMatchingAdvanceForAcquisition()
    {
        verifyLatePartialRecalculation(true, 1);
    }

    void appliesMultipleMatchingAdvancesForAcquisition()
    {
        verifyLatePartialRecalculation(true, 5);
    }

    void appliesMultipleMatchingAdvancesForConsignment()
    {
        verifyLatePartialRecalculation(false, 5);
    }

    void cleanupTestCase()
    {
        m_pool.reset();
    }

private:
    void verifyLatePartialRecalculation(bool acquired, int matchingAdvanceCount)
    {
        TestSale sale;
        QString error;
        {
            ConnectionPool::Handle handle(*m_pool);
            QVERIFY2(createSale(acquired, &sale, &error, matchingAdvanceCount),
                     qPrintable(error));
        }

        application::CommercialPaymentDto payment;
        payment.folio = sale.targetPaymentId;
        payment.saleFolio = sale.saleId;
        payment.scheduledDate = QDate::currentDate().addDays(-1);
        payment.paidDate = QDate::currentDate();
        payment.expectedAmount = acquired ? 1160.0 : 1000.0;
        payment.paidAmount = acquired ? 116.0 : 100.0;
        payment.lateFee = 100.0;
        payment.isPartial = true;
        payment.status = QStringLiteral("Parcial");
        payment.paymentMethod = QStringLiteral("Efectivo");

        SqlCommercial commercial(*m_pool);
        int receiptSaleFolio = 0;
        int installmentNumber = 0;
        const bool recorded = commercial.recordPayment(
            payment, domain::UserRole::Admin, &receiptSaleFolio,
            &installmentNumber, &error);
        const QList<double> targetAmounts =
            recorded ? paymentAmounts(sale.targetPaymentId) : QList<double>();
        const QList<double> firstFutureAmounts =
            recorded ? paymentAmounts(sale.firstFuturePaymentId) : QList<double>();
        const QList<double> secondFutureAmounts =
            recorded ? paymentAmounts(sale.secondFuturePaymentId) : QList<double>();
        const QList<double> paidAmounts =
            recorded ? paymentAmounts(sale.paidPaymentId) : QList<double>();

        ConnectionPool::Handle handle(*m_pool);
        sale.remove(handle.database());

        QVERIFY2(recorded, qPrintable(error));
        QCOMPARE(receiptSaleFolio, sale.saleId);
        QCOMPARE(installmentNumber, 3 + matchingAdvanceCount);
        QCOMPARE(targetAmounts.at(4), 10030.0);

        const double advanceCapital = matchingAdvanceCount * 1000.0;
        const double adjustedPrincipal = 10030.0 - advanceCapital;
        const double firstPrincipal = qRound(adjustedPrincipal / 2.0 * 100.0) / 100.0;
        const double interest = qRound(adjustedPrincipal * 3.0) / 100.0;
        const double iva = acquired ? qRound(interest * 16.0) / 100.0 : 0.0;
        QCOMPARE(firstFutureAmounts.at(1), firstPrincipal);
        QCOMPARE(firstFutureAmounts.at(2), interest);
        QCOMPARE(firstFutureAmounts.at(3), acquired ? iva : 0.0);
        QCOMPARE(firstFutureAmounts.at(0), firstPrincipal + interest + iva);
        QCOMPARE(firstFutureAmounts.at(4), firstPrincipal);
        QCOMPARE(secondFutureAmounts.at(1), firstPrincipal);
        QCOMPARE(secondFutureAmounts.at(4), 0.0);

        QCOMPARE(paidAmounts, QList<double>({258.7, 250.0, 7.5, 1.2, 4750.0}));
    }
};

QTEST_GUILESS_MAIN(TstLatePartialPaymentDb)
#include "tst_latepartialpayment_db.moc"
