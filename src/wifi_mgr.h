// Wi-Fi: connects to the saved networks in priority order, reconnects when the
// link drops, and runs scans and connection tests for the on-screen setup.
#pragma once
#include <string>
#include <vector>

#include "config.h"
#include "ui.h"

namespace wifimgr {

void begin(const sdm::Config* cfg);  // cfg must outlive the manager
void loop();
void configChanged();  // saved networks changed: restart the connect cycle

ui::WifiState state();
bool connected();
std::string ssid();
std::string ip();
std::string mac();
int rssi();

// Scan (async). Pauses automatic connection attempts for a while so the scan
// and the user's choice aren't interrupted.
void startScan();
bool takeScan(std::vector<ui::ScanResult>& out);  // true once per finished scan

// Test a network chosen on screen. Result via takeTest().
void testConnect(const std::string& ssid, const std::string& password);
// 0 = pending/none, 1 = connected, -1 = failed (msg says why). Reported once.
int takeTest(std::string& msg);

}  // namespace wifimgr
