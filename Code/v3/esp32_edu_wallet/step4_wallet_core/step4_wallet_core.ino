/*
  STEP 4 - Wallet core: entropy -> private key -> public key -> address -> QR
  --------------------------------------------------------------------------
  EDUCATIONAL ONLY. Use TESTNET. Do not store real funds with this sketch:
    * The private key is saved UNENCRYPTED in flash (Preferences / NVS).
    * No secure element, no flash encryption, no PIN, no side-channel hardening.
    * It does not implement BIP39 seed words - that comes in step 5.

  What you learn:
    1. Collecting entropy (hardware RNG + human button-timing jitter).
    2. A private key is just a 256-bit number below the secp256k1 group order.
    3. Public key = private key x G (elliptic-curve point multiplication).
    4. Address (P2PKH) = Base58Check( version || RIPEMD160(SHA256(pubkey)) ).
    5. Showing the address as text and as a QR code.

  Uses only built-in ESP32 mbedTLS and esp-qrcode, plus the U8g2 library.
  RIPEMD-160 is implemented in this file (the ESP32 core's mbedTLS leaves it out);
  it was checked against the official test vectors.

  Controls:
    A short       = toggle address text <-> QR
    B long (x2)   = create a NEW key (asks for a second long press to confirm,
                    A cancels)
*/
#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <Preferences.h>
#include "qrcode.h"
#include "mbedtls/ecp.h"
#include "mbedtls/bignum.h"
#include "mbedtls/sha256.h"
#include "esp_random.h"

U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);

// Display tuning found in step 3 (reduces rolling-shutter banding when a phone scans the QR).
const uint8_t DISPLAY_CLOCK = 0xF2;   // SH1106 command 0xD5: oscillator / divide ratio
const uint8_t CONTRAST      = 100;
Preferences prefs;

const bool    TESTNET = true;
const uint8_t VERSION_BYTE = TESTNET ? 0x6F : 0x00;   // P2PKH prefix

