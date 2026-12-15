#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Keypad.h>

// --- Pin Definitions ---
#define SS_PIN     5
#define RST_PIN    27

#define BUZZER_PIN 16
#define RGB_RED    17
#define RGB_GREEN  2

// --- Hardware Behavior Flags ---
const bool USE_ACTIVE_BUZZER = true;  // true = active buzzer (digitalWrite), false = passive (tone)
const bool BUZZER_ACTIVE_LOW = true;  // true = LOW sounds buzzer, HIGH silences it (set false if opposite)
const bool COMMON_ANODE      = false; // Set true if RGB LED common pin goes to 3V3

MFRC522 rfid(SS_PIN, RST_PIN);
LiquidCrystal_I2C lcd(0x27, 16, 2);

const byte ROWS = 4;
const byte COLS = 4;
char keys[ROWS][COLS] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};
byte rowPins[ROWS] = {13, 12, 14, 26};
byte colPins[COLS] = {25, 33, 32, 4};
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// Example UIDs: replace with your own cards (see README)
const char* authorizedUIDs[] = {
  "A1 B2 C3 D4",
  "11 22 33 44"
};
const size_t AUTHORIZED_COUNT = sizeof(authorizedUIDs) / sizeof(authorizedUIDs[0]);

const String defaultPIN = "1234";
const size_t MAX_PIN_LEN = 4;
String enteredPIN = "";

bool pinModeActive  = false;
bool isOpen         = false;
bool showingNotice  = false;
bool buzzerBeeping  = false;

unsigned long openStartTime   = 0;
unsigned long noticeStartTime = 0;
unsigned long beepStartTime   = 0;

const unsigned long openDuration      = 4000;
const unsigned long noticeDuration    = 2000;
const unsigned long errorBeepDuration = 2000;

void setRgbColor(bool redOn, bool greenOn) {
  uint8_t redLevel   = COMMON_ANODE ? (redOn ? LOW : HIGH)   : (redOn ? HIGH : LOW);
  uint8_t greenLevel = COMMON_ANODE ? (greenOn ? LOW : HIGH) : (greenOn ? HIGH : LOW);
  digitalWrite(RGB_RED, redLevel);
  digitalWrite(RGB_GREEN, greenLevel);
}

void startErrorBeep() {
  buzzerBeeping = true;
  beepStartTime = millis();
  if (USE_ACTIVE_BUZZER) {
    digitalWrite(BUZZER_PIN, BUZZER_ACTIVE_LOW ? LOW : HIGH);
  } else {
    tone(BUZZER_PIN, 2000, errorBeepDuration);
  }
}

void stopBuzzer() {
  buzzerBeeping = false;
  if (!USE_ACTIVE_BUZZER) {
    noTone(BUZZER_PIN);
  }
  digitalWrite(BUZZER_PIN, BUZZER_ACTIVE_LOW ? HIGH : LOW);
}

void printLine(uint8_t row, const char* text) {
  lcd.setCursor(0, row);
  char buf[17];
  snprintf(buf, sizeof(buf), "%-16s", text);
  lcd.print(buf);
}

void showDefaultScreen() {
  pinModeActive = false;
  showingNotice = false;
  enteredPIN = "";
  setRgbColor(false, false);
  stopBuzzer();
  printLine(0, "Welcome to the");
  printLine(1, "Smart Lab :)");
}

void renderPinLine() {
  char line[17] = "PIN: ";
  for (size_t i = 0; i < enteredPIN.length() && i < 11; i++) {
    line[5 + i] = '*';
    line[6 + i] = '\0';
  }
  printLine(1, line);
}

void showPinPrompt(const char* topLine) {
  pinModeActive = true;
  showingNotice = false;
  enteredPIN = "";
  printLine(0, topLine);
  renderPinLine();
}

void openDoor() {
  pinModeActive = false;
  showingNotice = false;
  isOpen = true;
  openStartTime = millis();
  enteredPIN = "";
  stopBuzzer();
  setRgbColor(false, true);
  printLine(0, "Open");
  printLine(1, "");
}

void resetPinWithNotice(const char* reason) {
  enteredPIN = "";
  pinModeActive = false;
  showingNotice = true;
  noticeStartTime = millis();
  setRgbColor(true, false);
  startErrorBeep();
  printLine(0, reason);
  printLine(1, "Press B to reset");
}

bool isAuthorizedCard(const String& uid) {
  for (size_t i = 0; i < AUTHORIZED_COUNT; i++) {
    if (uid.equalsIgnoreCase(authorizedUIDs[i])) {
      return true;
    }
  }
  return false;
}

void setup() {
  Serial.begin(115200);

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(RGB_RED, OUTPUT);
  pinMode(RGB_GREEN, OUTPUT);
  setRgbColor(false, false);
  stopBuzzer();

  SPI.begin();
  rfid.PCD_Init();
  lcd.init();
  lcd.backlight();
  showDefaultScreen();
}

void loop() {
  unsigned long now = millis();

  if (buzzerBeeping && (now - beepStartTime >= errorBeepDuration)) {
    stopBuzzer();
  }

  if (isOpen && (now - openStartTime >= openDuration)) {
    isOpen = false;
    showDefaultScreen();
  }

  if (showingNotice && !isOpen && (now - noticeStartTime >= noticeDuration)) {
    showingNotice = false;
    setRgbColor(false, false);
    if (pinModeActive) {
      showPinPrompt("Enter PIN:");
    } else {
      showDefaultScreen();
    }
  }

  char key = keypad.getKey();
  if (key) {
    if (key == 'B' && !isOpen) {
      enteredPIN = "";
      pinModeActive = true;
      showingNotice = false;
      stopBuzzer();
      setRgbColor(false, false);
      showPinPrompt("PIN Cleared");
      return;
    }

    if ((key == 'D' || key == 'A') && !isOpen) {
      stopBuzzer();
      setRgbColor(false, false);
      showPinPrompt("S4 PIN Entry:");
      return;
    }

    if (pinModeActive && !isOpen) {
      if (key == 'C') {
        if (enteredPIN == defaultPIN) {
          openDoor();
        } else {
          resetPinWithNotice("Wrong PIN");
        }
      } else if (key == '*') {
        enteredPIN = "";
        renderPinLine();
      } else {
        enteredPIN += key;
        if (enteredPIN.length() > MAX_PIN_LEN) {
          resetPinWithNotice("PIN > 4 digits");
        } else if (enteredPIN.length() == MAX_PIN_LEN && enteredPIN != defaultPIN) {
          resetPinWithNotice("Wrong 4-digit PIN");
        } else {
          renderPinLine();
        }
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

    if (isAuthorizedCard(uid)) {
      openDoor();
    } else {
      setRgbColor(true, false);
      startErrorBeep();
      showPinPrompt("Card Unknown: ID");
    }

    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
  }
}
