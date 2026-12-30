/*
 * =====================================================================================
 *  FIRE STATION — UN SEUL PROGRAMME ARDUINO POUR LES 3 TRAVAUX
 * =====================================================================================
 *  Chaque travail a SA carte Arduino UNO et SON scénario. Avant de téléverser,
 *  choisissez le travail de la carte branchée en changeant UNE seule ligne :
 *
 *      #define TRAVAIL 1   ->  Maquette capteur de flamme + pompe     (Qt reçoit READY)
 *      #define TRAVAIL 2   ->  Barrière de la caserne (clavier 4x4)    (Qt reçoit PRET)
 *      #define TRAVAIL 3   ->  Badges RFID + écran LCD                 (Qt reçoit RFID_PRET)
 *
 *  Exemple : carte de la maquette -> TRAVAIL 1 -> Téléverser ;
 *            carte de la barrière -> TRAVAIL 2 -> Téléverser ;
 *            carte du lecteur RFID -> TRAVAIL 3 -> Téléverser.
 *
 *  Une seule carte ne peut pas faire les 3 en même temps : les montages utilisent les mêmes
 *  broches (D2, D9, D10...). L'application Fire Station reconnaît toute seule chaque carte
 *  (même si les 3 sont branchées sur le même PC).
 *
 *  Bibliothèques : Servo (incluse)  ·  Keypad (Mark Stanley) pour le travail 2
 *                  MFRC522 (GithubCommunity) + LiquidCrystal I2C (Frank de Brabander) pour le travail 3
 *  Fermez Fire Station et le moniteur série avant de téléverser.
 * =====================================================================================
 */

// >>>>>>>>>>>>>>>>>>>>>>>>>>>  CHOISIR LE TRAVAIL ICI  <<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<
#define TRAVAIL 1
// >>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>

#if TRAVAIL < 1 || TRAVAIL > 3
#error "TRAVAIL doit valoir 1 (flamme), 2 (barriere) ou 3 (badges RFID)"
#endif


// #####################################################################################
//  TRAVAIL 1 — MAQUETTE CAPTEUR DE FLAMME + POMPE
// #####################################################################################
#if TRAVAIL == 1

/*
 * ===========================================================================
 *  Fire Station — Maquette « capteur de flamme »   (Arduino UNO)
 *  Version STABLE : filtre anti-parasites, réarmement, servos sans tremblement
 * ===========================================================================
 *  BROCHES :
 *    Capteur de flamme DO -> D2  (LOW = flamme)
 *    LED (+ 220 ohms)     -> D4
 *    Buzzer actif         -> D5
 *    Relais pompe IN      -> D7  (HIGH = pompe en marche)
 *    Servo détection      -> D9
 *    Servo pompe (tuyau)  -> D10
 *
 *  SCÉNARIO :
 *  1. Le servo de détection balaie 0° <-> 180° lentement.
 *  2. Flamme CONFIRMÉE : le servo de détection s'arrête sur la flamme, le tuyau tourne
 *     vers le même angle, buzzer + LED clignotent -> « FLAMME:<angle> »
 *     (l'application crée l'intervention « En attente »).
 *  3. Bouton « Pomper » -> « POMPER » : l'eau coule TANT QUE la flamme est détectée.
 *     Plus de flamme pendant 0,5 s -> pompe, buzzer, LED arrêtés, tuyau à 0° -> « FIN ».
 *  4. Pas de clic en 16 s (ou « Ignorer ») -> « TIMEOUT » (reste « En attente »).
 *  5. Pause 4 s, puis RÉARMEMENT : on attend que le capteur ne voie plus rien
 *     (1,5 s de calme) avant de relancer -> « RELANCE ».
 *
 *  ANTI-PARASITES (pourquoi ça marchait la 1re fois puis plus) :
 *   - chaque lecture du capteur = 9 mesures, il en faut au moins 7 « flamme » ;
 *   - une flamme doit être vue sur 4 pas de suite pendant le balayage ;
 *   - on ne lit pas le capteur juste après un mouvement de servo ou un clic du relais ;
 *   - les servos sont « détachés » quand ils ne bougent pas (plus de tremblement ni de bruit) ;
 *   - après chaque alerte, le capteur doit redevenir calme avant de relancer ;
 *   - les commandes reçues pendant la pause sont vidées (pas de « POMPER » en retard).
 *
 *  Messages vers le PC : READY, FLAMME:<angle>, POMPE, FIN, TIMEOUT, RELANCE
 *  (ne pas ajouter d'autres Serial.print : l'application lit ces mots)
 * ===========================================================================
 */
