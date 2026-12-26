// WA0RC desktop station monitor: firmware entry point and app loop.
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <WiFi.h>
#include <lvgl.h>
#include <sys/time.h>

#include <algorithm>
#include <cstdlib>
#include <ctime>

#include "board.h"
#include "ca_store.h"
#include "config.h"
#include "config_store.h"
#include "feed.h"
#include "fetcher.h"
#include "fw_update.h"
#include "history.h"
#include "idle_timer.h"
#include "poller.h"
#include "schedule.h"
#include "screen_care.h"
#include "sd_status.h"
#include "status.h"
#include "tap_filter.h"
#include "touch_cal.h"
#include "ui.h"
#include "version.h"
#include "wifi_mgr.h"

namespace {

constexpr const char* kUserAgent = "wa0rc-desk-monitor/" FW_VERSION;
constexpr const char* kTimeProbeUrl = "http://wa0rc.org/";
constexpr uint32_t kNtpGraceMs = 15000;
constexpr uint32_t kShiftEveryMs = 2 * 60 * 1000;  // one pixel; a full orbit in ~1.5 h
constexpr uint32_t kAutoSetupAfterMs = 120000;
constexpr uint32_t kSetupIdleMs = 180000;  // setup screens fall back to the main screen
constexpr int kBufPixels = 480 * 10;  // same RAM cost on every board; 10 lines of the widest screen

enum class Inflight { None, Feed, TimeProbe };

sdm::Config cfg;
std::vector<sdm::ConfigError> cfgErrors;
store::Source cfgSource = store::Source::Defaults;

sdm::Poller poller;
Inflight inflight = Inflight::None;
sdm::Feed feed;
sdm::StationHistory history;
bool haveData = false;
uint32_t lastOkMs = 0;
int64_t lastOkEpoch = -1;
std::string lastError;

bool ntpStarted = false;
uint32_t wifiUpSince = 0;
bool timeProbeDone = false;
bool connectedThisBoot = false;
bool autoSetupShown = false;

bool backlightOn = true;
sdm::IdleTimer idle;
sdm::ScreenCare care;
sdm::CareMode careMode = sdm::CareMode::Normal;
uint32_t saversShown = 0;  // picks the next style for saver_style "cycle"
bool wakePending = false;   // a touch on the dark screen: wake from loop()
bool closeSaverPending = false;  // a touch on the saver: close it from loop()
uint32_t lastShiftMs = 0;
uint32_t shiftStep = 0;
uint32_t lastUiMs = 0;

sdm::SdStatus sdStatus;
bool formatting = false;
volatile bool formatDone = false;
bool formatOk = false;
std::string formatErr;

bool pendingRotate = false;
bool pendingWifiSetup = false;
bool testPending = false;
std::string testSsid, testPass;

lv_display_t* disp = nullptr;
bool swallowTouch = false;
sdm::TapFilter calTaps;
uint32_t lastRawShowMs = 0;
lv_point_t lastPoint{0, 0};

const char* resetReason = "";

const char* resetReasonText(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "software restart";
    case ESP_RST_PANIC: return "CRASH (panic)";
    case ESP_RST_INT_WDT: return "CRASH (interrupt watchdog)";
    case ESP_RST_TASK_WDT: return "CRASH (task watchdog)";
    case ESP_RST_WDT: return "CRASH (watchdog)";
    case ESP_RST_BROWNOUT: return "BROWNOUT (power supply too weak)";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    default: return "other";
  }
}

bool clockValid() { return time(nullptr) > sdm::kClockValidAfter; }

uint32_t tickCb() { return millis(); }

void flushCb(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  board::pushPixels(a->x1, a->y1, lv_area_get_width(a), lv_area_get_height(a),
                    reinterpret_cast<const uint16_t*>(px));
  lv_display_flush_ready(d);
}

