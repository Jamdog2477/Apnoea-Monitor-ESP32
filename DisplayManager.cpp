// ==== DisplayManager.cpp ====
#include "DisplayManager.h"
#include "GY521Cube.h"
#include "SensorConfig.h"
#include <ricmoo_qrcode.h> // Renamed ricmoo QRCode header
#include <memory>
#include <new>

namespace {
String escapeWiFiQR(const String& value) {
  String out;
  out.reserve(value.length() * 2);
  for (size_t i = 0; i < value.length(); ++i) {
    const char c = value[i];
    if (c == '\\' || c == ';' || c == ':' || c == ',' || c == '"') out += '\\';
    out += c;
  }
  return out;
}
}

bool DisplayManager::begin(const String& appName) {
  if (_initialised) return true;
  _appName = appName;
  _tft.init();
  _tft.setRotation(ROTATION);
  _tft.fillScreen(BG);
  _tft.setTextWrap(false);
  _initialised = true;
  _screen = Screen::NONE;
  invalidateStatusBar();
  Serial.printf("Display initialised: %dx%d\n", _tft.width(), _tft.height());
  return true;
}

void DisplayManager::loop() {
  if (!_initialised) return;
  const uint32_t now=millis();
  if (now-_spinnerTime >= 110) {
    _spinnerTime=now; _spinnerPhase=(_spinnerPhase+1)%8;
    if (_screen == Screen::BOOT) {
      for (size_t i=0;i<static_cast<size_t>(BootStep::COUNT);++i)
        if (_bootResults[i]==BootResult::RUNNING) drawBootIndicator(i);
    } else if (_screen == Screen::ACTIVE && now-_lastMonitorDraw>=220) {
      _lastMonitorDraw=now; renderMonitor();
    }
  }
  if(_screen==Screen::ACTIVE && now-_lastPageChange>=PAGE_INTERVAL_MS){
    _lastPageChange=now;
#if ENABLE_SENSOR_GY521
    _activePage=(_activePage+1)%2;
#else
    _activePage=0;
#endif
    drawActivePage();
  }
  if(_screen==Screen::TESTING && now-_lastTestPaint>=220){
    _lastTestPaint=now;drawTesting();
  }
  if (_screen==Screen::ACTIVE && _heartbeatOn && now-_heartbeatTime>=120) {
    _heartbeatOn=false; updateStatusHeartbeat();
  }
}

void DisplayManager::show(Screen screen) {
  if (!_initialised || _screen == screen) return;
  _screen = screen;
  renderScreen();
}

