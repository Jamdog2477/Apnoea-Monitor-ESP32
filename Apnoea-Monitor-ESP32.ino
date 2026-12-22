// ==== Sketch.ino ====
#include <Arduino.h>
#include <WiFi.h>
#include "SensorConfig.h"     // Shared compile-time sensor enable flags
#include "DisplayManager.h"
#include "SettingsManager.h"
#include "SensorManager.h"
#include "StorageManager.h"
#include "WiFiManager.h"
#include "CaptivePortalManager.h"
#include "MQTTManager.h"
#include "PowerManager.h"

constexpr const char* APP_NAME = "APNOEA";

// Sensor selection is in SensorConfig.h, not here.
// ENABLE_SENSOR_BPM controls MAX30102 (BPM and SpO2).
// ENABLE_SENSOR_ECG controls the analogue ECG driver.
// No BYPASS_SENSORS: all enabled sensors must initialise successfully.

enum class DeviceState { BOOT, SETUP, INITIALIZING, TESTING, STORAGE_RECOVERY, MAINTENANCE, ACTIVE, ERROR };
enum class BootState {
  INIT_STORAGE, INIT_SENSORS, LOAD_SETTINGS,
  START_WIFI, WAIT_WIFI, START_MQTT, WAIT_MQTT, COMPLETE
};
enum class SetupState {
  JOIN_AP, OPEN_WEBPAGE, LOGIN_WIFI, CONNECT_WIFI,
  LOGIN_MQTT, CONNECT_MQTT, COMPLETE
};
enum class DeviceError {
  NONE,
  SENSOR_FAILURE, STORAGE_FAILURE, STORAGE_FULL,
  SETTINGS_FAILURE, WIFI_MANAGER_FAILURE,
  MQTT_MANAGER_FAILURE, PORTAL_FAILURE
};

DeviceState deviceState = DeviceState::BOOT;
BootState bootState = BootState::INIT_STORAGE;
SetupState setupState = SetupState::JOIN_AP;
DeviceError deviceError = DeviceError::NONE;

// Confirm these pins against your particular ESP32 DevKit.
static constexpr uint8_t LED_PIN = 25;
static constexpr uint8_t RESET_PIN = 0; // BOOT button on classic ESP32
static constexpr uint32_t RESET_HOLD_TIME = 5000;
static constexpr uint32_t CANCEL_HOLD_TIME = 1000;
static constexpr uint32_t CONFIRM_HOLD_TIME = 3000;
static constexpr uint32_t PORTAL_CLOSE_DELAY = 3000;

unsigned long ledTimer = 0;
bool ledState = false;
bool resetButtonPressed = false;
bool resetHoldHandled = false;
unsigned long resetPressStart = 0;
bool storageInitialised = false;
bool networkAlertShown = false;
enum class RecordingState { WAITING, RECORDING, PAUSED };
RecordingState recordingState = RecordingState::WAITING;
static constexpr uint32_t QUALITY_TIMEOUT_MS = 10000;
static constexpr uint32_t RECOVERY_MS = 2000;
uint32_t qualitySince = 0, recoveredSince = 0, recordingStartedAt = 0;
uint32_t accumulatedRecordingMs = 0;
uint32_t lastVitalsSaved = 0;
bool qualityFault = false;
bool qualityReady = false;


DisplayManager display;
SettingsManager settings;
PowerManager power;
SensorManager sensors;
StorageManager storage;
WiFiManager wifi;
CaptivePortalManager portal(APP_NAME, wifi);
MQTTManager mqtt;

String setupSSID;
String setupPassword;
String setupMQTTHost;
uint16_t setupMQTTPort = 1883;
String setupMQTTUsername;
String setupMQTTPassword;
unsigned long setupCompleteTime = 0;

using Step = DisplayManager::BootStep;
using Result = DisplayManager::BootResult;

