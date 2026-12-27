/**
 * @file storage_abstraction.cpp
 * @brief Implementation of platform-independent storage abstraction
 */

#include "storage_abstraction.h"
#include "../core/logging.h"

#include <cstring>
#include <utility>
#include <vector>

// Fallback to ESPHome preferences
#if defined(USE_ESPHOME) || (__has_include("esphome/core/preferences.h"))
#include "esphome/core/preferences.h"
#define EVERBLU_USE_ESPHOME_PREFS 1
#elif defined(ESP8266)
#include <EEPROM.h>
#elif defined(ESP32)
#include <Preferences.h>
static Preferences preferences;

// One NVS entry per key: a separate "<key>_magic" entry overflowed the 15-character NVS key limit (#173).
struct Esp32FloatRecord
{
    uint16_t magic;
    float value;
};
static constexpr size_t NVS_KEY_MAX_LEN = 15;
#endif

#ifdef EVERBLU_USE_ESPHOME_PREFS
namespace
{
// Storage layout shared by save and load. Defined once at file scope so the type
// (and therefore its size) is identical for every access: ESPHome validates a
// preference by length + CRC, so the struct must never change shape between a
// save and a later load.
struct FloatStorage
{
    uint16_t magic_number;
    float data;
};

// Return a cached ESPPreferenceObject for the given key hash, creating it once.
//
// Why caching + in_flash is REQUIRED for values to survive a reboot on ESP8266:
//  * ESPHome assigns each preference a storage slot in make_preference() CALL
//    ORDER, not by hash. Creating a fresh object on every save/load would point
//    save and load at DIFFERENT slots, so a saved value is never found again
//    after a reboot. (The immediate post-save read-back still passes only
//    because it reuses the very same object from the save.)
//  * Default ESP8266 preferences live in RTC memory, which is wiped on a full
//    power cycle. Passing in_flash=true stores the value in the flash sector so
//    it survives power loss. The flag is ignored on ESP32 (NVS keys by hash and
//    already persists correctly).
esphome::ESPPreferenceObject &getFloatPref(uint32_t hash)
{
    static std::vector<std::pair<uint32_t, esphome::ESPPreferenceObject>> cache;
    for (auto &entry : cache)
    {
        if (entry.first == hash)
        {
            return entry.second;
        }
    }
    cache.emplace_back(hash, esphome::global_preferences->make_preference<FloatStorage>(hash, true));
    return cache.back().second;
}
} // namespace
#endif

bool StorageAbstraction::begin()
{
#ifdef EVERBLU_USE_ESPHOME_PREFS
    // ESPHome preferences are auto-initialized
    return true;
#elif defined(ESP8266)
    EEPROM.begin(EEPROM_SIZE);
    return true;
#elif defined(ESP32)
    // Preferences don't need initialization, they're opened per-operation
    return true;
#else
    return false;
#endif
}

