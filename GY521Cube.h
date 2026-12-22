#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>

// User-editable face labels and RGB565 colours.
// Use short labels for the small TFT screen.
namespace GY521CubeConfig {
  static constexpr const char* FRONT_TEXT  = "FRONT";
  static constexpr const char* BACK_TEXT   = "BACK";
  static constexpr const char* TOP_TEXT    = "TOP";
  static constexpr const char* BOTTOM_TEXT = "BOTTOM";
  static constexpr const char* LEFT_TEXT   = "LEFT";
  static constexpr const char* RIGHT_TEXT  = "RIGHT";

  static constexpr uint16_t FRONT_COLOR  = TFT_BLUE;
  static constexpr uint16_t BACK_COLOR   = TFT_NAVY;
  static constexpr uint16_t TOP_COLOR    = TFT_GREEN;
  static constexpr uint16_t BOTTOM_COLOR = TFT_ORANGE;
  static constexpr uint16_t LEFT_COLOR   = TFT_PURPLE;
  static constexpr uint16_t RIGHT_COLOR  = TFT_CYAN;
  static constexpr uint16_t EDGE_COLOR   = TFT_WHITE;
  static constexpr uint16_t LABEL_COLOR  = TFT_WHITE;
  static constexpr uint16_t BACKGROUND   = TFT_BLACK;
  static constexpr uint8_t LABEL_FONT    = 2;
}

// Pitch/roll only: an MPU6050 without a magnetometer cannot determine absolute yaw.
class GY521Cube {
public:
  static void draw(TFT_eSPI& tft, int centerX, int centerY, int halfSize,
                   float pitchDegrees, float rollDegrees);
};
