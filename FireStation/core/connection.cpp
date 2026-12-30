#include "connection.h"

#include <algorithm>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QStringList>
#ifdef Q_OS_WIN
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
    const QStringList courants = {"Oracle dans OraDB21Home1", "Oracle in XE", "Oracle in OraDB21Home1", "Oracle in OraDB19Home1",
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
    // pilotes les plus recents d'abord ; un client 11g (XE 11.2, OraClient11g) ne passe qu'en dernier recours
    auto score = [](const QString &nom) {
#ifdef Q_OS_WIN
        QSettings d("HKEY_LOCAL_MACHINE\\SOFTWARE\\ODBC\\ODBCINST.INI\\" + nom, QSettings::NativeFormat);
        const QString c = d.value("Driver").toString().toLower();
#else
        const QString c = nom.toLower();
#endif
        if (c.contains("11.2") || c.contains("11g") || c.contains("oraclexe")) return 3;
        if (c.contains("dbhomefree") || c.contains("26ai") || c.contains("23ai")) return 0;
        if (c.contains("instantclient")) return 1;
        return 2;
    };
    std::stable_sort(l.begin(), l.end(), [&](const QString &a, const QString &b) { return score(a) < score(b); });
    return l;
}

void ajouterCheminOracleAuPath(const QString &pilote)
{
#ifdef Q_OS_WIN
    QSettings detail("HKEY_LOCAL_MACHINE\\SOFTWARE\\ODBC\\ODBCINST.INI\\" + pilote,
                     QSettings::NativeFormat);
    const QString driverFile = detail.value("Driver").toString();
    const QString oracleBin = QDir::toNativeSeparators(QFileInfo(driverFile).absolutePath());
    if (QFileInfo::exists(driverFile) && !oracleBin.isEmpty()) {
        // Retire les anciennes occurrences puis remet le dossier du pilote EN TETE : sinon un vieux oci.dll
        // (Oracle 11g, autre Instant Client) est charge a la place et donne « entry point OCIDefineByPos2 not found ».
        QStringList parts = qEnvironmentVariable("PATH").split(';', Qt::SkipEmptyParts);
        for (int i = parts.size() - 1; i >= 0; --i)
            if (QDir::toNativeSeparators(parts[i]).compare(oracleBin, Qt::CaseInsensitive) == 0)
                parts.removeAt(i);
        parts.prepend(oracleBin);
        qputenv("PATH", parts.join(';').toLocal8Bit());
        SetDllDirectoryW(reinterpret_cast<LPCWSTR>(oracleBin.utf16()));   // prioritaire sur le PATH
        static bool dejaCharge = false;                                    // une seule fois par processus
        if (!dejaCharge) {
            const QString oci = oracleBin + "\\oci.dll";
            if (QFileInfo::exists(oci)) {
                HMODULE h = LoadLibraryExW(reinterpret_cast<LPCWSTR>(oci.utf16()), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
                qDebug() << "oci.dll precharge :" << oci << (h ? "OK" : "ECHEC");
                dejaCharge = (h != nullptr);
            }
        }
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

    qunsetenv("ORACLE_HOME");
    qunsetenv("ORA_NLS10");
    qunsetenv("ORA_NLS33");
    {   // le pilote Oracle le plus recent charge SES DLL en premier, y compris pour la tentative par DSN
        const QStringList installes = pilotesOracle();
        if (!installes.isEmpty())
            ajouterCheminOracleAuPath(installes.first());
    }

    QSqlDatabase db = QSqlDatabase::addDatabase("QODBC");

    QStringList echecs;
    // essaie une chaine de connexion ; retourne le message d'erreur (vide = connecte)
    // Identifiants : pour un DSN, Qt les ajoute lui-meme ; pour une chaine DRIVER=..., on les met
    // une seule fois dans la chaine (sinon QODBC les ajoute une 2e fois -> ORA-01017 avec le pilote Oracle).
    auto essayer = [&](const QString &cibleBrute, const QString &libelle) -> QString {
        QString cible = cibleBrute;
        db.close();
        if (cible.startsWith("DRIVER=", Qt::CaseInsensitive)) {
            if (!cible.endsWith(';')) cible += ';';
            cible += QString("UID=%1;PWD=%2;").arg(kUser, kPass);
            db.setUserName(QString());
            db.setPassword(QString());
        } else {
            db.setUserName(kUser);
            db.setPassword(kPass);
        }
        db.setDatabaseName(cible);
        if (db.open()) {
            db.setDatabaseName(cibleBrute);   // ne garde pas le mot de passe dans l'objet Qt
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
    //    (un refus de mot de passe ici n'est pas definitif : le DSN peut viser une autre base)
    //    Le DSN n'est essayé que s'il utilise le MÊME pilote que celui préchargé ci-dessus : un DSN créé
    //    avec le pilote Oracle 11g (sqora32 de oraclexe 11.2) alors que l'oci.dll d'un pilote plus récent
    //    est déjà chargé fait planter le programme (corruption du tas dans sqora32.dll).
    // Base de démonstration locale (Lancer_FireStation_Demo_Locale.bat) :
    //   FIRESTATION_HOTE=127.0.0.1  FIRESTATION_PORT=1522  -> ni DSN, ni serveur commun
    const QString hoteForce = qEnvironmentVariable("FIRESTATION_HOTE").trimmed();
    const int port = qEnvironmentVariableIsSet("FIRESTATION_PORT") ? qEnvironmentVariableIntValue("FIRESTATION_PORT")
                                                                   : kPort;
    QString e = "?";
    bool dsnCompatible = hoteForce.isEmpty();
#ifdef Q_OS_WIN
    {
        QString driverDsn;
        for (const char *racine : {"HKEY_CURRENT_USER", "HKEY_LOCAL_MACHINE"}) {
            QSettings dsn(QString("%1\\SOFTWARE\\ODBC\\ODBC.INI\\%2").arg(racine, kDsn), QSettings::NativeFormat);
            driverDsn = dsn.value("Driver").toString();
            if (!driverDsn.isEmpty()) break;
        }
        const QStringList installes = pilotesOracle();
        if (!driverDsn.isEmpty() && !installes.isEmpty()) {
            QSettings prefere("HKEY_LOCAL_MACHINE\\SOFTWARE\\ODBC\\ODBCINST.INI\\" + installes.first(),
                              QSettings::NativeFormat);
            const QString dossierPrefere = QFileInfo(prefere.value("Driver").toString()).absolutePath();
            dsnCompatible = dsnCompatible && QFileInfo(driverDsn).absolutePath().compare(dossierPrefere, Qt::CaseInsensitive) == 0;
            if (!dsnCompatible) {
                qDebug() << "DSN" << kDsn << "ignore : pilote" << driverDsn << "different du pilote charge" << dossierPrefere;
                echecs << "DSN " + kDsn + " : ignoré (pilote Oracle différent de celui chargé)";
            }
        }
    }
#endif
    if (dsnCompatible) {
        e = essayer(kDsn, "DSN " + kDsn);
        if (e.isEmpty()) return true;
    }

    // 2. Sans DSN : pilote Oracle + adresse du serveur (rien a configurer dans ODBC)
    //    100.84.12.30 = serveur via Tailscale ; 127.0.0.1 = quand on est sur le PC serveur lui-meme
    const QStringList hotes = hoteForce.isEmpty() ? QStringList{kHote, "127.0.0.1"} : QStringList{hoteForce};
    const QStringList pilotes = pilotesOracle();
    if (pilotes.isEmpty()) {
        m_err = QString("Aucun pilote ODBC Oracle 64 bits n'est installé sur ce PC.\n\n"
                        "Installez Oracle Database XE 21c (ou Oracle Instant Client 21 + son paquet ODBC, "
                        "puis lancez odbc_install.exe), puis relancez Fire Station.\n\n"
                        "Détail : %1").arg(echecs.join("\n"));
        return false;
    }
    for (const QString &hote : hotes) {
        const QString ezconnect  = QString("%1:%2/%3").arg(hote).arg(port).arg(kSid.toUpper());
        const QString descripteur = QString("(DESCRIPTION=(CONNECT_TIMEOUT=8)(ADDRESS=(PROTOCOL=TCP)(HOST=%1)(PORT=%2))"
                                            "(CONNECT_DATA=(SID=%3)))").arg(hote).arg(port).arg(kSid);
        bool injoignable = false;
        for (const QString &pilote : pilotes) {
            ajouterCheminOracleAuPath(pilote);
            for (const QString &dbq : {ezconnect, descripteur}) {
                e = essayer(QString("DRIVER={%1};DBQ=%2").arg(pilote, dbq),
                            QString("%1 @ %2:%3").arg(pilote, hote).arg(port));
                if (e.isEmpty()) return true;
                // refus definitif seulement sur le serveur commun (127.0.0.1 = Oracle local, autre base)
                if (hote == kHote && motDePasseRefuse(e)) return false;
                if (erreurReseau(e) || e.contains("ORA-01017")) { injoignable = true; break; }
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
