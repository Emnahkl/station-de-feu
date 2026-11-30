# Fire Station — application intégrée

Cette application réunit les modules **Interventions**, **Employés** et **Équipements** dans une seule interface. Les entrées du menu sont affichées selon les droits du compte connecté.

## Ouvrir directement dans Qt Creator

Dans Qt Creator, ouvrir `integration_emp_equip.pro`, choisir un kit Qt 6 64 bits qui fournit Widgets, SQL, Charts, Multimedia et PrintSupport, puis cliquer sur **Run**. Le fichier `.cmd` n'est pas nécessaire.

Le menu **Ouvrir Gestion Interventions** lance aussi le programme autonome fourni dans `../emna/Application`.

Au lancement, l'application prépare elle-même sa configuration Oracle Net locale et demande le mot de passe Oracle si `DB_PASSWORD` n'est pas définie. Le serveur et l'utilisateur peuvent être remplacés avec `FIRE_DB_HOST` et `FIRE_DB_USER`. Il faut installer le pilote Oracle ODBC 64 bits et rendre le serveur accessible depuis le PC.

## Base de données

L'application ne crée pas et ne modifie pas le schéma au démarrage. Les tables et colonnes nécessaires doivent déjà exister dans la base. Les fichiers SQL fournis sont des références; leur exécution n'est pas automatique et doit être validée par l'administrateur de la base.

`../emna/Sources` contient le module Interventions, son affectation des ressources, ses graphiques et ses ressources d'interface. `employee_task_s11` et les modules Équipements fournissent les écrans Employés et Équipements.
