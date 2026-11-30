#include "integratedwindow.h"

#include "../employee_task_s11/employe.h"
#include "../employee_task_s11/mainwindow.h"
#include "../equipementswindow.h"
#include "../integration/emp_interv/gestioninterventions.h"

#include <QEvent>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QHBoxLayout>
#include <QStackedWidget>
#include <QVBoxLayout>

IntegratedWindow::IntegratedWindow(QWidget *parent)
    : QMainWindow(parent), pages(new QStackedWidget(this))
{
    auto *central = new QWidget(this);
    auto *layout = new QHBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *sidebar = new QFrame(central);
    sidebar->setObjectName(QStringLiteral("sharedSidebar"));
    sidebar->setFixedWidth(220);
    auto *menu = new QVBoxLayout(sidebar);
    menu->setContentsMargins(12, 18, 12, 18);
    menu->setSpacing(8);
    auto *brand = new QLabel(QStringLiteral("INTEGRATION EMP-EQUIP-INTERVENTIONS"), sidebar);
    brand->setObjectName(QStringLiteral("sharedBrand"));
    brand->setAlignment(Qt::AlignCenter);
    brand->setWordWrap(true);
    menu->addWidget(brand);
    menu->addSpacing(22);

    const QStringList labels = {
        QStringLiteral("▦   Tableau de bord"),
        QStringLiteral("⚠   Interventions"),
        QStringLiteral("☻   Employés"),
        QStringLiteral("▣   Véhicules"),
        QStringLiteral("🧰   Équipements"),
        QStringLiteral("⌖   Zones de couverture"),
        QStringLiteral("⌖   Carte"),
        QStringLiteral("◉   Campagnes"),
        QStringLiteral("♟   Volontaires"),
        QStringLiteral("⚙   Paramètres")
    };
    for (int i = 0; i < labels.size(); ++i) {
        auto *button = new QPushButton(labels.at(i), sidebar);
        button->setObjectName(QStringLiteral("sharedMenu_%1").arg(i));
        button->setCheckable(true);
        button->setAutoExclusive(true);
        button->setMinimumHeight(44);
        menu->addWidget(button);
        menuButtons.append(button);
        connect(button, &QPushButton::clicked, this, [this, i]() { openMenuEntry(i); });
    }
    menu->addStretch();

    sidebar->setStyleSheet(QStringLiteral(
        "#sharedSidebar { border-image: url(:/images/sidebar_bg.png) 0 0 0 0 stretch stretch; }"
        "#sharedBrand { color:white; font-size:17px; font-weight:bold; padding:18px 4px; }"
        "#sharedSidebar QPushButton { color:white; text-align:left; background:rgba(76,5,8,190);"
        "border:0; border-radius:8px; padding:10px 12px; }"
        "#sharedSidebar QPushButton:hover, #sharedSidebar QPushButton:checked { background:#d71920; }"
        "#sharedSidebar QPushButton:disabled { color:rgba(255,255,255,145); background:rgba(55,5,8,125); }"));

    layout->addWidget(sidebar);
    layout->addWidget(pages, 1);

    employes = new EmployeeMainWindow(pages);
    employes->setWindowFlags(Qt::Widget);
    equipements = new EquipementsWindow(pages);
    equipements->setWindowFlags(Qt::Widget);
    interventions = new GestionInterventions(pages);
    interventions->setWindowFlags(Qt::Widget);
    if (auto *internal = employes->findChild<QWidget *>(QStringLiteral("sidebar")))
        internal->hide();
    if (auto *internal = equipements->findChild<QWidget *>(QStringLiteral("frameSidebar")))
        internal->hide();
    if (auto *internal = interventions->findChild<QWidget *>(QStringLiteral("sidebar")))
        internal->hide();

    pages->addWidget(employes);
    pages->addWidget(equipements);
    pages->addWidget(interventions);
    employes->installEventFilter(this);
    equipements->installEventFilter(this);
    interventions->installEventFilter(this);
    connect(interventions, &GestionInterventions::ouvrirEmployes, this,
            [this]() { openMenuEntry(2); });

    const bool canOpenEmployees = Session::can(Session::Module::Equipe);
    const bool canOpenEquipment = Session::can(Session::Module::Equipements);
    const bool canOpenInterventions = Session::can(Session::Module::Interventions);
    for (int i = 0; i < menuButtons.size(); ++i)
        menuButtons.at(i)->setEnabled((i == 1 && canOpenInterventions)
                                      || (i == 2 && canOpenEmployees)
                                      || (i == 4 && canOpenEquipment));

    setCentralWidget(central);
    setMinimumSize(1280, 720);
    if (canOpenInterventions)
        openMenuEntry(1);
    else if (canOpenEmployees)
        openMenuEntry(2);
    else if (canOpenEquipment)
        openMenuEntry(4);
    else {
        auto *accessMessage = new QLabel(
            QStringLiteral("Votre rôle n'a pas accès aux modules Interventions, Employés ou Équipements."), pages);
        accessMessage->setAlignment(Qt::AlignCenter);
        pages->addWidget(accessMessage);
        pages->setCurrentWidget(accessMessage);
        setWindowTitle(QStringLiteral("Integration Emp-Equip"));
    }
}

void IntegratedWindow::openMenuEntry(int index)
{
    if (index < 0 || index >= menuButtons.size() || !menuButtons.at(index)->isEnabled())
        return;

    if (index == 2) {
        pages->setCurrentWidget(employes);
        setWindowTitle(QStringLiteral("Integration Emp-Equip — Gestion des employés"));
    } else if (index == 1) {
        pages->setCurrentWidget(interventions);
        interventions->marquerMenu();
        setWindowTitle(QStringLiteral("Integration Emp-Equip — Gestion des interventions"));
    } else if (index == 4) {
        pages->setCurrentWidget(equipements);
        setWindowTitle(QStringLiteral("Integration Emp-Equip — Gestion des équipements"));
    } else {
        return;
    }
    menuButtons.at(index)->setChecked(true);
}

bool IntegratedWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Close &&
        (watched == employes || watched == equipements || watched == interventions)) {
        QMetaObject::invokeMethod(this, [this]() { close(); }, Qt::QueuedConnection);
        return true;
    }
    return QMainWindow::eventFilter(watched, event);
}
