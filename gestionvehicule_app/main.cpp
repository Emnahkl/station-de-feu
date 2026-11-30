#include "mainwindow.h"
#include "integ1/connexion.h"
#include "modules/campaign/campagnedb.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("Fire Station");
    QCoreApplication::setApplicationName("GestionVehicules");
    app.setStyle("Fusion");

    // Client Oracle sans authentification Windows NTS (sinon ORA-12638 vers le serveur de l'equipe)
    CampagneDb::preparerClientOracle();

    if (!Connexion::ouvrir(nullptr, true))
        return 1;
    // Le module Campagnes reutilise la connexion Oracle ouverte ci-dessus
    CampagneDb::utiliserConnexionPrincipale();

    MainWindow window;
    window.showMaximized();
    return app.exec();
}
