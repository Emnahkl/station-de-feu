#include "gestioninterventions.h"
#include "connection.h"

#include <QApplication>
#include <QMessageBox>
#include <QDir>
#include <QFileInfo>
#include <QCoreApplication>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);

    // Locate the bundled Oracle Net configuration for deployed and Qt Creator builds.
    QString oracleNetDir;
    QDir searchDir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 8; ++i) {
        const QString candidate = searchDir.filePath("Application/oracle-net/sqlnet.ora");
        if (QFileInfo::exists(candidate)) {
            oracleNetDir = QFileInfo(candidate).absolutePath();
            break;
        }
        const QString adjacentCandidate = searchDir.filePath("oracle-net/sqlnet.ora");
        if (QFileInfo::exists(adjacentCandidate)) {
            oracleNetDir = QFileInfo(adjacentCandidate).absolutePath();
            break;
        }
        if (!searchDir.cdUp())
            break;
    }
    if (!oracleNetDir.isEmpty())
        qputenv("TNS_ADMIN", QDir::toNativeSeparators(oracleNetDir).toLocal8Bit());
    else
        qWarning() << "sqlnet.ora introuvable depuis" << QCoreApplication::applicationDirPath();

    // Une seule instance de Connection pour tout le projet (Singleton)
    Connection &c = Connection::createInstance();
    bool test = c.createConnection();

    if (!test) {
        QMessageBox::critical(nullptr, "Base de données",
                              "Échec de la connexion à la base de données.\n" + c.lastError(),
                              QMessageBox::Cancel);
        return 1;
    }

    GestionInterventions w;
    w.show();
    QMessageBox::information(&w, "Base de données",
                             "Connexion réussie.\nCliquez sur Annuler pour continuer.",
                             QMessageBox::Cancel);
    return a.exec();
}
