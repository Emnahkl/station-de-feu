#include "vehicule.h"

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>
#include <QPair>
#include <QDebug>

namespace {
QSqlDatabase base()
{
    return QSqlDatabase::database();   // connexion commune firestation_equipe
}

void definirErreur(QString *erreur, const QString &message)
{
    if (erreur) *erreur = message;
}

// ---------------------------------------------------------------------------
//  Table des vehicules de la base commune.
//  Selon l'historique du schema, la table s'appelle VEHICULE (application de
//  Rayen) ou VEHICULES (script SafeStation). On utilise celle qui existe ;
//  si les deux existent, celle qui contient le plus de vehicules.
//  Les colonnes et la table d'historique manquantes sont ajoutees une seule fois.
// ---------------------------------------------------------------------------
int compterLignes(QSqlDatabase &db, const QString &table)
{
    QSqlQuery q(db);
    if (q.exec(QStringLiteral("SELECT COUNT(*) FROM %1").arg(table)) && q.next())
        return q.value(0).toInt();
    return -1;
}

bool colonneExiste(QSqlDatabase &db, const QString &table, const QString &colonne)
{
    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT COUNT(*) FROM USER_TAB_COLUMNS WHERE TABLE_NAME=:t AND COLUMN_NAME=:c"));
    q.bindValue(QStringLiteral(":t"), table);
    q.bindValue(QStringLiteral(":c"), colonne);
    return q.exec() && q.next() && q.value(0).toInt() > 0;
}

bool objetExiste(QSqlDatabase &db, const QString &vue, const QString &colonne, const QString &nom)
{
    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT COUNT(*) FROM %1 WHERE %2=:n").arg(vue, colonne));
    q.bindValue(QStringLiteral(":n"), nom);
    return q.exec() && q.next() && q.value(0).toInt() > 0;
}

void preparerSchema(QSqlDatabase &db, const QString &table)
{
    // Colonnes utilisees par le module (ajoutees seulement si absentes)
    const QList<QPair<QString, QString>> colonnesModule = {
        {QStringLiteral("TYPE"), QStringLiteral("VARCHAR2(50)")},
        {QStringLiteral("ETAT"), QStringLiteral("VARCHAR2(30)")},
        {QStringLiteral("MODELE"), QStringLiteral("VARCHAR2(50)")},
        {QStringLiteral("KILOMETRAGE"), QStringLiteral("NUMBER(8)")},
        {QStringLiteral("DERNIERE_MAINTENANCE"), QStringLiteral("DATE")},
        {QStringLiteral("KM_DERNIERE_MAINTENANCE"), QStringLiteral("NUMBER(8)")}};
    for (const auto &c : colonnesModule) {
        if (colonneExiste(db, table, c.first)) continue;
        QSqlQuery alter(db);
        if (!alter.exec(QStringLiteral("ALTER TABLE %1 ADD (%2 %3)").arg(table, c.first, c.second)))
            qWarning() << "Vehicules : colonne" << c.first << "non ajoutee :" << alter.lastError().text();
    }

    // Historique des vehicules (calendrier, alertes)
    if (!objetExiste(db, QStringLiteral("USER_TABLES"), QStringLiteral("TABLE_NAME"), QStringLiteral("VEHICULE_EVENEMENTS"))) {
        QSqlQuery q(db);
        if (!q.exec(QStringLiteral("CREATE TABLE VEHICULE_EVENEMENTS ("
                                   " ID_EVENEMENT NUMBER PRIMARY KEY,"
                                   " IMMATRICULATION VARCHAR2(20) NOT NULL,"
                                   " TYPE_EVENEMENT VARCHAR2(40) NOT NULL,"
                                   " DATE_EVENEMENT DATE DEFAULT SYSDATE NOT NULL,"
                                   " DETAILS VARCHAR2(500))")))
            qWarning() << "Vehicules : VEHICULE_EVENEMENTS non creee :" << q.lastError().text();
    }
    if (!objetExiste(db, QStringLiteral("USER_SEQUENCES"), QStringLiteral("SEQUENCE_NAME"), QStringLiteral("SEQ_VEHICULE_EVENEMENTS"))) {
        int debut = 1;
        QSqlQuery maxId(db);
        if (maxId.exec(QStringLiteral("SELECT NVL(MAX(ID_EVENEMENT), 0) + 1 FROM VEHICULE_EVENEMENTS")) && maxId.next())
            debut = qMax(1, maxId.value(0).toInt());
        QSqlQuery q(db);
        q.exec(QStringLiteral("CREATE SEQUENCE SEQ_VEHICULE_EVENEMENTS START WITH %1 INCREMENT BY 1 NOCACHE").arg(debut));
    }
    if (!objetExiste(db, QStringLiteral("USER_TRIGGERS"), QStringLiteral("TRIGGER_NAME"), QStringLiteral("TRG_VEH_EVENEMENT_BI"))) {
        QSqlQuery q(db);
        q.exec(QStringLiteral("CREATE OR REPLACE TRIGGER TRG_VEH_EVENEMENT_BI "
                              "BEFORE INSERT ON VEHICULE_EVENEMENTS FOR EACH ROW "
                              "WHEN (NEW.ID_EVENEMENT IS NULL) BEGIN "
                              "SELECT SEQ_VEHICULE_EVENEMENTS.NEXTVAL INTO :NEW.ID_EVENEMENT FROM DUAL; END;"));
    }
}

// Messages Oracle courants traduits pour l'utilisateur
QString messageClair(const QString &erreurOracle)
{
    if (erreurOracle.contains(QStringLiteral("ORA-00001")))
        return QStringLiteral("Cette immatriculation existe déjà dans la base.");
    if (erreurOracle.contains(QStringLiteral("ORA-02292")))
        return QStringLiteral("Ce véhicule est encore utilisé ailleurs (interventions, équipements…). "
                              "Retirez d’abord ces liens avant de le supprimer ou de changer son immatriculation.");
    if (erreurOracle.contains(QStringLiteral("ORA-12170")) || erreurOracle.contains(QStringLiteral("ORA-03113"))
        || erreurOracle.contains(QStringLiteral("ORA-03114")))
        return QStringLiteral("Le serveur de la base commune ne répond plus (Tailscale ou PC serveur). ") + erreurOracle;
    return erreurOracle;
}


void lierVehicule(QSqlQuery &q, const Vehicule &v)
{
    q.bindValue(QStringLiteral(":immat"), v.immatriculation.trimmed().toUpper());
    q.bindValue(QStringLiteral(":type"), v.type.trimmed());
    q.bindValue(QStringLiteral(":etat"), v.etat.trimmed());
    q.bindValue(QStringLiteral(":modele"), v.modele.trimmed());
    q.bindValue(QStringLiteral(":km"), v.kilometrage);
    q.bindValue(QStringLiteral(":kmMaintenance"), v.kilometrageDerniereMaintenance >= 0
                    ? QVariant(v.kilometrageDerniereMaintenance)
                    : QVariant(QMetaType::fromType<int>()));
    q.bindValue(QStringLiteral(":maintenance"), v.derniereMaintenance.isValid()
                    ? QVariant(v.derniereMaintenance)
                    : QVariant(QMetaType::fromType<QDate>()));
}

bool ajouterEvenement(QSqlDatabase &db, const QString &immatriculation,
                      const QString &type, const QString &details, QString *erreur)
{
    QSqlQuery q(db);
    q.prepare(QStringLiteral("INSERT INTO VEHICULE_EVENEMENTS (IMMATRICULATION, TYPE_EVENEMENT, DETAILS) VALUES (:immat, :type, :details)"));
    q.bindValue(QStringLiteral(":immat"), immatriculation.trimmed().toUpper());
    q.bindValue(QStringLiteral(":type"), type);
    q.bindValue(QStringLiteral(":details"), details);
    if (q.exec()) return true;
    definirErreur(erreur, messageClair(q.lastError().text()));
    return false;
}

Vehicule depuisRequete(const QSqlQuery &q)
{
    Vehicule v;
    v.immatriculation = q.value(QStringLiteral("IMMATRICULATION")).toString();
    v.type = q.value(QStringLiteral("TYPE")).toString();
    v.etat = q.value(QStringLiteral("ETAT")).toString();
    v.modele = q.value(QStringLiteral("MODELE")).toString();
    v.kilometrage = q.value(QStringLiteral("KILOMETRAGE")).toInt();
    if (!q.value(QStringLiteral("KM_DERNIERE_MAINTENANCE")).isNull())
        v.kilometrageDerniereMaintenance = q.value(QStringLiteral("KM_DERNIERE_MAINTENANCE")).toInt();
    v.derniereMaintenance = q.value(QStringLiteral("DERNIERE_MAINTENANCE")).toDate();
    return v;
}

const QString colonnes = QStringLiteral(
    "IMMATRICULATION, TYPE, ETAT, MODELE, KILOMETRAGE, DERNIERE_MAINTENANCE, KM_DERNIERE_MAINTENANCE");
}

