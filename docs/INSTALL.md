# Installation and verification

1. Use Arduino IDE 2.x with the Espressif ESP32 board package appropriate for your actual ESP32-S3 hardware.
2. Install Adafruit GFX, Adafruit ST7735 and ST7789, Adafruit BusIO, RadioLib, RF24 by TMRh20, and IRremote by Armin Joachimsmeyer. The current sketch was developed against RadioLib 8, RF24 1.6.x, IRremote 4.7.x, ST7735 1.12.x, GFX 2.0.x; other versions may require adjustments.
3. Download/unzip this repository, open `BloomNovaS3/BloomNovaS3.ino`, and choose the correct board. **Do not select a 16 MB flash partition scheme for a board whose physical flash is only 4 MB.** Use the known working board/flash configuration.
4. Click **Verify**. If compilation fails, copy the first real compiler error, board settings, and installed library versions to an Issue (remove secrets).
5. Confirm the full diagram `BloomNovaS3-Wiring.pdf`; power OFF to change wiring. All shared SPI signals and grounds must be consistent. The nRF PA/LNA radio may need an external regulated 3.3V supply and local decoupling.
6. Connect USB and Upload. Check the Serial Monitor if it resets unexpectedly.
7. Confirm the boot screen and joystick, then test display, CC1101, nRF, and IR individually. Do not assume a successful SPI register test proves RF operation.

This is not a guaranteed pinout for every clone/module. Follow **signal names** and physical datasheets, not assumed left/right positions.
