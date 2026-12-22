# 🌸 Bloom OS — Nova Preview

An experimental pocket desktop and wireless diagnostics console for the **ESP32-S3** with a 1.8-inch ST7735 TFT, a five-pin joystick, CC1101 and nRF24L01+ radios, and an IR LED.

> **Status: development preview, tested on the creator's build as reported by the creator.** The current firmware is a development preview. Menus and some logic have been computer-tested, but this repository does not claim a successful compile on every ESP32 core or confirmed IR compatibility with specific televisions and air conditioners.

Created by **amo**.

## Interface previews

Firmware-based simulated renders, not physical screenshots. Font rendering is approximate; time and signal values are illustrative.

![Landscape preview](assets/Analysis%20output%201.png)

![Portrait preview](assets/Analysis%20output%202.png)

## Highlights

- Desktop, four-column Grid, and Classic interfaces; customizable themes, animated wallpaper, clock and pets.
- Wi-Fi network browser, RSSI graph with signal labels, connection diagnostics and transfer tests.
- Local Network Guardian tools for clients connected to the device hotspot and manual review of router client lists; new-device observations **do not prove intrusion**.
- IR remote application: TV profiles, AC protocol candidates, custom NEC keys, and transmission history. Compatibility depends on model.
- Games, including an original first-person dungeon shooter, plus pet activities.
- CC1101 and nRF24L01+ features for compatible peers and permitted frequencies.

## Hardware

| Part | Connections / notes |
|---|---|
| ESP32-S3 | Use the exact board and flash profile that works with your physical board. |
| ST7735 display | CS GPIO8, DC GPIO9, RST GPIO10; SPI MOSI GPIO11, SCK GPIO12. |
| Joystick | VRX GPIO6, VRY GPIO7, SW GPIO4; **3.3V supply**, GND. |
| CC1101 | SCK GPIO12, SI GPIO11, SO GPIO13, CSn GPIO14, GDO0 GPIO18, GDO2 GPIO5. **3.3V only**. |
| nRF24L01+ | SCK GPIO12, MOSI GPIO11, MISO GPIO13, CSN GPIO15, CE GPIO16; IRQ unused. **3.3V only**. |
| IR LED | GPIO17 drive; read the IR wiring diagram before connecting; proper NPN driver recommended. |

**Read [the full pinout and wiring diagrams](docs/BloomNovaS3-Wiring.pdf) before powering up.** GPIO names are *not* the physical header positions. Verify your exact boards and unlabeled module orientation. Use a common ground and a sufficiently regulated power supply for the PA/LNA nRF module. Attach antennas as appropriate before powering the radios. Power OFF while wiring.

## Software requirements

Arduino IDE with a compatible **ESP32-S3 Arduino core** (ESP32 core and IDF versions can affect compilation). From the tested development environment notes:

- Adafruit GFX Library (2.0.1 noted)
- Adafruit ST7735 and ST7789 Library (1.12.0 noted)
- Adafruit BusIO (dependency)
- RadioLib (8.0.0 noted)
- RF24 by TMRh20 (1.6.2 noted)
- IRremote by Armin Joachimsmeyer (4.7.1 noted)
- Core-provided WiFi, Preferences, WebServer, ESP-IDF helpers, SPI

The versions above reflect the project environment, **not a fully verified reproducible dependency lockfile**. See [docs/INSTALL.md](docs/INSTALL.md).

## Getting started

1. Download the repository as ZIP and extract it.
2. Open `BloomNovaS3/BloomNovaS3.ino` in Arduino IDE.
3. Install the libraries above. Select the ESP32-S3 board configuration matching the *actual flash capacity* of your board, not just its advertised model. Incorrect flash/partition settings can cause boot failures.
4. Click Verify. Address any errors before uploading.
5. Check wiring with power disconnected; connect the device and Upload.
6. Test the joystick, display and each radio separately. IR protocols may vary between models.

**Security:** Wi-Fi credentials may be stored locally by the firmware; the sketch warns that its opt-in NVS network profile is not encrypted by the sketch. Never commit passwords, keys, personal IP/MAC logs, or credentials into a public repository. Use the project only with devices and networks you own or are authorized to test.

## Navigation

The Desktop is the intended default, with Grid and Classic accessible through the layout picker. Hold the joystick button on the home screen to open the layout picker; settings persist when storage is available.

## Contribute and report issues

Please see [CONTRIBUTING.md](CONTRIBUTING.md). For a bug, include your exact ESP32-S3 board, **actual flash size**, display version, Arduino core and library versions, serial output, and steps to reproduce. Remove personal network details.

## Licensing status

**A project-wide open-source license has not yet been selected or applied.** Before making this repository public, review authorship/provenance of the firmware, icons, protocol data, and third-party assets; choose an appropriate license, add `LICENSE`, and acknowledge the original sources. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Public visibility alone does not grant open-source reuse rights.

## Release status

Preview source package; no hardware-tested stable release or published firmware binary is claimed.
