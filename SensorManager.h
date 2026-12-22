// ==== SensorManager.h ====
#pragma once
#include <Arduino.h>
#include "SensorConfig.h"
#include "GY521Sensor.h"
#include <Wire.h>
#if ENABLE_SENSOR_BPM
#include <MAX30105.h>
#endif

#ifndef MAX30102_SDA_PIN
#define MAX30102_SDA_PIN 21
#endif
#ifndef MAX30102_SCL_PIN
#define MAX30102_SCL_PIN 22
#endif

class SensorManager {
public:
  struct Sample {
    uint32_t timestampMs;
    int32_t raw;
  };

  bool begin();
  bool start();
  void loop();
  void stop();

  bool isHealthy() const;
  bool isRunning() const;
  bool available() const;
  bool readSample(Sample& sample);
  uint32_t pendingSamples() const;
  uint32_t droppedSamples() const;
  const String& getFailureReason() const;

  bool isMAX30102Available() const;
  bool gyValid() const;
  float gyPitch() const;
  float gyRoll() const;
  int getBPM() const;
  int getSpO2() const;
  bool consumeHeartbeat();
  bool hasOpticalContact() const;
  bool hasValidOpticalData() const;

private:
#if ENABLE_SENSOR_GY521
  GY521Sensor _gy;
#endif
#if ENABLE_SENSOR_ECG
  static constexpr uint32_t SAMPLE_RATE_HZ = 250; // Verify for hardware later
  static constexpr uint32_t SAMPLE_PERIOD_US = 1000000UL / SAMPLE_RATE_HZ;
  static constexpr size_t QUEUE_SIZE = 128;
  Sample _queue[QUEUE_SIZE] = {};
  size_t _readIndex = 0;
  size_t _writeIndex = 0;
  size_t _count = 0;
  uint32_t _nextSampleUs = 0;
  uint32_t _dropped = 0;
#endif

#if ENABLE_SENSOR_BPM
  MAX30105 _max30102; // SparkFun class also supports MAX30102.
#endif
  static constexpr size_t OX_BUFFER_SIZE = 100;
  uint32_t _irBuffer[OX_BUFFER_SIZE] = {};
  uint32_t _redBuffer[OX_BUFFER_SIZE] = {};
  size_t _oxCount = 0;
  size_t _newSamples = 0;
  uint32_t _lastContactMs = 0;
  uint32_t _lastSampleMs = 0;
  uint32_t _lastBeatMs = 0;
  int _bpm = 0;
  int _spo2 = 0;
  bool _beatPending = false;
  bool _initialised = false;
  bool _running = false;
  bool _healthy = false;
  bool _sensorFound = false;
  String _failureReason;

  void resetVitals();
  void fail(const char* reason);
};
