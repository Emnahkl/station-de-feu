#include "gestioninterventions.h"
#include "ui_gestioninterventions.h"
#include "graphiques.h"
#include "capteurflamme.h"
#include "arduinobarriere.h"
#include "departcamion.h"

#include <QApplication>
#include <QListWidget>
#include <QTime>

#include <QAbstractTextDocumentLayout>
#include <QBrush>
#include <QColor>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QDialog>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QSpinBox>
#include <QHeaderView>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QSet>
#include <QPdfWriter>
#include <QPixmap>
#include <QPolygonF>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSplitter>
#include <QRegularExpressionValidator>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStyle>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QTextDocument>
#include <QTimeEdit>
#include <QTimer>
#include <QUrl>
#include <algorithm>

namespace {

QStringList listeTypes()    { return Intervention::types(); }
QStringList listeGravites() { return Intervention::gravites(); }
QStringList listeStatuts()  { return Intervention::statuts(); }

QColor couleurGravite(const QString &g)
{
    if (g == "Critique") return QColor("#b91c1c");
    if (g == "Élevée")   return QColor("#ea580c");
    if (g == "Moyenne")  return QColor("#b45309");
    return QColor("#15803d");
}

QColor couleurStatut(const QString &s)
{
    if (s == "En cours")   return QColor("#b45309");
    if (s == "En attente") return QColor("#b91c1c");
    return QColor("#15803d");
}

// ---- Données des graphiques (écran + PDF) ----
QVector<DonneeGraphique> donneesStatut(const QVector<Intervention> &l)
{
    QVector<DonneeGraphique> d;
    const QStringList s = listeStatuts();
    for (int i = 0; i < s.size(); ++i) {
        int n = 0;
        for (int k = 0; k < l.size(); ++k) if (l[k].getStatut() == s[i]) ++n;
        QColor c = (s[i] == "En cours") ? QColor("#f59e0b")
                 : (s[i] == "En attente") ? QColor("#ef4444") : QColor("#22c55e");
        DonneeGraphique g = { s[i], double(n), c };
        d.push_back(g);
    }
    return d;
}

QVector<DonneeGraphique> donneesGravite(const QVector<Intervention> &l)
{
    QVector<DonneeGraphique> d;
    const QStringList s = listeGravites();
    const QColor couleurs[] = { QColor("#22c55e"), QColor("#f59e0b"), QColor("#ea580c"), QColor("#b91c1c") };
    for (int i = 0; i < s.size(); ++i) {
        int n = 0;
        for (int k = 0; k < l.size(); ++k) if (l[k].getGravite() == s[i]) ++n;
        DonneeGraphique g = { s[i], double(n), couleurs[i] };
        d.push_back(g);
    }
    return d;
}

QVector<DonneeGraphique> donneesType(const QVector<Intervention> &l)
{
    QMap<QString, int> compte;
    for (int k = 0; k < l.size(); ++k) compte[l[k].getType()]++;
    QVector<QPair<int, QString> > tri;
    for (QMap<QString, int>::const_iterator it = compte.constBegin(); it != compte.constEnd(); ++it)
        tri.push_back(qMakePair(it.value(), it.key()));
    std::sort(tri.begin(), tri.end(), [](const QPair<int, QString> &a, const QPair<int, QString> &b) {
        return a.first != b.first ? a.first > b.first : a.second < b.second;
    });
    const QColor palette[] = { QColor("#1f2d3d"), QColor("#b91c1c"), QColor("#2563eb"),
                               QColor("#f59e0b"), QColor("#16a34a"), QColor("#7c3aed") };
    QVector<DonneeGraphique> d;
    int autres = 0;
    for (int i = 0; i < tri.size(); ++i) {
        if (i < 6) {
            DonneeGraphique g = { tri[i].second, double(tri[i].first), palette[i] };
            d.push_back(g);
        } else {
            autres += tri[i].first;
        }
    }
    if (autres > 0) {
        DonneeGraphique g = { QObject::tr("Autres"), double(autres), QColor("#9ca3af") };
        d.push_back(g);
    }
    return d;
}

// ---- Petits outils d'interface ----
void repolir(QWidget *w)
{
    w->style()->unpolish(w);
    w->style()->polish(w);
    w->update();
}

// Propriété dynamique lue par la feuille de style du .ui : erreur="true" (bordure rouge),
// actif="true" (bouton de tri / statistiques enfoncé), etat="..." (couleur du bandeau)
void definirPropriete(QWidget *w, const char *nom, const QVariant &valeur)
{
    if (w->property(nom) == valeur)
        return;
    w->setProperty(nom, valeur);
    repolir(w);
}

QTime heureSansSecondes(const QTime &t)
{
    return QTime(t.hour(), t.minute());
}

// Icônes dessinées en code (coche et croix) pour les boutons Enregistrer / Annuler
QIcon iconeCoche(const QColor &c)
{
    QPixmap pm(36, 36);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(c, 4.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPolyline(QPolygonF() << QPointF(7, 19) << QPointF(15, 27) << QPointF(29, 10));
    p.end();
    return QIcon(pm);
}

QIcon iconeCroix(const QColor &c)
{
    QPixmap pm(36, 36);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(c, 4.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(9, 9), QPointF(27, 27));
    p.drawLine(QPointF(27, 9), QPointF(9, 27));
    p.end();
    return QIcon(pm);
}

} // namespace

// =====================================================================================
//  Construction
// =====================================================================================
GestionInterventions::GestionInterventions(QWidget *parent)
    : QWidget(parent), ui(new Ui::GestionInterventions), m_tri(TriId), m_idCroissant(true), m_dateCroissante(false),
      m_idAffectation(-1), m_mode(ModeListe), m_contexte(CtxAucun), m_idEdition(-1), m_ligneEdition(-1), m_touches(0),
      m_timerMessage(new QTimer(this))
{
    ui->setupUi(this);

    // Les propriétés posées par le .ui ne sont prises en compte par la feuille de style
    // qu'après un nouveau « polish »
    repolir(ui->bandeau);

    m_timerMessage->setSingleShot(true);
    connect(m_timerMessage, &QTimer::timeout, this, [this]() {
        if (m_mode == ModeListe && m_contexte == CtxAucun)
            ui->bandeau->setVisible(false);
    });

    // ---- Tableau : Type / Date / Zone / Gravité / Statut ont une largeur fixe (assez large pour
    // y loger les champs de saisie), l'adresse prend tout le reste
    QTableWidget *t = ui->tableInterventions;
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QHeaderView *entete = t->horizontalHeader();
    entete->setStretchLastSection(false);
    entete->setSectionResizeMode(QHeaderView::Fixed);
    entete->setSectionResizeMode(0, QHeaderView::ResizeToContents);   // ID
    entete->setSectionResizeMode(2, QHeaderView::Stretch);            // Adresse
    t->setColumnWidth(1, 185);   // Type
    t->setColumnWidth(3, 240);   // Date et heure
    t->setColumnWidth(4, 175);   // Zone
    t->setColumnWidth(5, 125);   // Gravité
    t->setColumnWidth(6, 125);   // Statut
    t->setTextElideMode(Qt::ElideRight);
    connect(t, &QTableWidget::itemSelectionChanged, this, [this]() {
        if (m_contexte == CtxDetail) {          // la fiche suit la ligne sélectionnée
            if (idCourant() >= 0) consulter(); else masquerBandeau();
        }
        majBoutons();
    });
    connect(t, &QTableWidget::cellDoubleClicked, this, [this]() {
        if (m_mode == ModeListe && m_contexte != CtxSuppression)
            modifier();
    });

    // ---- Boutons -> slots
    connect(ui->btnAjouter,       &QPushButton::clicked, this, &GestionInterventions::ajouter);
    connect(ui->btnModifier,      &QPushButton::clicked, this, &GestionInterventions::modifier);
    connect(ui->btnSupprimer,     &QPushButton::clicked, this, &GestionInterventions::supprimer);
    connect(ui->btnConsulter,     &QPushButton::clicked, this, &GestionInterventions::consulter);
    connect(ui->btnExportPdf,     &QPushButton::clicked, this, &GestionInterventions::exporterPdf);
    connect(ui->btnTriDate,       &QPushButton::clicked, this, &GestionInterventions::trierParDate);
    connect(ui->btnTriId,         &QPushButton::clicked, this, &GestionInterventions::trierParId);
    connect(ui->btnStats,         &QPushButton::clicked, this, &GestionInterventions::afficherStats);
    connect(ui->btnRetourListe,   &QPushButton::clicked, this, [this]() { montrerListe(); });
    connect(ui->btnRetourParcours, &QPushButton::clicked, this, [this]() { montrerListe(); });
    connect(ui->btnAffectation,   &QPushButton::clicked, this, &GestionInterventions::afficherAffectation);
    connect(ui->btnRetourAffectation, &QPushButton::clicked, this, [this]() { montrerListe(); });
    connect(ui->btnValiderAffectation, &QPushButton::clicked, this, &GestionInterventions::validerAffectation);
    m_btnChoisirEmployes = new QPushButton(tr("Choisir les employés…"), this);
    m_btnChoisirEmployes->setObjectName("btnChoisirEmployes");
    m_btnChoisirEmployes->setCursor(Qt::PointingHandCursor);
    m_btnChoisirEmployes->setToolTip(tr("Choisir vous-même les employés de cette intervention"));
    ui->affectationHeader->insertWidget(ui->affectationHeader->indexOf(ui->btnValiderAffectation), m_btnChoisirEmployes);
    connect(m_btnChoisirEmployes, &QPushButton::clicked, this, &GestionInterventions::choisirEmployes);
    ui->btnValiderAffectation->setIcon(iconeCoche(Qt::white));
    ui->btnValiderAffectation->setIconSize(QSize(18, 18));
    creerRessources();
    creerBarriere();                // scénario Arduino AA4 : barrière de la caserne (page index 5)
    connect(ui->btnParcours,      &QPushButton::clicked, this, &GestionInterventions::afficherParcours);
    connect(ui->btnPower,         &QPushButton::clicked, this, &GestionInterventions::close);
    connect(ui->btnBandeauOk,     &QPushButton::clicked, this, &GestionInterventions::bandeauValider);
    connect(ui->btnBandeauAnnuler, &QPushButton::clicked, this, &GestionInterventions::bandeauAnnuler);

    // ---- Filtres + recherche (le champ de recherche est limité : 50 caractères)
    connect(ui->comboGravite, SIGNAL(currentIndexChanged(int)), this, SLOT(rafraichir()));
    connect(ui->comboStatut,  SIGNAL(currentIndexChanged(int)), this, SLOT(rafraichir()));
    connect(ui->searchEdit,   SIGNAL(textChanged(QString)),     this, SLOT(rafraichir()));
    ui->searchEdit->setMaxLength(50);

    // ---- Icônes dessinées en code
    ui->btnBandeauOk->setIcon(iconeCoche(Qt::white));
    ui->btnBandeauAnnuler->setIcon(iconeCroix(QColor("#6b7280")));
    ui->btnBandeauOk->setIconSize(QSize(18, 18));
    ui->btnBandeauAnnuler->setIconSize(QSize(16, 16));
    ui->btnBandeauOk->setCursor(Qt::PointingHandCursor);
    ui->btnBandeauAnnuler->setCursor(Qt::PointingHandCursor);

    // ---- Raccourcis clavier
    QShortcut *nouveau = new QShortcut(QKeySequence("Ctrl+N"), this);
    connect(nouveau, &QShortcut::activated, this, [this]() { if (ui->btnAjouter->isEnabled()) ajouter(); });
    QShortcut *f2 = new QShortcut(QKeySequence(Qt::Key_F2), this);
    connect(f2, &QShortcut::activated, this, [this]() { if (ui->btnModifier->isEnabled()) modifier(); });
    QShortcut *suppr = new QShortcut(QKeySequence(Qt::Key_Delete), ui->tableInterventions, nullptr, nullptr,
                                     Qt::WidgetShortcut);
    connect(suppr, &QShortcut::activated, this, [this]() { if (ui->btnSupprimer->isEnabled()) supprimer(); });
    QShortcut *pdf = new QShortcut(QKeySequence("Ctrl+P"), this);
    connect(pdf, &QShortcut::activated, this, [this]() { if (ui->btnExportPdf->isEnabled()) exporterPdf(); });
    QShortcut *stats = new QShortcut(QKeySequence("Ctrl+T"), this);
    connect(stats, &QShortcut::activated, this, [this]() { if (ui->btnStats->isEnabled()) afficherStats(); });
    QShortcut *chercher = new QShortcut(QKeySequence("Ctrl+F"), this);
    connect(chercher, &QShortcut::activated, this, [this]() {
        if (ui->searchEdit->isEnabled()) { ui->searchEdit->setFocus(); ui->searchEdit->selectAll(); }
    });
    // Entrée : enregistre la ligne en cours d'édition ; Échap : annule l'édition / la confirmation / la fiche
    QShortcut *entree1 = new QShortcut(QKeySequence(Qt::Key_Return), this);
    QShortcut *entree2 = new QShortcut(QKeySequence(Qt::Key_Enter), this);
    connect(entree1, &QShortcut::activated, this, [this]() { if (m_mode != ModeListe) enregistrerEdition(); });
    connect(entree2, &QShortcut::activated, this, [this]() { if (m_mode != ModeListe) enregistrerEdition(); });
    QShortcut *echap = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(echap, &QShortcut::activated, this, [this]() { if (m_contexte != CtxAucun) bandeauAnnuler(); });

    chargerZones();
    creerMaquette();
    rafraichir();
}

// Maquette capteur de flamme : bandeau d'état + boutons « Historique capteur » et « Maquette »
void GestionInterventions::creerMaquette()
{
    CapteurFlamme *c = CapteurFlamme::instance();
    m_lblMaquette = new QLabel(this);
    m_lblMaquette->setObjectName("lblMaquette");
    m_lblMaquette->setStyleSheet("#lblMaquette { background:#fff7ed; border:1px solid #fdba74; border-radius:8px;"
                                 " padding:6px 12px; color:#9a3412; font-weight:600; }");
    m_lblMaquette->setText(c ? c->etat() : tr("Maquette : non démarrée"));

    auto *btnHisto = new QPushButton(tr("Historique capteur"), this);
    btnHisto->setCursor(Qt::PointingHandCursor);
    btnHisto->setToolTip(tr("Détections de la maquette, pompages et interventions terminées"));
    auto *btnReglages = new QPushButton(tr("Maquette…"), this);
    btnReglages->setCursor(Qt::PointingHandCursor);
    btnReglages->setToolTip(tr("Port de la carte Arduino et adresse automatique des alertes"));

    auto *ligne = new QHBoxLayout;
    ligne->setSpacing(8);
    ligne->addWidget(m_lblMaquette, 1);
    ligne->addWidget(btnHisto);
    ligne->addWidget(btnReglages);
    ui->actionsLayout->addLayout(ligne);

    connect(btnHisto, &QPushButton::clicked, this, [this]() {
        if (CapteurFlamme::instance()) CapteurFlamme::instance()->afficherHistorique(this);
    });
    connect(btnReglages, &QPushButton::clicked, this, [this]() {
        if (CapteurFlamme::instance()) CapteurFlamme::instance()->afficherReglages(this);
    });
    if (c) {
        connect(c, &CapteurFlamme::etatChange, m_lblMaquette, &QLabel::setText);
        connect(c, &CapteurFlamme::interventionsModifiees, this, &GestionInterventions::rafraichir);
    }
}

GestionInterventions::~GestionInterventions()
{
    delete ui;
}

int GestionInterventions::idCourant() const
{
    const int row = ui->tableInterventions->currentRow();
    if (row < 0 || !ui->tableInterventions->item(row, 0) || !ui->tableInterventions->item(row, 0)->isSelected())
        return -1;
    return ui->tableInterventions->item(row, 0)->data(Qt::UserRole).toInt();
}

// =====================================================================================
//  Zones (clé étrangère ID_ZONE)
// =====================================================================================
void GestionInterventions::chargerZones()
{
    m_zones.clear();
    const QVector<QPair<int, QString> > zones = Intervention::zones();
    for (int i = 0; i < zones.size(); ++i)
        m_zones.insert(zones[i].first, zones[i].second);
    if (zones.isEmpty())
        message(tr("Aucune zone de couverture dans la base : exécutez d'abord sql/interventions.sql. %1")
                    .arg(Intervention::derniereErreur()), EtatErreur);
}

QString GestionInterventions::libelleZone(int idZone) const
{
    if (m_zones.contains(idZone))
        return QString("%1 - %2").arg(idZone).arg(m_zones.value(idZone));
    return QString::number(idZone);
}

// =====================================================================================
//  Bandeau : messages, Enregistrer / Annuler, confirmation de suppression, fiche
// =====================================================================================
// « html » est du HTML (les parties variables doivent être échappées par l'appelant)
void GestionInterventions::bandeau(const QString &html, Etat etat, const QString &boutonOk,
                                   const QString &boutonAnnuler, bool permanent)
{
    const char *v = (etat == EtatErreur) ? "erreur" : (etat == EtatOk) ? "ok"
                  : (etat == EtatEdition) ? "edition" : (etat == EtatDanger) ? "danger" : "info";
    if (ui->bandeau->property("etat").toString() != v) {
        ui->bandeau->setProperty("etat", v);
        repolir(ui->bandeau);
        repolir(ui->lblMessage);
        repolir(ui->btnBandeauOk);
        repolir(ui->btnBandeauAnnuler);
    }
    ui->lblMessage->setText(html);
    ui->btnBandeauOk->setText(boutonOk);
    ui->btnBandeauOk->setVisible(!boutonOk.isEmpty());
    ui->btnBandeauOk->setIcon(etat == EtatDanger ? QIcon() : iconeCoche(Qt::white));
    ui->btnBandeauAnnuler->setText(boutonAnnuler);
    ui->btnBandeauAnnuler->setVisible(!boutonAnnuler.isEmpty());
    ui->bandeau->setVisible(true);
    if (permanent)
        m_timerMessage->stop();
}

// Message temporaire (texte simple). Sans effet pendant une édition ou une confirmation.
void GestionInterventions::message(const QString &texte, Etat etat)
{
    if (m_mode != ModeListe || m_contexte == CtxSuppression)
        return;
    m_contexte = CtxAucun;
    bandeau(texte.toHtmlEscaped(), etat, QString(), QString(), false);
    m_timerMessage->start(8000);
}

void GestionInterventions::masquerBandeau()
{
    m_timerMessage->stop();
    ui->bandeau->setVisible(false);
    if (m_mode == ModeListe)
        m_contexte = CtxAucun;
}

void GestionInterventions::bandeauValider()
{
    if (m_contexte == CtxEdition)
        enregistrerEdition();
    else if (m_contexte == CtxSuppression)
        confirmerSuppression();
}

void GestionInterventions::bandeauAnnuler()
{
    if (m_contexte == CtxEdition) {
        annulerEdition();
    } else {                                   // confirmation de suppression ou fiche : on referme
        masquerBandeau();
        majBoutons();
    }
}

// =====================================================================================
//  Boutons : actifs seulement quand l'action a un sens
// =====================================================================================
void GestionInterventions::majBoutons()
{
    const bool enEdition    = (m_mode != ModeListe);
    const bool confirmation = (m_contexte == CtxSuppression);
    const int  page         = ui->stackedMain->currentIndex();   // 0 liste, 1 statistiques, 2 parcours, 3 affectation, 4 ressources
    const bool liste        = (page == 0);
    const bool libre        = !enEdition && !confirmation;
    const bool selection    = liste && idCourant() >= 0;

    ui->btnAjouter->setEnabled(libre);
    ui->btnModifier->setEnabled(libre && selection);
    ui->btnConsulter->setEnabled(libre && selection);
    ui->btnSupprimer->setEnabled(libre && selection);
    ui->btnAffectation->setEnabled(libre && (selection || page == 3));
    if (m_btnRenfort) m_btnRenfort->setEnabled(libre && selection && page == 0);
    ui->btnParcours->setEnabled(libre);
    if (m_btnBarriere) {
        m_btnBarriere->setEnabled(libre);
        definirPropriete(m_btnBarriere, "actif", page == 5);
    }
    if (m_btnRessources) {
        m_btnRessources->setEnabled(libre);
        definirPropriete(m_btnRessources, "actif", page == 4);
    }
    ui->btnStats->setEnabled(libre);
    ui->btnExportPdf->setEnabled(libre && liste);
    ui->btnRetourListe->setEnabled(libre);
    ui->btnRetourParcours->setEnabled(libre);
    ui->btnRetourAffectation->setEnabled(libre);
    ui->btnValiderAffectation->setEnabled(libre && page == 3);
    if (m_btnChoisirEmployes) m_btnChoisirEmployes->setEnabled(libre && page == 3);

    // filtres, tri et recherche : seulement sur la liste, hors édition
    const bool filtres = libre && liste;
    ui->comboGravite->setEnabled(filtres);
    ui->comboStatut->setEnabled(filtres);
    ui->btnTriId->setEnabled(filtres);
    ui->btnTriDate->setEnabled(filtres);
    ui->searchEdit->setEnabled(filtres);

    ui->tableInterventions->setEnabled(!confirmation);
    definirPropriete(ui->btnStats, "actif", page == 1);
    definirPropriete(ui->btnParcours, "actif", page == 2);
    definirPropriete(ui->btnAffectation, "actif", page == 3);
}

void GestionInterventions::montrerListe()
{
    ui->stackedMain->setCurrentIndex(0);
    majBoutons();
}

// =====================================================================================
//  READ (afficher)
// =====================================================================================
void GestionInterventions::rafraichir()
{
    if (m_mode != ModeListe)
        return;                          // pas de rechargement pendant la saisie d'une ligne

    const QString g = ui->comboGravite->currentIndex() > 0 ? ui->comboGravite->currentText() : QString();
    const QString s = ui->comboStatut->currentIndex() > 0 ? ui->comboStatut->currentText() : QString();
    const int idSelection = idCourant();

    Intervention::cloturerPassees();     // date dépassée => « Terminée »
    m_liste = Intervention::afficher(g, s, ui->searchEdit->text());

    if (m_tri == TriDate) {
        std::stable_sort(m_liste.begin(), m_liste.end(),
                         [this](const Intervention &a, const Intervention &b) {
                             return m_dateCroissante ? a.dateHeure() < b.dateHeure()
                                                     : a.dateHeure() > b.dateHeure();
                         });
    } else {
        std::stable_sort(m_liste.begin(), m_liste.end(),
                         [this](const Intervention &a, const Intervention &b) {
                             return m_idCroissant ? a.getId() < b.getId() : a.getId() > b.getId();
                         });
    }

    // ce qui manque aux interventions EN ATTENTE (cache 15 s : le calcul interroge la base) + renforts demandés
    const QMap<int, QString> renforts = Affectation::renforts();
    const QDateTime maintenant = QDateTime::currentDateTime();
    for (int r = 0; r < m_liste.size(); ++r) {
        const Intervention &it = m_liste[r];
        if (it.getStatut() != "En attente")
            continue;
        const ManqueInfo ancien = m_manques.value(it.getId());
        if (ancien.quand.isValid() && ancien.quand.secsTo(maintenant) < 15)
            continue;
        ManqueInfo mi;
        mi.texte = Affectation::manque(it, &mi.complet);
        mi.quand = maintenant;
        m_manques.insert(it.getId(), mi);
    }
    auto infoStatut = [this, &renforts](const Intervention &it) -> QString {
        if (it.getStatut() != "En attente")
            return QString();
        const ManqueInfo mi = m_manques.value(it.getId());
        QString s = mi.complet ? QString::fromUtf8("  ·  ") + tr("prête à affecter")
                  : !mi.texte.isEmpty() ? QString::fromUtf8("  ·  ") + tr("manque %1").arg(mi.texte) : QString();
        if (renforts.contains(it.getId()))
            s += QString::fromUtf8("  ·  ") + tr("renfort demandé : %1").arg(renforts.value(it.getId()));
        return s;
    };
    QTableWidget *t = ui->tableInterventions;
    t->blockSignals(true);               // la reconstruction du tableau ne doit pas déclencher de slots
    t->setRowCount(0);
    t->setRowCount(m_liste.size());
    int ligneSelection = -1;
    for (int r = 0; r < m_liste.size(); ++r) {
        const Intervention &it = m_liste[r];
        if (it.getId() == idSelection)
            ligneSelection = r;
        QStringList cellules;
        cellules << QString::number(it.getId())
                 << it.getType()
                 << it.getAdresse()
                 << it.getDate().toString("dd/MM/yyyy") + "  " + it.getHeure().toString("HH:mm")
                 << libelleZone(it.getIdZone())
                 << QString::fromUtf8("\xE2\x97\x8F ") + it.getGravite()      // ● Critique
                 << QString::fromUtf8("\xE2\x97\x8F ") + it.getStatut() + infoStatut(it);
        for (int c = 0; c < cellules.size(); ++c) {
            QTableWidgetItem *item = new QTableWidgetItem(cellules[c]);
            item->setData(Qt::UserRole, it.getId());
            item->setTextAlignment(Qt::AlignVCenter | Qt::AlignLeft);
            if (c == 2)
                item->setToolTip(it.getAdresse());
            if (c == 5 || c == 6) {
                item->setForeground(QBrush(c == 5 ? couleurGravite(it.getGravite())
                                                  : couleurStatut(it.getStatut())));
                QFont f = item->font();
                f.setBold(true);
                item->setFont(f);
            }
            t->setItem(r, c, item);
        }
    }
    if (ligneSelection >= 0)
        t->selectRow(ligneSelection);    // la ligne choisie reste surlignée
    t->blockSignals(false);

    ui->lblCompte->setText(m_liste.isEmpty() ? tr("Aucune intervention")
                           : m_liste.size() == 1 ? tr("1 intervention")
                           : tr("%1 interventions").arg(m_liste.size()));
    mettreAJourCartes();
    mettreAJourBoutonsTri();
    if (m_contexte == CtxDetail) {       // la fiche ouverte doit refléter la liste
        if (idCourant() >= 0) consulter(); else masquerBandeau();
    }
    majBoutons();
}

// Les cartes (et les statistiques) comptent TOUTES les interventions (sans filtre)
void GestionInterventions::mettreAJourCartes()
{
    int enCours = 0, enAttente = 0, terminee = 0;
    const QVector<Intervention> toutes = Intervention::afficher();
    for (int i = 0; i < toutes.size(); ++i) {
        const QString &s = toutes[i].getStatut();
        if (s == "En cours") ++enCours;
        else if (s == "En attente") ++enAttente;
        else if (s == "Terminée") ++terminee;
    }
    ui->lblTotal->setText(QString::number(toutes.size()));
    ui->lblEnCours->setText(QString::number(enCours));
    ui->lblEnAttente->setText(QString::number(enAttente));
    ui->lblTerminee->setText(QString::number(terminee));

    // une intervention vient de se terminer (ou d'être supprimée) : ses ressources sont libres
    QSet<int> actives;
    for (int i = 0; i < toutes.size(); ++i)
        if (toutes[i].getStatut() != "Terminée")
            actives.insert(toutes[i].getId());
    QSet<int> parties = m_activesPrecedentes;
    parties.subtract(actives);
    const bool liberation = m_activesInit && !parties.isEmpty();
    m_activesPrecedentes = actives;
    m_activesInit = true;
    if (liberation)
        QTimer::singleShot(0, this, &GestionInterventions::alerteLiberation);

    if (ui->stackedMain->currentIndex() == 1)
        mettreAJourStats(toutes);
    else if (ui->stackedMain->currentIndex() == 2)
        mettreAJourParcours();
    else if (ui->stackedMain->currentIndex() == 4)
        remplirRessources();
}

void GestionInterventions::mettreAJourBoutonsTri()
{
    const bool parId = (m_tri == TriId);
    ui->btnTriId->setText(parId ? (m_idCroissant ? QString::fromUtf8("ID  \xE2\x96\xB2")      // ▲
                                                  : QString::fromUtf8("ID  \xE2\x96\xBC"))     // ▼
                                : QString("ID"));
    ui->btnTriDate->setText(parId ? QString("Date")
                                  : (m_dateCroissante ? QString::fromUtf8("Date  \xE2\x96\xB2")     // ▲ plus ancien d'abord
                                                      : QString::fromUtf8("Date  \xE2\x96\xBC")));  // ▼ plus récent d'abord
    definirPropriete(ui->btnTriId, "actif", parId);
    definirPropriete(ui->btnTriDate, "actif", !parId);
}

// =====================================================================================
//  Édition DIRECTEMENT dans le tableau (ajout = ligne vide en haut, modification = ligne choisie)
// =====================================================================================
QWidget *GestionInterventions::envelopper(QWidget *a, QWidget *b)
{
    QFrame *cellule = new QFrame;
    cellule->setObjectName("celluleEdition");
    QHBoxLayout *l = new QHBoxLayout(cellule);
    l->setContentsMargins(6, 5, 6, 5);
    l->setSpacing(6);
    l->addWidget(a);
    if (b)
        l->addWidget(b);
    return cellule;
}

void GestionInterventions::demarrerEdition(Mode mode, const Intervention &modele)
{
    montrerListe();
    masquerBandeau();                                  // ferme la fiche ou le message éventuel
    chargerZones();                                    // zones à jour pour la liste déroulante
    Intervention::rechargerLocalites();                // villes -> zones à jour
    if (m_zones.isEmpty())
        return;

    QTableWidget *t = ui->tableInterventions;
    t->blockSignals(true);
    int ligne;
    if (mode == ModeAjout) {
        t->clearSelection();
        t->insertRow(0);                               // ligne vide EN HAUT du tableau
        for (int c = 0; c < t->columnCount(); ++c)
            t->setItem(0, c, new QTableWidgetItem);
        t->item(0, 0)->setData(Qt::UserRole, -1);
        t->item(0, 0)->setText(tr("Nouveau"));
        QFont f = t->item(0, 0)->font();
        f.setItalic(true);
        t->item(0, 0)->setFont(f);
        ligne = 0;
    } else {
        ligne = t->currentRow();
    }
    t->item(ligne, 0)->setBackground(QBrush(QColor("#fff7e0")));
    for (int c = 1; c < t->columnCount(); ++c)         // le texte est remplacé par les champs de saisie
        if (t->item(ligne, c))
            t->item(ligne, c)->setText(QString());
    t->blockSignals(false);

    // ---- champs de saisie
    LigneEdition &e = m_ed;
    e.type = new QComboBox;
    e.type->addItems(listeTypes());
    if (!modele.getType().isEmpty() && e.type->findText(modele.getType()) < 0)
        e.type->addItem(modele.getType());             // ancienne valeur déjà en base

    e.adresse = new QLineEdit;
    e.adresse->setMaxLength(100);
    e.adresse->setPlaceholderText(tr("Ex : 12 Rue de la Liberté, Sousse"));
    e.adresse->setProperty("infoBulle", tr("Format : [numéro] type de voie + nom, ville (ex. 12 Rue de la Liberté, Sousse). La ville choisit la zone automatiquement."));
    e.adresse->setToolTip(e.adresse->property("infoBulle").toString());
    // lettres, chiffres, espace , . ' - / seulement (le reste est refusé dès la frappe)
    e.adresse->setValidator(new QRegularExpressionValidator(
        QRegularExpression("[\\p{L}0-9 ,.'\\x{2019}/-]*"), e.adresse));

    e.date = new QDateEdit;
    e.date->setDisplayFormat("dd/MM/yyyy");
    e.date->setCalendarPopup(true);
    e.date->setMinimumDate(Intervention::dateMinimale());   // futur autorisé, pas avant 2026

    e.heure = new QTimeEdit;
    e.heure->setDisplayFormat("HH:mm");
    e.heure->setButtonSymbols(QAbstractSpinBox::NoButtons);

    e.zone = new QComboBox;
    for (QMap<int, QString>::const_iterator it = m_zones.constBegin(); it != m_zones.constEnd(); ++it)
        e.zone->addItem(libelleZone(it.key()), it.key());
    if (mode == ModeModif && e.zone->findData(modele.getIdZone()) < 0)
        e.zone->addItem(libelleZone(modele.getIdZone()), modele.getIdZone());   // zone disparue

    e.gravite = new QComboBox;
    e.gravite->addItems(listeGravites());
    e.gravite->setEnabled(false);                       // jamais choisie : calculée par la formule
    e.statut = new QComboBox;
    e.statut->addItems(listeStatuts());

    // ---- valeurs initiales
    if (mode == ModeAjout) {
        e.date->setDate(QDate::currentDate());
        e.heure->setTime(heureSansSecondes(QTime::currentTime()));
        e.zone->setCurrentIndex(-1);
        e.gravite->setCurrentIndex(0);
        e.statut->setCurrentText("En attente");
    } else {
        e.type->setCurrentIndex(qMax(0, e.type->findText(modele.getType())));
        e.adresse->setText(modele.getAdresse());
        e.date->setDate(modele.getDate());
        e.heure->setTime(modele.getHeure());
        e.zone->setCurrentIndex(qMax(0, e.zone->findData(modele.getIdZone())));
        e.gravite->setCurrentIndex(qMax(0, e.gravite->findText(modele.getGravite())));
        e.statut->setCurrentIndex(qMax(0, e.statut->findText(modele.getStatut())));
    }

    t->setCellWidget(ligne, 1, envelopper(e.type));
    t->setCellWidget(ligne, 2, envelopper(e.adresse));
    t->setCellWidget(ligne, 3, envelopper(e.date, e.heure));
    t->setCellWidget(ligne, 4, envelopper(e.zone));
    t->setCellWidget(ligne, 5, envelopper(e.gravite));
    t->setCellWidget(ligne, 6, envelopper(e.statut));
    QWidget::setTabOrder(e.type, e.adresse);
    QWidget::setTabOrder(e.adresse, e.date);
    QWidget::setTabOrder(e.date, e.heure);
    QWidget::setTabOrder(e.heure, e.zone);
    QWidget::setTabOrder(e.zone, e.gravite);
    QWidget::setTabOrder(e.gravite, e.statut);

    // ---- contrôle de saisie EN DIRECT (on capture les pointeurs : sûrs si la ligne est détruite)
    connect(e.type, &QComboBox::currentTextChanged, this, [this]() {
        if (m_mode == ModeListe) return;
        majGraviteCalculee();
        m_touches |= ChType; verifierEdition();
    });
    connect(e.adresse, &QLineEdit::textChanged, this, [this]() {
        if (m_mode == ModeListe) return;
        majZoneDepuisAdresse();                        // la ville de l'adresse fixe la zone
        m_touches |= ChAdresse; verifierEdition();
    });
    QLineEdit *champAdresse = e.adresse;
    connect(champAdresse, &QLineEdit::editingFinished, this, [this, champAdresse]() {
        if (m_mode == ModeListe) return;
        const QString propre = champAdresse->text().simplified();      // espaces en double supprimés
        if (propre != champAdresse->text())
            champAdresse->setText(propre);
    });
    connect(e.date, &QDateEdit::dateChanged, this, [this]() {
        if (m_mode == ModeListe) return;
        m_touches |= ChDate; verifierEdition();
    });
    connect(e.heure, &QTimeEdit::timeChanged, this, [this]() {
        if (m_mode == ModeListe) return;
        m_touches |= ChDate; verifierEdition();
    });
    connect(e.zone, &QComboBox::currentTextChanged, this, [this]() {
        if (m_mode == ModeListe) return;
        majGraviteCalculee();
        m_touches |= ChZone; verifierEdition();
    });
    connect(e.gravite, &QComboBox::currentTextChanged, this, [this]() { verifierEdition(); });
    connect(e.statut,  &QComboBox::currentTextChanged, this, [this]() { verifierEdition(); });

    // ---- gravité calculée à l'ouverture de la ligne
    m_risques = Intervention::risquesZones();
    majZoneDepuisAdresse();                            // verrouille la zone si la ville de l'adresse est reconnue
    majGraviteCalculee();

    // ---- état
    m_mode = mode;
    m_contexte = CtxEdition;
    m_idEdition = (mode == ModeModif) ? modele.getId() : -1;
    m_ligneEdition = ligne;
    m_touches = 0;
    t->setSelectionMode(QAbstractItemView::NoSelection);   // une seule ligne à la fois : celle qu'on édite
    t->scrollToItem(t->item(ligne, 0));
    verifierEdition();
    majBoutons();
    e.adresse->setFocus();
    e.adresse->deselect();
}

// Referme la ligne éditable (sans enregistrer) et recharge le tableau
void GestionInterventions::terminerEdition()
{
    QTableWidget *t = ui->tableInterventions;
    const int ligne = m_ligneEdition;
    const int idSelection = (m_mode == ModeModif) ? m_idEdition : -1;

    m_ed = LigneEdition();
    m_mode = ModeListe;                       // les lambdas des champs deviennent inactives
    m_contexte = CtxAucun;
    m_idEdition = -1;
    m_ligneEdition = -1;
    m_touches = 0;

    if (ligne >= 0)
        for (int c = 0; c < t->columnCount(); ++c)
            t->removeCellWidget(ligne, c);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    masquerBandeau();
    if (idSelection >= 0) {                   // la ligne modifiée reste sélectionnée après le rechargement
        for (int r = 0; r < t->rowCount(); ++r)
            if (t->item(r, 0) && t->item(r, 0)->data(Qt::UserRole).toInt() == idSelection) {
                t->blockSignals(true);
                t->selectRow(r);
                t->blockSignals(false);
                break;
            }
    }
    rafraichir();
}

void GestionInterventions::definirErreur(QWidget *champ, const QString &erreur, bool afficher)
{
    definirPropriete(champ, "erreur", afficher);
    const QString info = champ->property("infoBulle").toString();
    champ->setToolTip(afficher ? erreur : info);
}

// Relation Adresse -> Zone : « 12 Rue X, Sousse » sélectionne la zone Sousse dans la liste.
void GestionInterventions::majZoneDepuisAdresse()
{
    if (!m_ed.adresse || !m_ed.zone)
        return;
    const QVector<int> possibles = Intervention::zonesDepuisAdresse(m_ed.adresse->text());
    m_ed.zone->setEnabled(possibles.isEmpty());        // ville reconnue : zone automatique (grisée) ; sinon choix manuel
    if (possibles.isEmpty())
        return;
    const int actuel = m_ed.zone->currentData().toInt();
    const int idx = m_ed.zone->findData(possibles.contains(actuel) ? actuel : possibles.first());
    if (idx < 0 || idx == m_ed.zone->currentIndex())
        return;
    {
        const QSignalBlocker blocage(m_ed.zone);
        m_ed.zone->setCurrentIndex(idx);
    }
    majGraviteCalculee();                              // le risque de la zone change la gravité
}

// Gravité = f(type, zone) : points du type + risque de la zone.
// Le champ Gravité est verrouillé : il affiche seulement le résultat du calcul.
void GestionInterventions::majGraviteCalculee()
{
    if (!m_ed.type || !m_ed.gravite || !m_ed.zone || !m_ed.heure)
        return;
    const int idZone = m_ed.zone->currentIndex() >= 0 ? m_ed.zone->currentData().toInt() : 0;
    const QString risque = m_risques.value(idZone);
    const QString type = m_ed.type->currentText();
    const QString g = Intervention::graviteDepuisScore(Intervention::scoreGravite(type, risque));
    m_detailGravite = Intervention::detailGravite(type, risque);
    {
        const QSignalBlocker blocage(m_ed.gravite);
        m_ed.gravite->setCurrentIndex(qMax(0, m_ed.gravite->findText(g)));
    }
    m_ed.gravite->setToolTip(tr("Gravité calculée automatiquement : ") + m_detailGravite);
}

// Renvoie true si la ligne est valide. strict = true (clic sur Enregistrer) : une adresse
// vide est aussi signalée en rouge (sinon on attend que l'utilisateur ait commencé à écrire).
bool GestionInterventions::verifierEdition(bool strict)
{
    if (m_mode == ModeListe || !m_ed.type)
        return false;
    LigneEdition &e = m_ed;

    const QString eT = Intervention::erreurType(e.type->currentText());
    const QString eA = Intervention::erreurAdresse(e.adresse->text());
    const QDate date = e.date->date();
    const QTime heure = heureSansSecondes(e.heure->time());
    const QString eD = Intervention::erreurDateHeure(date, heure);
    QString eZ = (e.zone->currentIndex() < 0) ? tr("Ville non reconnue : écrivez-la dans l'adresse (ex. 15 Rue X, Ariana) ou choisissez la zone.") : QString();
    const QVector<int> zAdr = Intervention::zonesDepuisAdresse(e.adresse->text());
    if (eZ.isEmpty() && !zAdr.isEmpty() && !zAdr.contains(e.zone->currentData().toInt())) {
        QStringList noms;
        for (int i = 0; i < zAdr.size(); ++i)
            noms << m_zones.value(zAdr[i]);
        eZ = (zAdr.size() == 1) ? tr("L'adresse est située dans la zone « %1 ».").arg(noms.first())
                                : tr("Cette ville existe dans plusieurs zones : %1.").arg(noms.join(", "));
    }

    // Date passée => statut forcé à « Terminée » (et verrouillé)
    const bool passee = Intervention::estPassee(date);
    if (passee && e.statut->currentText() != "Terminée") {
        const QSignalBlocker blocage(e.statut);
        e.statut->setCurrentText("Terminée");
    }
    // Date future => statut forcé à « En cours » (et verrouillé)
    const bool future = Intervention::estFuture(date);
    if (future && e.statut->currentText() != "En cours") {
        const QSignalBlocker blocage(e.statut);
        e.statut->setCurrentText("En cours");
    }
    // Ajout d'une intervention du jour : « En attente » tant qu'aucune affectation n'est validée
    const bool nouvelleDuJour = (m_mode == ModeAjout) && !passee && !future;
    if (nouvelleDuJour && e.statut->currentText() != "En attente") {
        const QSignalBlocker blocage(e.statut);
        e.statut->setCurrentText("En attente");
    }
    e.statut->setEnabled(!passee && !future && !nouvelleDuJour);

    const bool vT = !eT.isEmpty();
    const bool vA = !eA.isEmpty() && (strict || (m_touches & ChAdresse));
    const bool vD = !eD.isEmpty();
    const bool vZ = !eZ.isEmpty() && (strict || (m_touches & ChAdresse));
    definirErreur(e.type, eT, vT);
    definirErreur(e.adresse, eA, vA);
    definirErreur(e.date, eD, vD);
    definirErreur(e.heure, eD, vD);
    definirErreur(e.zone, eZ, vZ);

    const QString titre = (m_mode == ModeAjout)
            ? tr("Nouvelle intervention")
            : tr("Modification de l'intervention n° %1").arg(m_idEdition);

    QStringList lignes;
    if (vT) lignes << "<b>" + tr("Type") + " :</b> " + eT.toHtmlEscaped();
    if (vA) lignes << "<b>" + tr("Adresse") + " :</b> " + eA.toHtmlEscaped();
    if (vD) lignes << "<b>" + tr("Date et heure") + " :</b> " + eD.toHtmlEscaped();
    if (vZ) lignes << "<b>" + tr("Zone") + " :</b> " + eZ.toHtmlEscaped();

    if (lignes.isEmpty()) {
        QString aide = tr("Saisissez directement dans la ligne du tableau — <b>Entrée</b> pour enregistrer, "
                          "<b>Échap</b> pour annuler.");
        aide += "<br>" + tr("Gravité calculée automatiquement : ") + m_detailGravite.toHtmlEscaped();
        if (passee)
            aide += "<br>" + tr("Date passée : le statut est automatiquement « Terminée ».");
        if (future)
            aide += "<br>" + tr("Date future : le statut est automatiquement « En cours ».");
        if (nouvelleDuJour)
            aide += "<br>" + tr("Statut « En attente » : il passe à « En cours » quand l'affectation est validée.");
        bandeau("<b>" + titre.toHtmlEscaped() + "</b><br>" + aide, EtatEdition,
                tr("Enregistrer"), tr("Annuler"), true);
    } else {
        bandeau("<b>" + titre.toHtmlEscaped() + "</b> — " + tr("corrigez les champs en rouge :") + "<br>"
                + lignes.join("<br>"), EtatErreur, tr("Enregistrer"), tr("Annuler"), true);
    }
    return eT.isEmpty() && eA.isEmpty() && eD.isEmpty() && eZ.isEmpty();
}

Intervention GestionInterventions::depuisEdition() const
{
    Intervention it;
    it.setId(m_mode == ModeModif ? m_idEdition : 0);
    it.setType(m_ed.type->currentText().simplified());
    it.setAdresse(m_ed.adresse->text().simplified());
    it.setDate(m_ed.date->date());
    it.setHeure(heureSansSecondes(m_ed.heure->time()));
    it.setIdZone(m_ed.zone->currentIndex() >= 0 ? m_ed.zone->currentData().toInt() : 0);
    it.setGravite(m_ed.gravite->currentText());
    it.setStatut(m_ed.statut->currentText());
    return it;
}

// =====================================================================================
//  CREATE / UPDATE : enregistrement de la ligne éditée
// =====================================================================================
void GestionInterventions::ajouter()
{
    if (m_mode != ModeListe || m_contexte == CtxSuppression)
        return;
    demarrerEdition(ModeAjout, Intervention());
}

void GestionInterventions::modifier()
{
    if (m_mode != ModeListe || m_contexte == CtxSuppression)
        return;
    montrerListe();
    const int id = idCourant();
    if (id < 0) {
        message(tr("Sélectionnez d'abord une intervention dans le tableau."), EtatErreur);
        return;
    }
    for (int i = 0; i < m_liste.size(); ++i) {
        if (m_liste[i].getId() == id) {
            demarrerEdition(ModeModif, m_liste[i]);
            return;
        }
    }
}

void GestionInterventions::enregistrerEdition()
{
    if (m_mode == ModeListe || !m_ed.type)
        return;

    // 1) contrôle de saisie complet (les champs invalides passent en rouge)
    if (!verifierEdition(true)) {
        if (!Intervention::erreurAdresse(m_ed.adresse->text()).isEmpty())
            m_ed.adresse->setFocus();
        else if (!Intervention::erreurDateHeure(m_ed.date->date(), m_ed.heure->time()).isEmpty())
            m_ed.date->setFocus();
        return;
    }
    Intervention it = depuisEdition();

    // 2) pas de doublon (même type, adresse, date et heure)
    const int doublon = it.idDoublon();
    if (doublon > 0) {
        definirPropriete(m_ed.adresse, "erreur", true);
        bandeau("<b>" + tr("Doublon :") + "</b> " +
                tr("l'intervention n° %1 a déjà le même type, la même adresse, la même date et la même heure. "
                   "Modifiez l'un de ces champs.").arg(doublon),
                EtatErreur, tr("Enregistrer"), tr("Annuler"), true);
        m_ed.adresse->setFocus();
        return;
    }

    // 3) enregistrement
    const bool ajout = (m_mode == ModeAjout);
    const int idModifie = m_idEdition;
    if (!(ajout ? it.ajouter() : it.modifier())) {
        bandeau("<b>" + (ajout ? tr("Ajout impossible :") : tr("Modification impossible :")) + "</b> "
                + Intervention::derniereErreur().toHtmlEscaped().replace("\n", "<br>"),
                EtatErreur, tr("Enregistrer"), tr("Annuler"), true);
        return;
    }

    terminerEdition();
    if (ajout) {                              // retrouve la nouvelle ligne pour la mettre en évidence
        int idNouveau = 0;
        for (int i = 0; i < m_liste.size(); ++i) {
            const Intervention &x = m_liste[i];
            if (x.getType().compare(it.getType(), Qt::CaseInsensitive) == 0
                    && x.getAdresse().compare(it.getAdresse(), Qt::CaseInsensitive) == 0
                    && x.getDate() == it.getDate() && x.getHeure() == it.getHeure()
                    && x.getId() > idNouveau)
                idNouveau = x.getId();
        }
        QTableWidget *t = ui->tableInterventions;
        for (int r = 0; idNouveau > 0 && r < t->rowCount(); ++r) {
            if (t->item(r, 0)->data(Qt::UserRole).toInt() == idNouveau) {
                t->selectRow(r);
                t->scrollToItem(t->item(r, 0));
                break;
            }
        }
        message(idNouveau > 0
                    ? tr("Intervention n° %1 ajoutée avec succès.").arg(idNouveau)
                    : tr("Intervention ajoutée (elle n'apparaît pas dans la liste à cause des filtres actifs)."),
                EtatOk);
    } else {
        ui->tableInterventions->scrollToItem(ui->tableInterventions->currentItem());
        message(tr("Intervention n° %1 modifiée avec succès.").arg(idModifie), EtatOk);
    }
}

void GestionInterventions::annulerEdition()
{
    if (m_mode == ModeListe)
        return;
    terminerEdition();
    message(tr("Saisie annulée : rien n'a été enregistré."));
}

// =====================================================================================
//  DELETE : confirmation dans le bandeau (aucune fenêtre supplémentaire)
// =====================================================================================
void GestionInterventions::supprimer()
{
    if (m_mode != ModeListe || m_contexte == CtxSuppression)
        return;
    montrerListe();
    const int id = idCourant();
    if (id < 0) {
        message(tr("Sélectionnez d'abord une intervention dans le tableau."), EtatErreur);
        return;
    }
    QString resume;
    for (int i = 0; i < m_liste.size(); ++i)
        if (m_liste[i].getId() == id)
            resume = QString("%1 – %2").arg(m_liste[i].getType(), m_liste[i].getAdresse()).toHtmlEscaped();
    m_contexte = CtxSuppression;
    bandeau(tr("Supprimer définitivement l'intervention n° <b>%1</b> (%2) ? Cette action est irréversible.")
                .arg(id).arg(resume),
            EtatDanger, tr("Oui, supprimer"), tr("Annuler"), true);
    majBoutons();
}

void GestionInterventions::confirmerSuppression()
{
    const int id = idCourant();            // le tableau est verrouillé pendant la confirmation
    masquerBandeau();
    m_contexte = CtxAucun;
    if (id < 0) {
        majBoutons();
        return;
    }
    if (Intervention::supprimer(id)) {
        rafraichir();
        message(tr("Intervention n° %1 supprimée.").arg(id), EtatOk);
    } else {
        const QString err = Intervention::derniereErreur();
        rafraichir();
        if (err.contains("02292"))
            message(tr("Suppression impossible : cette intervention est liée à des employés, véhicules ou "
                       "équipements (tables PARTICIPER_UTILISER / NECESSITER). Supprimez d'abord ces liens, "
                       "ou ajoutez ON DELETE CASCADE dans ces tables."), EtatErreur);
        else
            message(tr("Suppression impossible : %1").arg(err), EtatErreur);
    }
}

// =====================================================================================
//  Consulter : fiche en lecture seule dans le bandeau
// =====================================================================================
void GestionInterventions::consulter()
{
    if (m_mode != ModeListe || m_contexte == CtxSuppression)
        return;
    montrerListe();
    const int id = idCourant();
    if (id < 0) {
        message(tr("Sélectionnez d'abord une intervention dans le tableau."), EtatErreur);
        return;
    }
    for (int i = 0; i < m_liste.size(); ++i) {
        const Intervention &it = m_liste[i];
        if (it.getId() != id)
            continue;
        const QVector<int> aff = Affectation::compter(id);
        const QString resumeAffectation = (aff[0] + aff[2] == 0)
            ? tr("aucune (bouton « Affectation automatique »)")
            : tr("%1 véhicule(s), %2 employé(s), %3 équipement(s)").arg(aff[1]).arg(aff[0]).arg(aff[2]);
        const QString html =
            "<b>" + tr("Intervention n° %1").arg(id) + "</b>  ·  " + tr("Type") + " : <b>" + it.getType().toHtmlEscaped()
            + "</b>  ·  " + tr("Adresse") + " : <b>" + it.getAdresse().toHtmlEscaped() + "</b><br>"
            + tr("Date") + " : <b>" + it.getDate().toString("dd/MM/yyyy") + " " + tr("à") + " "
            + it.getHeure().toString("HH:mm") + "</b>  ·  " + tr("Zone") + " : <b>"
            + libelleZone(it.getIdZone()).toHtmlEscaped() + "</b>  ·  " + tr("Gravité") + " : <b style='color:"
            + couleurGravite(it.getGravite()).name() + ";'>" + it.getGravite().toHtmlEscaped() + "</b>  ·  "
            + tr("Statut") + " : <b style='color:" + couleurStatut(it.getStatut()).name() + ";'>"
            + it.getStatut().toHtmlEscaped() + "</b><br>" + tr("Affectation") + " : <b>" + resumeAffectation + "</b>";
        m_contexte = CtxDetail;
        bandeau(html, EtatInfo, QString(), tr("Fermer"), true);
        ui->btnBandeauAnnuler->setIcon(iconeCroix(QColor("#6b7280")));
        return;
    }
}

// ------------------------------------------------------------ Export PDF
// Rapport A4 : bandeau (logo + nom de l'application), cartes de synthèse, graphiques,
// tableau détaillé et pied de page numéroté. Il reflète la liste affichée (filtres + tri).
void GestionInterventions::exporterPdf()
{
    if (m_liste.isEmpty()) {
        QMessageBox::information(this, tr("Exporter PDF"), tr("Aucune intervention à exporter."));
        return;
    }
    const QString chemin = QFileDialog::getSaveFileName(
        this, tr("Exporter en PDF"),
        "interventions_" + QDate::currentDate().toString("yyyyMMdd") + ".pdf", "PDF (*.pdf)");
    if (chemin.isEmpty())
        return;

    QPdfWriter writer(chemin);
    writer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(0, 0, 0, 0)));
    writer.setResolution(96);                    // 1 px = 1/96 pouce : tailles du HTML = tailles à l'écran
    writer.setTitle(tr("Rapport des interventions - FireStation Manager"));
    writer.setCreator("FireStation Manager");

    const int W = writer.width(), H = writer.height();
    const int mx = 42, mh = 36, mb = 54;         // marges (px) : côtés, haut, bas
    const int pageW = W - 2 * mx, pageH = H - mh - mb;

    // ---- chiffres et graphiques (calculés sur la liste exportée)
    int enCours = 0, enAttente = 0, terminee = 0;
    for (int i = 0; i < m_liste.size(); ++i) {
        const QString &s = m_liste[i].getStatut();
        if (s == "En cours") ++enCours; else if (s == "En attente") ++enAttente; else if (s == "Terminée") ++terminee;
    }

    QTextDocument doc;
    doc.documentLayout()->setPaintDevice(&writer);
    doc.setDefaultFont(QFont("Segoe UI", 9));
    doc.setDocumentMargin(0);
    doc.setPageSize(QSizeF(pageW, pageH));

    doc.addResource(QTextDocument::ImageResource, QUrl("logo"), QImage(":/images/logo.png"));
    doc.addResource(QTextDocument::ImageResource, QUrl("g_statut"),
                    Graphiques::versImage(GraphiqueWidget::Camembert, QSize(340, 225),
                                          tr("Répartition par statut"), donneesStatut(m_liste)));
    doc.addResource(QTextDocument::ImageResource, QUrl("g_gravite"),
                    Graphiques::versImage(GraphiqueWidget::Histogramme, QSize(340, 225),
                                          tr("Répartition par gravité"), donneesGravite(m_liste)));
    doc.addResource(QTextDocument::ImageResource, QUrl("g_type"),
                    Graphiques::versImage(GraphiqueWidget::Histogramme, QSize(700, 230),
                                          tr("Interventions par type"), donneesType(m_liste)));

    // ---- filtres actifs (rappelés sous le titre)
    QStringList filtres;
    if (ui->comboGravite->currentIndex() > 0) filtres << tr("Gravité : %1").arg(ui->comboGravite->currentText());
    if (ui->comboStatut->currentIndex() > 0)  filtres << tr("Statut : %1").arg(ui->comboStatut->currentText());
    if (!ui->searchEdit->text().trimmed().isEmpty())
        filtres << tr("Recherche : « %1 »").arg(ui->searchEdit->text().trimmed().toHtmlEscaped());
    const QString lignesFiltre = filtres.isEmpty() ? tr("Toutes les interventions")
                                                   : tr("Filtres : ") + filtres.join(" · ");

    // ---- HTML
    QString html;
    html += "<table width='100%' cellspacing='0' cellpadding='12' bgcolor='#1f2d3d'><tr>"
            "<td width='78' valign='middle'><img src='logo' width='64' height='64'></td>"
            "<td valign='middle'><span style='font-size:21pt; font-weight:bold; color:#ffffff;'>FireStation Manager</span><br>"
            "<span style='font-size:10pt; color:#fca5a5;'>Module Gestion des Interventions</span></td>"
            "<td align='right' valign='middle'><span style='font-size:9pt; color:#e5e7eb;'>Rapport généré le<br>"
            + QDateTime::currentDateTime().toString("dd/MM/yyyy 'à' HH:mm") + "</span></td></tr></table>"
            "<table width='100%' cellspacing='0' cellpadding='0' bgcolor='#b91c1c'><tr><td style='font-size:3pt;'>&nbsp;</td></tr></table>";

    html += "<p style='margin-top:14px; margin-bottom:2px; font-size:16pt; font-weight:bold; color:#1f2937;'>Rapport des interventions</p>";
    html += "<p style='margin-top:0px; font-size:9pt; color:#6b7280;'>" + lignesFiltre + "</p>";

    // cartes de synthèse
    auto carte = [](const QString &couleurFond, const QString &couleurTexte, const QString &titre, int valeur) {
        return QString("<td width='25%' bgcolor='%1' align='center'>"
                       "<span style='font-size:20pt; font-weight:bold; color:%2;'>%3</span><br>"
                       "<span style='font-size:9pt; font-weight:bold; color:%2;'>%4</span></td>")
            .arg(couleurFond, couleurTexte).arg(valeur).arg(titre);
    };
    html += "<table width='100%' cellspacing='8' cellpadding='8'><tr>"
            + carte("#e5e7eb", "#1f2937", "Total", m_liste.size())
            + carte("#fef3c7", "#b45309", "En cours", enCours)
            + carte("#fee2e2", "#b91c1c", "En attente", enAttente)
            + carte("#dcfce7", "#15803d", "Terminée", terminee)
            + "</tr></table>";

    // graphiques
    html += "<p style='margin-top:10px; margin-bottom:4px; font-size:12pt; font-weight:bold; color:#1f2937;'>Statistiques</p>";
    html += "<table width='100%' cellspacing='0' cellpadding='0'><tr>"
            "<td><img src='g_statut' width='340' height='225'></td>"
            "<td><img src='g_gravite' width='340' height='225'></td></tr></table>";
    html += "<img src='g_type' width='700' height='230'>";

    // tableau détaillé (l'en-tête est répété sur chaque page)
    html += "<p style='margin-top:12px; margin-bottom:4px; font-size:12pt; font-weight:bold; color:#1f2937;'>Liste détaillée</p>";
    html += "<table width='100%' cellspacing='0' cellpadding='6'>"
            "<thead><tr bgcolor='#1f2d3d'>"
            "<th width='6%' align='left'><font color='white'>ID</font></th>"
            "<th width='17%' align='left'><font color='white'>Type</font></th>"
            "<th width='30%' align='left'><font color='white'>Adresse</font></th>"
            "<th width='17%' align='left'><font color='white'>Date et heure</font></th>"
            "<th width='7%' align='left'><font color='white'>Zone</font></th>"
            "<th width='11%' align='left'><font color='white'>Gravité</font></th>"
            "<th width='12%' align='left'><font color='white'>Statut</font></th>"
            "</tr></thead>";
    for (int i = 0; i < m_liste.size(); ++i) {
        const Intervention &it = m_liste[i];
        const QString fond = (i % 2 == 0) ? "#ffffff" : "#f3f4f6";
        html += QString("<tr bgcolor='%1'><td>%2</td><td>%3</td><td>%4</td><td>%5</td><td>%6</td>"
                        "<td><b><font color='%7'>%8</font></b></td><td><b><font color='%9'>%10</font></b></td></tr>")
                    .arg(fond)
                    .arg(it.getId())
                    .arg(it.getType().toHtmlEscaped(), it.getAdresse().toHtmlEscaped(),
                         it.getDate().toString("dd/MM/yyyy") + " " + it.getHeure().toString("HH:mm"))
                    .arg(it.getIdZone())
                    .arg(couleurGravite(it.getGravite()).name(), it.getGravite().toHtmlEscaped(),
                         couleurStatut(it.getStatut()).name(), it.getStatut().toHtmlEscaped());
    }
    html += "</table>";
    doc.setHtml(html);

    // ---- écriture page par page + pied de page
    QPainter painter(&writer);
    if (!painter.isActive()) {
        QMessageBox::critical(this, tr("Exporter PDF"),
                              tr("Impossible d'écrire le fichier (est-il ouvert dans un autre programme ?)."));
        return;
    }
    const int pages = qMax(1, doc.pageCount());
    for (int p = 0; p < pages; ++p) {
        if (p > 0)
            writer.newPage();
        painter.save();
        painter.translate(mx, mh - p * pageH);
        doc.drawContents(&painter, QRectF(0, p * pageH, pageW, pageH));
        painter.restore();

        painter.save();
        painter.setPen(QPen(QColor("#d1d5db"), 1));
        painter.drawLine(mx, H - mb + 12, W - mx, H - mb + 12);
        painter.setPen(QColor("#6b7280"));
        painter.setFont(QFont("Segoe UI", 8));
        painter.drawText(QRect(mx, H - mb + 16, pageW, 20), Qt::AlignLeft | Qt::AlignVCenter,
                         "FireStation Manager - Gestion des interventions");
        painter.drawText(QRect(mx, H - mb + 16, pageW, 20), Qt::AlignRight | Qt::AlignVCenter,
                         tr("Page %1 / %2").arg(p + 1).arg(pages));
        painter.restore();
    }
    painter.end();

    if (QMessageBox::question(this, tr("Exporter PDF"),
                              tr("Fichier enregistré :\n%1\n\nOuvrir le fichier ?").arg(chemin))
            == QMessageBox::Yes)
        QDesktopServices::openUrl(QUrl::fromLocalFile(chemin));
}

