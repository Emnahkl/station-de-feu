#include "capteurflamme.h"
#include "intervention.h"
#include "../../core/portsarduino.h"

#include <QApplication>
#include <QColor>
#include <QComboBox>
#include <QFrame>
#include <QDebug>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSerialPortInfo>
#include <QSettings>
#include <QSqlError>
#include <QSqlQuery>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace {

// ---- Réglages de la maquette (doivent correspondre au programme Arduino) ----
const int  kBauds            = 9600;
const int  kAttenteReponseS  = 16;      // sans réponse : l'intervention reste « En attente »
const int  kDureePompeMs     = 600000;  // la pompe s'arrête seulement quand la flamme disparaît (secours : 10 min sans « FIN »)
const char *kAdresseDefaut   = "Rue de la Caserne, Ariana";
const char *kTypeIntervention = "Incendie";
const char *kGravite          = "Élevée";

QSettings reglages() { return QSettings("FireStation", "MaquetteFlamme"); }


const char *kStyleAlerte = R"CSS(
QDialog { background:#ffffff; }
#entete { background:#b91c1c; border-radius:10px; }
#titre  { color:white; font-size:20px; font-weight:700; }
#sous   { color:#fee2e2; font-size:13px; }
#fiche  { font-size:14px; color:#111827; }
#compte { font-size:13px; color:#b45309; font-weight:600; }
QPushButton { padding:10px 18px; border-radius:8px; font-size:14px; font-weight:600; }
#btnPomper { background:#2563eb; color:white; border:none; }
#btnPomper:disabled { background:#93c5fd; }
#btnIgnorer { background:#f3f4f6; color:#374151; border:1px solid #d1d5db; }
)CSS";

} // namespace

CapteurFlamme *CapteurFlamme::s_instance = nullptr;

CapteurFlamme *CapteurFlamme::instance() { return s_instance; }

CapteurFlamme::CapteurFlamme(QWidget *fenetre)
    : QObject(fenetre), m_fenetre(fenetre)
{
    s_instance = this;
    creerTableHistorique();

    m_port = new QSerialPort(this);
    connect(m_port, &QSerialPort::readyRead, this, &CapteurFlamme::lire);
    connect(m_port, &QSerialPort::errorOccurred, this, &CapteurFlamme::erreurPort);

    m_compte = new QTimer(this);
    m_compte->setInterval(1000);
    connect(m_compte, &QTimer::timeout, this, &CapteurFlamme::tic);

    // recherche / reconnexion automatique de la carte toutes les 3 s
    m_reconnexion = new QTimer(this);
    m_reconnexion->setInterval(3000);
    connect(m_reconnexion, &QTimer::timeout, this, &CapteurFlamme::essayerConnexion);
    m_reconnexion->start();

    // la carte ouverte doit dire « READY » (sinon c'est la barrière ou le lecteur RFID)
    m_verification = new QTimer(this);
    m_verification->setSingleShot(true);
    m_verification->setInterval(6000);
    connect(m_verification, &QTimer::timeout, this, [this]() {
        if (m_port->isOpen() && !m_verifie) {
            PortsArduino::identifier(m_port->portName(), PortsArduino::Inconnue);
            const QString p = m_port->portName();
            fermerPort();
            definirEtat(tr("Maquette : %1 ne répond pas comme la maquette flamme — recherche…").arg(p));
        }
    });
    definirEtat(tr("Maquette : recherche de la carte…"));
    QTimer::singleShot(500, this, &CapteurFlamme::essayerConnexion);
}

CapteurFlamme::~CapteurFlamme()
{
    fermerPort();
    if (m_dialog)
        m_dialog->deleteLater();
    if (s_instance == this)
        s_instance = nullptr;
}

bool CapteurFlamme::estConnecte() const { return m_port->isOpen(); }
QString CapteurFlamme::portActuel() const { return m_port->isOpen() ? m_port->portName() : QString(); }