void handleResetButton();
void toggleRecording();
void enterSetup();
void enterActive();
void enterError(DeviceError error);
void processDeviceState();
void processBoot();
void processSetup();
void processActive();
void processTesting();
void processStorageRecovery();
void enterMaintenance();
void processMaintenance();
void processError();
void setLEDBlink(uint32_t interval);
void updateDisplayConnectivity();
const char* errorText(DeviceError error);

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("=== HEALTHAPP STARTING ===");
  Serial.println("\n=== BOOT ===");
  Serial.printf("Sensors configured: BPM/MAX30102=%s ECG=%s\n",
                ENABLE_SENSOR_BPM ? "enabled" : "disabled",
                ENABLE_SENSOR_ECG ? "enabled" : "disabled");

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  pinMode(RESET_PIN, INPUT_PULLUP);

  Serial.println("Starting DisplayManager...");
  if (!display.begin(APP_NAME)) {
    Serial.println("Display initialisation failed; no UI available");
    deviceState = DeviceState::ERROR;
    return;
  }
  display.resetBootProgress();
  display.showBootScreen();

  display.setBootStep(Step::POWER, Result::RUNNING);
  Serial.println("Starting PowerManager...");
  power.begin(); // Existing API does not return a success value.
  display.setBootStep(Step::POWER, Result::SUCCESS);

  Serial.println("Starting WifiManager...");
  if (!wifi.begin()) {
    display.setBootStep(Step::WIFI, Result::FAILED, "WiFi manager failed");
    enterError(DeviceError::WIFI_MANAGER_FAILURE);
    return;
  }
  Serial.println("WiFiManager initialised");

  Serial.println("Starting MQTTManager...");
  if (!mqtt.begin()) {
    display.setBootStep(Step::MQTT, Result::FAILED, "MQTT manager failed");
    enterError(DeviceError::MQTT_MANAGER_FAILURE);
    return;
  }
  Serial.println("MQTTManager initialised");

  deviceState = DeviceState::BOOT;
  bootState = BootState::INIT_STORAGE;
}

void loop() {
  handleResetButton();
  power.loop();
  // SensorManager::loop() safely does nothing before start() and when
  // sensor features are disabled.
  sensors.loop();
  if (storageInitialised) storage.loop();
  wifi.loop();
  portal.loop();
  mqtt.loop();
  display.loop();
  updateDisplayConnectivity();
  processDeviceState();
}

void updateDisplayConnectivity() {
  const bool wifiConnected = wifi.isConnected();
  const bool mqttConnected = mqtt.isConnected();
  const int rssi = wifiConnected ? WiFi.RSSI() : -100;
  display.updateConnectivity(wifiConnected, mqttConnected, rssi);
}

void processDeviceState() {
  switch (deviceState) {
    case DeviceState::BOOT: processBoot(); break;
    case DeviceState::SETUP: processSetup(); break;
    case DeviceState::INITIALIZING:display.showInitializingScreen();break;
    case DeviceState::TESTING:processTesting();break;
    case DeviceState::STORAGE_RECOVERY:processStorageRecovery();break;
    case DeviceState::MAINTENANCE:processMaintenance();break;
    case DeviceState::ACTIVE: processActive(); break;
    case DeviceState::ERROR: processError(); break;
  }
}

void setLEDBlink(uint32_t interval) {
  const unsigned long now = millis();
  if (now - ledTimer >= interval) {
    ledTimer = now;
    ledState = !ledState;
    digitalWrite(LED_PIN, ledState ? HIGH : LOW);
  }
}