#include <Servo.h>

// ========== BROCHES ==========
const int flamme = 2;
const int led = 4;
const int buzzer = 5;
const int relais = 7;
const int servoCapteurPin = 9;
const int servoPompePin = 10;

// ========== RÉGLAGES ==========
const unsigned long PAS_BALAYAGE_MS     = 30;     // 1° toutes les 30 ms (180° en 5,4 s)
const int           CONFIRMATIONS       = 4;      // pas de suite avec flamme pour confirmer
const int           MESURES_PAR_LECTURE = 9;      // filtre : 9 mesures par lecture...
const int           MESURES_FLAMME_MIN  = 7;      // ...dont au moins 7 « flamme »
const unsigned long ATTENTE_REPONSE_MS  = 16000;  // 16 s pour cliquer sur « Pomper »
const unsigned long LECTURE_POMPAGE_MS  = 100;    // lecture toutes les 100 ms pendant le pompage
const int           ABSENCES_POUR_ARRET = 5;      // 5 x 100 ms = 0,5 s sans flamme -> arrêt pompe
const unsigned long DUREE_MIN_POMPE_MS  = 1000;   // au moins 1 s d'eau
const unsigned long CALME_RELAIS_MS     = 300;    // on ignore le capteur 0,3 s après un clic du relais
const unsigned long CLIGNOTEMENT_MS     = 300;    // buzzer + LED : 300 ms ON / 300 ms OFF
const unsigned long PAUSE_RELANCE_MS    = 4000;   // 4 s de pause
const unsigned long CALME_REARMEMENT_MS = 1500;   // capteur calme 1,5 s avant de relancer
const unsigned long REARMEMENT_MAX_MS   = 8000;   // on relance quand même après 8 s
const unsigned long TEMPS_SERVO_MS      = 450;    // temps pour qu'un servo arrive à sa position

// ========== SERVOS ==========
Servo servoCapteur;
Servo servoPompe;

// ========== VARIABLES ==========
int angle = 0;
int direction = 1;
int angleFeu = 0;
int confirmations = 0;
int absenceFlamme = 0;

bool alarmeAllumee = false;
unsigned long debutPompage = 0;
unsigned long dernierClignotement = 0;

String commande = "";

enum Etat { BALAYAGE, ALERTE, POMPAGE, PAUSE };
Etat etat = BALAYAGE;

// ========== FONCTIONS ==========

void pompe(bool marche) {
  digitalWrite(relais, marche ? HIGH : LOW);
}

void alarme(bool marche) {
  alarmeAllumee = marche;
  digitalWrite(led, marche ? HIGH : LOW);
  digitalWrite(buzzer, marche ? HIGH : LOW);
}

void clignoter() {
  if (millis() - dernierClignotement >= CLIGNOTEMENT_MS) {
    dernierClignotement = millis();
    alarme(!alarmeAllumee);
  }
}

// Lecture FILTRÉE du capteur : vrai seulement si la flamme est vue sur la majorité des mesures
bool flammeVue() {
  int oui = 0;
  for (int i = 0; i < MESURES_PAR_LECTURE; i++) {
    if (digitalRead(flamme) == LOW) oui++;
    delayMicroseconds(800);
  }
  return oui >= MESURES_FLAMME_MIN;
}

// Positionner le servo pompe puis le « détacher » (il ne tremble plus et ne fait plus de bruit)
void placerTuyau(int a) {
  servoPompe.attach(servoPompePin);
  servoPompe.write(constrain(a, 0, 180));
  delay(TEMPS_SERVO_MS);
  servoPompe.detach();
}

