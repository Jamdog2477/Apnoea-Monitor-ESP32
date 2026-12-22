// ==== SensorManager.cpp ====
#include "SensorManager.h"
#if ENABLE_SENSOR_BPM
#include <heartRate.h>
#include <spo2_algorithm.h>
#endif

namespace {
constexpr uint32_t FINGER_IR_THRESHOLD = 50000; // Starting point; tune with hardware.
constexpr uint32_t CONTACT_TIMEOUT_MS = 900;
constexpr uint32_t SIGNAL_TIMEOUT_MS = 2000;
constexpr uint32_t BEAT_TIMEOUT_MS = 3000;
constexpr size_t OX_INTERVAL = 25;
constexpr size_t MAX_SAMPLES_PER_LOOP = 16;
}

bool SensorManager::begin() {
  if (_initialised) return _healthy;
  _initialised = true;
  _healthy = false;
  _running = false;
  _sensorFound = false;
  _failureReason.clear();
#if ENABLE_SENSOR_ECG
#if ECG_SENSOR_ADC_PIN < 0
  _failureReason = "ECG ADC pin not configured";
#elif !defined(CONFIG_IDF_TARGET_ESP32)
  _failureReason = "ECG ADC mapping requires confirmation for this ESP32 variant";
#elif ECG_SENSOR_ADC_PIN < 32 || ECG_SENSOR_ADC_PIN > 39
  _failureReason = "ECG requires ADC1 GPIO32-39 on classic ESP32";
#else
  pinMode(ECG_SENSOR_ADC_PIN, INPUT);
  analogReadResolution(12);
  // Confirm analogue voltage range and calibration when hardware is attached.
  Serial.printf("Sensor: ECG ADC configured on GPIO %d\n", ECG_SENSOR_ADC_PIN);
#endif
  if (!_failureReason.isEmpty()) {
    Serial.printf("Sensor ERROR: %s\n", _failureReason.c_str());
    return false;
  }
#endif
#if ENABLE_SENSOR_BPM || ENABLE_SENSOR_GY521
  Wire.begin(MAX30102_SDA_PIN, MAX30102_SCL_PIN);
  Wire.setClock(100000);
#endif
#if ENABLE_SENSOR_BPM
  if (!_max30102.begin(Wire, I2C_SPEED_STANDARD)) {
    _failureReason = "MAX30102 not detected";
    Serial.printf("Sensor ERROR: %s\n", _failureReason.c_str());
    return false;
  }
  _max30102.setup(0x1F, 4, 2, 100, 411, 4096);
  _max30102.setPulseAmplitudeRed(0x1F);
  _max30102.setPulseAmplitudeIR(0x1F);
  _max30102.setPulseAmplitudeGreen(0);
  _sensorFound = true;
  Serial.println("Sensor: MAX30102 detected and configured");
#else
  Serial.println("Sensor: MAX30102 disabled");
#endif
#if !ENABLE_SENSOR_BPM && !ENABLE_SENSOR_ECG
  Serial.println("Sensor: all sensors disabled; manager ready");
#endif
#if ENABLE_SENSOR_GY521
  if(!_gy.begin()){_failureReason="GY521 not detected at 0x68";return false;}
#endif
  _healthy = true;
  return true;
}

bool SensorManager::start() {
  if (!_initialised || !_healthy) return false;
  if (_running) return true;
#if ENABLE_SENSOR_ECG
  _writeIndex = 0;
  _readIndex = 0;
  _count = 0;
  _dropped = 0;
  _nextSampleUs = micros();
#endif
  resetVitals();
#if ENABLE_SENSOR_BPM
  if (_sensorFound) _max30102.clearFIFO();
#endif
  _running = true;
  return true;
}

void SensorManager::resetVitals() {
  _bpm = 0;
  _spo2 = 0;
  _beatPending = false;
  _lastBeatMs = 0;
  _oxCount = 0;
  _newSamples = 0;
}