QString Vehicule::table()
{
    static QString choisie;
    static QString pourConnexion;
    QSqlDatabase db = base();
    const QString cle = db.databaseName() + QLatin1Char('|') + db.userName();
    if (!choisie.isEmpty() && pourConnexion == cle)
        return choisie;

    QString meilleure;
    int meilleurNombre = -2;
    for (const QString &candidate : {QStringLiteral("VEHICULES"), QStringLiteral("VEHICULE")}) {
        if (!objetExiste(db, QStringLiteral("USER_TABLES"), QStringLiteral("TABLE_NAME"), candidate)) continue;
        if (!colonneExiste(db, candidate, QStringLiteral("IMMATRICULATION"))) continue;
        const int n = compterLignes(db, candidate);
        if (n > meilleurNombre) { meilleure = candidate; meilleurNombre = n; }
    }
    if (meilleure.isEmpty()) {
        // Aucune table vehicules : on la cree (base commune deja existante sinon)
        QSqlQuery q(db);
        q.exec(QStringLiteral("CREATE TABLE VEHICULES (IMMATRICULATION VARCHAR2(20) PRIMARY KEY, "
                              "TYPE VARCHAR2(50), ETAT VARCHAR2(30), MODELE VARCHAR2(50), KILOMETRAGE NUMBER(8), "
                              "DERNIERE_MAINTENANCE DATE, KM_DERNIERE_MAINTENANCE NUMBER(8))"));
        meilleure = QStringLiteral("VEHICULES");
    }
    preparerSchema(db, meilleure);
    qDebug() << "Module Vehicules : table utilisee =" << meilleure;
    choisie = meilleure;
    pourConnexion = cle;
    return choisie;
}