// ------------------------------------------------------------ Tris
void GestionInterventions::trierParDate()
{
    // 1er clic : du plus récent au plus ancien, clic suivant : du plus ancien au plus récent, etc.
    m_dateCroissante = (m_tri == TriDate) ? !m_dateCroissante : false;
    m_tri = TriDate;
    rafraichir();
}

void GestionInterventions::trierParId()
{
    // 1er clic : ID croissant, clic suivant : ID décroissant, etc.
    m_idCroissant = (m_tri == TriId) ? !m_idCroissant : true;
    m_tri = TriId;
    rafraichir();
}

// ------------------------------------------------------------ Statistiques (graphiques)
// Affichées à la place du tableau (même page, pas de fenêtre) ; « Retour à la liste » les referme.
void GestionInterventions::afficherStats()
{
    if (m_mode != ModeListe || m_contexte == CtxSuppression)
        return;
    if (ui->stackedMain->currentIndex() == 1) {       // 2e clic : retour à la liste
        montrerListe();
        return;
    }
    masquerBandeau();
    mettreAJourStats(Intervention::afficher());
    ui->stackedMain->setCurrentIndex(1);
    majBoutons();
}

void GestionInterventions::mettreAJourStats(const QVector<Intervention> &toutes)
{
    ui->lblStatsTitle->setText(tr("Statistiques – %1 intervention(s)").arg(toutes.size()));

    QLayoutItem *li;
    while ((li = ui->statsChartsLayout->takeAt(0)) != nullptr) {
        delete li->widget();
        delete li;
    }
    ui->statsChartsLayout->addWidget(new GraphiqueWidget(GraphiqueWidget::Camembert, tr("Répartition par statut"),
                                                         donneesStatut(toutes)));
    ui->statsChartsLayout->addWidget(new GraphiqueWidget(GraphiqueWidget::Histogramme, tr("Répartition par gravité"),
                                                         donneesGravite(toutes)));
    ui->statsChartsLayout->addWidget(new GraphiqueWidget(GraphiqueWidget::Histogramme, tr("Interventions par type"),
                                                         donneesType(toutes)));
}