// =====================================================
// BOOT: ALL ENABLED SENSORS, WIFI AND MQTT ARE REQUIRED
// =====================================================
void processBoot() {
  setLEDBlink(500);
  display.showBootScreen();

  switch (bootState) {
    case BootState::INIT_STORAGE:
      display.setBootStep(Step::STORAGE, Result::RUNNING);
      if (!storage.begin()) {
        display.setBootStep(Step::STORAGE, Result::FAILED,
                            "Storage initialisation failed");
        enterError(DeviceError::STORAGE_FAILURE);
        return;
      }
      storageInitialised = true;
      Serial.println("Storage initialised");
      display.setBootStep(Step::STORAGE, Result::SUCCESS);
      bootState = BootState::INIT_SENSORS;
      break;

    case BootState::INIT_SENSORS: {
      display.setBootStep(Step::SENSORS, Result::RUNNING);
      if (!sensors.begin() || !sensors.isHealthy()) {
        const String reason = sensors.getFailureReason();
        const String message = reason.isEmpty() ? "Sensor initialisation failed" : reason;
        Serial.printf("Boot failed: %s\n", message.c_str());
        display.setBootStep(Step::SENSORS, Result::FAILED, message);
        enterError(DeviceError::SENSOR_FAILURE);
        // Preserve the specific sensor fault in the boot error bar.
        display.showError(message);
        return;
      }
      Serial.println("SensorManager initialised");
      display.setBootStep(Step::SENSORS, Result::SUCCESS);
      bootState = BootState::LOAD_SETTINGS;
      break;
    }

    case BootState::LOAD_SETTINGS:
      if (!settings.begin()) {
        enterError(DeviceError::SETTINGS_FAILURE);
        return;
      }
      if (!settings.isComplete()) {
        enterSetup();
        return;
      }
      Serial.println("Settings loaded");
      bootState = BootState::START_WIFI;
      break;

    case BootState::START_WIFI:
      display.setBootStep(Step::WIFI, Result::RUNNING);
      if (!wifi.connect(settings.getWiFiSSID(),
                        settings.getWiFiPassword(), true)) {
        display.setBootStep(Step::WIFI, Result::FAILED,
                            "WiFi connection request failed");
        enterError(DeviceError::WIFI_MANAGER_FAILURE);
        return;
      }
      Serial.println("WiFi connection requested");
      bootState = BootState::WAIT_WIFI;
      break;

    case BootState::WAIT_WIFI:
      if (wifi.isConnected()) {
        display.setBootStep(Step::WIFI, Result::SUCCESS);
        Serial.println("WiFi connected");
        bootState = BootState::START_MQTT;
      }
      break;

    case BootState::START_MQTT:
      if (!wifi.isConnected()) {
        display.setBootStep(Step::WIFI, Result::RUNNING);
        bootState = BootState::WAIT_WIFI;
        break;
      }
      display.setBootStep(Step::MQTT, Result::RUNNING);
      if (!mqtt.connect(settings.getMQTTHost(),
                        settings.getMQTTPort(),
                        settings.getMQTTUsername(),
                        settings.getMQTTPassword(), true)) {
        display.setBootStep(Step::MQTT, Result::FAILED,
                            "MQTT connection request failed");
        enterError(DeviceError::MQTT_MANAGER_FAILURE);
        return;
      }
      Serial.println("MQTT connection requested");
      bootState = BootState::WAIT_MQTT;
      break;

    case BootState::WAIT_MQTT:
      if (!wifi.isConnected()) {
        display.setBootStep(Step::WIFI, Result::RUNNING);
        display.setBootStep(Step::MQTT, Result::RUNNING);
        bootState = BootState::WAIT_WIFI;
      } else if (mqtt.isConnected()) {
        display.setBootStep(Step::MQTT, Result::SUCCESS);
        Serial.println("MQTT connected");
        bootState = BootState::COMPLETE;
      }
      break;

    case BootState::COMPLETE:
      if (wifi.isConnected() && mqtt.isConnected()) {
        enterActive();
      } else {
        display.setBootStep(Step::MQTT, Result::RUNNING);
        bootState = BootState::WAIT_MQTT;
      }
      break;
  }
}

// =====================================================
// STATE TRANSITIONS
// =====================================================
void enterSetup() {
  Serial.println("Entering Settings Mode");
  sensors.stop();
  if (storageInitialised) storage.stop();
  recordingState = RecordingState::WAITING;
  mqtt.stop();
  wifi.disconnect();
  if (portal.isRunning()) portal.stop();

  setupSSID.clear();
  setupPassword.clear();
  setupMQTTHost.clear();
  setupMQTTUsername.clear();
  setupMQTTPassword.clear();
  setupMQTTPort = 1883;
  setupCompleteTime = 0;
  setupState = SetupState::JOIN_AP;
  deviceState = DeviceState::SETUP;
}

void enterActive() {
  if (deviceState == DeviceState::ACTIVE) return;
  if (!sensors.isHealthy() || !sensors.start()) {
    enterError(DeviceError::SENSOR_FAILURE);
    if (!sensors.getFailureReason().isEmpty())
      display.showError(sensors.getFailureReason());
    return;
  }
  if (!storage.isHealthy()) {
    enterError(DeviceError::STORAGE_FAILURE);
    return;
  }
  // Storage is mounted but recording starts only after a BOOT press.
  Serial.println("Boot complete; entering ACTIVE");
  deviceState = DeviceState::TESTING;
  networkAlertShown = false;
  recordingState = RecordingState::WAITING;
  qualitySince = recoveredSince = accumulatedRecordingMs = 0;
  qualityFault = qualityReady = false;
  display.showTestingScreen();
  Serial.println("[TESTING] Started after boot");
#if ENABLE_SENSOR_BPM
  display.updateVitals(0, 0);
#endif
}