QString CapteurFlamme::portChoisi() const { return reglages().value("port").toString(); }

void CapteurFlamme::choisirPort(const QString &nom)
{
    QSettings s = reglages();
    s.setValue("port", nom);
    if (m_port->isOpen())
        m_port->close();
    essayerConnexion();
}

QString CapteurFlamme::adresse() const
{
    return reglages().value("adresse", QString::fromUtf8(kAdresseDefaut)).toString();
}

void CapteurFlamme::setAdresse(const QString &a)
{
    QSettings s = reglages();
    s.setValue("adresse", a.simplified());
}

void CapteurFlamme::definirEtat(const QString &t)
{
    if (t == m_etat) return;
    m_etat = t;
    emit etatChange(t);
}

// ------------------------------------------------------------------ Port série
QString CapteurFlamme::chercherPort() const
{
    const QList<QSerialPortInfo> ports = QSerialPortInfo::availablePorts();
    const QString voulu = portChoisi();
    if (!voulu.isEmpty()) {
        for (const QSerialPortInfo &p : ports)
            if (p.portName() == voulu) return voulu;
        return QString();
    }
    // plusieurs cartes possibles (maquette, barrière, RFID) : on ne prend que la nôtre
    return PortsArduino::prochainPort(PortsArduino::Flamme);
}

void CapteurFlamme::fermerPort()
{
    if (m_verification)
        m_verification->stop();
    if (m_port->isOpen()) {
        PortsArduino::rendre(m_port->portName(), PortsArduino::Flamme);
        m_port->close();
    }
    m_tampon.clear();
    m_verifie = false;
}

void CapteurFlamme::essayerConnexion()
{
    if (m_port->isOpen())
        return;
    const QString nom = chercherPort();
    if (nom.isEmpty()) {
        definirEtat(portChoisi().isEmpty() ? tr("Maquette : aucune carte Arduino branchée")
                                           : tr("Maquette : port %1 introuvable").arg(portChoisi()));
        return;
    }
    m_port->setPortName(nom);
    m_port->setBaudRate(kBauds);
    m_port->setDataBits(QSerialPort::Data8);
    m_port->setParity(QSerialPort::NoParity);
    m_port->setStopBits(QSerialPort::OneStop);
    m_port->setFlowControl(QSerialPort::NoFlowControl);
    if (!m_port->open(QIODevice::ReadWrite)) {
        definirEtat(tr("Maquette : %1 occupé (fermez le moniteur série de l'IDE Arduino)").arg(nom));
        return;
    }
    PortsArduino::prendre(nom, PortsArduino::Flamme);
    m_port->setDataTerminalReady(true);
    m_tampon.clear();
    m_verifie = false;
    m_verification->start();
    definirEtat(tr("Maquette connectée (%1) — démarrage…").arg(nom));
}

void CapteurFlamme::erreurPort(QSerialPort::SerialPortError e)
{
    if (e == QSerialPort::NoError || e == QSerialPort::TimeoutError)
        return;
    if (e == QSerialPort::ResourceError || e == QSerialPort::PermissionError || e == QSerialPort::DeviceNotFoundError) {
        fermerPort();
        definirEtat(tr("Maquette débranchée — nouvelle tentative…"));
        if (m_idEnCours > 0 && m_pompeDemandee)
            surFin();                                   // le pompage avait été lancé
        else if (m_dialog)
            fermerAlerte();
    }
}

void CapteurFlamme::lire()
{
    m_tampon += m_port->readAll();
    int fin;
    while ((fin = m_tampon.indexOf('\n')) >= 0) {
        const QString ligne = QString::fromLatin1(m_tampon.left(fin)).trimmed();
        m_tampon.remove(0, fin + 1);
        if (!ligne.isEmpty())
            traiterLigne(ligne);
    }
    if (m_tampon.size() > 512)
        m_tampon.clear();
}

