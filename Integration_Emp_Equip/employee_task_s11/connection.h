#ifndef CONNECTION_H
#define CONNECTION_H

#include <QString>

// Ouvre la connexion a la base Oracle COMMUNE du groupe :
// Mot de passe Oracle lu depuis DB_PASSWORD, ou demandé dans une invite sécurisée.
// Essaie d'abord le DSN ODBC "firestation_equipe", puis une connexion directe sans DSN
// (pilote ODBC Oracle installe sur le PC).
class Connection
{
public:
    Connection();
    bool createconnect();
    QString lastError() const { return m_err; }
    QString cible() const { return m_cible; }      // moyen de connexion utilise

private:
    QString m_err;
    QString m_cible;
};

#endif // CONNECTION_H