const char* errorText(DeviceError error) {
  switch (error) {
    case DeviceError::SENSOR_FAILURE: return "Sensor failure";
    case DeviceError::STORAGE_FAILURE: return "Storage failure";
    case DeviceError::STORAGE_FULL: return "Storage full";
    case DeviceError::SETTINGS_FAILURE: return "Settings unavailable";
    case DeviceError::WIFI_MANAGER_FAILURE: return "WiFi manager failure";
    case DeviceError::MQTT_MANAGER_FAILURE: return "MQTT manager failure";
    case DeviceError::PORTAL_FAILURE: return "Setup portal failed";
    case DeviceError::NONE: return "Unknown error";
  }
  return "Unknown error";
}

void enterError(DeviceError error) {
  if (deviceState == DeviceState::ERROR) return;
  const DeviceState previousState = deviceState;
  deviceError = error;
  Serial.printf("Device ERROR: %d - %s\n",
                static_cast<int>(error), errorText(error));
  sensors.stop();
  if (storageInitialised) storage.stop();
  recordingState = RecordingState::WAITING;
  if (previousState != DeviceState::ACTIVE) display.showBootScreen();
  display.showError(errorText(error));
  deviceState = DeviceState::ERROR;
}

// =====================================================
// CAPTIVE PORTAL SETUP
// =====================================================
void processSetup() {
  setLEDBlink(200);

  // Preserve setup-mode BOOT-button diagnostics. Long-hold action is
  // implemented centrally in handleResetButton().
  static bool lastButtonState = HIGH;
  const bool buttonState = digitalRead(RESET_PIN);
  if (buttonState != lastButtonState) {
    Serial.printf("[SETUP] BOOT: %s\n",
                  buttonState == LOW ? "PRESSED" : "RELEASED");
    lastButtonState = buttonState;
  }

  if(portal.isRunning()){
    if(!portal.hasClient())display.showAPScreen(CaptivePortalManager::AP_SSID,CaptivePortalManager::AP_PASSWORD);
    else display.showPortalScreen(wifi.getStaMacAddress(),portal.getPortalUrl());
  }
  if (portal.takeWiFiInvalidation()) {
    Serial.println("MQTT: disconnected due to WiFi settings change");
    mqtt.disconnect();
    if (!settings.setMQTTValidated(false)) { enterError(DeviceError::SETTINGS_FAILURE); return; }
    Serial.println("MQTT: validation cleared");
    setupCompleteTime=0;
    setupState=SetupState::LOGIN_WIFI;
  }
  if (portal.hasWiFiSubmission() && setupState!=SetupState::LOGIN_WIFI && setupState!=SetupState::CONNECT_WIFI) {
    mqtt.disconnect();
    if (!settings.setMQTTValidated(false)) { enterError(DeviceError::SETTINGS_FAILURE); return; }
    setupState=SetupState::LOGIN_WIFI;
  }
  switch (setupState) {
    case SetupState::JOIN_AP: {
      if (!portal.isRunning()) {
        PortalSettings portalSettings;
        portalSettings.wifiSSID = settings.getWiFiSSID();
        portalSettings.wifiPasswordSaved = settings.hasWiFiPassword();
        portalSettings.mqttHost = settings.getMQTTHost();
        portalSettings.mqttPort = settings.getMQTTPort();
        portalSettings.mqttUsername = settings.getMQTTUsername();
        portalSettings.mqttPasswordSaved = settings.hasMQTTPassword();
        if (!portal.start(portalSettings)) {
          enterError(DeviceError::PORTAL_FAILURE);
          return;
        }
      }
      if (portal.hasClient())
        setupState = SetupState::OPEN_WEBPAGE;
      break;
    }

    case SetupState::OPEN_WEBPAGE:
      if (!portal.hasClient()) { setupState=SetupState::JOIN_AP; break; }
      if (portal.isPageOpen()) setupState = SetupState::LOGIN_WIFI;
      break;

    case SetupState::LOGIN_WIFI:
      if (!portal.hasClient() && !portal.hasWiFiSubmission()) { setupState=SetupState::JOIN_AP; break; }
      if (!portal.hasWiFiSubmission()) break;
      setupSSID = portal.getSSID();
      setupPassword = portal.getPassword();
      if (portal.reuseWiFiPassword() && setupSSID == settings.getWiFiSSID())
        setupPassword = settings.getWiFiPassword();
      portal.clearWiFiSubmission();
      portal.setConnecting("Connecting to WiFi...");
      display.setBootStep(Step::WIFI, Result::RUNNING);
      if (!wifi.connect(setupSSID, setupPassword, false)) {
        portal.setFailed("Invalid WiFi configuration");
        break;
      }
      setupState = SetupState::CONNECT_WIFI;
      break;

    case SetupState::CONNECT_WIFI:
      if (wifi.isConnected()) {
        if (!settings.saveWiFi(setupSSID, setupPassword) ||
            !settings.setWiFiValidated(true)) {
          portal.setFailed("Failed to save WiFi settings");
          setupState = SetupState::LOGIN_WIFI;
          break;
        }
        display.setBootStep(Step::WIFI, Result::SUCCESS);
        portal.setSuccess("WiFi connected successfully");
        Serial.println("WiFi validated and saved");
        setupPassword.clear();
        setupState = SetupState::LOGIN_MQTT;
      } else if (wifi.hasFailed()) {
        portal.setFailed(wifi.getFailureReason());
        setupState = SetupState::LOGIN_WIFI;
      }
      break;

    case SetupState::LOGIN_MQTT:
      if (portal.hasWiFiSubmission()) { mqtt.disconnect(); settings.setMQTTValidated(false); setupState=SetupState::LOGIN_WIFI; break; }
      if (!portal.hasClient() && !portal.hasMQTTSubmission()) { setupState=SetupState::JOIN_AP; break; }
      if (!portal.hasMQTTSubmission()) break;
      setupMQTTHost = portal.getMQTTHost();
      setupMQTTPort = portal.getMQTTPort();
      setupMQTTUsername = portal.getMQTTUsername();
      setupMQTTPassword = portal.getMQTTPassword();
      if (portal.reuseMQTTPassword() &&
          setupMQTTHost == settings.getMQTTHost() &&
          setupMQTTPort == settings.getMQTTPort() &&
          setupMQTTUsername == settings.getMQTTUsername()) {
        setupMQTTPassword = settings.getMQTTPassword();
      }
      portal.clearMQTTSubmission();
      portal.setConnecting("Connecting to MQTT...");
      display.setBootStep(Step::MQTT, Result::RUNNING);
      if (!mqtt.connect(setupMQTTHost, setupMQTTPort,
                        setupMQTTUsername, setupMQTTPassword, false)) {
        portal.setFailed("Invalid MQTT configuration");
        break;
      }
      setupState = SetupState::CONNECT_MQTT;
      break;

    case SetupState::CONNECT_MQTT:
      if (mqtt.isConnected()) {
        if (!settings.saveMQTT(setupMQTTHost, setupMQTTPort,
                               setupMQTTUsername, setupMQTTPassword) ||
            !settings.setMQTTValidated(true)) {
          portal.setFailed("Failed to save MQTT settings");
          setupState = SetupState::LOGIN_MQTT;
          break;
        }
        display.setBootStep(Step::MQTT, Result::SUCCESS);
        portal.setSuccess("Setup complete");
        Serial.println("MQTT validated and saved");
        setupMQTTPassword.clear();
        setupCompleteTime = millis();
        setupState = SetupState::COMPLETE;
      } else if (mqtt.hasFailed()) {
        portal.setFailed(mqtt.getFailureReason());
        setupState = SetupState::LOGIN_MQTT;
      }
      break;

    case SetupState::COMPLETE:
      if (!settings.isComplete()) {
        enterError(DeviceError::SETTINGS_FAILURE);
        return;
      }
      if (!portal.finishRequested()) break;
        static uint32_t finishAckAt=0;
        if (!finishAckAt) finishAckAt=millis();
        if (millis()-finishAckAt < PORTAL_CLOSE_DELAY) break;
      portal.stop();
      Serial.println("Setup complete; resuming normal boot");
      mqtt.stop();
      wifi.disconnect();
      display.setBootStep(Step::WIFI, Result::PENDING);
      display.setBootStep(Step::MQTT, Result::PENDING);
      bootState = BootState::START_WIFI;
      deviceState = DeviceState::BOOT;
      display.showBootScreen();
      break;
  }
}

