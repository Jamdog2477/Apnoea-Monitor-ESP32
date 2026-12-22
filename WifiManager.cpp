// ==== WiFiManager.cpp ====
#include "WiFiManager.h"

bool WiFiManager::begin() {
  if (_initialised) return true;

  // Credentials are persisted only by SettingsManager.
  WiFi.persistent(false);
  // Retry policy belongs to this manager, not the WiFi library.
  WiFi.setAutoReconnect(false);
  _initialised = true;
  Serial.println("WiFiManager initialised");
  return true;
}

bool WiFiManager::connect(const String& ssid,
                          const String& password,
                          bool autoRetry) {
  if (!_initialised || ssid.isEmpty() || ssid.length() > 32 || password.length() > 63) {
    return false;
  }

  _ssid = ssid;
  _password = password;
  _enabled = true;
  _autoRetry = autoRetry;
  _hasFailed = false;
  _failureReason.clear();
  return startConnection();
}

bool WiFiManager::startConnection() {
  if (!_initialised || !_enabled || _ssid.isEmpty()) return false;

  _state = WiFiState::CONNECTING;
  _hasFailed = false;
  _failureReason.clear();
  _attemptStartedAt = millis();

  // Preserve CaptivePortalManager's AP while validating WiFi.
  wifi_mode_t currentMode = WiFi.getMode();
  bool modeOK = WiFi.mode((currentMode & WIFI_AP) ? WIFI_AP_STA : WIFI_STA);
  if (!modeOK) {
    failAttempt("Cannot start WiFi station");
    return false;
  }

  // Drop any previous STA session before validating new credentials.
  // wifioff=false and eraseap=false: leave the portal AP running.
  WiFi.disconnect(false, false);

  Serial.printf("WiFi: connecting to %s\n", _ssid.c_str());
  WiFi.begin(_ssid.c_str(), _password.c_str());
  return true;
}

void WiFiManager::loop() {
  if (!_initialised || !_enabled) return;

  const wl_status_t status = WiFi.status();
  const unsigned long now = millis();

  if (status == WL_CONNECTED) {
    if (_state != WiFiState::CONNECTED) {
      _state = WiFiState::CONNECTED;
      _hasFailed = false;
      _failureReason.clear();
      Serial.printf("WiFi: connected, IP %s\n",
                    WiFi.localIP().toString().c_str());
    }
    return;
  }

  if (_state == WiFiState::CONNECTED) {
    Serial.println("WiFi: connection lost");
    _state = WiFiState::DISCONNECTED;
    _lastAttemptEndedAt = now;
    // Portal validation must report loss instead of auto-retrying.
    if (!_autoRetry) {
      _hasFailed = true;
      _failureReason = "WiFi connection lost";
      _state = WiFiState::FAILED;
    }
    return;
  }

  if (_state == WiFiState::CONNECTING) {
    // Give DHCP and automatic association time to complete.
    if (now - _attemptStartedAt >= CONNECTION_TIMEOUT_MS) {
      failAttempt(statusReason(status));
      // Cancel the timed-out attempt without disabling the AP.
      WiFi.disconnect(false, false);
    }
    return;
  }

  if (_autoRetry && (now - _lastAttemptEndedAt >= RECONNECT_DELAY_MS) && (_state == WiFiState::DISCONNECTED || _state == WiFiState::FAILED)) {
    startConnection();
  }
}

void WiFiManager::failAttempt(const String& reason) {
  _hasFailed = true;
  _failureReason = reason;
  _state = WiFiState::FAILED;
  _lastAttemptEndedAt = millis();
  Serial.printf("WiFi: %s\n", reason.c_str());
}

void WiFiManager::disconnect() {
  _enabled = false;
  _autoRetry = false;
  // Disconnect only the STA; CaptivePortalManager owns the AP.
  if (_initialised) WiFi.disconnect(false, false);
  _state = WiFiState::DISCONNECTED;
  _hasFailed = false;
  _failureReason.clear();
  _ssid.clear();
  _password.clear();
  _attemptStartedAt = 0;
  _lastAttemptEndedAt = 0;
}

bool WiFiManager::isConnected() const {
  return _initialised && _enabled && _state == WiFiState::CONNECTED && WiFi.status() == WL_CONNECTED;
}

bool WiFiManager::isConnecting() const {
  return _enabled && _state == WiFiState::CONNECTING;
}

bool WiFiManager::isRunning() const {
  return _initialised && _enabled;
}

bool WiFiManager::hasFailed() const {
  return _hasFailed;
}

WiFiState WiFiManager::getState() const {
  return _state;
}

String WiFiManager::getFailureReason() const {
  return _failureReason;
}

String WiFiManager::getSSID() const {
  return _ssid;
}

String WiFiManager::getIPAddress() const {
  return isConnected() ? WiFi.localIP().toString() : String();
}

String WiFiManager::getStaMacAddress() const {
  // Ensure the station interface exists before querying its MAC.
  if (!_initialised) return "Unavailable";
  wifi_mode_t currentMode = WiFi.getMode();
  if (!(currentMode & WIFI_STA)) {
    if (!WiFi.mode((currentMode & WIFI_AP) ? WIFI_AP_STA : WIFI_STA)) {
      return "Unavailable";
    }
  }
  return WiFi.macAddress();
}

int WiFiManager::getRSSI() const {
  return isConnected() ? WiFi.RSSI() : -100;
}

String WiFiManager::statusReason(wl_status_t status) const {
  switch (status) {
    case WL_NO_SSID_AVAIL: return "WiFi network not found";
    case WL_CONNECT_FAILED: return "WiFi connection failed (check password)";
    case WL_CONNECTION_LOST: return "WiFi connection lost";
    default: return "WiFi connection timeout";
  }
}
