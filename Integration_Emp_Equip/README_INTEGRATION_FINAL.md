# Integration Emp-Equip

Application Qt qui réunit la gestion des employés de S11 et la gestion des équipements de SafeStation S10 dans une seule fenêtre.

## Navigation

La barre latérale commune affiche les entrées des deux tâches. Les pages **Employés** et **Équipements** sont accessibles; les autres entrées restent visibles mais désactivées. L'application ouvre la page Employés après la connexion.

## Ouvrir le projet

Ouvre `integration_emp_equip.pro` dans Qt Creator. Le kit Qt doit fournir Widgets, SQL, Multimedia et PrintSupport. La connexion Oracle utilise le mécanisme de la tâche Employés; les pilotes Oracle ODBC enregistrés pour l'architecture du kit sont détectés automatiquement.

## Base de données

Les deux modules utilisent la même connexion Oracle ouverte au démarrage. Le module Employés garde son modèle et ses fonctions de la tâche S11. Le module Équipements utilise la table `EQUIPEMENT` de cette base. Au démarrage, l'application crée la table si elle manque et ajoute les colonnes de contrôle et de seuil d'alerte nécessaires si elles manquent; les lignes existantes sont conservées.

Les sources de la tâche Employés et ses images sont dans `employee_task_s11/`. Le schéma de référence fourni avec cette tâche est `employee_task_s11/firestation_bd.sql`.
