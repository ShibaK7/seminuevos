#ifndef APPLICATION_COMMERCIAL_DTO_COMMERCIALDTOS_H
#define APPLICATION_COMMERCIAL_DTO_COMMERCIALDTOS_H

#include "application/commercial/sales/dto/saledtos.h"

#include <QDate>
#include <QList>
#include <QString>

#include <optional>

namespace application {

struct CommercialFilterDto
{
    std::optional<int> month;
    std::optional<int> year;
    QString paymentType;
    QString searchText;
    bool collectionsMode = false;
};

struct CommercialSaleDto
{
    int folio = -1;
    QDate saleDate;
    QString buyerName;
    QString model;
    int yearModel = 0;
    QString paymentType;
    double totalAmount = 0.0;
    QString status;
    double paidAmount = 0.0;
    double balanceDue = 0.0;
};

struct CommercialPaymentDto
{
    int folio = -1;
    int saleFolio = -1;
    int installmentNumber = 0;
    QString paymentMethod;
    QString status;
    QString referenceNumber;
    QDate scheduledDate;
    QDate paidDate;
    double expectedAmount = 0.0;
    double paidAmount = 0.0;
    double lateFee = 0.0;
    double capitalAllocation = 0.0;
    double interestAllocation = 0.0;
    double interestIvaAllocation = 0.0;
    bool hasInterestIvaAllocation = false;
    double remainingBalance = 0.0;
    bool vehicleAcquired = false;
    bool isPartial = false;
    bool isExtraordinary = false;
    bool waived = false;
    QString notes;
};

struct CommercialExtraordinaryPaymentDto
{
    CommercialPaymentDto payment;
    QDate paidDate;
    double paidAmount = 0.0;
    double outstandingBalance = 0.0;
    QString paymentMethod;
    QString referenceNumber;
};

struct CommercialPaymentLookupResultDto
{
    CommercialPaymentDto payment;
    bool found = false;
    QString errorMessage;
};

struct CommercialSaleDetailsDto
{
    int folio = -1;
    bool vehicleAcquired = false;
    QDate saleDate;
    QString buyerName;
    QString vehicleName;
    double totalAmount = 0.0;
    double downPayment = 0.0;
    double amountToFinance = 0.0;
    double paidAmount = 0.0;
    double capitalPaid = 0.0;
    double interestPaid = 0.0;
    double interestIvaPaid = 0.0;
    double additionalInterestPaid = 0.0;
    double originalDueAmount = 0.0;
    double balanceDue = 0.0;
    QString buyerAddress;
    QString buyerPopulation;
    QString guarantorName;
    QString guarantorAddress;
    QString guarantorPopulation;
    QString guarantorPhone;
    int paidInstallments = 0;
    int expectedInstallments = 0;
    QList<CommercialPaymentDto> payments;
};

struct CommercialSaleRegistrationDetailsDto
{
    int folio = -1;
    SaleRegistrationDto registration;
    SaleVehicleOptionDto vehicle;
    SaleVendorOptionDto vendor;
};

struct SaleRefinancingDto
{
    int saleFolio = -1;
    QDate refinancingDate;
    double paymentsMade = 0.0;
    double refinancingAmount = 0.0;
    double interestRatePercent = 0.0;
    int monthsTerm = 0;
    double monthlyPayment = 0.0;
    double finalCalculatedPrice = 0.0;
    QList<SaleInstallmentDto> installments;
};

struct CommercialResultDto
{
    QList<CommercialSaleDto> sales;
    QString errorMessage;
};

struct CommercialSaleDetailsResultDto
{
    CommercialSaleDetailsDto sale;
    QString errorMessage;
};

struct CommercialSaleRegistrationDetailsResultDto
{
    CommercialSaleRegistrationDetailsDto sale;
    QString errorMessage;
};

struct CommercialWriteResultDto
{
    bool ok = false;
    int saleFolio = 0;
    int installmentNumber = 0;
    QString errorMessage;
};

} // namespace application

#endif // APPLICATION_COMMERCIAL_DTO_COMMERCIALDTOS_H