void saveConfig() {
  if (formatting) return;  // the card is being erased; saved again afterwards
  std::string err;
  ++cfg.rev;
  // Settings lists only the outcome of the latest save.
  cfgErrors.erase(std::remove_if(cfgErrors.begin(), cfgErrors.end(),
                                 [](const sdm::ConfigError& e) { return e.field == "save"; }),
                  cfgErrors.end());
  if (!store::save(cfg, err)) {
    Serial.printf("config save: %s\n", err.c_str());
    cfgErrors.push_back({"save", err});
  }
  else if (cfgSource == store::Source::Defaults)
    cfgSource = board::sdMounted() ? store::Source::SdCard : store::Source::Nvs;
}

bool scheduleSaysOn() {
  if (!clockValid()) return true;  // unknown time: stay visible
  int wday, minute;
  if (!sdm::localWdayMinute(time(nullptr), wday, minute)) return true;
  return cfg.schedule.isOn(wday, minute);
}

void configureCare() {
  sdm::CareTiming t;
  t.saverEveryMs = static_cast<uint32_t>(cfg.display.saverMinutes) * 60000;
  t.saverMs = static_cast<uint32_t>(cfg.display.saverSeconds) * 1000;
  t.refreshMs = static_cast<uint32_t>(cfg.display.refreshMinutes) * 60000;
  care.configure(t);
}

const char* careModeName(sdm::CareMode m) {
  switch (m) {
    case sdm::CareMode::Normal: return "normal";
    case sdm::CareMode::Saver: return "screensaver";
    case sdm::CareMode::Refresh: return "panel refresh";
    default: return "panel asleep";
  }
}

// The configured style, or the next one in turn for "cycle".
void showNextSaver() {
  static const ui::Saver kinds[3] = {ui::Saver::Bounce, ui::Saver::Stars, ui::Saver::Mystify};
  ui::showSaver(kinds[sdm::saverStyleIndex(cfg.display.saverStyle, saversShown++)]);
}

// Not from inside an LVGL callback: it may load screens and redraw at once.
void applyBacklight() {
  // Outside the schedule the screen only goes dark once it has been idle for a
  // while. Setup screens count as activity; so does booting.
  const uint32_t now = millis();
  if (ui::interacting()) idle.touch(now);
  const bool on = idle.active(now) || scheduleSaysOn();
  if (on != backlightOn) Serial.printf("backlight %s\n", on ? "on" : "off");
  if (!on && backlightOn) ui::cancelSdModal();  // never leave the erase dialog open in the dark

  const sdm::CareMode was = careMode;
  careMode = care.update(now, on, !ui::interacting());
  if (careMode != was) {
    Serial.printf("screen: %s\n", careModeName(careMode));
    if (was == sdm::CareMode::Asleep) board::setPanelSleep(false);
    switch (careMode) {
      case sdm::CareMode::Normal:
        ui::closeSaver();
        break;
      case sdm::CareMode::Saver:
        showNextSaver();
        break;
      case sdm::CareMode::Refresh:
        ui::showSaver(ui::Saver::PanelRefresh);
        break;
      case sdm::CareMode::Asleep:
        ui::closeSaver();
        lv_refr_now(disp);  // leave the station screen in the panel's memory
        board::setPanelSleep(true);
        break;
    }
  }
  if (on && !backlightOn) {
    // Light up only once the panel shows the current screen, not what it
    // held while dark (a refresh colour, an old clock).
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(disp);
  }
  backlightOn = on;
  board::setBacklight(on ? static_cast<uint8_t>(cfg.display.brightness) : 0);
}