// =====================================================
// ACTIVE AND FATAL ERROR
// =====================================================
void processActive() {
  digitalWrite(LED_PIN, recordingState == RecordingState::RECORDING ? HIGH : LOW);
  display.showActiveScreen();
  const uint32_t now=millis();
  const bool hardwareFailure = !sensors.isHealthy();
  if (!storage.isHealthy()) { enterError(DeviceError::STORAGE_FAILURE); return; }
#if ENABLE_SENSOR_BPM
  const bool opticalValid = !hardwareFailure && sensors.hasValidOpticalData();
  display.updateVitals(opticalValid ? sensors.getBPM() : 0,
                       opticalValid ? sensors.getSpO2() : 0);
  if (sensors.consumeHeartbeat()) display.onHeartbeatDetected();
  if (recordingState == RecordingState::RECORDING && opticalValid &&
      now-lastVitalsSaved>=1000) {
    lastVitalsSaved=now;
    if (!storage.addVitals(sensors.getBPM(),sensors.getSpO2(),now)) {
      enterError(DeviceError::STORAGE_FAILURE); return;
    }
  }
#else
  const bool opticalValid = true;
#endif
#if ENABLE_SENSOR_ECG
  // ECG acquisition alone does not prove electrode contact; until lead-off
  // sensing is configured, require a separate validated ECG quality flag.
  const bool ecgValid = false;
  SensorManager::Sample sample;
  uint16_t consumed = 0;
  while (consumed++ < 32 && sensors.readSample(sample)) {
    if ((consumed % 4)==0) display.addECGSample(sample.raw);
    if (recordingState == RecordingState::RECORDING && !hardwareFailure && ecgValid)
      storage.addSample(sample.raw, sample.timestampMs);
  }
#else
  const bool ecgValid = true;
#endif
#if ENABLE_SENSOR_GY521
  display.updateGY521(sensors.gyPitch(),sensors.gyRoll());
  const bool gyValid=sensors.gyValid();
#else
  const bool gyValid=true;
#endif
  const bool valid = !hardwareFailure && opticalValid && ecgValid && gyValid;
  if (valid) {
    if (!recoveredSince) recoveredSince=now;
    if (now-recoveredSince>=RECOVERY_MS) {
      qualityReady=true; qualityFault=false; qualitySince=0;
    }
  } else {
    recoveredSince=0; qualityReady=false;
    if (!qualitySince) qualitySince=now;
    qualityFault=true;
  }
  if (recordingState == RecordingState::RECORDING && qualityFault &&
      now-qualitySince >= QUALITY_TIMEOUT_MS) {
    accumulatedRecordingMs += now-recordingStartedAt;
    storage.stop();
    recordingState=RecordingState::PAUSED;
    Serial.println("Recording auto-paused: sensor quality/failure timeout");
  }
  const uint32_t elapsed = (accumulatedRecordingMs +
     (recordingState==RecordingState::RECORDING ? now-recordingStartedAt : 0))/1000;
  String message;
  if (recordingState==RecordingState::RECORDING) {
    if (qualityFault) {
      const uint32_t remaining = now-qualitySince >= QUALITY_TIMEOUT_MS ? 0 :
        (QUALITY_TIMEOUT_MS-(now-qualitySince)+999)/1000;
      message = String(hardwareFailure ? "SENSOR FAIL " : "POOR SIGNAL ") + String(remaining) + "s";
    } else message="REC  BOOT: PAUSE";
  } else if (!qualityReady) message = hardwareFailure ? "SERVICE REQUIRED" : "PLACE SENSORS";
  else message = recordingState==RecordingState::WAITING ? "READY: PRESS BOOT" : "PAUSED: BOOT RESUME";
  using SV=DisplayManager::SensorVisual;
  using HV=DisplayManager::HeartVisual;
  display.updateMonitor(
#if ENABLE_SENSOR_BPM
    hardwareFailure ? SV::FAILED : opticalValid ? SV::READY : qualitySince && now-qualitySince>2000 ? SV::SIGNAL_QUALITY : SV::ACQUIRING,
#else
    SV::READY,
#endif
#if ENABLE_SENSOR_ECG
    hardwareFailure ? SV::FAILED : ecgValid ? SV::READY : SV::ACQUIRING,
#else
    SV::READY,
#endif
    hardwareFailure ? HV::FAILED : qualityFault ? HV::POOR_SIGNAL :
    recordingState==RecordingState::RECORDING ? HV::RECORDING : HV::IDLE,
    message, elapsed);
  const bool wifiOK=wifi.isConnected(), mqttOK=mqtt.isConnected();
  if (!wifiOK || !mqttOK) {
    display.showError(!wifiOK ? "WiFi connection lost" : "MQTT connection lost");
    networkAlertShown=true;
  } else if (networkAlertShown) { display.clearError(); networkAlertShown=false; }
}

