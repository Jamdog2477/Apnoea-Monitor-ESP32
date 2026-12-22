// ==== MQTTManager.cpp ====
#include "MQTTManager.h"

MQTTManager::MQTTManager()
  : _client(_network) {}

bool MQTTManager::begin() {
  if (_initialised) return true;

  _client.setKeepAlive(MQTT_KEEPALIVE_SECONDS);
  _client.setSocketTimeout(MQTT_SOCKET_TIMEOUT_SECONDS);
  if (!_client.setBufferSize(MQTT_BUFFER_BYTES)) {
    Serial.println("MQTT: cannot allocate packet buffer");
    return false;
  }

  // Stable and practically unique across ESP32 units.
  char id[24];
  const uint64_t mac = ESP.getEfuseMac();
  snprintf(id, sizeof(id), "health-%04X%08X",
           static_cast<unsigned>((mac >> 32) & 0xFFFF),
           static_cast<unsigned>(mac & 0xFFFFFFFF));
  _clientId = id;

  _initialised = true;
  Serial.println("MQTTManager initialised");
  return true;
}

bool MQTTManager::connect(const String& host,
                          uint16_t port,
                          const String& username,
                          const String& password,
                          bool autoRetry) {
  if (!_initialised || host.isEmpty() || port == 0) return false;

  // In setup mode, a new submission must never be mistaken
  // for a successful old broker session.
  _client.disconnect();
  _network.stop();

  _host = host;
  _host.trim();
  if (_host.isEmpty()) return false;
  _port = port;
  _username = username;
  _password = password;

  _client.setServer(_host.c_str(), _port);
  _enabled = true;
  _autoRetry = autoRetry;
  _connecting = false;
  _hasFailed = false;
  _wasConnected = false;
  _failureReason.clear();
  _lastAttemptAt = 0;
  _attempted = false;

  // Initial validation is immediate. PubSubClient::connect blocks
  // during this call, but subsequent retries are time-spaced.
  if (WiFi.status() == WL_CONNECTED) {
    attemptConnection();
  } else if (!autoRetry) {
    recordFailure("WiFi unavailable");
  }

  return true;  // Accepted configuration, not guaranteed connection.
}

bool MQTTManager::attemptConnection() {
  if (!_initialised || !_enabled || WiFi.status() != WL_CONNECTED)
    return false;

  if (_client.connected()) {
    _wasConnected = true;
    return true;
  }

  _attempted = true;
  _lastAttemptAt = millis();
  _connecting = true;
  _hasFailed = false;
  _failureReason.clear();

  Serial.printf("MQTT: connecting to %s:%u\n", _host.c_str(), _port);
  bool success;
  if (_username.isEmpty()) {
    success = _client.connect(_clientId.c_str());
  } else {
    success = _client.connect(_clientId.c_str(),
                              _username.c_str(),
                              _password.c_str());
  }
  _connecting = false;

  if (success) {
    _wasConnected = true;
    _hasFailed = false;
    _failureReason.clear();
    Serial.println("MQTT: connected");
    return true;
  }

  _wasConnected = false;
  const int state = _client.state();
  recordFailure(errorText(state));
  Serial.printf("MQTT: broker returned state %d\n", state);
  return false;
}

void MQTTManager::loop() {
  if (!_initialised || !_enabled) return;

  // Never attempt MQTT while the station has no IP connection.
  if (WiFi.status() != WL_CONNECTED) {
    if (_wasConnected || _client.connected()) {
      _client.disconnect();
      _network.stop();
      _wasConnected = false;
      Serial.println("MQTT: WiFi unavailable");
    }
    return;
  }

  if (_client.connected()) {
    if (!_client.loop()) {
      recordFailure("MQTT connection lost");
      _wasConnected = false;
      _client.disconnect();
      _network.stop();
      _lastAttemptAt = millis();
      _attempted = true;
    } else {
      _wasConnected = true;
    }
    return;
  }

  if (_wasConnected) {
    _wasConnected = false;
    recordFailure("MQTT connection lost");
    _lastAttemptAt = millis();
    _attempted = true;
  }

  if (!_autoRetry) return;
  if (!_attempted || millis() - _lastAttemptAt >= RECONNECT_DELAY_MS)
    attemptConnection();
}

void MQTTManager::recordFailure(const String& reason) {
  _hasFailed = true;
  _failureReason = reason;
  Serial.printf("MQTT: %s\n", reason.c_str());
}

void MQTTManager::disconnect() {
  _enabled = false;
  _autoRetry = false;
  _client.disconnect();
  _network.stop();
  _wasConnected = false;
  _connecting = false;
  _hasFailed = false;
  _failureReason.clear();
  _lastAttemptAt = 0;
  _attempted = false;
  _host.clear();
  _username.clear();
  _password.clear();
}

void MQTTManager::stop() {
  disconnect();
}

bool MQTTManager::isConnected() {
  return _initialised && _enabled && WiFi.status() == WL_CONNECTED && _client.connected();
}

bool MQTTManager::isConnecting() const {
  return _connecting;
}
bool MQTTManager::isRunning() const {
  return _initialised && _enabled;
}
bool MQTTManager::hasFailed() const {
  return _hasFailed;
}
String MQTTManager::getFailureReason() const {
  return _failureReason;
}
String MQTTManager::getHost() const {
  return _host;
}
uint16_t MQTTManager::getPort() const {
  return _port;
}

bool MQTTManager::publish(const String& topic,
                          const String& payload,
                          bool retained) {
  if (!isConnected() || topic.isEmpty() || topic.indexOf('#') >= 0 || topic.indexOf('+') >= 0) return false;

  return _client.publish(topic.c_str(),
                         reinterpret_cast<const uint8_t*>(payload.c_str()),
                         static_cast<unsigned int>(payload.length()),
                         retained);
}

bool MQTTManager::subscribe(const String& topic) {
  if (!isConnected() || topic.isEmpty()) return false;
  // The subscribing application must provide a callback before
  // inbound messages can be used; this minimal transport does not.
  return _client.subscribe(topic.c_str());
}

String MQTTManager::errorText(int code) const {
  switch (code) {
    case -4: return "MQTT connection timed out";
    case -3: return "MQTT connection lost";
    case -2: return "Cannot reach MQTT broker";
    case -1: return "MQTT disconnected";
    case 1: return "Unsupported MQTT protocol";
    case 2: return "MQTT client ID rejected";
    case 3: return "MQTT broker unavailable";
    case 4: return "MQTT credentials rejected";
    case 5: return "MQTT connection not authorised";
    default: return "MQTT connection failed";
  }
}