bool Vehicule::valider(const Vehicule &v, QString *erreur)
{
    if (v.immatriculation.trimmed().isEmpty() || v.immatriculation.trimmed().size() > 20) {
        definirErreur(erreur, QStringLiteral("L’immatriculation est obligatoire (20 caractères maximum)."));
        return false;
    }
    if (v.type.size() > 50 || v.etat.size() > 30 || v.modele.size() > 50) {
        definirErreur(erreur, QStringLiteral("Le type, l’état ou le modèle dépasse la longueur autorisée."));
        return false;
    }
    if (v.kilometrage < 0 || v.kilometrage > 99999999) {
        definirErreur(erreur, QStringLiteral("Le kilométrage doit être compris entre 0 et 99 999 999."));
        return false;
    }
    if (v.kilometrageDerniereMaintenance > v.kilometrage) {
        definirErreur(erreur, QStringLiteral("Le kilométrage de la dernière maintenance ne peut pas dépasser le kilométrage actuel."));
        return false;
    }
    return true;
}

bool Vehicule::ajouter(const Vehicule &v, QString *erreur)
{
    if (!valider(v, erreur)) return false;
    table();   // detection/preparation du schema AVANT la transaction (le DDL Oracle valide la transaction)
    QSqlDatabase db = base();
    if (!db.transaction()) {
        definirErreur(erreur, db.lastError().text());
        return false;
    }
    QSqlQuery q(db);
    q.prepare(QStringLiteral("INSERT INTO %1 (IMMATRICULATION, TYPE, ETAT, MODELE, KILOMETRAGE, DERNIERE_MAINTENANCE, KM_DERNIERE_MAINTENANCE) VALUES (:immat, :type, :etat, :modele, :km, :maintenance, :kmMaintenance)").arg(table()));
    lierVehicule(q, v);
    if (!q.exec()) {
        definirErreur(erreur, messageClair(q.lastError().text()));
        db.rollback();
        return false;
    }
    if (!ajouterEvenement(db, v.immatriculation, QStringLiteral("Ajout"),
                          QStringLiteral("Véhicule ajouté au parc."), erreur)) {
        db.rollback();
        return false;
    }
    if (!db.commit()) {
        definirErreur(erreur, db.lastError().text());
        db.rollback();
        return false;
    }
    return true;
}

