// UI behaviour tests: the real LVGL screens on an in-memory display, driven by
// a simulated touch. Run with `pio test -e native_ui` (no hardware).
#include <lvgl.h>
#include <src/lvgl_private.h>  // screen count, for the leak test
#include <unity.h>

#include <cstring>
#include <string>
#include <vector>

#include "history.h"
#include "ui.h"

namespace {

uint32_t nowMs = 0;
lv_display_t* disp = nullptr;
lv_point_t finger{0, 0};
bool fingerDown = false;

int refreshes, rotates, scans, formats, sdReads;
std::vector<std::string> connects, forgets;  // "ssid|password", "ssid"
std::vector<int> previews;           // brightness previews
std::vector<sdm::Tuning> tunes;      // saved from Display & timing

void flush(lv_display_t* d, const lv_area_t*, uint8_t*) { lv_display_flush_ready(d); }

void readTouch(lv_indev_t*, lv_indev_data_t* data) {
  data->point = finger;
  data->state = fingerDown ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void run(uint32_t ms) {
  for (uint32_t t = 0; t < ms; t += 10) {
    nowMs += 10;
    lv_timer_handler();
  }
}

// True when an opaque object drawn later hides all of `o` (e.g. the NO DATA panel).
bool covered(lv_obj_t* o) {
  lv_area_t a, b;
  lv_obj_get_coords(o, &a);
  for (lv_obj_t* p = o; lv_obj_get_parent(p); p = lv_obj_get_parent(p)) {
    lv_obj_t* parent = lv_obj_get_parent(p);
    for (uint32_t i = lv_obj_get_index(p) + 1; i < lv_obj_get_child_count(parent); ++i) {
      lv_obj_t* s = lv_obj_get_child(parent, static_cast<int32_t>(i));
      if (lv_obj_has_flag(s, LV_OBJ_FLAG_HIDDEN) || lv_obj_get_style_bg_opa(s, LV_PART_MAIN) != LV_OPA_COVER) continue;
      lv_obj_get_coords(s, &b);
      if (b.x1 <= a.x1 && b.y1 <= a.y1 && b.x2 >= a.x2 && b.y2 >= a.y2) return true;
    }
  }
  return false;
}

// First visible label containing `text` on the current screen.
lv_obj_t* findIn(lv_obj_t* o, const char* text) {
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return nullptr;
  if (lv_obj_check_type(o, &lv_label_class) && std::strstr(lv_label_get_text(o), text) && !covered(o)) return o;
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); ++i)
    if (lv_obj_t* f = findIn(lv_obj_get_child(o, static_cast<int32_t>(i)), text)) return f;
  return nullptr;
}
lv_obj_t* find(const char* text) { return findIn(lv_screen_active(), text); }

void assertShown(const char* text) { TEST_ASSERT_NOT_NULL_MESSAGE(find(text), text); }
void assertNotShown(const char* text) { TEST_ASSERT_NULL_MESSAGE(find(text), text); }

