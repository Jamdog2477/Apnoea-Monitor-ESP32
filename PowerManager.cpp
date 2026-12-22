// ==== PowerManager.cpp ====
#include "PowerManager.h"
#include <math.h>

bool PowerManager::begin() {
  if (_initialised) return _healthy;

  _voltageEnabled = (POWER_BATTERY_ADC_PIN >= 0 && POWER_BATTERY_DIVIDER_RATIO > 0.0f);

#if POWER_BATTERY_ADC_PIN >= 0
  // This example specifically supports the classic ESP32 ADC1 mapping.
  // Other ESP32 families require a board-specific pin check.
#if defined(CONFIG_IDF_TARGET_ESP32)
  if (POWER_BATTERY_ADC_PIN < 32 || POWER_BATTERY_ADC_PIN > 39) {
    Serial.println("Power: battery ADC must use ADC1 GPIO32-39");
    return false;
  }
#else
  Serial.println("Power: verify battery ADC mapping for this ESP32 variant");
  return false;
#endif
#endif

  if (_voltageEnabled) {
    pinMode(POWER_BATTERY_ADC_PIN, INPUT);
    // analogReadMilliVolts() supplies ADC-pin voltage, not battery
    // voltage. The actual board divider ratio is applied below.
  } else {
    Serial.println("Power: battery monitoring not configured (unknown)");
  }

#if POWER_CHARGE_STATUS_PIN >= 0
  // Pin must be connected to a verified logic output. Many charger
  // status pins are open-drain and need a pull-up; use the board's
  // schematic to determine the correct input configuration.
  pinMode(POWER_CHARGE_STATUS_PIN, INPUT_PULLUP);
#else
  Serial.println("Power: charge status unavailable");
#endif

  _initialised = true;
  _healthy = true;
  _lastPollMs = millis() - POLL_INTERVAL_MS;
  return true;
}

void PowerManager::loop() {
  if (!_initialised || !_healthy) return;
  const uint32_t now = millis();
  if (static_cast<uint32_t>(now - _lastPollMs) < POLL_INTERVAL_MS)
    return;
  _lastPollMs = now;
  updateMeasurements();
}

void PowerManager::updateMeasurements() {
  if (_voltageEnabled) {
    // Keep ADC work bounded: one read every 5 seconds.
    // ESP32 analogReadMilliVolts() returns measured ADC pin mV.
    const int32_t adcMv = static_cast<int32_t>(
      analogReadMilliVolts(POWER_BATTERY_ADC_PIN));
    const float batteryMv =
      static_cast<float>(adcMv) * POWER_BATTERY_DIVIDER_RATIO;

    if (adcMv > 0 && isfinite(batteryMv) && batteryMv > 0.0f && batteryMv < 20000.0f) {
      _batteryVoltageMv = static_cast<int32_t>(batteryMv + 0.5f);
      _voltageAvailable = true;
    } else {
      // An absent battery or an invalid circuit must never be
      // presented as a genuine 0% reading.
      _batteryVoltageMv = -1;
      _voltageAvailable = false;
    }

    _batteryPercent = -1;
    if (_voltageAvailable && POWER_BATTERY_EMPTY_MV > 0 && POWER_BATTERY_FULL_MV > POWER_BATTERY_EMPTY_MV) {
      // Crude linear estimate, not a fuel-gauge measurement.
      const float percent = 100.0f * (_batteryVoltageMv - POWER_BATTERY_EMPTY_MV) / static_cast<float>(POWER_BATTERY_FULL_MV - POWER_BATTERY_EMPTY_MV);
      if (isfinite(percent))
        _batteryPercent = constrain(static_cast<int>(percent + 0.5f),
                                    0, 100);
    }
  }

#if POWER_CHARGE_STATUS_PIN >= 0
  _chargeState = (digitalRead(POWER_CHARGE_STATUS_PIN) == POWER_CHARGE_ACTIVE_LEVEL)
                   ? ChargeState::CHARGING
                   : ChargeState::NOT_CHARGING;
#else
  _chargeState = ChargeState::UNKNOWN;
#endif

  _lastUpdatedMs = millis();
}

bool PowerManager::isHealthy() const {
  return _initialised && _healthy;
}
bool PowerManager::hasBatteryReading() const {
  return _voltageAvailable;
}
int32_t PowerManager::getBatteryVoltageMv() const {
  return _batteryVoltageMv;
}
int PowerManager::getBatteryPercent() const {
  return _batteryPercent;
}
PowerManager::ChargeState PowerManager::getChargeState() const {
  return _chargeState;
}
bool PowerManager::isCharging() const {
  return _chargeState == ChargeState::CHARGING;
}
uint32_t PowerManager::lastUpdatedMs() const {
  return _lastUpdatedMs;
}
