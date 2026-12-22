// ==== MQTTManager.h ====
#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>

// MQTT transport only. The sketch owns setup decisions, and
// SettingsManager owns permanent broker credentials.
class MQTTManager {
public:
  MQTTManager();

  bool begin();
  void loop();

  // true means configuration accepted; use isConnected()/hasFailed()
  // to learn whether the broker connection actually succeeded.
  bool connect(const String& host,
               uint16_t port,
               const String& username = "",
               const String& password = "",
               bool autoRetry = false);

  // Intentional stop: close MQTT and disable further retries.
  void disconnect();
  void stop();

  bool isConnected();
  bool isConnecting() const;
  bool isRunning() const;
  bool hasFailed() const;
  String getFailureReason() const;
  String getHost() const;
  uint16_t getPort() const;

  bool publish(const String& topic,
               const String& payload,
               bool retained = false);
  bool subscribe(const String& topic);

private:
  static constexpr uint32_t RECONNECT_DELAY_MS = 10000;
  static constexpr uint16_t MQTT_KEEPALIVE_SECONDS = 30;
  static constexpr uint16_t MQTT_SOCKET_TIMEOUT_SECONDS = 3;
  static constexpr uint16_t MQTT_BUFFER_BYTES = 1024;

  WiFiClient _network;
  PubSubClient _client;

  bool _initialised = false;
  bool _enabled = false;
  bool _autoRetry = false;
  bool _connecting = false;
  bool _hasFailed = false;

  String _host;
  uint16_t _port = 1883;
  String _username;
  String _password;
  String _failureReason;
  String _clientId;

  unsigned long _lastAttemptAt = 0;
  bool _attempted = false;
  bool _wasConnected = false;

  bool attemptConnection();
  void recordFailure(const String& reason);
  String errorText(int code) const;
};