void SensorManager::loop() {
  if (!_running || !_healthy) return;
#if ENABLE_SENSOR_GY521
  _gy.loop();
  if(!_gy.healthy()){fail("GY521 hardware failure");return;}
#endif
#if ENABLE_SENSOR_ECG
  const uint32_t ecgNow = micros();
  if (static_cast<int32_t>(ecgNow - _nextSampleUs) >= 0) {
    if (static_cast<uint32_t>(ecgNow - _nextSampleUs) >= SAMPLE_PERIOD_US) {
      ++_dropped;
      fail("ECG sampling deadline missed");
      return;
    }
    if (_count >= QUEUE_SIZE) {
      ++_dropped;
      fail("ECG sample queue overflow");
      return;
    }
    _queue[_writeIndex] = {millis(), analogRead(ECG_SENSOR_ADC_PIN)};
    _writeIndex = (_writeIndex + 1) % QUEUE_SIZE;
    ++_count;
    _nextSampleUs += SAMPLE_PERIOD_US;
  }
#endif
#if ENABLE_SENSOR_BPM
  if (!_running || !_healthy || !_sensorFound) return;
  const uint32_t now = millis();

  // Read FIFO in small batches rather than wait for a fixed-size buffer.
  _max30102.check();
  size_t processed = 0;
  while (_max30102.available() && processed++ < MAX_SAMPLES_PER_LOOP) {
    const uint32_t ir = _max30102.getFIFOIR();
    const uint32_t red = _max30102.getFIFORed();
    _max30102.nextSample();
    _lastSampleMs = millis();

    if (ir < FINGER_IR_THRESHOLD) {
      if (_lastContactMs == 0 || millis() - _lastContactMs > CONTACT_TIMEOUT_MS)
        resetVitals();
      continue;
    }
    _lastContactMs = millis();

    if (checkForBeat(ir)) {
      const uint32_t beatNow = millis();
      if (_lastBeatMs != 0) {
        const uint32_t delta = beatNow - _lastBeatMs;
        if (delta >= 300 && delta <= 2000) {
          const int instantBpm = static_cast<int>(60000UL / delta);
          _bpm = (_bpm == 0) ? instantBpm : (3 * _bpm + instantBpm) / 4;
          _beatPending = true;
        }
      }
      _lastBeatMs = beatNow;
    }

    // Keep a rolling 100-sample window, including newly arriving readings.
    if (_oxCount == OX_BUFFER_SIZE) {
      for (size_t k = 1; k < OX_BUFFER_SIZE; ++k) {
        _irBuffer[k - 1] = _irBuffer[k];
        _redBuffer[k - 1] = _redBuffer[k];
      }
      --_oxCount;
    }
    _irBuffer[_oxCount] = ir;
    _redBuffer[_oxCount] = red;
    ++_oxCount;
    ++_newSamples;
    if (_oxCount == OX_BUFFER_SIZE && _newSamples >= OX_INTERVAL) {
      int32_t spo2Estimate = 0;
      int32_t algorithmBpm = 0;
      int8_t spo2Valid = 0;
      int8_t bpmValid = 0;
      maxim_heart_rate_and_oxygen_saturation(
          _irBuffer, static_cast<int32_t>(OX_BUFFER_SIZE), _redBuffer,
          &spo2Estimate, &spo2Valid, &algorithmBpm, &bpmValid);
      if (spo2Valid && spo2Estimate >= 70 && spo2Estimate <= 100)
        _spo2 = static_cast<int>(spo2Estimate);
      else
        _spo2 = 0;
      _newSamples = 0;
    }
  }

  if (now - _lastSampleMs > SIGNAL_TIMEOUT_MS ||
      now - _lastContactMs > CONTACT_TIMEOUT_MS) {
    resetVitals();
  } else if (_lastBeatMs && now - _lastBeatMs > BEAT_TIMEOUT_MS) {
    _bpm = 0;
    _beatPending = false;
  }
#endif
}

void SensorManager::stop() {
  _running = false;
  resetVitals();
}

bool SensorManager::readSample(Sample& sample) {
#if ENABLE_SENSOR_ECG
  if (_count == 0) return false;
  sample = _queue[_readIndex];
  _readIndex = (_readIndex + 1) % QUEUE_SIZE;
  --_count;
  return true;
#else
  (void)sample;
  return false;
#endif
}


void SensorManager::fail(const char* reason) {
  _healthy = false;
  _running = false;
  _failureReason = reason;
  Serial.printf("Sensor ERROR: %s\n", reason);
}

bool SensorManager::isHealthy() const { return _initialised && _healthy; }
bool SensorManager::isRunning() const { return _running; }
bool SensorManager::available() const {
#if ENABLE_SENSOR_ECG
  return _count != 0;
#else
  return false;
#endif
}
uint32_t SensorManager::pendingSamples() const {
#if ENABLE_SENSOR_ECG
  return static_cast<uint32_t>(_count);
#else
  return 0;
#endif
}
uint32_t SensorManager::droppedSamples() const {
#if ENABLE_SENSOR_ECG
  return _dropped;
#else
  return 0;
#endif
}
const String& SensorManager::getFailureReason() const { return _failureReason; }
bool SensorManager::isMAX30102Available() const { return _sensorFound; }
int SensorManager::getBPM() const { return _bpm; }
int SensorManager::getSpO2() const { return _spo2; }
bool SensorManager::consumeHeartbeat() {
  const bool beat = _beatPending;
  _beatPending = false;
  return beat;
}

bool SensorManager::hasOpticalContact() const {
#if ENABLE_SENSOR_BPM
  return _running && _healthy && _lastContactMs != 0 && millis()-_lastContactMs < 900;
#else
  return false;
#endif
}
bool SensorManager::hasValidOpticalData() const {
#if ENABLE_SENSOR_BPM
  return hasOpticalContact() && _bpm > 0 && _spo2 > 0;
#else
  return false;
#endif
}

bool SensorManager::gyValid() const {
#if ENABLE_SENSOR_GY521
 return _gy.valid();
#else
 return false;
#endif
}
float SensorManager::gyPitch() const {
#if ENABLE_SENSOR_GY521
 return _gy.pitch();
#else
 return 0;
#endif
}
float SensorManager::gyRoll() const {
#if ENABLE_SENSOR_GY521
 return _gy.roll();
#else
 return 0;
#endif
}
