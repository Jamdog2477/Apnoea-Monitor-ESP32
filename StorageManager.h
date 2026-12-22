//=== StorageManager.h ===
#pragma once

#include <Arduino.h>
#include <FS.h>

// LittleFS-backed ECG and vitals logger. No SD card required.
class StorageManager {
public:
  bool begin();
  bool formatAndRemount();
  bool start();
  void loop();
  void stop();

  bool isHealthy() const;
  bool isRunning() const;
  bool isFull() const;
  const String& getFailureReason() const;

  bool addSample(int32_t rawValue, uint32_t timestampMs);
  bool addVitals(int bpm, int spo2, uint32_t timestampMs);
  uint32_t queuedSamples() const;
  uint64_t writtenSamples() const;
  size_t capacityBytes() const;
  size_t usedBytes() const;

private:
  struct Sample { uint32_t timestampMs; int32_t raw; };
  struct Vitals { uint32_t timestampMs; int bpm; int spo2; };

  static constexpr size_t BUFFER_CAPACITY = 256;
  static constexpr size_t VITALS_BUFFER_CAPACITY = 64;
  static constexpr uint8_t BATCH_SIZE = 32;
  static constexpr uint32_t FLUSH_INTERVAL_MS = 1000;
  static constexpr size_t MIN_FREE_SPACE_BYTES = 8192;
  static constexpr char LOG_PATH[] = "/ecg.csv";
  static constexpr char VITALS_PATH[] = "/vitals.csv";

  Sample _buffer[BUFFER_CAPACITY] = {};
  size_t _head = 0, _tail = 0, _count = 0;
  Vitals _vitalsBuffer[VITALS_BUFFER_CAPACITY] = {};
  size_t _vitalsHead = 0, _vitalsTail = 0, _vitalsCount = 0;
  bool _initialised = false, _running = false, _healthy = false, _full = false;
  String _failureReason;
  uint64_t _writtenSamples = 0;
  unsigned long _lastFlushAt = 0;
  fs::File _file;
  fs::File _vitalsFile;

  bool hasCapacity() const;
  void fail(const String& message, bool full = false);
  void drainBatch();
  void flushPending();
};
