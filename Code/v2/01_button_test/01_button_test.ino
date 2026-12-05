#include <Arduino.h>
#include <U8g2lib.h>
#include <Wire.h>

// SH1106 128x64 I2C Hardware Constructor
U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, /* reset=*/ U8X8_PIN_NONE);

const int BTN_NEXT = 4;
const int BTN_SELECT = 5;

int pressCountNext = 0;
int pressCountSelect = 0;

void setup() {
  Serial.begin(115200);

  pinMode(BTN_NEXT, INPUT_PULLUP);
  pinMode(BTN_SELECT, INPUT_PULLUP);

  u8g2.begin();
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_ncenB08_tr);
  u8g2.drawStr(10, 20, "ESP32 CryptoWallet");
  u8g2.drawStr(25, 40, "Hardware Test");
  u8g2.sendBuffer();
  delay(1500);
}

void loop() {
  bool nextPressed = (digitalRead(BTN_NEXT) == LOW);
  bool selectPressed = (digitalRead(BTN_SELECT) == LOW);

  if (nextPressed) {
    pressCountNext++;
    delay(200); // Simple debounce
  }
  if (selectPressed) {
    pressCountSelect++;
    delay(200); // Simple debounce
  }

  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(0, 12, "--- PIN TEST ---");
  
  char buf1[30];
  char buf2[30];
  snprintf(buf1, sizeof(buf1), "BTN4 (NEXT): %d", pressCountNext);
  snprintf(buf2, sizeof(buf2), "BTN5 (SEL) : %d", pressCountSelect);
  
  u8g2.drawStr(0, 32, buf1);
  u8g2.drawStr(0, 48, buf2);
  u8g2.sendBuffer();
}