void DisplayManager::showBootScreen() { show(Screen::BOOT); }
void DisplayManager::showInitializingScreen(){show(Screen::INITIALIZING);}
void DisplayManager::showMaintenance(uint8_t selection,bool confirmingFactory){
 if(_screen==Screen::MAINTENANCE && _maintenanceSelection==selection && _factoryConfirm==confirmingFactory)return;
 _maintenanceSelection=selection;_factoryConfirm=confirmingFactory;
 if(_screen==Screen::MAINTENANCE)renderScreen();else show(Screen::MAINTENANCE);
}
void DisplayManager::showConfirmation(bool format,bool selected,int countdown){
 static bool prevFormat=false,prevSelected=false;static int prevCountdown=-2;
 if(_screen==Screen::CONFIRMATION && prevFormat==format && prevSelected==selected && prevCountdown==countdown)return;
 bool full=_screen!=Screen::CONFIRMATION || prevFormat!=format || prevSelected!=selected;
 prevFormat=format;prevSelected=selected;prevCountdown=countdown;
 _screen=Screen::CONFIRMATION;
 if(full){
  _tft.fillScreen(BG);drawHeader(format?"FORMAT STORAGE":"FACTORY RESET");
  // Full-width copy, compact vertical spacing. Font 2 is retained for readability.
  const String warning=format?"Warning: This will wipe all sensor data.":"Warning: This will reset device to factory settings.";
  const String note=format?"Note: Device settings will not be erased.":"Note: Sensor data will not be erased.";
  const int usable=_tft.width()-16;
  auto compactLine=[&](const String& text,int y,uint16_t colour){
    if(_tft.textWidth(text,2)<=usable){drawText(text,8,y,colour,2);return y+19;}
    int split=-1;
    for(int i=0;i<(int)text.length();++i)if(text[i]==' ' && _tft.textWidth(text.substring(0,i),2)<=usable)split=i;
    if(split<0){drawText(text,8,y,colour,2);return y+19;}
    drawText(text.substring(0,split),8,y,colour,2);
    drawText(text.substring(split+1),8,y+19,colour,2);
    return y+38;
  };
  int next=compactLine(warning,34,TFT_RED);
  next=compactLine(note,next+3,FG);
  const int cancelY=next+6,confirmY=cancelY+25;
  _confirmCancelY=cancelY;_confirmActionY=confirmY;
  drawText(String(selected?"  ":"> ")+"Cancel",12,cancelY,selected?FG:TFT_CYAN,2);
  drawText(String(selected?"> ":"  ")+(format?"Confirm Format":"Confirm Reset"),12,confirmY,selected?TFT_CYAN:FG,2);
 }
 // Hold progress is drawn by showHoldProgress in a reserved region.

}
void DisplayManager::showHoldProgress(uint8_t percent,bool confirmation,uint8_t selection){
 if(_screen!=(confirmation?Screen::CONFIRMATION:Screen::MAINTENANCE))return;
 static bool visible=false,wasConfirm=false;static uint8_t wasSelection=255,lastPixels=0;
 const int w=44,h=9,x=_tft.width()-w-7;
 const int y=confirmation?(selection?_confirmActionY:_confirmCancelY)+4:(bodyTop()+16+selection*29)+4;
 if(y+h>=_tft.height())return;
 if(percent==0){
   if(visible && wasConfirm==confirmation && wasSelection==selection)_tft.fillRect(x,y,w,h,BG);
   visible=false;lastPixels=0;return;
 }
 if(!visible || wasConfirm!=confirmation || wasSelection!=selection){
   visible=true;wasConfirm=confirmation;wasSelection=selection;lastPixels=0;
   _tft.drawRect(x,y,w,h,TFT_WHITE);_tft.fillRect(x+1,y+1,w-2,h-2,BG);
 }
 uint8_t pixels=((uint16_t)(w-2)*percent)/100;
 if(pixels>lastPixels)_tft.fillRect(x+1+lastPixels,y+1,pixels-lastPixels,h-2,TFT_CYAN);
 lastPixels=pixels;
}
void DisplayManager::showOperation(bool formatting,bool complete,bool failed,uint8_t progress){
 static bool lastFormat=false,lastComplete=false,lastFailed=false;static int lastProgress=-1;
 if(_screen==Screen::OPERATION && lastFormat==formatting && lastComplete==complete && lastFailed==failed && lastProgress==progress)return;
 bool full=_screen!=Screen::OPERATION || lastFormat!=formatting || lastComplete!=complete || lastFailed!=failed;
 lastFormat=formatting;lastComplete=complete;lastFailed=failed;lastProgress=progress;
 _screen=Screen::OPERATION;
 int w=_tft.width(),h=_tft.height(),cx=w/2,cy=h/2;
 if(full){_tft.fillScreen(BG);_tft.setTextDatum(MC_DATUM);_tft.setTextColor(failed?TFT_RED:TFT_WHITE,BG);
 _tft.drawString(failed?(formatting?"FORMAT FAILED":"RESET FAILED"):(complete?(formatting?"FORMAT COMPLETE":"RESET COMPLETE"):(formatting?"FORMATTING...":"RESETTING...")),cx,cy-48,2);}
 if(failed)return;
 if(complete){_tft.drawLine(cx-14,cy,cx-3,cy+12,TFT_GREEN);_tft.drawLine(cx-3,cy+12,cx+19,cy-15,TFT_GREEN);return;}
 if(formatting){int x=cx-80,y=cy-3;_tft.drawRect(x,y,160,20,TFT_WHITE);_tft.fillRect(x+2,y+2,156,16,BG);if(progress)_tft.fillRect(x+2,y+2,(156*progress)/100,16,TFT_BLUE);}
 else{_tft.fillRect(cx-22,cy-22,45,45,BG);const int8_t dx[]={0,12,17,12,0,-12,-17,-12},dy[]={-17,-12,0,12,17,12,0,-12};for(int j=0;j<8;j++){int k=(progress+j)%8;_tft.fillCircle(cx+dx[k],cy+dy[k],j<2?3:2,j<4?TFT_CYAN:TFT_DARKGREY);}}
}
void DisplayManager::showStorageRecovery(bool confirm,bool failed){
 if(_screen==Screen::STORAGE_RECOVERY && _formatConfirm==confirm && _formatFailed==failed)return;
 _formatConfirm=confirm;_formatFailed=failed;
 if(_screen==Screen::STORAGE_RECOVERY)renderScreen();else show(Screen::STORAGE_RECOVERY);
}
void DisplayManager::showTestingScreen(){show(Screen::TESTING);}
void DisplayManager::setTestStatus(uint8_t i,TestVisual state){
 if(i>=3||_tests[i]==state)return;_tests[i]=state;drawTesting();
}
void DisplayManager::setTestReady(bool ready){
 if(_testReady==ready)return;_testReady=ready;drawTesting();
}
void DisplayManager::showActiveScreen() {
 if(_screen!=Screen::ACTIVE){_activePage=0;_lastPageChange=millis();}
 show(Screen::ACTIVE);
}
void DisplayManager::updateGY521(float pitch,float roll){
 _gyPitch=pitch;_gyRoll=roll;
 if(ENABLE_SENSOR_GY521 && _screen==Screen::ACTIVE && _activePage==1 && millis()-_lastGYDraw>=250){
  _lastGYDraw=millis();drawActivePage();
 }
}


void DisplayManager::showAPScreen(const String& ssid, const String& password) {
  if (!_initialised) return;
  if (_screen == Screen::ACCESS_POINT && _apSSID == ssid && _apPassword == password) return;
  _apSSID = ssid;
  _apPassword = password;
  _screen = Screen::ACCESS_POINT;
  renderScreen();
}

void DisplayManager::showPortalScreen(const String& stationMac, const String& portalUrl) {
  if (!_initialised) return;
  if (_screen == Screen::PORTAL && _mac == stationMac && _url == portalUrl) return;
  _mac = stationMac;
  _url = portalUrl;
  _screen = Screen::PORTAL;
  renderScreen();
}


void DisplayManager::resetBootProgress() {
  for (size_t i = 0; i < static_cast<size_t>(BootStep::COUNT); ++i)
    _bootResults[i] = BootResult::PENDING;
  _spinnerTime = millis();
  _spinnerPhase = 0;
  _errorMessage = "";
  if (_initialised && _screen == Screen::BOOT) renderScreen();
}

void DisplayManager::setBootStep(BootStep step, BootResult result, const String& error) {
  const size_t index = static_cast<size_t>(step);
  if (index >= static_cast<size_t>(BootStep::COUNT)) return;
  _bootResults[index] = result;
  if (_initialised && _screen == Screen::BOOT && step != BootStep::POWER)
    drawBootIndicator(index);
  if (result == BootResult::FAILED)
    showError(error.isEmpty() ? "Manager initialisation failed" : error);
}

