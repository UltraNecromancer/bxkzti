trezor_crypto - Arduino packaging of trezor-firmware/crypto
Upstream commit: 005a137a182f50fec4140dbf44cb180eb73a711d
Licence: MIT (see LICENSE). Copyright SatoshiLabs and contributors.

Changes from upstream:
  * Only the files needed for BIP39 / BIP32 / secp256k1 / Base58 addresses are included.
  * options.h: USE_BIP32_CACHE=0, USE_BIP39_CACHE=0 (no secrets cached in RAM),
    USE_BIP32_25519_CURVES=0.
  * rand.c is intentionally omitted. Your sketch must provide:
        extern "C" void random_buffer(uint8_t *buf, size_t len);
    (random32() is an inline helper in rand.h that calls random_buffer.)
  * hmac_sha256 renamed to trezor_hmac_sha256 (clashes with the ESP32 Wi-Fi stack's own symbol).
  * No other source edits.
