#include "campagnedb.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSqlError>

// Application integree Fire Station :
// le module Campagnes utilise la connexion Oracle COMMUNE (connexion par defaut),
// ouverte une seule fois au demarrage (core/connection.cpp) sur firestation_equipe
// (firestation@100.84.12.30:1521/xe via Tailscale).

namespace CampagneDb {

void preparerClientOracle()
{
    // NTS desactive : connexion par mot de passe a la base distante (evite ORA-12638)
    // (un TNS_ADMIN deja defini sur le PC peut contenir NTS : on le remplace, sauf demande explicite)
    if (qEnvironmentVariableIsSet("SAFESTATION_GARDER_TNS_ADMIN"))
        return;
    QString dossier = QCoreApplication::applicationDirPath() + "/oracle_net";
    if (!QDir().mkpath(dossier))   // dossier de l'exe non inscriptible : dossier temporaire
        dossier = QDir::tempPath() + "/firestation_oracle_net";
    QDir().mkpath(dossier);
    QFile f(dossier + "/sqlnet.ora");
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        f.write("# Genere par l'application Fire Station\n"
                "SQLNET.AUTHENTICATION_SERVICES = (NONE)\n"
                "NAMES.DIRECTORY_PATH = (EZCONNECT, TNSNAMES)\n");
        f.close();
        qputenv("TNS_ADMIN", QDir::toNativeSeparators(dossier).toLocal8Bit());
    }
}

QString description()
{
    return QStringLiteral("firestation@100.84.12.30:1521/xe");
}

bool ouvrir(QString *erreur)
{
    QSqlDatabase base = QSqlDatabase::database();
    if (base.isOpen())
        return true;
    if (base.isValid() && base.open())
        return true;
    if (erreur)
        *erreur = base.isValid() ? base.lastError().text()
                                 : QStringLiteral("Connexion commune non initialisée.");
    return false;
}

QSqlDatabase db()
{
    return QSqlDatabase::database();
}

} // namespace CampagneDb
