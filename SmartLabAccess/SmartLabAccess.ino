#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Keypad.h>

#define SS_PIN  5
#define RST_PIN 27

MFRC522 rfid(SS_PIN, RST_PIN);
LiquidCrystal_I2C lcd(0x27, 16, 2);

const byte ROWS = 4;
const byte COLS = 4;
// On standard 4x4 keypads, the 4th key in row 1 is 'A' or 'S4' depending on silkscreen.
// Adjust 'A' or 'D' below if your keypad labels S4 at a different position.
char keys[ROWS][COLS] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};
byte rowPins[ROWS] = {13, 12, 14, 26};
byte colPins[COLS] = {25, 33, 32, 4};
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

String authorizedUID = "A1 B2 C3 D4"; // Replace with your card UID
String defaultPIN    = "1234";
String enteredPIN    = "";

bool pinModeActive = false;
bool isOpen        = false;
unsigned long openStartTime = 0;
const unsigned long openDuration = 4000;

void showDefaultScreen() {
  pinModeActive = false;
  enteredPIN = "";
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Welcome to the");
  lcd.setCursor(0, 1);
  lcd.print("Smart Lab :)");
}

void showPinPrompt(const char* topLine = "Enter PIN:") {
  pinModeActive = true;
  enteredPIN = "";
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(topLine);
  lcd.setCursor(0, 1);
  lcd.print("PIN: ");
}

void openDoor() {
  pinModeActive = false;
  enteredPIN = "";
  isOpen = true;
  openStartTime = millis();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Open");
}

void denyPin() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Wrong ID");
  delay(1500);
  showPinPrompt("Enter PIN:");
}

void setup() {
  Serial.begin(115200);
  SPI.begin();
  rfid.PCD_Init();
  lcd.init();
  lcd.backlight();
  showDefaultScreen();
}

void loop() {
  if (isOpen && (millis() - openStartTime >= openDuration)) {
    isOpen = false;
    showDefaultScreen();
  }

  char key = keypad.getKey();
  if (key) {
    // 'D' represents S4 on standard 4x4 keypads; change to 'A' if S4 is top-right
    if (key == 'D' && !isOpen) {
      showPinPrompt("S4 PIN Entry:");
    } else if (pinModeActive) {
      if (key == '#') {
        if (enteredPIN == defaultPIN) {
          openDoor();
        } else {
          denyPin();
        }
      } else if (key == '*') {
        enteredPIN = "";
        lcd.setCursor(0, 1);
        lcd.print("PIN:            ");
        lcd.setCursor(5, 1);
      } else if (enteredPIN.length() < 11) {
        enteredPIN += key;
        lcd.setCursor(5 + enteredPIN.length() - 1, 1);
        lcd.print('*');
      }
    }
  }

  if (!isOpen && rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
    String uid = "";
    for (byte i = 0; i < rfid.uid.size; i++) {
      if (i > 0) uid += " ";
      if (rfid.uid.uidByte[i] < 0x10) uid += "0";
      uid += String(rfid.uid.uidByte[i], HEX);
    }
    uid.toUpperCase();
    Serial.println("Scanned UID: " + uid);

    if (uid == authorizedUID) {
      openDoor();
    } else {
      showPinPrompt("Card Unknown: ID");
    }

    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
  }
}