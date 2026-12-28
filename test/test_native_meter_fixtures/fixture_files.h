/**
 * @file fixture_files.h
 * @brief Loaders for the captured meter frames in test/fixtures/meter_frames/
 *
 * Defined in test_native_meter_fixtures.cpp and shared with the other files in
 * this suite.
 */

#ifndef TEST_NATIVE_METER_FIXTURES_FIXTURE_FILES_H
#define TEST_NATIVE_METER_FIXTURES_FIXTURE_FILES_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/// A fully decoded frame from fixtures.lst.
struct Fixture
{
    std::string name;
    std::vector<uint8_t> decoded;
    uint32_t expected_volume;
    uint32_t expected_battery;
    uint32_t expected_counter;
    uint32_t expected_time_start;
    uint32_t expected_time_end;
    bool expected_history_available;
    bool expected_crc_valid;
};

struct FixtureLoadResult
{
    std::vector<Fixture> fixtures;
    bool fixture_file_found;
    size_t data_line_count;
    size_t parse_error_count;
};

/// The oversampled CC1101 receive buffer from raw_frames.lst, before decode.
struct RawFixture
{
    std::string name;
    std::vector<uint8_t> raw;
    uint32_t expected_volume;
    uint32_t expected_battery;
    uint32_t expected_counter;
    uint32_t expected_time_start;
    uint32_t expected_time_end;
    bool expected_history_available;
    bool expected_crc_valid;
};

struct RawFixtureLoadResult
{
    std::vector<RawFixture> fixtures;
    bool fixture_file_found;
    size_t data_line_count;
    size_t parse_error_count;
};

FixtureLoadResult load_fixtures();
RawFixtureLoadResult load_raw_fixtures();

#endif
