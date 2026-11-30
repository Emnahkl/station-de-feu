#include "campagnedb.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QSqlError>
#include <QStringList>

namespace {

const char *NOM_CONNEXION = "firestation_equipe";

struct Parametres {
    QString hote = "100.84.12.30";
    int port = 1521;
    QString sid = "xe";
    QString utilisateur = "firestation";
    QString motDePasse;   // jamais dans le code : fichier local campagne_db.ini (non versionne)
};

// campagne_db.ini : a cote de l'executable ou dans un dossier parent (racine du projet)
QString cheminIni()
{
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 4; ++i) {
        if (dir.exists("campagne_db.ini"))
            return dir.filePath("campagne_db.ini");
        if (!dir.cdUp())
            break;
    }
    return QCoreApplication::applicationDirPath() + "/campagne_db.ini";
}

Parametres parametres()
{
    Parametres p;
    QSettings ini(cheminIni(), QSettings::IniFormat);
    ini.beginGroup("equipe");
    p.hote = ini.value("hote", p.hote).toString();
    p.port = ini.value("port", p.port).toInt();
    p.sid = ini.value("sid", p.sid).toString();
    p.utilisateur = ini.value("utilisateur", p.utilisateur).toString();
    p.motDePasse = ini.value("mot_de_passe", p.motDePasse).toString();
    ini.endGroup();
    return p;
}

// Pilotes ODBC Oracle installes sur le PC (ex. « Oracle dans OraDB21Home1 »)
QStringList pilotesOracle()
{
    QSettings reg("HKEY_LOCAL_MACHINE\\SOFTWARE\\ODBC\\ODBCINST.INI\\ODBC Drivers", QSettings::NativeFormat);
    QStringList pilotes;
    for (const QString &d : reg.childKeys())
        if (d.startsWith("Oracle", Qt::CaseInsensitive))
            pilotes << d;
    if (pilotes.isEmpty())
        pilotes << "Oracle dans OraDB21Home1" << "Oracle in OraDB21Home1";
    return pilotes;
}

QString s_derniereErreur;
bool s_principale = false;

} // namespace

namespace CampagneDb {

void preparerClientOracle()
{
    if (qEnvironmentVariableIsSet("SAFESTATION_GARDER_TNS_ADMIN"))
        return;
    const QString dossier = QCoreApplication::applicationDirPath() + "/oracle_net";
    QDir().mkpath(dossier);
    QFile f(dossier + "/sqlnet.ora");
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        f.write("# Genere par l'application Fire Station (module Campagnes)\n"
                "# NTS desactive : connexion par mot de passe a la base distante de l'equipe\n"
                "SQLNET.AUTHENTICATION_SERVICES = (NONE)\n"
                "NAMES.DIRECTORY_PATH = (EZCONNECT, TNSNAMES)\n");
        f.close();
        qputenv("TNS_ADMIN", QDir::toNativeSeparators(dossier).toLocal8Bit());
    }
}

void utiliserConnexionPrincipale(bool oui)
{
    s_principale = oui;
}

QString description()
{
    if (s_principale)
        return QStringLiteral("connexion principale (firestation_equipe)");
    const Parametres p = parametres();
    return QString("%1@%2:%3/%4").arg(p.utilisateur, p.hote).arg(p.port).arg(p.sid);
}

bool ouvrir(QString *erreur)
{
    if (s_principale) {
        const bool ok = QSqlDatabase::database().isOpen();
        if (!ok && erreur)
            *erreur = QStringLiteral("La connexion principale à la base de l'équipe est fermée.");
        return ok;
    }
    QSqlDatabase base = QSqlDatabase::contains(NOM_CONNEXION)
        ? QSqlDatabase::database(NOM_CONNEXION, false)
        : QSqlDatabase::addDatabase("QODBC", NOM_CONNEXION);
    if (base.isOpen())
        return true;

    const Parametres p = parametres();
    if (p.motDePasse.isEmpty()) {
        s_derniereErreur = QString("Mot de passe de la base de l'équipe introuvable.\n"
                                   "Créez le fichier campagne_db.ini (modèle : campagne_db.ini.example) "
                                   "à la racine du projet ou à côté de l'exécutable :\n%1")
                               .arg(QDir::toNativeSeparators(cheminIni()));
        if (erreur)
            *erreur = s_derniereErreur;
        return false;
    }
    // Deux syntaxes : EZConnect (service) puis descripteur complet avec le SID
    const QStringList cibles = {
        QString("%1:%2/%3").arg(p.hote).arg(p.port).arg(p.sid),
        QString("(DESCRIPTION=(ADDRESS=(PROTOCOL=TCP)(HOST=%1)(PORT=%2))(CONNECT_DATA=(SID=%3)))")
            .arg(p.hote).arg(p.port).arg(p.sid),
    };

    QStringList essais;
    for (const QString &pilote : pilotesOracle()) {
        for (const QString &cible : cibles) {
            base.setDatabaseName(QString("DRIVER={%1};DBQ=%2;UID=%3;PWD=%4;")
                                     .arg(pilote, cible, p.utilisateur, p.motDePasse));
            if (base.open()) {
                qDebug() << "Campagnes : connexion etablie a la base de l'equipe" << description();
                s_derniereErreur.clear();
                return true;
            }
            essais << base.lastError().text();
        }
    }
    s_derniereErreur = QString("Base de l'équipe (%1) inaccessible.\n%2")
                           .arg(description(), essais.isEmpty() ? QString() : essais.last());
    if (erreur)
        *erreur = s_derniereErreur;
    qDebug() << s_derniereErreur;
    return false;
}

QSqlDatabase db()
{
    if (s_principale)
        return QSqlDatabase::database();
    // Une seule tentative automatique : si la base est injoignable (Tailscale coupe...),
    // on evite de relancer une connexion lente a chaque requete. Bouton « Reconnecter » = ouvrir().
    static bool tentee = false;
    if (!tentee) {
        tentee = true;
        ouvrir();
    }
    return QSqlDatabase::database(NOM_CONNEXION, false);
}

} // namespace CampagneDb
