# Archive

Old reviews, reports and superseded guides, kept as a record. They do not describe the current code: some contain claims that later work showed to be wrong. For current guides, see [docs/README.md](../README.md).

| Page | What it was | Current replacement |
| --- | --- | --- |
| [2.1.0 Comprehensive Code Review Report.md](<2.1.0 Comprehensive Code Review Report.md>) | Code review of v2.1.0 | None |
| [CODE_REVIEW_2026-09-09.md](CODE_REVIEW_2026-09-09.md) | Code review of 9 September 2026 | None |
| [CODE_QUALITY_IMPROVEMENTS.md](CODE_QUALITY_IMPROVEMENTS.md) | Code quality changes made after a code review | None |
| [CRITICAL_FIXES_APPLIED.md](CRITICAL_FIXES_APPLIED.md) | Security and stability fixes from one review | None |
| [IMPROVEMENTS_SUMMARY.md](IMPROVEMENTS_SUMMARY.md) | Change summary of an earlier release | None |
| [IMPLEMENTATION_SUMMARY.md](IMPLEMENTATION_SUMMARY.md) | How the optional meter prefix was implemented | [METER_PREFIX_CONFIGURATION.md](../METER_PREFIX_CONFIGURATION.md) |
| [METER_PREFIX_QUICKSTART.md](METER_PREFIX_QUICKSTART.md) | Short version of the meter prefix guide | [METER_PREFIX_CONFIGURATION.md](../METER_PREFIX_CONFIGURATION.md) |
| [REFACTORING_COMPLETE.md](REFACTORING_COMPLETE.md) | Report on splitting the code into reusable modules | None |
| [REUSABILITY_REFACTORING.md](REUSABILITY_REFACTORING.md) | Summary of the same reusability refactor | None |
| [SCHEDULE_AND_HISTORY_EXTRACTION.md](SCHEDULE_AND_HISTORY_EXTRACTION.md) | Extracting the schedule and history modules | None |
| [RADIO_READ_BLOCKING_ANALYSIS.md](RADIO_READ_BLOCKING_ANALYSIS.md) | Investigation of issue #93 (radio reads blocking the loop) | None |
| [DREDZIK_IMPROVEMENTS_TEST_RESULTS.md](DREDZIK_IMPROVEMENTS_TEST_RESULTS.md) | Bench results for Dredzik's radio changes, cited from `src/core/cc1101.cpp` | None |
| [ADAPTIVE_FREQUENCY_FEATURES.md](ADAPTIVE_FREQUENCY_FEATURES.md) | An earlier version of the frequency handling | [FREQUENCY_CALIBRATION_SYSTEM.md](../FREQUENCY_CALIBRATION_SYSTEM.md) |
| [FREQUENCY_CALIBRATION_CHANGES.md](FREQUENCY_CALIBRATION_CHANGES.md) | Change summary for frequency calibration | [FREQUENCY_CALIBRATION_SYSTEM.md](../FREQUENCY_CALIBRATION_SYSTEM.md) |
| [QUICK_REFERENCE.md](QUICK_REFERENCE.md) | "New features" of an earlier release | [MQTT_FIRMWARE.md](../MQTT_FIRMWARE.md), [FREQUENCY_CALIBRATION_SYSTEM.md](../FREQUENCY_CALIBRATION_SYSTEM.md) |
| [ESPHOME_RELEASE_NOTES.md](ESPHOME_RELEASE_NOTES.md) | Notes for the unreleased 2.0.0-esphome version | [ESPHome integration guide](../../ESPHOME/docs/ESPHOME_INTEGRATION_GUIDE.md) |
| [ESPHOME_SPI_INTEGRATION_APPROACH.md](ESPHOME_SPI_INTEGRATION_APPROACH.md) | Why the ESPHome component uses ESPHome's SPI bus (issue #51) | [HARDWARE.md](../HARDWARE.md) |
| [PAYLOAD_ANALYSIS.md](PAYLOAD_ANALYSIS.md) | Early analysis of the meter's reply; several fields are misread | [FRAME_VALIDATION.md](../FRAME_VALIDATION.md) |
| [HARDWARE_OFFLOAD_ANALYSIS.md](HARDWARE_OFFLOAD_ANALYSIS.md) | CC1101 offload study, based on a line coding the meter does not use | [FRAME_VALIDATION.md](../FRAME_VALIDATION.md) |
| [TROUBLESHOOTING_CORRUPTED_READINGS.md](TROUBLESHOOTING_CORRUPTED_READINGS.md) | Walkthrough for decoding bad readings; its byte offsets are wrong | [TROUBLESHOOTING.md](../TROUBLESHOOTING.md#volume-readings-are-wrong) |
| [API_DOCUMENTATION.md](API_DOCUMENTATION.md) | Reference for functions in `src/`; some have since been removed, renamed or moved into classes | The comments in the header files under `src/` |
| [GDO2_FIFO_MANAGEMENT.md](GDO2_FIFO_MANAGEMENT.md) | Design notes for using GDO2 as the CC1101 FIFO threshold signal (issues #83 and #84) | [HARDWARE.md](../HARDWARE.md#gdo2) |
| [SPI_RELIABILITY_GUIDE.md](SPI_RELIABILITY_GUIDE.md) | Investigation of ESP8266 boards corrupting SPI data (issue #20) | [HARDWARE.md](../HARDWARE.md), [TROUBLESHOOTING.md](../TROUBLESHOOTING.md) |
| [ESPHOME_BUILD_NOTES.md](ESPHOME_BUILD_NOTES.md) | How the ESPHome release component was once prepared by hand | [ESPHome developer guide](../../ESPHOME/docs/DEVELOPER_GUIDE.md#component-structure) |
| [chatgpt Introduction to RADIAN Protocol.txt](<chatgpt Introduction to RADIAN Protocol.txt>) and [.docx](<chatgpt Introduction to RADIAN Protocol.docx>) | Unverified AI-generated introduction to RADIAN | None |