void DisplayManager::showError(const String& message) {
  if (!_initialised) return;
  if (message.isEmpty()) { clearError(); return; }
  if (_errorMessage == message) return;
  _errorMessage = message;
  if (_screen == Screen::BOOT || _screen == Screen::ACTIVE) drawErrorBar();
}

void DisplayManager::clearError() {
  if (!_initialised || _errorMessage.isEmpty()) return;
  _errorMessage = "";
  if (_screen == Screen::BOOT || _screen == Screen::ACTIVE) drawErrorBar();
}

void DisplayManager::updateConnectivity(bool wifiConnected, bool mqttConnected, int rssi) {
  if (!_initialised) return;
  if (_wifiConnected == wifiConnected && _mqttConnected == mqttConnected && _rssi == rssi) return;
      if (wifiConnected) _wifiEverConnected = true;
    _wifiConnected = wifiConnected;
  _mqttConnected = mqttConnected;
  _rssi = rssi;
  if (_screen != Screen::NONE) drawStatusBar();
}

void DisplayManager::updateBattery(int percent, bool charging) {
  if (!_initialised) return;
  if (percent < 0) percent = -1;
  else if (percent > 100) percent = 100;
  if (_battery == percent && _charging == charging) return;
  _battery = percent;
  _charging = charging;
  if (_screen != Screen::NONE) drawStatusBar();
}

void DisplayManager::updateVitals(int bpm, int spo2) {
#if !ENABLE_SENSOR_BPM
  (void)bpm;
  (void)spo2;
  return;
#else
  bpm = constrain(bpm, 0, 250);
  spo2 = constrain(spo2, 0, 100);
  if (_bpm == bpm && _spo2 == spo2) return;
  const bool hadHeartRate = (_bpm > 0);
  _bpm = bpm;
  _spo2 = spo2;
  if (_initialised && _screen == Screen::ACTIVE) {
    drawVitals();
    if (hadHeartRate != (_bpm > 0)) updateStatusHeartbeat();
  }
#endif
}

void DisplayManager::onHeartbeatDetected() {
#if ENABLE_SENSOR_BPM
  if (!_initialised || _screen != Screen::ACTIVE || _bpm <= 0) return;
  _heartbeatOn = true;
  _heartbeatTime = millis();
  updateStatusHeartbeat();
#endif
}

void DisplayManager::drawVitals() {
#if ENABLE_SENSOR_BPM
  if (!_initialised || _screen != Screen::ACTIVE) return;
      const int valueX = _tft.width() / 2;
    const int bpmY = bodyTop() + 17;
    const int spo2Y = bpmY + 36;
  _tft.setTextDatum(TL_DATUM);
  if (_lastDrawnBpm != _bpm) {
    _tft.fillRect(valueX, bpmY, _tft.width() - valueX - 4, 28, BG);
    _tft.setTextColor(_bpm ? TFT_GREEN : MUTED, BG);
    _tft.drawString(String(_bpm) + " BPM", valueX, bpmY, 4);
    _lastDrawnBpm = _bpm;
  }
  if (_lastDrawnSpo2 != _spo2) {
    _tft.fillRect(valueX, spo2Y, _tft.width() - valueX - 4, 28, BG);
    _tft.setTextColor(_spo2 ? TFT_CYAN : MUTED, BG);
    _tft.drawString(String(_spo2) + "%", valueX, spo2Y, 4);
    _lastDrawnSpo2 = _spo2;
  }
#endif
}

int DisplayManager::bodyTop() const { return 27; }

String DisplayManager::fitText(const String& value, int maxWidth, uint8_t font) {
  if (maxWidth <= 0) return "";
  if (_tft.textWidth(value, font) <= maxWidth) return value;
  String truncated = value;
  while (truncated.length() && _tft.textWidth(truncated + "...", font) > maxWidth)
    truncated.remove(truncated.length() - 1);
  return truncated + "...";
}

void DisplayManager::drawText(const String& value, int x, int y,
                              uint16_t colour, uint8_t font) {
  if (y < 0 || y >= _tft.height() || x < 0 || x >= _tft.width()) return;
  _tft.setTextColor(colour, BG);
  _tft.setTextDatum(TL_DATUM);
  _tft.drawString(fitText(value, _tft.width() - x - 5, font), x, y, font);
}

void DisplayManager::invalidateStatusBar() {
  _statusBarInvalidated = true;
  _lastDrawnBatteryLevel = -2;
  _lastDrawnBatteryLow = false;
  _lastDrawnWifiBars = -2;
  _lastDrawnWifiConnected = false;
  _lastDrawnMQTT = -1;
  _lastDrawnSetup = -1;
  _lastDrawnPage = "";
}

void DisplayManager::drawHeader(const char* title) {
  const int w = _tft.width();
  // Only called during a complete screen render.
  _tft.fillRect(0, 0, w, 24, STATUS_BG);
  invalidateStatusBar();
  _tft.setTextDatum(TL_DATUM);
  _tft.setTextColor(TFT_WHITE, STATUS_BG);
  const String appText = _appName + ":";
  _tft.drawString(appText, 5, 4, 2);
  updateStatusPage(title);
  drawStatusBar();
  if (_screen != Screen::ACCESS_POINT &&
      _screen != Screen::PORTAL &&
      _screen != Screen::PORTAL)
    drawHeartIcon(w - 42, 12);
}

void DisplayManager::drawStatusBar() {
  if (!_initialised || _screen == Screen::NONE || _screen == Screen::OPERATION) return;
  updateStatusBattery();
  const bool setupMode = _screen == Screen::ACCESS_POINT ||
                         _screen == Screen::PORTAL ||
                         _screen == Screen::PORTAL;
  if (setupMode) {
    updateStatusSetup();
  } else {
    updateStatusWiFi();
    updateStatusMQTT();
  }
  _statusBarInvalidated = false;
}