// ------------------------------------------------------------ Plan de départ (ex-parcours recommandé)
// Ordre conseillé de traitement des interventions « En cours » / « En attente » :
//   1) gravité décroissante (Critique d'abord) ; 2) à gravité égale, regroupement par zone pour limiter
//   les trajets ; 3) puis la plus ancienne en premier.
// Durées estimées : trajet = temps d'intervention de la zone d'arrivée (3 min dans la même zone, distance
// entre chefs-lieux si deux zones sont éloignées) ; durée sur place selon la gravité (20 / 30 / 45 / 60 min).
namespace {
int rangGravite(const QString &g)
{
    if (g == "Critique") return 4;
    if (g == "Élevée")   return 3;
    if (g == "Moyenne")  return 2;
    return 1;
}
int dureeSurPlace(const QString &g)
{
    switch (rangGravite(g)) { case 4: return 60; case 3: return 45; case 2: return 30; default: return 20; }
}
QString formatDuree(int minutes)
{
    if (minutes < 60)
        return QString("%1 min").arg(minutes);
    return QString("%1 h %2 min").arg(minutes / 60).arg(minutes % 60, 2, 10, QChar('0'));
}
} // namespace

// Score de priorité (0 à 100) = gravité (15 / 30 / 45 / 60) + attente (1 point / 6 min, max 25)
//                               + risque de la zone (3 / 8 / 15).
// Il est recalculé à CHAQUE étape avec l'heure d'arrivée estimée : une intervention qui attend
// remonte dans l'ordre. Petit bonus (+6) si elle est dans la zone où l'équipe se trouve déjà.
// Retard = arrivée prévue - heure du signalement, au-delà d'un seuil selon la gravité.
namespace {
int pointsGravite(const QString &g)
{
    switch (rangGravite(g)) { case 4: return 60; case 3: return 45; case 2: return 30; default: return 15; }
}
int pointsRisque(const QString &r)
{
    const QString x = r.trimmed().toLower();
    if (x.contains("lev")) return 15;          // Eleve / Élevé
    if (x.contains("moy")) return 8;
    return 3;
}
int seuilRetard(const QString &g)              // minutes tolérées entre le signalement et l'arrivée
{
    switch (rangGravite(g)) { case 4: return 10; case 3: return 15; case 2: return 30; default: return 60; }
}
QString heureOuDate(const QDateTime &d)
{
    return d.date() == QDate::currentDate() ? d.toString("HH:mm") : d.toString("dd/MM HH:mm");
}
} // namespace

