/*
  STEP 1 - Hello display + button test
  ------------------------------------
  Goals:
    * Confirm wiring of the SH1106 OLED (I2C) and the two buttons.
    * Learn the U8g2 "full buffer" drawing loop: clearBuffer -> draw -> sendBuffer.

  Wiring (ESP32 DevKit):
    OLED VCC -> 3V3      OLED GND -> GND
    OLED SDA -> GPIO 21  OLED SCL -> GPIO 22
    Button A -> GPIO 4 and GND   (internal pull-up, pressed = LOW)
    Button B -> GPIO 5 and GND   (internal pull-up, pressed = LOW)

  Library to install (Library Manager): "U8g2" by oliver
*/
#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>

// SH1106 128x64, hardware I2C, full frame buffer ("_F_").
U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, /* reset=*/ U8X8_PIN_NONE);

const uint8_t BTN_A = 4;
const uint8_t BTN_B = 5;

void setup() {
  Serial.begin(115200);
  pinMode(BTN_A, INPUT_PULLUP);
  pinMode(BTN_B, INPUT_PULLUP);

  Wire.begin(21, 22);   // SDA, SCL (ESP32 defaults)
  u8g2.begin();
  u8g2.setFont(u8g2_font_6x10_tf);
}

void loop() {
  bool a = (digitalRead(BTN_A) == LOW);   // LOW = pressed because of the pull-up
  bool b = (digitalRead(BTN_B) == LOW);

  u8g2.clearBuffer();
  u8g2.drawStr(0, 10, "Edu Wallet - Step 1");
  u8g2.drawHLine(0, 13, 128);
  u8g2.setCursor(0, 30);  u8g2.print(a ? "Button A: PRESSED" : "Button A: -");
  u8g2.setCursor(0, 44);  u8g2.print(b ? "Button B: PRESSED" : "Button B: -");
  u8g2.setCursor(0, 60);  u8g2.print("uptime ");  u8g2.print(millis() / 1000);  u8g2.print("s");
  u8g2.sendBuffer();

  delay(30);
}

/*
  Troubleshooting
    * Blank screen: run an I2C scanner; the OLED is normally at 0x3C.
    * Picture shifted ~2 px or garbled edges: you probably selected an SSD1306
      constructor. SH1106 needs the SH1106 one used above.
    * Buttons always "pressed": check they go to GND, not 3V3.
*/