void DisplayManager::updateStatusBattery() {
  const int w = _tft.width();
  const int level = (_battery < 0) ? -1 :
      constrain(map(_battery, 0, 100, 0, 14), 0, 14);
  const bool low = (_battery >= 0 && _battery <= 20);
  if (!_statusBarInvalidated && level == _lastDrawnBatteryLevel &&
      low == _lastDrawnBatteryLow) return;
  _tft.fillRect(w - 26, 0, 25, 24, STATUS_BG);
  drawBatteryIcon(w - 14, 12);
  _lastDrawnBatteryLevel = level;
  _lastDrawnBatteryLow = low;
}

void DisplayManager::updateStatusWiFi() {
  const int w = _tft.width();
  int bars = 4;
  if (_wifiConnected) {
    if (_rssi > -60) bars = 4;
    else if (_rssi > -70) bars = 3;
    else if (_rssi > -80) bars = 2;
    else if (_rssi > -90) bars = 1;
    else bars = 0;
  }
  if (!_statusBarInvalidated && bars == _lastDrawnWifiBars &&
      _wifiConnected == _lastDrawnWifiConnected) return;
  _tft.fillRect(w - 82, 0, 24, 24, STATUS_BG);
  drawWiFiIcon(w - 70, 12);
  _lastDrawnWifiBars = bars;
  _lastDrawnWifiConnected = _wifiConnected;
}

void DisplayManager::updateStatusMQTT() {
  const int w = _tft.width();
  const int state = _mqttConnected ? 1 : 0;
  if (!_statusBarInvalidated && state == _lastDrawnMQTT) return;
  _tft.fillRect(w - 110, 0, 24, 24, STATUS_BG);
  drawMQTTIcon(w - 98, 12);
  _lastDrawnMQTT = state;
}

void DisplayManager::updateStatusSetup() {
  if (!_initialised || _screen == Screen::NONE) return;
  const bool setupMode = _screen == Screen::ACCESS_POINT ||
                         _screen == Screen::PORTAL ||
                         _screen == Screen::PORTAL;
  const int state = setupMode ? 1 : 0;
  if (!_statusBarInvalidated && state == _lastDrawnSetup) return;
  _tft.fillRect(_tft.width() - 53, 0, 22, 24, STATUS_BG);
  if (setupMode) drawSetupIcon(_tft.width() - 42, 12);
  _lastDrawnSetup = state;
}

void DisplayManager::updateStatusPage(const char* title) {
  const int w = _tft.width();
  const bool setupMode = _screen == Screen::ACCESS_POINT ||
                         _screen == Screen::PORTAL ||
                         _screen == Screen::PORTAL;
  const int statusX = setupMode ? w - 60 : w - 142;
  const String appText = _appName + ":";
  const int pageX = 5 + _tft.textWidth(appText, 2) + 5;
  const String page(title ? title : "");
  if (!_statusBarInvalidated && page == _lastDrawnPage) return;
  const int availableWidth = statusX - pageX - 5;
  if (availableWidth <= 0) return;
  _tft.fillRect(pageX, 0, statusX - pageX, 24, STATUS_BG);
  _tft.setTextDatum(TL_DATUM);
  _tft.setTextColor(TFT_WHITE, STATUS_BG);
  _tft.drawString(fitText(page, availableWidth, 2), pageX, 4, 2);
  _lastDrawnPage = page;
}

void DisplayManager::updateStatusHeartbeat() {
  if (!_initialised || _screen != Screen::ACTIVE) return;
  _tft.fillRect(_tft.width() - 53, 0, 22, 24, STATUS_BG);
  drawHeartIcon(_tft.width() - 42, 12);
}

void DisplayManager::drawBatteryIcon(int cx, int cy) {
  const int x = cx - 10;
  const int y = cy - 6;
  const uint16_t colour = (_battery < 0) ? MUTED :
                          (_battery <= 20) ? TFT_RED : TFT_GREEN;
  _tft.drawRect(x, y, 18, 12, colour);
  _tft.fillRect(x + 18, y + 3, 3, 6, colour);
  if (_battery >= 0) {
    const int level = constrain(map(_battery, 0, 100, 0, 14), 0, 14);
    if (level > 0) _tft.fillRect(x + 2, y + 2, level, 8, colour);
  }
}

void DisplayManager::drawHeartIcon(int cx,int cy){
 const uint16_t colour=_heartVisual==HeartVisual::FAILED?TFT_RED:
 _heartVisual==HeartVisual::POOR_SIGNAL?TFT_MAGENTA:
 _heartVisual==HeartVisual::RECORDING?TFT_RED:TFT_WHITE;
 const bool outlineOnly=_heartVisual==HeartVisual::UNINITIALISED || _heartVisual==HeartVisual::FAILED;
 _tft.fillRect(cx-11,cy-11,23,23,STATUS_BG);
 static const int8_t dx[]={0,-2,-4,-6,-8,-9,-9,-8,-6,-4,-2,0,2,4,6,8,9,9,8,6,4,2,0};
 static const int8_t dy[]={-3,-5,-6,-6,-5,-3,0,2,4,6,8,9,8,6,4,2,0,-3,-5,-6,-6,-5,-3};
 if(!outlineOnly){
  for(int y=-6;y<=9;++y){
   float intersections[24];int n=0;
   for(int i=0;i<22;++i){int y1=dy[i],y2=dy[i+1];
    if(y1!=y2 && y>=min(y1,y2) && y<max(y1,y2))
     intersections[n++]=dx[i]+float(dx[i+1]-dx[i])*(y-y1)/(y2-y1);
   }
   for(int i=0;i<n;++i)for(int j=i+1;j<n;++j)
    if(intersections[j]<intersections[i]){float t=intersections[i];intersections[i]=intersections[j];intersections[j]=t;}
   for(int i=0;i+1<n;i+=2){int left=(int)ceilf(intersections[i]),right=(int)floorf(intersections[i+1]);
    if(right>=left)_tft.drawFastHLine(cx+left,cy+y,right-left+1,colour);}
  }
 }
 for(int i=0;i<22;++i)_tft.drawLine(cx+dx[i],cy+dy[i],cx+dx[i+1],cy+dy[i+1],colour);
 if(_heartVisual==HeartVisual::FAILED)_tft.drawLine(cx-9,cy-9,cx+9,cy+9,TFT_RED);
 if(_screen==Screen::ACTIVE && _heartVisual==HeartVisual::RECORDING && _heartbeatOn)
  _tft.drawCircle(cx,cy,10,TFT_RED);
}