int GestionInterventions::mettreAJourParcours()
{
    QVector<Intervention> restantes;
    const QVector<Intervention> toutes = Intervention::afficher();
    for (int i = 0; i < toutes.size(); ++i)
        if (toutes[i].getStatut() != "Terminée")
            restantes.push_back(toutes[i]);

    const QMap<int, int> temps = Intervention::tempsZones();
    const QMap<int, QPointF> coords = Intervention::coordonneesZones();
    int nbLoin = 0;                                    // trajets de plus de TRAJET_LOIN minutes
    const QMap<int, QString> risques = Intervention::risquesZones();
    const QDateTime maintenant = QDateTime::currentDateTime();
    // Mobilisation de l'équipage avant le départ : 80 s pour un feu (référence NFPA 1710), arrondie à 1 min 20
    const QDateTime departCaserne = maintenant.addSecs(80);
    QDateTime curseur = departCaserne;
    int zonePrecedente = -1, totalMinutes = 0, nbRetards = 0, nbEtapes = 0;
    QVector<EtapeItineraire> etapes;

    QTableWidget *t = ui->tableParcours;
    QStringList entetes;
    entetes << tr("Ordre") << tr("N°") << tr("Type") << tr("Adresse") << tr("Zone") << tr("Gravité")
            << tr("Priorité") << tr("En attente depuis") << tr("Trajet") << tr("Départ conseillé")
            << tr("Arrivée prévue") << tr("Fin prévue") << tr("Retard");
    t->setColumnCount(entetes.size());
    t->setHorizontalHeaderLabels(entetes);
    QHeaderView *entete = t->horizontalHeader();
    entete->setSectionResizeMode(QHeaderView::ResizeToContents);
    entete->setSectionResizeMode(3, QHeaderView::Stretch);               // Adresse
    entete->setStretchLastSection(false);
    t->setRowCount(0);
    t->setRowCount(restantes.size());

    int r = 0;
    while (!restantes.isEmpty()) {
        // choix de la prochaine étape : meilleur score de priorité à l'heure d'arrivée estimée
        int meilleur = 0, meilleurScore = -1, scoreRetenu = 0;
        for (int i = 0; i < restantes.size(); ++i) {
            const Intervention &c = restantes[i];
            const int tr_ = Intervention::trajetEntreZones(zonePrecedente, c.getIdZone(), temps, coords);
            const QDateTime arriveeEst = curseur.addSecs(tr_ * 60);
            const int attenteEst = qMax(0, int(c.dateHeure().secsTo(arriveeEst) / 60));
            const int score = qMin(100, pointsGravite(c.getGravite()) + qMin(25, attenteEst / 6)
                                        + pointsRisque(risques.value(c.getIdZone())));
            const int choix = score + (c.getIdZone() == zonePrecedente ? 6 : 0);
            if (choix > meilleurScore
                || (choix == meilleurScore && c.dateHeure() < restantes[meilleur].dateHeure())) {
                meilleurScore = choix; meilleur = i; scoreRetenu = score;
            }
        }
        const Intervention it = restantes[meilleur];
        restantes.remove(meilleur);

        const int trajet = Intervention::trajetEntreZones(zonePrecedente, it.getIdZone(), temps, coords);
        if (zonePrecedente > 0 && trajet >= Intervention::TRAJET_LOIN)
            ++nbLoin;
        const int surPlace = dureeSurPlace(it.getGravite());
        curseur = curseur.addSecs(trajet * 60);
        const QDateTime arrivee = curseur;
        curseur = curseur.addSecs(surPlace * 60);
        totalMinutes += trajet + surPlace;
        zonePrecedente = it.getIdZone();
        const int attente = qMax(0, int(it.dateHeure().secsTo(maintenant) / 60));
        const int retard = int(it.dateHeure().secsTo(arrivee) / 60);            // minutes après le signalement
        const bool enRetard = retard > seuilRetard(it.getGravite());
        if (enRetard) ++nbRetards;
        ++nbEtapes;

        const QString texteRetard = enRetard
            ? QString::fromUtf8("\xE2\x9A\xA0 +%1 min").arg(retard - seuilRetard(it.getGravite()))
            : QString::fromUtf8("\xE2\x9C\x94 ") + tr("à l'heure");
        {
            EtapeItineraire e;
            e.ordre = r + 1;  e.idIntervention = it.getId();  e.titre = it.getType();
            e.adresse = it.getAdresse();  e.zone = libelleZone(it.getIdZone());  e.gravite = it.getGravite();
            e.couleur = couleurGravite(it.getGravite());
            e.arrivee = heureOuDate(arrivee);  e.fin = heureOuDate(curseur);
            e.trajetMin = trajet;  e.surPlaceMin = surPlace;  e.retard = enRetard;
            e.texteRetard = enRetard ? tr("+%1 min de retard").arg(retard - seuilRetard(it.getGravite()))
                                     : tr("à l'heure");
            etapes.push_back(e);
        }
        // Départ conseillé = heure du signalement - trajet ; si c'est déjà passé : partir tout de suite
        const QDateTime departConseille = it.dateHeure().addSecs(-trajet * 60);
        const bool departImmediat = departConseille <= maintenant;
        QStringList cellules;
        cellules << QString::number(r + 1) << QString::number(it.getId()) << it.getType() << it.getAdresse()
                 << libelleZone(it.getIdZone())
                 << QString::fromUtf8("\xE2\x97\x8F ") + it.getGravite()
                 << QString("%1 / 100").arg(scoreRetenu)
                 << formatDuree(attente) << formatDuree(trajet)
                 << (departImmediat ? tr("tout de suite") : heureOuDate(departConseille))
                 << heureOuDate(arrivee) << heureOuDate(curseur) << texteRetard;
        for (int c = 0; c < cellules.size(); ++c) {
            QTableWidgetItem *item = new QTableWidgetItem(cellules[c]);
            item->setTextAlignment(Qt::AlignVCenter | (c == 0 ? Qt::AlignHCenter : Qt::AlignLeft));
            if (c == 0 || c == 5 || c == 6 || c == 9 || c == 10 || c == 11 || c == 12) {
                QFont f = item->font();
                f.setBold(true);
                item->setFont(f);
            }
            if (c == 5)
                item->setForeground(QBrush(couleurGravite(it.getGravite())));
            if (c == 9)
                item->setForeground(QBrush(departImmediat ? QColor("#d97706") : QColor("#1f2937")));
            if (c == 12)
                item->setForeground(QBrush(enRetard ? QColor("#b91c1c") : QColor("#15803d")));
            if (c == 3)
                item->setToolTip(it.getAdresse());
            if (c == 6)
                item->setToolTip(tr("Gravité %1 pts + attente + risque de la zone").arg(pointsGravite(it.getGravite())));
            if (c == 9)
                item->setToolTip(tr("Heure du signalement moins le trajet (%1 min) : pour arriver à l'heure déclarée.").arg(trajet));
            if (c == 12)
                item->setToolTip(tr("Seuil toléré : %1 min après le signalement (gravité %2)")
                                     .arg(seuilRetard(it.getGravite())).arg(it.getGravite()));
            if (enRetard)
                item->setBackground(QBrush(QColor("#fee2e2")));
            t->setItem(r, c, item);
        }
        ++r;
    }

    if (!m_itineraire) {
        // itinéraire à gauche (défilable), tableau à droite ; un séparateur permet de les redimensionner
        m_itineraire = new ItineraireWidget;
        QScrollArea *zone = new QScrollArea;
        zone->setWidget(m_itineraire);
        zone->setWidgetResizable(true);
        zone->setFrameShape(QFrame::NoFrame);
        QSplitter *separateur = new QSplitter(Qt::Horizontal);
        const int idx = ui->parcoursLayout->indexOf(ui->parcoursFrame);
        ui->parcoursLayout->removeWidget(ui->parcoursFrame);
        separateur->addWidget(zone);
        separateur->addWidget(ui->parcoursFrame);
        separateur->setStretchFactor(0, 0);
        separateur->setStretchFactor(1, 1);
        separateur->setSizes(QList<int>() << 380 << 900);
        ui->parcoursLayout->insertWidget(idx, separateur, 1);
    }
    m_itineraire->definir(etapes, departCaserne.toString("HH:mm"), heureOuDate(curseur));

    const int nb = t->rowCount();
    ui->lblParcoursResume->setText(nb == 0
        ? tr("Aucune intervention en cours ou en attente.")
        : tr("%1 intervention(s) à traiter  ·  alerte à %2, départ de la caserne à %3 (mobilisation 80 s)  ·  durée totale estimée : %4  ·  fin prévue à %5  ·  %6")
              .arg(nb).arg(maintenant.toString("HH:mm")).arg(departCaserne.toString("HH:mm")).arg(formatDuree(totalMinutes))
              .arg(heureOuDate(curseur))
              .arg(nbRetards == 0
                       ? tr("délais respectés : %1/%1 (100 %), objectif de référence NFPA 1710 : 90 %").arg(nbEtapes)
                       : tr("délais respectés : %1/%2 (%3 %), objectif de référence NFPA 1710 : 90 % – %4 arrivée(s) en retard (lignes rouges)")
                             .arg(nbEtapes - nbRetards).arg(nbEtapes).arg((nbEtapes - nbRetards) * 100 / qMax(1, nbEtapes)).arg(nbRetards)));
    if (nbLoin > 0)                                    // zones éloignées : une seule équipe ne peut pas tout couvrir
        ui->lblParcoursResume->setText(ui->lblParcoursResume->text() + QString::fromUtf8("  ·  \xE2\x9A\xA0 ")
            + tr("%1 trajet(s) de plus de %2 min entre zones : à confier à la caserne la plus proche de la zone.")
                  .arg(nbLoin).arg(Intervention::TRAJET_LOIN));
    ui->lblParcoursInfo->setTextFormat(Qt::RichText);
    ui->lblParcoursInfo->setText(
        "<b>" + tr("Priorité (0-100)") + "</b> : " + tr("gravité (15 / 30 / 45 / 60) + attente (1 point par 6 min, max 25) + risque de la zone (3 / 8 / 15). "
                                                  "Le +6 pour la même zone sert seulement à choisir l'ordre, il n'est pas compté dans le score.") + "<br>"
        "<b>" + tr("Trajet") + "</b> : " + tr("temps d'intervention de la zone au départ de la caserne ; 3 min dans la même zone ; entre deux zones, la distance "
                                                    "entre les chefs-lieux (x 1,25 route, 90 km/h) si elle est plus longue.") + "<br>"
        "<b>" + tr("Durée sur place") + "</b> : " + tr("20 / 30 / 45 / 60 min selon la gravité.") + "<br>"
        "<b>" + tr("Retard") + "</b> : " + tr("arrivée prévue moins heure du signalement, au-delà de 10 / 15 / 30 / 60 min "
                                              "(Critique / Élevée / Moyenne / Faible)."));
    return nb;
}

