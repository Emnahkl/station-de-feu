#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QJsonArray>
#include <QJsonObject>
#include <QMainWindow>

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class QPushButton;
class EmployeeMainWindow;
class EquipementsWindow;
class CampagnesWindow;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private:
    void openEmployeeModule();
    void openEquipmentModule();
    void openCampaignModule();
    void selectPage(int index);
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

    Ui::MainWindow *ui;
    QPushButton *employeesButton = nullptr;
    QPushButton *equipmentButton = nullptr;
    QPushButton *campaignButton = nullptr;
    EmployeeMainWindow *employeePage = nullptr;
    EquipementsWindow *equipmentPage = nullptr;
    CampagnesWindow *campaignPage = nullptr;
    QJsonArray vehicles;
    QString lastNotificationSignature;
};

#endif // MAINWINDOW_H