void toggleRecording() {
  if(deviceState==DeviceState::TESTING){
    if(!qualityReady){Serial.println("[TESTING] BOOT ignored: not ready");return;}
    if(!storage.start()){enterError(DeviceError::STORAGE_FAILURE);return;}
    recordingStartedAt=millis();recordingState=RecordingState::RECORDING;
    deviceState=DeviceState::ACTIVE;display.showActiveScreen();
    Serial.println("[RECORDING] Started from READY");return;
  }
  if (deviceState != DeviceState::ACTIVE) return;
  if (recordingState==RecordingState::RECORDING) {
    accumulatedRecordingMs += millis()-recordingStartedAt;
    storage.stop(); recordingState=RecordingState::PAUSED;
    Serial.println("Recording paused by BOOT");
  } else if (qualityReady && sensors.isHealthy() && storage.isHealthy()) {
    if (!storage.start()) { enterError(DeviceError::STORAGE_FAILURE); return; }
    recordingStartedAt=millis();
    recordingState=RecordingState::RECORDING;
    Serial.println("Recording started/resumed by BOOT");
  }
}

void processError() {
  digitalWrite(LED_PIN, LOW);
}

// =====================================================
// LONG-PRESS BOOT BUTTON: SETTINGS MODE, NOT FACTORY RESET
// =====================================================
static bool formatConfirm=false,formatFailed=false;
static uint8_t maintenanceSelection=0;
static bool maintenanceArmed=false;
static DeviceState maintenanceReturn=DeviceState::BOOT;
static bool confirmOpen=false,confirmFormat=false,confirmSelected=false,confirmArmed=false;
static int confirmCountdown=-1;
static bool operationActive=false,operationFormat=false,operationComplete=false,operationFailed=false;
static uint32_t operationStarted=0,operationResultAt=0;
void beginOperation(bool format){
 operationActive=true;operationFormat=format;operationComplete=false;operationFailed=false;
 operationStarted=millis();operationResultAt=0;confirmOpen=false;
 display.showOperation(format,false,false,0);
 bool ok=format?storage.formatAndRemount():settings.factoryResetSettings();
 if(format)storageInitialised=ok;
 if(!format && ok && portal.isRunning())portal.stop();
 operationFailed=!ok;
 if(!ok){display.showOperation(format,false,true,0);Serial.println("[OPERATION] FAILED");}
}