void press(const char* text) {
  lv_obj_t* o = find(text);
  TEST_ASSERT_NOT_NULL_MESSAGE(o, text);
  lv_obj_scroll_to_view_recursive(o, LV_ANIM_OFF);
  lv_obj_update_layout(lv_screen_active());
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  finger = {(a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2};
  fingerDown = true;
}
void release() {
  fingerDown = false;
  run(100);
}
void tap(const char* text) {
  press(text);
  run(80);
  release();
}

ui::Model okModel() {
  ui::Model m;
  m.wifi = ui::WifiState::Connected;
  m.ssid = "Guest";
  m.rssi = -60;
  m.haveData = true;
  m.stale = false;
  m.stations = {{"WA0RC-B", "D-STAR", "Last key-up 27 h ago", "on_air", sdm::StationState::OnAir},
                {"KD0JWD", "DMR", "Slot 1 down", "degraded", sdm::StationState::Degraded},
                {"KD0JWD-5", "APRS iGate", "No beacon", "off_air", sdm::StationState::OffAir}};
  m.stations[0].dashboard = "https://dstar.wa0rc.org/";
  m.stations[0].info = {{"Internet gateway", "Online", -1}, {"Last key-up", "", 1797737992 - 7200}};
  m.nowEpoch = 1797737992;
  m.lastOkClock = "14:32:05";
  m.lastOkAgeSec = 40;
  m.nextInSec = 20;
  m.sd.state = sdm::SdStatus::State::Mounted;
  m.sd.cardType = "SDHC/SDXC";
  m.sd.fs = "FAT32";
  m.sd.cardBytes = 15931539456ull;
  return m;
}

void show(int w, int h, int rotation) {
  lv_display_set_resolution(disp, w, h);
  ui::rebuild(w, h, rotation);
  ui::update(okModel());
  run(50);
}

void openFormatModal() {
  ui::showSdCard();
  run(50);
  tap("Format SD card");
  TEST_ASSERT_TRUE(ui::sdModalOpen());
}

}  // namespace

void setUp() {
  refreshes = rotates = scans = formats = sdReads = 0;
  connects.clear();
  forgets.clear();
  fingerDown = false;
  show(320, 240, 1);
}
void tearDown() {}

void test_main_shows_every_station() {
  for (const char* t : {"WA0RC-B", "KD0JWD-5", "ON AIR", "DEGRADED", "OFF AIR", "Slot 1 down", "D-STAR"}) assertShown(t);
  assertNotShown("NO DATA");
  TEST_ASSERT_FALSE(ui::interacting());
}

// A dead feed must never look like a dead (or healthy) station: R3 in issue #1.
void test_stale_data_hides_station_states() {
  ui::Model m = okModel();
  m.stale = true;
  ui::update(m);
  run(50);
  assertShown("NO DATA");
  assertNotShown("ON AIR");
  assertNotShown("OFF AIR");
  ui::update(okModel());
  run(50);
  assertShown("ON AIR");
  assertNotShown("NO DATA");
}

void test_failed_fetch_shows_error() {
  ui::Model m = okModel();
  m.failures = 1;
  m.lastError = "TLS: out of memory";
  ui::update(m);
  run(50);
  assertShown("Retry");
  assertShown("out of memory");
}

void test_refresh_works_in_every_layout() {
  const int sizes[][3] = {{320, 240, 1}, {240, 320, 0}, {480, 320, 1}, {320, 480, 0}, {480, 480, 0}};
  int n = 0;
  for (const auto& s : sizes) {
    show(s[0], s[1], s[2]);
    tap(LV_SYMBOL_REFRESH);
    TEST_ASSERT_EQUAL(++n, refreshes);
  }
}

void test_refresh_disabled_while_fetching() {
  ui::Model m = okModel();
  m.fetching = true;
  ui::update(m);
  run(50);
  tap(LV_SYMBOL_REFRESH);
  TEST_ASSERT_EQUAL(0, refreshes);
}

void test_settings_navigation() {
  tap(LV_SYMBOL_SETTINGS);
  TEST_ASSERT_TRUE(ui::interacting());
  assertShown("Settings");
  tap(LV_SYMBOL_LEFT);
  TEST_ASSERT_FALSE(ui::interacting());
  tap(LV_SYMBOL_LOOP);
  TEST_ASSERT_EQUAL(1, rotates);
}

void test_wifi_open_network_connects_directly() {
  ui::showWifiSetup();
  TEST_ASSERT_EQUAL(1, scans);
  ui::showScanResults({{"Cafe", -50, true}, {"Home", -60, false}}, {});
  run(50);
  tap("Cafe");
  TEST_ASSERT_EQUAL(1, connects.size());
  TEST_ASSERT_EQUAL_STRING("Cafe|", connects[0].c_str());
  ui::showConnectResult(true, "Connected to Cafe. Saved.");
  run(50);
  tap("OK");
  TEST_ASSERT_FALSE(ui::interacting());
}