void GestionInterventions::afficherParcours()
{
    if (m_mode != ModeListe || m_contexte == CtxSuppression)
        return;
    if (ui->stackedMain->currentIndex() == 2) {      // 2e clic : retour à la liste
        montrerListe();
        return;
    }
    masquerBandeau();
    if (mettreAJourParcours() == 0) {
        montrerListe();
        message(tr("Aucune intervention en cours ou en attente : il n'y a pas de plan de départ à proposer."));
        return;
    }
    ui->stackedMain->setCurrentIndex(2);
    majBoutons();
}

// ------------------------------------------------------------ Affectation automatique
// Propose véhicules + équipe + équipements pour l'intervention sélectionnée (ressources libres,
// adaptées au type et à la gravité). Rien n'est écrit en base avant « Valider l'affectation ».
void GestionInterventions::afficherAffectation()
{
    if (m_mode != ModeListe || m_contexte == CtxSuppression)
        return;
    if (ui->stackedMain->currentIndex() == 3) {      // 2e clic : retour à la liste
        montrerListe();
        return;
    }
    const int id = idCourant();
    if (id < 0) {
        message(tr("Sélectionnez d'abord une intervention dans le tableau."), EtatErreur);
        return;
    }
    Intervention cible;
    for (int i = 0; i < m_liste.size(); ++i)
        if (m_liste[i].getId() == id)
            cible = m_liste[i];
    if (cible.getStatut() == "Terminée") {
        message(tr("L'intervention n° %1 est terminée : on n'affecte plus de ressources.").arg(id), EtatErreur);
        return;
    }

    masquerBandeau();
    m_cibleAffectation = cible;
    m_manuel = false;                                  // on part de la proposition automatique
    m_employesImposes.clear();
    calculerAffectation();
}