void touchCb(lv_indev_t*, lv_indev_data_t* data) {
  int rx = 0, ry = 0;
  const bool down = board::touchRaw(rx, ry);
  data->state = LV_INDEV_STATE_RELEASED;
  data->point = lastPoint;
  if (down) {
    idle.touch(millis());
    care.touched(millis());
  }

  if (ui::calibrating()) {
    const uint32_t now = millis();
    if (now - lastRawShowMs > 150) {
      lastRawShowMs = now;
      ui::calibrationRaw(down, rx, ry);
    }
    if (calTaps.feed(down, rx, ry, now)) {
      Serial.printf("cal tap raw %.0f,%.0f\n", calTaps.x(), calTaps.y());
      ui::calibrationTouch(calTaps.x(), calTaps.y());
    }
    return;
  }
  calTaps.reset();
  if (!backlightOn || ui::saverActive()) {
    // Screen off or screensaver: the touch only brings back the station
    // screen; never pass it through (it could press a hidden button).
    if (down) {
      swallowTouch = true;
      if (backlightOn) closeSaverPending = true;
      else wakePending = true;
    }
    return;
  }
  if (swallowTouch) {
    if (!down) swallowTouch = false;
    return;
  }
  if (!down) return;
  float nx, ny, x, y;
  if (!sdm::applyTouchCal(cfg.touch, rx, ry, nx, ny)) return;
  sdm::nativeToDisplay(cfg.display.rotation, board::nativeWidth(), board::nativeHeight(), nx, ny, x, y);
  const int w = board::width(), h = board::height();
  lastPoint.x = static_cast<int32_t>(x < 0 ? 0 : (x >= w ? w - 1 : x));
  lastPoint.y = static_cast<int32_t>(y < 0 ? 0 : (y >= h ? h - 1 : y));
  data->point = lastPoint;
  data->state = LV_INDEV_STATE_PRESSED;
}