void enterMaintenance(){
 maintenanceReturn=deviceState;
 if(recordingState==RecordingState::RECORDING){storage.stop();recordingState=RecordingState::PAUSED;}
 maintenanceSelection=0;maintenanceArmed=false;confirmOpen=false;
 deviceState=DeviceState::MAINTENANCE;display.showMaintenance(0,false);
}
void openConfirmation(bool format){confirmOpen=true;confirmFormat=format;confirmSelected=false;confirmArmed=false;confirmCountdown=-1;display.showConfirmation(format,false,-1);}
void processMaintenance(){
 if(operationActive){
  uint32_t now=millis();
  if(operationFailed)return;
  if(!operationComplete){
   if(now-operationStarted>=2000){operationComplete=true;operationResultAt=now;display.showOperation(operationFormat,true,false,100);}
   else display.showOperation(operationFormat,false,false,operationFormat?0:(now/110)%8);
  }else if(now-operationResultAt>=1000){operationActive=false;if(operationFormat)display.showMaintenance(maintenanceSelection,false);else enterSetup();}
  return;
 }
 if(confirmOpen)display.showConfirmation(confirmFormat,confirmSelected,confirmCountdown);else display.showMaintenance(maintenanceSelection,false);
}
void selectMaintenance(){
 switch(maintenanceSelection){
 case 0:if(maintenanceReturn==DeviceState::SETUP)deviceState=DeviceState::SETUP;else enterSetup();break;
 case 1:openConfirmation(false);break;
 case 2:openConfirmation(true);break;
 default:deviceState=maintenanceReturn;
  if(deviceState==DeviceState::ACTIVE)display.showActiveScreen();else if(deviceState==DeviceState::BOOT)display.showBootScreen();break;
 }
}
void processStorageRecovery(){display.showStorageRecovery(formatConfirm,formatFailed);}
void handleResetButton(){
 const uint32_t now=millis();const bool down=digitalRead(RESET_PIN)==LOW;
 if(down){
  if(!resetButtonPressed){resetButtonPressed=true;resetHoldHandled=false;resetPressStart=now;return;}
  if(operationActive)return;
  if(resetHoldHandled)return;
  const uint32_t held=now-resetPressStart;
  if(deviceState==DeviceState::MAINTENANCE && maintenanceArmed && (!confirmOpen || confirmArmed)){
   const uint32_t duration=confirmOpen?(confirmSelected?CONFIRM_HOLD_TIME:CANCEL_HOLD_TIME):2000UL;
   display.showHoldProgress((uint8_t)(held<300?0:((held>=duration)?100:(held*100UL/duration))),confirmOpen,confirmOpen?(confirmSelected?1:0):maintenanceSelection);
  }
  if(deviceState==DeviceState::MAINTENANCE && confirmOpen && confirmArmed && confirmSelected){
   int remaining=3-(int)(held/1000);if(remaining<0)remaining=0;
   if(remaining!=confirmCountdown){confirmCountdown=remaining;}
  }
  const uint32_t threshold=(deviceState==DeviceState::MAINTENANCE)?(confirmOpen?(confirmSelected?CONFIRM_HOLD_TIME:CANCEL_HOLD_TIME):2000UL):RESET_HOLD_TIME;
  if(held<threshold)return;
  resetHoldHandled=true;
  if(deviceState==DeviceState::MAINTENANCE){
   if(confirmOpen){
    if(!confirmArmed)return;
    if(!confirmSelected){confirmOpen=false;display.showMaintenance(maintenanceSelection,false);}
    else if(confirmFormat){
     beginOperation(true);
    }else{beginOperation(false);}
   }else if(maintenanceArmed)selectMaintenance();
  }else if(deviceState==DeviceState::STORAGE_RECOVERY){
   if(formatConfirm){if(storage.formatAndRemount()){storageInitialised=true;formatConfirm=false;formatFailed=false;bootState=BootState::INIT_SENSORS;deviceState=DeviceState::BOOT;display.showBootScreen();}else{formatFailed=true;formatConfirm=false;}}
   else if(storage.begin()){storageInitialised=true;bootState=BootState::INIT_SENSORS;deviceState=DeviceState::BOOT;display.showBootScreen();}else formatFailed=true;
  }else enterMaintenance();
  return;
 }
 if(!resetButtonPressed)return;
 const uint32_t held=now-resetPressStart;const bool wasLong=resetHoldHandled;
 resetButtonPressed=false;resetHoldHandled=false;
 if(deviceState==DeviceState::MAINTENANCE && !wasLong)display.showHoldProgress(0,confirmOpen,confirmOpen?(confirmSelected?1:0):maintenanceSelection);
 if(deviceState==DeviceState::MAINTENANCE && confirmOpen && !confirmArmed){confirmArmed=true;return;}
 if(deviceState==DeviceState::MAINTENANCE && !maintenanceArmed){maintenanceArmed=true;return;}
 if(wasLong || held<35)return;
 if(deviceState==DeviceState::MAINTENANCE){
  if(confirmOpen){confirmCountdown=-1;confirmSelected=!confirmSelected;display.showConfirmation(confirmFormat,confirmSelected,-1);}
  else{maintenanceSelection=(maintenanceSelection+1)%4;display.showMaintenance(maintenanceSelection,false);}
 }else if(deviceState==DeviceState::STORAGE_RECOVERY){formatConfirm=!formatConfirm;formatFailed=false;display.showStorageRecovery(formatConfirm,false);}
 else if(deviceState==DeviceState::ACTIVE || deviceState==DeviceState::TESTING)toggleRecording();
}