bool Vehicule::modifier(const QString &ancienneImmatriculation, const Vehicule &v, QString *erreur)
{
    if (ancienneImmatriculation.trimmed().isEmpty() || !valider(v, erreur)) return false;
    table();   // detection/preparation du schema AVANT la transaction (le DDL Oracle valide la transaction)
    QSqlDatabase db = base();
    if (!db.transaction()) {
        definirErreur(erreur, db.lastError().text());
        return false;
    }
    QSqlQuery before(db);
    before.prepare(QStringLiteral("SELECT ETAT, DERNIERE_MAINTENANCE, KM_DERNIERE_MAINTENANCE FROM %1 WHERE IMMATRICULATION=:immat FOR UPDATE").arg(table()));
    before.bindValue(QStringLiteral(":immat"), ancienneImmatriculation.trimmed().toUpper());
    if (!before.exec() || !before.next()) {
        definirErreur(erreur, before.lastError().text().isEmpty()
            ? QStringLiteral("Véhicule introuvable.") : before.lastError().text());
        db.rollback();
        return false;
    }
    const QString ancienEtat = before.value(0).toString();
    const QDate ancienneDateMaintenance = before.value(1).toDate();
    const QVariant ancienKmMaintenance = before.value(2);
    before.finish();

    QSqlQuery q(db);
    q.prepare(QStringLiteral("UPDATE %1 SET IMMATRICULATION=:immat, TYPE=:type, ETAT=:etat, MODELE=:modele, KILOMETRAGE=:km, DERNIERE_MAINTENANCE=:maintenance, KM_DERNIERE_MAINTENANCE=:kmMaintenance WHERE IMMATRICULATION=:ancienne_immat").arg(table()));
    lierVehicule(q, v);
    q.bindValue(QStringLiteral(":ancienne_immat"), ancienneImmatriculation.trimmed().toUpper());
    if (!q.exec()) {
        definirErreur(erreur, messageClair(q.lastError().text()));
        db.rollback();
        return false;
    }
    if (!ajouterEvenement(db, v.immatriculation, QStringLiteral("Modification"),
                          QStringLiteral("Informations du véhicule modifiées."), erreur)) {
        db.rollback();
        return false;
    }
    if (ancienEtat != QStringLiteral("En maintenance") && v.etat == QStringLiteral("En maintenance")) {
        if (!ajouterEvenement(db, v.immatriculation, QStringLiteral("Mise en maintenance"),
                              QStringLiteral("Le véhicule est passé en maintenance."), erreur)) {
            db.rollback();
            return false;
        }
    } else if (ancienEtat == QStringLiteral("En maintenance") && v.etat != QStringLiteral("En maintenance")) {
        if (!ajouterEvenement(db, v.immatriculation, QStringLiteral("Fin de maintenance"),
                              QStringLiteral("Le véhicule est sorti de maintenance."), erreur)) {
            db.rollback();
            return false;
        }
    }
    const bool dateMaintenanceChangee = ancienneDateMaintenance != v.derniereMaintenance;
    const bool kmMaintenanceChange = ancienKmMaintenance.isNull()
        ? v.kilometrageDerniereMaintenance >= 0
        : (v.kilometrageDerniereMaintenance < 0
            || ancienKmMaintenance.toInt() != v.kilometrageDerniereMaintenance);
    if ((dateMaintenanceChangee || kmMaintenanceChange)
        && (v.derniereMaintenance.isValid() || v.kilometrageDerniereMaintenance >= 0)) {
        const QString details = QStringLiteral("Dernière maintenance : %1, %2.")
            .arg(v.derniereMaintenance.isValid() ? v.derniereMaintenance.toString(QStringLiteral("dd/MM/yyyy"))
                                                : QStringLiteral("date inconnue"),
                 v.kilometrageDerniereMaintenance >= 0
                     ? QStringLiteral("%1 km au compteur").arg(v.kilometrageDerniereMaintenance)
                     : QStringLiteral("kilométrage inconnu"));
        if (!ajouterEvenement(db, v.immatriculation, QStringLiteral("Maintenance enregistrée"), details, erreur)) {
            db.rollback();
            return false;
        }
    }
    if (!db.commit()) {
        definirErreur(erreur, db.lastError().text());
        db.rollback();
        return false;
    }
    return true;
}