bool GestionInterventions::calculerAffectation()
{
    const Intervention &cible = m_cibleAffectation;
    const int id = cible.getId();
    const PropositionAffectation np = Affectation::proposer(m_cibleAffectation, m_manuel ? &m_employesImposes : nullptr);
    if (np.vehicules.isEmpty() || np.employes.isEmpty()) {
        QString raison = np.avertissements.join(" ");
        if (!np.planB.isEmpty())
            raison += " " + tr("Plan B : ") + np.planB.join(" ");
        message((m_manuel ? tr("Sélection refusée : ") : tr("Affectation impossible : ")) + raison, EtatErreur);
        return false;                                  // la page (et la proposition précédente) restent inchangées
    }
    m_proposition = np;
    m_idAffectation = id;

    // ---- tableau : chaque véhicule suivi de son équipe, puis les équipements
    QTableWidget *t = ui->tableAffectation;
    t->setColumnCount(5);
    t->setHorizontalHeaderLabels(QStringList() << tr("Ressource") << tr("Désignation") << tr("Détail")
                                               << tr("Véhicule") << tr("Pertinence"));
    QHeaderView *entete = t->horizontalHeader();
    entete->setSectionResizeMode(QHeaderView::ResizeToContents);
    entete->setSectionResizeMode(1, QHeaderView::Stretch);
    entete->setStretchLastSection(false);
    t->setRowCount(0);
    // Pertinence : barre de 10 cases + pourcentage (vert >= 75, orange >= 50, rouge sinon)
    auto barre = [](int score) {
        const int n = qBound(0, (score + 5) / 10, 10);
        return QString(n, QChar(0x2588)) + QString(10 - n, QChar(0x2591)) + QString("  %1 %").arg(score);
    };
    auto ligne = [t, &barre](const QString &a, const QString &b, const QString &c2, const QString &d,
                             int score, bool gras, const QColor &fond) {
        const int r = t->rowCount();
        t->insertRow(r);
        const QString v[5] = { a, b, c2, d, score >= 0 ? barre(score) : QString() };
        for (int k = 0; k < 5; ++k) {
            QTableWidgetItem *item = new QTableWidgetItem(v[k]);
            item->setTextAlignment(Qt::AlignVCenter | Qt::AlignLeft);
            if (gras) { QFont f = item->font(); f.setBold(true); item->setFont(f); }
            item->setBackground(QBrush(fond));
            if (k == 4 && score >= 0)
                item->setForeground(QBrush(score >= 75 ? QColor("#15803d")
                                           : score >= 50 ? QColor("#d97706") : QColor("#b91c1c")));
            t->setItem(r, k, item);
        }
    };
    const QColor fondVehicule("#e8edf3"), fondNormal("#ffffff"), fondEquip("#f4f8f1");
    for (int v = 0; v < m_proposition.vehicules.size(); ++v) {
        const PropositionAffectation::Vehicule &veh = m_proposition.vehicules[v];
        ligne(tr("Véhicule"), veh.immat + " – " + veh.type,
              (veh.modele.isEmpty() ? QString() : veh.modele + " · ") + tr("état : ") + (veh.etat.isEmpty() ? "—" : veh.etat)
                  + (veh.note.isEmpty() ? QString() : " · " + veh.note),
              "—", veh.score, true, fondVehicule);
        for (int e = 0; e < m_proposition.employes.size(); ++e) {
            const PropositionAffectation::Employe &emp = m_proposition.employes[e];
            if (emp.immat != veh.immat)
                continue;
            ligne(emp.chef ? tr("Chef d'équipe") : tr("Employé"), emp.nom,
                  emp.grade + (emp.specialite.isEmpty() ? QString() : " · " + emp.specialite)
                      + (emp.charge > 0 ? " · " + tr("%1 mission(s) récente(s)").arg(emp.charge) : " · " + tr("reposé"))
                      + (emp.rappelDe > 0 ? " · " + tr("RAPPELÉ de l'intervention n° %1").arg(emp.rappelDe) : QString()),
                  emp.immat, emp.score, emp.chef, fondNormal);
        }
    }
    for (int q = 0; q < m_proposition.equipements.size(); ++q) {
        const PropositionAffectation::Equipement &eq = m_proposition.equipements[q];
        ligne(tr("Équipement"), eq.categorie,
              tr("%1 disponible(s)").arg(eq.disponible) + (eq.etat.isEmpty() ? QString() : " · " + eq.etat)
                  + (eq.note.isEmpty() ? QString() : " · " + eq.note),
              eq.immat.isEmpty() ? tr("Dépôt (hors véhicule)") : eq.immat, eq.score, false, fondEquip);
    }

    // ---- ressources LIBRES non retenues (réserve) : nom de l'employé, immatriculation du véhicule
    {
        QSet<QString> retenus;
        for (int v = 0; v < m_proposition.vehicules.size(); ++v)
            retenus.insert(m_proposition.vehicules[v].immat + " – " + m_proposition.vehicules[v].type);
        for (int e = 0; e < m_proposition.employes.size(); ++e)
            retenus.insert(m_proposition.employes[e].nom);
        const QColor fondDispo("#fdf6e3");
        const QVector<RessourceDispo> toutes = Affectation::disponibilites();
        bool entete = false;
        for (int genre = 0; genre < 2; ++genre) {          // véhicules d'abord, puis employés
            const QString g = genre == 0 ? tr("Véhicule") : tr("Employé");
            for (int i = 0; i < toutes.size(); ++i) {
                const RessourceDispo &d = toutes[i];
                if (d.genre != g || !d.libre || retenus.contains(d.designation))
                    continue;
                if (!entete) {
                    ligne(tr("Disponibles"), tr("Libres, non retenus pour cette intervention"), QString(), QString(), -1, true, QColor("#e5e7eb"));
                    entete = true;
                }
                ligne(g + tr(" dispo"), d.designation, d.detail, "—", -1, false, fondDispo);
            }
        }
    }

    ui->lblAffectationTitle->setText(tr("Affectation automatique – intervention n° %1").arg(id));
    QString resume = tr("%1 · gravité %2 : besoin estimé %3 véhicule(s), %4 employé(s), %5 équipement(s)  →  proposé : "
                        "<b>%6 véhicule(s), %7 employé(s), %8 équipement(s)</b>")
        .arg(cible.getType().toHtmlEscaped(), cible.getGravite().toHtmlEscaped())
        .arg(m_proposition.besoinVehicules).arg(m_proposition.besoinEmployes).arg(m_proposition.besoinEquipements)
        .arg(m_proposition.vehicules.size()).arg(m_proposition.employes.size()).arg(m_proposition.equipements.size());
    resume += "<br>" + tr("Pertinence globale : <b>%1 %</b>").arg(m_proposition.scoreGlobal);
    if (!m_proposition.equilibre.isEmpty())
        resume += "  ·  " + m_proposition.equilibre.toHtmlEscaped();
    {   // réserve opérationnelle : ce qui reste disponible pour une autre alerte après cette affectation
        const int vehRestants = qMax(0, m_proposition.vehiculesLibresAvant
                                        - (m_proposition.vehicules.size() - m_proposition.rappelsVehicules.size()));
        const int empRestants = qMax(0, m_proposition.employesLibresAvant
                                        - (m_proposition.employes.size() - m_proposition.rappels.size()));
        QString reserve = tr("Réserve restante : <b>%1 véhicule(s), %2 employé(s)</b>").arg(vehRestants).arg(empRestants);
        if (vehRestants == 0 || empRestants < 2)
            reserve += QString::fromUtf8("  \xE2\x9A\xA0 ") + tr("réserve critique : une nouvelle alerte ne pourrait pas être couverte.");
        resume += "<br>" + reserve;
    }
    ui->lblAffectationResume->setTextFormat(Qt::RichText);
    ui->lblAffectationResume->setText(resume);

    QStringList avert = m_proposition.avertissements;
    if (m_manuel)
        avert.prepend(tr("Employés choisis manuellement (bouton « Choisir les employés… »)."));
    const QVector<int> deja = Affectation::compter(id);
    if (deja[0] + deja[2] > 0)
        avert.prepend(tr("Cette intervention a déjà une affectation (%1 véhicule(s), %2 employé(s), %3 équipement(s)) : "
                         "elle sera remplacée si vous validez.").arg(deja[1]).arg(deja[0]).arg(deja[2]));
    for (int i = 0; i < m_proposition.planB.size(); ++i)
        avert << tr("Plan B : ") + m_proposition.planB[i];
    ui->lblAffectationAvert->setText(avert.join("\n"));
    ui->lblAffectationAvert->setVisible(!avert.isEmpty());

    masquerBandeau();
    ui->stackedMain->setCurrentIndex(3);
    majBoutons();
    return true;
}