void test_wifi_protected_network_asks_for_password() {
  ui::showWifiSetup();
  ui::showScanResults({{"Home", -60, false}}, {});
  run(50);
  tap("Home");
  assertShown("Password: Home");
  TEST_ASSERT_EQUAL(0, connects.size());
}

void test_calibration_reports_result() {
  ui::showCalibration();
  TEST_ASSERT_TRUE(ui::calibrating());
  ui::calibrationTouch(720, 554);
  ui::calibrationTouch(725, 550);  // same spot again: must not count as tap 2
  assertShown("matched tap 1");
  TEST_ASSERT_TRUE(ui::calibrating());
}

void test_format_tap_never_erases() {
  openFormatModal();
  for (int i = 0; i < 5; ++i) tap("Hold to erase");
  run(3500);
  TEST_ASSERT_EQUAL(0, formats);
  TEST_ASSERT_TRUE(ui::sdModalOpen());
  tap("Cancel");
  TEST_ASSERT_FALSE(ui::sdModalOpen());
  TEST_ASSERT_EQUAL(0, formats);
}

void test_format_interrupted_hold_never_erases() {
  openFormatModal();
  press("Hold to erase");
  run(2500);
  release();
  press("Hold to erase");
  run(2500);
  release();
  TEST_ASSERT_EQUAL(0, formats);
}

void test_format_full_hold_erases_once() {
  openFormatModal();
  press("Hold to erase");
  run(3500);
  release();
  TEST_ASSERT_EQUAL(1, formats);
  TEST_ASSERT_FALSE(ui::sdModalOpen());
}

void test_format_modal_times_out() {
  openFormatModal();
  run(31000);
  TEST_ASSERT_FALSE(ui::sdModalOpen());
  TEST_ASSERT_EQUAL(0, formats);
}

void test_format_blocked_without_card() {
  ui::Model m = okModel();
  m.sd = sdm::SdStatus{};
  ui::update(m);
  ui::showSdCard();
  run(50);
  assertShown("No SD card detected");
  tap("Format SD card");
  TEST_ASSERT_FALSE(ui::sdModalOpen());
}

void test_station_detail_opens_in_every_layout() {
  const int sizes[][3] = {{320, 240, 1}, {240, 320, 0}, {480, 320, 1}, {320, 480, 0}, {480, 480, 0}};
  for (const auto& s : sizes) {
    show(s[0], s[1], s[2]);
    tap("WA0RC-B");
    TEST_ASSERT_TRUE(ui::interacting());
    for (const char* t : {"ON AIR", "Last key-up 27 h ago", "Internet gateway", "Online", "2 h ago",
                          "Updated 40 s ago", "dstar.wa0rc.org"})
      assertShown(t);
    assertNotShown("KD0JWD");
    tap(LV_SYMBOL_LEFT);
    TEST_ASSERT_FALSE(ui::interacting());
  }
}

void test_station_row_is_one_button() {
  tap("DEGRADED");  // the badge
  assertShown("Slot 1 down");
  assertNotShown("WA0RC-B");
  tap(LV_SYMBOL_LEFT);
  tap("No beacon");  // the detail line
  assertShown("KD0JWD-5");
  assertNotShown("WA0RC-B");
}

void test_station_detail_follows_new_data() {
  tap("WA0RC-B");
  ui::Model m = okModel();
  m.stations[0].state = sdm::StationState::Unknown;
  m.stations[0].rawState = "unknown";
  m.stations[0].detail = "Status unavailable";
  m.stations[0].reason = "upstream";
  m.stations[0].info.clear();
  ui::update(m);
  run(50);
  assertShown("Reason: upstream");
  assertNotShown("ON AIR");
  assertNotShown("Internet gateway");
}