void processTesting(){
 const uint32_t now=millis();
 static uint32_t started=0,stable[3]={0,0,0};
 static bool previousReady=false;
 if(!started)started=now;
 const bool enabled[3]={ENABLE_SENSOR_BPM,ENABLE_SENSOR_GY521,ENABLE_SENSOR_ECG};
 const bool valid[3]={
#if ENABLE_SENSOR_BPM
 sensors.hasValidOpticalData(),
#else
 false,
#endif
#if ENABLE_SENSOR_GY521
 sensors.gyValid(),
#else
 false,
#endif
 false // ECG lead-off/contact validation is not implemented.
 };
 bool all=true,any=false;
 for(int i=0;i<3;++i){if(!enabled[i])continue;any=true;
  if(valid[i]){if(!stable[i])stable[i]=now;
   if(now-stable[i]>=2000)display.setTestStatus(i,DisplayManager::TestVisual::PASS);
   else{all=false;display.setTestStatus(i,DisplayManager::TestVisual::RUNNING);}}
  else{all=false;stable[i]=0;display.setTestStatus(i,now-started>=10000?
    DisplayManager::TestVisual::WARNING:DisplayManager::TestVisual::RUNNING);}
 }
 qualityReady=all&&any&&sensors.isHealthy();display.setTestReady(qualityReady);
 if(previousReady!=qualityReady){Serial.printf("[TESTING] %s\n",qualityReady?"READY":"NOT READY");previousReady=qualityReady;}
}
