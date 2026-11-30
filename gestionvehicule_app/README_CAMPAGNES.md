# Intégration Véhicules + Employés + Équipements + Campagnes

Base : application `gestionvehicule_app` (branche `integ_emp_equip`, rayen751) à laquelle est ajouté
le module **Campagnes de sensibilisation** (Faouzene) dans `modules/campaign/`.

- Nouvelle entrée **📣 Campagnes** dans la barre latérale commune (après Équipements).
- Le module réutilise la connexion Oracle ouverte au démarrage (base de l'équipe `firestation_equipe`) :
  pas de second mot de passe, pas de fichier de configuration.
- Tables utilisées : `SENSIBILISATION`, `ANIMER` (script `modules/campaign/sql/animer_equipe.sql`, déjà
  appliqué sur la base de l'équipe), `EMPLOYE`, `ZONE_COUVERTURE`, `INTERVENTION`.
- Onglets : gestion (CRUD, animateurs, PDF/Excel), statistiques, ciblage des zones, évaluation d'impact,
  affiche PNG + GIF animé.

Petits ajustements au code commun, nécessaires sur un Windows en français :
- `main.cpp` : client Oracle sans authentification Windows NTS (sinon **ORA-12638** vers le serveur distant).
- `integ1/connexion.cpp` : ajoute les pilotes ODBC Oracle réellement installés (ex. « Oracle dans OraDB21Home1 »).

Ouvrir `gestionvehicule.pro` dans Qt Creator (Qt 6 MinGW 64 bits avec Charts et Multimedia), puis Ctrl+R.