// Fenêtre de choix manuel : libres cochables, occupés rappelables (orange, à confirmer), indisponibles grisés.
void GestionInterventions::choisirEmployes()
{
    if (ui->stackedMain->currentIndex() != 3 || m_idAffectation < 0)
        return;
    const QVector<ChoixEmploye> liste = Affectation::employesPourChoix(m_cibleAffectation);
    QSet<int> actuels;
    for (int i = 0; i < m_proposition.employes.size(); ++i)
        actuels.insert(m_proposition.employes[i].id);

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Choisir les employés – intervention n° %1").arg(m_cibleAffectation.getId()));
    dlg.resize(820, 500);
    QVBoxLayout *vl = new QVBoxLayout(&dlg);
    QLabel *info = new QLabel(tr("Cochez les employés à affecter (besoin estimé : %1, au moins 2 par véhicule).\n"
                                 "Vert : libre.  Orange : occupé sur une intervention MOINS grave et proche, rappel possible "
                                 "(à confirmer).  Grisé : indisponible, la raison est indiquée.").arg(m_proposition.besoinEmployes));
    info->setWordWrap(true);
    vl->addWidget(info);

    QTableWidget *t = new QTableWidget(liste.size(), 5, &dlg);
    t->setHorizontalHeaderLabels(QStringList() << QString() << tr("Employé") << tr("Grade") << tr("Spécialité") << tr("Disponibilité"));
    t->verticalHeader()->setVisible(false);
    t->setSelectionMode(QAbstractItemView::NoSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    t->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    for (int r = 0; r < liste.size(); ++r) {
        const ChoixEmploye &c = liste[r];
        const QColor fond = c.etat == 0 ? QColor("#ecfdf3") : c.etat == 1 ? QColor("#fff7ed") : QColor("#f3f4f6");
        QTableWidgetItem *coche = new QTableWidgetItem;
        coche->setData(Qt::UserRole, c.id);
        if (c.etat == 2) {
            coche->setFlags(Qt::NoItemFlags);
        } else {
            coche->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
            coche->setCheckState(actuels.contains(c.id) ? Qt::Checked : Qt::Unchecked);
        }
        coche->setBackground(QBrush(fond));
        t->setItem(r, 0, coche);
        const QString v[4] = { c.nom, c.grade, c.specialite, c.statut };
        for (int k = 0; k < 4; ++k) {
            QTableWidgetItem *item = new QTableWidgetItem(v[k]);
            item->setFlags(c.etat == 2 ? Qt::NoItemFlags : Qt::ItemIsEnabled);
            item->setBackground(QBrush(fond));
            item->setToolTip(c.statut);
            t->setItem(r, k + 1, item);
        }
    }
    vl->addWidget(t, 1);
    QLabel *compte = new QLabel(&dlg);
    vl->addWidget(compte);
    auto majCompte = [&]() {
        int n = 0;
        for (int r = 0; r < t->rowCount(); ++r)
            if (t->item(r, 0) && t->item(r, 0)->checkState() == Qt::Checked) ++n;
        compte->setText(tr("Sélectionnés : <b>%1</b> / %2 estimés").arg(n).arg(m_proposition.besoinEmployes));
    };
    connect(t, &QTableWidget::itemChanged, &dlg, majCompte);
    majCompte();

    QDialogButtonBox *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QPushButton *btnAuto = bb->addButton(tr("Proposition automatique"), QDialogButtonBox::ResetRole);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(btnAuto, &QPushButton::clicked, &dlg, [&dlg]() { dlg.done(2); });
    vl->addWidget(bb);

    const int rc = dlg.exec();
    if (rc == QDialog::Rejected)
        return;
    const bool ancienManuel = m_manuel;
    const QVector<int> ancienneListe = m_employesImposes;
    if (rc == 2) {
        m_manuel = false;
        m_employesImposes.clear();
    } else {
        m_employesImposes.clear();
        for (int r = 0; r < t->rowCount(); ++r)
            if (t->item(r, 0) && t->item(r, 0)->checkState() == Qt::Checked)
                m_employesImposes.push_back(t->item(r, 0)->data(Qt::UserRole).toInt());
        m_manuel = true;
    }
    if (!calculerAffectation()) {                      // sélection refusée : on garde l'ancienne
        m_manuel = ancienManuel;
        m_employesImposes = ancienneListe;
    }
}

// Renfort externe : quand les ressources internes ne suffisent pas, on note la demande sur l'intervention.
void GestionInterventions::demanderRenfort()
{
    if (m_mode != ModeListe || m_contexte == CtxSuppression)
        return;
    const int id = idCourant();
    if (id < 0) {
        message(tr("Sélectionnez d'abord une intervention dans le tableau."), EtatErreur);
        return;
    }
    Intervention cible;
    for (int i = 0; i < m_liste.size(); ++i)
        if (m_liste[i].getId() == id)
            cible = m_liste[i];
    if (cible.getStatut() == "Terminée") {
        message(tr("L'intervention n° %1 est terminée : pas de renfort à demander.").arg(id), EtatErreur);
        return;
    }
    const QString existant = Affectation::renforts().value(id);
    if (!existant.isEmpty()) {
        if (QMessageBox::question(this, tr("Renfort"),
                tr("Un renfort est déjà demandé à « %1 » pour l'intervention n° %2.\n\nAnnuler cette demande ?")
                    .arg(existant).arg(id)) == QMessageBox::Yes) {
            Affectation::annulerRenfort(id);
            m_manques.remove(id);
            rafraichir();
            message(tr("Demande de renfort annulée."), EtatOk);
        }
        return;
    }
    const QString manque = Affectation::manque(cible);
    // « 6 employé(s), 3 véhicule(s) » -> valeurs proposées par défaut
    auto nombre = [&manque](const QString &mot, int defaut) {
        const QRegularExpressionMatch m = QRegularExpression("(\\d+)\\s*" + mot).match(manque);
        return m.hasMatch() ? qBound(1, m.captured(1).toInt(), 20) : defaut;
    };

    QDialog dlg(this);
    dlg.setWindowTitle(tr("Demander un renfort – intervention n° %1").arg(id));
    dlg.setMinimumWidth(620);
    QVBoxLayout *vl = new QVBoxLayout(&dlg);
    vl->setSpacing(10);

    QLabel *entete = new QLabel(QString("<b>%1</b> – %2<br>%3 : %4")
                                    .arg(cible.getType().toHtmlEscaped(), cible.getAdresse().toHtmlEscaped(),
                                         tr("Gravité"), cible.getGravite().toHtmlEscaped()));
    entete->setTextFormat(Qt::RichText);
    vl->addWidget(entete);

    QFormLayout *haut = new QFormLayout;
    QComboBox *organisme = new QComboBox(&dlg);
    organisme->setEditable(true);
    organisme->addItems(QStringList() << tr("Protection civile") << tr("Caserne voisine") << tr("Garde nationale")
                                      << tr("SAMU") << tr("Autre"));
    haut->addRow(tr("Organisme"), organisme);
    vl->addLayout(haut);

    // ---- véhicules demandés
    QGroupBox *gVeh = new QGroupBox(tr("Véhicules demandés"), &dlg);
    QHBoxLayout *hv = new QHBoxLayout(gVeh);
    QSpinBox *nbVeh = new QSpinBox(gVeh);
    nbVeh->setRange(0, 20);
    nbVeh->setValue(nombre("v[ée]hicule", 1));
    QComboBox *typeVeh = new QComboBox(gVeh);
    typeVeh->setEditable(true);
    QStringList types = { tr("Camion citerne"), tr("Fourgon pompe-tonne"), tr("Échelle aérienne"),
                          tr("Ambulance"), tr("Véhicule de secours routier"), tr("4x4 feux de forêt") };
    for (const RessourceDispo &d : Affectation::disponibilites()) {        // types présents dans la base
        if (d.genre != tr("Véhicule")) continue;
        const QString t = d.designation.section(QString::fromUtf8(" – "), 1).trimmed();
        if (!t.isEmpty() && !types.contains(t, Qt::CaseInsensitive)) types << t;
    }
    typeVeh->addItems(types);
    hv->addWidget(new QLabel(tr("Nombre")));
    hv->addWidget(nbVeh);
    hv->addWidget(new QLabel(tr("Type")));
    hv->addWidget(typeVeh, 1);
    vl->addWidget(gVeh);

    // ---- employés demandés
    QGroupBox *gEmp = new QGroupBox(tr("Employés demandés"), &dlg);
    QHBoxLayout *he = new QHBoxLayout(gEmp);
    QSpinBox *nbEmp = new QSpinBox(gEmp);
    nbEmp->setRange(0, 50);
    nbEmp->setValue(nombre("employ", 2));
    QComboBox *profil = new QComboBox(gEmp);
    profil->setEditable(true);
    profil->addItems(QStringList() << tr("Sapeurs-pompiers") << tr("Secouristes") << tr("Médecin / infirmier")
                                   << tr("Plongeurs") << tr("Spécialistes risques chimiques") << tr("Chefs d'équipe"));
    he->addWidget(new QLabel(tr("Nombre")));
    he->addWidget(nbEmp);
    he->addWidget(new QLabel(tr("Profil")));
    he->addWidget(profil, 1);
    vl->addWidget(gEmp);

    QFormLayout *bas = new QFormLayout;
    QLineEdit *detail = new QLineEdit(&dlg);
    detail->setText(manque.isEmpty() ? QString() : tr("Manque : %1").arg(manque));
    detail->setMaxLength(300);
    bas->addRow(tr("Détail"), detail);
    vl->addLayout(bas);

    QDialogButtonBox *bb = new QDialogButtonBox(&dlg);
    QPushButton *envoyer = bb->addButton(tr("Envoyer la demande"), QDialogButtonBox::AcceptRole);
    bb->addButton(tr("Annuler"), QDialogButtonBox::RejectRole);
    envoyer->setDefault(true);
    connect(bb, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (organisme->currentText().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, tr("Renfort"), tr("Indiquez l'organisme à qui demander le renfort."));
            return;
        }
        if (nbVeh->value() == 0 && nbEmp->value() == 0) {
            QMessageBox::warning(&dlg, tr("Renfort"), tr("Demandez au moins un véhicule ou un employé."));
            return;
        }
        dlg.accept();
    });
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    vl->addWidget(bb);
    if (dlg.exec() != QDialog::Accepted)
        return;

    const QString org = organisme->currentText().trimmed();
    if (!Affectation::demanderRenfort(id, org, nbVeh->value(), typeVeh->currentText().trimmed(),
                                      nbEmp->value(), profil->currentText().trimmed(), detail->text().trimmed())) {
        message(tr("Impossible d'enregistrer la demande de renfort : %1").arg(Affectation::derniereErreur()), EtatErreur);
        return;
    }
    m_manques.remove(id);
    rafraichir();
    message(tr("Renfort demandé à « %1 » pour l'intervention n° %2 : %3 véhicule(s) %4, %5 employé(s) %6.")
                .arg(org).arg(id).arg(nbVeh->value()).arg(typeVeh->currentText().toLower())
                .arg(nbEmp->value()).arg(profil->currentText().toLower()), EtatOk);
}

// Une intervention vient de se terminer : y a-t-il une intervention en attente qui peut maintenant être servie ?
void GestionInterventions::alerteLiberation()
{
    if (m_mode != ModeListe)
        return;
    m_manques.clear();
    QVector<Intervention> attente;
    const QVector<Intervention> toutes = Intervention::afficher();
    for (int i = 0; i < toutes.size(); ++i)
        if (toutes[i].getStatut() == "En attente")
            attente.push_back(toutes[i]);
    if (attente.isEmpty())
        return;
    auto rang = [](const QString &g) { return g == "Critique" ? 4 : g == "Élevée" ? 3 : g == "Moyenne" ? 2 : 1; };
    std::stable_sort(attente.begin(), attente.end(), [&rang](const Intervention &a, const Intervention &b) {
        if (rang(a.getGravite()) != rang(b.getGravite())) return rang(a.getGravite()) > rang(b.getGravite());
        return a.dateHeure() < b.dateHeure();             // à gravité égale, la plus ancienne d'abord
    });
    QStringList pretes;
    QString encoreManque;
    for (int i = 0; i < attente.size() && i < 8; ++i) {
        bool complet = false;
        const QString m = Affectation::manque(attente[i], &complet);
        if (complet)
            pretes << tr("n° %1 (%2)").arg(attente[i].getId()).arg(attente[i].getGravite());
        else if (encoreManque.isEmpty())
            encoreManque = tr("n° %1 (%2) attend encore : manque %3").arg(attente[i].getId()).arg(attente[i].getGravite()).arg(m);
    }
    rafraichir();                                         // la colonne Statut se met à jour
    if (!pretes.isEmpty())
        message(tr("Des ressources se sont libérées : l'intervention %1 peut maintenant être affectée complètement. "
                   "Lancez l'affectation.").arg(pretes.join(", ")), EtatOk);
    else if (!encoreManque.isEmpty())
        message(tr("Des ressources se sont libérées, mais l'intervention %1.").arg(encoreManque), EtatInfo);
}

void GestionInterventions::validerAffectation()
{
    if (ui->stackedMain->currentIndex() != 3 || m_idAffectation < 0)
        return;
    const int id = m_idAffectation;
    if (!m_proposition.rappels.isEmpty() || !m_proposition.rappelsVehicules.isEmpty()) {   // rappel = on retire d'une autre intervention
        QStringList l;
        QSet<QString> equipages;                        // employés déjà cités avec leur véhicule
        for (int i = 0; i < m_proposition.rappelsVehicules.size(); ++i) {
            const PropositionAffectation::RappelVehicule &v = m_proposition.rappelsVehicules[i];
            l << tr("• Véhicule %1 (%2) avec son équipage (%3) : intervention n° %4 (gravité %5)")
                     .arg(v.immat, v.type, v.equipage.join(", ")).arg(v.idSource).arg(v.graviteSource);
            for (int k = 0; k < v.equipage.size(); ++k)
                equipages.insert(v.equipage[k]);
        }
        for (int i = 0; i < m_proposition.rappels.size(); ++i) {
            const PropositionAffectation::Rappel &r = m_proposition.rappels[i];
            if (!equipages.contains(r.nom))
                l << tr("• %1 : intervention n° %2 (gravité %3)").arg(r.nom).arg(r.idSource).arg(r.graviteSource);
        }
        if (QMessageBox::question(this, tr("Rappel de ressources"),
                tr("Pour compléter l'affectation, ces ressources seront retirées d'une intervention MOINS grave :\n\n%1\n\nConfirmer ?")
                    .arg(l.join("\n"))) != QMessageBox::Yes)
            return;
    }
    if (!Affectation::enregistrer(id, m_proposition)) {
        ui->lblAffectationAvert->setText(tr("Enregistrement impossible : %1").arg(Affectation::derniereErreur()));
        ui->lblAffectationAvert->setVisible(true);
        return;
    }
    const PropositionAffectation p = m_proposition;
    m_idAffectation = -1;
    m_manques.clear();                                 // les ressources ont changé
    Intervention::demarrerSiEnAttente(id);       // une intervention affectée passe de « En attente » à « En cours »
    rafraichir();
    montrerListe();
    message(tr("Affectation enregistrée pour l'intervention n° %1 : %2 véhicule(s), %3 employé(s), %4 équipement(s). "
               "Statut : « En cours » (si elle était en attente).")
                .arg(id).arg(p.vehicules.size()).arg(p.employes.size()).arg(p.equipements.size()), EtatOk);
}

// ------------------------------------------------------------ Ressources disponibles
// Page ajoutée par le code (pas dans le .ui) : liste des employés, véhicules et équipements avec
// leur disponibilité (libre / occupé par l'intervention n° X / indisponible + raison).
void GestionInterventions::creerRessources()
{
    m_btnRessources = new QPushButton(tr("Ressources disponibles"), ui->actionsFrame);
    m_btnRessources->setObjectName("btnRessources");
    m_btnRessources->setIcon(QIcon(":/icons/equipements.png"));
    m_btnRessources->setIconSize(QSize(20, 20));
    m_btnRessources->setCursor(Qt::PointingHandCursor);
    m_btnRessources->setToolTip(tr("Voir quels employés, véhicules et équipements sont libres"));
    ui->actionsRow1->insertWidget(ui->actionsRow1->indexOf(ui->btnAffectation), m_btnRessources);
    connect(m_btnRessources, &QPushButton::clicked, this, &GestionInterventions::afficherRessources);

    m_btnRenfort = new QPushButton(tr("Demander un renfort"), ui->actionsFrame);
    m_btnRenfort->setObjectName("btnRenfort");
    m_btnRenfort->setIcon(QIcon(":/icons/team.png"));
    m_btnRenfort->setIconSize(QSize(20, 20));
    m_btnRenfort->setCursor(Qt::PointingHandCursor);
    m_btnRenfort->setToolTip(tr("Quand les ressources internes ne suffisent pas : demander un renfort externe "
                                "(protection civile, caserne voisine...) pour l'intervention sélectionnée"));
    ui->actionsRow1->insertWidget(ui->actionsRow1->indexOf(ui->btnAffectation), m_btnRenfort);
    connect(m_btnRenfort, &QPushButton::clicked, this, &GestionInterventions::demanderRenfort);

    // Bouton « ? » : affiche / cache l'explication du calcul du parcours (cachée par défaut)
    QPushButton *aide = new QPushButton(tr("?  Comment c'est calculé"));
    aide->setCursor(Qt::PointingHandCursor);
    aide->setCheckable(true);
    aide->setStyleSheet("QPushButton { background: white; color: #1f2d3d; border: 1px solid #cfd4da; border-radius: 6px; "
                        "padding: 8px 16px; font-weight: 600; min-height: 20px; } "
                        "QPushButton:hover { background: #f3f4f6; } QPushButton:checked { background: #e5e7eb; }");
    ui->parcoursHeader->insertWidget(ui->parcoursHeader->indexOf(ui->btnRetourParcours), aide);
    ui->lblParcoursInfo->setVisible(false);
    connect(aide, &QPushButton::toggled, ui->lblParcoursInfo, &QLabel::setVisible);

    m_pageRessources = new QWidget;
    QVBoxLayout *vl = new QVBoxLayout(m_pageRessources);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(8);
    QHBoxLayout *haut = new QHBoxLayout;
    QLabel *titre = new QLabel(tr("Ressources disponibles"));
    titre->setObjectName("lblParcoursTitle");                 // même style que les autres titres de page
    m_chkLibres = new QCheckBox(tr("Libres seulement"));
    QPushButton *retour = new QPushButton(QString::fromUtf8("\xE2\x86\x90  ") + tr("Retour à la liste"));
    retour->setObjectName("btnRetourParcours");               // même style que les autres boutons « Retour »
    retour->setCursor(Qt::PointingHandCursor);
    haut->addWidget(titre);
    haut->addStretch(1);
    haut->addWidget(m_chkLibres);
    haut->addWidget(retour);
    vl->addLayout(haut);
    m_lblRessourcesResume = new QLabel;
    m_lblRessourcesResume->setObjectName("lblParcoursResume");
    m_lblRessourcesResume->setWordWrap(true);
    vl->addWidget(m_lblRessourcesResume);

    m_tableRessources = new QTableWidget;
    m_tableRessources->setColumnCount(4);
    m_tableRessources->setHorizontalHeaderLabels(QStringList() << tr("Famille") << tr("Désignation")
                                                              << tr("Détail") << tr("Disponibilité"));
    m_tableRessources->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tableRessources->setSelectionMode(QAbstractItemView::NoSelection);
    m_tableRessources->setShowGrid(false);
    m_tableRessources->setFrameShape(QFrame::NoFrame);
    m_tableRessources->verticalHeader()->setVisible(false);
    m_tableRessources->verticalHeader()->setDefaultSectionSize(40);
    vl->addWidget(m_tableRessources, 1);

    ui->stackedMain->addWidget(m_pageRessources);             // index 4
    connect(retour, &QPushButton::clicked, this, [this]() { montrerListe(); });
    connect(m_chkLibres, &QCheckBox::toggled, this, [this]() { remplirRessources(); });
}