// Vider les commandes arrivées pendant une pause (évite un « POMPER » en retard)
void viderCommandes() {
  while (Serial.available()) Serial.read();
  commande = "";
}

void arreterPompage() {
  pompe(false);
  alarme(false);
  delay(CALME_RELAIS_MS);       // laisser passer le parasite du relais
  placerTuyau(0);               // retour du tuyau à 0°
  Serial.println("FIN");
  etat = PAUSE;
}

void lireCommande() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      commande.trim();
      commande.toUpperCase();
      if (commande == "POMPER" && etat == ALERTE) {
        pompe(true);
        absenceFlamme = 0;
        debutPompage = millis();
        Serial.println("POMPE");
        etat = POMPAGE;
      }
      commande = "";
    } else if (commande.length() < 20) {
      commande += c;
    }
  }
}

bool attendreCommande() {
  unsigned long debut = millis();
  while (millis() - debut < ATTENTE_REPONSE_MS) {
    lireCommande();
    if (etat == POMPAGE) return true;
    clignoter();
    delay(10);
  }
  return false;
}

// Attendre que le capteur soit calme (plus de flamme) avant de relancer le balayage
void attendreCalme() {
  unsigned long debut = millis();
  unsigned long debutCalme = millis();
  while (millis() - debut < REARMEMENT_MAX_MS) {
    if (flammeVue()) debutCalme = millis();          // encore quelque chose : on recommence à compter
    if (millis() - debutCalme >= CALME_REARMEMENT_MS) return;
    delay(20);
  }
}

// ========== INITIALISATION ==========
void setup() {
  Serial.begin(9600);

  digitalWrite(relais, LOW);    // pompe OFF avant même de configurer la broche
  pinMode(relais, OUTPUT);
  pinMode(flamme, INPUT);
  pinMode(led, OUTPUT);
  pinMode(buzzer, OUTPUT);

  pompe(false);
  alarme(false);

  servoCapteur.attach(servoCapteurPin);
  servoCapteur.write(0);
  placerTuyau(0);

  delay(500);
  viderCommandes();
  Serial.println("READY");
}

// ========== PROGRAMME PRINCIPAL ==========
void loop() {

  switch (etat) {

    // 1. BALAYAGE ------------------------------------------------------------
    case BALAYAGE:

      delay(PAS_BALAYAGE_MS);              // le servo a fini son petit pas : lecture propre

      if (flammeVue()) {
        confirmations++;
        if (confirmations >= CONFIRMATIONS) {
          confirmations = 0;
          angleFeu = angle;

          servoCapteur.detach();           // le servo de détection S'ARRÊTE sur la flamme
          alarme(true);
          dernierClignotement = millis();
          placerTuyau(angleFeu);           // le tuyau vise la flamme

          viderCommandes();
          Serial.print("FLAMME:");
          Serial.println(angleFeu);
          etat = ALERTE;
        }
      } else {
        confirmations = 0;
        angle += direction;
        if (angle >= 180) { angle = 180; direction = -1; }
        if (angle <= 0)   { angle = 0;   direction = 1; }
        servoCapteur.write(angle);
      }
      break;

    // 2. ALERTE : attente du bouton « Pomper » (16 s) ------------------------
    case ALERTE:
      if (attendreCommande() == false) {
        alarme(false);
        placerTuyau(0);
        Serial.println("TIMEOUT");         // l'intervention reste « En attente »
        etat = PAUSE;
      }
      break;

    // 3. POMPAGE : tant que la flamme est détectée ---------------------------
    case POMPAGE: {
      unsigned long duree = millis() - debutPompage;
      clignoter();

      if (duree >= CALME_RELAIS_MS) {      // on ignore le capteur juste après le clic du relais
        if (flammeVue()) absenceFlamme = 0;
        else             absenceFlamme++;
      }

      if (absenceFlamme >= ABSENCES_POUR_ARRET && duree >= DUREE_MIN_POMPE_MS) {
        arreterPompage();                  // pompe, buzzer, LED OFF + « FIN »
      } else {
        delay(LECTURE_POMPAGE_MS);
      }
      break;
    }

    // 4. PAUSE + RÉARMEMENT puis RELANCE --------------------------------------
    case PAUSE:
      delay(PAUSE_RELANCE_MS);
      attendreCalme();                     // le capteur ne doit plus rien voir
      confirmations = 0;
      absenceFlamme = 0;
      viderCommandes();
      servoCapteur.attach(servoCapteurPin);
      servoCapteur.write(angle);           // reprend là où il s'était arrêté
      delay(TEMPS_SERVO_MS);
      Serial.println("RELANCE");
      etat = BALAYAGE;
      break;
  }
}

