// =====================================================================
//  TEST 3 - Clavier matriciel 4x4 (projet caserne, AA4)
//  Broches du clavier 1..8 (de gauche a droite, clavier vu de face)
//     1 2 3 4 = lignes R1..R4  -> D9 D8 D7 D6
//     5 6 7 8 = colonnes C1..C4 -> D5 D4 D3 D2
//  Bibliotheque : "Keypad" de Mark Stanley et Alexander Brevig
//  Resultat attendu : chaque touche appuyee s'affiche dans le Moniteur serie.
// =====================================================================
#include <Keypad.h>

const byte LIGNES   = 4;
const byte COLONNES = 4;

// Dessin du clavier, exactement comme il est imprime
char touches[LIGNES][COLONNES] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};

byte brochesLignes[LIGNES]     = {2, 3, 4, 5};   // R1 R2 R3 R4 (connecteur compte depuis la droite)
byte brochesColonnes[COLONNES] = {6, 7, 8, 9};   // C1 C2 C3 C4

Keypad clavier = Keypad(makeKeymap(touches), brochesLignes, brochesColonnes, LIGNES, COLONNES);

void setup() {
  Serial.begin(9600);
  Serial.println("Test clavier : appuie sur les 16 touches une par une");
}

void loop() {
  char t = clavier.getKey();        // renvoie 0 si aucune touche n'est appuyee
  if (t) {
    Serial.print("Touche : ");
    Serial.println(t);
  }
}