// ---------- Buttons (same helper as step 2) ----------
enum BtnEvent { EV_NONE = 0, EV_SHORT = 1, EV_LONG = 2 };
struct Button {
  uint8_t pin; bool state = false, longFired = false;
  uint32_t lastChange = 0, pressedAt = 0;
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

// ---------- Crypto helpers ----------
static int rngCb(void*, unsigned char* out, size_t len) { esp_fill_random(out, len); return 0; }

void sha256(const uint8_t* in, size_t len, uint8_t out[32]) {
  mbedtls_sha256(in, len, out, 0);
}

// Mix the hardware RNG with human timing jitter so a weak RNG alone can't
// decide the key. NOTE: ESP32's esp_random() is only fully "true random" when
// Wi-Fi/BT is on; the jitter step below is a deliberate extra safety layer.
void collectEntropy(uint8_t out[32]) {
  const int PRESSES = 24;
  uint8_t pool[32 + PRESSES * 4];
  esp_fill_random(pool, 32);
  int n = 0, last = HIGH;
  while (n < PRESSES) {
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(0, 10, "Gathering entropy");
    u8g2.drawStr(0, 30, "Tap A or B randomly");
    u8g2.setCursor(0, 50); u8g2.print(n); u8g2.print(" / "); u8g2.print(PRESSES);
    u8g2.drawFrame(0, 54, 128, 8);
    u8g2.drawBox(0, 54, (128 * n) / PRESSES, 8);
    u8g2.sendBuffer();

    int now = (digitalRead(4) == LOW || digitalRead(5) == LOW) ? LOW : HIGH;
    if (last == HIGH && now == LOW) {
      uint32_t t = micros() ^ esp_random();
      memcpy(pool + 32 + n * 4, &t, 4);
      n++;
      delay(40);
    }
    last = now;
  }
  sha256(pool, sizeof(pool), out);
}

// ---------- RIPEMD-160 (self-contained; the ESP32 core's mbedTLS doesn't ship it) ----------
static inline uint32_t rmd_rol(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
static uint32_t rmd_f(int j, uint32_t x, uint32_t y, uint32_t z) {
  switch (j / 16) {
    case 0: return x ^ y ^ z;
    case 1: return (x & y) | (~x & z);
    case 2: return (x | ~y) ^ z;
    case 3: return (x & z) | (y & ~z);
    default: return x ^ (y | ~z);
  }
}
static const uint8_t RMD_RL[80] = {
  0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15, 7,4,13,1,10,6,15,3,12,0,9,5,2,14,11,8,
  3,10,14,4,9,15,8,1,2,7,0,6,13,11,5,12, 1,9,11,10,0,8,12,4,13,3,7,15,14,5,6,2,
  4,0,5,9,7,12,2,10,14,1,3,8,11,6,15,13 };
static const uint8_t RMD_RR[80] = {
  5,14,7,0,9,2,11,4,13,6,15,8,1,10,3,12, 6,11,3,7,0,13,5,10,14,15,8,12,4,9,1,2,
  15,5,1,3,7,14,6,9,11,8,12,2,10,0,4,13, 8,6,4,1,3,11,15,0,5,12,2,13,9,7,10,14,
  12,15,10,4,1,5,8,7,6,2,13,14,0,3,9,11 };
static const uint8_t RMD_SL[80] = {
  11,14,15,12,5,8,7,9,11,13,14,15,6,7,9,8, 7,6,8,13,11,9,7,15,7,12,15,9,11,7,13,12,
  11,13,6,7,14,9,13,15,14,8,13,6,5,12,7,5, 11,12,14,15,14,15,9,8,9,14,5,6,8,6,5,12,
  9,15,5,11,6,8,13,12,5,12,13,14,11,8,5,6 };
static const uint8_t RMD_SR[80] = {
  8,9,9,11,13,15,15,5,7,7,8,11,14,14,12,6, 9,13,15,7,12,8,9,11,7,7,12,7,6,15,13,11,
  9,7,15,11,8,6,6,14,12,13,5,14,13,13,7,5, 15,5,8,11,14,14,6,14,6,9,12,9,12,5,15,8,
  8,5,12,9,12,5,14,6,8,13,6,5,15,13,11,11 };
static const uint32_t RMD_KL[5] = {0x00000000, 0x5A827999, 0x6ED9EBA1, 0x8F1BBCDC, 0xA953FD4E};
static const uint32_t RMD_KR[5] = {0x50A28BE6, 0x5C4DD124, 0x6D703EF3, 0x7A6D76E9, 0x00000000};

static void rmd_block(uint32_t h[5], const uint8_t* p) {
  uint32_t X[16];
  for (int i = 0; i < 16; i++)
    X[i] = p[4*i] | (p[4*i+1] << 8) | (p[4*i+2] << 16) | ((uint32_t)p[4*i+3] << 24);
  uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
  uint32_t a2 = a, b2 = b, c2 = c, d2 = d, e2 = e;
  for (int j = 0; j < 80; j++) {
    uint32_t t = rmd_rol(a + rmd_f(j, b, c, d) + X[RMD_RL[j]] + RMD_KL[j / 16], RMD_SL[j]) + e;
    a = e; e = d; d = rmd_rol(c, 10); c = b; b = t;
    t = rmd_rol(a2 + rmd_f(79 - j, b2, c2, d2) + X[RMD_RR[j]] + RMD_KR[j / 16], RMD_SR[j]) + e2;
    a2 = e2; e2 = d2; d2 = rmd_rol(c2, 10); c2 = b2; b2 = t;
  }
  uint32_t t = h[1] + c + d2;
  h[1] = h[2] + d + e2; h[2] = h[3] + e + a2; h[3] = h[4] + a + b2; h[4] = h[0] + b + c2; h[0] = t;
}

// out = RIPEMD160(in[0..len))
void ripemd160_hash(const uint8_t* in, size_t len, uint8_t out[20]) {
  uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
  size_t i = 0;
  for (; i + 64 <= len; i += 64) rmd_block(h, in + i);
  uint8_t tail[128] = {0};
  size_t rem = len - i;
  memcpy(tail, in + i, rem);
  tail[rem] = 0x80;
  size_t tl = (rem < 56) ? 64 : 128;
  uint64_t bits = (uint64_t)len * 8;
  for (int k = 0; k < 8; k++) tail[tl - 8 + k] = (uint8_t)(bits >> (8 * k));
  rmd_block(h, tail);
  if (tl == 128) rmd_block(h, tail + 64);
  for (int k = 0; k < 5; k++) for (int b = 0; b < 4; b++) out[4*k + b] = (uint8_t)(h[k] >> (8 * b));
}

// A valid private key d satisfies 0 < d < N (curve order).
bool isValidKey(const mbedtls_ecp_group& grp, const uint8_t k[32]) {
  mbedtls_mpi d; mbedtls_mpi_init(&d);
  mbedtls_mpi_read_binary(&d, k, 32);
  bool ok = (mbedtls_mpi_cmp_int(&d, 0) > 0) && (mbedtls_mpi_cmp_mpi(&d, &grp.N) < 0);
  mbedtls_mpi_free(&d);
  return ok;
}

// Compressed public key (33 bytes) from a 32-byte private key.
bool derivePublicKey(const uint8_t priv[32], uint8_t pub[33]) {
  mbedtls_ecp_group grp; mbedtls_ecp_group_init(&grp);
  mbedtls_ecp_point Q;   mbedtls_ecp_point_init(&Q);
  mbedtls_mpi d;         mbedtls_mpi_init(&d);
  bool ok = false;
  size_t olen = 0;

  if (mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_SECP256K1) == 0 &&
      mbedtls_mpi_read_binary(&d, priv, 32) == 0 &&
      mbedtls_ecp_mul(&grp, &Q, &d, &grp.G, rngCb, nullptr) == 0 &&
      mbedtls_ecp_point_write_binary(&grp, &Q, MBEDTLS_ECP_PF_COMPRESSED, &olen, pub, 33) == 0 &&
      olen == 33) {
    ok = true;
  }
  mbedtls_mpi_free(&d); mbedtls_ecp_point_free(&Q); mbedtls_ecp_group_free(&grp);
  return ok;
}

String base58check(const uint8_t* payload, size_t len) {
  static const char A[] = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
  uint8_t data[40]; memcpy(data, payload, len);
  uint8_t h1[32], h2[32];
  sha256(payload, len, h1); sha256(h1, 32, h2);
  memcpy(data + len, h2, 4);                    // 4-byte checksum
  int n = len + 4;

  int zeros = 0; while (zeros < n && data[zeros] == 0) zeros++;
  int start = zeros; char rev[64]; int r = 0;
  while (start < n) {                           // repeated divide-by-58
    int rem = 0;
    for (int i = start; i < n; i++) { int v = rem * 256 + data[i]; data[i] = v / 58; rem = v % 58; }
    rev[r++] = A[rem];
    while (start < n && data[start] == 0) start++;
  }
  String s;
  for (int i = 0; i < zeros; i++) s += '1';
  for (int i = r - 1; i >= 0; i--) s += rev[i];
  return s;
}

String addressFromPriv(const uint8_t priv[32]) {
  uint8_t pub[33];
  if (!derivePublicKey(priv, pub)) return "ERR";
  uint8_t sh[32], rip[20], payload[21];
  sha256(pub, 33, sh);
  ripemd160_hash(sh, 32, rip);
  payload[0] = VERSION_BYTE; memcpy(payload + 1, rip, 20);
  return base58check(payload, 21);
}

// ---------- Key storage ----------
uint8_t privKey[32];
String  address;

void createNewKey() {
  mbedtls_ecp_group grp; mbedtls_ecp_group_init(&grp);
  mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_SECP256K1);
  do { collectEntropy(privKey); } while (!isValidKey(grp, privKey));
  mbedtls_ecp_group_free(&grp);
  prefs.putBytes("priv", privKey, 32);          // INSECURE: demo only
  address = addressFromPriv(privKey);
  Serial.println("New address: " + address);    // never print the private key!
}

