#ifndef VEHICLEWINDOW_H
#define VEHICLEWINDOW_H

#include <QJsonArray>
#include <QJsonObject>
#include <QMainWindow>

class QPushButton;

QT_BEGIN_NAMESPACE
namespace Ui { class VehicleWindow; }
QT_END_NAMESPACE

class VehicleWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit VehicleWindow(QWidget *parent = nullptr);
    ~VehicleWindow();
    void afficherVehicules();          // ouvre directement la liste (CRUD)

signals:
    void ouvrirTableauDeBord();
    void ouvrirInterventions();

private:
    void loadVehicles();
    void refreshTable();
    void refreshDashboard();
    void updateNotificationCenter();
    void resetForm();
    void editVehicle(const QString &immatriculation);
    void deleteVehicle(const QString &immatriculation);
    void saveVehicle();
    void showMaintenanceAlerts();
    void showVehicleCalendar();
    void showMaintenanceTimeline();
    void showStatistics();
    void recommendVehicle();
    void exportCsv();
    void exportPdf();
    int indexForRegistration(const QString &immatriculation) const;
    bool isMaintenanceDue(const QJsonObject &vehicle) const;
    bool hasMaintenanceAlert(const QJsonObject &vehicle) const;

    Ui::VehicleWindow *ui;
    QJsonArray vehicles;
    QString lastNotificationSignature;
    QPushButton *interventionsButton = nullptr;
};

#endif // VEHICLEWINDOW_H