void CapteurFlamme::traiterLigne(const QString &ligne)
{
    qDebug() << "[Maquette]" << ligne;
    const QString l = ligne.toUpper();
    // quelle carte parle ? (plusieurs Arduino peuvent être branchés sur le PC)
    const PortsArduino::Carte carte = PortsArduino::carteDepuisLigne(l);
    if (carte != PortsArduino::Inconnue) {
        PortsArduino::identifier(m_port->portName(), carte);
        if (carte != PortsArduino::Flamme) {
            const QString p = m_port->portName();
            fermerPort();                                   // c'est la carte d'un autre module
            definirEtat(tr("Maquette : %1 est la carte « %2 » — recherche de la maquette…")
                            .arg(p, PortsArduino::nom(carte)));
            return;
        }
        if (!m_verifie) {
            m_verifie = true;
            m_verification->stop();
        }
    }
    if (!m_verifie)
        return;                                             // pas encore sûr que ce soit la maquette
    if (l.startsWith("READY") || l.startsWith("RELANCE")) {
        // La carte a redémarré (chute de tension au démarrage de la pompe) ou a déjà relancé
        // sans que « FIN » soit reçu : le pompage a été lancé, l'intervention est terminée.
        if (m_idEnCours > 0 && m_pompeDemandee)
            surFin();
        else if (m_idEnCours > 0)
            surTimeout();          // carte redémarrée pendant l'alerte : l'intervention reste « En attente »
        definirEtat(tr("Maquette (%1) : balayage 0° ↔ 180° en cours").arg(m_port->portName()));
    }
    else if (l.startsWith("FLAMME:"))
        surFlamme(l.mid(7).trimmed().toInt());
    else if (l.startsWith("POMPE"))
        surPompe();
    else if (l.startsWith("FIN"))
        surFin();
    else if (l.startsWith("TIMEOUT"))
        surTimeout();
}

void CapteurFlamme::pomper()
{
    if (!m_port->isOpen() || m_idEnCours < 0 || m_pompeDemandee)
        return;
    m_pompeDemandee = true;
    m_compte->stop();

    // 1) la maquette lance l'eau 5 s
    m_port->write("POMPER\n");
    m_port->flush();

    // 2) l'intervention passe TOUT DE SUITE à « Terminée » dans la base commune
    m_dejaTerminee = Intervention::terminer(m_idEnCours);
    if (m_dejaTerminee) {
        journal(m_idEnCours, m_angle, tr("Pomper : intervention terminée"));
        definirEtat(tr("💧 Pompage jusqu'à extinction — intervention n°%1 terminée").arg(m_idEnCours));
        if (m_lblCompte)
            m_lblCompte->setText(tr("✔ Intervention terminée — l'eau coule jusqu'à extinction de la flamme…"));
    } else {
        qDebug() << "Impossible de terminer l'intervention" << m_idEnCours << Intervention::derniereErreur();
        definirEtat(tr("Erreur base : intervention n°%1 non terminée (%2)")
                        .arg(m_idEnCours).arg(Intervention::derniereErreur()));
        if (m_lblCompte)
            m_lblCompte->setText(tr("⚠ La base a refusé le statut « Terminée » : %1")
                                     .arg(Intervention::derniereErreur()));
    }
    emit interventionsModifiees();

    if (m_btnPomper) {
        m_btnPomper->setEnabled(false);
        m_btnPomper->setText(tr("💧 Pompage en cours…"));
    }
    // sécurité : la fenêtre se ferme même si « FIN » n'arrive pas (carte redémarrée...)
    const int id = m_idEnCours;
    QTimer::singleShot(kDureePompeMs + 3000, this, [this, id]() {
        if (m_idEnCours == id && m_pompeDemandee)
            surFin();
    });
}

