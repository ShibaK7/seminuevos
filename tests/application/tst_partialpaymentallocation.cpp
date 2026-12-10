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

    void distributesLateConsignmentPaymentProportionally()
    {
        application::ProportionalPartialPaymentAllocation allocation;
        QString error;

        QVERIFY2(application::allocateProportionalPartialPayment(
                     100.0, 35.0, 70.0, 30.0, 1000.0, false,
                     &allocation, &error),
                 qPrintable(error));
        QCOMPARE(allocation.paidCapital, 24.5);
        QCOMPARE(allocation.paidInterest, 10.5);
    }

    void distributesLateAcquisitionPaymentProportionallyAcrossThreeConcepts()
    {
        application::ProportionalPartialPaymentAllocation allocation;
        QString error;

        QVERIFY2(application::allocateProportionalPartialPayment(
                     932.0, 350.0, 700.0, 200.0, 1000.0, true,
                     &allocation, &error),
                 qPrintable(error));
        QCOMPARE(allocation.paidCapital, 262.88);
        QCOMPARE(allocation.paidInterest, 75.1);
        QCOMPARE(allocation.paidInterestIva, 12.02);
    }

    void distributesEarlyAcquisitionPaymentAcrossCapitalInterestAndIva()
    {
        application::ProportionalPartialPaymentAllocation allocation;
        QString error;

        QVERIFY2(application::allocateProportionalPartialPayment(
                     982.0, 491.0, 750.0, 200.0, 1000.0, true,
                     &allocation, &error),
                 qPrintable(error));
        QCOMPARE(allocation.paidCapital, 375.0);
        QCOMPARE(allocation.paidInterest, 100.0);
        QCOMPARE(allocation.paidInterestIva, 16.0);
        QCOMPARE(allocation.paidCapital + allocation.paidInterest
                     + allocation.paidInterestIva,
                 491.0);
        QCOMPARE(allocation.remainingExpectedAmount, 491.0);
        QCOMPARE(allocation.remainingCapital, 375.0);
        QCOMPARE(allocation.remainingInterest, 100.0);
        QCOMPARE(allocation.remainingInterestIva, 16.0);
        QCOMPARE(allocation.remainingBalance, 1375.0);
        QCOMPARE(allocation.remainderRemainingBalance, 1000.0);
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

    void latePartialRemainingBalanceSubtractsPaidCapitalAndAddsLateFeeOnce()
    {
        double balance = 0.0;
        QString error;

        QVERIFY2(application::latePartialRemainingBalance(
                     120000.0, 3000.0, 500.0, &balance, &error),
                 qPrintable(error));
        QCOMPARE(balance, 117500.0);

        QVERIFY2(application::latePartialRemainingBalance(
                     120000.0, 3000.0, 0.0, &balance, &error),
                 qPrintable(error));
        QCOMPARE(balance, 117000.0);

        QVERIFY(!application::latePartialRemainingBalance(
            120000.0, 120000.01, 0.0, &balance, &error));
        QVERIFY(!error.isEmpty());
    }

    void latePartialBalanceIncludesAdvancesRegardlessOfPositionAndOnlyOnce()
    {
        QList<application::RecordedAdvanceCapital> advances;
        advances << application::RecordedAdvanceCapital{
                        100, 1000.0}
                 << application::RecordedAdvanceCapital{101, 2000.0}
                 << application::RecordedAdvanceCapital{102, 3000.0}
                 << application::RecordedAdvanceCapital{103, 4000.0}
                 << application::RecordedAdvanceCapital{104, 5000.0}
                 << application::RecordedAdvanceCapital{100, 1000.0};

        double balance = 0.0;
        QString error;
        QVERIFY2(application::latePartialBalanceIncludingAdvances(
                     120000.0, 3000.0, 500.0, advances, &balance, &error),
                 qPrintable(error));
        QCOMPARE(balance, 102500.0);
    }

    void latePartialBalanceRejectsAdvancesExceedingUpdatedBalance()
    {
        QList<application::RecordedAdvanceCapital> advances;
        advances << application::RecordedAdvanceCapital{
            2, 1100.0};

        double balance = 0.0;
        QString error;
        QVERIFY(!application::latePartialBalanceIncludingAdvances(
            1000.0, 100.0, 0.0, advances, &balance, &error));
        QVERIFY(!error.isEmpty());
    }

    void latePartialRecalculationStartsFromBalanceAfterRecordedAdvance()
    {
        const QList<application::RecordedAdvanceCapital> advances{
            {200, 2000.0}
        };
        double balance = 0.0;
        QString error;

        QVERIFY2(application::latePartialBalanceIncludingAdvances(
                     167900.0, 705.42, 1003.54, advances, &balance, &error),
                 qPrintable(error));
        QCOMPARE(balance, 166198.12);

        QList<application::RecalculatedInstallment> installments;
        QVERIFY2(application::recalculateRemainingInstallments(
                     balance, 2, 3.0, true, &installments, &error),
                 qPrintable(error));
        QCOMPARE(installments.size(), 2);
        QCOMPARE(installments.first().capitalAllocation, 83099.06);
        QCOMPARE(installments.first().interestAllocation, 4985.94);
        QCOMPARE(installments.first().interestIvaAllocation, 797.75);
        QCOMPARE(installments.first().expectedAmount, 88882.75);
        QCOMPARE(installments.first().remainingBalance, 83099.06);
        QCOMPARE(installments.last().remainingBalance, 0.0);

        QVERIFY2(application::recalculateRemainingInstallments(
                     balance, 2, 3.0, false, &installments, &error),
                 qPrintable(error));
        QCOMPARE(installments.first().capitalAllocation, 83099.06);
        QCOMPARE(installments.first().interestAllocation, 4985.94);
        QCOMPARE(installments.first().interestIvaAllocation, 0.0);
        QCOMPARE(installments.first().expectedAmount, 88085.0);
        QCOMPARE(installments.first().remainingBalance, 83099.06);
    }

    void recalculatesEachPendingInstallmentAfterMatchingAdvanceReduction()
    {
        QList<application::RecalculatedInstallment> installments;
        QString error;

        QVERIFY2(application::recalculateRemainingInstallments(
                     10000.0, 2, 3.0, true, &installments, &error,
                     {1000.0, 0.0}),
                 qPrintable(error));
        QCOMPARE(installments.at(0).capitalAllocation, 4500.0);
        QCOMPARE(installments.at(0).interestAllocation, 270.0);
        QCOMPARE(installments.at(0).interestIvaAllocation, 43.2);
        QCOMPARE(installments.at(0).expectedAmount, 4813.2);
        QCOMPARE(installments.at(0).remainingBalance, 4500.0);
        QCOMPARE(installments.at(1).capitalAllocation, 4500.0);
        QCOMPARE(installments.at(1).interestAllocation, 135.0);
        QCOMPARE(installments.at(1).interestIvaAllocation, 21.6);
        QCOMPARE(installments.at(1).remainingBalance, 0.0);

        QVERIFY2(application::recalculateRemainingInstallments(
                     10000.0, 1, 3.0, false, &installments, &error,
                     {5000.0}),
                 qPrintable(error));
        QCOMPARE(installments.first().capitalAllocation, 5000.0);
        QCOMPARE(installments.first().interestAllocation, 150.0);
        QCOMPARE(installments.first().interestIvaAllocation, 0.0);
        QCOMPARE(installments.first().expectedAmount, 5150.0);
        QCOMPARE(installments.first().remainingBalance, 0.0);

        QVERIFY(!application::recalculateRemainingInstallments(
            10000.0, 2, 3.0, false, &installments, &error, {1000.0}));
        QVERIFY(!error.isEmpty());
        QVERIFY(!application::recalculateRemainingInstallments(
            10000.0, 1, 3.0, false, &installments, &error, {10000.01}));
        QVERIFY(!error.isEmpty());
    }

    void recalculateRemainingInstallmentsMatchesOriginalProjection()
    {
        QList<application::RecalculatedInstallment> installments;
        QString error;

        QVERIFY2(application::recalculateRemainingInstallments(
                     99200.0, 4, 3.0, true, &installments, &error),
                 qPrintable(error));
        QCOMPARE(installments.size(), 4);
        QCOMPARE(installments.at(0).capitalAllocation, 24800.0);
        QCOMPARE(installments.at(0).interestAllocation, 2976.0);
        QCOMPARE(installments.at(0).interestIvaAllocation, 476.16);
        QCOMPARE(installments.at(0).expectedAmount, 28252.16);
        QCOMPARE(installments.at(0).remainingBalance, 74400.0);
        QCOMPARE(installments.at(3).capitalAllocation, 24800.0);
        QCOMPARE(installments.at(3).interestAllocation, 744.0);
        QCOMPARE(installments.at(3).interestIvaAllocation, 119.04);
        QCOMPARE(installments.at(3).expectedAmount, 25663.04);
        QCOMPARE(installments.at(3).remainingBalance, 0.0);

        QVERIFY2(application::recalculateRemainingInstallments(
                     1000.0, 2, 3.0, false, &installments, &error),
                 qPrintable(error));
        QCOMPARE(installments.at(0).expectedAmount, 530.0);
        QCOMPARE(installments.at(1).capitalAllocation, 500.0);
        QCOMPARE(installments.at(1).expectedAmount, 515.0);
        QCOMPARE(installments.at(1).remainingBalance, 0.0);
    }

    void recalculatesEachPrincipalFromCurrentBalanceAndPaymentsRemaining()
    {
        QList<application::RecalculatedInstallment> installments;
        QString error;

        QVERIFY2(application::recalculateRemainingInstallments(
                     100.0, 3, 0.0, false, &installments, &error),
                 qPrintable(error));
        QCOMPARE(installments.size(), 3);
        QCOMPARE(installments.at(0).capitalAllocation, 33.33);
        QCOMPARE(installments.at(0).remainingBalance, 66.67);
        QCOMPARE(installments.at(1).capitalAllocation, 33.34);
        QCOMPARE(installments.at(1).remainingBalance, 33.33);
        QCOMPARE(installments.at(2).capitalAllocation, 33.33);
        QCOMPARE(installments.at(2).remainingBalance, 0.0);
    }
    void recalculatesExtraordinaryPaymentRemainderFromReducedPrincipal()
    {
        QList<application::RecalculatedInstallment> installments;
        QString error;

        QVERIFY2(application::recalculateRemainingInstallments(
                     13472.55, 1, 3.0, true, &installments, &error),
                 qPrintable(error));
        QCOMPARE(installments.size(), 1);
        QCOMPARE(installments.first().capitalAllocation, 13472.55);
        QCOMPARE(installments.first().interestAllocation, 404.18);
        QCOMPARE(installments.first().interestIvaAllocation, 64.67);
        QCOMPARE(installments.first().expectedAmount, 13941.40);
        QCOMPARE(installments.first().remainingBalance, 0.0);

        QVERIFY2(application::recalculateRemainingInstallments(
                     13472.55, 1, 3.0, false, &installments, &error),
                 qPrintable(error));
        QCOMPARE(installments.size(), 1);
        QCOMPARE(installments.first().capitalAllocation, 13472.55);
        QCOMPARE(installments.first().interestAllocation, 404.18);
        QCOMPARE(installments.first().interestIvaAllocation, 0.0);
        QCOMPARE(installments.first().expectedAmount, 13876.73);
        QCOMPARE(installments.first().remainingBalance, 0.0);
    }
};

QTEST_APPLESS_MAIN(TstPartialPaymentAllocation)
#include "tst_partialpaymentallocation.moc"
