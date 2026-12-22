// ==== CatptivePortalManager.cpp ====
#include "CaptivePortalManager.h"

const char* const CaptivePortalManager::AP_SSID = "HealthMonitor-Setup";
const char* const CaptivePortalManager::AP_PASSWORD = "HealthSetup123";

static const uint16_t DNS_PORT = 53;

static const char PORTAL_HTML[] PROGMEM = R"PORTAL(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>{{APP_NAME}} Setup</title><style>:root{font-family:system-ui,Arial,sans-serif;color-scheme:light dark}body{margin:0;background:#eef3f9;color:#172334;padding:20px}main{max-width:520px;margin:auto;background:white;padding:24px;border-radius:16px;box-shadow:0 8px 28px #152d4d22}label{display:block;font-weight:600;margin:14px 0 5px}input{box-sizing:border-box;width:100%;padding:11px;border:1px solid #a0aec0;border-radius:8px;font-size:1rem}button{margin:18px 8px 0 0;background:#1769c2;color:white;border:0;border-radius:8px;padding:12px 18px;font-weight:700;cursor:pointer}button.connect{background:#16834b}button:disabled,button.connect:disabled{background:#a0aec0}#status{border-radius:8px;padding:12px;background:#e4efff;margin:16px 0;white-space:pre-wrap}section[hidden],button[hidden]{display:none!important}@media(prefers-color-scheme:dark){body{background:#101722;color:#eaf1f9}main{background:#1c2735}input{background:#111b28;color:white;border-color:#617287}#status{background:#263d59}}</style></head><body><main><h1>{{APP_NAME}}</h1><p>Configure WiFi, then MQTT.</p><p id="status" role="status" aria-live="polite">Enter WiFi settings.</p><section id="wifiSection"><h2>1. WiFi</h2><form id="wifiForm" action="/wifi"><label for="ssid">Network name (SSID)</label><input id="ssid" name="ssid" maxlength="32" required value="{{SSID}}"><label for="wifiPassword">WiFi password</label><input id="wifiPassword" name="password" type="password" maxlength="63" value="{{WIFI_MASK}}" autocomplete="off"><p><small>{{WIFI_NOTE}}</small></p><button class="connect" id="connectWifi" type="submit">Connect to WiFi</button><button id="nextWifi" type="button" disabled>Next</button></form></section><section id="mqttSection" hidden><h2>2. MQTT</h2><form id="mqttForm" action="/mqtt"><label for="host">Broker host or IP</label><input id="host" name="host" maxlength="253" required value="{{HOST}}"><label for="port">Broker port</label><input id="port" name="port" type="number" min="1" max="65535" required value="{{PORT}}"><label for="username">Username (optional)</label><input id="username" name="username" maxlength="128" value="{{USERNAME}}"><label for="mqttPassword">MQTT password (optional)</label><input id="mqttPassword" name="password" type="password" maxlength="256" value="{{MQTT_MASK}}" autocomplete="off"><p><small>{{MQTT_NOTE}}</small></p><button id="backWifi" type="button">Back</button><button class="connect" id="connectMqtt" type="submit">Connect to MQTT</button><button id="nextMqtt" type="button" disabled>Next</button></form></section><section id="doneSection" hidden><h2>DEVICE SETUP SUCCESSFUL</h2><p>Your device is ready to use. You can safely close this page.</p></section></main><script>(function(){const $=id=>document.getElementById(id);let page='wifi',phase='wifi_form',wifiOK=false,mqttOK=false,wifiDirty=false,mqttDirty=false,finished=false;const status=$('status');function setStatusStyle(failed,success){status.style.color='#ffffff';status.style.backgroundColor=failed?'#7A404D':success?'#245C42':'#263D59';}function setStatus(text,kind){if(status.textContent!==text)status.textContent=text;setStatusStyle(false,false);setStatusStyle(kind==='error',kind==='success');}function colour(){const t=status.textContent.toLowerCase();status.style.color=t.includes('successfully')?'#16834b':(t.includes('failed')||t.includes('lost')?'#c52b35':'');}function paint(){ $('wifiSection').hidden=page!=='wifi';$('mqttSection').hidden=page!=='mqtt';$('doneSection').hidden=page!=='done';$('connectWifi').hidden=wifiOK&&!wifiDirty;$('connectWifi').disabled=phase==='wifi_connecting';$('nextWifi').disabled=!wifiOK||wifiDirty;$('connectMqtt').hidden=mqttOK&&!mqttDirty;$('connectMqtt').disabled=phase==='mqtt_connecting';$('nextMqtt').disabled=!mqttOK||mqttDirty;}async function send(url,form){let r=await fetch(url,{method:'POST',body:form?new URLSearchParams(new FormData(form)):undefined,cache:'no-store'});if(!r.ok){let j={};try{j=await r.json()}catch(e){}throw Error(j.message||'Request failed');}}async function poll(){if(finished)return;try{let r=await fetch('/status',{cache:'no-store'});if(!r.ok)return;let s=await r.json();phase=s.phase;if(!wifiDirty&&phase==='wifi_validated')wifiOK=true;if(!mqttDirty&&phase==='complete')mqttOK=true;if(page==='wifi'&&!wifiDirty)status.textContent=wifiOK?'WiFi connected successfully':s.message||'Enter WiFi settings.';setStatusStyle(false,false);if(page==='mqtt'&&!mqttDirty)status.textContent=mqttOK?'MQTT connected successfully':s.failed?(s.message||'Unable to connect to MQTT broker'):phase==='mqtt_connecting'?(s.message||'Connecting to MQTT...'):'Enter MQTT broker settings.';setStatusStyle(page==='mqtt'&&!!s.failed,(page==='wifi'&&wifiOK&&!wifiDirty)||(page==='mqtt'&&mqttOK&&!mqttDirty));paint();}catch(e){if(!finished)status.textContent='Portal connection unavailable.';setStatusStyle(false,false);}}for(const id of ['ssid','wifiPassword'])$(id).addEventListener('input',()=>{wifiDirty=true;wifiOK=false;mqttOK=false;fetch('/invalidate/wifi',{method:'POST'}).catch(()=>{});status.textContent='WiFi settings changed. Connect to WiFi to continue.';setStatusStyle(false,false);setStatusStyle(false,false);paint();});for(const id of ['host','port','username','mqttPassword'])$(id).addEventListener('input',()=>{mqttDirty=true;mqttOK=false;status.textContent='MQTT settings changed. Connect to MQTT to continue.';setStatusStyle(false,false);setStatusStyle(false,false);paint();});$('wifiForm').addEventListener('submit',async e=>{e.preventDefault();wifiOK=false;status.textContent='Connecting to WiFi...';setStatusStyle(false,false);paint();try{await send('/wifi',e.target);wifiDirty=false;await poll();}catch(err){status.textContent=err.message;setStatusStyle(false,false);}});$('mqttForm').addEventListener('submit',async e=>{e.preventDefault();mqttOK=false;status.textContent='Connecting to MQTT...';setStatusStyle(false,false);paint();try{await send('/mqtt',e.target);mqttDirty=false;await poll();}catch(err){status.textContent=err.message;setStatusStyle(false,false);}});$('nextWifi').addEventListener('click',async()=>{if(!wifiOK||wifiDirty)return;try{await send('/nav/mqtt');page='mqtt';status.textContent='Enter MQTT broker settings.';setStatusStyle(false,false);paint();}catch(e){status.textContent=e.message;setStatusStyle(false,false);}});$('backWifi').addEventListener('click',async()=>{try{await send('/nav/wifi');page='wifi';status.textContent=wifiOK&&!wifiDirty?'WiFi connected successfully':'Enter WiFi settings.';setStatusStyle(false,wifiOK&&!wifiDirty);paint();}catch(e){status.textContent=e.message;setStatusStyle(false,false);}});$('nextMqtt').addEventListener('click',async()=>{if(!mqttOK||mqttDirty)return;try{await send('/finish');finished=true;page='done';status.textContent='Setup complete';setStatusStyle(false,true);setStatusStyle(false,true);paint();}catch(e){status.textContent=e.message;setStatusStyle(false,false);}});paint();poll();setInterval(poll,1200);})();</script></body></html>)PORTAL";

