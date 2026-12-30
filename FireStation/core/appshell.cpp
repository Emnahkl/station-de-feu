#include "appshell.h"

#include "../modules/employes/employe.h"
#include "../modules/employes/employeemainwindow.h"
#include "../modules/equipements/equipementswindow.h"
#include "../modules/vehicules/vehiclewindow.h"
#include "../modules/interventions/gestioninterventions.h"
#include "../modules/interventions/capteurflamme.h"
#include "../modules/employes/lecteurrfid.h"
#include "../modules/zones/zonemainwindow.h"
#include "../modules/campagnes/campagneswindow.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QDate>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace {

// Meme charte que le module Zones (rouge pompier, fond gris clair)
const char *kStyleShell = R"CSS(
#shellContent { background:#f3f4f7; }
#sharedSidebar QPushButton { color:#fbe9e9; background:transparent; border:none; text-align:left;
                             padding:10px 14px; border-radius:6px; font-size:13px; }
#sharedSidebar QPushButton:hover { background:rgba(255,255,255,0.14); }
#sharedSidebar QPushButton:checked { background:#d32f2f; color:white; font-weight:bold; }
#sharedSidebar QPushButton#btnReconnexion { background:white; color:#b71c1c;
                             font-weight:bold; text-align:center; }
#sharedSidebar QPushButton#btnReconnexion:hover { background:white; }
#sharedSidebar QPushButton#btnQuitter { text-align:center; color:#ffdede; }
#sharedSidebar QLabel { background:transparent; color:white; }
#userCard { background:rgba(0,0,0,0.35); border-radius:8px; }
#sideAvatar { background:#d32f2f; color:white; border-radius:18px; font-weight:bold; }
#menuPage { background:#f3f4f7; }
#menuTitle { font-size:24px; font-weight:bold; color:#b71c1c; }
#menuSub { color:#5f6368; font-size:13px; }
#dbOk { background:#e8f5e9; border:1px solid #a5d6a7; color:#1b5e20; border-radius:6px; padding:6px 10px; }
QFrame#tile { background:white; border:1px solid #e6e7ec; border-radius:10px; }
QFrame#tile:hover { border:1px solid #d32f2f; }
QFrame#tile QLabel { background:transparent; border:none; }
#tileIcon { font-size:34px; }
#tileTitle { font-size:16px; font-weight:bold; color:#202124; }
#tileDesc { color:#5f6368; font-size:12px; }
QPushButton#tileOpen { background:#d32f2f; color:white; border:none; border-radius:5px;
                       padding:8px 14px; font-weight:bold; }
QPushButton#tileOpen:hover { background:#b71c1c; }
QFrame#tileLocked { background:#f7f7f9; border:1px dashed #d0d2d8; border-radius:10px; }
QFrame#tileLocked QLabel { background:transparent; border:none; color:#9aa0a6; }
)CSS";

QString initiales(const Employe &u)
{
    QString s;
    if (!u.getPrenom().isEmpty()) s += u.getPrenom().at(0).toUpper();
    if (!u.getNom().isEmpty())    s += u.getNom().at(0).toUpper();
    return s.isEmpty() ? QStringLiteral("FS") : s;
}

} // namespace

// ---------------------------------------------------------------------------
//  Barre laterale partagee (meme rendu que la barre du module Zones)
// ---------------------------------------------------------------------------
SharedSideBar::SharedSideBar(QWidget *parent) : QFrame(parent), m_bg(":/zone/images/sidebar.png") {}

void SharedSideBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (m_bg.isNull()) { p.fillRect(rect(), QColor("#7a0c0c")); return; }
    const QColor top = m_bg.toImage().pixelColor(m_bg.width() / 2, 0);
    p.fillRect(rect(), top);
    const QPixmap sc = m_bg.scaledToWidth(width(), Qt::SmoothTransformation);
    p.drawPixmap(0, height() - sc.height(), sc);
    if (sc.height() < height()) {                       // raccord doux avec le haut
        QLinearGradient g(0, height() - sc.height() - 40, 0, height() - sc.height() + 40);
        QColor t0 = top; t0.setAlpha(255);
        QColor t1 = top; t1.setAlpha(0);
        g.setColorAt(0, t0); g.setColorAt(1, t1);
        p.fillRect(QRect(0, height() - sc.height() - 40, width(), 80), g);
    }
    QLinearGradient shade(0, 0, 0, height() * 0.6);      // lisibilite du menu
    shade.setColorAt(0, QColor(0, 0, 0, 120));
    shade.setColorAt(1, QColor(0, 0, 0, 0));
    p.fillRect(QRect(0, 0, width(), int(height() * 0.6)), shade);
    QLinearGradient bas(0, height() - 170, 0, height());  // lisibilite des boutons du bas
    bas.setColorAt(0, QColor(0, 0, 0, 0));
    bas.setColorAt(1, QColor(0, 0, 0, 150));
    p.fillRect(QRect(0, height() - 170, width(), 170), bas);
}