void test_station_detail_stale_shows_no_data() {
  tap("WA0RC-B");
  ui::Model m = okModel();
  m.stale = true;
  m.lastOkAgeSec = 720;
  ui::update(m);
  run(50);
  assertShown("NO DATA");
  assertShown("12 min ago");
  for (const char* t : {"ON AIR", "Last key-up", "Online"}) assertNotShown(t);
}

void test_station_not_openable_while_stale() {
  ui::Model m = okModel();
  lv_obj_t* row = find("WA0RC-B");
  m.stale = true;
  ui::update(m);
  run(50);
  lv_area_t a;
  lv_obj_get_coords(row, &a);
  finger = {(a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2};
  fingerDown = true;
  run(80);
  release();
  TEST_ASSERT_FALSE(ui::interacting());
}

void test_station_leaving_feed_closes_detail() {
  tap("WA0RC-B");
  ui::Model m = okModel();
  m.stations.erase(m.stations.begin());
  ui::update(m);
  run(50);
  TEST_ASSERT_FALSE(ui::interacting());
  assertShown("KD0JWD-5");
}

// Heap is tight on the ESP32: opening and closing must not leak.
void test_station_detail_is_freed() {
  auto screens = [] { return disp->screen_cnt; };
  tap("WA0RC-B");
  tap(LV_SYMBOL_LEFT);
  const uint32_t before = screens();
  for (int i = 0; i < 20; ++i) {
    tap("WA0RC-B");
    TEST_ASSERT_EQUAL(before + 1, screens());
    tap(LV_SYMBOL_LEFT);
    TEST_ASSERT_EQUAL(before, screens());
  }
  tap("WA0RC-B");
  show(320, 240, 1);  // rotation while open
  TEST_ASSERT_EQUAL(before, screens());
}

// Screensavers: none counts as a setup screen, the bouncing one keeps the
// station states visible, and every one is freed when it closes.
void test_saver_shows_states_and_closes() {
  auto screens = [] { return disp->screen_cnt; };
  const uint32_t before = screens();
  ui::showSaver(ui::Saver::Bounce);
  run(500);
  TEST_ASSERT_TRUE(ui::saverActive());
  TEST_ASSERT_FALSE(ui::interacting());
  for (const char* t : {"WA0RC-B", "KD0JWD-5", "ON AIR", "DEGRADED", "OFF AIR"}) assertShown(t);
  assertNotShown("Refresh");  // the station screen is gone
  ui::Model stale = okModel();
  stale.stale = true;
  ui::update(stale);
  run(50);
  assertShown("NO DATA");
  assertNotShown("ON AIR");
  ui::closeSaver();
  run(50);
  TEST_ASSERT_FALSE(ui::saverActive());
  TEST_ASSERT_FALSE(ui::interacting());
  assertShown("Refresh");
  TEST_ASSERT_EQUAL(before, screens());
  ui::closeSaver();  // nothing open: no-op
  TEST_ASSERT_FALSE(ui::interacting());
}

void test_saver_every_kind_runs_in_every_layout_and_is_freed() {
  auto screens = [] { return disp->screen_cnt; };
  const int sizes[][3] = {{320, 240, 1}, {240, 320, 0}, {480, 320, 1}, {320, 480, 0}, {480, 480, 0}};
  for (const auto& sz : sizes) {
    show(sz[0], sz[1], sz[2]);
    const uint32_t before = screens();
    for (ui::Saver k : {ui::Saver::Bounce, ui::Saver::Stars, ui::Saver::Mystify, ui::Saver::PanelRefresh}) {
      ui::showSaver(k);
      run(9000);  // bounces off edges, respawns stars, steps the refresh colours
      TEST_ASSERT_TRUE(ui::saverActive());
      TEST_ASSERT_EQUAL(before + 1, screens());
      ui::showSaver(k);  // a second one replaces the first
      run(50);
      TEST_ASSERT_EQUAL(before + 1, screens());
    }
    ui::showSettings();  // any other screen ends the saver
    run(50);
    TEST_ASSERT_FALSE(ui::saverActive());
    TEST_ASSERT_EQUAL(before, screens());
    ui::showSaver(ui::Saver::Stars);
    show(sz[0], sz[1], sz[2]);  // rotation while open
    TEST_ASSERT_EQUAL(before, screens());
  }
}

// Local and UTC time in the top bar; the network name only when it's in trouble.
void test_top_bar_clocks_and_wifi_trouble() {
  ui::Model m = okModel();
  m.clock = "14:32";
  m.clockUtc = "20:32";
  ui::update(m);
  run(50);
  assertShown("14:32");
  assertShown("20:32Z");
  assertNotShown("Guest");  // under Settings instead
  m.wifi = ui::WifiState::Disconnected;
  ui::update(m);
  run(50);
  assertShown("Wi-Fi lost");
  m.clock.clear();
  m.clockUtc.clear();
  ui::update(m);
  run(50);
  assertNotShown("Z");
  show(240, 320, 0);  // portrait: both clocks still fit
  ui::update(okModel());
  m = okModel();
  m.clock = "14:32";
  m.clockUtc = "20:32";
  ui::update(m);
  run(50);
  assertShown("20:32Z");
  ui::showSettings();
  run(50);
  assertShown("Guest");
}

// How long each station has been in its state, and 24 h of history.
void test_state_age_and_history() {
  ui::Model m = okModel();
  for (const char* t : {"h+", "24 h ago"}) assertNotShown(t);  // no clock, no history: nothing invented
  const int64_t now = m.nowEpoch;
  for (auto& st : m.stations) st.history.assign(sdm::kHistorySlots, sdm::historySlot(sdm::StationState::OnAir));
  m.stations[0].since = now - 3 * 3600;  // unchanged since the monitor started
  m.stations[0].sinceClock = "11:32";
  m.stations[1].since = now - 125 * 60;  // changed 2 h ago
  m.stations[1].sinceExact = true;
  m.stations[1].sinceClock = "12:27";
  ui::update(m);
  run(50);
  assertNotShown("for 3 h");  // only the monitor's uptime: not shown on the row
  assertShown("for 2 h");
  tap("KD0JWD-5");  // no `since`: no age, still a strip
  assertShown("Last 24 hours");
  assertShown("24 h ago");
  tap(LV_SYMBOL_LEFT);
  tap("KD0JWD");
  assertShown("DEGRADED since 12:27 (2 h)");
  assertShown("now");
  tap(LV_SYMBOL_LEFT);
  tap("WA0RC-B");
  assertShown("for at least 3 h");
  // Stale data: the history goes with the state.
  m.stale = true;
  ui::update(m);
  run(50);
  assertNotShown("24 h ago");
  assertNotShown("at least");
  tap(LV_SYMBOL_LEFT);
  // The screensaver block shows both clocks.
  m = okModel();
  m.clock = "14:32";
  m.clockUtc = "20:32";
  ui::update(m);
  ui::showSaver(ui::Saver::Bounce);
  run(50);
  assertShown("14:32  20:32Z");
  ui::closeSaver();
}

void test_preview_screensaver_from_settings() {
  ui::update(okModel());
  ui::showSettings();
  run(50);
  tap("Preview screensaver");
  run(50);
  TEST_ASSERT_TRUE(ui::saverActive());
  ui::closeSaver();
  run(50);
  TEST_ASSERT_FALSE(ui::saverActive());
}

void test_display_and_timing_saves_on_leaving() {
  ui::update(okModel());  // brightness 200 = 78%
  ui::showSettings();
  run(50);
  tap("Display & timing");
  run(50);
  assertShown("Brightness");
  assertShown("78%");
  assertShown("No data after");
  tap(LV_SYMBOL_PLUS);  // the first row's: brightness
  run(50);
  assertShown("80%");
  TEST_ASSERT_EQUAL(1, previews.size());
  TEST_ASSERT_EQUAL(204, previews.back());
  TEST_ASSERT_EQUAL(0, tunes.size());  // nothing saved until leaving
  tap(LV_SYMBOL_LEFT);
  run(50);
  TEST_ASSERT_EQUAL(1, tunes.size());
  TEST_ASSERT_EQUAL(204, tunes.back().brightness);
  assertShown("Display & timing");  // back on Settings
  // Opened and closed without a change: nothing saved.
  tap("Display & timing");
  run(50);
  tap(LV_SYMBOL_LEFT);
  run(50);
  TEST_ASSERT_EQUAL(1, tunes.size());
  // Every layout builds it, and it is freed on leaving.
  for (auto [w, h] : {std::pair{240, 320}, std::pair{480, 320}, std::pair{480, 480}}) {
    show(w, h, 1);
    ui::showTuning();
    run(50);
    assertShown("Dark refresh");
    ui::showMain();
    run(50);
  }
  show(320, 240, 1);
}

int main() {
  lv_init();
  lv_tick_set_cb([]() -> uint32_t { return nowMs; });
  disp = lv_display_create(320, 240);
  static std::vector<uint8_t> buf(480 * 40 * 2);
  lv_display_set_buffers(disp, buf.data(), nullptr, buf.size(), LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, flush);
  lv_indev_t* touch = lv_indev_create();
  lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(touch, readTouch);

  ui::Callbacks cb;
  cb.refreshNow = [] { ++refreshes; };
  cb.rotate = [] { ++rotates; };
  cb.wifiScan = [] { ++scans; };
  cb.wifiConnect = [](const std::string& s, const std::string& p) { connects.push_back(s + "|" + p); };
  cb.wifiForget = [](const std::string& s) { forgets.push_back(s); };
  cb.sdRefresh = [] { ++sdReads; };
  cb.sdFormat = [] { ++formats; };
  cb.brightnessPreview = [](int v) { previews.push_back(v); };
  cb.tuned = [](const sdm::Tuning& t) { tunes.push_back(t); };
  ui::init(320, 240, 240, 320, 1, cb);

  UNITY_BEGIN();
  RUN_TEST(test_main_shows_every_station);
  RUN_TEST(test_stale_data_hides_station_states);
  RUN_TEST(test_failed_fetch_shows_error);
  RUN_TEST(test_refresh_works_in_every_layout);
  RUN_TEST(test_refresh_disabled_while_fetching);
  RUN_TEST(test_settings_navigation);
  RUN_TEST(test_wifi_open_network_connects_directly);
  RUN_TEST(test_wifi_protected_network_asks_for_password);
  RUN_TEST(test_calibration_reports_result);
  RUN_TEST(test_format_tap_never_erases);
  RUN_TEST(test_format_interrupted_hold_never_erases);
  RUN_TEST(test_format_full_hold_erases_once);
  RUN_TEST(test_format_modal_times_out);
  RUN_TEST(test_format_blocked_without_card);
  RUN_TEST(test_station_detail_opens_in_every_layout);
  RUN_TEST(test_station_row_is_one_button);
  RUN_TEST(test_station_detail_follows_new_data);
  RUN_TEST(test_station_detail_stale_shows_no_data);
  RUN_TEST(test_station_not_openable_while_stale);
  RUN_TEST(test_station_leaving_feed_closes_detail);
  RUN_TEST(test_station_detail_is_freed);
  RUN_TEST(test_saver_shows_states_and_closes);
  RUN_TEST(test_saver_every_kind_runs_in_every_layout_and_is_freed);
  RUN_TEST(test_top_bar_clocks_and_wifi_trouble);
  RUN_TEST(test_state_age_and_history);
  RUN_TEST(test_preview_screensaver_from_settings);
  RUN_TEST(test_display_and_timing_saves_on_leaving);
  return UNITY_END();
}
