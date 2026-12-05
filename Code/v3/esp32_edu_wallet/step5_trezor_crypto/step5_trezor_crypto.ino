/*
  STEP 5 - Real wallet standards with Trezor's own crypto library
  ---------------------------------------------------------------
  This is the closest an ESP32 gets to "running Trezor One code": it uses
  trezor-crypto (https://github.com/trezor/trezor-crypto, MIT licence), the same
  C library used inside Trezor One firmware, for:
    * BIP39  - 12-word recovery phrase
    * BIP32  - hierarchical deterministic keys
    * BIP44  - derivation path m/44'/1'/0'/0/0 (testnet, first address)

  The Trezor One firmware itself targets an STM32F205 and cannot be flashed to
  an ESP32. See README.md ("Roadmap beyond this repo") for what a fuller port
  involves.

  SETUP: copy the "trezor_crypto" folder from the zip (libraries_to_install/) into your
  Arduino "libraries" folder, then restart the Arduino IDE. It is Trezor's
  crypto source, trimmed for the ESP32. On a PC the library was checked against the
  standard BIP39/BIP44 test phrase ("abandon ... about" -> 1LqBGSKuX5yYUonjxT5qGfpUsXKYYWeabA
  on m/44'/0'/0'/0/0). This sketch itself has not been run on an ESP32 yet.

  Controls:
    A short = next page / next screen
    B long  = generate a new phrase (from the Welcome screen only)
  Write the 12 words on paper. Anyone with the words controls the funds.
*/
#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include "esp_random.h"
#include "qrcode.h"

extern "C" {
#include "bip39.h"
#include "bip32.h"
#include "curves.h"
}

U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);

// Display tuning found in step 3 (reduces rolling-shutter banding when a phone scans the QR).
const uint8_t DISPLAY_CLOCK = 0xF2;   // SH1106 command 0xD5: oscillator / divide ratio
const uint8_t CONTRAST      = 100;

// trezor-crypto needs YOU to provide the platform RNG (its rand.c is not shipped
// in the Arduino library). random32() is built on top of this inside rand.h.
extern "C" void random_buffer(uint8_t* buf, size_t len) { esp_fill_random(buf, len); }

// ---------- tiny button helper ----------
enum BtnEvent { EV_NONE = 0, EV_SHORT = 1, EV_LONG = 2 };
struct Button {
  uint8_t pin; bool state = false, longFired = false; uint32_t lastChange = 0, pressedAt = 0;
  explicit Button(uint8_t p) : pin(p) {}
  void begin() { pinMode(pin, INPUT_PULLUP); }
  BtnEvent poll() {
    bool down = (digitalRead(pin) == LOW); uint32_t now = millis(); BtnEvent ev = EV_NONE;
    if (down != state && now - lastChange > 30) {
      lastChange = now; state = down;
      if (down) { pressedAt = now; longFired = false; } else if (!longFired) ev = EV_SHORT;
    }
    if (state && !longFired && now - pressedAt >= 700) { longFired = true; ev = EV_LONG; }
    return ev;
  }
};
Button btnA(4), btnB(5);

// ---------- wallet state ----------
char     mnemonic[256];       // 12 words, space separated
char     address[64];
const uint32_t TESTNET_P2PKH = 111;

void deriveAddress() {
  uint8_t seed[64];
  // PBKDF2-HMAC-SHA512 with 2048 rounds: takes a few seconds on an ESP32.
  u8g2.clearBuffer(); u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(0, 30, "Deriving keys..."); u8g2.sendBuffer();
  mnemonic_to_seed(mnemonic, "", seed, nullptr);

  HDNode node;
  hdnode_from_seed(seed, 64, SECP256K1_NAME, &node);
  const uint32_t H = 0x80000000;
  hdnode_private_ckd(&node, 44 | H);   // purpose'
  hdnode_private_ckd(&node, 1 | H);    // coin type' (1 = testnet)
  hdnode_private_ckd(&node, 0 | H);    // account'
  hdnode_private_ckd(&node, 0);        // external chain
  hdnode_private_ckd(&node, 0);        // address index 0
  hdnode_fill_public_key(&node);
  hdnode_get_address(&node, TESTNET_P2PKH, address, sizeof(address));

  memset(seed, 0, sizeof(seed));       // wipe secrets from RAM
  memset(&node, 0, sizeof(node));
}

