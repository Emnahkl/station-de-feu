#include "integratedwindow.h"

#include "../employee_task_s11/employe.h"
#include "../employee_task_s11/mainwindow.h"
#include "../equipementswindow.h"
#include "../../emna/Sources/gestioninterventions.h"

#include <QEvent>
#include <QFrame>
#include <QLabel>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QHBoxLayout>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace {
QString standaloneInterventionsExecutable()
{
    QDir searchDir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 10; ++i) {
        const QString candidate = searchDir.filePath(
            QStringLiteral("emna/Application/GestionInterventions.exe"));
        const QFileInfo candidateInfo(candidate);
        if (candidateInfo.isFile())
            return candidateInfo.absoluteFilePath();
        if (!searchDir.cdUp())
            break;
    }
    return {};
}

void launchStandaloneInterventions()
{
    const QString executable = standaloneInterventionsExecutable();
    if (executable.isEmpty()) {
        QMessageBox::warning(nullptr, QObject::tr("Gestion des interventions"),
                             QObject::tr("L'application autonome Gestion Interventions est introuvable."));
        return;
    }

    if (!QProcess::startDetached(executable, {}, QFileInfo(executable).absolutePath())) {
        QMessageBox::warning(nullptr, QObject::tr("Gestion des interventions"),
                             QObject::tr("Impossible de lancer l'application autonome."));
    }
}
}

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
    auto *brand = new QLabel(QStringLiteral("FIRE STATION"), sidebar);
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
        QStringLiteral("⚙   Paramètres"),
        QStringLiteral("Ouvrir Gestion Interventions")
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

    const bool canOpenInterventions = Session::can(Session::Module::Interventions);
    const bool canOpenEmployees = Session::can(Session::Module::Equipe);
    const bool canOpenEquipment = Session::can(Session::Module::Equipements);
    if (canOpenEmployees) {
        employes = new EmployeeMainWindow(pages);
        employes->setWindowFlags(Qt::Widget);
        if (auto *internal = employes->findChild<QWidget *>(QStringLiteral("sidebar")))
            internal->hide();
        pages->addWidget(employes);
        employes->installEventFilter(this);
    }
    if (canOpenEquipment) {
        equipements = new EquipementsWindow(pages);
        equipements->setWindowFlags(Qt::Widget);
        if (auto *internal = equipements->findChild<QWidget *>(QStringLiteral("frameSidebar")))
            internal->hide();
        pages->addWidget(equipements);
        equipements->installEventFilter(this);
    }
    if (canOpenInterventions) {
        interventions = new GestionInterventions(pages);
        interventions->setWindowFlags(Qt::Widget);
        pages->addWidget(interventions);
        interventions->installEventFilter(this);
    }

    for (int i = 0; i < menuButtons.size(); ++i)
        menuButtons.at(i)->setEnabled((i == 10 && canOpenInterventions)
                                      || (i == 1 && canOpenInterventions)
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
            QStringLiteral("Votre rôle n'a pas accès aux modules de cette application."), pages);
        accessMessage->setAlignment(Qt::AlignCenter);
        pages->addWidget(accessMessage);
        pages->setCurrentWidget(accessMessage);
        setWindowTitle(QStringLiteral("Fire Station"));
    }
}

void IntegratedWindow::openMenuEntry(int index)
{
    if (index < 0 || index >= menuButtons.size() || !menuButtons.at(index)->isEnabled())
        return;

    if (index == 10) {
        launchStandaloneInterventions();
        return;
    }

    if (index == 2) {
        pages->setCurrentWidget(employes);
        setWindowTitle(QStringLiteral("Fire Station — Gestion des employés"));
    } else if (index == 4) {
        pages->setCurrentWidget(equipements);
        setWindowTitle(QStringLiteral("Fire Station — Gestion des équipements"));
    } else if (index == 1) {
        pages->setCurrentWidget(interventions);
        setWindowTitle(QStringLiteral("Fire Station — Interventions"));
    } else {
        return;
    }
    menuButtons.at(index)->setChecked(true);
}

bool IntegratedWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Close
        && (watched == employes || watched == equipements || watched == interventions)) {
        QMetaObject::invokeMethod(this, [this]() { close(); }, Qt::QueuedConnection);
        return true;
    }
    return QMainWindow::eventFilter(watched, event);
}
