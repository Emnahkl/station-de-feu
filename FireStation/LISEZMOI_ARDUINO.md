# Les 3 travaux Arduino de Fire Station

Chaque travail a **sa propre carte Arduino UNO** et **son propre programme** (dossier `arduino/`).
On ne peut pas tout mettre sur une seule carte : les mêmes broches sont utilisées par plusieurs montages
(D2, D9, D10…) et chaque maquette est posée à un endroit différent.

| # | Travail | Programme | Où dans l'application | Bannière envoyée |
|---|---|---|---|---|
| 1 | Maquette capteur de flamme + pompe | `arduino/FireStation_Arduino/FireStation_Arduino.ino` avec `#define TRAVAIL 1` | alerte automatique (tous modules) + Interventions | `READY` |
| 2 | Barrière de la caserne (clavier 4x4, LED, servo) | `arduino/FireStation_Arduino/FireStation_Arduino.ino` avec `#define TRAVAIL 2` | Interventions → **Barrière (Arduino)** | `PRET` |
| 3 | Badges RFID (RC522, LCD, LED, buzzer) | `arduino/FireStation_Arduino/FireStation_Arduino.ino` avec `#define TRAVAIL 3` | Employés → **Badges RFID** | `RFID_PRET` |

## Un seul programme pour les 3 cartes
Tout est dans **`arduino/FireStation_Arduino/FireStation_Arduino.ino`**. En haut du fichier, changez une ligne
avant de téléverser sur chaque carte : `#define TRAVAIL 1` (flamme), `2` (barrière) ou `3` (badges RFID).
(UN SEUL PROGRAMME : une carte ne peut pas faire les 3 en même temps, les broches se chevauchent.)

## Brancher les cartes
- **Une carte par PC** ou **plusieurs cartes sur le même PC** : les deux marchent.
- L'application essaie les ports COM des cartes Arduino. Quand elle ouvre un port, la carte redémarre et
  envoie sa bannière (`READY`, `PRET` ou `RFID_PRET`). Chaque module **ne garde que sa carte** et laisse
  les autres (fichier `core/portsarduino.cpp`). Rien à régler.
- **Fermez le moniteur série de l'IDE Arduino** avant de lancer l'application (un port = un seul programme).
- Pour téléverser un programme : **fermez d'abord l'application Fire Station**.
- La base est commune (Tailscale) : ce que fait une carte branchée sur un PC est vu par les 6 PC.

## 1. Maquette flamme (inchangée)
Voir `LISEZMOI_MAQUETTE.md` : flamme D2, LED D4, buzzer D5, relais D7, servo capteur D9, servo pompe D10.

## 2. Barrière de la caserne (AA4)
Voir le guide `Guide_Montage_AA4.pdf`. Branchements : clavier 4x4 sur D2→D9 (lignes {2,3,4,5}, colonnes {6,7,8,9}),
servo D10 (orange), LED verte D11, LED rouge D12, 5V/GND sur les rails.
Bibliothèque : **Keypad** (Mark Stanley, Alexander Brevig). Tests : `arduino/tests/test_01…test_04`.

Dans l'application : **Interventions → Barrière (Arduino)**. On tape le numéro de l'intervention au clavier puis `#` :
- intervention qui existe, avec véhicule et employés affectés, statut « En cours » → **AUTORISÉ** : LED verte,
  la barrière s'ouvre, le statut passe à « Terminée » (une seule fois) ;
- sinon → **REFUSÉ** : LED rouge, la raison est affichée dans la page et le journal.
- `*` efface la saisie. Sans réponse en 8 s, la carte refuse par sécurité.

## 3. Badges RFID : présence et disponibilité des pompiers
### Câblage
| Composant | Broche | Arduino |
|---|---|---|
| RC522 | SDA (SS) | **D10** |
| RC522 | SCK / MOSI / MISO | **D13 / D11 / D12** |
| RC522 | RST | **D9** |
| RC522 | 3.3V / GND | **3.3V** (pas 5V !) / GND |
| LCD I2C 16x2 | SDA / SCL | **A4 / A5** |
| LCD I2C | VCC / GND | 5V / GND |
| LED verte (+220 Ω) | patte longue | **D5** |
| LED rouge (+220 Ω) | patte longue | **D2** |
| Buzzer actif (signal sonore) | + | **D3** (facultatif) |

Bibliothèques : **MFRC522** (GithubCommunity) et **LiquidCrystal I2C** (Frank de Brabander).
Si l'écran reste vide : tournez la vis bleue derrière (contraste) ou remplacez `0x27` par `0x3F` dans le programme.

### Fonctionnement
1. **Associer les badges** (une fois par pompier) : Employés → sélectionnez l'employé dans le tableau →
   **Badges RFID** → l'employé est déjà choisi dans la liste → **Associer le prochain badge** → présentez son badge.
   L'écran affiche « BADGE ASSOCIE ». (« Retirer son badge » le supprime.)
2. **Vérification** : le pompier présente son badge → bip → l'Arduino envoie `UID:…` → l'application cherche
   l'employé dans `EMPLOYE` et vérifie :
   - statut « En service » (pas « En pause » / « En formation ») ;
   - pas déjà engagé sur une intervention non terminée (`PARTICIPER_UTILISER`).
   Puis l'écran affiche :
   - `NOM PRENOM` / `DISPONIBLE` → LED verte, 1 bip ;
   - `NOM PRENOM` / `OCCUPE INT 12` ou `EN PAUSE` → LED rouge, 3 bips ;
   - `BADGE INCONNU` → LED rouge, 3 bips ;
   - `PC NON CONNECTE` si l'application ne répond pas en 3 s.
3. Chaque passage est enregistré : la page **Badges RFID** affiche « Présents aujourd'hui » avec leur disponibilité,
   pour savoir qui affecter à une intervention.

### Tables ajoutées automatiquement (rien d'existant n'est modifié)
- `BADGE_RFID (BADGE_UID, ID_EMPLOYE, DATE_ASSOCIATION)` : quel badge appartient à quel employé ;
- `PRESENCE_RFID (ID_PRESENCE, BADGE_UID, ID_EMPLOYE, DATE_SCAN, RESULTAT)` : les passages.

## Qt
Module **Qt Serial Port** obligatoire (déjà installé chez vous). Après avoir dézippé :
**Compiler → Exécuter qmake → Recompiler tout → ▶ Exécuter**.