bool Vehicule::supprimer(const QString &immatriculation, QString *erreur)
{
    if (immatriculation.trimmed().isEmpty()) {
        definirErreur(erreur, QStringLiteral("Immatriculation invalide."));
        return false;
    }
    table();   // detection/preparation du schema AVANT la transaction (le DDL Oracle valide la transaction)
    QSqlDatabase db = base();
    if (!db.transaction()) {
        definirErreur(erreur, db.lastError().text());
        return false;
    }
    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT TYPE, MODELE, ETAT FROM %1 WHERE IMMATRICULATION=:immat").arg(table()));
    q.bindValue(QStringLiteral(":immat"), immatriculation.trimmed().toUpper());
    if (!q.exec() || !q.next()) {
        definirErreur(erreur, q.lastError().text().isEmpty()
            ? QStringLiteral("Véhicule introuvable.") : q.lastError().text());
        db.rollback();
        return false;
    }
    const QString details = QStringLiteral("%1 — %2 (%3)")
        .arg(q.value(0).toString(), q.value(1).toString(), q.value(2).toString());
    q.finish();
    if (!ajouterEvenement(db, immatriculation, QStringLiteral("Suppression"),
                          QStringLiteral("Véhicule supprimé du parc. ") + details, erreur)) {
        db.rollback();
        return false;
    }
    q.prepare(QStringLiteral("DELETE FROM %1 WHERE IMMATRICULATION=:immat").arg(table()));
    q.bindValue(QStringLiteral(":immat"), immatriculation.trimmed().toUpper());
    if (!q.exec()) {
        definirErreur(erreur, messageClair(q.lastError().text()));
        db.rollback();
        return false;
    }
    if (!db.commit()) {
        definirErreur(erreur, db.lastError().text());
        db.rollback();
        return false;
    }
    return true;
}