// ------------------------------------------------------------------ Événements
void CapteurFlamme::surFlamme(int angle)
{
    // une alerte précédente n'a pas reçu sa fin (message perdu) : on la clôt proprement d'abord
    if (m_idEnCours > 0) {
        if (m_pompeDemandee) surFin();
        else surTimeout();
    }
    m_angle = qBound(0, angle, 180);
    m_pompeDemandee = false;
    m_dejaTerminee = false;
    m_ignoree = false;
    m_idEnCours = creerIntervention();
    journal(m_idEnCours, m_angle, tr("Flamme détectée"));
    definirEtat(tr("🔥 Flamme détectée à %1° — intervention n°%2 en attente").arg(m_angle).arg(m_idEnCours));
    emit interventionsModifiees();
    ouvrirAlerte();
}

void CapteurFlamme::surPompe()
{
    journal(m_idEnCours, m_angle, tr("Pompage lancé"));
    definirEtat(tr("💧 Pompage en cours (angle %1°)").arg(m_angle));
}

void CapteurFlamme::surFin()
{
    const int id = m_idEnCours;
    if (id > 0) {
        if (!m_dejaTerminee && !Intervention::terminer(id)) {      // nouvel essai si le 1er a échoué
            qDebug() << "Impossible de terminer l'intervention" << id << Intervention::derniereErreur();
            definirEtat(tr("Erreur base : intervention n°%1 non terminée (%2)")
                            .arg(id).arg(Intervention::derniereErreur()));
        } else {
            journal(id, m_angle, tr("Pompe arrêtée — flamme éteinte"));
            definirEtat(tr("✔ Intervention n°%1 terminée — relance du balayage dans 4 s").arg(id));
        }
    }
    fermerAlerte();
    m_idEnCours = -1;
    m_dejaTerminee = false;
    emit interventionsModifiees();
}

void CapteurFlamme::surTimeout()
{
    if (m_idEnCours > 0 && !m_ignoree)
        journal(m_idEnCours, m_angle, tr("Sans réponse 16 s — reste en attente"));
    m_ignoree = false;
    definirEtat(tr("⏱ Alerte n°%1 non traitée : reste « En attente » — relance dans 4 s").arg(m_idEnCours));
    fermerAlerte();
    m_idEnCours = -1;
    emit interventionsModifiees();
}

// ------------------------------------------------------------------ Base de données
int CapteurFlamme::creerIntervention()
{
    const QString adr = adresse();
    Intervention::rechargerLocalites();
    int zone = 0;
    const QVector<int> possibles = Intervention::zonesDepuisAdresse(adr);
    if (!possibles.isEmpty())
        zone = possibles.first();
    else {
        const auto zones = Intervention::zones();
        if (!zones.isEmpty()) zone = zones.first().first;
    }
    Intervention it(0, QString::fromUtf8(kTypeIntervention), adr, QDate::currentDate(),
                    QTime::currentTime(), QString::fromUtf8(kGravite), QStringLiteral("En attente"), zone);
    if (!it.ajouter()) {
        qDebug() << "Création de l'intervention capteur impossible :" << Intervention::derniereErreur();
        definirEtat(tr("Erreur base : %1").arg(Intervention::derniereErreur()));
        return -1;
    }
    return it.getId();
}

bool CapteurFlamme::creerTableHistorique()
{
    QSqlQuery q;
    if (q.exec("SELECT COUNT(*) FROM USER_TABLES WHERE TABLE_NAME = 'HISTORIQUE_CAPTEUR'") && q.next()
        && q.value(0).toInt() > 0)
        return true;
    QSqlQuery c;
    const bool ok = c.exec("CREATE TABLE HISTORIQUE_CAPTEUR ("
                           " ID_HISTO NUMBER PRIMARY KEY,"
                           " ID_INTERVENTION NUMBER,"
                           " ANGLE NUMBER(3),"
                           " EVENEMENT VARCHAR2(80),"
                           " DATE_EVENEMENT DATE DEFAULT SYSDATE)");
    if (!ok)
        qDebug() << "HISTORIQUE_CAPTEUR :" << c.lastError().text();
    return ok;
}