CaptivePortalManager::CaptivePortalManager(const String& appName, WiFiManager& wifi)
  : _appName(appName), _wifi(wifi), _server(80) {}

bool CaptivePortalManager::start(const PortalSettings& settings) {
  if (_running) return true;
  _saved = settings;
  _pageOpen = false;
  _navigateWiFi = true;
  _finishRequested=false;
  _apEmptySince = 0;
  _wifiSubmitted = false;
  _mqttSubmitted = false;
  _failed = false;
  _phase = Phase::WIFI_FORM;
  _message = "Enter your WiFi settings.";
  _ssid.clear();
  _password.clear();
  _mqttHost.clear();
  _mqttUsername.clear();
  _mqttPassword.clear();
  _mqttPort = 1883;

  wifi_mode_t mode = WiFi.getMode();
  if (!WiFi.mode((mode & WIFI_STA) ? WIFI_AP_STA : WIFI_AP)) {
    Serial.println("Portal: cannot enable WiFi AP mode");
    return false;
  }
  if (!WiFi.softAP(AP_SSID, AP_PASSWORD)) {
    Serial.println("Portal: softAP failed");
    return false;
  }
  if (!_dns.start(DNS_PORT, "*", WiFi.softAPIP())) {
    Serial.println("Portal: DNS server failed");
    WiFi.softAPdisconnect(false);
    return false;
  }
  if (!_routesRegistered) registerRoutes();
  _server.begin();
  _running = true;
  Serial.printf("Portal: AP %s at %s\n", AP_SSID, getPortalUrl().c_str());
  return true;
}