void DisplayManager::drawWiFiIcon(int cx, int cy) {
  const bool lost = !_wifiConnected && _wifiEverConnected;
  const uint16_t active = _wifiConnected ? TFT_GREEN : (lost ? TFT_RED : TFT_WHITE);
  const uint16_t inactive = 0x8410;
  int strength=0;
  if(_wifiConnected) strength=_rssi>-60?4:_rssi>-70?3:_rssi>-80?2:_rssi>-90?1:0;
  const int dotY=cy+6;
  for(int i=0;i<3;++i){
    int radius=5+i*4;
    uint16_t c=!_wifiConnected?active:(strength>=i+2?active:inactive);
    _tft.drawArc(cx,dotY,radius,radius-1,135,225,c,STATUS_BG);
  }
  _tft.fillRect(cx-1,dotY-1,3,3,!_wifiConnected?active:(strength>=1?active:inactive));
  if(lost)_tft.drawLine(cx-9,cy-8,cx+9,cy+8,TFT_RED);
}

void DisplayManager::drawMQTTIcon(int cx, int cy) {
  const bool connected = _mqttConnected;
  const uint16_t colour = connected ? TFT_WHITE : MUTED;
  static const int8_t dx[] = { -7, -9, -9, -7, -5, -3, -2, 0, 2, 4, 6, 8, 9, 9, 7, 5, 0, -5, -7 };
  static const int8_t dy[] = { 4, 3, 0, -2, -3, -3, -5, -6, -6, -5, -3, -2, 0, 3, 5, 6, 6, 6, 4 };
  if (connected) {
    _tft.fillCircle(cx - 4, cy, 3, colour);
    _tft.fillCircle(cx + 1, cy - 2, 4, colour);
    _tft.fillCircle(cx + 5, cy, 3, colour);
    _tft.fillRoundRect(cx - 7, cy, 16, 5, 2, colour);
  } else {
    for (int i = 0; i < 18; ++i)
      _tft.drawLine(cx + dx[i], cy + dy[i], cx + dx[i + 1], cy + dy[i + 1], colour);
  }
}

void DisplayManager::drawSetupIcon(int cx, int cy) {
  const bool setupMode = _screen == Screen::ACCESS_POINT ||
                         _screen == Screen::PORTAL ||
                         _screen == Screen::PORTAL;
  if (!setupMode) return;
  const uint16_t colour = TFT_CYAN;
  static const int8_t dx[8] = { 0, 6, 8, 6, 0, -6, -8, -6 };
  static const int8_t dy[8] = { -8, -6, 0, 6, 8, 6, 0, -6 };
  for (int i = 0; i < 8; ++i)
    _tft.drawLine(cx + dx[i] / 2, cy + dy[i] / 2, cx + dx[i], cy + dy[i], colour);
  _tft.drawCircle(cx, cy, 5, colour);
  _tft.fillCircle(cx, cy, 2, STATUS_BG);
}

void DisplayManager::drawErrorBar() {
  if (!_initialised || (_screen != Screen::BOOT && _screen != Screen::ACTIVE)) return;
  const int y = _tft.height() - ERROR_HEIGHT;
  if (_errorMessage.isEmpty()) {
    _tft.fillRect(0, y, _tft.width(), ERROR_HEIGHT, BG);
    return;
  }
  _tft.fillRect(0, y, _tft.width(), ERROR_HEIGHT, TFT_RED);
  _tft.setTextDatum(TL_DATUM);
  _tft.setTextColor(TFT_WHITE, TFT_RED);
  _tft.drawString(fitText(_errorMessage, _tft.width() - 12, 2), 6, y + 5, 2);
}

void DisplayManager::drawBootList() {
  static const BootStep steps[] = {
          BootStep::STORAGE, BootStep::SENSORS, BootStep::WIFI, BootStep::MQTT
  };
  static const char* const names[] = { "Storage", "Sensors", "WiFi", "MQTT" };
  for (size_t row = 0; row < 4; ++row) {
    const int y = 31 + static_cast<int>(row) * 23;
    drawText(names[row], 12, y, FG, 2);
    drawBootIndicator(static_cast<size_t>(steps[row]));
  }
}

