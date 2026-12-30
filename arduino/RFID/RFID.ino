#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

#define RFID_SS_PIN 10
#define RFID_RST_PIN 9
#define GREEN_LED 6
#define RED_LED 2

MFRC522 rfid(RFID_SS_PIN, RFID_RST_PIN);
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Replace with your authorized card UID.
byte authorizedUID[] = {0xA0, 0x33, 0xCC, 0x55};
byte authorizedSize = 4;

void setup()
{
  Serial.begin(9600);
  SPI.begin();
  rfid.PCD_Init();
  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  digitalWrite(GREEN_LED, LOW);
  digitalWrite(RED_LED, LOW);
  Wire.begin();
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("MESURA RFID");
  lcd.setCursor(0, 1);
  lcd.print("SYSTEM READY");
  Serial.println("MESURA RFID READY");
  delay(2000);
  lcd.clear();
  lcd.print("SCAN YOUR CARD");
}

void loop()
{
  if (!rfid.PICC_IsNewCardPresent()) return;
  if (!rfid.PICC_ReadCardSerial()) return;
  Serial.print("UID: ");
  bool authorized = true;
  if (rfid.uid.size != authorizedSize) {
    authorized = false;
  } else {
    for (byte i = 0; i < authorizedSize; i++) {
      Serial.print(rfid.uid.uidByte[i], HEX);
      Serial.print(" ");
      if (rfid.uid.uidByte[i] != authorizedUID[i]) authorized = false;
    }
  }
  Serial.println();
  lcd.clear();
  if (authorized) {
    digitalWrite(GREEN_LED, HIGH);
    digitalWrite(RED_LED, LOW);
    lcd.setCursor(0, 0);
    lcd.print("ACCESS GRANTED");
    lcd.setCursor(0, 1);
    lcd.print("WELCOME !");
    Serial.println("AUTHORIZED CARD");
  } else {
    digitalWrite(GREEN_LED, LOW);
    digitalWrite(RED_LED, HIGH);
    lcd.setCursor(0, 0);
    lcd.print("ACCESS DENIED");
    lcd.setCursor(0, 1);
    lcd.print("WRONG CARD!");
    Serial.println("UNAUTHORIZED CARD");
  }
  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
  delay(2500);
  digitalWrite(GREEN_LED, LOW);
  digitalWrite(RED_LED, LOW);
  lcd.clear();
  lcd.print("SCAN YOUR CARD");
}