void CaptivePortalManager::loop() {
  if (!_running) return;
  _dns.processNextRequest();
  _server.handleClient();
  if (WiFi.softAPgetStationNum() == 0) {
    if (!_apEmptySince) _apEmptySince = millis();
    if (millis() - _apEmptySince >= 500) _pageOpen = false;
  } else _apEmptySince = 0;
}

void CaptivePortalManager::stop() {
  if (!_running) return;
  _running = false;
  _dns.stop();
  _server.stop();
  WiFi.softAPdisconnect(false);  // Do not disconnect the station.
  // Remove AP mode while leaving the STA interface available.
  if (WiFi.getMode() & WIFI_STA) WiFi.mode(WIFI_STA);
  else WiFi.mode(WIFI_OFF);
  _pageOpen = false;
  _wifiSubmitted = _mqttSubmitted = false;
  _password.clear();
  _mqttPassword.clear();
  Serial.println("Portal stopped");
}

bool CaptivePortalManager::isRunning() const {
  return _running;
}
bool CaptivePortalManager::hasClient() const {
  return _running && WiFi.softAPgetStationNum() > 0;
}
bool CaptivePortalManager::needsMQTTDetails() const { return !_navigateWiFi && (_phase==Phase::WIFI_VALIDATED || _phase==Phase::MQTT_CONNECTING || _phase==Phase::COMPLETE); }
bool CaptivePortalManager::isPageOpen() const {
  return _running && _pageOpen;
}
String CaptivePortalManager::getPortalUrl() const {
  return String("http://") + WiFi.softAPIP().toString() + "/";
}

bool CaptivePortalManager::hasWiFiSubmission() const {
  return _wifiSubmitted;
}
String CaptivePortalManager::getSSID() const {
  return _ssid;
}
String CaptivePortalManager::getPassword() const {
  return _password;
}
void CaptivePortalManager::clearWiFiSubmission() {
  _wifiSubmitted = false;
}

bool CaptivePortalManager::hasMQTTSubmission() const {
  return _mqttSubmitted;
}
String CaptivePortalManager::getMQTTHost() const {
  return _mqttHost;
}
uint16_t CaptivePortalManager::getMQTTPort() const {
  return _mqttPort;
}
String CaptivePortalManager::getMQTTUsername() const {
  return _mqttUsername;
}
String CaptivePortalManager::getMQTTPassword() const {
  return _mqttPassword;
}
void CaptivePortalManager::clearMQTTSubmission() {
  _mqttSubmitted = false;
}

void CaptivePortalManager::setConnecting(const String& message) {
  _phase = (_phase == Phase::WIFI_VALIDATED || _phase == Phase::MQTT_CONNECTING)
             ? Phase::MQTT_CONNECTING
             : Phase::WIFI_CONNECTING;
  _failed = false;
  _message = message;
}

void CaptivePortalManager::setSuccess(const String& message) {
  if (_phase == Phase::WIFI_CONNECTING) _phase = Phase::WIFI_VALIDATED;
  else if (_phase == Phase::MQTT_CONNECTING) _phase = Phase::COMPLETE;
  _failed = false;
  _message = message;
  if (_phase == Phase::WIFI_VALIDATED) _password.clear();
  if (_phase == Phase::COMPLETE) _mqttPassword.clear();
}

