#ifndef EXTRAPAYMENTDIALOG_H
#define EXTRAPAYMENTDIALOG_H

#include <QDialog>
#include <QDate>

namespace Ui {
class extrapaymentdialog;
}

class extrapaymentdialog : public QDialog
{
    Q_OBJECT

public:
    explicit extrapaymentdialog(const QDate &minimumDate, const QDate &maximumDate,
                                QWidget *parent = nullptr);
    ~extrapaymentdialog();

    QDate commitmentDate() const;
    double amount() const;

private:
    Ui::extrapaymentdialog *ui;
};

#endif // EXTRAPAYMENTDIALOG_H
