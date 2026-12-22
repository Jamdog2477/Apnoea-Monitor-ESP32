// ==== DisplayManager.h ====
#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>

class DisplayManager {
public:
    enum class BootStep : uint8_t { POWER, STORAGE, SENSORS, WIFI, MQTT, COUNT };
    enum class SensorVisual : uint8_t { ACQUIRING, READY, SIGNAL_QUALITY, FAILED };
    enum class HeartVisual : uint8_t { UNINITIALISED, IDLE, RECORDING, POOR_SIGNAL, FAILED };
    enum class BootResult : uint8_t { PENDING, RUNNING, SUCCESS, FAILED, SKIPPED };

    bool begin(const String& appName);
    void loop();
    void showBootScreen();
    void showAPScreen(const String& ssid, const String& password);
    void showPortalScreen(const String& stationMac, const String& portalUrl);
      void showActiveScreen();
    void showInitializingScreen();void showTestingScreen();
    void showStorageRecovery(bool confirm, bool failed);
    void showMaintenance(uint8_t selection, bool confirmingFactory);
  void showConfirmation(bool format, bool confirmSelected, int countdown);
  void showHoldProgress(uint8_t percent, bool confirmation, uint8_t selection);
    void showOperation(bool formatting, bool complete, bool failed, uint8_t progress);
    enum class TestVisual:uint8_t {PENDING,RUNNING,PASS,WARNING};
    void setTestStatus(uint8_t index,TestVisual state);
    void setTestReady(bool ready);

    void resetBootProgress();
    void setBootStep(BootStep step, BootResult result, const String& error = "");
    void showError(const String& message);
    void clearError();
    void updateConnectivity(bool wifiConnected, bool mqttConnected, int rssi);
    void updateBattery(int percent, bool charging);
    void updateVitals(int bpm, int spo2);
    void onHeartbeatDetected();
    void updateMonitor(SensorVisual optical, SensorVisual ecg, HeartVisual heart, const String& message, uint32_t elapsedSeconds);
    void addECGSample(int32_t raw);
    void updateGY521(float pitch,float roll);
    static constexpr uint32_t PAGE_INTERVAL_MS=10000;

private:
    String _appName;
    enum class Screen { NONE, BOOT, ACCESS_POINT, PORTAL, INITIALIZING, TESTING, STORAGE_RECOVERY, MAINTENANCE, CONFIRMATION, OPERATION, ACTIVE };
    static constexpr uint8_t ROTATION = 3;
    static constexpr uint16_t BG = TFT_BLACK;
    static constexpr uint16_t FG = TFT_WHITE;
    static constexpr uint16_t ACCENT = TFT_CYAN;
    static constexpr uint16_t MUTED = TFT_LIGHTGREY;
    static constexpr uint16_t STATUS_BG = 0x2104;
    static constexpr int ERROR_HEIGHT = 26;

    TFT_eSPI _tft;
    bool _initialised = false;
    Screen _screen = Screen::NONE;
    String _apSSID, _apPassword, _mac, _url;
    String _errorMessage;
    TestVisual _tests[3]={TestVisual::PENDING,TestVisual::PENDING,TestVisual::PENDING};
    uint8_t _maintenanceSelection=0;bool _factoryConfirm=false;
    bool _formatConfirm=false,_formatFailed=false;
  int _confirmCancelY=125,_confirmActionY=150;
    bool _testReady=false;uint32_t _lastTestPaint=0;
    void drawTesting();
    float _gyPitch=0,_gyRoll=0;
    uint32_t _lastGYDraw=0,_lastPageChange=0;
    uint8_t _activePage=0;
    void drawActivePage();
    bool _wifiConnected = false;
    bool _mqttConnected = false;
    int _rssi = -100;
    int _battery = -1;
    bool _charging = false;
    bool _heartbeatOn = false;
    bool _wifiEverConnected = false;
    SensorVisual _opticalVisual = SensorVisual::ACQUIRING;
    SensorVisual _ecgVisual = SensorVisual::ACQUIRING;
    HeartVisual _heartVisual = HeartVisual::UNINITIALISED;
    String _monitorMessage;
    uint32_t _elapsedSeconds = 0, _lastMonitorDraw = 0;
    int _ecgX = 0, _ecgPreviousY = -1;
    unsigned long _heartbeatTime = 0;
    int _bpm = 0;
    int _spo2 = 0;
    int _lastDrawnBpm = -1;
    int _lastDrawnSpo2 = -1;

    // Independently cached status-bar display states
    bool _statusBarInvalidated = true;
    int _lastDrawnBatteryLevel = -2;
    bool _lastDrawnBatteryLow = false;
    int _lastDrawnWifiBars = -2;
    bool _lastDrawnWifiConnected = false;
    int _lastDrawnMQTT = -1;
    int _lastDrawnSetup = -1;
    String _lastDrawnPage = "";

    BootResult _bootResults[static_cast<size_t>(BootStep::COUNT)] = {};
    unsigned long _spinnerTime = 0;
    uint8_t _spinnerPhase = 0;

    void show(Screen screen);
    void renderScreen();
    int bodyTop() const;
    String fitText(const String& value, int maxWidth, uint8_t font = 2);
    void drawText(const String& value, int x, int y, uint16_t colour, uint8_t font = 2);
    void drawHeader(const char* title);
    void drawStatusBar();
    void invalidateStatusBar();
    void updateStatusBattery();
    void updateStatusWiFi();
    void updateStatusMQTT();
    void updateStatusSetup();
    void updateStatusPage(const char* title);
    void updateStatusHeartbeat();
        void drawVitals();
      void renderMonitor();
      void drawSensorIndicator(int cx, int cy, SensorVisual state);
    void drawErrorBar();
    void drawBootList();
    void drawBootIndicator(size_t index);
    void drawBatteryIcon(int cx, int cy);
    void drawWiFiIcon(int cx, int cy);
    void drawMQTTIcon(int cx, int cy);
    void drawSetupIcon(int cx, int cy);
    void drawHeartIcon(int cx, int cy);
    bool drawQRCode(const String& content, int x, int y, int scale);
};
