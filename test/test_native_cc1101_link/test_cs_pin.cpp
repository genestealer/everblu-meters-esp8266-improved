// CC1101_CS in private.h overrides the default chip select on any ESP32 (#266).
// A translation unit of its own, so the define cannot leak into the other tests.
#define CC1101_CS 5
#include "core/cc1101_cs_pin.h"

#include <unity.h>

void test_cc1101_cs_overrides_the_esp32_chip_select(void)
{
    TEST_ASSERT_EQUAL_INT(5, CC1101_ESP32_CS_PIN);
}