void DisplayManager::drawBootIndicator(size_t index) {
  int row = -1;
  switch (static_cast<BootStep>(index)) {
          case BootStep::STORAGE: row = 0; break;
      case BootStep::SENSORS: row = 1; break;
    case BootStep::WIFI: row = 2; break;
    case BootStep::MQTT: row = 3; break;
    default: return;
  }
  const int cx = _tft.width() - 38;
  const int cy = 40 + row * 23;
  _tft.fillRect(cx - 12, cy - 12, 25, 25, BG);
  switch (_bootResults[index]) {
    case BootResult::PENDING:
      _tft.drawCircle(cx, cy, 7, TFT_DARKGREY);
      break;
    case BootResult::RUNNING: {
      // Eight-dot comet: progressively smaller and dimmer behind the leader.
      static const int8_t dx[8] = { 0, 6, 8, 6, 0, -6, -8, -6 };
      static const int8_t dy[8] = { -8, -6, 0, 6, 8, 6, 0, -6 };
      static const uint16_t colours[8] = {
        TFT_CYAN, 0x04FF, 0x0498, 0x0352,
        0x02CC, 0x0228, 0x0185, TFT_DARKGREY
      };
      const uint8_t pos = _spinnerPhase % 8;
      for (uint8_t age = 0; age < 8; ++age) {
        // age 0 is the leading dot, older dots trail counter-clockwise.
        const uint8_t i = (pos + 8 - age) % 8;
        const int x = cx + dx[i];
        const int y = cy + dy[i];
        if (age < 2) _tft.fillCircle(x, y, 2, colours[age]);
        else if (age < 5) _tft.fillCircle(x, y, 1, colours[age]);
        else _tft.drawPixel(x, y, colours[age]);
      }
      break;
    }
    case BootResult::SUCCESS:
      _tft.drawLine(cx - 7, cy, cx - 2, cy + 5, TFT_GREEN);
      _tft.drawLine(cx - 2, cy + 5, cx + 8, cy - 6, TFT_GREEN);
      break;
    case BootResult::FAILED:
      _tft.drawLine(cx - 6, cy - 6, cx + 6, cy + 6, TFT_RED);
      _tft.drawLine(cx + 6, cy - 6, cx - 6, cy + 6, TFT_RED);
      break;
    case BootResult::SKIPPED:
      _tft.drawFastHLine(cx - 6, cy, 13, MUTED);
      break;
  }
}

bool DisplayManager::drawQRCode(const String& content, int x, int y, int scale) {
  constexpr uint8_t VERSION = 8;
  constexpr int QUIET = 4;
  if (scale < 1) return false;
  QRCode qr;
  std::unique_ptr<uint8_t[]> data(new (std::nothrow) uint8_t[qrcode_getBufferSize(VERSION)]);
  if (!data || qrcode_initText(&qr, data.get(), VERSION, ECC_LOW, content.c_str()) != 0) {
    Serial.println("Display: QR generation failed");
    return false;
  }
  const int total = (qr.size + 2 * QUIET) * scale;
  if (x < 0 || y < 0 || x + total > _tft.width() || y + total > _tft.height()) return false;
  _tft.fillRect(x, y, total, total, TFT_WHITE);
  for (int iy = 0; iy < qr.size; ++iy)
    for (int ix = 0; ix < qr.size; ++ix)
      if (qrcode_getModule(&qr, ix, iy))
        _tft.fillRect(x + (ix + QUIET) * scale,
                      y + (iy + QUIET) * scale, scale, scale, TFT_BLACK);
  return true;
}