#endif  // TRAVAIL == 1

// #####################################################################################
//  TRAVAIL 2 — BARRIÈRE DE LA CASERNE (clavier 4x4, LED, servo)
// #####################################################################################
#if TRAVAIL == 2

// =====================================================================
//  AA4 - Caserne de pompiers : "Apres confirmation de l'affectation,
//         le camion quitte la caserne"
//
//  PARTIE IN  : clavier 4x4 -> identifiant de l'intervention
//               chiffres = saisie, * = effacer, # = valider
//  PARTIE OUT : LED verte (autorise), LED rouge (refuse),
//               servomoteur SG90 = barriere de la caserne
//
//  PROTOCOLE SERIE (USB, 9600 bauds, une ligne = un message termine par \n)
//    Arduino -> Qt : PRET            (au demarrage)
//                    ID:<numero>     (demande de depart, ex. ID:12)
//                    INFO:<texte>    (information, Qt peut l'ignorer)
//    Qt -> Arduino : AUTORISE        (depart autorise)
//                    REFUSE          (depart refuse)
//    Sans reponse au bout de 8 s -> REFUSE (barriere fermee par securite)
// =====================================================================
#include <Keypad.h>   // lecture du clavier matriciel
#include <Servo.h>    // pilotage du servomoteur

// ---------------------------------------------------------------- Broches
const byte PIN_LED_VERTE = 11;
const byte PIN_LED_ROUGE = 12;
const byte PIN_SERVO     = 10;

// ---------------------------------------------------------------- Reglages
const int  ANGLE_FERME   = 0;           // barriere baissee
const int  ANGLE_OUVERT  = 90;          // barriere levee
const unsigned long DELAI_REPONSE_MS   = 8000;  // attente maximale de la reponse de Qt
const unsigned long DUREE_OUVERTURE_MS = 5000;  // temps laisse au camion pour sortir
const unsigned long DUREE_REFUS_MS     = 3000;  // duree d'allumage de la LED rouge
const byte LONGUEUR_MAX_ID = 6;                 // 6 chiffres maximum

// ---------------------------------------------------------------- Clavier
const byte LIGNES = 4, COLONNES = 4;
char touches[LIGNES][COLONNES] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};
// Ordre valide par le test 3 (le connecteur du clavier est compte depuis la droite)
byte brochesLignes[LIGNES]     = {2, 3, 4, 5};
byte brochesColonnes[COLONNES] = {6, 7, 8, 9};
Keypad clavier = Keypad(makeKeymap(touches), brochesLignes, brochesColonnes, LIGNES, COLONNES);

Servo barriere;

// ---------------------------------------------------------------- Etat du programme
// SAISIE          : on tape l'identifiant au clavier
// ATTENTE_REPONSE : l'identifiant est envoye, on attend AUTORISE ou REFUSE
enum Etat { SAISIE, ATTENTE_REPONSE };
Etat etat = SAISIE;

String saisie = "";              // chiffres tapes
String ligneRecue = "";          // reponse de Qt en cours de reception
unsigned long debutAttente = 0;  // instant (ms) ou la demande a ete envoyee

// =====================================================================
//  Petites fonctions utiles
// =====================================================================

// Envoie une information lisible (Qt peut l'afficher ou l'ignorer)
void info(const String &message) {
  Serial.print("INFO:");
  Serial.println(message);
}

void eteindreLeds() {
  digitalWrite(PIN_LED_VERTE, LOW);
  digitalWrite(PIN_LED_ROUGE, LOW);
}

