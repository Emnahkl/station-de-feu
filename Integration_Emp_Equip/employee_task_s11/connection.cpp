#include "connection.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QStringList>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// ---------------------------------------------------------------------------
//  Base COMMUNE du groupe (serveur Oracle XE sur le PC de Rayen, via Tailscale)
//  Connexion SQL Developer : firestation_equipe
// ---------------------------------------------------------------------------
namespace {
const QString kDsn   = "firestation_equipe";   // DSN ODBC facultatif (meme nom que la connexion SQL Developer)
const QString kHote  = "100.84.12.30";         // adresse Tailscale du serveur
const int     kPort  = 1521;
const QString kSid   = "xe";
const QString kDefaultUser = "firestation";

// Oracle clients from different homes cannot safely share DLL dependencies.
// Make the folder registered for this DSN win over any other Oracle home in
// PATH before Qt loads QODBC / the Oracle driver.
void prioritizeDsnOracleHome()
{
#ifdef Q_OS_WIN
    QString driverFile;
    const QStringList roots = {
        QStringLiteral("HKEY_CURRENT_USER\\SOFTWARE\\ODBC\\ODBC.INI"),
        QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\ODBC\\ODBC.INI")
    };

    // A DSN may store its driver DLL directly, or reference a registered driver.
    for (const QString &root : roots) {
        QSettings dsn(root + QLatin1Char('\\') + kDsn, QSettings::NativeFormat);
        driverFile = dsn.value(QStringLiteral("Driver")).toString();
        if (!driverFile.isEmpty()) break;

        QSettings dataSources(root + QStringLiteral("\\ODBC Data Sources"), QSettings::NativeFormat);
        const QString driverName = dataSources.value(kDsn).toString();
        if (driverName.isEmpty()) continue;

        for (const QString &driverRoot : {
                 QStringLiteral("HKEY_CURRENT_USER\\SOFTWARE\\ODBC\\ODBCINST.INI\\"),
                 QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\ODBC\\ODBCINST.INI\\")}) {
            QSettings registered(driverRoot + driverName, QSettings::NativeFormat);
            driverFile = registered.value(QStringLiteral("Driver")).toString();
            if (!driverFile.isEmpty()) break;
        }
        if (!driverFile.isEmpty()) break;
    }

    const QFileInfo driverInfo(driverFile);
    if (!driverInfo.exists() || driverInfo.absolutePath().isEmpty()) return;

    const QString oracleBin = QDir::toNativeSeparators(driverInfo.absolutePath());
#ifdef Q_OS_WIN
    SetDllDirectoryW(reinterpret_cast<LPCWSTR>(oracleBin.utf16()));
#endif
    QStringList path = qEnvironmentVariable("PATH").split(QLatin1Char(';'), Qt::SkipEmptyParts);
    path.removeAll(oracleBin);
    path.prepend(oracleBin);
    qputenv("PATH", path.join(QLatin1Char(';')).toLocal8Bit());
    qInfo() << "Prioritized Oracle ODBC home:" << oracleBin;
#endif
}

// Pilotes ODBC Oracle installes sur ce PC (registre Windows) + noms courants
QStringList pilotesOracle()
{
    QStringList l;
#ifdef Q_OS_WIN
    QSettings reg("HKEY_LOCAL_MACHINE\\SOFTWARE\\ODBC\\ODBCINST.INI\\ODBC Drivers", QSettings::NativeFormat);
    const QStringList noms = reg.childKeys();
    for (const QString &n : noms)
        if (n.contains("Oracle", Qt::CaseInsensitive) && !n.contains("Microsoft", Qt::CaseInsensitive))
            l << n;
#endif
    const QStringList courants = {"Oracle in XE", "Oracle in OraDB21Home1", "Oracle in OraDB19Home1",
                                  "Oracle in OraDB18Home1", "Oracle in OraClient11g_home1"};
    for (const QString &n : courants)
        if (!l.contains(n)) l << n;
    return l;
}

// Serveur injoignable (Tailscale coupe, pare-feu, service Oracle arrete...)
bool erreurReseau(const QString &e)
{
    return e.contains("ORA-12170") || e.contains("ORA-12541") || e.contains("ORA-12543")
    || e.contains("ORA-12535") || e.contains("ORA-12560");
}
} // namespace

Connection::Connection() {}

bool Connection::createconnect()
{
    prioritizeDsnOracleHome();

    bool accepted = false;
    const QString user = QInputDialog::getText(
        nullptr, QStringLiteral("Oracle login"), QStringLiteral("Oracle username:"),
        QLineEdit::Normal, kDefaultUser, &accepted).trimmed();
    if (!accepted || user.isEmpty()) {
        m_err = QStringLiteral("Oracle login was cancelled.");
        return false;
    }
    const QString password = QInputDialog::getText(
        nullptr, QStringLiteral("Oracle login"), QStringLiteral("Oracle password:"),
        QLineEdit::Password, QString(), &accepted);
    if (!accepted || password.isEmpty()) {
        m_err = QStringLiteral("Oracle login was cancelled.");
        return false;
    }

    // Ask for QODBC directly. QSqlDatabase::isDriverAvailable() enumerates
    // every installed SQL plugin; on machines with several Oracle homes this
    // can load Qt's optional QOCI plugin first and bind the wrong OCI DLL.
    QSqlDatabase db = QSqlDatabase::addDatabase("QODBC");
    if (!db.isValid() || !db.driver()) {
        m_err = "Le pilote Qt « QODBC » est introuvable (module Qt SQL / ODBC).";
        qDebug() << m_err;
        return false;
    }
    db.setUserName(user);
    db.setPassword(password);

    QStringList echecs;
    // essaie une chaine de connexion ; retourne le message d'erreur (vide = connecte)
    auto essayer = [&](const QString &cible, const QString &libelle) -> QString {
        db.setDatabaseName(cible);
        if (db.open()) {
            m_cible = libelle;
            qDebug() << "Connecte a Oracle :" << libelle;
            return QString();
        }
        const QString e = db.lastError().text().trimmed();
        echecs << libelle + " : " + e;
        qDebug() << "Echec" << libelle << e;
        return e.isEmpty() ? QString("?") : e;
    };
    auto motDePasseRefuse = [&](const QString &e) {
        if (!e.contains("ORA-01017") && !e.contains("ORA-28000")) return false;
        m_err = QString("Oracle refuse l'utilisateur « %1 » (mot de passe incorrect ou compte verrouillé).\n\n%2")
                    .arg(user, e);
        return true;
    };

    // 1. DSN ODBC "firestation_equipe" (s'il a ete cree dans l'ODBC 64 bits)
    QString e = essayer(kDsn, "DSN " + kDsn);
    if (e.isEmpty()) return true;
    // A DSN can point at a stale or different Oracle service. If it reports a
    // locked account, still try the explicit server below before failing.
    // A bad password (ORA-01017) remains fatal to avoid extra login attempts.
    if (e.contains("ORA-01017", Qt::CaseInsensitive)) {
        motDePasseRefuse(e);
        return false;
    }

    // 2. Sans DSN : pilote Oracle + adresse du serveur (rien a configurer dans ODBC)
    //    100.84.12.30 = serveur via Tailscale ; 127.0.0.1 = quand on est sur le PC serveur lui-meme
    const QStringList hotes = {kHote, "127.0.0.1"};
    const QStringList pilotes = pilotesOracle();
    for (const QString &hote : hotes) {
        const QString ezconnect  = QString("%1:%2/%3").arg(hote).arg(kPort).arg(kSid.toUpper());
        const QString descripteur = QString("(DESCRIPTION=(CONNECT_TIMEOUT=8)(ADDRESS=(PROTOCOL=TCP)(HOST=%1)(PORT=%2))"
                                            "(CONNECT_DATA=(SID=%3)))").arg(hote).arg(kPort).arg(kSid);
        bool injoignable = false;
        for (const QString &pilote : pilotes) {
            for (const QString &dbq : {ezconnect, descripteur}) {
                e = essayer(QString("DRIVER={%1};DBQ=%2").arg(pilote, dbq),
                            QString("%1 @ %2:%3").arg(pilote, hote).arg(kPort));
                if (e.isEmpty()) return true;
                if (motDePasseRefuse(e)) return false;
                if (erreurReseau(e)) { injoignable = true; break; }
            }
            if (injoignable) break;
        }
    }

    m_err = QString("Impossible de joindre la base commune %1:%2 (SID %3, utilisateur %4).\n\n"
                    "Détails :\n- %5")
                .arg(kHote).arg(kPort).arg(kSid, user, echecs.mid(0, 6).join("\n- "));
    qDebug() << "Erreur de connexion :" << m_err;
    return false;
}
