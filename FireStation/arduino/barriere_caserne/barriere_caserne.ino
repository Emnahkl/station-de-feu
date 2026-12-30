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