// Deplacement doux de la barriere : 1 degre toutes les 15 ms
// (evite les pics de courant qui feraient redemarrer l'Arduino)
void deplacerBarriere(int depart, int arrivee) {
  barriere.attach(PIN_SERVO);
  int pas = (arrivee > depart) ? 1 : -1;
  for (int angle = depart; angle != arrivee + pas; angle += pas) {
    barriere.write(angle);
    delay(15);
  }
  delay(300);
  barriere.detach();             // le servo ne force plus une fois arrive
}

// Signal d'erreur de saisie : 2 clignotements rouges rapides
void clignoterRouge() {
  for (int i = 0; i < 2; i++) {
    digitalWrite(PIN_LED_ROUGE, HIGH);
    delay(150);
    digitalWrite(PIN_LED_ROUGE, LOW);
    delay(150);
  }
}

// OUT - depart autorise : LED verte + ouverture, sortie du camion, fermeture
void autoriserDepart() {
  info("Depart autorise : ouverture de la barriere");
  digitalWrite(PIN_LED_ROUGE, LOW);
  digitalWrite(PIN_LED_VERTE, HIGH);
  deplacerBarriere(ANGLE_FERME, ANGLE_OUVERT);
  delay(DUREE_OUVERTURE_MS);
  deplacerBarriere(ANGLE_OUVERT, ANGLE_FERME);
  digitalWrite(PIN_LED_VERTE, LOW);
  info("Barriere refermee");
}

// OUT - depart refuse : LED rouge, la barriere ne bouge pas
void refuserDepart() {
  info("Depart refuse : barriere fermee");
  digitalWrite(PIN_LED_VERTE, LOW);
  digitalWrite(PIN_LED_ROUGE, HIGH);
  delay(DUREE_REFUS_MS);
  digitalWrite(PIN_LED_ROUGE, LOW);
}

// =====================================================================
//  PARTIE IN : lecture du clavier
// =====================================================================
void gererClavier() {
  // Hors attente, on ignore tout ce qui arrive du PC (reponse en retard...)
  while (Serial.available() > 0) Serial.read();

  char t = clavier.getKey();     // 0 si aucune touche
  if (!t) return;

  if (t >= '0' && t <= '9') {                       // un chiffre
    if (saisie.length() >= LONGUEUR_MAX_ID) {
      info("Identifiant trop long (6 chiffres maximum)");
      clignoterRouge();
      return;
    }
    saisie += t;
    info("Saisie : " + saisie);
  }
  else if (t == '*') {                              // effacer
    saisie = "";
    info("Saisie effacee");
  }
  else if (t == '#') {                              // valider
    if (saisie.length() == 0) {
      info("Aucun identifiant saisi");
      clignoterRouge();
      return;
    }
    long id = saisie.toInt();    // "012" -> 12
    Serial.print("ID:");         // demande envoyee a Qt
    Serial.println(id);
    saisie = "";
    ligneRecue = "";
    debutAttente = millis();
    eteindreLeds();
    etat = ATTENTE_REPONSE;
  }
  else {                                            // A, B, C, D
    info(String("Touche ignoree : ") + t);
  }
}

// =====================================================================
//  Communication : attente de la reponse de Qt
// =====================================================================
void traiterReponse(String reponse) {
  reponse.trim();                // enleve espaces et \r
  reponse.toUpperCase();
  if (reponse == "AUTORISE") {
    autoriserDepart();
    etat = SAISIE;
  } else if (reponse == "REFUSE") {
    refuserDepart();
    etat = SAISIE;
  } else if (reponse.length() > 0) {
    info("Reponse inconnue ignoree : " + reponse);   // on continue d'attendre
  }
}

void attendreReponse() {
  clavier.getKey();              // touches ignorees pendant l'attente

  while (Serial.available() > 0) {
    char c = Serial.read();
    if (c == '\n') {             // fin de ligne : message complet
      traiterReponse(ligneRecue);
      ligneRecue = "";
      if (etat == SAISIE) return;
    } else if (ligneRecue.length() < 20) {
      ligneRecue += c;
    }
  }

  // Perte de communication : pas de reponse a temps -> on refuse
  if (millis() - debutAttente > DELAI_REPONSE_MS) {
    info("Pas de reponse de l'application : depart refuse");
    refuserDepart();
    etat = SAISIE;
  }
}

