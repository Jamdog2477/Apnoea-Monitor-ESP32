// ==== SettingsManager.cpp ====
#include "SettingsManager.h"

namespace {
constexpr char NAMESPACE_NAME[] = "healthapp";
constexpr char WIFI_SSID_KEY[] = "wifi_ssid";
constexpr char WIFI_PASS_KEY[] = "wifi_pass";
constexpr char WIFI_VALID_KEY[] = "wifi_valid";
constexpr char MQTT_HOST_KEY[] = "mqtt_host";
constexpr char MQTT_PORT_KEY[] = "mqtt_port";
constexpr char MQTT_USER_KEY[] = "mqtt_user";
constexpr char MQTT_PASS_KEY[] = "mqtt_pass";
constexpr char MQTT_VALID_KEY[] = "mqtt_valid";
}

bool SettingsManager::begin() {
  if (_initialised) return true;

  if (!_prefs.begin(NAMESPACE_NAME, false)) {
    Serial.println("Settings: cannot open NVS namespace");
    return false;
  }

  _wifiSSID = _prefs.getString(WIFI_SSID_KEY, "");
  _wifiPassword = _prefs.getString(WIFI_PASS_KEY, "");
  _wifiValidated = _prefs.getBool(WIFI_VALID_KEY, false);

  _mqttHost = _prefs.getString(MQTT_HOST_KEY, "");
  _mqttPort = _prefs.getUShort(MQTT_PORT_KEY, 1883);
  _mqttUsername = _prefs.getString(MQTT_USER_KEY, "");
  _mqttPassword = _prefs.getString(MQTT_PASS_KEY, "");
  _mqttValidated = _prefs.getBool(MQTT_VALID_KEY, false);

  // Flags never override invalid/incomplete values.
  if (_wifiSSID.isEmpty()) _wifiValidated = false;
  if (_mqttHost.isEmpty() || _mqttPort == 0) _mqttValidated = false;

  _initialised = true;
  Serial.printf("Settings: loaded (WiFi valid=%s, MQTT valid=%s)\n",
                _wifiValidated ? "yes" : "no",
                _mqttValidated ? "yes" : "no");
  return true;
}

bool SettingsManager::isComplete() const {
  return _initialised && _wifiValidated && _mqttValidated && !_wifiSSID.isEmpty() && !_mqttHost.isEmpty() && _mqttPort != 0;
}

bool SettingsManager::isWiFiValidated() const {
  return _initialised && _wifiValidated;
}
bool SettingsManager::isMQTTValidated() const {
  return _initialised && _mqttValidated;
}
String SettingsManager::getWiFiSSID() const {
  return _wifiSSID;
}
String SettingsManager::getWiFiPassword() const {
  return _wifiPassword;
}
bool SettingsManager::hasWiFiPassword() const {
  return !_wifiPassword.isEmpty();
}
String SettingsManager::getMQTTHost() const {
  return _mqttHost;
}
uint16_t SettingsManager::getMQTTPort() const {
  return _mqttPort;
}
String SettingsManager::getMQTTUsername() const {
  return _mqttUsername;
}
String SettingsManager::getMQTTPassword() const {
  return _mqttPassword;
}
bool SettingsManager::hasMQTTPassword() const {
  return !_mqttPassword.isEmpty();
}

bool SettingsManager::writeString(const char* key, const String& value) {
  // putString() returns zero for an empty value even when valid.
  // Verify both presence and content rather than relying on length.
  _prefs.putString(key, value);
  return _prefs.isKey(key) && _prefs.getString(key, "") == value;
}

bool SettingsManager::saveWiFi(const String& ssid, const String& password) {
  if (!_initialised || ssid.isEmpty() || ssid.length() > 32 || password.length() > 63) return false;

  const bool changed = (ssid != _wifiSSID || password != _wifiPassword);
  if (!changed) return true;

  // Disarm validation FIRST: power loss during write cannot leave
  // modified credentials marked as previously validated.
  if (_prefs.putBool(WIFI_VALID_KEY, false) != 1) return false;
  _wifiValidated = false;

  if (!writeString(WIFI_PASS_KEY, password) || !writeString(WIFI_SSID_KEY, ssid)) {
    Serial.println("Settings: WiFi write failed");
    return false;
  }

  _wifiSSID = ssid;
  _wifiPassword = password;
  Serial.println("Settings: WiFi credentials saved");
  return true;
}

bool SettingsManager::setWiFiValidated(bool validated) {
  if (!_initialised || (validated && _wifiSSID.isEmpty())) return false;
  if (_prefs.putBool(WIFI_VALID_KEY, validated) != 1) return false;
  if (_prefs.getBool(WIFI_VALID_KEY, !validated) != validated) return false;
  _wifiValidated = validated;
  return true;
}

bool SettingsManager::saveMQTT(const String& host, uint16_t port,
                               const String& username, const String& password) {
  String cleanHost = host;
  cleanHost.trim();
  if (!_initialised || cleanHost.isEmpty() || cleanHost.length() > 253 || port == 0 || username.length() > 128 || password.length() > 256)
    return false;

  const bool changed = cleanHost != _mqttHost || port != _mqttPort || username != _mqttUsername || password != _mqttPassword;
  if (!changed) return true;

  if (_prefs.putBool(MQTT_VALID_KEY, false) != 1) return false;
  _mqttValidated = false;

  if (!writeString(MQTT_HOST_KEY, cleanHost) || _prefs.putUShort(MQTT_PORT_KEY, port) != sizeof(uint16_t) || !writeString(MQTT_USER_KEY, username) || !writeString(MQTT_PASS_KEY, password)) {
    Serial.println("Settings: MQTT write failed");
    return false;
  }
  if (_prefs.getUShort(MQTT_PORT_KEY, 0) != port) return false;

  _mqttHost = cleanHost;
  _mqttPort = port;
  _mqttUsername = username;
  _mqttPassword = password;
  Serial.println("Settings: MQTT configuration saved");
  return true;
}

bool SettingsManager::setMQTTValidated(bool validated) {
  if (!_initialised || (validated && (_mqttHost.isEmpty() || _mqttPort == 0)))
    return false;
  if (_prefs.putBool(MQTT_VALID_KEY, validated) != 1) return false;
  if (_prefs.getBool(MQTT_VALID_KEY, !validated) != validated) return false;
  _mqttValidated = validated;
  return true;
}

bool SettingsManager::factoryResetSettings(){
 if(!_initialised)return false;
 if(!_prefs.clear())return false;
 _wifiSSID="";_wifiPassword="";_wifiValidated=false;
 _mqttHost="";_mqttPort=1883;_mqttUsername="";_mqttPassword="";_mqttValidated=false;
 Serial.println("[MAINTENANCE] NVS settings erased; LittleFS preserved");return true;
}
