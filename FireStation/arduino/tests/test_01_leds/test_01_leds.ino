// =====================================================================
//  TEST 1 - Les deux LED (projet caserne, AA4)
//  LED verte  -> broche D11 (via la ligne 5/6 de la breadboard + R1)
//  LED rouge  -> broche D12 (via la ligne 10/11 de la breadboard + R2)
//  Resultat attendu : verte 1 s, rouge 1 s, en boucle.
// =====================================================================
const int PIN_LED_VERTE = 11;   // broche qui alimente la LED verte
const int PIN_LED_ROUGE = 12;   // broche qui alimente la LED rouge

void setup() {
  pinMode(PIN_LED_VERTE, OUTPUT);   // la broche D11 devient une SORTIE
  pinMode(PIN_LED_ROUGE, OUTPUT);   // la broche D12 devient une SORTIE
  Serial.begin(9600);               // ouvre la liaison USB a 9600 bauds
  Serial.println("Test LEDs : verte puis rouge, en boucle");
}

void loop() {
  digitalWrite(PIN_LED_VERTE, HIGH);  // 5 V sur D11 -> la verte s'allume
  digitalWrite(PIN_LED_ROUGE, LOW);   // 0 V sur D12 -> la rouge s'eteint
  Serial.println("VERTE allumee");
  delay(1000);                        // attendre 1 seconde

  digitalWrite(PIN_LED_VERTE, LOW);
  digitalWrite(PIN_LED_ROUGE, HIGH);
  Serial.println("ROUGE allumee");
  delay(1000);
}
