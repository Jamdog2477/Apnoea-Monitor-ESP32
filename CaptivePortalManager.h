// ==== CaptivePortalManager.h ====
#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include "WiFiManager.h"

struct PortalSettings {
  String wifiSSID;
  bool wifiPasswordSaved = false;
  String mqttHost;
  uint16_t mqttPort = 1883;
  String mqttUsername;
  bool mqttPasswordSaved = false;
};

class CaptivePortalManager {
public:
  static const char* const AP_SSID;
  static const char* const AP_PASSWORD;

  explicit CaptivePortalManager(const String& appName, WiFiManager& wifi);

  bool start(const PortalSettings& settings);
  void loop();
  void stop();
  bool isRunning() const;
  bool finishRequested() const {return _finishRequested;}
  bool hasClient() const;
  bool isPageOpen() const;
  bool needsMQTTDetails() const;
  bool isNavigatingWiFi() const { return _navigateWiFi; }
  String getPortalUrl() const;

  bool hasWiFiSubmission() const;
  String getSSID() const;
  String getPassword() const;
  bool reuseWiFiPassword() const { return _reuseWiFiPassword; }
  bool reuseMQTTPassword() const { return _reuseMQTTPassword; }
  void clearWiFiSubmission();

  bool hasMQTTSubmission() const;
  String getMQTTHost() const;
  uint16_t getMQTTPort() const;
  String getMQTTUsername() const;
  String getMQTTPassword() const;
  void clearMQTTSubmission();

  void setConnecting(const String& message);
  void setSuccess(const String& message);
  void setFailed(const String& message);
  void invalidateWiFi();
  bool takeWiFiInvalidation() { bool v=_wifiInvalidated; _wifiInvalidated=false; return v; }

private:
  String _appName;

  enum class Phase : uint8_t {
    WIFI_FORM,
    WIFI_CONNECTING,
    WIFI_VALIDATED,
    MQTT_CONNECTING,
    COMPLETE
  };

  WiFiManager& _wifi;
  WebServer _server;
  DNSServer _dns;
  bool _routesRegistered = false;
  bool _running = false;
  bool _pageOpen = false;
  bool _navigateWiFi = false;
  bool _finishRequested=false;
  bool _wifiInvalidated=false;
  uint32_t _apEmptySince = 0;
  bool _wifiSubmitted = false;
  bool _mqttSubmitted = false;
  bool _failed = false;
  Phase _phase = Phase::WIFI_FORM;
  String _message;
  PortalSettings _saved;
  String _ssid;
  String _password;
  bool _reuseWiFiPassword=false;
  bool _reuseMQTTPassword=false;
  String _mqttHost;
  uint16_t _mqttPort = 1883;
  String _mqttUsername;
  String _mqttPassword;

  void registerRoutes();
  void handleRoot();
  void handleWiFiSubmission();
  void handleMQTTSubmission();
  void handleStatus();
  void redirectToPortal();
  String phaseName() const;
  static String escapeHTML(const String& value);
  static String escapeJSON(const String& value);
  void sendNoCache();
};
