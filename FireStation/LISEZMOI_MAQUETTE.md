# Maquette « capteur de flamme » — ce que vous devez faire

## 1. Matériel
| Élément | Rôle |
|---|---|
| Arduino UNO (ou Nano) + câble USB | cerveau de la maquette, relié au PC |
| Capteur de flamme 3 ou 4 broches (KY-026 / IR) | détecte la flamme (sortie DO) |
| Servo SG90 n°1 « capteur » | le capteur est collé dessus, balaie 0° ↔ 180° |
| Servo SG90 n°2 « pompe » | la buse / le tuyau de la pompe est collé dessus |
| Mini pompe à eau 3–5 V + tuyau | lance l'eau jusqu'à extinction de la flamme |
| Module relais 5 V (1 canal) **ou** MOSFET/transistor + diode 1N4007 | commande la pompe (l'Arduino ne peut pas l'alimenter directement) |
| Buzzer **actif** 5 V | alarme sonore |
| LED rouge + résistance 220 Ω | alarme lumineuse |
| Alimentation 5 V externe (2 A conseillé) | servos + pompe |

## 2. Câblage (vos broches)
| Composant | Broche composant | Arduino |
|---|---|---|
| Capteur de flamme | VCC / GND / **DO** | 5V / GND / **D2** |
| LED | patte longue (+) → résistance 220 Ω | **D4** |
| LED | patte courte (−) | GND |
| Buzzer actif | + / − | **D5** / GND |
| Relais | IN / VCC / GND | **D7** / 5V / GND |
| Servo détection (capteur collé) | marron / rouge / **orange** | GND / 5V / **D9** |
| Servo pompe (tuyau collé) | marron / rouge / **orange** | GND / 5V / **D10** |
| Pompe | + pompe → **NO** du relais ; **COM** du relais → +5 V ; − pompe → GND | — |

Alimentation : support 2×18650 (fiche DC) dans la prise ronde de l'Arduino Uno + câble USB vers le PC.
Ne jamais brancher les servos ou la pompe directement sur les piles (7,4 V). GND tous communs.
Le servo pompe est au repos à **0°** ; quand le capteur s'arrête à X°, il tourne à X°.

## 3. Montage mécanique
- Les deux servos doivent avoir **le même 0°** et être orientés dans le même sens : ainsi, quand le capteur s'arrête à 70°, le servo pompe tourne à 70° et la buse vise la flamme.
- Pour caler : téléversez le programme sans flamme, les deux servos démarrent à 0° : collez le capteur et le tuyau dans la même direction à 0°.
- Si le tuyau va du côté opposé : `SERVO_POMPE_INVERSE = true`. S'il reste un petit décalage : `CORRECTION_POMPE = 10` (ou −10…).

## 4. Programme Arduino
1. Ouvrir `arduino/FireStation_Arduino/FireStation_Arduino.ino` avec `#define TRAVAIL 1` dans l'IDE Arduino.
2. Outils → Carte : Arduino UNO (ou Nano) ; Outils → Port : le port COM de la carte.
3. Téléverser.
4. Test : ouvrir le moniteur série (9600 bauds) → `READY`. Approchez une flamme (briquet à distance) → `FLAMME:xx`. Tapez `POMPER` puis Entrée → la pompe coule jusqu'à ce que la flamme disparaisse → `FIN` → 4 s plus tard `RELANCE`.
5. **Fermez le moniteur série** avant de lancer Fire Station (un seul programme peut utiliser le port).

Réglages en haut du programme :
- Le capteur réagit à l'envers (alarme sans flamme) → remplacer `digitalRead(pinFlamme) == LOW` par `== HIGH`.
- Relais : HIGH = pompe ON (comme votre ancien code). Si la pompe coule tout le temps et s'arrête pendant le pompage, inversez HIGH/LOW dans la fonction `pompe()`.
- Sensibilité du capteur : tourner le petit potentiomètre bleu du module (la LED du module s'allume devant la flamme).
- Vitesse du balayage : `PAS_BALAYAGE_MS` (25 = 180° en 4,5 s ; plus grand = plus lent).

## 5. Application Qt
1. Qt Maintenance Tool → ajouter le module **Qt Serial Port** pour votre version de Qt (6.7.3 MinGW 64 bits). Sans lui, le projet ne compile pas (`QT += serialport`).
2. Qt Creator → ouvrir `FireStation.pro` → **Compiler → Exécuter qmake** → Exécuter.
3. Branchez l'Arduino sur le PC où tourne l'application. La carte est détectée automatiquement (Arduino, CH340, FTDI, CP210x). Sinon : module Interventions → bouton **Maquette…** → choisir le port COM.
4. Dans le même bouton **Maquette…**, vous pouvez changer l'adresse automatique (par défaut « Rue de la Caserne, Ariana » ; la ville choisit la zone).

## 6. Déroulement
| Étape | Maquette | Application / base commune |
|---|---|---|
| Balayage | servo capteur 0° ↔ 180° | bandeau « balayage en cours » dans Interventions |
| Flamme | capteur s'arrête, servo pompe vise la flamme, buzzer + LED clignotent | nouvelle intervention : Incendie, adresse auto, date/heure auto, gravité **Élevée**, statut **En attente** + fenêtre d'alerte avec **Pomper / Intervenir** |
| Clic « Pomper / Intervenir » | pompe jusqu'à extinction de la flamme, puis pompe, buzzer, LED, moteur s'arrêtent | statut **Terminée** + ligne dans l'historique |
| 4 s plus tard | balayage relancé | — |
| Pas de clic (ou « Ignorer ») | 16 s puis alarme coupée, 4 s puis relance | l'intervention **reste En attente** (historique : « Sans réponse 16 s ») |

L'alerte apparaît quel que soit le module ouvert. Les interventions et la table `HISTORIQUE_CAPTEUR` (créée automatiquement au premier lancement) sont dans la **base commune** (Tailscale) : les 6 PC voient les alertes dans le tableau et dans **Historique capteur**. Seul le PC où l'Arduino est branché affiche la fenêtre « Pomper ».

Tous les CRUD, filtres, statistiques, affectation automatique, plan de départ, PDF et les autres modules sont inchangés.

## Anti-parasites (le capteur marche la 1re fois puis fait des fausses alertes)
Le programme filtre déjà les parasites (9 mesures par lecture, 4 confirmations, servos détachés au repos,
capteur ignoré 0,3 s après le clic du relais, réarmement : le capteur doit être calme 1,5 s avant de relancer).
Côté câblage, faites aussi ceci :
1. **Pompe sur une alimentation séparée** (support 18650 → COM du relais → pompe), jamais sur le 5V de l'Arduino.
2. **Diode 1N4007 en parallèle sur la pompe** (bande grise côté + de la pompe) : supprime le pic de tension du moteur.
3. **Condensateur 470 à 1000 µF** entre + et − de l'alimentation des servos (patte − sur GND).
4. **Tous les GND reliés ensemble** (Arduino, piles, servos, relais, capteur).
5. **Fils du capteur courts et loin** des fils de la pompe et des servos.
6. Régler la **vis bleue du capteur** : sa LED doit s'allumer devant la flamme et s'éteindre sans flamme
   (si elle reste allumée, tournez jusqu'à ce qu'elle s'éteigne juste).
7. Pas de lampe forte ni de soleil face au capteur (il voit l'infrarouge).
