//=== StorageManager.cpp ===
#include "StorageManager.h"
#include <LittleFS.h>
#include <stdio.h>

// Definitions for Arduino toolchains using pre-C++17.
constexpr char StorageManager::LOG_PATH[];
constexpr char StorageManager::VITALS_PATH[];

bool StorageManager::begin() {
  Serial.println("Storage: Initialising...");
  if (_initialised) return _healthy;
  // Never auto-format: preserve existing recordings.
  if (!LittleFS.begin(false)) {
    _failureReason = "LittleFS mount failed";
    Serial.println("Storage ERROR: LittleFS mount failed; existing data preserved");
    return false;
  }
  _initialised = true;
  _healthy = true;
  _full = false;
  _running = false;
  _failureReason = "";
  if (!hasCapacity()) {
    fail("Storage full", true);
    return false;
  }
  Serial.printf("Storage ready: %lu/%lu bytes used\n",
                (unsigned long)LittleFS.usedBytes(),
                (unsigned long)LittleFS.totalBytes());
  return true;
}

bool StorageManager::hasCapacity() const {
  if (!_initialised) return false;
  const size_t total = LittleFS.totalBytes();
  const size_t used = LittleFS.usedBytes();
  return total > 0 && used <= total && total - used > MIN_FREE_SPACE_BYTES;
}

bool StorageManager::start() {
  if (!_initialised || !_healthy) return false;
  if (_running) return true;
  if (!hasCapacity()) { fail("Storage full", true); return false; }

  _file = LittleFS.open(LOG_PATH, "a");
  if (!_file) { fail("Cannot open ECG log"); return false; }
  _vitalsFile = LittleFS.open(VITALS_PATH, "a");
  if (!_vitalsFile) {
    fail("Cannot open vitals log");
    _file.close();
    return false;
  }

  static const char ecgHeader[] = "uptime_ms,raw\n";
  static const char vitalsHeader[] = "uptime_ms,bpm,spo2\n";
  if (_file.size() == 0 &&
      _file.write((const uint8_t*)ecgHeader, sizeof(ecgHeader) - 1) != sizeof(ecgHeader) - 1) {
    fail("Cannot write ECG header");
  }
  if (_healthy && _vitalsFile.size() == 0 &&
      _vitalsFile.write((const uint8_t*)vitalsHeader, sizeof(vitalsHeader) - 1) != sizeof(vitalsHeader) - 1) {
    fail("Cannot write vitals header");
  }
  if (!_healthy) {
    _vitalsFile.close();
    _file.close();
    return false;
  }
  _file.flush();
  _vitalsFile.flush();
  _lastFlushAt = millis();
  _running = true;
  Serial.println("Storage: ECG and vitals logging started");
  return true;
}

bool StorageManager::addSample(int32_t rawValue, uint32_t timestampMs) {
  if (!_initialised || !_healthy || !_running) return false;
  if (_count == BUFFER_CAPACITY) { fail("ECG sample buffer overflow"); return false; }
  _buffer[_head] = {timestampMs, rawValue};
  _head = (_head + 1) % BUFFER_CAPACITY;
  ++_count;
  return true;
}

bool StorageManager::addVitals(int bpm, int spo2, uint32_t timestampMs) {
  if (!_initialised || !_healthy || !_running) return false;
  if (_vitalsCount == VITALS_BUFFER_CAPACITY) { fail("Vitals buffer overflow"); return false; }
  _vitalsBuffer[_vitalsHead] = {timestampMs, bpm, spo2};
  _vitalsHead = (_vitalsHead + 1) % VITALS_BUFFER_CAPACITY;
  ++_vitalsCount;
  return true;
}

void StorageManager::drainBatch() {
  if (!_file || !_vitalsFile) { fail("Storage log is not open"); return; }
  uint8_t processed = 0;
  while (_healthy && _count && processed < BATCH_SIZE) {
    if (!hasCapacity()) { fail("Storage full", true); return; }
    const Sample& entry = _buffer[_tail];
    char line[48];
    int n = snprintf(line, sizeof(line), "%lu,%ld\n",
                     (unsigned long)entry.timestampMs, (long)entry.raw);
    if (n <= 0 || (size_t)n >= sizeof(line)) { fail("ECG record formatting failed"); return; }
    if (_file.write((const uint8_t*)line, (size_t)n) != (size_t)n) {
      fail("ECG flash write failed"); return;
    }
    _tail = (_tail + 1) % BUFFER_CAPACITY;
    --_count;
    ++processed;
    ++_writtenSamples;
  }
  processed = 0;
  while (_healthy && _vitalsCount && processed < BATCH_SIZE) {
    if (!hasCapacity()) { fail("Storage full", true); return; }
    const Vitals& entry = _vitalsBuffer[_vitalsTail];
    char line[48];
    int n = snprintf(line, sizeof(line), "%lu,%d,%d\n",
                     (unsigned long)entry.timestampMs, entry.bpm, entry.spo2);
    if (n <= 0 || (size_t)n >= sizeof(line)) { fail("Vitals record formatting failed"); return; }
    if (_vitalsFile.write((const uint8_t*)line, (size_t)n) != (size_t)n) {
      fail("Vitals flash write failed"); return;
    }
    _vitalsTail = (_vitalsTail + 1) % VITALS_BUFFER_CAPACITY;
    --_vitalsCount;
    ++processed;
  }
}

void StorageManager::loop() {
  if (!_initialised || !_running || !_healthy) return;
  drainBatch();
  if (_healthy && millis() - _lastFlushAt >= FLUSH_INTERVAL_MS) flushPending();
}

void StorageManager::flushPending() {
  if (_file) _file.flush();
  if (_vitalsFile) _vitalsFile.flush();
  _lastFlushAt = millis();
}

void StorageManager::stop() {
  if (!_initialised) return;
  if (_healthy && _file && _vitalsFile) {
    // Both queues shrink on every successful drain; bounded work.
    while (_healthy && (_count || _vitalsCount)) {
      size_t before = _count + _vitalsCount;
      drainBatch();
      if (_count + _vitalsCount >= before) break;
    }
  }
  flushPending();
  if (_vitalsFile) _vitalsFile.close();
  if (_file) _file.close();
  _running = false;
}

void StorageManager::fail(const String& message, bool full) {
  if (!_healthy && !_failureReason.isEmpty()) return;
  _healthy = false;
  _full = full;
  _failureReason = message;
  Serial.printf("Storage ERROR: %s\n", message.c_str());
}

bool StorageManager::isHealthy() const { return _initialised && _healthy; }
bool StorageManager::isRunning() const { return _running; }
bool StorageManager::isFull() const { return _full; }
const String& StorageManager::getFailureReason() const { return _failureReason; }
uint32_t StorageManager::queuedSamples() const { return (uint32_t)_count; }
uint64_t StorageManager::writtenSamples() const { return _writtenSamples; }
size_t StorageManager::capacityBytes() const { return _initialised ? LittleFS.totalBytes() : 0; }
size_t StorageManager::usedBytes() const { return _initialised ? LittleFS.usedBytes() : 0; }

bool StorageManager::formatAndRemount(){
  Serial.println("[STORAGE] Explicit format requested");
  stop();
  LittleFS.end();
  _initialised=false;_healthy=false;_full=false;_failureReason="";
  if(!LittleFS.format()){_failureReason="LittleFS format failed";Serial.println(_failureReason);return false;}
  if(!begin()){Serial.println("[STORAGE] Format succeeded but remount failed");return false;}
  Serial.println("[STORAGE] Format/remount successful");return true;
}