// ---------------------------------------------------------------------------
//  Fenetre principale
// ---------------------------------------------------------------------------
AppShell::AppShell(const QString &infoBase, QWidget *parent)
    : QMainWindow(parent), m_infoBase(infoBase)
{
    using M = Session::Module;
    m_modules = {
        {Interventions, "🚨", "Interventions",
         "CRUD des interventions, affectation automatique (véhicules, équipe, équipements), "
         "plan de départ, renforts, statistiques et export PDF.", Session::can(M::Interventions)},
        {Employes, "👥", "Employés",
         "CRUD des employés, comptes et rôles, Face ID, planning de garde, calendrier, "
         "statistiques, assistant et export PDF.", Session::can(M::Equipe)},
        {Vehicules, "🚒", "Véhicules",
         "CRUD de la flotte, alertes de maintenance, calendrier, recommandation de véhicule, "
         "statistiques, export CSV / PDF.", Session::can(M::Vehicules)},
        {Equipements, "🧰", "Équipements",
         "CRUD du matériel, seuils d'alerte de stock, contrôles et péremptions, "
         "statistiques et exports.", Session::can(M::Equipements)},
        {Zones, "🗺", "Zones de couverture",
         "Carte réelle des zones, CRUD intégré, zones prioritaires, alertes de sous-couverture, "
         "météo et statistiques.", Session::can(M::Zones)},
        {Campagnes, "📣", "Campagnes de sensibilisation",
         "CRUD des campagnes et animateurs, ciblage intelligent, planification par zone, "
         "évaluation d'impact, affiche et GIF animés.", Session::can(M::Sensibilisation)},
    };

    const Employe &u = Session::user();
    setWindowTitle(QStringLiteral("Fire Station — %1 (%2)")
                       .arg(u.nomComplet(), Employe::roleLabel(u.getRole())));
    setWindowIcon(QIcon(":/zone/images/logo.png"));
    setMinimumSize(1280, 760);
    setStyleSheet(kStyleShell);

    auto *central = new QWidget(this);
    auto *h = new QHBoxLayout(central);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);
    h->addWidget(construireSidebar());

    m_pages = new QStackedWidget(central);
    m_pages->setObjectName("shellContent");
    h->addWidget(m_pages, 1);
    setCentralWidget(central);

    m_pages->addWidget(construireMenu());
    ouvrir(Menu);

    // Maquette capteur de flamme (Arduino USB) : écoute permanente, l'alerte s'affiche
    // quel que soit le module ouvert. Sans carte branchée, rien ne se passe.
    new CapteurFlamme(this);
    // Lecteur de badges RFID (3e Arduino) : l'écran LCD répond quel que soit le module ouvert.
    // La barrière (2e Arduino) est gérée par le module Interventions.
    // Chaque module ne garde que SA carte (bannière READY / PRET / RFID_PRET), voir core/portsarduino.
    new LecteurRfid(this);
}