void CaptivePortalManager::invalidateWiFi() {
  _wifiInvalidated=true;
  _phase=Phase::WIFI_FORM; _failed=false; _message="WiFi settings changed. Reconnect WiFi, then MQTT."; _mqttSubmitted=false; _wifiSubmitted=false; _finishRequested=false; _navigateWiFi=true;
}
void CaptivePortalManager::setFailed(const String& message) {
  if (_phase == Phase::WIFI_CONNECTING) _phase = Phase::WIFI_FORM;
  else if (_phase == Phase::MQTT_CONNECTING) _phase = Phase::WIFI_VALIDATED;
  _failed = true;
  _message = message;
}

void CaptivePortalManager::sendNoCache() {
  _server.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate");
  _server.sendHeader("Pragma", "no-cache");
  _server.sendHeader("X-Content-Type-Options", "nosniff");
}

void CaptivePortalManager::registerRoutes() {
  _server.on("/", HTTP_GET, [this]() {
    handleRoot();
  });
  _server.on("/invalidate/wifi", HTTP_POST, [this](){ invalidateWiFi(); sendNoCache(); _server.send(200,"application/json","{\"accepted\":true}"); });
  _server.on("/wifi", HTTP_POST, [this]() {
    handleWiFiSubmission();
  });
  _server.on("/mqtt", HTTP_POST, [this]() {
    handleMQTTSubmission();
  });
  _server.on("/nav/wifi", HTTP_POST, [this](){
    if(_phase!=Phase::WIFI_VALIDATED && _phase!=Phase::COMPLETE){_server.send(409,"application/json","{\"message\":\"Navigation unavailable\"}");return;}
    _navigateWiFi=true;sendNoCache();_server.send(200,"application/json","{\"accepted\":true}");
  });
  _server.on("/nav/mqtt", HTTP_POST, [this](){
    if(_phase!=Phase::WIFI_VALIDATED && _phase!=Phase::COMPLETE){_server.send(409,"application/json","{\"message\":\"Navigation unavailable\"}");return;}
    _navigateWiFi=false;sendNoCache();_server.send(200,"application/json","{\"accepted\":true}");
  });
  _server.on("/finish", HTTP_POST, [this](){if(_phase!=Phase::COMPLETE || !_wifi.isConnected()){_server.send(409,"application/json","{\"message\":\"Not connected\"}");return;} _finishRequested=true;_server.send(200,"application/json","{\"accepted\":true}");});
  _server.on("/status", HTTP_GET, [this]() {
    handleStatus();
  });

  _server.on("/generate_204", HTTP_GET, [this]() {
    redirectToPortal();
  });
  _server.on("/gen_204", HTTP_GET, [this]() {
    redirectToPortal();
  });
  _server.on("/hotspot-detect.html", HTTP_GET, [this]() {
    redirectToPortal();
  });
  _server.on("/connecttest.txt", HTTP_GET, [this]() {
    redirectToPortal();
  });
  _server.on("/ncsi.txt", HTTP_GET, [this]() {
    redirectToPortal();
  });
  _server.onNotFound([this]() {
    redirectToPortal();
  });
  _routesRegistered = true;
}

void CaptivePortalManager::handleRoot() {
  _pageOpen = true;
  String page = FPSTR(PORTAL_HTML);
  page.replace("{{APP_NAME}}", escapeHTML(_appName));
  page.replace("{{SSID}}", escapeHTML(_saved.wifiSSID));
  page.replace("{{HOST}}", escapeHTML(_saved.mqttHost));
  page.replace("{{USERNAME}}", escapeHTML(_saved.mqttUsername));
  page.replace("{{PORT}}", String(_saved.mqttPort > 0 ? _saved.mqttPort : 1883));
  page.replace("{{WIFI_MASK}}", _saved.wifiPasswordSaved ? "********" : "");
  page.replace("{{MQTT_MASK}}", _saved.mqttPasswordSaved ? "********" : "");
  page.replace("{{WIFI_NOTE}}", _saved.wifiPasswordSaved
                                  ? "Leave dots unchanged to reuse; clear to remove saved password."
                                  : "Leave the password blank only for an open network.");
  page.replace("{{MQTT_NOTE}}", _saved.mqttPasswordSaved
                                  ? "Leave dots unchanged to reuse; clear to remove saved password."
                                  : "Leave blank if the broker needs no password.");
  sendNoCache();
  _server.sendHeader("Content-Security-Policy", "default-src 'self' 'unsafe-inline'; connect-src 'self'; form-action 'self'");
  _server.send(200, "text/html; charset=utf-8", page);
}