void GestionInterventions::remplirRessources()
{
    const QVector<RessourceDispo> toutes = Affectation::disponibilites();
    const bool libresSeulement = m_chkLibres->isChecked();
    QTableWidget *t = m_tableRessources;
    QHeaderView *entete = t->horizontalHeader();
    entete->setSectionResizeMode(QHeaderView::ResizeToContents);
    entete->setSectionResizeMode(1, QHeaderView::Stretch);
    entete->setStretchLastSection(false);
    t->setRowCount(0);

    QMap<QString, QPair<int, int> > compte;                   // famille -> (libres, total)
    QStringList ordre;
    for (int i = 0; i < toutes.size(); ++i) {
        const RessourceDispo &d = toutes[i];
        if (!compte.contains(d.genre))
            ordre << d.genre;
        compte[d.genre].second++;
        if (d.libre)
            compte[d.genre].first++;
        if (libresSeulement && !d.libre)
            continue;
        const int r = t->rowCount();
        t->insertRow(r);
        const QString v[4] = { d.genre, d.designation, d.detail,
                               QString::fromUtf8("\xE2\x97\x8F ") + d.statut };
        for (int k = 0; k < 4; ++k) {
            QTableWidgetItem *item = new QTableWidgetItem(v[k]);
            item->setTextAlignment(Qt::AlignVCenter | Qt::AlignLeft);
            if (k == 3) {
                QFont f = item->font();
                f.setBold(true);
                item->setFont(f);
                const bool occupe = d.statut.startsWith(tr("Occupé"));
                item->setForeground(QBrush(d.libre ? QColor("#15803d") : occupe ? QColor("#d97706") : QColor("#b91c1c")));
            }
            t->setItem(r, k, item);
        }
    }
    QStringList parties;
    for (int i = 0; i < ordre.size(); ++i)
    {
        const int libres = compte[ordre[i]].first, total = compte[ordre[i]].second;
        QString part = tr("%1 : <b>%2 libre(s)</b> sur %3").arg(ordre[i]).arg(libres).arg(total);
        // taux d'engagement (charge de travail) pour le personnel et les véhicules ; alerte si la réserve est faible
        if (ordre[i] != tr("Équipement") && total > 0) {
            const int engages = (total - libres) * 100 / total;
            part += tr(" (%1 % engagés)").arg(engages);
            if (libres * 100 / total < 25)
                part += QString::fromUtf8(" \xE2\x9A\xA0 ") + tr("réserve faible");
        }
        parties << part;
    }
    m_lblRessourcesResume->setTextFormat(Qt::RichText);
    m_lblRessourcesResume->setText(parties.isEmpty()
        ? tr("Aucune ressource trouvée : les tables EMPLOYES, VEHICULES et EQUIPEMENTS sont vides ou n'existent pas encore. ")
              + Affectation::derniereErreur().toHtmlEscaped()
        : parties.join("  ·  "));
}

void GestionInterventions::afficherRessources()
{
    if (m_mode != ModeListe || m_contexte == CtxSuppression)
        return;
    if (ui->stackedMain->currentIndex() == 4) {      // 2e clic : retour à la liste
        montrerListe();
        return;
    }
    masquerBandeau();
    remplirRessources();
    ui->stackedMain->setCurrentIndex(4);
    majBoutons();
}

void GestionInterventions::fonctionnaliteAVenir()
{
    montrerListe();
    message(tr("Fonctionnalité à venir."));
}

// =====================================================================================
//  Scénario Arduino AA4 : « Après confirmation de l'affectation, le camion quitte la caserne »
//  IN  : clavier 4x4 -> numéro de l'intervention (affiché ici en direct) -> # = demande de départ
//  OUT : Qt vérifie dans Oracle, met à jour le statut, renvoie AUTORISE / REFUSE
//        -> LED verte + barrière (servo) ou LED rouge
// =====================================================================================
void GestionInterventions::creerBarriere()
{
    m_btnBarriere = new QPushButton(tr("Barrière (Arduino)"), ui->actionsFrame);
    m_btnBarriere->setObjectName("btnBarriere");
    m_btnBarriere->setIcon(QIcon(":/icons/vehicules.png"));
    m_btnBarriere->setIconSize(QSize(20, 20));
    m_btnBarriere->setCursor(Qt::PointingHandCursor);
    m_btnBarriere->setToolTip(tr("Départ du camion : saisie au clavier de la caserne, vérification et barrière"));
    ui->actionsRow1->insertWidget(ui->actionsRow1->indexOf(ui->btnAffectation), m_btnBarriere);
    connect(m_btnBarriere, &QPushButton::clicked, this, &GestionInterventions::afficherBarriere);

    m_pageBarriere = new QWidget;
    m_pageBarriere->setStyleSheet(
        "QFrame#carteBarriere { background: white; border: 1px solid #e5e7eb; border-radius: 10px; }"
        "QLabel#titreCarte { color: #6b7280; font-weight: 600; }");
    QVBoxLayout *vl = new QVBoxLayout(m_pageBarriere);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(10);

    // ---- En-tête : titre, état de la liaison, reconnexion, retour
    QHBoxLayout *haut = new QHBoxLayout;
    QLabel *titre = new QLabel(tr("Barrière de la caserne – départ du camion"));
    titre->setObjectName("lblParcoursTitle");
    m_lblArduinoEtat = new QLabel;
    QPushButton *reconnecter = new QPushButton(tr("Reconnecter"));
    reconnecter->setObjectName("btnRetourParcours");
    reconnecter->setCursor(Qt::PointingHandCursor);
    QPushButton *retour = new QPushButton(QString::fromUtf8("\xE2\x86\x90  ") + tr("Retour à la liste"));
    retour->setObjectName("btnRetourParcours");
    retour->setCursor(Qt::PointingHandCursor);
    haut->addWidget(titre);
    haut->addStretch(1);
    haut->addWidget(m_lblArduinoEtat);
    haut->addWidget(reconnecter);
    haut->addWidget(retour);
    vl->addLayout(haut);

    QLabel *aide = new QLabel(tr("Au clavier de la caserne : tapez le numéro de l'intervention, <b>*</b> pour effacer, "
                                 "<b>#</b> pour valider. Le départ est autorisé si l'intervention existe, a un véhicule "
                                 "et des employés affectés et est « En cours » ; son statut passe alors à « Terminée »."));
    aide->setObjectName("lblParcoursResume");
    aide->setWordWrap(true);
    aide->setTextFormat(Qt::RichText);
    vl->addWidget(aide);

    // ---- Deux cartes : saisie en direct / dernière décision
    QHBoxLayout *cartes = new QHBoxLayout;
    cartes->setSpacing(12);

    QFrame *carteSaisie = new QFrame;
    carteSaisie->setObjectName("carteBarriere");
    QVBoxLayout *cs = new QVBoxLayout(carteSaisie);
    QLabel *t1 = new QLabel(tr("Saisie au clavier (en direct)"));
    t1->setObjectName("titreCarte");
    m_lblSaisie = new QLabel(QString::fromUtf8("\xE2\x80\x94"));
    m_lblSaisie->setAlignment(Qt::AlignCenter);
    m_lblSaisie->setMinimumHeight(90);
    m_lblSaisie->setStyleSheet("font-family: Consolas, monospace; font-size: 44px; font-weight: 700; color: #1f2d3d;");
    cs->addWidget(t1);
    cs->addWidget(m_lblSaisie, 1);

    QFrame *carteDecision = new QFrame;
    carteDecision->setObjectName("carteBarriere");
    QVBoxLayout *cd = new QVBoxLayout(carteDecision);
    QLabel *t2 = new QLabel(tr("Dernière demande de départ"));
    t2->setObjectName("titreCarte");
    m_lblDecision = new QLabel(tr("Aucune demande pour l'instant"));
    m_lblDecision->setAlignment(Qt::AlignCenter);
    m_lblDecision->setMinimumHeight(50);
    m_lblDecision->setStyleSheet("font-size: 22px; font-weight: 700; color: #6b7280;");
    m_lblDetail = new QLabel;
    m_lblDetail->setWordWrap(true);
    m_lblDetail->setTextFormat(Qt::RichText);
    m_lblDetail->setAlignment(Qt::AlignCenter);
    cd->addWidget(t2);
    cd->addWidget(m_lblDecision);
    cd->addWidget(m_lblDetail, 1);

    cartes->addWidget(carteSaisie, 1);
    cartes->addWidget(carteDecision, 2);
    vl->addLayout(cartes);

    QLabel *t3 = new QLabel(tr("Journal"));
    t3->setObjectName("titreCarte");
    vl->addWidget(t3);
    m_journal = new QListWidget;
    m_journal->setSelectionMode(QAbstractItemView::NoSelection);
    vl->addWidget(m_journal, 1);

    ui->stackedMain->addWidget(m_pageBarriere);              // index 5
    connect(retour, &QPushButton::clicked, this, [this]() { montrerListe(); });

    // ---- Liaison série avec l'Arduino
    m_arduino = new ArduinoBarriere(this);
    connect(m_arduino, &ArduinoBarriere::etatConnexion, this, &GestionInterventions::barriereConnexion);
    connect(m_arduino, &ArduinoBarriere::saisieChangee, this, &GestionInterventions::barriereSaisie);
    connect(m_arduino, &ArduinoBarriere::demandeDepart, this, &GestionInterventions::barriereDemande);
    connect(m_arduino, &ArduinoBarriere::information,   this, &GestionInterventions::barriereJournal);
    connect(reconnecter, &QPushButton::clicked, this, [this]() {
        m_arduino->deconnecter();
        m_arduino->connecter();
    });
    barriereConnexion(false, QString());
    QTimer::singleShot(0, m_arduino, &ArduinoBarriere::connecter);
}

void GestionInterventions::afficherBarriere()
{
    if (m_mode != ModeListe || m_contexte == CtxSuppression)
        return;
    if (ui->stackedMain->currentIndex() == 5) {      // 2e clic : retour à la liste
        montrerListe();
        return;
    }
    masquerBandeau();
    ui->stackedMain->setCurrentIndex(5);
    majBoutons();
}

void GestionInterventions::barriereConnexion(bool connecte, const QString &port)
{
    if (connecte)
        m_lblArduinoEtat->setText(QString::fromUtf8("<span style='color:#15803d'>\xE2\x97\x8F</span> ")
                                  + tr("Arduino connecté (%1)").arg(port));
    else
        m_lblArduinoEtat->setText(QString::fromUtf8("<span style='color:#b91c1c'>\xE2\x97\x8F</span> ")
                                  + tr("Arduino déconnecté"));
    m_lblArduinoEtat->setTextFormat(Qt::RichText);
}

void GestionInterventions::barriereSaisie(const QString &saisie)
{
    m_lblSaisie->setText(saisie.isEmpty() ? QString::fromUtf8("\xE2\x80\x94") : saisie);
    // Dès qu'on tape au clavier de la caserne, la page s'affiche (sauf pendant une saisie dans l'application)
    if (!saisie.isEmpty() && ui->stackedMain->currentIndex() != 5
        && m_mode == ModeListe && (m_contexte == CtxAucun || m_contexte == CtxDetail))
        afficherBarriere();
}

void GestionInterventions::barriereDemande(int id)
{
    if (ui->stackedMain->currentIndex() != 5 && m_mode == ModeListe
        && (m_contexte == CtxAucun || m_contexte == CtxDetail))
        afficherBarriere();
    m_lblSaisie->setText(tr("n° %1").arg(id));
    m_lblDecision->setText(tr("Vérification…"));
    m_lblDecision->setStyleSheet("font-size: 22px; font-weight: 700; color: #6b7280;");
    barriereJournal(tr("Demande de départ reçue pour l'intervention n° %1.").arg(id));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    qApp->processEvents(QEventLoop::ExcludeUserInputEvents);   // affiche « Vérification… » tout de suite

    // Vérifications Oracle + mise à jour du statut AVANT de répondre à l'Arduino
    const DecisionDepart d = DepartCamion::traiter(id);
    m_arduino->envoyerReponse(d.autorise);
    QApplication::restoreOverrideCursor();

    m_lblDecision->setText(d.autorise ? QString::fromUtf8("\xE2\x9C\x94  ") + tr("DÉPART AUTORISÉ")
                                      : QString::fromUtf8("\xE2\x9C\x96  ") + tr("DÉPART REFUSÉ"));
    m_lblDecision->setStyleSheet(QString("font-size: 22px; font-weight: 700; color: %1;")
                                     .arg(d.autorise ? "#15803d" : "#b91c1c"));
    QString detail = tr("Intervention <b>n° %1</b><br>%2").arg(id).arg(d.raison.toHtmlEscaped());
    if (!d.statutAvant.isEmpty())
        detail += tr("<br>Statut : <b>%1</b>").arg(d.statutAvant)
                  + (d.statutApres != d.statutAvant ? QString::fromUtf8(" \xE2\x86\x92 <b>%1</b>").arg(d.statutApres)
                                                    : QString());
    if (d.vehicules || d.employes)
        detail += tr("<br>Véhicule(s) : %1 · Employé(s) : %2").arg(d.vehicules).arg(d.employes);
    m_lblDetail->setText(detail);
    barriereJournal((d.autorise ? tr("AUTORISE envoyé – ") : tr("REFUSE envoyé – ")) + d.raison);

    if (!m_arduino->estConnecte())
        barriereJournal(tr("Attention : l'Arduino n'est plus connecté, la réponse n'a pas pu être envoyée."));
    if (d.autorise)
        rafraichir();                                // la liste montre le nouveau statut « Terminée »
}

void GestionInterventions::barriereJournal(const QString &texte)
{
    m_journal->insertItem(0, QTime::currentTime().toString("HH:mm:ss") + "   " + texte);
    while (m_journal->count() > 200)
        delete m_journal->takeItem(m_journal->count() - 1);
}
