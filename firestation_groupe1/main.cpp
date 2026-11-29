#include "mainwindow.h"
#include "connection.h"
#include "employe.h"      // Employe + Face ID + LoginDialog + Session

#include <QApplication>
#include <QMessageBox>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    a.setApplicationName("firestation_groupe1");

    Connection c;
    if (!c.createconnect()) {
        QMessageBox::critical(nullptr, QObject::tr("Base de données non ouverte"),
            QObject::tr("Connexion à Oracle échouée.\n\n%1\n\n"
                        "Vérifiez : Tailscale connecté, le PC serveur allumé (service Oracle XE démarré), "
                        "le pilote ODBC Oracle 64 bits installé, et l'utilisateur firestation / fire123.")
                .arg(c.lastError()));
        return 1;
    }

    // colonnes role / username / mot de passe / Face ID (ajoutees si la base est ancienne)
    if (!Employe::preparerBase()) {
        QMessageBox::warning(nullptr, QObject::tr("Base de données"),
            QObject::tr("Impossible de préparer la table EMPLOYE (rôle, nom d'utilisateur, Face ID).\n\n%1\n\n"
                        "Exécutez la dernière version de firestation_bd.sql.")
                .arg(Employe::derniereErreur()));
    }

    // premier lancement : aucun chef de centre n'a de compte -> on en cree un
    if (Employe::creerChefParDefaut()) {
        QMessageBox::information(nullptr, QObject::tr("Premier lancement"),
            QObject::tr("Un compte « Chef de centre » a été créé :\n\n"
                        "Nom d'utilisateur : rayen.chef\nMot de passe : admin123\n\n"
                        "Connectez-vous puis enregistrez le Face ID du chef (bouton Modifier)."));
    }

    // fenetre de connexion : la fenetre principale s'ouvre seulement si la connexion reussit
    LoginDialog login;
    if (login.exec() != QDialog::Accepted)
        return 0;
    Session::set(login.user());

    MainWindow w;
    w.show();
    return a.exec();
}
