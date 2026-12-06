#include "connection.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QStringList>

// ---------------------------------------------------------------------------
//  Base COMMUNE du groupe (serveur Oracle XE sur le PC de Rayen, via Tailscale)
//  Connexion SQL Developer : firestation_equipe
// ---------------------------------------------------------------------------
namespace {
const QString kDsn   = "firestation_equipe";   // DSN ODBC facultatif (meme nom que la connexion SQL Developer)
const QString kHote  = "100.84.12.30";         // adresse Tailscale du serveur
const int     kPort  = 1521;
const QString kSid   = "xe";
const QString kUser  = "firestation";
const QString kPass  = "fire123";

// Pilotes ODBC Oracle installes sur ce PC (registre Windows) + noms courants
QStringList pilotesOracle()
{
    QStringList l;
#ifdef Q_OS_WIN
    QSettings reg("HKEY_LOCAL_MACHINE\\SOFTWARE\\ODBC\\ODBCINST.INI\\ODBC Drivers", QSettings::NativeFormat);
    const QStringList noms = reg.childKeys();
    for (const QString &n : noms) {
        if (!n.contains("Oracle", Qt::CaseInsensitive) || n.contains("Microsoft", Qt::CaseInsensitive))
            continue;
        QSettings detail("HKEY_LOCAL_MACHINE\\SOFTWARE\\ODBC\\ODBCINST.INI\\" + n,
                         QSettings::NativeFormat);
        if (QFileInfo::exists(detail.value("Driver").toString()))
            l << n;
    }
#endif
    const QStringList courants = {"Oracle in XE", "Oracle in OraDB21Home1", "Oracle in OraDB19Home1",
                                  "Oracle in OraDB18Home1", "Oracle in OraClient11g_home1"};
    for (const QString &n : courants) {
        if (l.contains(n)) continue;
#ifdef Q_OS_WIN
        QSettings detail("HKEY_LOCAL_MACHINE\\SOFTWARE\\ODBC\\ODBCINST.INI\\" + n,
                         QSettings::NativeFormat);
        if (QFileInfo::exists(detail.value("Driver").toString())) l << n;
#else
        l << n;
#endif
    }
    return l;
}

void ajouterCheminOracleAuPath(const QString &pilote)
{
#ifdef Q_OS_WIN
    QSettings detail("HKEY_LOCAL_MACHINE\\SOFTWARE\\ODBC\\ODBCINST.INI\\" + pilote,
                     QSettings::NativeFormat);
    const QString driverFile = detail.value("Driver").toString();
    const QString oracleBin = QFileInfo(driverFile).absolutePath();
    if (QFileInfo::exists(driverFile) && !oracleBin.isEmpty()) {
        const QString pathActuel = qEnvironmentVariable("PATH");
        if (!pathActuel.contains(oracleBin, Qt::CaseInsensitive))
            qputenv("PATH", QDir::toNativeSeparators(oracleBin).toLocal8Bit() + ";" + pathActuel.toLocal8Bit());
    }
#else
    Q_UNUSED(pilote);
#endif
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
    if (!QSqlDatabase::isDriverAvailable("QODBC")) {
        m_err = "Le pilote Qt « QODBC » est introuvable (module Qt SQL / ODBC).";
        qDebug() << m_err;
        return false;
    }

    QSqlDatabase db = QSqlDatabase::addDatabase("QODBC");
    db.setUserName(kUser);
    db.setPassword(kPass);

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
                    .arg(kUser, e);
        return true;
    };

    // 1. DSN ODBC "firestation_equipe" (s'il a ete cree dans l'ODBC 64 bits)
    QString e = essayer(kDsn, "DSN " + kDsn);
    if (e.isEmpty()) return true;
    if (motDePasseRefuse(e)) return false;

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
            ajouterCheminOracleAuPath(pilote);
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
                .arg(kHote).arg(kPort).arg(kSid, kUser, echecs.mid(0, 6).join("\n- "));
    qDebug() << "Erreur de connexion :" << m_err;
    return false;
}
