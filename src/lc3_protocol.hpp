#pragma once
#include <cstdint>

// Launch Control 3 DAW-mode protocol, on the device's USB "DAW" port. From
// Novation's programmer's reference v1.1; the navigation CCs are only a
// picture there and were checked on a real device (carve4 project).
namespace lc3 {

constexpr uint8_t SYSEX_HEADER[] = {0xF0, 0x00, 0x20, 0x29, 0x02, 0x16};

constexpr uint8_t CC_CH1  = 0xB0;   // buttons
constexpr uint8_t CC_CH7  = 0xB6;   // feature controls
constexpr uint8_t CC_CH16 = 0xBF;   // encoders
constexpr uint8_t NOTE_CH16 = 0x9F;

constexpr uint8_t DAW_MODE_NOTE = 0x0C;   // on NOTE_CH16: 127 enters, 0 leaves

constexpr int ENCODER_LED  = 13;    // 13..28, also the encoders' display targets
constexpr int ENCODER_ROW1 = 77;    // 77..84, relative mode
constexpr int ENCODER_ROW2 = 85;    // 85..92, relative mode
constexpr int RELATIVE_CENTER = 64;

constexpr int BUTTON_FIRST = 37;    // 37..44
constexpr int PAGE_UP     = 106;
constexpr int PAGE_DOWN   = 107;
constexpr int TRACK_LEFT  = 103;
constexpr int TRACK_RIGHT = 102;
constexpr int FUNCTION    = 66;
// Shift is left alone: it is the firmware's own, and while it is down the
// encoders only show their value ("touch") instead of changing it.

// Feature controls, on CC_CH7
constexpr uint8_t FEATURE_MODE          = 30;   // 1 and 2 are the DAW modes
constexpr uint8_t FEATURE_RELATIVE_ROW1 = 69;
constexpr uint8_t FEATURE_RELATIVE_ROW2 = 72;

// SysEx commands (the byte after the header)
constexpr uint8_t CMD_LED            = 0x01;
constexpr uint8_t CMD_LED_RGB        = 0x53;
constexpr uint8_t CMD_DISPLAY_CONFIG = 0x04;
constexpr uint8_t CMD_DISPLAY_TEXT   = 0x06;

constexpr uint8_t DISPLAY_STATIONARY = 0x35;
constexpr uint8_t DISPLAY_TRIGGER    = 0x7F;
constexpr uint8_t DISPLAY_TWO_LINES  = 0x01;   // name, value; no automatic pop-ups

} // namespace lc3
