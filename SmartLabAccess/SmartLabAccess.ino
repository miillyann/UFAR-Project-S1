/*
 * Smart Lab Access Control (ESP32)
 *
 * Purpose : grant access with an authorized RFID card or a 4-digit PIN.
 * Inputs  : MFRC522 RFID reader (SPI), 4x4 matrix keypad.
 * Outputs : 16x2 LCD (I2C), red/green LED, buzzer, Serial log of scanned UIDs.
 *           "Open" is indicated only: this sketch drives no lock or relay.
 * Flow    : setup() initialises hardware; loop() (1) expires timers,
 *           (2) handles one key, (3) polls for a card. No delay() calls here;
 *           timing uses millis().
 * Keys    : A/D start PIN entry, B clear and restart, C submit, * erase all.
 * Cost    : each loop pass is O(N) at most (N = authorized cards); all other
 *           work is bounded by fixed sizes. Memory: O(N).
 */
#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Keypad.h>

// --- Pin Definitions ---
// SPI clock and data lines are not listed: SPI.begin() uses the board defaults.
#define SS_PIN     5    // chip select for the RFID reader
#define RST_PIN    27

#define BUZZER_PIN 16
#define RGB_RED    17
#define RGB_GREEN  2

// --- Hardware Behavior Flags ---
// Active buzzer has its own oscillator; passive needs a square wave from tone().
const bool USE_ACTIVE_BUZZER = true;  // true = active buzzer (digitalWrite), false = passive (tone)
const bool BUZZER_ACTIVE_LOW = true;  // true = LOW sounds buzzer, HIGH silences it (set false if opposite)
const bool COMMON_ANODE      = false; // Set true if RGB LED common pin goes to 3V3

MFRC522 rfid(SS_PIN, RST_PIN);
LiquidCrystal_I2C lcd(0x27, 16, 2);   // 0x27 = I2C address of the LCD backpack

// Matrix keypad: 16 keys on 8 pins. The library drives one column at a time
// and reads the rows to find the closed switch.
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
// Element count derived at compile time, so adding a card needs no other edit.
const size_t AUTHORIZED_COUNT = sizeof(authorizedUIDs) / sizeof(authorizedUIDs[0]);

// [DEFENSE NOTE: the PIN is hard-coded in plain text.]
const String defaultPIN = "1234";
const size_t MAX_PIN_LEN = 4;
String enteredPIN = "";

// State flags
bool pinModeActive  = false;  // digits are being collected
bool isOpen         = false;  // access currently granted
bool showingNotice  = false;  // temporary error message on screen
bool buzzerBeeping  = false;

// Start times of the three independent timers
unsigned long openStartTime   = 0;
unsigned long noticeStartTime = 0;
unsigned long beepStartTime   = 0;

const unsigned long openDuration      = 4000;  // ms
const unsigned long noticeDuration    = 2000;
const unsigned long errorBeepDuration = 2000;

// A common-anode LED lights when its pin is LOW, so the levels are inverted.
void setRgbColor(bool redOn, bool greenOn) {
  uint8_t redLevel   = COMMON_ANODE ? (redOn ? LOW : HIGH)   : (redOn ? HIGH : LOW);
  uint8_t greenLevel = COMMON_ANODE ? (greenOn ? LOW : HIGH) : (greenOn ? HIGH : LOW);
  digitalWrite(RGB_RED, redLevel);
  digitalWrite(RGB_GREEN, greenLevel);
}

// Starts the beep and returns at once; loop() switches it off later.
void startErrorBeep() {
  buzzerBeeping = true;
  beepStartTime = millis();
  if (USE_ACTIVE_BUZZER) {
    digitalWrite(BUZZER_PIN, BUZZER_ACTIVE_LOW ? LOW : HIGH);
  } else {
    tone(BUZZER_PIN, 2000, errorBeepDuration);  // 2000 Hz
  }
}

void stopBuzzer() {
  buzzerBeeping = false;
  if (!USE_ACTIVE_BUZZER) {
    noTone(BUZZER_PIN);
  }
  // Drive the idle level.
  digitalWrite(BUZZER_PIN, BUZZER_ACTIVE_LOW ? HIGH : LOW);
}

// Pads to 16 characters to overwrite old text without lcd.clear() (no flicker).
// The 17th byte holds the '\0'; snprintf truncates longer text safely.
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

// Masks the PIN with '*'. The i < 11 bound keeps index 6+i inside line[17].
void renderPinLine() {
  char line[17] = "PIN: ";  // remaining bytes are zero-initialised
  for (size_t i = 0; i < enteredPIN.length() && i < 11; i++) {
    line[5 + i] = '*';
    line[6 + i] = '\0';
  }
  printLine(1, line);
}

// Enters PIN mode. It leaves the LED and buzzer as they are.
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

// Error path: red LED, beep and message. Leaves PIN mode.
void resetPinWithNotice(const char* reason) {
  enteredPIN = "";
  pinModeActive = false;
  showingNotice = true;
  noticeStartTime = millis();
  setRgbColor(true, false);
  startErrorBeep();
  printLine(0, reason);
  printLine(1, "Press B to reset");  // the screen also resets by itself after 2 s
}

// Linear search: enough for a handful of cards, no sorting needed.
// const String& avoids copying the String.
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
  stopBuzzer();  // important for active-low: a LOW pin would sound it

  SPI.begin();
  rfid.PCD_Init();
  lcd.init();
  lcd.backlight();
  showDefaultScreen();
}

void loop() {
  unsigned long now = millis();

  // Unsigned subtraction stays correct when millis() wraps (about 49.7 days).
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
    // [DEFENSE NOTE: the first branch is unreachable, because every path that
    //  sets pinModeActive also clears showingNotice. Harmless.]
    if (pinModeActive) {
      showPinPrompt("Enter PIN:");
    } else {
      showDefaultScreen();
    }
  }

  char key = keypad.getKey();  // non-blocking; '\0' (false) if no new press
  if (key) {
    if (key == 'B' && !isOpen) {
      enteredPIN = "";
      pinModeActive = true;
      showingNotice = false;
      stopBuzzer();
      setRgbColor(false, false);
      showPinPrompt("PIN Cleared");
      return;  // ends this pass only; loop() is called again immediately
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
        // Digits and '#' land here.
        enteredPIN += key;
        // [DEFENSE NOTE: a wrong PIN is rejected at the 4th key, so "> 4" only
        //  happens after a correct PIN. This also reveals that the 4 digits
        //  were right before C is pressed.]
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

  // Short-circuit: the reader is not polled while access is open.
  if (!isOpen && rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
    // Format bytes as "A1 B2 0C D4" to match the stored strings.
    String uid = "";
    for (byte i = 0; i < rfid.uid.size; i++) {
      if (i > 0) uid += " ";
      if (rfid.uid.uidByte[i] < 0x10) uid += "0";  // HEX drops the leading zero
      uid += String(rfid.uid.uidByte[i], HEX);
    }
    uid.toUpperCase();
    Serial.println("Scanned UID: " + uid);

    if (isAuthorizedCard(uid)) {
      openDoor();
    } else {
      // Unknown card falls back to PIN entry.
      // [DEFENSE NOTE: the red LED stays on until a later action changes it.]
      setRgbColor(true, false);
      startErrorBeep();
      showPinPrompt("Card Unknown: ID");
    }

    rfid.PICC_HaltA();       // halt the card so it is not re-read continuously
    rfid.PCD_StopCrypto1();  // ends MIFARE encryption; precautionary here
  }
}
