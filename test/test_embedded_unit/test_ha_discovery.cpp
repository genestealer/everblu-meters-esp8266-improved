/**
 * @file test_ha_discovery.cpp
 * @brief Tests for the entity ID keys in core/ha_discovery.h (#277)
 *
 * Every Home Assistant discovery payload in the MQTT build goes through
 * haDiscoveryWithEntityIds() in publishDiscoveryMessage(), with the domain of
 * the topic it is published to. The payloads below use the two layouts that
 * src/main.cpp builds: indented (buildDiscoveryJson and most buttons) and
 * compact (the scan and optional read buttons).
 *
 * Test registration lives in test_runner.cpp.
 */

#include <unity.h>

#include "core/ha_discovery.h"

void test_ha_discovery_sensor_gets_default_entity_id_with_its_domain(void)
{
    const String payload = "{\n"
                           "  \"name\": \"Reading (Total)\",\n"
                           "  \"uniq_id\": \"1234567_everblu_meter_value\",\n"
                           "  \"qos\": 0\n"
                           "}";

    TEST_ASSERT_EQUAL_STRING("{\n"
                             "  \"name\": \"Reading (Total)\",\n"
                             "  \"uniq_id\": \"1234567_everblu_meter_value\","
                             "\"def_ent_id\":\"sensor.1234567_everblu_meter_value\","
                             "\"obj_id\":\"1234567_everblu_meter_value\",\n"
                             "  \"qos\": 0\n"
                             "}",
                             haDiscoveryWithEntityIds("sensor", payload).c_str());
}

void test_ha_discovery_compact_button_gets_default_entity_id_with_its_domain(void)
{
    const String payload = "{\"name\":\"Frequency Scan\",\"uniq_id\":\"1234567_everblu_meter_scan\",\"qos\":0}";

    TEST_ASSERT_EQUAL_STRING("{\"name\":\"Frequency Scan\",\"uniq_id\":\"1234567_everblu_meter_scan\","
                             "\"def_ent_id\":\"button.1234567_everblu_meter_scan\","
                             "\"obj_id\":\"1234567_everblu_meter_scan\",\"qos\":0}",
                             haDiscoveryWithEntityIds("button", payload).c_str());
}

void test_ha_discovery_unprefixed_binary_sensor_keeps_the_bare_id(void)
{
    // ENABLE_METER_PREFIX_IN_ENTITY_IDS 0: no serial in uniq_id, so none in the entity ID.
    const String payload = "{\"uniq_id\":\"everblu_meter_active_reading\"}";

    TEST_ASSERT_EQUAL_STRING("{\"uniq_id\":\"everblu_meter_active_reading\","
                             "\"def_ent_id\":\"binary_sensor.everblu_meter_active_reading\","
                             "\"obj_id\":\"everblu_meter_active_reading\"}",
                             haDiscoveryWithEntityIds("binary_sensor", payload).c_str());
}

void test_ha_discovery_payload_without_unique_id_is_unchanged(void)
{
    // An empty payload removes a retired entity and must stay empty.
    TEST_ASSERT_EQUAL_STRING("", haDiscoveryWithEntityIds("sensor", String("")).c_str());
    TEST_ASSERT_EQUAL_STRING("{\"name\":\"x\"}", haDiscoveryWithEntityIds("sensor", String("{\"name\":\"x\"}")).c_str());
    TEST_ASSERT_EQUAL_STRING("{\"uniq_id\"}", haDiscoveryWithEntityIds("sensor", String("{\"uniq_id\"}")).c_str());
    TEST_ASSERT_EQUAL_STRING("{\"uniq_id\":\"unterminated}",
                             haDiscoveryWithEntityIds("sensor", String("{\"uniq_id\":\"unterminated}")).c_str());
}
