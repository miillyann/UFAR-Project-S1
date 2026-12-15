# Smart Lab Access Control

An ESP32 prototype that grants access to a lab with a registered RFID card or a 4-digit PIN.
An LCD, an RGB LED and a buzzer show the result. No physical lock is connected yet.

University project (Project S1 - Digital Manufacturing, French University in Armenia) by
Erika Ohanyan, Milena Hovsepyan, Nune Yesayan, Sona Martirosyan and Edgar Isaghulyan.

## Wiring

| Component | ESP32 pins |
|---|---|
| MFRC522 RFID reader (SPI, **3.3 V only**) | SS 5, RST 27, SCK 18, MISO 19, MOSI 23 |
| 16x2 LCD (I2C, address 0x27) | SDA 21, SCL 22 |
| 4x4 keypad | rows 13, 12, 14, 26; columns 25, 33, 32, 4 |
| RGB LED (red and green channels) | red 17, green 2 |
| Buzzer | 16 |

## Setup

1. Install the Arduino IDE and the ESP32 board package.
2. Install the libraries MFRC522, Keypad and LiquidCrystal_I2C.
3. Open `SmartLabAccess/SmartLabAccess.ino`.
4. Upload it, then open the Serial Monitor at 115200 baud.
5. Scan a card, copy its UID into `authorizedUIDs`, set your own `defaultPIN`, and upload again.

The UIDs and PIN in this repository are examples.
If the LED or buzzer works the wrong way round, change `COMMON_ANODE`, `USE_ACTIVE_BUZZER` or `BUZZER_ACTIVE_LOW`.

## Use

- **Card:** hold it near the reader. A registered card shows "Open" and a green light for 4 seconds.
- **PIN:** press A or D, type the 4 digits, then press C.
- **\*** clears the digits. **B** restarts PIN entry.
- An unknown card or a wrong PIN gives a red light and a 2-second error tone.