// =====================================================================
//  Programme principal
// =====================================================================
void setup() {
  pinMode(PIN_LED_VERTE, OUTPUT);
  pinMode(PIN_LED_ROUGE, OUTPUT);
  eteindreLeds();

  barriere.attach(PIN_SERVO);    // barriere fermee au demarrage
  barriere.write(ANGLE_FERME);
  delay(500);
  barriere.detach();

  Serial.begin(9600);
  Serial.println("PRET");        // Qt sait que l'Arduino est pret
}

void loop() {
  if (etat == SAISIE) gererClavier();
  else                attendreReponse();
}

#endif  // TRAVAIL == 2

// #####################################################################################
//  TRAVAIL 3 — BADGES RFID (RC522, LCD, LED, buzzer)
// #####################################################################################
#if TRAVAIL == 3

/*
 * ===========================================================================
 *  Fire Station — 3e travail : identification et vérification des pompiers
 *  Lecteur de badges RFID RC522 + écran LCD 16x2 I2C + LED verte / rouge + buzzer
 * ===========================================================================
 *  « Lorsqu'une intervention est déclenchée, la caserne doit vérifier quels employés
 *    sont présents et disponibles avant de les affecter. »
 *
 *  IN  : le pompier présente son badge devant le RC522 (+ bip du buzzer)
 *        -> l'Arduino lit l'identifiant et l'envoie à l'application Qt :  UID:A033CC55
 *  BD  : Qt cherche l'employé du badge dans la base (EMPLOYE), vérifie qu'il est
 *        « En service » et libre, enregistre sa présence
 *  OUT : Qt répond  LCD:<ligne 1>|<ligne 2>|V   -> LED verte + 1 bip (disponible)
 *                   LCD:<ligne 1>|<ligne 2>|R   -> LED rouge + 3 bips (refusé)
 *        et l'écran LCD affiche l'état.
 *  Sans réponse de l'application en 3 s : « PC NON CONNECTE » (LED rouge).
 *
 *  BRANCHEMENTS (Arduino UNO) :
 *    RC522 :  SDA(SS) -> D10   SCK -> D13   MOSI -> D11   MISO -> D12
 *             RST -> D9        3.3V -> 3.3V (PAS 5V !)    GND -> GND   (IRQ : rien)
 *    LCD I2C : SDA -> A4   SCL -> A5   VCC -> 5V   GND -> GND   (adresse 0x27, sinon 0x3F)
 *    LED verte  : D5 -> résistance 220 ohms -> patte longue ; patte courte -> GND
 *    LED rouge  : D2 -> résistance 220 ohms -> patte longue ; patte courte -> GND
 *    Buzzer actif : + -> D3 ; - -> GND   (facultatif : sans buzzer tout marche)
 *
 *  Bibliothèques (Outils -> Gérer les bibliothèques) :
 *    « MFRC522 » (GithubCommunity)   et   « LiquidCrystal I2C » (Frank de Brabander)
 *
 *  Messages vers le PC : RFID_PRET (démarrage), UID:<hex>
 *  (ne pas ajouter d'autres Serial.print : l'application lit ces lignes)
 * ===========================================================================
 */
#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

#define RFID_SS_PIN  10
#define RFID_RST_PIN 9
#define GREEN_LED    5
#define RED_LED      2
#define BUZZER       3

const unsigned long ATTENTE_REPONSE_MS = 3000;   // réponse de l'application
const unsigned long AFFICHAGE_MS       = 2500;   // temps d'affichage du résultat
const unsigned long ANTI_DOUBLON_MS    = 3000;   // même badge ignoré pendant 3 s

MFRC522 rfid(RFID_SS_PIN, RFID_RST_PIN);
LiquidCrystal_I2C lcd(0x27, 16, 2);

String ligneRecue = "";
String dernierUid = "";
unsigned long dernierPassage = 0;