void DisplayManager::renderScreen() {
  if (!_initialised) return;
  _tft.fillScreen(BG);
  invalidateStatusBar();
  const int y = bodyTop();
  const int gap = (_tft.height() < 180) ? 19 : 25;

  // Preserve wrapping, but use valid C++ lambda syntax.
  auto drawWrapped = [&](const String& text, int x, int startY, int maxWidth,
                         uint16_t colour, uint8_t font, int lineHeight) -> int {
    String line;
    int currentY = startY;
    int start = 0;
    while (start < static_cast<int>(text.length())) {
      int end = text.indexOf(' ', start);
      if (end < 0) end = text.length();
      String word = text.substring(start, end);
      String candidate = line.isEmpty() ? word : line + " " + word;
      if (!line.isEmpty() && _tft.textWidth(candidate, font) > maxWidth) {
        drawText(line, x, currentY, colour, font);
        currentY += lineHeight;
        line = word;
      } else {
        line = candidate;
      }
      start = end + 1;
    }
    if (!line.isEmpty()) {
      drawText(line, x, currentY, colour, font);
      currentY += lineHeight;
    }
    return currentY;
  };

  switch (_screen) {
    case Screen::BOOT: {
      drawHeader("BOOTING...");
      drawBootList();
      break;
    }
    case Screen::ACCESS_POINT: {
      drawHeader("SETUP...");
      const String qrData = String("WIFI:T:WPA;S:") + escapeWiFiQR(_apSSID) + ";P:" + escapeWiFiQR(_apPassword) + ";;";
      const bool hasQR = drawQRCode(qrData, 8, 31, 2);
      if (hasQR) {
        const int x = 135;
        const int maxWidth = _tft.width() - x - 5;
        int textY = 34;
        textY = drawWrapped("Connect to device to setup", x, textY, maxWidth, ACCENT, 2, 18);
        textY += 12;
        drawText("SSID:", x, textY, MUTED, 2);
        textY += 17;
        textY = drawWrapped(_apSSID, x, textY, maxWidth, FG, 2, 18);
        textY += 10;
        drawText("Password:", x, textY, MUTED, 2);
        textY += 17;
        drawWrapped(_apPassword, x, textY, maxWidth, FG, 2, 18);
      } else {
        const int x = 12;
        const int maxWidth = _tft.width() - 24;
        int textY = 38;
        textY = drawWrapped("Connect to device to setup", x, textY, maxWidth, ACCENT, 2, 18);
        textY += 20;
        drawText("SSID:", x, textY, MUTED, 2);
        drawWrapped(_apSSID, x + 65, textY, maxWidth - 65, FG, 2, 18);
        textY += 35;
        drawText("Password:", x, textY, MUTED, 2);
        drawWrapped(_apPassword, x + 100, textY, maxWidth - 100, FG, 2, 18);
      }
      break;
    }
    case Screen::PORTAL: {
      drawHeader("SETUP...");
      const bool hasQR = drawQRCode(_url, 8, 31, 2);
      if (hasQR) {
        const int x = 135;
        const int maxWidth = _tft.width() - x - 5;
        int textY = 34;
        textY = drawWrapped("Open website and complete setup", x, textY, maxWidth, TFT_YELLOW, 2, 18);
        textY += 12;
        drawText("URL:", x, textY, MUTED, 2);
        textY += 17;
        textY = drawWrapped(_url, x, textY, maxWidth, FG, 2, 18);
        textY += 12;
        textY = drawWrapped("Add MAC to router whitelist:", x, textY, maxWidth, MUTED, 2, 18);
        textY += 5;
        drawWrapped(_mac, x, textY, maxWidth, FG, 2, 18);
      } else {
        const int x = 12;
        const int maxWidth = _tft.width() - 24;
        int textY = 38;
        textY = drawWrapped("Open website and complete setup", x, textY, maxWidth, TFT_YELLOW, 2, 18);
        textY += 20;
        drawText("URL:", x, textY, MUTED, 2);
        textY = drawWrapped(_url, x + 50, textY, maxWidth - 50, FG, 2, 18);
        textY += 20;
        textY = drawWrapped("Add MAC to router whitelist:", x, textY, maxWidth, MUTED, 2, 18);
        textY += 5;
        drawWrapped(_mac, x, textY, maxWidth, FG, 2, 18);
      }
      break;
    }
    case Screen::INITIALIZING: {
      drawHeader("INITIALIZING");
      drawText("Please place sensors.",12,y+16,FG,2);
      drawText("Press BOOT when ready to test.",12,y+52,FG,2);
      break;
    }
    case Screen::MAINTENANCE:{
      drawHeader(_factoryConfirm?"FACTORY RESET":"MAINTENANCE");
      if(_factoryConfirm){drawText("Erase settings, keep recordings?",10,y+25,TFT_YELLOW,2);
        drawText("Hold BOOT 5s: confirm",10,y+65,FG,2);
        drawText("Short BOOT: cancel",10,y+95,FG,2);}
      else{const char* items[]={"Device settings","Factory reset","Format storage","Exit"};
        for(int i=0;i<4;++i)drawText(String(i==_maintenanceSelection?"> ":"  ")+items[i],12,y+16+i*29,i==_maintenanceSelection?TFT_CYAN:FG,2);
        drawText("Short: next  Hold 2s: select",10,y+145,FG,2);}
      break;
    }
    case Screen::STORAGE_RECOVERY:{
      drawHeader("STORAGE RECOVERY");
      drawText(_formatFailed?"FORMAT FAILED":"STORAGE UNAVAILABLE",12,y+15,TFT_RED,2);
      drawText("Formatting deletes recordings.",12,y+42,TFT_YELLOW,2);
      drawText(_formatConfirm?"Hold BOOT 5s to FORMAT":"Short BOOT: select FORMAT",12,y+74,FG,2);
      drawText(_formatConfirm?"Short BOOT: cancel":"Hold BOOT 5s: retry mount",12,y+100,FG,2);
      break;
    }
    case Screen::TESTING:drawHeader("TESTING");drawTesting();break;
    case Screen::ACTIVE: { drawActivePage(); break; }
    case Screen::NONE:
      return;
  }
  if (_screen == Screen::BOOT || _screen == Screen::ACTIVE) drawErrorBar();
}

