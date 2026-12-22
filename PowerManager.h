// ==== PowerManager.h ====
#pragma once

#include <Arduino.h>

// Board-specific hardware configuration.
// Leave the pin at -1 until the battery sense circuit has been verified.
#ifndef POWER_BATTERY_ADC_PIN
#define POWER_BATTERY_ADC_PIN -1
#endif

// Vbattery / Vadc, derived from the actual resistor divider on your board.
// A value of 0 disables battery voltage readings (no guessed ratio).
#ifndef POWER_BATTERY_DIVIDER_RATIO
#define POWER_BATTERY_DIVIDER_RATIO 0.0f
#endif

// Optional approximate voltage-based percentage, ONLY when these have
// been determined for the battery and device under real loading.
// Keeping both at zero correctly reports battery percentage as unknown.
#ifndef POWER_BATTERY_EMPTY_MV
#define POWER_BATTERY_EMPTY_MV 0
#endif
#ifndef POWER_BATTERY_FULL_MV
#define POWER_BATTERY_FULL_MV 0
#endif

// Optional digital charge-status signal from a verified charger IC.
// Unknown by default. Do not assume USB power implies charging.
#ifndef POWER_CHARGE_STATUS_PIN
#define POWER_CHARGE_STATUS_PIN -1
#endif
#ifndef POWER_CHARGE_ACTIVE_LEVEL
#define POWER_CHARGE_ACTIVE_LEVEL LOW
#endif

class PowerManager {
public:
  enum class ChargeState : uint8_t {
    UNKNOWN,
    CHARGING,
    NOT_CHARGING
  };

  bool begin();
  void loop();

  bool isHealthy() const;
  bool hasBatteryReading() const;
  int32_t getBatteryVoltageMv() const;  // -1 means unavailable
  int getBatteryPercent() const;        // -1 means unknown
  ChargeState getChargeState() const;
  bool isCharging() const;  // false if unknown; inspect state first
  uint32_t lastUpdatedMs() const;

private:
  static constexpr uint32_t POLL_INTERVAL_MS = 5000;

  bool _initialised = false;
  bool _healthy = false;
  bool _voltageEnabled = false;
  bool _voltageAvailable = false;
  int32_t _batteryVoltageMv = -1;
  int _batteryPercent = -1;
  ChargeState _chargeState = ChargeState::UNKNOWN;
  uint32_t _lastPollMs = 0;
  uint32_t _lastUpdatedMs = 0;

  void updateMeasurements();
};