void CaptivePortalManager::handleWiFiSubmission() {
  if ((_phase != Phase::WIFI_FORM && _phase != Phase::WIFI_VALIDATED) || _wifiSubmitted) {
    _server.send(409, "application/json", "{\"message\":\"WiFi submission not available\"}");
    return;
  }
  String ssid = _server.arg("ssid");
  String password = _server.arg("password");
  const bool reuse = _saved.wifiPasswordSaved && password == "********";
  if (ssid.isEmpty() || ssid.length() > 32 || password.length() > 63) {
    _server.send(400, "application/json", "{\"message\":\"Invalid WiFi SSID or password length\"}");
    return;
  }
  _ssid = ssid;
  _reuseWiFiPassword = reuse;
  _password = reuse ? String() : password;
  _navigateWiFi=true;
  _wifiSubmitted = true;
  _phase = Phase::WIFI_CONNECTING;
  _finishRequested=false;
  _message = "WiFi details received. Validating...";
  sendNoCache();
  _server.send(200, "application/json", "{\"accepted\":true}");
}

void CaptivePortalManager::handleMQTTSubmission() {
  if ((_phase != Phase::WIFI_VALIDATED && _phase != Phase::COMPLETE) || _mqttSubmitted) {
    _server.send(409, "application/json", "{\"message\":\"Complete WiFi setup first\"}");
    return;
  }
  String host = _server.arg("host");
  host.trim();
  String portArg = _server.arg("port");
  String username = _server.arg("username");
  String password = _server.arg("password");
  const bool reuse = _saved.mqttPasswordSaved && password == "********";
  bool portValid = !portArg.isEmpty();
  for (size_t i = 0; i < portArg.length(); ++i) {
    if (portArg[i] < '0' || portArg[i] > '9') portValid = false;
  }
  unsigned long port = portValid ? strtoul(portArg.c_str(), nullptr, 10) : 0;
  if (host.isEmpty() || host.length() > 253 || !portValid || port == 0 || port > 65535 || username.length() > 128 || password.length() > 256) {
    _server.send(400, "application/json", "{\"message\":\"Invalid MQTT broker settings\"}");
    return;
  }
  _mqttHost = host;
  _mqttPort = static_cast<uint16_t>(port);
  _mqttUsername = username;
  _reuseMQTTPassword = reuse;
  _mqttPassword = reuse ? String() : password;
  _mqttSubmitted = true;
  _phase = Phase::MQTT_CONNECTING;
  _message = "MQTT details received. Validating...";
  sendNoCache();
  _server.send(200, "application/json", "{\"accepted\":true}");
}

void CaptivePortalManager::handleStatus() {
  // Never return passwords, even the temporary ones.
  String response = "{\"phase\":\"" + phaseName() + "\",\"message\":\"" + escapeJSON(_message) + "\",\"navigateWiFi\":" + (_navigateWiFi ? "true" : "false") + ",\"failed\":" + (_failed ? "true" : "false") + "}";
  sendNoCache();
  _server.send(200, "application/json", response);
}

void CaptivePortalManager::redirectToPortal() {
  sendNoCache();
  _server.sendHeader("Location", getPortalUrl(), true);
  _server.send(302, "text/plain", "Open configuration portal");
}

String CaptivePortalManager::phaseName() const {
  switch (_phase) {
    case Phase::WIFI_FORM: return "wifi_form";
    case Phase::WIFI_CONNECTING: return "wifi_connecting";
    case Phase::WIFI_VALIDATED: return "wifi_validated";
    case Phase::MQTT_CONNECTING: return "mqtt_connecting";
    case Phase::COMPLETE: return "complete";
  }
  return "wifi_form";
}

String CaptivePortalManager::escapeHTML(const String& input) {
  String out;
  for (size_t i = 0; i < input.length(); ++i) {
    switch (input[i]) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += input[i]; break;
    }
  }
  return out;
}

String CaptivePortalManager::escapeJSON(const String& input) {
  String out;
  for (size_t i = 0; i < input.length(); ++i) {
    const char c = input[i];
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (c == '\n') out += "\\n";
    else if (c == '\r') out += "\\r";
    else if (c == '\t') out += "\\t";
    else if (static_cast<uint8_t>(c) < 0x20) out += ' ';
    else out += c;
  }
  return out;
}