QFrame *AppShell::construireSidebar()
{
    auto *side = new SharedSideBar(this);
    side->setObjectName("sharedSidebar");
    side->setFixedWidth(230);
    auto *v = new QVBoxLayout(side);
    v->setContentsMargins(12, 14, 12, 14);
    v->setSpacing(4);

    auto *logo = new QLabel(side);
    logo->setPixmap(QPixmap(":/zone/images/logo.png")
                        .scaled(110, 110, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    v->addWidget(logo, 0, Qt::AlignHCenter);
    v->addSpacing(10);

    m_nav = new QButtonGroup(this);
    m_nav->setExclusive(true);
    auto ajouter = [&](int page, const QString &texte) {
        auto *b = new QPushButton(texte, side);
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        m_nav->addButton(b, page);
        v->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, page] { ouvrir(page); });
    };
    ajouter(Menu, QStringLiteral("☰   Menu principal"));
    for (const Module &m : m_modules)
        if (m.autorise)
            ajouter(m.page, m.icone + "   " + (m.page == Campagnes ? QStringLiteral("Sensibilisation") : m.titre));
    v->addStretch(1);

    // Utilisateur connecte
    const Employe &u = Session::user();
    auto *card = new QFrame(side);
    card->setObjectName("userCard");
    auto *ch = new QHBoxLayout(card);
    ch->setContentsMargins(8, 8, 8, 8);
    auto *av = new QLabel(initiales(u), card);
    av->setObjectName("sideAvatar");
    av->setFixedSize(36, 36);
    av->setAlignment(Qt::AlignCenter);
    auto *nom = new QLabel(QStringLiteral("<b>%1</b><br><span style='color:#ffd6d6'>%2</span>")
                               .arg(u.nomComplet().toHtmlEscaped(), Employe::roleLabel(u.getRole())), card);
    nom->setWordWrap(true);
    ch->addWidget(av);
    ch->addWidget(nom, 1);
    v->addWidget(card);
    v->addSpacing(6);

    auto *reco = new QPushButton(QStringLiteral("⟳   Reconnexion"), side);
    reco->setObjectName("btnReconnexion");
    reco->setCursor(Qt::PointingHandCursor);
    reco->setToolTip(QStringLiteral("Revenir à la connexion (reconnaissance faciale / identifiants)"));
    connect(reco, &QPushButton::clicked, this, &AppShell::reconnexion);
    v->addWidget(reco);

    auto *quit = new QPushButton(QStringLiteral("⏻   Quitter"), side);
    quit->setObjectName("btnQuitter");
    quit->setCursor(Qt::PointingHandCursor);
    connect(quit, &QPushButton::clicked, this, &QWidget::close);
    v->addWidget(quit);
    return side;
}

QWidget *AppShell::construireMenu()
{
    const Employe &u = Session::user();
    auto *page = new QWidget;
    page->setObjectName("menuPage");
    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(34, 28, 34, 28);
    v->setSpacing(10);

    auto *titre = new QLabel(QStringLiteral("Bienvenue, %1").arg(u.getPrenom().isEmpty() ? u.nomComplet() : u.getPrenom()));
    titre->setObjectName("menuTitle");
    auto *sous = new QLabel(QStringLiteral("Connecté en tant que <b>%1</b> — %2. Choisissez un module ci-dessous "
                                           "ou dans la barre latérale.")
                                .arg(Employe::roleLabel(u.getRole()),
                                     QLocale(QLocale::French).toString(QDate::currentDate(), "dddd d MMMM yyyy")));
    sous->setObjectName("menuSub");
    auto *base = new QLabel(QStringLiteral("● Base commune connectée : %1").arg(m_infoBase.toHtmlEscaped()));
    base->setObjectName("dbOk");
    v->addWidget(titre);
    v->addWidget(sous);
    v->addWidget(base, 0, Qt::AlignLeft);
    v->addSpacing(12);

    auto *grille = new QGridLayout;
    grille->setSpacing(16);
    int i = 0;
    for (const Module &m : m_modules) {
        if (!m.autorise && !Session::isChef())
            continue;                               // on n'affiche que les modules du role
        auto *tile = new QFrame;
        tile->setObjectName(m.autorise ? "tile" : "tileLocked");
        tile->setMinimumHeight(190);
        auto *tv = new QVBoxLayout(tile);
        tv->setContentsMargins(18, 16, 18, 16);
        auto *ic = new QLabel(m.icone);
        ic->setObjectName("tileIcon");
        auto *tt = new QLabel(m.titre);
        tt->setObjectName("tileTitle");
        auto *td = new QLabel(m.description);
        td->setObjectName("tileDesc");
        td->setWordWrap(true);
        tv->addWidget(ic);
        tv->addWidget(tt);
        tv->addWidget(td, 1);
        auto *open = new QPushButton(QStringLiteral("Ouvrir  →"));
        open->setObjectName("tileOpen");
        open->setCursor(Qt::PointingHandCursor);
        connect(open, &QPushButton::clicked, this, [this, p = m.page] { ouvrir(p); });
        tv->addWidget(open, 0, Qt::AlignRight);
        grille->addWidget(tile, i / 3, i % 3);
        ++i;
    }
    for (int c = 0; c < 3; ++c) grille->setColumnStretch(c, 1);
    v->addLayout(grille);
    v->addStretch(1);

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(page);
    return scroll;
}

// Une fenetre de module devient une page : on masque sa propre barre laterale et ses
// boutons de fermeture / menu, la barre laterale partagee les remplace.
void AppShell::integrer(QWidget *fenetre)
{
    fenetre->setWindowFlags(Qt::Widget);
    const QStringList aMasquer = {"sidebar", "frameSidebar", "btnHamburger", "btnMenu", "btnPower"};
    for (const QString &nom : aMasquer)
        for (QWidget *w : fenetre->findChildren<QWidget *>(nom))
            w->hide();
    fenetre->installEventFilter(this);
}