bool StorageAbstraction::saveFloat(const char *key, float value, uint16_t magic)
{
#ifdef EVERBLU_USE_ESPHOME_PREFS
    // ESPHome preferences API - use a struct to ensure proper storage
    if (esphome::global_preferences == nullptr)
    {
        LOG_E("everblu_meter", "Cannot save %s: global_preferences is null!", key);
        return false;
    }

    // Create a unique hash for this key
    uint32_t hash = esphome::fnv1_hash(key);
    LOG_D("everblu_meter", "Saving %s (hash: 0x%08X) = %.6f", key, hash, value);

    FloatStorage storage;
    storage.magic_number = magic;
    storage.data = value;

    // Reuse a single cached, flash-backed preference object for this key so the
    // saved value is written to a stable slot and survives reboots (see getFloatPref).
    esphome::ESPPreferenceObject &pref = getFloatPref(hash);
    bool success = pref.save(&storage);

    if (success)
    {
        LOG_I("everblu_meter", "Saved %s = %.6f to ESPHome preferences", key, value);

        // Force sync to ensure data is written to flash
        esphome::global_preferences->sync();
        // Longer delay to ensure flash write completes on ESP8266
        delay(100);

        // Verify the save by reading back the value
        FloatStorage readback;
        readback.magic_number = 0;
        readback.data = 0.0f;

        if (pref.load(&readback))
        {
            if (readback.magic_number == magic && readback.data == value)
            {
                LOG_I("everblu_meter", "✓ Verification PASSED: Read back %.6f with magic 0x%04X", readback.data, readback.magic_number);
            }
            else
            {
                LOG_E("everblu_meter", "✗ Verification FAILED: Wrote %.6f (magic 0x%04X) but read back %.6f (magic 0x%04X)",
                      value, magic, readback.data, readback.magic_number);
                return false;
            }
        }
        else
        {
            LOG_E("everblu_meter", "✗ Verification FAILED: Could not read back value for %s", key);
            return false;
        }
    }
    else
    {
        LOG_E("everblu_meter", "Failed to save %s to ESPHome preferences", key);
    }

    return success;

#elif defined(ESP8266)
    // ESP8266: Use EEPROM with magic number validation
    // Note: This assumes the first float key is at FREQ_OFFSET_ADDR
    // For multiple keys, you'd need a more sophisticated address mapping
    EEPROM.put(FREQ_OFFSET_ADDR, magic);
    EEPROM.put(FREQ_OFFSET_ADDR + 2, value);
    bool success = EEPROM.commit();

    if (success)
    {
        LOG_I("everblu_meter", "Saved %s = %.6f to EEPROM", key, value);
    }
    else
    {
        LOG_E("everblu_meter", "Failed to save %s to EEPROM", key);
    }

    return success;

#elif defined(ESP32)
    if (strlen(key) > NVS_KEY_MAX_LEN)
    {
        LOG_E("everblu_meter", "Cannot save %s: NVS keys are limited to %u characters", key,
              (unsigned)NVS_KEY_MAX_LEN);
        return false;
    }

    preferences.begin("everblu", false); // false = read-write mode

    // NVS entries are typed; builds before v3.5.2 stored this key as a float.
    if (preferences.isKey(key) && preferences.getBytesLength(key) != sizeof(Esp32FloatRecord))
    {
        preferences.remove(key);
    }

    Esp32FloatRecord record;
    record.magic = magic;
    record.value = value;
    size_t written = preferences.putBytes(key, &record, sizeof(record));
    preferences.end();

    bool success = (written == sizeof(record));
    if (success)
    {
        LOG_I("everblu_meter", "Saved %s = %.6f to Preferences", key, value);
    }
    else
    {
        LOG_E("everblu_meter", "Failed to save %s to Preferences", key);
    }

    return success;

#else
    LOG_E("everblu_meter", "Storage not supported on this platform");
    return false;
#endif
}

float StorageAbstraction::loadFloat(const char *key, float defaultValue, uint16_t magic,
                                    float minValue, float maxValue)
{
#ifdef EVERBLU_USE_ESPHOME_PREFS
    // ESPHome preferences API - use same struct as save
    if (esphome::global_preferences == nullptr)
    {
        LOG_E("everblu_meter", "Cannot load %s: global_preferences is null!", key);
        return defaultValue;
    }

    uint32_t hash = esphome::fnv1_hash(key);
    LOG_D("everblu_meter", "Loading %s (hash: 0x%08X)", key, hash);

    // Reuse the same cached, flash-backed preference object as save (see getFloatPref).
    esphome::ESPPreferenceObject &pref = getFloatPref(hash);

    FloatStorage storage;
    storage.magic_number = 0;
    storage.data = defaultValue;

    if (!pref.load(&storage))
    {
        LOG_I("everblu_meter", "No valid data for %s in ESPHome preferences (returning default: %.6f)", key, defaultValue);
        return defaultValue;
    }

    // Validate magic number
    if (storage.magic_number != magic)
    {
        LOG_W("everblu_meter", "Invalid magic number for %s: expected 0x%04X, got 0x%04X (returning default)",
              key, magic, storage.magic_number);
        return defaultValue;
    }

    float value = storage.data;

    // Sanity check: ensure value is within acceptable range
    if (value < minValue || value > maxValue)
    {
        LOG_W("everblu_meter", "Invalid %s value %.6f in preferences (out of range [%.2f, %.2f])",
              key, value, minValue, maxValue);
        return defaultValue;
    }

    LOG_I("everblu_meter", "Loaded %s = %.6f from ESPHome preferences", key, value);
    return value;

#elif defined(ESP8266)
    // ESP8266: Read from EEPROM with magic number validation
    uint16_t storedMagic = 0;
    EEPROM.get(FREQ_OFFSET_ADDR, storedMagic);

    if (storedMagic != magic)
    {
        LOG_I("everblu_meter", "No valid data for %s in EEPROM (magic mismatch)", key);
        return defaultValue;
    }

    float value = 0.0;
    EEPROM.get(FREQ_OFFSET_ADDR + 2, value);

    // Sanity check: ensure value is within acceptable range
    if (value < minValue || value > maxValue)
    {
        LOG_W("everblu_meter", "Invalid %s value %.6f in EEPROM (out of range [%.2f, %.2f])",
              key, value, minValue, maxValue);
        return defaultValue;
    }

    LOG_I("everblu_meter", "Loaded %s = %.6f from EEPROM", key, value);
    return value;

#elif defined(ESP32)
    preferences.begin("everblu", true); // true = read-only mode

    Esp32FloatRecord record;
    record.magic = 0;
    record.value = defaultValue;
    size_t read = preferences.isKey(key) ? preferences.getBytes(key, &record, sizeof(record)) : 0;
    preferences.end();

    if (read != sizeof(record) || record.magic != magic)
    {
        LOG_I("everblu_meter", "No valid data for %s in Preferences", key);
        return defaultValue;
    }

    float value = record.value;

    // Written as a negated range test so a NaN is rejected too
    if (!(value >= minValue && value <= maxValue))
    {
        LOG_W("everblu_meter", "Invalid %s value %.6f in Preferences (out of range [%.2f, %.2f])",
              key, value, minValue, maxValue);
        return defaultValue;
    }

    LOG_I("everblu_meter", "Loaded %s = %.6f from Preferences", key, value);
    return value;

#else
    LOG_E("everblu_meter", "Storage not supported on this platform");
    return defaultValue;
#endif
}

