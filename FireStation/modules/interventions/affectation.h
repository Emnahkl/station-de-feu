#ifndef AFFECTATION_H
#define AFFECTATION_H

#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

#include "intervention.h"

// Proposition d'affectation pour UNE intervention :
//   véhicules + équipes (employés rattachés à un véhicule, table PARTICIPER_UTILISER)
//   + équipements nécessaires (table NECESSITER).
struct PropositionAffectation
{
    // score = pertinence de la ressource pour CETTE intervention (0 à 100)
    struct Vehicule   { QString immat, type, modele, etat; int score = 0; QString note; };
    struct Employe    { int id; QString nom, grade, specialite, immat; bool chef;
                        int score = 0; int charge = 0;         // charge = missions des 7 derniers jours
                        int rappelDe = 0; };                   // n° de l'intervention d'où il est rappelé (0 = libre)
    // Employé retiré d'une intervention MOINS grave pour renforcer celle-ci (à confirmer à la validation)
    struct Rappel     { int idEmploye; QString nom; int idSource; QString graviteSource; };
    // Véhicule retiré d'une intervention MOINS grave avec son équipage (à confirmer à la validation)
    struct RappelVehicule { QString immat, type; int idSource; QString graviteSource; QStringList equipage; };
    struct Equipement { int id; QString categorie, etat, immat; int disponible;
                        int score = 0; QString note; };

    QVector<Vehicule>   vehicules;
    QVector<Employe>    employes;
    QVector<Equipement> equipements;
    QVector<Rappel>     rappels;              // employés rappelés d'une intervention moins grave
    QVector<RappelVehicule> rappelsVehicules; // véhicules rappelés (leur équipage est aussi dans « rappels »)
    int                 manqueEmployes = 0;   // ce qui manque APRÈS tous les rappels possibles
    int                 manqueVehicules = 0;
    QStringList         avertissements;       // ce qui manque / les choix par défaut
    QStringList         planB;                // remplaçants proposés quand une ressource manque (+ pourquoi)
    int                 vehiculesLibresAvant;  // véhicules libres avant cette affectation (réserve)
    int                 employesLibresAvant;   // employés libres avant cette affectation
    int                 scoreGlobal;          // pertinence moyenne de la proposition (0 à 100)
    QString             equilibre;            // résumé de l'équilibre de l'équipe
    int besoinVehicules;                      // besoin estimé d'après le type et la gravité
    int besoinEmployes;
    int besoinEquipements;

    PropositionAffectation() : vehiculesLibresAvant(0), employesLibresAvant(0), scoreGlobal(0), besoinVehicules(0), besoinEmployes(0), besoinEquipements(0) {}
};

// Une ressource (employé, véhicule ou équipement) et sa disponibilité actuelle
struct RessourceDispo
{
    QString genre;          // « Employé », « Véhicule », « Équipement »
    QString designation;
    QString detail;
    bool    libre;
    QString statut;         // « Libre », « Occupé – intervention n° 4 », « Indisponible – en panne »...
    RessourceDispo() : libre(false) {}
};

// Un employé tel qu'il apparaît dans la fenêtre « Choisir les employés »
struct ChoixEmploye
{
    int id = 0;
    QString nom, grade, specialite;
    int etat = 0;           // 0 = libre, 1 = occupé mais rappelable (intervention moins grave et proche), 2 = indisponible
    QString statut;         // « Libre », « Occupé – intervention n° 4 (gravité Faible) : rappel possible », raison du refus...
};

// Affectation automatique des ressources (employés, véhicules, équipements) à une intervention.
class Affectation
{
public:
    // Calcule la meilleure affectation avec les ressources LIBRES (non utilisées par une autre
    // intervention non terminée), sans rien écrire en base.
    // Si employesImposes est fourni, ce sont ces employés (ids) qui sont affectés au lieu du choix automatique :
    // les libres sont pris tels quels, les occupés seulement s'ils sont rappelables ; les autres sont refusés
    // avec la raison (avertissement). Véhicules et équipements restent choisis automatiquement.
    static PropositionAffectation proposer(const Intervention &it, const QVector<int> *employesImposes = nullptr);

    // Ce qui manque pour cette intervention (« 2 employés, 1 véhicule ») ; vide si rien ne manque.
    // complet = true quand l'affectation automatique peut être faite sans manque.
    static QString manque(const Intervention &it, bool *complet = nullptr);

    // Renforts externes demandés (table RENFORT, script sql/renforts.sql) : id intervention -> organisme
    static QMap<int, QString> renforts();
    static bool demanderRenfort(int idIntervention, const QString &organisme, const QString &detail);
    // Demande complète (fenêtre « Demander un renfort ») : organisme + véhicules + employés demandés.
    // La table RENFORT est créée / complétée automatiquement dans la base commune si besoin.
    static bool demanderRenfort(int idIntervention, const QString &organisme,
                                int nbVehicules, const QString &typeVehicule,
                                int nbEmployes, const QString &profilEmploye, const QString &detail);
    static bool assurerTableRenfort();
    static bool annulerRenfort(int idIntervention);

    // Tous les employés avec leur disponibilité pour CETTE intervention (libres d'abord)
    static QVector<ChoixEmploye> employesPourChoix(const Intervention &it);

    // Enregistre la proposition (remplace l'affectation existante de l'intervention).
    static bool enregistrer(int idIntervention, const PropositionAffectation &p);

    // Nombre de {employés, véhicules, équipements} déjà affectés à l'intervention
    static QVector<int> compter(int idIntervention);

    // Disponibilité de TOUTES les ressources (libres d'abord dans chaque famille)
    static QVector<RessourceDispo> disponibilites();

    static QString derniereErreur();
};

#endif // AFFECTATION_H
