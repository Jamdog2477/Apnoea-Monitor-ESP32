// ==== SettingsManager.h ====
#pragma once

#include <Arduino.h>
#include <Preferences.h>

// Owner of persisted WiFi/MQTT configuration and validation flags.
// No network, portal, display, sensor or logger dependencies.
class SettingsManager {
public:
  bool begin();
  bool factoryResetSettings();

  bool isComplete() const;
  bool isWiFiValidated() const;
  bool isMQTTValidated() const;

  String getWiFiSSID() const;
  String getWiFiPassword() const;
  bool hasWiFiPassword() const;

  String getMQTTHost() const;
  uint16_t getMQTTPort() const;
  String getMQTTUsername() const;
  String getMQTTPassword() const;
  bool hasMQTTPassword() const;

  // Call these ONLY after the sketch has validated a connection.
  // A changed configuration is marked unvalidated until the
  // matching set...Validated(true) call succeeds.
  bool saveWiFi(const String& ssid, const String& password);
  bool setWiFiValidated(bool validated);

  bool saveMQTT(const String& host, uint16_t port,
                const String& username, const String& password);
  bool setMQTTValidated(bool validated);

private:
  Preferences _prefs;
  bool _initialised = false;
  bool _wifiValidated = false;
  bool _mqttValidated = false;

  String _wifiSSID;
  String _wifiPassword;
  String _mqttHost;
  uint16_t _mqttPort = 1883;
  String _mqttUsername;
  String _mqttPassword;

  bool writeString(const char* key, const String& value);
};
