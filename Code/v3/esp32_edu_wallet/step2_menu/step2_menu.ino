/*
  STEP 2 - Two-button menu UI
  ---------------------------
  Goals:
    * Debounce buttons and tell short presses from long presses.
    * Build a menu that one hand can drive with only two buttons
      (the same interaction model the real Trezor One uses).

  Controls:
    A short  = next item
    B short  = select
    B long   = back / cancel
*/
#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>

U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);

// ---------- Button helper ----------
enum BtnEvent { EV_NONE = 0, EV_SHORT = 1, EV_LONG = 2 };

struct Button {
  uint8_t  pin;
  bool     state = false;       // debounced "is pressed"
  bool     longFired = false;
  uint32_t lastChange = 0;
  uint32_t pressedAt = 0;

  static const uint32_t DEBOUNCE_MS = 30;
  static const uint32_t LONG_MS     = 700;

  explicit Button(uint8_t p) : pin(p) {}
  void begin() { pinMode(pin, INPUT_PULLUP); }

  // Call every loop. Short press is reported on release; long press fires while held.
  BtnEvent poll() {
    bool down = (digitalRead(pin) == LOW);
    uint32_t now = millis();
    BtnEvent ev = EV_NONE;

    if (down != state && now - lastChange > DEBOUNCE_MS) {
      lastChange = now;
      state = down;
      if (down) { pressedAt = now; longFired = false; }
      else if (!longFired) { ev = EV_SHORT; }
    }
    if (state && !longFired && now - pressedAt >= LONG_MS) {
      longFired = true;
      ev = EV_LONG;
    }
    return ev;
  }
};

Button btnA(4), btnB(5);

// ---------- Menu ----------
const char* const ITEMS[] = { "Show address", "New wallet", "Settings", "About" };
const uint8_t N_ITEMS = sizeof(ITEMS) / sizeof(ITEMS[0]);
uint8_t sel = 0;
int8_t  screen = -1;     // -1 = menu, otherwise index of the opened item

void drawMenu() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(0, 9, "MENU");
  u8g2.drawHLine(0, 12, 128);
  for (uint8_t i = 0; i < N_ITEMS; i++) {
    int y = 25 + i * 12;
    if (i == sel) {
      u8g2.drawBox(0, y - 10, 128, 12);
      u8g2.setDrawColor(0);
      u8g2.drawStr(4, y, ITEMS[i]);
      u8g2.setDrawColor(1);
    } else {
      u8g2.drawStr(4, y, ITEMS[i]);
    }
  }
  u8g2.sendBuffer();
}

void drawPlaceholder() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(0, 10, ITEMS[screen]);
  u8g2.drawHLine(0, 13, 128);
  u8g2.drawStr(0, 35, "(built in later steps)");
  u8g2.drawStr(0, 60, "Hold B: back");
  u8g2.sendBuffer();
}

void setup() {
  Wire.begin(21, 22);
  u8g2.begin();
  btnA.begin();
  btnB.begin();
  drawMenu();
}

void loop() {
  BtnEvent a = btnA.poll();
  BtnEvent b = btnB.poll();

  if (screen < 0) {                       // in the menu
    if (a == EV_SHORT) { sel = (sel + 1) % N_ITEMS; drawMenu(); }
    if (b == EV_SHORT) { screen = sel;              drawPlaceholder(); }
  } else {                                // inside an item
    if (b == EV_LONG)  { screen = -1;               drawMenu(); }
  }
}
