#pragma once

// Chip select for the CC1101 on an ESP32 MQTT build (#266). CC1101_CS from
// private.h wins on any ESP32. Otherwise the classic ESP32 uses GPIO 25, the pin
// the ESPHome examples use (the core's SS, GPIO 5, is a strapping pin), and other
// ESP32 chips use the core's SS pin. Host tests check both the default and the
// override, so the default cannot quietly change back.
#if defined(CC1101_CS)
#define CC1101_ESP32_CS_PIN CC1101_CS
#elif defined(CONFIG_IDF_TARGET_ESP32)
#define CC1101_ESP32_CS_PIN 25
#else
#define CC1101_ESP32_CS_PIN SS
#endif
