#include "wifi_mgr.h"

#include <Arduino.h>
#include <WiFi.h>

namespace wifimgr {

namespace {

constexpr uint32_t kAttemptMs = 15000;    // per network
constexpr uint32_t kCycleGapMs = 30000;   // after every saved network failed
constexpr uint32_t kScanPauseMs = 90000;  // auto-connect pause while the user picks

enum class Phase { Idle, Trying, Connected, Waiting, Testing };

const sdm::Config* cfg = nullptr;
Phase phase = Phase::Idle;
size_t netIndex = 0;
uint32_t phaseStart = 0;
std::string currentSsid;
bool everConnected = false;

bool scanRunning = false;
bool scanReady = false;
std::vector<ui::ScanResult> scanResults;
uint32_t pausedUntil = 0;
bool paused = false;

std::string testSsid, testPass;
int testResult = 0;
std::string testMsg;

void beginNet(const std::string& ssid, const std::string& pass) {
  WiFi.disconnect(false, false);
  currentSsid = ssid;
  WiFi.begin(ssid.c_str(), pass.empty() ? nullptr : pass.c_str());
  phaseStart = millis();
}

void tryNext() {
  if (!cfg || cfg->wifi.empty()) {
    phase = Phase::Idle;
    currentSsid.clear();
    return;
  }
  if (netIndex >= cfg->wifi.size()) {
    phase = Phase::Waiting;
    phaseStart = millis();
    netIndex = 0;
    WiFi.disconnect(false, false);
    return;
  }
  const auto& n = cfg->wifi[netIndex];
  phase = Phase::Trying;
  beginNet(n.ssid, n.password);
}

const char* failReason(wl_status_t st) {
  switch (st) {
    case WL_NO_SSID_AVAIL: return "network not found";
    case WL_CONNECT_FAILED: return "connection refused (wrong password?)";
    case WL_CONNECTION_LOST: return "connection lost";
    default: return "timed out (wrong password or weak signal?)";
  }
}

void logPhase() {
  static Phase last = Phase::Idle;
  if (phase == last) return;
  if (phase == Phase::Connected)
    Serial.printf("wifi: connected, %d dBm\n", (int)WiFi.RSSI());
  else if (last == Phase::Connected)
    Serial.printf("wifi: connection lost (status %d)\n", (int)WiFi.status());
  else if (phase == Phase::Waiting)
    Serial.println("wifi: no saved network works, waiting");
  last = phase;
}

}  // namespace

void begin(const sdm::Config* c) {
  cfg = c;
  WiFi.mode(WIFI_STA);
  WiFi.persistent(false);  // our config is the only source of credentials
  WiFi.setAutoReconnect(false);
  WiFi.setHostname("wa0rc-monitor");
  netIndex = 0;
  tryNext();
}

void configChanged() {
  if (phase == Phase::Testing) return;
  if (phase == Phase::Connected && cfg) {
    for (const auto& n : cfg->wifi)
      if (n.ssid == currentSsid) return;  // still a saved network: keep it
  }
  netIndex = 0;
  tryNext();
}

void loop() {
  const uint32_t now = millis();
  const wl_status_t st = WiFi.status();

  if (scanRunning) {
    const int16_t n = WiFi.scanComplete();
    if (n >= 0 || n == WIFI_SCAN_FAILED) {
      scanResults.clear();
      for (int i = 0; i < n; ++i) {
        ui::ScanResult r;
        r.ssid = WiFi.SSID(i).c_str();
        r.rssi = WiFi.RSSI(i);
        r.open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
        scanResults.push_back(r);
      }
      WiFi.scanDelete();
      scanRunning = false;
      scanReady = true;
    }
  }
  if (paused && static_cast<int32_t>(now - pausedUntil) >= 0) paused = false;

  switch (phase) {
    case Phase::Idle:
      if (cfg && !cfg->wifi.empty() && !paused) {
        netIndex = 0;
        tryNext();
      }
      break;
    case Phase::Trying:
      if (st == WL_CONNECTED) {
        phase = Phase::Connected;
        everConnected = true;
      } else if (now - phaseStart > kAttemptMs || st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL) {
        if (paused) {
          WiFi.disconnect(false, false);
          phase = Phase::Waiting;
          phaseStart = now;
        } else {
          ++netIndex;
          tryNext();
        }
      }
      break;
    case Phase::Connected:
      if (st != WL_CONNECTED) {
        netIndex = 0;  // start over with the preferred network
        tryNext();
      }
      break;
    case Phase::Waiting:
      if (!paused && now - phaseStart > kCycleGapMs) {
        netIndex = 0;
        tryNext();
      }
      break;
    case Phase::Testing:
      if (st == WL_CONNECTED) {
        testResult = 1;
        testMsg = "Connected to " + testSsid + ". Saved.";
        phase = Phase::Connected;
        everConnected = true;
        paused = false;
      } else if (now - phaseStart > kAttemptMs || st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL) {
        testResult = -1;
        testMsg = "Could not connect to " + testSsid + ": " + failReason(st);
        paused = false;
        netIndex = 0;
        tryNext();
      }
      break;
  }
  logPhase();
}

ui::WifiState state() {
  if (!cfg || cfg->wifi.empty()) {
    if (phase == Phase::Testing) return ui::WifiState::Connecting;
    return phase == Phase::Connected ? ui::WifiState::Connected : ui::WifiState::NotConfigured;
  }
  switch (phase) {
    case Phase::Connected: return ui::WifiState::Connected;
    case Phase::Trying:
    case Phase::Testing: return ui::WifiState::Connecting;
    default: return everConnected ? ui::WifiState::Disconnected : ui::WifiState::Connecting;
  }
}

bool connected() { return phase == Phase::Connected && WiFi.status() == WL_CONNECTED; }
std::string ssid() { return currentSsid; }
std::string ip() { return connected() ? WiFi.localIP().toString().c_str() : ""; }
std::string mac() { return WiFi.macAddress().c_str(); }
int rssi() { return connected() ? WiFi.RSSI() : 0; }

void startScan() {
  if (scanRunning) return;
  if (!connected()) {
    // A connect attempt in progress makes the scan fail; pause attempts.
    WiFi.disconnect(false, false);
    if (phase == Phase::Trying) {
      phase = Phase::Waiting;
      phaseStart = millis();
    }
  }
  paused = true;
  pausedUntil = millis() + kScanPauseMs;
  scanReady = false;
  scanRunning = WiFi.scanNetworks(true, false) == WIFI_SCAN_RUNNING;
  if (!scanRunning) {
    scanResults.clear();
    scanReady = true;
  }
}

bool takeScan(std::vector<ui::ScanResult>& out) {
  if (!scanReady) return false;
  out = scanResults;
  scanReady = false;
  return true;
}

void testConnect(const std::string& s, const std::string& p) {
  testSsid = s;
  testPass = p;
  testResult = 0;
  phase = Phase::Testing;
  beginNet(s, p);
}

int takeTest(std::string& msg) {
  const int r = testResult;
  if (r != 0) {
    msg = testMsg;
    testResult = 0;
  }
  return r;
}

}  // namespace wifimgr
