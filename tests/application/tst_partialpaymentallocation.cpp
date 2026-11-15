#include "application/commercial/partialpaymentallocation.h"

#include <QtTest>

class TstPartialPaymentAllocation : public QObject
{
    Q_OBJECT

private slots:
    void distributesPaymentByOriginalCapitalAndInterestRatio()
    {
        application::ProportionalPartialPaymentAllocation allocation;
        QString error;

        QVERIFY2(application::allocateProportionalPartialPayment(
                     14000.0, 5000.0, 10500.0, 3500.0, 115500.0,
                     &allocation, &error),
                 qPrintable(error));
        QCOMPARE(allocation.paidCapital, 3750.0);
        QCOMPARE(allocation.paidInterest, 1250.0);
        QCOMPARE(allocation.paidCapital + allocation.paidInterest, 5000.0);
        QCOMPARE(allocation.remainingExpectedAmount, 9000.0);
        QCOMPARE(allocation.remainingCapital, 6750.0);
        QCOMPARE(allocation.remainingInterest, 2250.0);
        QCOMPARE(allocation.remainingBalance, 122250.0);
        QCOMPARE(allocation.remainderRemainingBalance, 115500.0);
    }

    void roundsToCentsAndAssignsRoundingRemainderToInterest()
    {
        application::ProportionalPartialPaymentAllocation allocation;
        QString error;

        QVERIFY2(application::allocateProportionalPartialPayment(
                     10.01, 0.01, 7.00, 3.00, 93.00, &allocation, &error),
                 qPrintable(error));
        QCOMPARE(allocation.paidCapital, 0.01);
        QCOMPARE(allocation.paidInterest, 0.0);
        QCOMPARE(allocation.paidCapital + allocation.paidInterest, 0.01);
        QCOMPARE(allocation.remainingExpectedAmount, 10.0);
        QCOMPARE(allocation.remainingCapital, 6.99);
        QCOMPARE(allocation.remainingInterest, 3.0);
        QCOMPARE(allocation.remainingBalance, 99.99);
        QCOMPARE(allocation.remainderRemainingBalance, 93.0);
    }

    void acceptsPaymentCloseToTotalWithoutNegativeRemainders()
    {
        application::ProportionalPartialPaymentAllocation allocation;
        QString error;

        QVERIFY2(application::allocateProportionalPartialPayment(
                     14000.0, 13999.99, 10500.0, 3500.0, 89500.0,
                     &allocation, &error),
                 qPrintable(error));
        QCOMPARE(allocation.paidCapital + allocation.paidInterest, 13999.99);
        QVERIFY(allocation.remainingExpectedAmount >= 0.0);
        QVERIFY(allocation.remainingCapital >= 0.0);
        QVERIFY(allocation.remainingInterest >= 0.0);
        QCOMPARE(allocation.remainingExpectedAmount, 0.01);
        QCOMPARE(allocation.remainingCapital, 0.01);
        QCOMPARE(allocation.remainingInterest, 0.0);
        QCOMPARE(allocation.remainingBalance, 89500.01);
        QCOMPARE(allocation.remainderRemainingBalance, 89500.0);
    }

    void rejectsZeroPendingAndExcessivePayments()
    {
        application::ProportionalPartialPaymentAllocation allocation;
        QString error;

        QVERIFY(!application::allocateProportionalPartialPayment(
            0.0, 0.01, 0.0, 0.0, 0.0, &allocation, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!application::allocateProportionalPartialPayment(
            200.0, 100.01, 75.0, 25.0, 925.0, &allocation, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!application::allocateProportionalPartialPayment(
            100.0, 1.001, 75.0, 25.0, 925.0, &allocation, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!application::allocateProportionalPartialPayment(
            100.0, 100.01, 75.0, 25.0, 925.0, &allocation, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!application::allocateProportionalPartialPayment(
            100.0, 100.01, 100.0, 25.0, 925.0, &allocation, &error));
        QVERIFY(!error.isEmpty());
    }
};

QTEST_APPLESS_MAIN(TstPartialPaymentAllocation)
#include "tst_partialpaymentallocation.moc"
