#ifndef SALEWIZARDVIEW_H
#define SALEWIZARDVIEW_H

#include <QWidget>

#include "application/commercial/dto/commercialdtos.h"

namespace application {
struct CommercialSaleRegistrationDetailsDto;
}

namespace Ui {
class SaleWizardView;
}

class SaleDetailsView;

class SaleWizardView : public QWidget
{
    Q_OBJECT

public:
    explicit SaleWizardView(QWidget *parent = nullptr);
    ~SaleWizardView();

    SaleDetailsView &detailsView();
    void showSavedSaleDetails(const application::CommercialSaleRegistrationDetailsDto &details);
    void showRefinancingDetails(const application::CommercialSaleRegistrationDetailsDto &details);
    void setSaving(bool saving);
    void setRefinancingSaving(bool saving);
    void showRefinancingError(const QString &message);
    void showSaveResult(bool success, int saleFolio, const QString &message);

signals:
    void saveSaleRequested();
    void saveRefinancingRequested(const application::SaleRefinancingDto &refinancing);
    void returnToCommercial();

private slots:
    void onCancelClicked();
    void printContract();

private:
    Ui::SaleWizardView *ui;
    SaleDetailsView *m_detailsView = nullptr;
    bool m_isSavedSaleView = false;
    bool m_isRefinancingView = false;

    bool eventFilter(QObject *watched, QEvent *event) override;
    bool confirmDiscard();
    void resetToInitialState();

    void setupNewSaleFlow();
    void setupSaleDetailsFlow(bool isAdmin);
    void setupCollectionFlow(bool isAdmin);
};

#endif // SALEWIZARDVIEW_H
