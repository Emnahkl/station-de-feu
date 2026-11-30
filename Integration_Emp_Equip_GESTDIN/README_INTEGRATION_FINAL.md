# Integration Emp-Equip

## Copie de travail GESTDIN

Ce dossier est une copie de travail séparée du projet `Integration_Emp_Equip`. Ouvre
`integration_emp_equip.pro` pour lancer l'application intégrée. Les sources originales
de l'archive GESTDIN sont conservées dans `GESTDIN_source/GestionInterventions/` comme
référence pour les prochains ports; elles ne sont pas compilées avec l'application intégrée.

Le calcul de gravité de GESTDIN est porté dans `integration/emp_interv/` : il combine le
type d'intervention et le niveau de risque de la zone. Si la base ne fournit pas les
niveaux de risque, le champ de gravité reste modifiable.

Application Qt qui réunit les modules Employés, Équipements et Interventions dans une seule fenêtre, avec une connexion Oracle partagée.

## Navigation

La barre latérale commune affiche les entrées des tâches intégrées. Les pages **Interventions**, **Employés** et **Équipements** sont accessibles selon le rôle connecté. L'application ouvre la première page autorisée après la connexion.

## Ouvrir le projet

Ouvre `integration_emp_equip.pro` dans Qt Creator. Le kit Qt doit fournir Widgets, SQL, Multimedia et PrintSupport. La connexion Oracle utilise le mécanisme de la tâche Employés; les pilotes Oracle ODBC enregistrés pour l'architecture du kit sont détectés automatiquement.

## Base de données

Les trois modules utilisent la même connexion Oracle ouverte au démarrage. Le module Employés garde son modèle et ses fonctions de la tâche S11. Le module Équipements utilise la table `EQUIPEMENT` de cette base. Au démarrage, l'application crée la table si elle manque et ajoute les colonnes de contrôle et de seuil d'alerte nécessaires si elles manquent; les lignes existantes sont conservées. Si les tables plurielles `EMPLOYES` et `EQUIPEMENTS` n'existent pas, l'application crée des vues de compatibilité en lecture pour le module Interventions. Les affectations continuent d'écrire dans les tables de liaison des interventions.

Le module Interventions et ses ressources sont dans `integration/emp_interv/`. La navigation commune remplace sa barre latérale interne.

Les sources de la tâche Employés et ses images sont dans `employee_task_s11/`. Le schéma de référence fourni avec cette tâche est `employee_task_s11/firestation_bd.sql`.