QWidget *AppShell::creerModule(int page)
{
    QWidget *w = nullptr;
    switch (page) {
    case Interventions: {
        auto *f = new GestionInterventions(m_pages);
        integrer(f);
        if (auto *lbl = f->findChild<QLabel *>("labelAdmin"))
            lbl->setText(Session::user().nomComplet().toUpper());
        w = f;
        break;
    }
    case Employes: {
        auto *f = new EmployeeMainWindow(m_pages);
        integrer(f);
        w = f;
        break;
    }
    case Vehicules: {
        auto *f = new VehicleWindow(m_pages);
        integrer(f);
        connect(f, &VehicleWindow::ouvrirInterventions, this, [this] { ouvrir(Interventions); });
        connect(f, &VehicleWindow::ouvrirTableauDeBord, this, [this] { ouvrir(Menu); });
        f->afficherVehicules();                    // ouvre directement la liste (CRUD)
        w = f;
        break;
    }
    case Equipements: {
        auto *f = new EquipementsWindow(m_pages);
        integrer(f);
        w = f;
        break;
    }
    case Zones: {
        auto *f = new ZoneMainWindow(m_pages);
        integrer(f);
        const Employe &u = Session::user();
        if (auto *lbl = f->findChild<QLabel *>("zoneUser"))
            lbl->setText(QStringLiteral("<b>%1</b><br><span style='color:#7a7d86'>%2</span>")
                             .arg(u.nomComplet().toHtmlEscaped(), Employe::roleLabel(u.getRole())));
        if (auto *av = f->findChild<QLabel *>("avatar"))
            av->setText(initiales(u));
        connect(f, &ZoneMainWindow::demanderInterventions, this, [this] { ouvrir(Interventions); });
        w = f;
        break;
    }
    case Campagnes: {
        auto *f = new CampagnesWindow(m_pages);
        if (f->menu()) f->menu()->hide();
        f->installEventFilter(this);
        w = f;
        break;
    }
    default:
        break;
    }
    return w;
}

void AppShell::ouvrir(int page)
{
    if (page != Menu) {
        const auto it = std::find_if(m_modules.cbegin(), m_modules.cend(),
                                     [page](const Module &m) { return m.page == page; });
        if (it == m_modules.cend() || !it->autorise) {
            QMessageBox::warning(this, QStringLiteral("Accès refusé"),
                                 QStringLiteral("Votre rôle (%1) n'a pas accès à ce module.")
                                     .arg(Employe::roleLabel(Session::user().getRole())));
            return;
        }
    }

    QWidget *w = nullptr;
    if (page == Menu) {
        w = m_pages->widget(0);
    } else {
        w = m_crees.value(page, nullptr);
        if (!w) {
            QApplication::setOverrideCursor(Qt::WaitCursor);
            w = creerModule(page);
            QApplication::restoreOverrideCursor();
            if (!w) return;
            m_crees.insert(page, w);
            m_pages->addWidget(w);
        } else if (auto *c = qobject_cast<CampagnesWindow *>(w)) {
            c->recharger();                        // donnees a jour (employes / zones modifies ailleurs)
        }
    }
    m_pages->setCurrentWidget(w);
    if (auto *b = m_nav->button(page))
        b->setChecked(true);
}

void AppShell::reconnexion()
{
    if (QMessageBox::question(this, QStringLiteral("Reconnexion"),
                              QStringLiteral("Fermer la session de %1 et revenir à la connexion "
                                             "(reconnaissance faciale / identifiants) ?")
                                  .arg(Session::user().nomComplet()))
        != QMessageBox::Yes)
        return;
    m_sortieVolontaire = true;
    hide();
    QApplication::exit(kCodeReconnexion);
}

// Un module qui tente de se fermer (ancien bouton « quitter ») ne doit pas detruire sa page
bool AppShell::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Close && watched != this && !m_sortieVolontaire) {
        event->ignore();
        ouvrir(Menu);
        return true;
    }
    return QMainWindow::eventFilter(watched, event);
}

void AppShell::closeEvent(QCloseEvent *event)
{
    if (!m_sortieVolontaire
        && QMessageBox::question(this, QStringLiteral("Quitter"),
                                 QStringLiteral("Quitter l'application Fire Station ?"))
               != QMessageBox::Yes) {
        event->ignore();
        return;
    }
    m_sortieVolontaire = true;
    event->accept();
    QApplication::exit(0);
}
