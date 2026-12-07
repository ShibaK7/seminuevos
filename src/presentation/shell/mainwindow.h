#ifndef PRESENTATION_SHELL_MAINWINDOW_H
#define PRESENTATION_SHELL_MAINWINDOW_H

#include "application/auth/dto/authdtos.h"

#include <QMainWindow>
#include <QPointer>

#include <functional>

#include "application/commercial/dto/commercialdtos.h"

QT_BEGIN_NAMESPACE
namespace Ui {
    class MainWindow;
}
QT_END_NAMESPACE

namespace presentation {
class InventoryPresenter;
class CommercialPresenter;
class FinancePresenter;
}

class InventoryView;
class CommercialMainView;
class FinanceView;
class SaleDetails;
class SaleDetailsView;
class VehicleRecordView;
class VehicleWizardView;
class SaleWizardView;
class SettingsView;

// Ventana principal: la cáscara. Barra lateral de módulos, barra superior con
// el rol y, dentro del área de contenido, una pila que alterna entre la página
// del inventario (InventoryView, con su propio .ui), el asistente de registro
// y el expediente de un vehículo.
//
// El menú lateral y el logo vienen de mainwindow.ui como widgets promovidos
// ("Promover a…"). Esta clase solo los conecta y decide qué página se
// ve; lo que pasa dentro de cada página es de esa página y de su presenter.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Cómo se crea el asistente de registro. Lo pone la raíz de composición,
    // que es quien tiene el servicio y el TaskRunner que el asistente necesita:
    // esta ventana no sabe armarlos.
    using WizardFactory = std::function<VehicleWizardView *(QWidget *parent)>;
    void setWizardFactory(WizardFactory factory);

    // Cómo se crea el expediente de un folio (US-03.3). También lo pone la
    // raíz de composición: es quien tiene los servicios y el rol de la sesión.
    using RecordFactory = std::function<VehicleRecordView *(QWidget *parent, int folio)>;
    void setRecordFactory(RecordFactory factory);
    using SaleDetailsFactory = std::function<SaleDetails *(QWidget *parent, int folio)>;
    void setSaleDetailsFactory(SaleDetailsFactory factory);

    // Quién entró: la barra superior muestra su rol.
    void setSession(const application::SessionDto &session);
    // Si "Finanzas" aparece en el menú lateral. Lo decide la raíz de
    // composición con la regla del dominio (FinanceAccess): la ventana no
    // compara roles.
    void setFinanceAvailable(bool available);

    // La página del inventario, para que la raíz de composición le arme su
    // presenter.
    InventoryView &inventoryView();
    SaleWizardView &saleWizardView();
    CommercialMainView &commercialView();
    FinanceView &financeView();

    // Conecta la página del inventario con su presenter, y a este con los
    // registros que haga el asistente.
    void bindInventory(presentation::InventoryPresenter &presenter);
    void bindCommercial(presentation::CommercialPresenter &presenter);
    // Conecta la página de Finanzas con su presenter, y hace que entrar desde
    // el menú lateral la vuelva a leer: sus saldos los mueven Configuraciones,
    // las compras, las ventas y otras sesiones, y la página no se entera de
    // ninguno (mismo criterio que Configuraciones).
    void bindFinance(presentation::FinancePresenter &presenter);

    // La página Configuraciones (US-07.1). La raíz de composición la arma
    // solo si el rol la puede ver; sin ella, el menú no muestra el módulo.
    // Con ella, la ventana la toma (pasa a ser su página) y muestra el menú.
    void setSettingsPage(SettingsView *page);
    void setSaleRefinancingSaving(bool saving);
    void finishSaleRefinancing(const application::CommercialWriteResultDto &result);

signals:
    void saleRefinancingRequested(const application::SaleRefinancingDto &refinancing);

protected:
    // Cerrar la ventana también pregunta por los cambios sin guardar del
    // expediente y de los parámetros de Configuraciones (y espera si se están
    // guardando).
    void closeEvent(QCloseEvent *event) override;

private:
    WizardFactory m_wizardFactory;
    RecordFactory m_recordFactory;
    SaleDetailsFactory m_saleDetailsFactory;

    // --- Asistente ---
    // Hay a lo más un asistente. "Agregar Vehículo" retoma el que ya exista,
    // con lo capturado intacto, en vez de crear otro. Cambiar de página no lo
    // cierra: solo se destruye cuando él mismo pide volver al inventario, al
    // cancelar o después de registrar.
    void openVehicleWizard();
    void closeVehicleWizard();
    void onVehicleRegistered(int folio);

    // --- Expediente ---
    // Hay a lo más uno, independiente del asistente: un alta a medias sigue
    // viva mientras se consulta otra unidad. Reabrir el mismo folio lo vuelve
    // a mostrar y lo relee; abrir otro reemplaza al actual, si este lo
    // permite (no tiene cambios sin guardar, o el usuario los descarta).
    void openVehicleRecord(int folio);
    void closeVehicleRecord();
    void onVehicleChanged(int folio);
    void openSaleWizard();
    void openSaleDetails(int folio);
    void openFullSaleDetails(int folio);
    void openSaleRefinancing();
    void showFullSaleDetails(const application::CommercialSaleRegistrationDetailsDto &details);
    void closeFullSaleDetails();
    void closeSaleDetails();
    // Quita una página de la pila y la destruye. Solo vuelve al inventario si
    // esa página era la visible: un registro que termina en segundo plano no
    // debe tapar lo que el usuario está viendo.
    void dropPage(QWidget *page);

    void showModulePending(const QString &moduleName);

    Ui::MainWindow *ui;

    // El asistente en curso, o nulo si no hay ninguno. Mientras no sea nulo,
    // openVehicleWizard() lo vuelve a mostrar en vez de crear otro: esto es
    // lo que garantiza que haya uno solo. Su dueño es mainContentStack, no
    // esta clase. QPointer y no un puntero crudo: si el asistente se
    // destruyera por otro camino que closeVehicleWizard() (al destruirse el
    // stack, por ejemplo), el puntero queda en nulo en vez de colgando.
    QPointer<VehicleWizardView> m_wizard;

    // El expediente abierto y su folio, o nulo y -1. El folio se guarda aquí y
    // no se le pregunta a la vista: así basta una vista sin presenter (en las
    // pruebas de la cáscara) para saber cuál está abierto.
    QPointer<VehicleRecordView> m_record;
    int m_recordFolio = -1;
    QPointer<SaleDetails> m_saleDetails;
    QPointer<QWidget> m_fullSaleDetailsPage;
    QPointer<SaleDetailsView> m_fullSaleDetailsView;
    bool m_fullSaleDetailsReturnsToCommercial = false;
    bool m_fullSaleDetailsIsRefinancing = false;

    // El presenter de la rejilla. Su dueño es esta ventana (es su hijo).
    QPointer<presentation::InventoryPresenter> m_inventory;
    // Configuraciones, si el rol la puede ver. Cambiar de módulo no la cierra:
    // queda viva con lo capturado, como el expediente.
    QPointer<SettingsView> m_settingsPage;
};
#endif // PRESENTATION_SHELL_MAINWINDOW_H