QList<EvenementVehicule> Vehicule::evenementsEntre(const QDate &debut, const QDate &fin, QString *erreur)
{
    QList<EvenementVehicule> evenements;
    if (!debut.isValid() || !fin.isValid() || fin < debut) {
        definirErreur(erreur, QStringLiteral("Période de calendrier invalide."));
        return evenements;
    }
    QSqlQuery q(base());
    q.prepare(QStringLiteral(
        "SELECT IMMATRICULATION, TYPE_EVENEMENT, DETAILS, "
        "TO_CHAR(DATE_EVENEMENT, 'YYYY-MM-DD HH24:MI:SS') AS DATE_TEXTE "
        "FROM VEHICULE_EVENEMENTS "
        "WHERE DATE_EVENEMENT >= TO_DATE(:debut, 'YYYY-MM-DD') "
        "AND DATE_EVENEMENT < TO_DATE(:fin, 'YYYY-MM-DD') "
        "ORDER BY DATE_EVENEMENT, ID_EVENEMENT"));
    q.bindValue(QStringLiteral(":debut"), debut.toString(Qt::ISODate));
    q.bindValue(QStringLiteral(":fin"), fin.addDays(1).toString(Qt::ISODate));
    if (!q.exec()) {
        definirErreur(erreur, messageClair(q.lastError().text()));
        return evenements;
    }
    while (q.next()) {
        EvenementVehicule event;
        event.immatriculation = q.value(0).toString();
        event.type = q.value(1).toString();
        event.details = q.value(2).toString();
        event.date = QDateTime::fromString(q.value(3).toString(), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        evenements.append(event);
    }
    return evenements;
}

QList<Vehicule> Vehicule::afficher(const QString &recherche, const QString &type,
                                         const QString &etat, const QString &tri, QString *erreur)
{
    const QStringList trisAutorises = {QStringLiteral("IMMATRICULATION ASC"),
        QStringLiteral("IMMATRICULATION DESC"), QStringLiteral("KILOMETRAGE ASC"),
        QStringLiteral("KILOMETRAGE DESC"), QStringLiteral("ETAT ASC")};
    const QString ordre = trisAutorises.contains(tri) ? tri : trisAutorises.first();
    QSqlQuery q(base());
    QStringList conditions;
    if (!recherche.trimmed().isEmpty())
        conditions << QStringLiteral("(UPPER(IMMATRICULATION) LIKE UPPER(:motif1) OR UPPER(TYPE) LIKE UPPER(:motif2) OR UPPER(MODELE) LIKE UPPER(:motif3))");
    if (!type.isEmpty())
        conditions << QStringLiteral("TYPE=:type");
    if (!etat.isEmpty())
        conditions << QStringLiteral("ETAT=:etat");
    QString sql = QStringLiteral("SELECT %1 FROM %2").arg(colonnes, table());
    if (!conditions.isEmpty())
        sql += QStringLiteral(" WHERE ") + conditions.join(QStringLiteral(" AND "));
    sql += QStringLiteral(" ORDER BY ") + ordre;
    q.prepare(sql);
    const QString texte = recherche.trimmed();
    if (!texte.isEmpty()) {
        const QString motif = QStringLiteral("%") + texte + QStringLiteral("%");
        q.bindValue(QStringLiteral(":motif1"), motif);
        q.bindValue(QStringLiteral(":motif2"), motif);
        q.bindValue(QStringLiteral(":motif3"), motif);
    }
    if (!type.isEmpty()) q.bindValue(QStringLiteral(":type"), type);
    if (!etat.isEmpty()) q.bindValue(QStringLiteral(":etat"), etat);

    QList<Vehicule> liste;
    if (!q.exec()) {
        definirErreur(erreur, messageClair(q.lastError().text()));
        return liste;
    }
    while (q.next()) liste.append(depuisRequete(q));
    return liste;
}

bool Vehicule::obtenir(const QString &immatriculation, Vehicule *v, QString *erreur)
{
    if (!v || immatriculation.trimmed().isEmpty()) {
        definirErreur(erreur, QStringLiteral("Immatriculation invalide."));
        return false;
    }
    QSqlQuery q(base());
    q.prepare(QStringLiteral("SELECT %1 FROM %2 WHERE IMMATRICULATION=:immat").arg(colonnes, table()));
    q.bindValue(QStringLiteral(":immat"), immatriculation.trimmed().toUpper());
    if (!q.exec()) {
        definirErreur(erreur, messageClair(q.lastError().text()));
        return false;
    }
    if (!q.next()) {
        definirErreur(erreur, QStringLiteral("Véhicule introuvable."));
        return false;
    }
    *v = depuisRequete(q);
    return true;
}