void CapteurFlamme::journal(int idIntervention, int angle, const QString &evenement)
{
    QSqlQuery qid;
    int id = 1;
    if (qid.exec("SELECT NVL(MAX(ID_HISTO), 0) + 1 FROM HISTORIQUE_CAPTEUR") && qid.next())
        id = qid.value(0).toInt();
    QSqlQuery q;
    q.prepare("INSERT INTO HISTORIQUE_CAPTEUR (ID_HISTO, ID_INTERVENTION, ANGLE, EVENEMENT, DATE_EVENEMENT) "
              "VALUES (?, ?, ?, ?, SYSDATE)");
    q.addBindValue(id);
    q.addBindValue(idIntervention > 0 ? QVariant(idIntervention) : QVariant());
    q.addBindValue(angle);
    q.addBindValue(evenement.left(80));
    if (!q.exec())
        qDebug() << "Historique capteur :" << q.lastError().text();
}

QVector<EvenementCapteur> CapteurFlamme::historique(int max)
{
    QVector<EvenementCapteur> l;
    QSqlQuery q;
    q.prepare("SELECT * FROM (SELECT H.ID_HISTO, H.ID_INTERVENTION, H.ANGLE, H.EVENEMENT, "
              "TO_CHAR(H.DATE_EVENEMENT, 'YYYY-MM-DD HH24:MI:SS'), I.STATUT, I.ADRESSE "
              "FROM HISTORIQUE_CAPTEUR H LEFT JOIN INTERVENTION I ON I.ID_INTERVENTION = H.ID_INTERVENTION "
              "ORDER BY H.ID_HISTO DESC) WHERE ROWNUM <= :m");
    q.bindValue(":m", max);
    if (!q.exec()) {
        qDebug() << "Lecture historique capteur :" << q.lastError().text();
        return l;
    }
    while (q.next()) {
        EvenementCapteur e;
        e.id = q.value(0).toInt();
        e.idIntervention = q.value(1).toInt();
        e.angle = q.value(2).isNull() ? -1 : q.value(2).toInt();
        e.evenement = q.value(3).toString();
        e.quand = QDateTime::fromString(q.value(4).toString(), "yyyy-MM-dd HH:mm:ss");
        e.statut = q.value(5).toString();
        e.adresse = q.value(6).toString();
        l << e;
    }
    return l;
}

