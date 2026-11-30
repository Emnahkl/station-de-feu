#include "connection.h"

#include <QDebug>
#include <QInputDialog>
#include <QLineEdit>
#include <QSqlError>


Connection::Connection()
{
    m_db = QSqlDatabase::addDatabase("QODBC");
}

Connection::~Connection()
{
    closeConnection();
}

Connection& Connection::createInstance()
{
    static Connection instance;   // créée au 1er appel, vit jusqu'à la fin du programme
    return instance;
}

bool Connection::createConnection()
{
    const QString server = qEnvironmentVariable("FIRE_DB_SERVER", "//100.84.12.30:1521/XE");
    const QString user = qEnvironmentVariable("FIRE_DB_USER", "firestation");
    QString password = qEnvironmentVariable("FIRE_DB_PASSWORD");
    if (password.isEmpty()) {
        bool accepted = false;
        password = QInputDialog::getText(nullptr, "Connexion à firestation_equipe",
                                         "Mot de passe Oracle", QLineEdit::Password, {}, &accepted);
        if (!accepted || password.isEmpty()) {
            m_error = "Connexion annulée.";
            return false;
        }
    }

    m_db.setDatabaseName("Driver={Oracle in XE};Dbq=" + server + ";");

    if (m_db.open(user, password)) {
        qDebug() << "Connexion établie";
        return true;
    }
    m_error = m_db.lastError().text();
    qDebug() << "Échec de la connexion :" << m_error;
    return false;
}

void Connection::closeConnection()
{
    if (m_db.isOpen())
        m_db.close();
}
