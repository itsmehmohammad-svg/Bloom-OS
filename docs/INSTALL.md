# Installation and wiring

Install Arduino IDE and the ESP32 board package, Adafruit GFX, ST7735/ST7789, BusIO, RadioLib, RF24 and IRremote. Select the actual board and flash capacity. Verify compilation before uploading.

| Module | ESP32-S3 GPIO |
|---|---|
| TFT | CS 8, DC 9, RST 10, MOSI 11, SCK 12 |
| Joystick | SW 4, VRX 6, VRY 7 |
| CC1101 | CS 14, GDO0 18, GDO2 5, MOSI 11, SCK 12, MISO 13 |
| nRF24 | CSN 15, CE 16, MOSI 11, SCK 12, MISO 13 |
| IR LED | GPIO17 through 220 ohm resistor to anode; cathode to GND |

Power off before wiring. Common ground; joystick and radios use 3.3V. Check TFT voltage requirements. PA/LNA nRF24 may require a separate regulated 3.3V supply with local decoupling. Verify module pin labels and antenna connections. Test each module separately. Full PDF wiring guide is included in the local project package.
