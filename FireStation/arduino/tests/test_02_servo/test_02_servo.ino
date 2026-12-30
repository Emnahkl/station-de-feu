// =====================================================================
//  TEST 2 - Servomoteur SG90 = barriere (projet caserne, AA4)
//  Fil orange (signal) -> D10 ; fil rouge -> rail + (5V) ; fil marron -> rail - (GND)
//  Resultat attendu : la barriere s'ouvre doucement (0 -> 90 deg),
//  reste ouverte 2 s, se referme doucement, attend 2 s, recommence.
// =====================================================================
#include <Servo.h>              // bibliotheque fournie avec l'IDE Arduino

const int PIN_SERVO    = 10;    // fil orange du servo
const int ANGLE_FERME  = 0;     // barriere baissee
const int ANGLE_OUVERT = 90;    // barriere levee

Servo barriere;                 // objet qui pilote le servomoteur

// Deplace le servo degre par degre : mouvement doux = moins de courant d'un coup
void deplacerDoucement(int depart, int arrivee) {
  barriere.attach(PIN_SERVO);                   // on "branche" le signal
  int pas = (arrivee > depart) ? 1 : -1;
  for (int angle = depart; angle != arrivee + pas; angle += pas) {
    barriere.write(angle);
    delay(15);                                  // 15 ms par degre
  }
  delay(300);                                   // laisser finir le mouvement
  barriere.detach();                            // on coupe le signal : le servo ne force plus
}

void setup() {
  Serial.begin(9600);
  barriere.attach(PIN_SERVO);
  barriere.write(ANGLE_FERME);                  // position de depart : fermee
  delay(500);
  barriere.detach();
  Serial.println("Test servo : ouverture / fermeture en boucle");
}

void loop() {
  Serial.println("Ouverture...");
  deplacerDoucement(ANGLE_FERME, ANGLE_OUVERT);
  delay(2000);
  Serial.println("Fermeture...");
  deplacerDoucement(ANGLE_OUVERT, ANGLE_FERME);
  delay(2000);
}