bool StorageAbstraction::hasKey(const char *key)
{
#ifdef EVERBLU_USE_ESPHOME_PREFS
    if (esphome::global_preferences == nullptr)
    {
        return false;
    }
    uint32_t hash = esphome::fnv1_hash(key);
    esphome::ESPPreferenceObject &pref = getFloatPref(hash);
    FloatStorage storage;
    storage.magic_number = 0;
    // A successful load is not enough: clearKey() writes a zeroed magic to the
    // same slot, which still loads successfully. Treat a zeroed magic as absent
    // so hasKey() stays consistent with clearKey() and the other platforms.
    return pref.load(&storage) && storage.magic_number != 0;

#elif defined(ESP8266)
    // For ESP8266, check if magic number is valid
    uint16_t storedMagic = 0;
    EEPROM.get(FREQ_OFFSET_ADDR, storedMagic);
    return (storedMagic == 0xABCD); // Using default magic

#elif defined(ESP32)
    preferences.begin("everblu", true); // Read-only
    bool exists = preferences.isKey(key);
    preferences.end();
    return exists;

#else
    return false;
#endif
}

bool StorageAbstraction::clearKey(const char *key)
{
#ifdef EVERBLU_USE_ESPHOME_PREFS
    if (esphome::global_preferences == nullptr)
    {
        LOG_E("everblu_meter", "Cannot clear %s: global_preferences is null!", key);
        return false;
    }
    uint32_t hash = esphome::fnv1_hash(key);
    // Reuse the same cached, flash-backed preference object as save/load (see getFloatPref)
    // so we invalidate the exact slot loadFloat reads from. Write a zeroed magic so a
    // subsequent loadFloat fails its magic check and returns the caller's default.
    esphome::ESPPreferenceObject &pref = getFloatPref(hash);
    FloatStorage storage;
    storage.magic_number = 0;
    storage.data = 0.0f;
    bool success = pref.save(&storage);
    if (success)
    {
        // Mirror saveFloat(): force the cleared slot out to flash and give the
        // ESP8266 flash write time to complete so the clear survives a reboot.
        esphome::global_preferences->sync();
        delay(100);
    }
    return success;

#elif defined(ESP8266)
    // Clear by setting magic to 0
    EEPROM.put(FREQ_OFFSET_ADDR, (uint16_t)0);
    return EEPROM.commit();

#elif defined(ESP32)
    preferences.begin("everblu", false); // Read-write
    bool success = preferences.remove(key);
    preferences.end();
    return success;

#else
    return false;
#endif
}

bool StorageAbstraction::clearAll()
{
#ifdef EVERBLU_USE_ESPHOME_PREFS
    // ESPHome's preference API has no bulk-erase primitive. Say so, otherwise a
    // caller such as a factory-reset path cannot tell the difference between a
    // failure and a silent no-op. Individual keys can still be cleared with
    // clearKey().
    LOG_W("everblu_meter", "clearAll() is not supported on ESPHome - clear individual keys with clearKey()");
    return false;

#elif defined(ESP8266)
    // Clear entire EEPROM
    for (int i = 0; i < EEPROM_SIZE; i++)
    {
        EEPROM.write(i, 0);
    }
    return EEPROM.commit();

#elif defined(ESP32)
    preferences.begin("everblu", false); // Read-write
    bool success = preferences.clear();
    preferences.end();
    return success;

#else
    return false;
#endif
}
