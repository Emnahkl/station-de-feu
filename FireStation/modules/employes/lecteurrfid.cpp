#include "lecteurrfid.h"
#include "../../core/portsarduino.h"

#include <QComboBox>
#include <QDebug>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QTableWidget>
#include <QTime>
#include <QTimer>
#include <QVBoxLayout>

LecteurRfid *LecteurRfid::s_instance = nullptr;

namespace {

const int kBauds = 9600;

// « En service » / « en Service » / « EN SERVICE » -> « en service » (sans accents)
QString cle(const QString &s)
{
    const QString d = s.normalized(QString::NormalizationForm_D);
    QString r;
    for (const QChar c : d)
        if (c.category() != QChar::Mark_NonSpacing)
            r += c.toLower();
    return r.simplified();
}

bool executer(QSqlQuery &q)
{
    if (!q.exec()) {
        qDebug() << "RFID - erreur SQL :" << q.lastError().text();
        return false;
    }
    return true;
}

// Interventions NON terminées sur lesquelles l'employé est déjà affecté
QStringList interventionsActives(int idEmploye)
{
    QStringList l;
    QSqlQuery q;
    q.prepare("SELECT PU.ID_INTERVENTION, I.STATUT FROM PARTICIPER_UTILISER PU "
              "JOIN INTERVENTION I ON I.ID_INTERVENTION = PU.ID_INTERVENTION WHERE PU.ID_EMPLOYE = :id");
    q.bindValue(":id", idEmploye);
    if (!q.exec())
        return l;                                   // table absente : personne n'est affecté
    while (q.next()) {
        const QString n = q.value(0).toString();
        if (!cle(q.value(1).toString()).startsWith("termin") && !l.contains(n))
            l << n;
    }
    return l;
}

// Disponibilité d'un employé : « En service » et pas engagé ailleurs
void evaluer(ResultatBadge &r)
{
    const QString st = r.statut.trimmed().isEmpty() ? QStringLiteral("En service") : r.statut.trimmed();
    if (!cle(st).startsWith("en service")) {
        r.disponible = false;
        r.detail = QObject::tr("Non disponible : %1").arg(st);
        return;
    }
    const QStringList occ = interventionsActives(r.idEmploye);
    if (!occ.isEmpty()) {
        r.disponible = false;
        r.detail = QObject::tr("Présent, mais occupé – intervention n° %1").arg(occ.join(", "));
        return;
    }
    r.disponible = true;
    r.detail = QObject::tr("Présent et disponible");
}

QString etoiles(int g) { return g > 0 ? QString(qBound(1, g, 5), QChar(0x2605)) : QString("—"); }

const char *kStylePage = R"CSS(
QWidget#pageRfid { background: transparent; }
QFrame#carteRfid { background: white; border: 1px solid #e5e7eb; border-radius: 10px; }
QLabel#titreRfid { font-size: 18px; font-weight: 700; color: #1f2937; }
QLabel#sousTitre { color: #6b7280; font-weight: 600; }
QPushButton#btnRfid { background: #b91c1c; color: white; border: none; border-radius: 8px; padding: 8px 16px; font-weight: 700; }
QPushButton#btnRfid:hover { background: #991b1b; }
QPushButton#btnRfid:disabled { background: #fca5a5; }
QPushButton#btnRfidSec { background: white; color: #1f2937; border: 1px solid #cfd4da; border-radius: 8px; padding: 8px 16px; font-weight: 600; }
QPushButton#btnRfidSec:hover { background: #f3f4f6; }
QComboBox { background: white; border: 1px solid #cfd4da; border-radius: 6px; padding: 6px 10px; min-width: 240px; }
QTableWidget { background: white; border: none; }
QHeaderView::section { background: #1f2d3d; color: white; font-weight: bold; padding: 6px; border: none; }
)CSS";

} // namespace

// =====================================================================================
//  LecteurRfid : liaison série avec l'Arduino du lecteur de badges
// =====================================================================================
LecteurRfid *LecteurRfid::instance() { return s_instance; }

LecteurRfid::LecteurRfid(QObject *parent) : QObject(parent)
{
    s_instance = this;
    creerTables();

    m_port = new QSerialPort(this);
    connect(m_port, &QSerialPort::readyRead, this, &LecteurRfid::lire);
    connect(m_port, &QSerialPort::errorOccurred, this, &LecteurRfid::erreurPort);

    m_reconnexion = new QTimer(this);
    m_reconnexion->setInterval(3000);
    connect(m_reconnexion, &QTimer::timeout, this, &LecteurRfid::essayerConnexion);
    m_reconnexion->start();

    m_verification = new QTimer(this);              // la carte doit dire « RFID_PRET »
    m_verification->setSingleShot(true);
    m_verification->setInterval(6000);
    connect(m_verification, &QTimer::timeout, this, [this]() {
        if (m_port->isOpen() && !m_verifie) {
            const QString p = m_port->portName();
            PortsArduino::identifier(p, PortsArduino::Inconnue);
            fermerPort();
            definirEtat(tr("Lecteur RFID : %1 ne répond pas (pas de « RFID_PRET ») — recherche…").arg(p));
        }
    });
    definirEtat(tr("Lecteur RFID : recherche de la carte…"));
    QTimer::singleShot(1500, this, &LecteurRfid::essayerConnexion);   // après la maquette flamme
}

LecteurRfid::~LecteurRfid()
{
    fermerPort();
    if (s_instance == this)
        s_instance = nullptr;
}

bool LecteurRfid::estConnecte() const { return m_port->isOpen() && m_verifie; }

void LecteurRfid::definirEtat(const QString &t)
{
    if (t == m_etat) return;
    m_etat = t;
    emit etatChange(t);
}

void LecteurRfid::fermerPort()
{
    if (m_verification) m_verification->stop();
    if (m_port->isOpen()) {
        PortsArduino::rendre(m_port->portName(), PortsArduino::Rfid);
        m_port->close();
    }
    m_tampon.clear();
    m_verifie = false;
}

void LecteurRfid::essayerConnexion()
{
    if (m_port->isOpen())
        return;
    const QString nom = PortsArduino::prochainPort(PortsArduino::Rfid);
    if (nom.isEmpty()) {
        definirEtat(tr("Lecteur RFID : aucune carte branchée"));
        return;
    }
    m_port->setPortName(nom);
    m_port->setBaudRate(kBauds);
    m_port->setDataBits(QSerialPort::Data8);
    m_port->setParity(QSerialPort::NoParity);
    m_port->setStopBits(QSerialPort::OneStop);
    m_port->setFlowControl(QSerialPort::NoFlowControl);
    if (!m_port->open(QIODevice::ReadWrite)) {
        definirEtat(tr("Lecteur RFID : %1 occupé (fermez le moniteur série de l'IDE Arduino)").arg(nom));
        return;
    }
    PortsArduino::prendre(nom, PortsArduino::Rfid);
    m_port->setDataTerminalReady(true);              // la carte redémarre et envoie « RFID_PRET »
    m_tampon.clear();
    m_verifie = false;
    m_verification->start();
    definirEtat(tr("Lecteur RFID : %1 ouvert — démarrage…").arg(nom));
}

void LecteurRfid::erreurPort(QSerialPort::SerialPortError e)
{
    if (e == QSerialPort::ResourceError || e == QSerialPort::DeviceNotFoundError || e == QSerialPort::PermissionError) {
        if (m_port->isOpen()) {
            fermerPort();
            definirEtat(tr("Lecteur RFID débranché — nouvelle tentative…"));
        }
    }
}

void LecteurRfid::lire()
{
    m_tampon += m_port->readAll();
    int fin;
    while ((fin = m_tampon.indexOf('\n')) >= 0) {
        const QString ligne = QString::fromLatin1(m_tampon.left(fin)).trimmed();
        m_tampon.remove(0, fin + 1);
        if (!ligne.isEmpty())
            traiterLigne(ligne);
    }
    if (m_tampon.size() > 256)
        m_tampon.clear();
}

void LecteurRfid::traiterLigne(const QString &ligne)
{
    qDebug() << "[RFID]" << ligne;
    const PortsArduino::Carte carte = PortsArduino::carteDepuisLigne(ligne);
    if (carte != PortsArduino::Inconnue) {
        PortsArduino::identifier(m_port->portName(), carte);
        if (carte != PortsArduino::Rfid) {                       // maquette flamme ou barrière
            const QString p = m_port->portName();
            fermerPort();
            definirEtat(tr("Lecteur RFID : %1 est la carte « %2 » — recherche du lecteur…")
                            .arg(p, PortsArduino::nom(carte)));
            return;
        }
        if (!m_verifie) {
            m_verifie = true;
            m_verification->stop();
            definirEtat(tr("Lecteur RFID connecté (%1) : présentez un badge").arg(m_port->portName()));
        }
    }
    if (!m_verifie)
        return;
    const QString l = ligne.toUpper();
    if (l.startsWith("UID:"))
        traiterUid(l.mid(4).remove(' ').trimmed());
}

void LecteurRfid::repondre(const QString &l1, const QString &l2, bool vert)
{
    if (!m_port->isOpen())
        return;
    const QString msg = QString("LCD:%1|%2|%3\n").arg(texteLcd(l1), texteLcd(l2), vert ? "V" : "R");
    m_port->write(msg.toLatin1());
    m_port->flush();
}

void LecteurRfid::armerAssociation(int idEmploye, const QString &nom)
{
    m_idAssociation = idEmploye;
    m_nomAssociation = nom;
    emit journal(tr("Présentez maintenant le badge à associer à %1…").arg(nom));
}

void LecteurRfid::annulerAssociation()
{
    if (m_idAssociation > 0)
        emit journal(tr("Association annulée."));
    m_idAssociation = -1;
    m_nomAssociation.clear();
}

void LecteurRfid::traiterUid(const QString &uid)
{
    static const QRegularExpression hex("^[0-9A-F]{4,20}$");
    if (!hex.match(uid).hasMatch()) {
        repondre(tr("BADGE ILLISIBLE"), tr("REESSAYER"), false);
        return;
    }

    // ---- mode association : ce badge devient celui de l'employé choisi
    if (m_idAssociation > 0) {
        const int id = m_idAssociation;
        const QString nom = m_nomAssociation;
        m_idAssociation = -1;
        m_nomAssociation.clear();
        QString err;
        if (associer(uid, id, &err)) {
            repondre(tr("BADGE ASSOCIE"), nom, true);
            emit journal(tr("Badge %1 associé à %2.").arg(uid, nom));
            emit badgesModifies();
        } else {
            repondre(tr("ERREUR BASE"), tr("ASSOCIATION"), false);
            emit journal(tr("Association impossible : %1").arg(err));
        }
        return;
    }

    // ---- vérification : qui est-ce ? présent et disponible ?
    ResultatBadge r = verifier(uid);
    if (r.idEmploye < 0) {
        repondre(tr("BADGE INCONNU"), uid, false);
    } else if (r.disponible) {
        repondre(r.nom, tr("DISPONIBLE"), true);
    } else if (r.detail.contains(tr("occupé"), Qt::CaseInsensitive)) {
        const QString n = r.detail.section(QString::fromUtf8("n° "), 1);
        repondre(r.nom, tr("OCCUPE INT %1").arg(n), false);
    } else {
        repondre(r.nom, r.statut, false);              // ex. « EN PAUSE », « EN FORMATION »
    }
    enregistrerPassage(r);
    emit journal(QString("%1 — %2 — %3").arg(uid, r.idEmploye < 0 ? tr("badge inconnu") : r.nom, r.detail));
    emit badgeLu(r);
}

// ------------------------------------------------------------------ Base de données
bool LecteurRfid::creerTables()
{
    auto existe = [](const QString &t) {
        QSqlQuery q;
        q.prepare("SELECT COUNT(*) FROM USER_TABLES WHERE TABLE_NAME = :t");
        q.bindValue(":t", t);
        return q.exec() && q.next() && q.value(0).toInt() > 0;
    };
    bool ok = true;
    if (!existe("BADGE_RFID")) {
        QSqlQuery q;
        ok &= q.exec("CREATE TABLE BADGE_RFID ("
                     " BADGE_UID VARCHAR2(20) PRIMARY KEY,"
                     " ID_EMPLOYE NUMBER NOT NULL,"
                     " DATE_ASSOCIATION DATE DEFAULT SYSDATE)");
        if (!ok) qDebug() << "BADGE_RFID :" << q.lastError().text();
    }
    if (!existe("PRESENCE_RFID")) {
        QSqlQuery q;
        const bool c = q.exec("CREATE TABLE PRESENCE_RFID ("
                              " ID_PRESENCE NUMBER PRIMARY KEY,"
                              " BADGE_UID VARCHAR2(20),"
                              " ID_EMPLOYE NUMBER,"
                              " DATE_SCAN DATE DEFAULT SYSDATE,"
                              " RESULTAT VARCHAR2(80))");
        if (!c) qDebug() << "PRESENCE_RFID :" << q.lastError().text();
        ok &= c;
    }
    return ok;
}

ResultatBadge LecteurRfid::verifier(const QString &uid)
{
    ResultatBadge r;
    r.uid = uid;
    r.quand = QDateTime::currentDateTime();
    QSqlQuery q;
    q.prepare("SELECT E.ID_EMPLOYE, E.NOM, E.PRENOM, E.GRADE, E.SPECIALITE, E.STATUT "
              "FROM BADGE_RFID B JOIN EMPLOYE E ON E.ID_EMPLOYE = B.ID_EMPLOYE WHERE B.BADGE_UID = :u");
    q.bindValue(":u", uid);
    if (!executer(q)) {
        r.detail = QObject::tr("Erreur de la base : %1").arg(q.lastError().text());
        return r;
    }
    if (!q.next()) {
        r.detail = QObject::tr("Badge inconnu : associez-le à un employé");
        return r;
    }
    r.idEmploye = q.value(0).toInt();
    r.nom = (q.value(1).toString() + " " + q.value(2).toString()).simplified();
    r.grade = q.value(3).toInt();
    r.specialite = q.value(4).toString();
    r.statut = q.value(5).toString();
    evaluer(r);
    return r;
}

bool LecteurRfid::associer(const QString &uid, int idEmploye, QString *erreur)
{
    // un badge = un employé ; un employé = un badge (l'ancien est remplacé)
    QSqlQuery d1;
    d1.prepare("DELETE FROM BADGE_RFID WHERE BADGE_UID = :u OR ID_EMPLOYE = :id");
    d1.bindValue(":u", uid);
    d1.bindValue(":id", idEmploye);
    if (!executer(d1)) {
        if (erreur) *erreur = d1.lastError().text();
        return false;
    }
    QSqlQuery q;
    q.prepare("INSERT INTO BADGE_RFID (BADGE_UID, ID_EMPLOYE, DATE_ASSOCIATION) VALUES (:u, :id, SYSDATE)");
    q.bindValue(":u", uid);
    q.bindValue(":id", idEmploye);
    if (!executer(q)) {
        if (erreur) *erreur = q.lastError().text();
        return false;
    }
    return true;
}

bool LecteurRfid::retirerBadges(int idEmploye)
{
    QSqlQuery q;
    q.prepare("DELETE FROM BADGE_RFID WHERE ID_EMPLOYE = :id");
    q.bindValue(":id", idEmploye);
    return executer(q);
}

void LecteurRfid::enregistrerPassage(const ResultatBadge &r)
{
    QSqlQuery qid;
    int id = 1;
    if (qid.exec("SELECT NVL(MAX(ID_PRESENCE), 0) + 1 FROM PRESENCE_RFID") && qid.next())
        id = qid.value(0).toInt();
    QSqlQuery q;
    q.prepare("INSERT INTO PRESENCE_RFID (ID_PRESENCE, BADGE_UID, ID_EMPLOYE, DATE_SCAN, RESULTAT) "
              "VALUES (?, ?, ?, SYSDATE, ?)");
    q.addBindValue(id);
    q.addBindValue(r.uid);
    q.addBindValue(r.idEmploye > 0 ? QVariant(r.idEmploye) : QVariant());
    q.addBindValue(r.detail.left(80));
    executer(q);
}

QVector<BadgeAssocie> LecteurRfid::badges()
{
    QVector<BadgeAssocie> l;
    QSqlQuery q;
    q.prepare("SELECT B.BADGE_UID, B.ID_EMPLOYE, E.NOM || ' ' || E.PRENOM, "
              "TO_CHAR(B.DATE_ASSOCIATION, 'DD/MM/YYYY HH24:MI') "
              "FROM BADGE_RFID B LEFT JOIN EMPLOYE E ON E.ID_EMPLOYE = B.ID_EMPLOYE ORDER BY 3");
    if (!executer(q))
        return l;
    while (q.next()) {
        BadgeAssocie b;
        b.uid = q.value(0).toString();
        b.idEmploye = q.value(1).toInt();
        b.nom = q.value(2).toString().simplified();
        b.depuis = q.value(3).toString();
        l << b;
    }
    return l;
}

QVector<PresenceJour> LecteurRfid::presencesDuJour()
{
    QVector<PresenceJour> l;
    QSqlQuery q;
    q.prepare("SELECT P.ID_EMPLOYE, MAX(E.NOM || ' ' || E.PRENOM), MAX(E.GRADE), MAX(E.STATUT), "
              "TO_CHAR(MIN(P.DATE_SCAN), 'HH24:MI'), TO_CHAR(MAX(P.DATE_SCAN), 'HH24:MI'), COUNT(*) "
              "FROM PRESENCE_RFID P JOIN EMPLOYE E ON E.ID_EMPLOYE = P.ID_EMPLOYE "
              "WHERE TRUNC(P.DATE_SCAN) = TRUNC(SYSDATE) GROUP BY P.ID_EMPLOYE ORDER BY 6 DESC");
    if (!executer(q))
        return l;
    while (q.next()) {
        PresenceJour p;
        p.idEmploye = q.value(0).toInt();
        p.nom = q.value(1).toString().simplified();
        p.grade = q.value(2).toInt();
        p.premier = q.value(4).toString();
        p.dernier = q.value(5).toString();
        p.passages = q.value(6).toInt();
        ResultatBadge r;                              // disponibilité à cet instant
        r.idEmploye = p.idEmploye;
        r.statut = q.value(3).toString();
        evaluer(r);
        p.disponible = r.disponible;
        p.detail = r.detail;
        l << p;
    }
    return l;
}

QString LecteurRfid::texteLcd(const QString &s)
{
    const QString d = s.normalized(QString::NormalizationForm_D);
    QString r;
    for (const QChar c : d) {
        if (c.category() == QChar::Mark_NonSpacing)
            continue;                                 // accents retirés (l'écran ne les affiche pas)
        const QChar u = c.toUpper();
        if ((u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || QString(" .:-/").contains(u))
            r += u;
        else if (u == QChar(0x2013) || u == QChar(0x2014))
            r += '-';
    }
    return r.simplified().left(16);
}

// =====================================================================================
//  Page « Badges RFID » (module Employés)
// =====================================================================================
PageBadgesRfid::PageBadgesRfid(int idEmployeSelectionne, QWidget *parent) : QWidget(parent)
{
    setObjectName("pageRfid");
    setStyleSheet(kStylePage);
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(4, 4, 4, 4);
    v->setSpacing(10);

    // ---- en-tête
    auto *haut = new QHBoxLayout;
    auto *titre = new QLabel(tr("Badges RFID – présence et disponibilité des pompiers"));
    titre->setObjectName("titreRfid");
    m_lblEtat = new QLabel;
    auto *btnRetour = new QPushButton(QString::fromUtf8("\xE2\x86\x90  ") + tr("Retour à la liste"));
    btnRetour->setObjectName("btnRfidSec");
    btnRetour->setCursor(Qt::PointingHandCursor);
    haut->addWidget(titre);
    haut->addStretch(1);
    haut->addWidget(m_lblEtat);
    haut->addWidget(btnRetour);
    v->addLayout(haut);
    connect(btnRetour, &QPushButton::clicked, this, &PageBadgesRfid::retour);

    // ---- carte 1 : dernier badge   |   carte 2 : association
    auto *cartes = new QHBoxLayout;
    cartes->setSpacing(12);

    auto *c1 = new QFrame;
    c1->setObjectName("carteRfid");
    auto *v1 = new QVBoxLayout(c1);
    auto *t1 = new QLabel(tr("Dernier badge présenté"));
    t1->setObjectName("sousTitre");
    m_lblNom = new QLabel(tr("En attente d'un badge…"));
    m_lblNom->setStyleSheet("font-size: 22px; font-weight: 700; color: #6b7280;");
    m_lblDetail = new QLabel;
    m_lblDetail->setWordWrap(true);
    m_lblDetail->setStyleSheet("font-size: 15px; font-weight: 600;");
    m_lblUid = new QLabel;
    m_lblUid->setStyleSheet("color: #6b7280; font-family: Consolas, monospace;");
    v1->addWidget(t1);
    v1->addWidget(m_lblNom);
    v1->addWidget(m_lblDetail);
    v1->addWidget(m_lblUid);
    v1->addStretch(1);

    auto *c2 = new QFrame;
    c2->setObjectName("carteRfid");
    auto *v2 = new QVBoxLayout(c2);
    auto *t2 = new QLabel(tr("Associer un badge à un employé"));
    t2->setObjectName("sousTitre");
    m_comboEmploye = new QComboBox;
    auto *ligneBoutons = new QHBoxLayout;
    m_btnAssocier = new QPushButton(tr("Associer le prochain badge"));
    m_btnAssocier->setObjectName("btnRfid");
    m_btnAssocier->setCursor(Qt::PointingHandCursor);
    auto *btnRetirer = new QPushButton(tr("Retirer son badge"));
    btnRetirer->setObjectName("btnRfidSec");
    btnRetirer->setCursor(Qt::PointingHandCursor);
    ligneBoutons->addWidget(m_btnAssocier);
    ligneBoutons->addWidget(btnRetirer);
    ligneBoutons->addStretch(1);
    m_lblAssociation = new QLabel(tr("1. Choisissez l'employé   2. « Associer le prochain badge »   3. Présentez le badge."));
    m_lblAssociation->setWordWrap(true);
    m_lblAssociation->setStyleSheet("color: #6b7280;");
    m_tableBadges = new QTableWidget(0, 3);
    m_tableBadges->setHorizontalHeaderLabels({tr("Badge (UID)"), tr("Employé"), tr("Depuis")});
    m_tableBadges->verticalHeader()->setVisible(false);
    m_tableBadges->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tableBadges->setSelectionMode(QAbstractItemView::NoSelection);
    m_tableBadges->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_tableBadges->horizontalHeader()->setStretchLastSection(true);
    m_tableBadges->setMaximumHeight(170);
    v2->addWidget(t2);
    v2->addWidget(m_comboEmploye);
    v2->addLayout(ligneBoutons);
    v2->addWidget(m_lblAssociation);
    v2->addWidget(m_tableBadges);

    cartes->addWidget(c1, 1);
    cartes->addWidget(c2, 1);
    v->addLayout(cartes);

    // ---- présents aujourd'hui + journal
    auto *bas = new QHBoxLayout;
    bas->setSpacing(12);
    auto *c3 = new QFrame;
    c3->setObjectName("carteRfid");
    auto *v3 = new QVBoxLayout(c3);
    auto *t3 = new QLabel(tr("Présents aujourd'hui (badge passé) – disponibles pour une affectation"));
    t3->setObjectName("sousTitre");
    m_tablePresences = new QTableWidget(0, 6);
    m_tablePresences->setHorizontalHeaderLabels({tr("Employé"), tr("Grade"), tr("1er passage"),
                                                 tr("Dernier"), tr("Passages"), tr("Disponibilité")});
    m_tablePresences->verticalHeader()->setVisible(false);
    m_tablePresences->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tablePresences->setSelectionMode(QAbstractItemView::NoSelection);
    m_tablePresences->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_tablePresences->horizontalHeader()->setStretchLastSection(true);
    v3->addWidget(t3);
    v3->addWidget(m_tablePresences, 1);

    auto *c4 = new QFrame;
    c4->setObjectName("carteRfid");
    auto *v4 = new QVBoxLayout(c4);
    auto *t4 = new QLabel(tr("Journal"));
    t4->setObjectName("sousTitre");
    m_journal = new QListWidget;
    m_journal->setSelectionMode(QAbstractItemView::NoSelection);
    v4->addWidget(t4);
    v4->addWidget(m_journal, 1);

    bas->addWidget(c3, 3);
    bas->addWidget(c4, 2);
    v->addLayout(bas, 1);

    // ---- données
    remplirEmployes(idEmployeSelectionne);
    rafraichirBadges();
    rafraichirPresences();

    LecteurRfid *lr = LecteurRfid::instance();
    auto majEtat = [this](const QString &t) {
        const bool ok = LecteurRfid::instance() && LecteurRfid::instance()->estConnecte();
        m_lblEtat->setText(QString("<span style='color:%1'>\xE2\x97\x8F</span> %2")
                               .arg(ok ? "#15803d" : "#b91c1c", t.toHtmlEscaped()));
    };
    m_lblEtat->setTextFormat(Qt::RichText);
    majEtat(lr ? lr->etat() : tr("Lecteur RFID non démarré"));
    if (lr) {
        connect(lr, &LecteurRfid::etatChange, this, majEtat);
        connect(lr, &LecteurRfid::journal, this, &PageBadgesRfid::ajouterJournal);
        connect(lr, &LecteurRfid::badgeLu, this, [this](const ResultatBadge &r) {
            afficherResultat(r);
            rafraichirPresences();
        });
        connect(lr, &LecteurRfid::badgesModifies, this, [this]() {
            m_btnAssocier->setEnabled(true);
            m_btnAssocier->setText(tr("Associer le prochain badge"));
            m_lblAssociation->setText(tr("Badge associé. Vous pouvez en associer un autre."));
            rafraichirBadges();
        });
    }

    connect(m_btnAssocier, &QPushButton::clicked, this, [this]() {
        LecteurRfid *l = LecteurRfid::instance();
        const int id = m_comboEmploye->currentData().toInt();
        if (!l || id <= 0)
            return;
        if (!l->estConnecte()) {
            QMessageBox::warning(this, tr("Badges RFID"),
                                 tr("Le lecteur RFID n'est pas connecté : branchez l'Arduino du lecteur en USB."));
            return;
        }
        if (l->associationEnCours()) {                 // 2e clic = annuler
            l->annulerAssociation();
            m_btnAssocier->setText(tr("Associer le prochain badge"));
            m_lblAssociation->setText(tr("Association annulée."));
            return;
        }
        const QString nom = m_comboEmploye->currentText().section(QString::fromUtf8("  ·  "), 0, 0);
        l->armerAssociation(id, nom);
        m_btnAssocier->setText(tr("Annuler (en attente du badge…)"));
        m_lblAssociation->setText(tr("Présentez maintenant le badge de <b>%1</b> devant le lecteur.").arg(nom.toHtmlEscaped()));
    });
    connect(btnRetirer, &QPushButton::clicked, this, [this]() {
        const int id = m_comboEmploye->currentData().toInt();
        if (id <= 0) return;
        if (QMessageBox::question(this, tr("Badges RFID"),
                                  tr("Retirer le badge de %1 ?").arg(m_comboEmploye->currentText()))
                != QMessageBox::Yes)
            return;
        if (LecteurRfid::retirerBadges(id)) {
            ajouterJournal(tr("Badge retiré : %1").arg(m_comboEmploye->currentText()));
            rafraichirBadges();
        }
    });
    connect(this, &QObject::destroyed, []() {          // page fermée : plus d'association en attente
        if (LecteurRfid::instance()) LecteurRfid::instance()->annulerAssociation();
    });
}

void PageBadgesRfid::remplirEmployes(int idSelection)
{
    m_comboEmploye->clear();
    QSqlQuery q;
    if (q.exec("SELECT ID_EMPLOYE, NOM, PRENOM, GRADE, STATUT FROM EMPLOYE ORDER BY NOM, PRENOM")) {
        while (q.next()) {
            const QString nom = (q.value(1).toString() + " " + q.value(2).toString()).simplified();
            m_comboEmploye->addItem(QString("%1  ·  %2  ·  %3").arg(nom, etoiles(q.value(3).toInt()),
                                                                   q.value(4).toString()),
                                    q.value(0).toInt());
        }
    }
    const int i = m_comboEmploye->findData(idSelection);
    if (i >= 0)
        m_comboEmploye->setCurrentIndex(i);
}

void PageBadgesRfid::rafraichirBadges()
{
    const QVector<BadgeAssocie> l = LecteurRfid::badges();
    m_tableBadges->setRowCount(l.size());
    for (int r = 0; r < l.size(); ++r) {
        m_tableBadges->setItem(r, 0, new QTableWidgetItem(l[r].uid));
        m_tableBadges->setItem(r, 1, new QTableWidgetItem(l[r].nom.isEmpty() ? tr("(employé supprimé)") : l[r].nom));
        m_tableBadges->setItem(r, 2, new QTableWidgetItem(l[r].depuis));
    }
}

void PageBadgesRfid::rafraichirPresences()
{
    const QVector<PresenceJour> l = LecteurRfid::presencesDuJour();
    m_tablePresences->setRowCount(l.size());
    for (int r = 0; r < l.size(); ++r) {
        const PresenceJour &p = l[r];
        const QStringList v = {p.nom, etoiles(p.grade), p.premier, p.dernier, QString::number(p.passages), p.detail};
        for (int c = 0; c < v.size(); ++c) {
            auto *it = new QTableWidgetItem(v[c]);
            if (c == 5) {
                it->setForeground(QColor(p.disponible ? "#15803d" : "#b91c1c"));
                QFont f = it->font();
                f.setBold(true);
                it->setFont(f);
            }
            m_tablePresences->setItem(r, c, it);
        }
    }
}

void PageBadgesRfid::afficherResultat(const ResultatBadge &r)
{
    const QString couleur = r.idEmploye < 0 ? "#b91c1c" : (r.disponible ? "#15803d" : "#d97706");
    m_lblNom->setText(r.idEmploye < 0 ? tr("Badge inconnu") : r.nom);
    m_lblNom->setStyleSheet(QString("font-size: 22px; font-weight: 700; color: %1;").arg(couleur));
    QString d = (r.disponible ? QString::fromUtf8("\xE2\x9C\x94  ") : QString::fromUtf8("\xE2\x9C\x96  ")) + r.detail;
    if (r.idEmploye > 0)
        d += "\n" + tr("Grade %1  ·  %2  ·  statut : %3").arg(etoiles(r.grade), r.specialite, r.statut);
    m_lblDetail->setText(d);
    m_lblDetail->setStyleSheet(QString("font-size: 15px; font-weight: 600; color: %1;").arg(couleur));
    m_lblUid->setText(tr("Badge %1 — %2").arg(r.uid, r.quand.toString("HH:mm:ss")));
    if (r.idEmploye > 0) {
        const int i = m_comboEmploye->findData(r.idEmploye);
        if (i >= 0) m_comboEmploye->setCurrentIndex(i);
    }
}

void PageBadgesRfid::ajouterJournal(const QString &t)
{
    m_journal->insertItem(0, QTime::currentTime().toString("HH:mm:ss") + "   " + t);
    while (m_journal->count() > 200)
        delete m_journal->takeItem(m_journal->count() - 1);
}
