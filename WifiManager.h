// ==== WiFiManager.h ====
#pragma once

#include <Arduino.h>
#include <WiFi.h>

enum class WiFiState : uint8_t {
  DISCONNECTED,
  CONNECTING,
  CONNECTED,
  FAILED
};

class WiFiManager {
public:
  bool begin();
  void loop();

  // Returns true if the request was accepted, not if connected yet.
  // autoRetry=true for strict normal boot; false for portal validation.
  bool connect(const String& ssid,
               const String& password,
               bool autoRetry = false);
  void disconnect();

  bool isConnected() const;
  bool isConnecting() const;
  bool isRunning() const;
  bool hasFailed() const;

  WiFiState getState() const;
  String getFailureReason() const;
  String getSSID() const;
  String getIPAddress() const;
  String getStaMacAddress() const;
  int getRSSI() const;

private:
  static constexpr uint32_t CONNECTION_TIMEOUT_MS = 15000;
  static constexpr uint32_t RECONNECT_DELAY_MS = 10000;

  bool _initialised = false;
  bool _enabled = false;
  bool _autoRetry = false;
  WiFiState _state = WiFiState::DISCONNECTED;
  bool _hasFailed = false;
  String _failureReason;
  String _ssid;
  String _password;
  unsigned long _attemptStartedAt = 0;
  unsigned long _lastAttemptEndedAt = 0;

  bool startConnection();
  void failAttempt(const String& reason);
  String statusReason(wl_status_t status) const;
};
