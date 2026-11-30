#include "integration/integratedwindow.h"
#include "employee_task_s11/connection.h"
#include "employee_task_s11/employe.h"

#include <QApplication>
#include <QMessageBox>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("Fire Station"));
    QCoreApplication::setApplicationName(QStringLiteral("Fire Station"));
    app.setStyle(QStringLiteral("Fusion"));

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
