#include "connexion.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QList>
#include <QMessageBox>
#include <QPair>
#include <QPushButton>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVBoxLayout>

namespace {
const auto connectionName = QSqlDatabase::defaultConnection;

bool ensureEquipmentTable(QSqlDatabase &db, bool oracle)
{
    QSqlQuery query(db);
    if (!oracle) {
        return query.exec(
            "CREATE TABLE IF NOT EXISTS EQUIPEMENT ("
            " ID INTEGER PRIMARY KEY AUTOINCREMENT,"
            " NOM TEXT NOT NULL, TYPE_EQUIP TEXT, QUANTITE INTEGER NOT NULL DEFAULT 0,"
            " DATE_ACQUISITION TEXT, ETAT TEXT, DATE_CONTROLE TEXT, AFFECTATION TEXT,"
            " SEUIL_ALERTE INTEGER DEFAULT 5)");
    }

    if (!query.exec("SELECT COUNT(*) FROM USER_TABLES WHERE TABLE_NAME='EQUIPEMENT'"))
        return false;
    if (!query.next() || query.value(0).toInt() != 0)
        return true;
    if (!query.exec(
        "CREATE TABLE EQUIPEMENT ("
        " ID NUMBER PRIMARY KEY,"
        " NOM VARCHAR2(160) NOT NULL, TYPE_EQUIP VARCHAR2(100),"
        " QUANTITE NUMBER(10) DEFAULT 0 NOT NULL, DATE_ACQUISITION DATE,"
        " ETAT VARCHAR2(40), DATE_CONTROLE DATE, AFFECTATION VARCHAR2(200),"
        " SEUIL_ALERTE NUMBER(10) DEFAULT 5)"))
        return false;
    if (!query.exec("CREATE SEQUENCE SEQ_EQUIPEMENT START WITH 1 INCREMENT BY 1 NOCACHE"))
        return false;
    return query.exec(
        "CREATE OR REPLACE TRIGGER TRG_EQUIPEMENT_BI "
        "BEFORE INSERT ON EQUIPEMENT FOR EACH ROW "
        "WHEN (NEW.ID IS NULL) BEGIN "
        "SELECT SEQ_EQUIPEMENT.NEXTVAL INTO :NEW.ID FROM DUAL; END;");
}

bool ensureVehicleEventsTable(QSqlDatabase &db, QString *error)
{
    QSqlQuery query(db);
    if (!query.exec("SELECT COUNT(*) FROM USER_TABLES WHERE TABLE_NAME='VEHICULE_EVENEMENTS'")) {
        if (error) *error = query.lastError().text();
        return false;
    }
    if (!query.next()) {
        if (error) *error = query.lastError().text();
        return false;
    }
    if (query.value(0).toInt() == 0) {
        query.finish();
        if (!query.exec(
            "CREATE TABLE VEHICULE_EVENEMENTS ("
            " ID_EVENEMENT NUMBER PRIMARY KEY,"
            " IMMATRICULATION VARCHAR2(20) NOT NULL,"
            " TYPE_EVENEMENT VARCHAR2(40) NOT NULL,"
            " DATE_EVENEMENT DATE DEFAULT SYSDATE NOT NULL,"
            " DETAILS VARCHAR2(500))")) {
            if (error) *error = query.lastError().text();
            return false;
        }
    }

    if (!query.exec("SELECT COUNT(*) FROM USER_SEQUENCES WHERE SEQUENCE_NAME='SEQ_VEHICULE_EVENEMENTS'")) {
        if (error) *error = query.lastError().text();
        return false;
    }
    if (!query.next()) {
        if (error) *error = query.lastError().text();
        return false;
    }
    if (query.value(0).toInt() == 0) {
        int nextId = 1;
        QSqlQuery maxId(db);
        if (!maxId.exec("SELECT NVL(MAX(ID_EVENEMENT), 0) + 1 FROM VEHICULE_EVENEMENTS") || !maxId.next()) {
            if (error) *error = maxId.lastError().text();
            return false;
        }
        nextId = qMax(1, maxId.value(0).toInt());
        if (!query.exec(QStringLiteral("CREATE SEQUENCE SEQ_VEHICULE_EVENEMENTS START WITH %1 INCREMENT BY 1 NOCACHE").arg(nextId))) {
            if (error) *error = query.lastError().text();
            return false;
        }
    }

    if (!query.exec(
        "CREATE OR REPLACE TRIGGER TRG_VEH_EVENEMENT_BI "
        "BEFORE INSERT ON VEHICULE_EVENEMENTS FOR EACH ROW "
        "WHEN (NEW.ID_EVENEMENT IS NULL) BEGIN "
        "SELECT SEQ_VEHICULE_EVENEMENTS.NEXTVAL INTO :NEW.ID_EVENEMENT FROM DUAL; END;")) {
        if (error) *error = query.lastError().text();
        return false;
    }
    return true;
}

bool ensureFirestationVehicleSchema(QSqlDatabase &db, QString *error)
{
    QSqlQuery query(db);
    if (!query.exec("SELECT COUNT(*) FROM USER_TABLES WHERE TABLE_NAME='VEHICULE'")) {
        if (error) *error = query.lastError().text();
        return false;
    }
    if (!query.next() || query.value(0).toInt() == 0) {
        if (error) *error = QStringLiteral("La table VEHICULE est absente du schéma Oracle connecté.");
        return false;
    }

    const QList<QPair<QString, QString>> optionalColumns = {
        {QStringLiteral("MODELE"), QStringLiteral("VARCHAR2(50 BYTE)")},
        {QStringLiteral("DERNIERE_MAINTENANCE"), QStringLiteral("DATE")},
        {QStringLiteral("KM_DERNIERE_MAINTENANCE"), QStringLiteral("NUMBER(8,0)")}
    };
    for (const auto &column : optionalColumns) {
        QSqlQuery check(db);
        check.prepare("SELECT COUNT(*) FROM USER_TAB_COLUMNS WHERE TABLE_NAME='VEHICULE' AND COLUMN_NAME=:column");
        check.bindValue(QStringLiteral(":column"), column.first);
        if (!check.exec() || !check.next()) {
            if (error) *error = check.lastError().text();
            return false;
        }
        if (check.value(0).toInt() != 0)
            continue;

        QSqlQuery alter(db);
        const QString sql = QStringLiteral("ALTER TABLE VEHICULE ADD (%1 %2)")
                                .arg(column.first, column.second);
        if (!alter.exec(sql)) {
            if (error) *error = alter.lastError().text();
            return false;
        }
    }
    return true;
}

QStringList oracleDrivers(const QString &preferredDriver)
{
    QStringList drivers;
    if (!preferredDriver.trimmed().isEmpty())
        drivers << preferredDriver.trimmed();
    // D'abord les pilotes Oracle reellement installes (Windows en francais : « Oracle dans OraDB21Home1 »)
    QSettings registre(QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\ODBC\\ODBCINST.INI\\ODBC Drivers"),
                       QSettings::NativeFormat);
    for (const QString &installe : registre.childKeys())
        if (installe.startsWith(QStringLiteral("Oracle"), Qt::CaseInsensitive))
            drivers << installe;
    drivers << QStringLiteral("Oracle dans OraDB21Home1")
            << QStringLiteral("Oracle in XE")
            << QStringLiteral("Oracle in OraDB26Home1")
            << QStringLiteral("Oracle in OraDB21Home1")
            << QStringLiteral("Oracle in OraDB19Home1")
            << QStringLiteral("Oracle in OraDB18Home1")
            << QStringLiteral("Oracle in OraClient11g_home1");
    drivers.removeDuplicates();
    return drivers;
}

bool isOracleCredentialError(const QString &message)
{
    return message.contains(QStringLiteral("ORA-01017"), Qt::CaseInsensitive)
        || message.contains(QStringLiteral("ORA-28000"), Qt::CaseInsensitive);
}

bool openFirestationOracle(QSqlDatabase &db, const QString &username, const QString &password,
                           const QString &driver, const QString &sid, QString *error)
{
    // Identifiants uniquement dans la chaine ODBC (sinon QODBC les ajoute une 2e fois -> ORA-01017)
    const QString identifiants = QStringLiteral("UID=%1;PWD=%2;").arg(username.trimmed(), password);
    db.setUserName(QString());
    db.setPassword(QString());
    QStringList attempts = {QStringLiteral("DSN=firestation_equipe;") + identifiants};
    const QStringList hosts = {QStringLiteral("100.84.12.30"), QStringLiteral("127.0.0.1")};
    const QString port = QStringLiteral("1521");
    const QString oracleSid = sid.trimmed().isEmpty() ? QStringLiteral("XE") : sid.trimmed();
    for (const QString &oracleDriver : oracleDrivers(driver)) {
        for (const QString &host : hosts) {
            attempts << QStringLiteral("DRIVER={%1};DBQ=%2:%3/%4;")
                            .arg(oracleDriver, host, port, oracleSid.toUpper()) + identifiants;
            attempts << QStringLiteral("DRIVER={%1};DBQ=(DESCRIPTION=(CONNECT_TIMEOUT=8)(ADDRESS=(PROTOCOL=TCP)(HOST=%2)(PORT=%3))(CONNECT_DATA=(SID=%4)));")
                            .arg(oracleDriver, host, port, oracleSid) + identifiants;
        }
    }

    QStringList failures;
    for (const QString &target : attempts) {
        db.close();
        db.setDatabaseName(target);
        if (db.open()) {
            QString sansSecret = target;
            sansSecret.remove(identifiants);
            db.setDatabaseName(sansSecret); // ne garde pas le mot de passe en memoire
            return true;
        }
        QString message = db.lastError().text().trimmed();
        const QString cible = target.contains(QStringLiteral("127.0.0.1")) ? QStringLiteral("Oracle local 127.0.0.1")
                            : target.contains(QStringLiteral("100.84.12.30")) ? QStringLiteral("serveur équipe 100.84.12.30")
                            : QStringLiteral("DSN firestation_equipe");
        if (!message.isEmpty())
            message = QStringLiteral("[%1] %2").arg(cible, message);
        if (!message.isEmpty())
            failures << message;
        if (isOracleCredentialError(message)) {
            QStringList utiles;
            for (const QString &f : failures)
                if (!f.contains(QStringLiteral("IM002")))
                    utiles << f;
            utiles.removeDuplicates();
            if (error) *error = utiles.mid(0, 5).join(QStringLiteral("\n"));
            return false;
        }
    }
    // Les erreurs IM002 (pilote absent) masquent la vraie cause : on montre d'abord les autres
    QStringList utiles;
    for (const QString &f : failures)
        if (!f.contains(QStringLiteral("IM002")))
            utiles << f;
    utiles.removeDuplicates();
    if (utiles.isEmpty())
        utiles << failures.mid(0, 1)
               << QStringLiteral("Aucun pilote ODBC Oracle trouvé. Pilotes essayés : %1")
                      .arg(oracleDrivers(driver).join(QStringLiteral(", ")));
    if (error) *error = utiles.mid(0, 5).join(QStringLiteral("\n"));
    return false;
}

}

