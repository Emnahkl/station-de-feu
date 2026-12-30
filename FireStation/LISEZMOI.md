# Fire Station — application intégrée (Qt / C++ / Oracle)

## Ouvrir et lancer
1. Qt Creator → **Ouvrir un projet** → `FireStation.pro` (kit Qt 6 MinGW 64 bits).
2. Modules Qt nécessaires : Widgets, SQL (pilote QODBC), Charts, Multimedia, PrintSupport, Network, **Serial Port** (maquette capteur de flamme).
3. Tailscale connecté, serveur Oracle allumé → **Exécuter**.

## Pour chaque membre de l'équipe (6 PC)
1. **Tailscale** installé et connecté au même réseau : l'appareil serveur de Rayen (100.84.12.30) doit apparaître dans « Network devices ».
2. **Pilote ODBC Oracle 64 bits** : déjà présent si Oracle Database XE 21c est installé (« Oracle dans OraDB21Home1 » / « Oracle in OraDB21Home1 »). Sinon : Oracle Instant Client 21 (Basic + ODBC) puis `odbc_install.exe`.
3. **Qt 6 MinGW 64 bits** (Qt Creator) avec les modules ci-dessus.
4. Dézipper, ouvrir `FireStation.pro`, choisir le kit 64 bits, **Configurer le projet** puis **Exécuter**. Aucun DSN, aucun mot de passe à saisir : l'application trouve le pilote Oracle installé et se connecte seule à la base commune.

Côté serveur (PC de Rayen) : PC allumé, Tailscale connecté, services `OracleServiceXE` et `OracleOraDB21Home1TNSListener` démarrés, port 1521 autorisé dans le pare-feu Windows.

| Message | Cause |
|---|---|
| ORA-12170 / ORA-12541 (délai dépassé) | serveur éteint, Tailscale coupé ou listener Oracle arrêté |
| « Aucun pilote ODBC Oracle 64 bits » | installer le pilote Oracle (point 2) |
| ORA-01017 sur 100.84.12.30 | mot de passe de l'utilisateur `firestation` changé sur le serveur |

## Base de données (une seule connexion pour tous les modules)
| Paramètre | Valeur |
|---|---|
| Connexion | firestation_equipe |
| Utilisateur / mot de passe | firestation / fire123 |
| Hôte / port / SID | 100.84.12.30 / 1521 / xe |

Ordre essayé dans `core/connection.cpp` : le DSN ODBC `firestation_equipe`, puis une connexion directe par le pilote Oracle installé (100.84.12.30, puis 127.0.0.1 si on lance l'application sur le PC serveur).
Les tables existantes ne sont pas modifiées. Au démarrage, l'application ajoute seulement ce qui manque : les colonnes de connexion d'EMPLOYE, les colonnes de contrôle d'EQUIPEMENT et la table ANIMER.

## Module Véhicules (corrigé)
- Fonctionne sur la base commune quel que soit le nom de la table : `VEHICULE` (ancienne application véhicules) ou `VEHICULES` (script SafeStation). Si les deux existent, celle qui contient des véhicules est utilisée ; le module Interventions utilise la même table.
- Au premier lancement, ajoute seulement ce qui manque : colonnes `MODELE`, `DERNIERE_MAINTENANCE`, `KM_DERNIERE_MAINTENANCE` et la table d'historique `VEHICULE_EVENEMENTS` (+ séquence, trigger). Aucune donnée n'est supprimée.
- Fonctions : CRUD, recherche / filtres / tri, tableau de bord, centre de notifications (alertes de maintenance toutes les minutes), maintenance prédictive (intervalle selon le kilométrage, frise des étapes), calendrier des événements, statistiques, recommandation d'un véhicule selon le type d'intervention, export CSV et PDF.
- Messages clairs pour les erreurs courantes (immatriculation en double, véhicule encore lié à une intervention ou un équipement, serveur injoignable).

## Demander un renfort
Interventions → sélectionner une intervention → **Demander un renfort** : organisme, véhicules demandés
(nombre + type), employés demandés (nombre + profil), détail → **Envoyer la demande**. Tout est enregistré
dans la table `RENFORT` de la base commune (créée / complétée automatiquement, plus besoin de sql/renforts.sql).
Recliquer sur le bouton pour une intervention qui a déjà un renfort propose de l'annuler.

## Les 3 travaux Arduino
Voir `LISEZMOI_ARDUINO.md` : maquette flamme (`READY`), barrière AA4 au clavier (`PRET`, Interventions → Barrière),
badges RFID (`RFID_PRET`, Employés → Badges RFID). Une carte par travail ; plusieurs cartes peuvent être
branchées sur le même PC, chaque module reconnaît la sienne.

## Maquette capteur de flamme (Arduino)
Voir `LISEZMOI_MAQUETTE.md` : câblage, programme `arduino/FireStation_Arduino/FireStation_Arduino.ino` avec `#define TRAVAIL 1`, déroulement.
Une flamme crée une intervention « En attente » (gravité Élevée) dans la base commune ; le bouton
« Pomper / Intervenir » passe l'intervention à « Terminée » et lance la pompe jusqu'à extinction de la flamme ; « Ignorer » la laisse « En attente » ; sans réponse en 16 s
elle reste « En attente ». Historique dans la table `HISTORIQUE_CAPTEUR` (créée automatiquement).

## Déroulement
1. **Connexion** : reconnaissance faciale ou identifiants. C'est la fenêtre du module Employés.
2. **Menu principal**, construit selon le rôle connecté :

| Rôle | Modules ouverts |
|---|---|
| Chef de centre | tous les modules (CRUD et fonctions métier) |
| Responsable RH | Employés, Véhicules, Équipements |
| Employé | Interventions, Zones de couverture, Sensibilisation, Équipements |

3. Une **barre latérale unique**, celle du module Zones, sert à tous les modules. Elle contient le menu, l'utilisateur connecté, **Reconnexion** (retour à la connexion) et **Quitter**.

## Structure
```
FireStation.pro   main.cpp
core/             connexion Oracle commune + fenêtre principale (barre latérale, menu, reconnexion)
modules/employes      employés, Face ID, connexion, rôles
modules/interventions interventions, affectation automatique, plan de départ, graphiques
modules/vehicules     véhicules
modules/equipements   équipements
modules/zones         zones de couverture (carte)
modules/campagnes     campagnes de sensibilisation
resources/        images et icônes communes
sql/              scripts de référence (la base est déjà prête)
```