void newWallet() {
  uint8_t entropy[16];                      // 128 bits of entropy = 12 words
  esp_fill_random(entropy, sizeof(entropy));
  const char* m = mnemonic_from_data(entropy, sizeof(entropy));
  memset(entropy, 0, sizeof(entropy));
  strncpy(mnemonic, m, sizeof(mnemonic) - 1);
  mnemonic[sizeof(mnemonic) - 1] = 0;
  mnemonic_clear();
  deriveAddress();
}

// ---------- UI ----------
enum Screen { S_WELCOME, S_WORDS, S_ADDR, S_QR };
Screen screen = S_WELCOME;
int wordPage = 0;                       // 3 pages x 4 words

String wordAt(int idx) {
  int cur = 0; const char* p = mnemonic;
  while (*p) {
    const char* sp = strchr(p, ' ');
    int len = sp ? (sp - p) : strlen(p);
    if (cur == idx) return String(p).substring(0, len);
    p += len; if (*p == ' ') p++; cur++;
  }
  return "";
}

// QR via the esp-qrcode component bundled with the ESP32 core (no library to install).
static void qrDisplay(esp_qrcode_handle_t qr) {
  const int Q = 3;
  int size = esp_qrcode_get_size(qr);
  int sc   = (size * 2 + 2 * Q <= 64) ? 2 : 1;
  int full = size * sc + 2 * Q, ox = (128 - full) / 2;
  u8g2.setDrawColor(1); u8g2.drawBox(ox, 0, full, full); u8g2.setDrawColor(0);
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++)
      if (esp_qrcode_get_module(qr, x, y)) u8g2.drawBox(ox + Q + x * sc, Q + y * sc, sc, sc);
  u8g2.setDrawColor(1);
}

void drawQR(const char* text) {
  esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
  cfg.display_func       = qrDisplay;
  cfg.max_qrcode_version = 6;
  cfg.qrcode_ecc_level   = ESP_QRCODE_ECC_LOW;
  esp_qrcode_generate(&cfg, text);
}

void render() {
  u8g2.clearBuffer(); u8g2.setFont(u8g2_font_6x10_tf);
  switch (screen) {
    case S_WELCOME:
      u8g2.drawStr(0, 10, "Edu Wallet (BIP39)");
      u8g2.drawStr(0, 30, "Hold B: new wallet");
      u8g2.drawStr(0, 44, "Testnet only!");
      break;
    case S_WORDS:
      u8g2.setCursor(0, 10); u8g2.print("Write down "); u8g2.print(wordPage + 1); u8g2.print("/3");
      for (int i = 0; i < 4; i++) {
        int n = wordPage * 4 + i;
        u8g2.setCursor(0, 26 + i * 11);
        u8g2.print(n + 1); u8g2.print(". "); u8g2.print(wordAt(n));
      }
      break;
    case S_ADDR:
      u8g2.drawStr(0, 9, "m/44'/1'/0'/0/0");
      for (int i = 0, y = 26; i < (int)strlen(address); i += 21, y += 11) {
        char line[22]; strncpy(line, address + i, 21); line[21] = 0; u8g2.drawStr(0, y, line);
      }
      break;
    case S_QR: {
      String uri = String("bitcoin:") + address; drawQR(uri.c_str()); break;
    }
  }
  u8g2.sendBuffer();
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22); u8g2.begin();
  u8g2.setContrast(CONTRAST);
  u8g2.sendF("ca", 0xD5, DISPLAY_CLOCK);
  btnA.begin(); btnB.begin();
  render();
}

void loop() {
  BtnEvent a = btnA.poll(), b = btnB.poll();
  if (screen == S_WELCOME && b == EV_LONG) { newWallet(); screen = S_WORDS; wordPage = 0; render(); }
  else if (a == EV_SHORT) {
    if (screen == S_WORDS) { if (++wordPage >= 3) screen = S_ADDR; }
    else if (screen == S_ADDR) screen = S_QR;
    else if (screen == S_QR) screen = S_ADDR;
    render();
  }
}
