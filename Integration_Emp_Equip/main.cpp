#include "integration/integratedwindow.h"
#include "employee_task_s11/connection.h"
#include "employee_task_s11/employe.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
bool configureOracleNet(QString &error)
{
    const QString configDir = QDir(QStandardPaths::writableLocation(
        QStandardPaths::AppLocalDataLocation)).filePath(QStringLiteral("oracle-net"));
    if (!QDir().mkpath(configDir)) {
        error = QObject::tr("Impossible de préparer la configuration Oracle locale.");
        return false;
    }

    QFile embeddedConfig(QStringLiteral(":/oracle-net/sqlnet.ora"));
    if (!embeddedConfig.open(QIODevice::ReadOnly)) {
        error = QObject::tr("Le fichier de configuration Oracle est absent de l'application.");
        return false;
    }

    QSaveFile localConfig(QDir(configDir).filePath(QStringLiteral("sqlnet.ora")));
    if (!localConfig.open(QIODevice::WriteOnly)) {
        error = localConfig.errorString();
        return false;
    }
    const QByteArray contents = embeddedConfig.readAll();
    if (localConfig.write(contents) != contents.size() || !localConfig.commit()) {
        error = localConfig.errorString();
        return false;
    }

    qputenv("TNS_ADMIN", QDir::toNativeSeparators(configDir).toLocal8Bit());
    return true;
}
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("Fire Station"));
    QCoreApplication::setApplicationName(QStringLiteral("Fire Station"));
    app.setStyle(QStringLiteral("Fusion"));

    QString oracleConfigError;
    if (!configureOracleNet(oracleConfigError)) {
        QMessageBox::critical(nullptr, QObject::tr("Configuration Oracle"), oracleConfigError);
        return 1;
    }

    Connection connection;
    if (!connection.createconnect()) {
        QMessageBox::critical(nullptr, QObject::tr("Connexion impossible"), connection.lastError());
        return 1;
    }

    LoginDialog login;
    if (login.exec() != QDialog::Accepted)
        return 0;
    Session::set(login.user());

    IntegratedWindow window;
    window.showMaximized();
    return app.exec();
}