std::string scheduleText() {
  const auto& s = cfg.schedule;
  if (!s.enabled) return "always";
  std::string days;
  if (s.days == 0x3E) days = "Mon-Fri";
  else if (s.days == 0x7F) days = "every day";
  else {
    static const char* const names[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    for (int i = 1; i <= 7; ++i)
      if ((s.days >> (i % 7)) & 1) days += std::string(days.empty() ? "" : " ") + names[i % 7];
  }
  return days + " " + sdm::formatHhMm(s.onMinute) + "-" + sdm::formatHhMm(s.offMinute);
}

std::string formatClock(int64_t epoch, bool seconds, bool utc) {
  if (epoch < sdm::kClockValidAfter) return "";
  time_t t = static_cast<time_t>(epoch);
  struct tm tm {};
  if (utc) gmtime_r(&t, &tm);
  else localtime_r(&t, &tm);
  char b[16];
  strftime(b, sizeof b, seconds ? "%H:%M:%S" : "%H:%M", &tm);
  return b;
}

std::string localClock(int64_t epoch, bool seconds) { return formatClock(epoch, seconds, false); }

void pushModel() {
  const uint32_t now = millis();
  ui::Model m;
  m.wifi = wifimgr::state();
  m.ssid = wifimgr::ssid();
  m.ip = wifimgr::ip();
  m.mac = wifimgr::mac();
  m.rssi = wifimgr::rssi();
  m.haveData = haveData;
  const uint32_t sinceOk = haveData ? (now - lastOkMs) / 1000 : 0;
  m.tuning = sdm::tuningFrom(cfg);
  m.stale = sdm::isStale(haveData, sinceOk, clockValid(), time(nullptr), feed.generatedAt, cfg.staleSeconds);
  const int64_t nowEpoch = clockValid() ? static_cast<int64_t>(time(nullptr)) : -1;
  uint8_t slots[sdm::kHistorySlots];
  for (const auto& s : feed.stations) {
    m.stations.push_back({s.call, s.label, s.detail, s.rawState, s.state, s.reason, s.dashboard, s.info});
    ui::Station& st = m.stations.back();
    if (nowEpoch < 0 || !history.slots(s.call, nowEpoch, slots)) continue;
    st.history.assign(slots, slots + sdm::kHistorySlots);
    const auto since = history.since(s.call);
    st.since = since.at;
    st.sinceExact = since.exact;
    st.sinceClock = localClock(since.at, false);
  }
  m.lastOkClock = localClock(lastOkEpoch, true);
  m.lastOkAgeSec = sinceOk;
  m.nextInSec = (poller.msUntilNext(now) + 999) / 1000;
  m.fetching = inflight == Inflight::Feed;
  m.refreshAllowed = poller.manualAllowed(now);
  m.failures = poller.failures();
  m.lastError = lastError;
  m.nowEpoch = nowEpoch;
  m.clock = localClock(nowEpoch, false);
  m.clockUtc = formatClock(nowEpoch, false, true);
  for (const auto& e : cfgErrors) m.configErrors.push_back(e.field + ": " + e.message);
  m.configSource = store::sourceText(cfgSource);
  m.scheduleText = scheduleText();
  m.sd = sdStatus;
  m.sdBusy = formatting;
  m.version = std::string(FW_VERSION) + " (" FW_BUILD ") " + board::name() + "\nLast reset: " + resetReason;
  ui::update(m);

  // Status LED: dim red while the screen is off and a station is off the air.
  bool offAir = false;
  for (const auto& s : feed.stations) offAir |= s.state == sdm::StationState::OffAir;
  if (!backlightOn && offAir && !m.stale) board::setLed(24, 0, 0);
  else board::setLed(0, 0, 0);
}

void setClock(int64_t epoch) {
  struct timeval tv {static_cast<time_t>(epoch), 0};
  settimeofday(&tv, nullptr);
  Serial.printf("clock set from HTTP Date: %lld\n", static_cast<long long>(epoch));
}

void handleFetchResult() {
  fetcher::Result r;
  if (!fetcher::take(r)) return;
  const uint32_t now = millis();
  const Inflight what = inflight;
  inflight = Inflight::None;
  if (what == Inflight::TimeProbe) {
    timeProbeDone = true;
    if (r.ok && !clockValid()) setClock(r.dateEpoch);
    return;
  }
  if (!clockValid() && r.dateEpoch > sdm::kClockValidAfter) setClock(r.dateEpoch);
  std::string err = r.error;
  if (r.ok) {
    sdm::Feed f;
    if (sdm::parseFeed(r.body.data(), r.body.size(), f, err)) {
      sdm::applyStationNames(f, cfg.stations);
      feed = std::move(f);
      haveData = true;
      lastOkMs = now;
      lastOkEpoch = clockValid() ? static_cast<int64_t>(time(nullptr)) : -1;
      // A gap up to the NO DATA limit counts as the same state throughout.
      for (const auto& s : feed.stations) history.record(s.call, s.state, lastOkEpoch, cfg.staleSeconds);
      lastError.clear();
      poller.succeeded(now);
      Serial.printf("feed ok: %u stations\n", static_cast<unsigned>(feed.stations.size()));
      return;
    }
  }
  lastError = err.empty() ? "unknown error" : err;
  poller.failed(now);
  Serial.printf("feed failed: %s\n", lastError.c_str());
}

void networkTick() {
  const uint32_t now = millis();
  if (!wifimgr::connected()) {
    wifiUpSince = 0;
    return;
  }
  if (!wifiUpSince) wifiUpSince = now ? now : 1;
  connectedThisBoot = true;
  if (!ntpStarted) {
    configTzTime(cfg.timezone.c_str(), "pool.ntp.org", "time.google.com", "time.cloudflare.com");
    ntpStarted = true;
  }
  if (inflight != Inflight::None) return;
  if (!clockValid()) {
    if (now - wifiUpSince < kNtpGraceMs) return;  // give NTP a moment
    if (!timeProbeDone) {
      if (fetcher::startTimeProbe(kTimeProbeUrl)) inflight = Inflight::TimeProbe;
      return;
    }
    // Still no clock: try anyway; the TLS error will say why it failed.
  }
  if (poller.due(now) && fetcher::startGet(cfg.feedUrl)) {
    Serial.printf("fetch start: free heap %u, largest block %u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    poller.started(now);
    inflight = Inflight::Feed;
  }
}

void refreshSd() {
  const uint32_t t0 = millis();
  board::sdInfo(sdStatus);
  Serial.printf("sd: state %d, %s, %llu bytes, fs %s, %d entries (%u ms)\n", static_cast<int>(sdStatus.state),
                sdStatus.cardType.c_str(), static_cast<unsigned long long>(sdStatus.cardBytes), sdStatus.fs.c_str(),
                sdStatus.entries, static_cast<unsigned>(millis() - t0));
}

void formatTask(void*) {
  std::string err;
  formatOk = board::sdFormat(err);
  formatErr = err;
  formatDone = true;
  vTaskDelete(nullptr);
}

void startFormat() {
  refreshSd();
  const std::string blocked = sdm::formatBlockedReason(sdStatus);
  if (!blocked.empty()) {
    ui::showSdResult(false, blocked);
    return;
  }
  Serial.printf("sd: format confirmed (%llu bytes, %s)\n", static_cast<unsigned long long>(sdStatus.cardBytes),
                sdm::formatTypeFor(sdStatus.cardBytes));
  saveConfig();  // make sure the internal copy is current before erasing
  formatting = true;
  formatDone = false;
  ui::showSdBusy();
  pushModel();
  xTaskCreatePinnedToCore(formatTask, "sdformat", 8192, nullptr, 1, nullptr, 0);
}

void finishFormat() {
  formatDone = false;
  formatting = false;
  std::string msg;
  bool ok = formatOk;
  if (ok) {
    saveConfig();  // writes the settings to the fresh card
    std::string verr;
    ok = store::verifySd(cfg, verr);
    refreshSd();
    if (ok) {
      cfgSource = store::Source::SdCard;
      msg = "Card formatted (" + (sdStatus.fs.empty() ? std::string("FAT") : sdStatus.fs) + ", " +
            sdm::formatBytes(sdStatus.totalBytes - sdStatus.usedBytes) + " free). Settings restored.";
    } else {
      msg = "Card formatted, but saving settings to it failed: " + verr + ". Settings are kept in internal memory.";
    }
  } else {
    refreshSd();
    msg = "Format failed: " + formatErr + ". Settings are kept in internal memory.";
  }
  Serial.printf("sd: %s\n", msg.c_str());
  ui::showSdResult(ok, msg);
  pushModel();
}

void doRotate() {
  cfg.display.rotation = (cfg.display.rotation + 1) & 3;
  board::setRotation(cfg.display.rotation);
  lv_display_set_resolution(disp, board::width(), board::height());
  ui::rebuild(board::width(), board::height(), cfg.display.rotation);
  saveConfig();
  pushModel();
}

void uiTick() {
  if (pendingRotate) {
    pendingRotate = false;
    doRotate();
  }
  if (pendingWifiSetup) {
    pendingWifiSetup = false;
    ui::showWifiSetup();
  }
  std::vector<ui::ScanResult> nets;
  if (wifimgr::takeScan(nets)) {
    std::vector<std::string> saved;
    for (const auto& n : cfg.wifi) saved.push_back(n.ssid);
    ui::showScanResults(nets, saved);
  }
  if (testPending) {
    std::string msg;
    const int r = wifimgr::takeTest(msg);
    if (r != 0) {
      testPending = false;
      if (r > 0) {
        sdm::upsertWifi(cfg, testSsid, testPass);
        saveConfig();
        wifimgr::configChanged();
      }
      testPass.clear();
      ui::showConnectResult(r > 0, msg);
    }
  }
  // Nobody touched a setup screen for a while: back to the station view.
  if (formatDone) finishFormat();
  if (ui::interacting() && !ui::calibrating() && !testPending && !formatting &&
      lv_display_get_inactive_time(disp) > kSetupIdleMs)
    ui::showMain();
  // No saved network has worked since boot: offer the setup screen once.
  if (!autoSetupShown && !connectedThisBoot && !cfg.wifi.empty() && millis() > kAutoSetupAfterMs &&
      !ui::interacting()) {
    autoSetupShown = true;
    ui::showWifiSetup();
  }
}

ui::Callbacks callbacks() {
  ui::Callbacks cb;
  cb.refreshNow = [] {
    if (wifimgr::connected() && poller.requestManual(millis())) pushModel();
  };
  cb.rotate = [] { pendingRotate = true; };  // rebuilding inside an event handler is unsafe
  cb.wifiScan = [] { wifimgr::startScan(); };
  cb.wifiConnect = [](const std::string& s, const std::string& p) {
    testSsid = s;
    testPass = p;
    testPending = true;
    wifimgr::testConnect(s, p);
  };
  cb.wifiForget = [](const std::string& s) {
    if (sdm::forgetWifi(cfg, s)) {
      saveConfig();
      wifimgr::configChanged();
    }
  };
  cb.sdRefresh = [] {
    if (!formatting) refreshSd();
    pushModel();
  };
  cb.sdFormat = [] { startFormat(); };
  // Until a tap, like the real one; the care state stays Normal meanwhile.
  // Brightness follows the page as it changes; the rest applies on leaving it.
  cb.brightnessPreview = [](int v) {
    cfg.display.brightness = v;
    if (backlightOn) board::setBacklight(static_cast<uint8_t>(v));
  };
  cb.tuned = [](const sdm::Tuning& t) {
    sdm::applyTuning(cfg, t);
    saveConfig();
    configureCare();
    poller.setInterval(static_cast<uint32_t>(cfg.pollSeconds) * 1000);
    Serial.printf("config: display & timing saved (rev %d)\n", cfg.rev);
  };
  cb.previewSaver = [] {
    Serial.println("screen: screensaver preview");
    showNextSaver();
  };
  cb.calibrated = [](const sdm::TouchCal& c) {
    cfg.touch = c;
    saveConfig();
    if (cfg.wifi.empty()) pendingWifiSetup = true;
  };
  return cb;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.printf("\nWA0RC desk monitor %s (%s) on %s\n", FW_VERSION, FW_BUILD, board::name());
  resetReason = resetReasonText(esp_reset_reason());
  Serial.printf("reset reason: %s, free heap %u, largest block %u\n", resetReason,
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));

  const bool sd = board::sdBegin();
  cfgSource = store::load(cfg, cfgErrors);
  Serial.printf("SD %s, config from %s, %u errors\n", sd ? "mounted" : "absent", store::sourceText(cfgSource),
                static_cast<unsigned>(cfgErrors.size()));
  for (const auto& e : cfgErrors) Serial.printf("  config %s: %s\n", e.field.c_str(), e.message.c_str());

  board::displayBegin(cfg.display);
  fwupdate::runIfPresent();

  setenv("TZ", cfg.timezone.c_str(), 1);
  tzset();

  lv_init();
  lv_tick_set_cb(tickCb);
  disp = lv_display_create(board::width(), board::height());
  // One buffer: flushCb is synchronous, so a second one would only cost heap.
  static std::vector<uint16_t> buf(kBufPixels);
  lv_display_set_buffers(disp, buf.data(), nullptr, buf.size() * 2, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, flushCb);
  lv_indev_t* touch = lv_indev_create();
  lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(touch, touchCb);

  ui::init(board::width(), board::height(), board::nativeWidth(), board::nativeHeight(), cfg.display.rotation,
           callbacks());
  int dx, dy;
  sdm::careShift(shiftStep, dx, dy);  // start on the orbit: every later move is one pixel
  ui::setShift(dx, dy);

  poller.setInterval(static_cast<uint32_t>(cfg.pollSeconds) * 1000);
  castore::begin(store::readExtraCa());
  fetcher::begin(castore::data(), castore::size(), kUserAgent);
  wifimgr::begin(&cfg);

  if (!cfg.touch.valid && !board::touchNeedsCalibration()) {
    cfg.touch.valid = true;  // capacitive: raw = panel pixels
    cfg.touch.a = 1;
    cfg.touch.e = 1;
  }
  if (!cfg.touch.valid || board::bootButtonHeld()) ui::showCalibration();
  else if (cfg.wifi.empty()) ui::showWifiSetup();
  pushModel();
  configureCare();
  applyBacklight();
}

void loop() {
  const uint32_t now = millis();
  wifimgr::loop();
  handleFetchResult();
  networkTick();
  uiTick();
  if (now - lastUiMs >= 1000 || wakePending || closeSaverPending) {
    lastUiMs = now;
    wakePending = false;
    if (closeSaverPending) {
      closeSaverPending = false;
      ui::closeSaver();  // before the state machine notices, so it's instant
    }
    applyBacklight();
    pushModel();
  }
  if (now - lastShiftMs >= kShiftEveryMs) {
    lastShiftMs = now;
    int dx, dy;
    sdm::careShift(++shiftStep, dx, dy);
    ui::setShift(dx, dy);
  }
  lv_timer_handler();
  delay(5);
}
