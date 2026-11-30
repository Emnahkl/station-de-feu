#ifndef CAMPAGNEDB_H
#define CAMPAGNEDB_H

// Connexion du module « Campagnes de sensibilisation » a la base Oracle commune de l'equipe
// (firestation_equipe). Les autres modules gardent la connexion par defaut (base locale SAFESTATION).
//
// Tables utilisees dans la base de l'equipe :
//   SENSIBILISATION (id_campagne, titre, theme, date_campagne, lieu, public_cible,
//                    nb_participants, #id_zone)
//   ANIMER          (#id_employe, #id_campagne)        -> animateurs d'une campagne
//   EMPLOYE, ZONE_COUVERTURE, INTERVENTION (lecture)
//
// Hote, port, SID et utilisateur ont des valeurs par defaut dans campagnedb.cpp.
// Le mot de passe n'est JAMAIS dans le code (depot public) : il est lu dans le fichier local
// campagne_db.ini (exclu de Git), place a la racine du projet ou a cote de l'executable.
// Modele : campagne_db.ini.example
//   [equipe]
//   hote=100.84.12.30
//   port=1521
//   sid=xe
//   utilisateur=firestation
//   mot_de_passe=...

#include <QSqlDatabase>
#include <QString>

namespace CampagneDb {

// A appeler au debut de main(), avant toute connexion Oracle : donne au client Oracle de
// l'application son propre sqlnet.ora (authentification Windows NTS desactivee), sinon la base
// distante de l'equipe refuse la connexion (ORA-12638). Sans effet sur sqlplus / SQL Developer.
void preparerClientOracle();

// Dans une application ou la connexion par defaut est deja ouverte sur la base de l'equipe
// (ex. integration Vehicules/Employes/Equipements), le module la reutilise : aucun mot de passe
// supplementaire, aucun fichier campagne_db.ini.
void utiliserConnexionPrincipale(bool oui = true);

QSqlDatabase db();                         // connexion nommee "firestation_equipe" (ouverte a la demande)
bool ouvrir(QString *erreur = nullptr);    // ouvre (ou verifie) la connexion
QString description();                     // ex. "firestation@100.84.12.30:1521/xe"

} // namespace CampagneDb

#endif // CAMPAGNEDB_H
