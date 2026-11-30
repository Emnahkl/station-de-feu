# Gestion des campagnes de sensibilisation — version finale

Module de **Faouzene** du projet Fire Station (Qt 6 / C++ / Oracle — base commune de l'équipe `firestation_equipe`).
C'est le même code que dans l'intégration finale, présenté ici seul et compilable seul.

## Fonctionnalités

| Onglet | Contenu |
|---|---|
| Gestion des campagnes | Ajouter, modifier, supprimer, rechercher, trier ; animateurs multiples (table ANIMER) ; export PDF et Excel (CSV) |
| Statistiques | Répartition par thème, public cible, zone ou mois (Qt Charts) |
| Ciblage des zones | Classement des zones à sensibiliser en priorité : interventions sur 12 mois × poids du risque ÷ (1 + campagnes déjà faites), puis planification en un clic |
| Évaluation d'impact | Interventions N mois avant / après la campagne dans sa zone, variation et verdict, graphique |
| Affiche & GIF | Affiche générée automatiquement (slogan selon le thème), export PNG, aperçu animé et **export en GIF animé** (encodeur GIF89a intégré : `gifwriter.cpp`) |

## Base de données : `firestation_equipe` (Oracle commune de l'équipe)

Connexion gérée par `campagnedb.cpp` : `firestation@100.84.12.30:1521/xe` (via Tailscale).
Les paramètres peuvent être changés sans recompiler avec un fichier `campagne_db.ini` (local, exclu de Git — modèle `campagne_db.ini.example`) à la racine du projet :

```ini
[equipe]
hote=100.84.12.30
port=1521
sid=xe
utilisateur=firestation
mot_de_passe=********
```

| Table | Usage |
|---|---|
| `SENSIBILISATION` | les campagnes (lecture / écriture), id via `SEQ_CAMPAGNE` |
| `ANIMER` | animateurs d'une campagne (créée par `sql/animer_equipe.sql`) |
| `EMPLOYE`, `ZONE_COUVERTURE` | listes des animateurs et des zones |
| `INTERVENTION` (`DATE_HEURE`) | ciblage des zones et évaluation d'impact |

L'application donne à son client Oracle un `sqlnet.ora` sans authentification Windows (NTS) ;
sinon le serveur distant refuse la connexion (ORA-12638).

## Lancer

1. Tailscale connecté et serveur Oracle de l'équipe allumé.
2. Ouvrir `CMakeLists.txt` (ou `campagnes_sensibilisation.pro`) dans Qt Creator, kit Qt 6 MinGW 64 bits, puis Ctrl+R.
