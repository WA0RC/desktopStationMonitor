// LVGL user interface. Board independent: the firmware and the host simulator
// both drive it through UiModel (state in) and UiCallbacks (actions out).
// Call every function from the LVGL thread only.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "feed.h"
#include "sd_status.h"
#include "station_state.h"
#include "touch_cal.h"
#include "tuning.h"

namespace ui {

struct Station {
  std::string call, label, detail, rawState;
  sdm::StationState state = sdm::StationState::Unknown;
  // Detail screen only.
  std::string reason, dashboard;
  std::vector<sdm::StationInfo> info;
  // From the device's own readings (history.h); empty/-1 when the wall clock
  // is unknown.
  int64_t since = -1;        // the current state began (epoch)
  bool sinceExact = false;   // false: only "at least since" (no change seen yet)
  std::string sinceClock;    // `since` as local "14:02"
  std::vector<uint8_t> history;  // last 24 h, oldest first, sdm::kHistorySlots values
};

enum class WifiState { NotConfigured, Connecting, Connected, Disconnected };

struct Model {
  // Wi-Fi
  WifiState wifi = WifiState::NotConfigured;
  std::string ssid, ip, mac;
  int rssi = 0;
  // Feed data
  bool haveData = false;
  bool stale = true;
  std::vector<Station> stations;
  std::string lastOkClock;   // "14:32:05", empty when the wall clock is unknown
  uint32_t lastOkAgeSec = 0; // since the last good fetch
  uint32_t nextInSec = 0;    // until the next scheduled fetch
  bool fetching = false;
  bool refreshAllowed = true;
  int failures = 0;
  std::string lastError;     // last failed attempt, empty after a success
  // Info
  int64_t nowEpoch = -1;     // wall time, -1 when unknown
  std::string clock;         // "14:35", empty when unknown
  std::string clockUtc;      // "20:35", empty when unknown
  std::vector<std::string> configErrors;
  std::string configSource;  // "SD card", "internal memory", "defaults"
  std::string scheduleText;  // "Mon-Fri 07:00-18:00"
  sdm::Tuning tuning;        // current values for the Display & timing page
  std::string version;
  // SD card screen
  sdm::SdStatus sd;
  bool sdBusy = false;  // format running
};

struct ScanResult {
  std::string ssid;
  int rssi = 0;
  bool open = false;
};

struct Callbacks {
  std::function<void()> refreshNow;
  std::function<void()> rotate;          // next rotation; app rebuilds via rebuild()
  std::function<void()> wifiScan;        // results arrive via showScanResults()
  std::function<void(const std::string& ssid, const std::string& password)> wifiConnect;
  std::function<void(const std::string& ssid)> wifiForget;
  std::function<void(const sdm::TouchCal&)> calibrated;
  std::function<void()> calibrationStarted;
  std::function<void()> sdRefresh;  // re-read card status, then update()
  std::function<void()> sdFormat;   // confirmed in the modal; app shows the busy screen
  std::function<void()> previewSaver;  // app picks the style and calls showSaver()
  std::function<void(int)> brightnessPreview;      // while on Display & timing
  std::function<void(const sdm::Tuning&)> tuned;   // leaving it, when something changed
};

// Builds all screens for a display of w x h. nativeW/H and rotation are needed
// to convert calibration targets to native panel coordinates.
void init(int w, int h, int nativeW, int nativeH, int rotation, Callbacks cb);
// Rebuilds the screens after a rotation change; shows the main screen.
void rebuild(int w, int h, int rotation);

void update(const Model& m);  // cheap; call about once a second

void showMain();
void showSettings();
void showStation(const std::string& call);  // detail screen; does nothing for an unknown call
void showWifiSetup();   // starts a scan
void showTuning();      // Display & timing, from Model::tuning
void showCalibration(); // touch calibration; app must feed raw points
bool calibrating();
// True while a screen other than the main one or a screensaver is open
// (setup in progress).
bool interacting();
// Feed one debounced raw tap while calibrating.
void calibrationTouch(float rawX, float rawY);
// Live raw reading for the calibration screen (diagnostics).
void calibrationRaw(bool down, int rawX, int rawY);

// Wi-Fi setup feedback.
void showScanResults(const std::vector<ScanResult>& nets, const std::vector<std::string>& saved);
void showConnectResult(bool ok, const std::string& message);

// SD card screen, format confirmation and result.
void showSdCard();
void showSdBusy();
void showSdResult(bool ok, const std::string& message);
void cancelSdModal();  // e.g. when the backlight turns off
bool sdModalOpen();

// Shift the main layout by a few pixels (burn-in care). Kept across rebuild().
void setShift(int dx, int dy);

// Image-retention care (see screen_care.h). A saver replaces the main screen
// until closeSaver() or until another screen is shown. Bounce keeps the
// station states on screen; PanelRefresh cycles full-screen colours and is
// meant to run with the backlight off.
enum class Saver { Bounce, Stars, Mystify, PanelRefresh };
void showSaver(Saver kind);
void closeSaver();  // back to the main screen; does nothing without a saver
bool saverActive();

// For the simulator: open the password screen for `ssid`.
void debugShowPassword(const std::string& ssid);
// For the simulator: open the format modal with the hold bar at `progress`.
void debugSdModal(float progress);

}  // namespace ui