// ------------------------------------------------------------------ Fenêtre d'alerte
void CapteurFlamme::ouvrirAlerte()
{
    if (m_dialog) {
        m_dialog->close();
        m_dialog->deleteLater();
    }
    auto *d = new QDialog(m_fenetre);
    m_dialog = d;
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle(tr("ALERTE INCENDIE — maquette capteur de flamme"));
    d->setWindowFlags(d->windowFlags() | Qt::WindowStaysOnTopHint);
    d->setStyleSheet(kStyleAlerte);
    d->setMinimumWidth(520);

    auto *v = new QVBoxLayout(d);
    v->setContentsMargins(18, 18, 18, 18);
    v->setSpacing(14);

    auto *entete = new QFrame(d);
    entete->setObjectName("entete");
    auto *ve = new QVBoxLayout(entete);
    ve->setContentsMargins(16, 12, 16, 12);
    auto *titre = new QLabel(tr("🔥  Flamme détectée !"), entete);
    titre->setObjectName("titre");
    auto *sous = new QLabel(tr("Le capteur s'est arrêté à %1° — buzzer et LED en alerte").arg(m_angle), entete);
    sous->setObjectName("sous");
    ve->addWidget(titre);
    ve->addWidget(sous);
    v->addWidget(entete);

    const QDateTime maintenant = QDateTime::currentDateTime();
    auto *fiche = new QLabel(d);
    fiche->setObjectName("fiche");
    fiche->setTextFormat(Qt::RichText);
    fiche->setText(tr("<table cellspacing='6'>"
                      "<tr><td><b>Intervention</b></td><td>n°%1</td></tr>"
                      "<tr><td><b>Type</b></td><td>%2</td></tr>"
                      "<tr><td><b>Adresse</b></td><td>%3</td></tr>"
                      "<tr><td><b>Date</b></td><td>%4</td></tr>"
                      "<tr><td><b>Gravité</b></td><td><span style='color:#ea580c'><b>%5</b></span></td></tr>"
                      "<tr><td><b>Statut</b></td><td><span style='color:#b45309'><b>En attente</b></span></td></tr>"
                      "</table>")
                       .arg(m_idEnCours > 0 ? QString::number(m_idEnCours) : tr("(non enregistrée)"))
                       .arg(QString::fromUtf8(kTypeIntervention), adresse().toHtmlEscaped(),
                            maintenant.toString("dd/MM/yyyy  HH:mm:ss"), QString::fromUtf8(kGravite)));
    v->addWidget(fiche);

    m_restant = kAttenteReponseS;
    m_lblCompte = new QLabel(d);
    m_lblCompte->setObjectName("compte");
    m_lblCompte->setText(tr("Sans réponse dans %1 s, l'intervention reste « En attente ».").arg(m_restant));
    v->addWidget(m_lblCompte);

    auto *h = new QHBoxLayout;
    auto *ignorer = new QPushButton(tr("Ignorer"), d);
    ignorer->setObjectName("btnIgnorer");
    ignorer->setToolTip(tr("Ne pas intervenir : l'intervention reste « En attente »"));
    m_btnPomper = new QPushButton(tr("💧  Pomper / Intervenir"), d);
    m_btnPomper->setObjectName("btnPomper");
    m_btnPomper->setDefault(true);
    m_btnPomper->setCursor(Qt::PointingHandCursor);
    ignorer->setCursor(Qt::PointingHandCursor);
    h->addWidget(ignorer);
    h->addStretch();
    h->addWidget(m_btnPomper);
    v->addLayout(h);

    connect(m_btnPomper, &QPushButton::clicked, this, &CapteurFlamme::pomper);
    // « Ignorer » : l'intervention RESTE « En attente » (aucune modification dans la base)
    connect(ignorer, &QPushButton::clicked, this, [this, d]() {
        if (m_idEnCours > 0 && !m_pompeDemandee && !m_ignoree) {
            m_ignoree = true;
            journal(m_idEnCours, m_angle, tr("Alerte ignorée — reste en attente"));
            definirEtat(tr("Alerte n°%1 ignorée : reste « En attente »").arg(m_idEnCours));
            emit interventionsModifiees();
        }
        d->close();
    });
    connect(d, &QObject::destroyed, this, [this]() { m_lblCompte = nullptr; m_btnPomper = nullptr; });

    d->show();
    d->raise();
    d->activateWindow();
    m_compte->start();
}

void CapteurFlamme::tic()
{
    --m_restant;
    if (m_lblCompte && m_restant >= 0)
        m_lblCompte->setText(tr("Sans réponse dans %1 s, l'intervention reste « En attente ».").arg(m_restant));
    if (m_restant <= 0 && m_btnPomper)
        m_btnPomper->setEnabled(false);
    // sécurité : si la carte n'a pas envoyé TIMEOUT 3 s après la fin du délai
    if (m_restant <= -3 && !m_pompeDemandee && m_idEnCours > 0)
        surTimeout();
}

void CapteurFlamme::fermerAlerte()
{
    m_compte->stop();
    m_pompeDemandee = false;
    if (m_dialog)
        m_dialog->close();
}

