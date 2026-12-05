#include <esp_system.h>        // Include core ESP32 system library for hardware functions

String privateKeyHex = "";      // Declare globally accessible string variable for Private Key
String mockAddressHex = "";     // Declare globally accessible string variable for Public Address

void generateKeyPair() {
  uint8_t privateKey[32];       // Allocate 32-byte unsigned integer array (256-bit space)
  
  // Iterate through empty buffer elements to fill entries individually
  for (int i = 0; i < 32; i++) {
    privateKey[i] = esp_random() % 256; // Pull raw unstructured random bytes from hardware entropy unit
  }
  
  privateKeyHex = "";           // Flush staging string containers before parsing contents
  for (int i = 0; i < 32; i++) {
    if (privateKey[i] < 16) privateKeyHex += "0"; // Inject leading zero flag if byte is single character
    privateKeyHex += String(privateKey[i], HEX);   // Parse internal raw format into human readable Hex text
  }

  // Slice private text string to extract 40 hex values to represent standard EVM account sizing layout
  mockAddressHex = "0x" + privateKeyHex.substring(0, 40); 
}

void setup() {
  Serial.begin(115200);         // Bring up internal serial debugging pipeline link speed
  generateKeyPair();            // Execute defined cryptography sequence routine at launch
  
  Serial.println("--- CRYPTO LESSON ---");
  Serial.println("Generated Private Key (KEEP SECRET):");
  Serial.println(privateKeyHex);  // Display raw sensitive keys exclusively through secure local links
  Serial.println("\nDerived Public Address (SHAREABLE):");
  Serial.println(mockAddressHex); // Display derived shareable blockchain ledger account name
}

void loop() {}                  // Keep loop cycle unblocked as process tasks completed during initialization
