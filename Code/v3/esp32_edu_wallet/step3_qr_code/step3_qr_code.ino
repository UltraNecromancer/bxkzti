/*
  STEP 3 - Phone-scannable QR codes with U8g2  (+ live display-clock tuning)
  -------------------------------------------------------------------------
  Goals:
    * Generate a QR code on the ESP32 and draw it with U8g2.
    * Learn why QR drawing on a tiny OLED needs care to be scannable.
    * Tune the SH1106 clock so a phone camera doesn't see rolling-shutter bands.

  No extra QR library needed: the ESP32 Arduino core already bundles the
  "esp-qrcode" component, which provides "qrcode.h". (Do NOT also install the
  "QRCode" library from Library Manager - its header has the same name.)

  Rolling-shutter banding
    The OLED is scanned row-group by row-group by its internal oscillator. A
    phone camera also reads out row by row, so the two can beat against each
    other and show dark bands through the QR. The SH1106 "display clock"
    register (command 0xD5) sets the scan speed:
        high nibble = oscillator frequency (0..F, higher = faster)
        low  nibble = divide ratio minus 1  (0 = divide by 1)
    Power-on default is 0x80. Fastest scan is 0xF0.
    TUNE IT LIVE:  Button A = next oscillator frequency
                   Button B = next divide ratio
    Watch your phone camera preview and note which D5 value looks cleanest,
    then hard-code it as DISPLAY_CLOCK below.

  Other things that help scanning:
    * Dark modules on a WHITE block, with a quiet zone (done below).
    * Lower contrast (u8g2.setContrast) - a very bright panel makes bands worse.
    * Phone: lower exposure / tap the QR to focus, hold ~10-15 cm away, or use
      "Pro/Manual" camera mode with a slower shutter (1/60 s or slower).
    * Version 3 (29x29) at 2 px/module = 58 px fits the 64 px height.
*/
#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include "qrcode.h"      // from the ESP32 core (esp-qrcode)

U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);

const uint8_t BTN_A = 4, BTN_B = 5;
const int QUIET = 3;                 // white margin in pixels around the code
uint8_t DISPLAY_CLOCK = 0xF2;        // 0xD5 value: tested best setting (A/B still let you tune live)
uint8_t CONTRAST      = 100;

static int g_qrWidth = 0;

// esp-qrcode calls this with the finished QR; we paint it with U8g2.
static void qrDisplay(esp_qrcode_handle_t qr) {
  int size  = esp_qrcode_get_size(qr);                  // modules per side
  int scale = (size * 2 + 2 * QUIET <= 64) ? 2 : 1;     // pixels per module
  int full  = size * scale + 2 * QUIET;

  u8g2.setDrawColor(1);
  u8g2.drawBox(0, 0, full, full);                       // white background + quiet zone
  u8g2.setDrawColor(0);                                 // dark modules
  for (int y = 0; y < size; y++) {
    for (int x = 0; x < size; x++) {
      if (esp_qrcode_get_module(qr, x, y)) {
        u8g2.drawBox(QUIET + x * scale, QUIET + y * scale, scale, scale);
      }
    }
  }
  u8g2.setDrawColor(1);
  g_qrWidth = full;
}

// Draws the QR at the left of the screen. Returns the width used in pixels.
int drawQR(const char* text) {
  g_qrWidth = 0;
  esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
  cfg.display_func       = qrDisplay;
  cfg.max_qrcode_version = 6;
  cfg.qrcode_ecc_level   = ESP_QRCODE_ECC_LOW;
  esp_qrcode_generate(&cfg, text);
  return g_qrWidth;
}

void drawWrapped(const char* s, int x, int y, int charsPerLine) {
  int len = strlen(s);
  for (int i = 0; i < len; i += charsPerLine) {
    char line[16];
    int n = min(charsPerLine, len - i);
    memcpy(line, s + i, n);
    line[n] = 0;
    u8g2.drawStr(x, y, line);
    y += 9;
  }
}

// Send the SH1106 "set display clock divide ratio / oscillator frequency" command.
void applyDisplayClock() {
  u8g2.sendF("ca", 0xD5, DISPLAY_CLOCK);
}

void redraw() {
  // A well-known TESTNET address used purely as demo data.
  const char* address = "tb1qw508d6qejxtdg4y5r3zarvary0c5xw7kxpjzsx";
  String uri = String("bitcoin:") + address;

  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_5x7_tf);
  int w = drawQR(uri.c_str());
  if (w == 0) {
    u8g2.drawStr(0, 10, "QR failed!");
  } else {
    drawWrapped(address, w + 3, 10, 10);
    char buf[16];
    snprintf(buf, sizeof(buf), "D5=%02X", DISPLAY_CLOCK);
    u8g2.drawStr(w + 3, 56, buf);
    u8g2.drawStr(w + 3, 63, "A:freq B:div");
  }
  u8g2.sendBuffer();
}

void setup() {
  Serial.begin(115200);
  pinMode(BTN_A, INPUT_PULLUP);
  pinMode(BTN_B, INPUT_PULLUP);
  Wire.begin(21, 22);
  u8g2.begin();
  u8g2.setContrast(CONTRAST);
  applyDisplayClock();
  redraw();
}

void loop() {
  bool changed = false;
  if (digitalRead(BTN_A) == LOW) {          // oscillator frequency: high nibble
    DISPLAY_CLOCK = (DISPLAY_CLOCK & 0x0F) | (((DISPLAY_CLOCK >> 4) + 1) << 4);
    changed = true;
  }
  if (digitalRead(BTN_B) == LOW) {          // divide ratio: low nibble
    DISPLAY_CLOCK = (DISPLAY_CLOCK & 0xF0) | (((DISPLAY_CLOCK & 0x0F) + 1) & 0x0F);
    changed = true;
  }
  if (changed) {
    applyDisplayClock();
    redraw();
    Serial.printf("0xD5 = 0x%02X\n", DISPLAY_CLOCK);
    delay(250);                              // simple debounce / repeat limiter
  }
}
