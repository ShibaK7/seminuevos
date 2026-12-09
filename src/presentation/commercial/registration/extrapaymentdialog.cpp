#include "extrapaymentdialog.h"
#include "ui_extrapaymentdialog.h"

#include <QLocale>
#include <QPushButton>

extrapaymentdialog::extrapaymentdialog(const QDate &minimumDate, const QDate &maximumDate,
                                       QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::extrapaymentdialog)
{
    ui->setupUi(this);

    ui->extraPaymentDateEdit->setCalendarPopup(true);
    ui->extraPaymentDateEdit->setMinimumDate(minimumDate);
    ui->extraPaymentDateEdit->setMaximumDate(maximumDate);
    ui->extraPaymentDateEdit->setDate(minimumDate);
    ui->extraPaymentAmountSpin->setDecimals(2);
    ui->extraPaymentAmountSpin->setLocale(QLocale(QLocale::Spanish, QLocale::Mexico));
    connect(ui->acceptPaymentButton, &QPushButton::clicked, this, &QDialog::accept);
    connect(ui->cancelPaymentButton, &QPushButton::clicked, this, &QDialog::reject);
}

extrapaymentdialog::~extrapaymentdialog()
{
    delete ui;
}

QDate extrapaymentdialog::commitmentDate() const
{
    return ui->extraPaymentDateEdit->date();
}

double extrapaymentdialog::amount() const
{
    return ui->extraPaymentAmountSpin->value();
}