// ------------------------------------------------------------------ Historique & réglages
void CapteurFlamme::afficherHistorique(QWidget *parent)
{
    QDialog d(parent);
    d.setWindowTitle(tr("Historique de la maquette capteur de flamme"));
    d.resize(920, 520);
    auto *v = new QVBoxLayout(&d);
    auto *info = new QLabel(tr("Toutes les détections de la maquette (base commune). "
                               "Une intervention terminée par pompage a le statut « Terminée »."), &d);
    info->setWordWrap(true);
    v->addWidget(info);

    auto *t = new QTableWidget(&d);
    t->setColumnCount(6);
    t->setHorizontalHeaderLabels({tr("Date et heure"), tr("Intervention"), tr("Angle"),
                                  tr("Événement"), tr("Statut actuel"), tr("Adresse")});
    t->verticalHeader()->setVisible(false);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setAlternatingRowColors(true);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    t->horizontalHeader()->setStretchLastSection(true);
    const QVector<EvenementCapteur> l = historique();
    t->setRowCount(l.size());
    for (int r = 0; r < l.size(); ++r) {
        const EvenementCapteur &e = l[r];
        const QStringList c = {e.quand.toString("dd/MM/yyyy HH:mm:ss"),
                               e.idIntervention > 0 ? QString("n°%1").arg(e.idIntervention) : QString("-"),
                               e.angle >= 0 ? QString("%1°").arg(e.angle) : QString("-"),
                               e.evenement, e.statut, e.adresse};
        for (int k = 0; k < c.size(); ++k) {
            auto *it = new QTableWidgetItem(c[k]);
            if (k == 3) {
                if (e.evenement.contains("terminée", Qt::CaseInsensitive)) it->setForeground(QColor("#15803d"));
                else if (e.evenement.contains("attente", Qt::CaseInsensitive)) it->setForeground(QColor("#b45309"));
                else if (e.evenement.contains("Flamme", Qt::CaseInsensitive)) it->setForeground(QColor("#b91c1c"));
            }
            t->setItem(r, k, it);
        }
    }
    v->addWidget(t, 1);
    auto *b = new QDialogButtonBox(QDialogButtonBox::Close, &d);
    connect(b, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    v->addWidget(b);
    d.exec();
}

void CapteurFlamme::afficherReglages(QWidget *parent)
{
    QDialog d(parent);
    d.setWindowTitle(tr("Réglages de la maquette"));
    d.setMinimumWidth(480);
    auto *f = new QFormLayout(&d);

    auto *etat = new QLabel(m_etat, &d);
    etat->setWordWrap(true);
    f->addRow(tr("État :"), etat);

    auto *port = new QComboBox(&d);
    port->addItem(tr("Détection automatique"), QString());
    for (const QSerialPortInfo &p : QSerialPortInfo::availablePorts())
        port->addItem(QString("%1 — %2").arg(p.portName(), p.description()), p.portName());
    const int idx = port->findData(portChoisi());
    port->setCurrentIndex(idx >= 0 ? idx : 0);
    f->addRow(tr("Port de la carte :"), port);

    auto *adr = new QLineEdit(adresse(), &d);
    adr->setPlaceholderText(QString::fromUtf8(kAdresseDefaut));
    f->addRow(tr("Adresse automatique :"), adr);
    auto *aide = new QLabel(tr("Format : [numéro] type de voie + nom, ville (ex. 12 Rue de la Liberté, Ariana). "
                               "La ville choisit la zone."), &d);
    aide->setWordWrap(true);
    aide->setStyleSheet("color:#6b7280");
    f->addRow(QString(), aide);

    auto *b = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &d);
    f->addRow(b);
    connect(b, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    connect(b, &QDialogButtonBox::accepted, &d, [&]() {
        const QString e = Intervention::erreurAdresse(adr->text());
        if (!e.isEmpty()) {
            QMessageBox::warning(&d, tr("Adresse"), e);
            return;
        }
        d.accept();
    });
    if (d.exec() != QDialog::Accepted)
        return;
    setAdresse(adr->text());
    if (port->currentData().toString() != portChoisi())
        choisirPort(port->currentData().toString());
}
