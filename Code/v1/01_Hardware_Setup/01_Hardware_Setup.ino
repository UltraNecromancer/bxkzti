#include <Wire.h>               // Include Wire library for I2C communication
#include <Adafruit_GFX.h>       // Include core graphics library
#include <Adafruit_SH110X.h>    // Updated: Include modern unified driver library for SH110X screens

#define SCREEN_WIDTH 128        // OLED display width, in pixels
#define SCREEN_HEIGHT 64        // OLED display height, in pixels
#define OLED_RESET    -1        // Reset pin shared with Arduino reset pin (-1 if no reset pin)

// Updated: Create a display instance explicitly matching the SH1106G class framework architecture
Adafruit_SH1106G display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET); 

const int BUTTON_NEXT = 4;      // Assign GPIO 4 for navigating menu
const int BUTTON_SELECT = 5;    // Assign GPIO 5 for selecting an option
int currentMenu = 0;            // Variable to track the active screen index

void setup() {
  Serial.begin(115200);         // Start serial communications for debugging
  
  pinMode(BUTTON_NEXT, INPUT_PULLUP);   // Configure pin 4 as input with internal pull-up
  pinMode(BUTTON_SELECT, INPUT_PULLUP); // Configure pin 5 as input with internal pull-up

  // Updated: Initialize I2C configuration using new initialization parameters for SH110X
  // 0x3C is the target address; 'true' dynamically resets the internal layout values
  display.begin(0x3C, true); 
  
  display.clearDisplay();              // Clear the library's internal buffer graphics
  display.setTextSize(1);              // Set font size to minimum layout size
  display.setTextColor(SH110X_WHITE);  // Updated: Use library specific color constant parameters flags
  display.setCursor(0,0);              // Position origin cursor at upper left pixel boundary
  display.println("Crypto Wallet Booting..."); // Draw initial baseline string structure
  display.display();                   // Push frame buffer contents to the physical hardware
  delay(2000);                         // Wait 2 seconds to let users read text
}

void loop() {
  // Read next pin state; active state pushes pin value to LOW
  if (digitalRead(BUTTON_NEXT) == LOW) {
    currentMenu = (currentMenu + 1) % 3; // Cycle index configuration safely between 0, 1, and 2
    delay(200);                          // Software debounce limit to intercept duplicate triggers
  }

  // Intercept selection confirmation request
  if (digitalRead(BUTTON_SELECT) == LOW) {
    display.clearDisplay();            // Reset active buffer array
    display.setCursor(0, 0);           // Adjust drawing origin context 
    display.print("Selected Menu: ");   // Write selection indicator tag
    display.println(currentMenu);      // Output active target menu index variable
    display.display();                 // Render updated frame status text
    delay(1000);                       // Yield task execution for 1 second overview
  }

  display.clearDisplay();              // Clear text artifacts prior to redrawing frame loop
  display.setCursor(0, 0);             // Point rendering matrix back to top line bounds
  display.println("--- DIY WALLET ---"); // Print interface branding header frame structure
  display.setCursor(0, 20);            // Lower active text coordinates down by 20 pixels
  
  // Highlight currently targeted workspace array position based on active item index counter
  if (currentMenu == 0) display.println("> 1. Generate Key");
  else if (currentMenu == 1) display.println("> 2. View Address");
  else if (currentMenu == 2) display.println("> 3. Sign Tx");
  
  display.display();                   // Refresh screen state modifications immediately
  delay(50);                           // Brief cycle pause to mitigate CPU pipeline saturation
}
