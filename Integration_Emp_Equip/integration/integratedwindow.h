#ifndef INTEGRATEDWINDOW_H
#define INTEGRATEDWINDOW_H

#include <QMainWindow>
#include <QList>

class QEvent;
class QPushButton;
class QStackedWidget;
class EmployeeMainWindow;
class EquipementsWindow;
class GestionInterventions;

class IntegratedWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit IntegratedWindow(QWidget *parent = nullptr);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void openMenuEntry(int index);

    QStackedWidget *pages = nullptr;
    EmployeeMainWindow *employes = nullptr;
    EquipementsWindow *equipements = nullptr;
    GestionInterventions *interventions = nullptr;
    QList<QPushButton *> menuButtons;
};

#endif