void DisplayManager::updateMonitor(SensorVisual optical, SensorVisual ecg,
                                   HeartVisual heart, const String& message,
                                   uint32_t elapsedSeconds) {
  const bool heartChanged = _heartVisual != heart;
  const bool changed = _opticalVisual != optical || _ecgVisual != ecg ||
                       heartChanged || _monitorMessage != message ||
                       _elapsedSeconds != elapsedSeconds;
  _opticalVisual = optical; _ecgVisual = ecg; _heartVisual = heart;
  _monitorMessage = message; _elapsedSeconds = elapsedSeconds;
  if (_screen == Screen::ACTIVE && changed) {
    if (heartChanged) updateStatusHeartbeat();
    renderMonitor();
  }
}
void DisplayManager::drawSensorIndicator(int cx, int cy, SensorVisual state) {
  _tft.fillRect(cx - 12, cy - 12, 25, 25, BG);
  if (state == SensorVisual::READY) {
    _tft.drawLine(cx - 7, cy, cx - 2, cy + 5, TFT_GREEN);
    _tft.drawLine(cx - 2, cy + 5, cx + 8, cy - 6, TFT_GREEN);
  } else if (state == SensorVisual::FAILED || state == SensorVisual::SIGNAL_QUALITY) {
    const uint16_t c = state == SensorVisual::FAILED ? TFT_RED : TFT_MAGENTA;
    _tft.drawLine(cx - 6, cy - 6, cx + 6, cy + 6, c);
    _tft.drawLine(cx + 6, cy - 6, cx - 6, cy + 6, c);
  } else {
    static const int8_t dx[8] = {0,6,8,6,0,-6,-8,-6};
    static const int8_t dy[8] = {-8,-6,0,6,8,6,0,-6};
    static const uint16_t colours[8] = {TFT_CYAN,0x04FF,0x0498,0x0352,0x02CC,0x0228,0x0185,TFT_DARKGREY};
    for (uint8_t age=0; age<8; ++age) {
      uint8_t i = (_spinnerPhase + 8 - age) % 8;
      if (age < 2) _tft.fillCircle(cx+dx[i],cy+dy[i],2,colours[age]);
      else if (age < 5) _tft.fillCircle(cx+dx[i],cy+dy[i],1,colours[age]);
      else _tft.drawPixel(cx+dx[i],cy+dy[i],colours[age]);
    }
  }
}
void DisplayManager::renderMonitor() {
  if (_screen != Screen::ACTIVE) return;
  const int w = _tft.width(), h = _tft.height();
  const int bottom = h - ERROR_HEIGHT - 28;
  const int indicatorX = w - 17;
#if ENABLE_SENSOR_BPM
  drawSensorIndicator(indicatorX, bodyTop()+25, _opticalVisual);
#endif
#if ENABLE_SENSOR_ECG
  const int ecgTop = bodyTop() + (ENABLE_SENSOR_BPM ? 88 : 10);
  _tft.setTextColor(FG, BG);
  _tft.drawString("ECG", 12, ecgTop, 2);
  drawSensorIndicator(indicatorX, ecgTop + 8, _ecgVisual);
  // Waveform border is drawn once by the initial screen render.
#endif
  _tft.fillRect(0, bottom, w, 28, BG);
  _tft.setTextColor(TFT_WHITE, BG);
  _tft.setTextDatum(TL_DATUM);
  _tft.drawString(fitText(_monitorMessage, w - 98, 2), 6, bottom+6, 2);
  char timer[16];
  snprintf(timer,sizeof(timer),"%02lu:%02lu:%02lu",
           (unsigned long)(_elapsedSeconds/3600),
           (unsigned long)((_elapsedSeconds/60)%60),
           (unsigned long)(_elapsedSeconds%60));
  _tft.drawRightString(timer,w-5,bottom+6,2);
}
void DisplayManager::addECGSample(int32_t raw) {
#if ENABLE_SENSOR_ECG
  if (_screen != Screen::ACTIVE) return;
  const int top = bodyTop() + (ENABLE_SENSOR_BPM ? 110 : 32);
  const int bottom = _tft.height() - ERROR_HEIGHT - 32;
  const int height = bottom - top;
  if (height < 12) return;
  const int left=14, right=_tft.width()-14;
  if (_ecgX < left || _ecgX >= right) { _ecgX=left; _ecgPreviousY=-1; }
  // ADC-centred raw trace. Hardware calibration and lead-off detection are separate.
  const int y = constrain(top + height/2 - (int)((raw-2048)*height/4096), top, bottom);
  _tft.drawFastVLine(_ecgX, top, height+1, BG);
  if (_ecgPreviousY >= 0 && _ecgX > left)
    _tft.drawLine(_ecgX-1,_ecgPreviousY,_ecgX,y,TFT_GREEN);
  else _tft.drawPixel(_ecgX,y,TFT_GREEN);
  _ecgPreviousY=y; ++_ecgX;
#else
  (void)raw;
#endif
}

void DisplayManager::drawActivePage(){
 if(_screen!=Screen::ACTIVE)return;
 const int w=_tft.width(),h=_tft.height();
 _tft.fillRect(0,24,w,h-24-ERROR_HEIGHT,BG);
 if(_activePage==0 || !ENABLE_SENSOR_GY521){
   drawHeader("SUMMARY");
   drawText(String("WiFi: ")+(_wifiConnected?"CONNECTED":"DISCONNECTED"),12,42,FG,2);
   drawText(String("MQTT: ")+(_mqttConnected?"CONNECTED":"DISCONNECTED"),12,70,FG,2);
 }else{
   drawHeader("GY-521");
   const int top=bodyTop()+5;
   const int bottom=h-ERROR_HEIGHT-28;
   const int centerY=(top+bottom)/2;
   const int halfSize=(bottom-top)/4;
   GY521Cube::draw(_tft,w/2,centerY,halfSize,_gyPitch,_gyRoll);
   drawText(String("P ")+String(_gyPitch,0)+" R "+String(_gyRoll,0),10,top,FG,2);
 }
 drawErrorBar();
}

void DisplayManager::drawTesting(){
 if(_screen!=Screen::TESTING)return;
 int w=_tft.width(),top=bodyTop()+8;
 _tft.fillRect(0,24,w,_tft.height()-24-ERROR_HEIGHT,BG);
 drawText("Testing sensor placement",10,top,FG,2);
 const char* names[]={"MAX30102","GY-521","AD8232"};
 const bool enabled[]={ENABLE_SENSOR_BPM,ENABLE_SENSOR_GY521,ENABLE_SENSOR_ECG};
 int row=0;
 for(int i=0;i<3;++i){if(!enabled[i])continue;
  int y=top+28+row*29;row++;int cx=w-28,cy=y+8;drawText(names[i],12,y,FG,2);
  if(_tests[i]==TestVisual::PASS){_tft.drawLine(cx-7,cy,cx-2,cy+5,TFT_GREEN);_tft.drawLine(cx-2,cy+5,cx+8,cy-6,TFT_GREEN);}
  else if(_tests[i]==TestVisual::WARNING)_tft.drawTriangle(cx,cy-8,cx-9,cy+8,cx+9,cy+8,TFT_YELLOW);
  else if(_tests[i]==TestVisual::PENDING)_tft.drawCircle(cx,cy,7,TFT_WHITE);
  else {static const int8_t dx[]={0,6,8,6,0,-6,-8,-6},dy[]={-8,-6,0,6,8,6,0,-6};
   uint8_t phase=(millis()/110)%8;
   for(int k=0;k<8;++k)_tft.fillCircle(cx+dx[k],cy+dy[k],k==phase?2:1,k==phase?TFT_CYAN:TFT_DARKGREY);}
 }
 if(row==0)drawText("NO SENSORS ENABLED",12,top+60,TFT_YELLOW,2);
 else if(_testReady){int y=top+34+row*29;
  drawText("READY",12,y,TFT_GREEN,2);
  drawText("Press BOOT to start recording",12,y+22,FG,2);
  drawText("Press BOOT to stop / start",12,y+45,FG,2);
  drawText("at any time.",12,y+64,FG,2);}
}