bool Connexion::ouvrir(QWidget *parent, bool oracleOnly)
{
    QSettings settings;
    QDialog dialog(parent);
    dialog.setWindowTitle("Connexion à la base de données");
    dialog.setMinimumWidth(450);
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *mode = new QComboBox(&dialog);
    mode->addItem("SQLite — démonstration locale");
    mode->addItem("Oracle — via pilote ODBC");
    mode->setCurrentIndex(oracleOnly ? 1 : settings.value("database/mode", 1).toInt());
    mode->setEnabled(!oracleOnly);
    QString savedDriver = settings.value("oracle/driver", "Oracle in XE").toString();
    QString savedService = settings.value("oracle/service", "XE").toString();
    if (savedDriver == "Oracle in OraDB26Home1") savedDriver = "Oracle in XE";
    if (savedService == "localhost:1521/FREEPDB1") savedService = "XE";
    auto *driver = new QLineEdit(savedDriver, &dialog);
    auto *service = new QLineEdit(savedService, &dialog);
    auto *username = new QLineEdit(QStringLiteral("firestation"), &dialog);
    auto *password = new QLineEdit(&dialog);
    password->setEchoMode(QLineEdit::Password);
    password->setPlaceholderText("Saisi à chaque fois, jamais enregistré");
    form->addRow("Base de données :", mode);
    form->addRow("Pilote ODBC Oracle (secours) :", driver);
    form->addRow("SID / service Oracle :", service);
    form->addRow("Utilisateur Oracle :", username);
    form->addRow("Mot de passe :", password);
    layout->addLayout(form);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("Tester et continuer");
    buttons->button(QDialogButtonBox::Cancel)->setText("Annuler");
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    auto updateModeFields = [mode, driver, service, username, password]() {
        const bool oracle = mode->currentIndex() == 1;
        driver->setEnabled(oracle);
        service->setEnabled(oracle);
        username->setEnabled(oracle);
        password->setEnabled(oracle);
    };
    QObject::connect(mode, &QComboBox::currentIndexChanged, &dialog, updateModeFields);
    updateModeFields();
    dialog.setStyleSheet("QDialog { background:#f4f6fa; } QLabel { color:#26344b; }"
                         "QLineEdit,QComboBox { background:white; padding:7px; border:1px solid #d5dce6; border-radius:5px; }");

    if (dialog.exec() != QDialog::Accepted)
        return false;

    const bool oracle = mode->currentIndex() == 1;
    const QString requiredDriver = oracle ? QStringLiteral("QODBC")
                                          : QStringLiteral("QSQLITE");
    if (!QSqlDatabase::drivers().contains(requiredDriver)) {
        QMessageBox::critical(
            parent,
            QStringLiteral("Pilote Qt manquant"),
            QStringLiteral("Le pilote SQL %1 n'est pas disponible dans cette installation de Qt. "
                           "Installez le composant Qt SQL correspondant au kit utilisé "
                           "(Qt 6.7.3 MinGW 64-bit), puis relancez l'application.")
                .arg(requiredDriver));
        return false;
    }
    settings.setValue("database/mode", mode->currentIndex());
    QSqlDatabase db;
    if (QSqlDatabase::contains(connectionName)) {
        db = QSqlDatabase::database(connectionName);
        const QString wantedDriver = oracle ? QStringLiteral("QODBC") : QStringLiteral("QSQLITE");
        if (db.driverName() != wantedDriver) {
            db.close();
            db = QSqlDatabase();
            QSqlDatabase::removeDatabase(connectionName);
        }
    }
    if (!db.isValid())
        db = QSqlDatabase::addDatabase(oracle ? "QODBC" : "QSQLITE", connectionName);
    if (db.isOpen())
        db.close();

    if (oracle) {
        settings.setValue("oracle/driver", driver->text().trimmed());
        settings.setValue("oracle/service", service->text().trimmed());
        settings.setValue("oracle/username", username->text().trimmed());
        db.setPassword(password->text());
        db.setUserName(username->text().trimmed());
    } else {
        db.setDatabaseName("safestation.db");
        db.setUserName(QString());
        db.setPassword(QString());
    }

    if (oracle) {
        QString connectionError;
        if (!openFirestationOracle(db, username->text(), password->text(), driver->text(), service->text(), &connectionError)) {
            QMessageBox::critical(parent, "Connexion impossible", connectionError);
            db.close();
            return false;
        }
    } else if (!db.open()) {
        QMessageBox::critical(parent, "Connexion impossible", db.lastError().text());
        return false;
    }
    if (oracle) {
        QSqlQuery test(db);
        if (!test.exec("SELECT 1 FROM DUAL")) {
            QMessageBox::critical(parent, "Test Oracle échoué", test.lastError().text());
            db.close();
            return false;
        }
        QString vehicleSchemaError;
        if (!ensureFirestationVehicleSchema(db, &vehicleSchemaError)) {
            QMessageBox::critical(parent, "Schéma Oracle incompatible",
                "Cette application attend la table VEHICULE du schéma Firestation. "
                "Vérifiez que DSN firestation_equipe ou l’utilisateur Oracle choisi pointe vers son propriétaire.\n\n"
                + vehicleSchemaError);
            db.close();
            return false;
        }
        QString historyError;
        if (!ensureVehicleEventsTable(db, &historyError)) {
            QMessageBox::critical(parent, "Historique des véhicules",
                "Impossible de préparer le calendrier des événements : " + historyError);
            db.close();
            return false;
        }
    }
    if (!oracle && !ensureEquipmentTable(db, false)) {
        QMessageBox::critical(parent, "Base de données", db.lastError().text());
        db.close();
        return false;
    }
    db.setPassword(QString()); // Ne conserve pas le secret dans l'objet Qt après le test.
    return true;
}
