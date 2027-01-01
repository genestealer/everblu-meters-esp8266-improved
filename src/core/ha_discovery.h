/**
 * @file ha_discovery.h
 * @brief Entity ID keys for the MQTT firmware's Home Assistant discovery payloads
 *
 * MQTT build only. The ESPHome prepare scripts leave this file out of the component.
 */

#ifndef EVERBLU_HA_DISCOVERY_H
#define EVERBLU_HA_DISCOVERY_H

#include <Arduino.h>
#include <string.h>

/**
 * @brief Add def_ent_id and obj_id after the payload's uniq_id, both built from its value
 *
 * Home Assistant 2025.10 and later set a new entity's ID from def_ent_id
 * (default_entity_id), which includes the domain: "sensor.<uniq_id>".
 * Versions before 2025.10 use obj_id (object_id) instead and drop def_ent_id;
 * 2026.4 and later drop obj_id. Neither warns about the key it ignores. Both
 * keys only apply when an entity is first created: an existing entity keeps its
 * ID in the entity registry, keyed by uniq_id.
 *
 * @param domain The domain in the discovery topic (sensor, binary_sensor, button)
 * @param payload A discovery payload. One without uniq_id, such as the empty
 *                payload that removes an entity, is returned unchanged.
 */
inline String haDiscoveryWithEntityIds(const char *domain, const String &payload)
{
    const char *json = payload.c_str();
    const char *key = strstr(json, "\"uniq_id\"");
    if (key == nullptr)
        return payload;
    const char *open = strchr(key + strlen("\"uniq_id\""), '"');
    const char *close = (open != nullptr) ? strchr(open + 1, '"') : nullptr;
    if (close == nullptr)
        return payload;

    const size_t idLength = (size_t)(close - open - 1);
    const size_t insertAt = (size_t)(close + 1 - json);
    String result;
    result.reserve(payload.length() + 2 * idLength + strlen(domain) + 32);
    for (size_t i = 0; i < insertAt; i++)
        result += json[i];
    result += ",\"def_ent_id\":\"";
    result += domain;
    result += '.';
    for (size_t i = 0; i < idLength; i++)
        result += open[1 + i];
    result += "\",\"obj_id\":\"";
    for (size_t i = 0; i < idLength; i++)
        result += open[1 + i];
    result += '"';
    result += json + insertAt;
    return result;
}

#endif // EVERBLU_HA_DISCOVERY_H
