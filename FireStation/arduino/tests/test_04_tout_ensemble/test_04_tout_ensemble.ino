// =====================================================================
//  TEST 4 - Tout le montage ensemble, SANS Qt (projet caserne, AA4)
//  Touche A -> LED verte + barriere ouverte 3 s puis refermee
//  Touche B -> LED rouge 2 s, barriere reste fermee
//  Autres touches -> affichees dans le Moniteur serie
//  But : verifier que clavier + LED + servo marchent en meme temps
//        et que l'Arduino ne redemarre pas quand le servo bouge.
// =====================================================================
#include <Keypad.h>
#include <Servo.h>

const int PIN_LED_VERTE = 11;
const int PIN_LED_ROUGE = 12;
const int PIN_SERVO     = 10;
const int ANGLE_FERME   = 0;
const int ANGLE_OUVERT  = 90;

const byte LIGNES = 4, COLONNES = 4;
char touches[LIGNES][COLONNES] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};
byte brochesLignes[LIGNES]     = {2, 3, 4, 5};   // R1 R2 R3 R4 (connecteur compte depuis la droite)
byte brochesColonnes[COLONNES] = {6, 7, 8, 9};   // C1 C2 C3 C4
Keypad clavier = Keypad(makeKeymap(touches), brochesLignes, brochesColonnes, LIGNES, COLONNES);
Servo barriere;

void deplacerDoucement(int depart, int arrivee) {
  barriere.attach(PIN_SERVO);
  int pas = (arrivee > depart) ? 1 : -1;
  for (int angle = depart; angle != arrivee + pas; angle += pas) {
    barriere.write(angle);
    delay(15);
  }
  delay(300);
  barriere.detach();
}

void setup() {
  pinMode(PIN_LED_VERTE, OUTPUT);
  pinMode(PIN_LED_ROUGE, OUTPUT);
  Serial.begin(9600);
  barriere.attach(PIN_SERVO);
  barriere.write(ANGLE_FERME);
  delay(500);
  barriere.detach();
  // Ce message s'affiche a chaque demarrage : s'il revient quand le servo bouge,
  // c'est que l'alimentation USB ne suffit pas (voir le guide, partie alimentation).
  Serial.println("DEMARRAGE - A = autorise, B = refuse");
}

void loop() {
  char t = clavier.getKey();
  if (!t) return;
  Serial.print("Touche : ");
  Serial.println(t);

  if (t == 'A') {
    digitalWrite(PIN_LED_ROUGE, LOW);
    digitalWrite(PIN_LED_VERTE, HIGH);
    deplacerDoucement(ANGLE_FERME, ANGLE_OUVERT);
    delay(3000);
    deplacerDoucement(ANGLE_OUVERT, ANGLE_FERME);
    digitalWrite(PIN_LED_VERTE, LOW);
  } else if (t == 'B') {
    digitalWrite(PIN_LED_VERTE, LOW);
    digitalWrite(PIN_LED_ROUGE, HIGH);
    delay(2000);
    digitalWrite(PIN_LED_ROUGE, LOW);
  }
}