// ---------------------------------------------------------------------------
void bip(int fois, int duree) {
  for (int i = 0; i < fois; i++) {
    digitalWrite(BUZZER, HIGH);
    delay(duree);
    digitalWrite(BUZZER, LOW);
    if (i < fois - 1) delay(120);
  }
}

void ecrire(const String &l1, const String &l2) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(l1.substring(0, 16));
  lcd.setCursor(0, 1);
  lcd.print(l2.substring(0, 16));
}

void accueil() {
  digitalWrite(GREEN_LED, LOW);
  digitalWrite(RED_LED, LOW);
  ecrire("FIRE STATION", "SCANNEZ BADGE");
}

// Identifiant du badge en hexadécimal, ex. « A033CC55 »
String lireUid() {
  String uid = "";
  for (byte i = 0; i < rfid.uid.size; i++) {
    if (rfid.uid.uidByte[i] < 0x10) uid += "0";
    uid += String(rfid.uid.uidByte[i], HEX);
  }
  uid.toUpperCase();
  return uid;
}

// Réponse de Qt : « LCD:ligne1|ligne2|V » ou « ...|R »
void appliquerReponse(String msg) {
  msg = msg.substring(4);                     // enlève « LCD: »
  int p1 = msg.indexOf('|');
  int p2 = msg.indexOf('|', p1 + 1);
  String l1 = (p1 >= 0) ? msg.substring(0, p1) : msg;
  String l2 = (p1 >= 0 && p2 > p1) ? msg.substring(p1 + 1, p2) : "";
  bool vert = (p2 > 0) && msg.substring(p2 + 1).startsWith("V");

  ecrire(l1, l2);
  digitalWrite(GREEN_LED, vert ? HIGH : LOW);
  digitalWrite(RED_LED, vert ? LOW : HIGH);
  if (vert) bip(1, 150);                      // disponible : 1 bip
  else      bip(3, 90);                       // refusé : 3 bips courts
}

// Attend la réponse de l'application (3 s maximum)
bool attendreReponse() {
  unsigned long debut = millis();
  ligneRecue = "";
  while (millis() - debut < ATTENTE_REPONSE_MS) {
    while (Serial.available()) {
      char c = Serial.read();
      if (c == '\n' || c == '\r') {
        ligneRecue.trim();
        if (ligneRecue.startsWith("LCD:")) {
          appliquerReponse(ligneRecue);
          return true;
        }
        ligneRecue = "";
      } else if (ligneRecue.length() < 60) {
        ligneRecue += c;
      }
    }
  }
  return false;
}

// ---------------------------------------------------------------------------
void setup() {
  Serial.begin(9600);
  SPI.begin();
  rfid.PCD_Init();

  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(BUZZER, OUTPUT);
  digitalWrite(GREEN_LED, LOW);
  digitalWrite(RED_LED, LOW);
  digitalWrite(BUZZER, LOW);

  Wire.begin();
  lcd.init();
  lcd.backlight();
  ecrire("FIRE STATION", "LECTEUR PRET");

  Serial.println("RFID_PRET");                 // l'application reconnaît cette carte
  delay(1500);
  accueil();
}

void loop() {
  if (!rfid.PICC_IsNewCardPresent()) return;
  if (!rfid.PICC_ReadCardSerial())   return;

  String uid = lireUid();
  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();

  // même badge présenté deux fois de suite : on l'ignore pendant 3 s
  if (uid == dernierUid && millis() - dernierPassage < ANTI_DOUBLON_MS) return;
  dernierUid = uid;
  dernierPassage = millis();

  bip(1, 60);                                  // signal sonore : badge lu
  ecrire("VERIFICATION...", uid);
  while (Serial.available()) Serial.read();    // ancienne réponse éventuelle
  Serial.print("UID:");
  Serial.println(uid);                         // -> application Qt

  if (!attendreReponse()) {                    // application fermée / pas de réponse
    ecrire("PC NON CONNECTE", uid);
    digitalWrite(RED_LED, HIGH);
    bip(3, 90);
  }
  delay(AFFICHAGE_MS);
  accueil();
}

#endif  // TRAVAIL == 3