// ---------- UI ----------
enum Screen { S_ADDR, S_QR, S_CONFIRM };
Screen screen = S_ADDR;

// QR via the esp-qrcode component bundled with the ESP32 core (no library to install).
static void qrDisplay(esp_qrcode_handle_t qr) {
  const int Q = 3;
  int size = esp_qrcode_get_size(qr);
  int sc   = (size * 2 + 2 * Q <= 64) ? 2 : 1;
  int full = size * sc + 2 * Q, ox = (128 - full) / 2;
  u8g2.setDrawColor(1); u8g2.drawBox(ox, 0, full, full);
  u8g2.setDrawColor(0);
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++)
      if (esp_qrcode_get_module(qr, x, y)) u8g2.drawBox(ox + Q + x * sc, Q + y * sc, sc, sc);
  u8g2.setDrawColor(1);
}

void drawQR(const String& text) {
  esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
  cfg.display_func       = qrDisplay;
  cfg.max_qrcode_version = 6;
  cfg.qrcode_ecc_level   = ESP_QRCODE_ECC_LOW;
  esp_qrcode_generate(&cfg, text.c_str());
}

void render() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x10_tf);
  if (screen == S_QR) {
    drawQR("bitcoin:" + address);
  } else if (screen == S_ADDR) {
    u8g2.drawStr(0, 9, TESTNET ? "Receive (TESTNET)" : "Receive (MAINNET)");
    u8g2.drawHLine(0, 12, 128);
    for (int i = 0, y = 26; i < (int)address.length(); i += 21, y += 11) {
      u8g2.drawStr(0, y, address.substring(i, i + 21).c_str());
    }
    u8g2.drawStr(0, 62, "A:QR  hold B:new key");
  } else {
    u8g2.drawStr(0, 12, "ERASE current key?");
    u8g2.drawStr(0, 30, "Hold B again = YES");
    u8g2.drawStr(0, 44, "Tap A        = NO");
  }
  u8g2.sendBuffer();
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  u8g2.begin();
  u8g2.setContrast(CONTRAST);
  u8g2.sendF("ca", 0xD5, DISPLAY_CLOCK);
  btnA.begin(); btnB.begin();
  prefs.begin("wallet", false);

  if (prefs.getBytesLength("priv") == 32) {
    prefs.getBytes("priv", privKey, 32);
    address = addressFromPriv(privKey);
  } else {
    createNewKey();
  }
  render();
}

void loop() {
  BtnEvent a = btnA.poll(), b = btnB.poll();
  if (screen != S_CONFIRM) {
    if (a == EV_SHORT) { screen = (screen == S_ADDR) ? S_QR : S_ADDR; render(); }
    if (b == EV_LONG)  { screen = S_CONFIRM; render(); }
  } else {
    if (a == EV_SHORT) { screen = S_ADDR; render(); }
    if (b == EV_LONG)  { createNewKey(); screen = S_ADDR; render(); }
  }
}
