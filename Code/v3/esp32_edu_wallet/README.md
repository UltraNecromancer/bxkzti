# Educational Hardware Wallet on ESP32 (SH1106 OLED + 2 buttons)

**For learning and TESTNET use only.** An ESP32 has no secure element, and these sketches
keep secrets in ordinary flash/RAM. Never put real funds on a wallet built from this code.

## Hardware

| Part | Connection |
|------|-----------|
| ESP32 DevKit | USB to PC |
| SH1106 128x64 I2C OLED | VCC->3V3, GND->GND, SDA->GPIO21, SCL->GPIO22 |
| Button A | GPIO4 <-> GND (internal pull-up) |
| Button B | GPIO5 <-> GND (internal pull-up) |

## Arduino setup

1. Install the ESP32 board package (Boards Manager, "esp32" by Espressif), select *ESP32 Dev Module*.
2. Library Manager: **U8g2** (olikraus). QR codes use the `qrcode.h` bundled with the ESP32 core
   (esp-qrcode), so do **not** install a separate "QRCode" library - the header names clash.
3. Arduino requires each sketch to live in a folder with the same name. The zip already does this.

## Build order

| Step | Sketch | You learn |
|------|--------|-----------|
| 1 | `step1_hello_display` | Wiring check, U8g2 drawing loop, pull-up buttons |
| 2 | `step2_menu` | Debounce, short/long press, 2-button menu |
| 3 | `step3_qr_code` | Scannable QR on an OLED (dark-on-light, quiet zone, version 3) |
| 4 | `step4_wallet_core` | Entropy, secp256k1 key, hash160, Base58Check address, QR, flash storage |
| 5 | `step5_trezor_crypto` | BIP39 words, BIP32/BIP44 paths using Trezor's own library |

Steps 1-4 compile with just U8g2 and the ESP32 core. Step 5 needs trezor-crypto (below).

## Can it run Trezor One code?

Not the firmware itself. Trezor One runs on an STM32F205 (ARM Cortex-M3) with its own
bootloader, USB stack, flash layout and board support code. The ESP32 is a different CPU
architecture and peripheral set. What *is* reusable:

* **trezor-crypto**: portable C crypto (BIP39/32, secp256k1, hashes). Used in step 5.
* **trezor-common**: protobuf message definitions for talking to Trezor Suite / host tools.
* **Trezor One UX**: 128x64 OLED and two buttons, which matches your hardware, so the
  menu model in step 2 mirrors the real device.

### Installing trezor-crypto (step 5)

The zip includes a ready-made Arduino library in `libraries_to_install/trezor_crypto`.
Copy that folder into your Arduino `libraries` folder (Arduino IDE: File -> Preferences shows
the sketchbook location; the folder is `<sketchbook>/libraries`), then restart the IDE.

It is Trezor's own `crypto` source (MIT licence) trimmed to BIP39/BIP32/secp256k1/Base58, with
`rand.c` left out; step 5 supplies `random_buffer()` from the ESP32 RNG. See the library's
`README.txt` for the exact changes. The one known clash (`hmac_sha256`) is already renamed. If you get another "multiple definition of ..."
at link time, the ESP32's bundled Wi-Fi code defines the same name - tell me the symbol and I'll
rename it in the library.

### Roadmap beyond this repo (a real Trezor-like device)

* Transaction signing with ECDSA (RFC6979) from trezor-crypto, with an on-device review screen.
* USB: ESP32-S3 (native USB) lets you present a HID/WebUSB interface; the classic ESP32
  needs an external USB-UART bridge only.
* PIN entry using the two buttons, wipe after N failures.
* Enable ESP32 **flash encryption** and **secure boot**, and store the seed encrypted (e.g. AES key
  derived from PIN).
* Speak the Trezor protobuf protocol (trezor-common) so Trezor Suite can talk to it.

## Known limits of these sketches

* Step 4 stores the raw key unencrypted in NVS.
* ESP32 `esp_random()` is only cryptographically strong when the RF subsystem is active; step 4
  mixes in button timing to compensate, but treat it as a teaching device.
* Not compiled on hardware by the author: verify each step, especially 4 and 5, on your board.
