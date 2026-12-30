#ifndef DEPARTCAMION_H
#define DEPARTCAMION_H

#include <QString>

// Résultat de la vérification d'une demande de départ (scénario Arduino AA4)
struct DecisionDepart
{
    int     id = 0;
    bool    autorise = false;
    QString raison;          // explication affichée à l'écran
    QString statutAvant;     // statut lu dans Oracle (vide si l'intervention n'existe pas)
    QString statutApres;     // statut après la décision
    int     employes = 0;    // employés affectés (table PARTICIPER)
    int     vehicules = 0;   // véhicules affectés (table PARTICIPER)
};

// « Après confirmation de l'affectation, le camion quitte la caserne » :
// vérifie dans Oracle puis, si tout est bon, passe l'intervention de « En cours » à « Terminée ».
class DepartCamion
{
public:
    // Vérifications dans l'ordre : existence, déjà partie, véhicule, employés, statut « En cours ».
    // L'UPDATE n'est fait que si tout est bon ET s'il reste du temps avant que l'Arduino abandonne
    // (chronométré depuis le début de la vérification).
    static DecisionDepart traiter(int idIntervention);

    static constexpr qint64 DELAI_MAX_MS = 6500;   // l'Arduino attend 8 s : on garde une marge
};

#endif // DEPARTCAMION_H
