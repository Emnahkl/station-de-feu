#include "departcamion.h"

#include <QElapsedTimer>
#include <QObject>
#include <QVector>

#include "affectation.h"
#include "intervention.h"

DecisionDepart DepartCamion::traiter(int id)
{
    QElapsedTimer chrono;                                // temps passé à interroger Oracle
    chrono.start();
    DecisionDepart d;
    d.id = id;

    // 1. L'intervention existe-t-elle ?
    QString statut;
    if (!Intervention::lireStatut(id, &statut)) {
        const QString err = Intervention::derniereErreur();
        d.raison = err.isEmpty() ? QObject::tr("L'intervention n° %1 n'existe pas.").arg(id)
                                 : QObject::tr("Erreur Oracle : %1").arg(err);
        return d;
    }
    d.statutAvant = statut;
    d.statutApres = statut;

    // 2. Déjà partie ? (évite les départs en double)
    if (statut == "Terminée") {
        d.raison = QObject::tr("Le camion de l'intervention n° %1 est déjà parti (intervention terminée).").arg(id);
        return d;
    }

    // 3 et 4. Véhicule et employés affectés (table PARTICIPER : employé + véhicule)
    const QVector<int> n = Affectation::compter(id);     // {employés, véhicules, équipements}
    if (!Affectation::derniereErreur().isEmpty()) {
        d.raison = QObject::tr("Erreur Oracle : %1").arg(Affectation::derniereErreur());
        return d;
    }
    d.employes = n.value(0);
    d.vehicules = n.value(1);
    if (d.vehicules == 0) {
        d.raison = QObject::tr("Aucun véhicule n'est affecté à l'intervention n° %1.").arg(id);
        return d;
    }
    if (d.employes == 0) {
        d.raison = QObject::tr("Aucun employé n'est affecté à l'intervention n° %1.").arg(id);
        return d;
    }

    // 5. Le statut doit être « En cours » (= affectation confirmée)
    if (statut != "En cours") {
        d.raison = QObject::tr("Statut « %1 » : l'affectation doit d'abord être confirmée (statut « En cours »).")
                       .arg(statut);
        return d;
    }

    // Sécurité : si la base a été trop lente, l'Arduino a déjà refusé -> on ne modifie rien
    const qint64 tempsEcouleMs = chrono.elapsed();
    if (tempsEcouleMs > DELAI_MAX_MS) {
        d.raison = QObject::tr("Vérification trop lente (%1 s) : départ refusé, rien n'a été modifié.")
                       .arg(tempsEcouleMs / 1000.0, 0, 'f', 1);
        return d;
    }

    // Tout est bon : mise à jour AVANT d'autoriser (une seule fois grâce au WHERE STATUT = 'En cours')
    if (!Intervention::marquerDepart(id)) {
        d.raison = QObject::tr("Mise à jour impossible : %1").arg(Intervention::derniereErreur());
        return d;
    }
    d.autorise = true;
    d.statutApres = "Terminée";
    d.raison = QObject::tr("Départ autorisé : %1 véhicule(s), %2 employé(s). Statut passé à « Terminée ».")
                   .arg(d.vehicules).arg(d.employes);
    return d;
}
