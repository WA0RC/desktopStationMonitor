#include <unity.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#include "confirm_gate.h"
#include "config.h"
#include "sd_status.h"
#include "ca_bundle.h"
#include "cert_bundle.h"
#include "feed.h"
#include "history.h"
#include "idle_timer.h"
#include "poller.h"
#include "schedule.h"
#include "screen_care.h"
#include "station_state.h"
#include "tuning.h"
#include "status.h"
#include "tap_filter.h"
#include "touch_cal.h"

using namespace sdm;

void setUp() {}
void tearDown() {}

// ---- feed ------------------------------------------------------------------

static const char* kLive =
    "{\"generated_at\":\"2026-12-20T03:39:52.185Z\",\"stations\":{"
    "\"WA0RC-B\":{\"state\":\"on_air\",\"detail\":\"Last key-up 27 h ago\",\"dashboard\":\"https://dstar.wa0rc.org/\"},"
    "\"KD0JWD-5\":{\"state\":\"on_air\",\"detail\":\"Listening\",\"dashboard\":\"https://igate.wa0rc.org/\"},"
    "\"KD0JWD\":{\"state\":\"on_air\",\"detail\":\"Both slots linked\",\"dashboard\":\"https://dmr.wa0rc.org/\"}}}";

void test_feed_live_sample() {
  Feed f;
  std::string err;
  TEST_ASSERT_TRUE(parseFeed(kLive, strlen(kLive), f, err));
  TEST_ASSERT_EQUAL(3, f.stations.size());
  TEST_ASSERT_EQUAL_STRING("WA0RC-B", f.stations[0].call.c_str());
  TEST_ASSERT_EQUAL_STRING("KD0JWD-5", f.stations[1].call.c_str());
  TEST_ASSERT_EQUAL(static_cast<int>(StationState::OnAir), static_cast<int>(f.stations[0].state));
  TEST_ASSERT_EQUAL_STRING("Last key-up 27 h ago", f.stations[0].detail.c_str());
  TEST_ASSERT_EQUAL_INT64(1797737992, f.generatedAt);  // 2026-12-20T03:39:52Z
}

void test_feed_station_details() {
  const char* j =
      "{\"stations\":{\"A\":{\"state\":\"on_air\",\"dashboard\":\"https://a.example/\",\"info\":["
      "{\"label\":\"Gateway\",\"value\":\"Online\"},{\"label\":\"Last key-up\",\"at\":\"2026-12-20T03:39:52Z\"}]},"
      "\"B\":{\"state\":\"unknown\",\"reason\":\"upstream\",\"dashboard\":\"javascript:alert(1)\"}}}";
  Feed f;
  std::string err;
  TEST_ASSERT_TRUE(parseFeed(j, strlen(j), f, err));
  TEST_ASSERT_EQUAL_STRING("https://a.example/", f.stations[0].dashboard.c_str());
  TEST_ASSERT_EQUAL(2, f.stations[0].info.size());
  TEST_ASSERT_EQUAL_STRING("Online", f.stations[0].info[0].value.c_str());
  TEST_ASSERT_EQUAL_INT64(-1, f.stations[0].info[0].at);
  TEST_ASSERT_EQUAL_INT64(1797737992, f.stations[0].info[1].at);
  TEST_ASSERT_EQUAL_STRING("upstream", f.stations[1].reason.c_str());
  TEST_ASSERT_EQUAL_STRING("", f.stations[1].dashboard.c_str());  // http(s) only
  TEST_ASSERT_EQUAL(0, f.stations[1].info.size());
}

// Bad "info" must never cost us the station's state.
void test_feed_malformed_info_is_skipped() {
  Feed f;
  std::string err;
  for (const char* info : {"5", "\"x\"", "{\"label\":\"L\",\"value\":\"V\"}", "null", "[]",
                           "[1,null,\"x\",[],{},{\"label\":\"no value\"},{\"value\":\"no label\"},"
                           "{\"label\":\"L\",\"at\":\"yesterday\"},{\"label\":5,\"value\":6}]"}) {
    const std::string j = std::string("{\"stations\":{\"A\":{\"state\":\"off_air\",\"info\":") + info + "}}}";
    TEST_ASSERT_TRUE_MESSAGE(parseFeed(j.data(), j.size(), f, err), info);
    TEST_ASSERT_EQUAL(static_cast<int>(StationState::OffAir), static_cast<int>(f.stations[0].state));
    TEST_ASSERT_EQUAL_MESSAGE(0, f.stations[0].info.size(), info);
  }
}

void test_feed_info_limits() {
  std::string j = "{\"stations\":{\"A\":{\"state\":\"on_air\",\"info\":[";
  // 63 bytes, then a 2-byte character across the 64-byte limit.
  const std::string longValue = std::string(63, 'v') + "\xC3\xA9" + "tail";
  for (int i = 0; i < 20; ++i)
    j += std::string(i ? "," : "") + "{\"label\":\"" + std::string(100, 'l') + "\",\"value\":\"" + longValue + "\"}";
  j += "]}}}";
  Feed f;
  std::string err;
  TEST_ASSERT_TRUE(parseFeed(j.data(), j.size(), f, err));
  TEST_ASSERT_EQUAL(kMaxInfo, f.stations[0].info.size());
  TEST_ASSERT_EQUAL(kMaxInfoLabel, f.stations[0].info[0].label.size());
  TEST_ASSERT_EQUAL(63, f.stations[0].info[0].value.size());
}

// A malformed list makes ESP-IDF trust every public CA instead, silently.
void test_builtin_ca_bundle_is_valid() {
  CertRoots roots;
  TEST_ASSERT_TRUE(parseCertBundle(kCaBundle, sizeof kCaBundle, roots));
  TEST_ASSERT_EQUAL(11, roots.size());
  for (const char* name : {"GTS Root R4", "ISRG Root X1", "SSL.com TLS ECC Root CA 2022", "USERTrust ECC"}) {
    bool found = false;
    for (const auto& r : roots) found |= r.first.find(name) != std::string::npos;
    TEST_ASSERT_TRUE_MESSAGE(found, name);
  }
  // Same bytes back: sorted, no gaps, and our writer agrees with the generator.
  const std::string again = buildCertBundle(roots);
  TEST_ASSERT_EQUAL(sizeof kCaBundle, again.size());
  TEST_ASSERT_EQUAL_MEMORY(kCaBundle, again.data(), again.size());
}

void test_ca_bundle_layout_and_damage() {
  const std::string b = buildCertBundle({{"b", "KEY2"}, {"a", "K1"}});
  const uint8_t want[] = {8, 0, 0, 0, 15, 0, 0, 0, 1, 0, 2, 0, 'a', 'K', '1', 1, 0, 4, 0, 'b', 'K', 'E', 'Y', '2'};
  TEST_ASSERT_EQUAL(sizeof want, b.size());
  TEST_ASSERT_EQUAL_MEMORY(want, b.data(), sizeof want);
  CertRoots out;
  for (size_t n = 0; n < sizeof want; ++n) TEST_ASSERT_FALSE(parseCertBundle(want, n, out));
  const uint8_t oldFormat[] = {0, 1, 0, 1, 0, 2, 'a', 'K', '1'};  // ESP-IDF before 5.4
  TEST_ASSERT_FALSE(parseCertBundle(oldFormat, sizeof oldFormat, out));
}

void test_certificate_dates() {
  const int64_t from = epochFromUtc(2026, 11, 1, 0, 0, 0), to = epochFromUtc(2027, 1, 30, 23, 59, 59);
  TEST_ASSERT_EQUAL_INT64(parseIso8601("2027-01-30T23:59:59Z"), to);
  TEST_ASSERT_NULL(certDateError(from, to, from));
  TEST_ASSERT_NULL(certDateError(from, to, to));
  TEST_ASSERT_EQUAL_STRING("certificate expired", certDateError(from, to, to + 1));
  TEST_ASSERT_NOT_NULL(certDateError(from, to, from - 1));
  TEST_ASSERT_NULL(certDateError(from, to, 12));  // clock not set
  // Past 2038: must not wrap.
  TEST_ASSERT_NULL(certDateError(from, epochFromUtc(2049, 12, 31, 0, 0, 0), epochFromUtc(2045, 1, 1, 0, 0, 0)));
}

void test_feed_states_and_unknown() {
  const char* j =
      "{\"stations\":{\"A\":{\"state\":\"degraded\"},\"B\":{\"state\":\"off_air\"},"
      "\"C\":{\"state\":\"maintenance\"},\"D\":{\"state\":\"exploded\",\"detail\":\"?\"},\"E\":{}}}";
  Feed f;
  std::string err;
  TEST_ASSERT_TRUE(parseFeed(j, strlen(j), f, err));
  TEST_ASSERT_EQUAL(5, f.stations.size());
  TEST_ASSERT_EQUAL(static_cast<int>(StationState::Degraded), static_cast<int>(f.stations[0].state));
  TEST_ASSERT_EQUAL(static_cast<int>(StationState::OffAir), static_cast<int>(f.stations[1].state));
  TEST_ASSERT_EQUAL(static_cast<int>(StationState::Maintenance), static_cast<int>(f.stations[2].state));
  TEST_ASSERT_EQUAL(static_cast<int>(StationState::Unknown), static_cast<int>(f.stations[3].state));
  TEST_ASSERT_EQUAL_STRING("exploded", f.stations[3].rawState.c_str());
  TEST_ASSERT_EQUAL(static_cast<int>(StationState::Unknown), static_cast<int>(f.stations[4].state));
  TEST_ASSERT_EQUAL_INT64(-1, f.generatedAt);
}

void test_feed_rejects_bad_documents() {
  Feed f;
  std::string err;
  const char* bad[] = {"", "not json", "{}", "{\"stations\":[]}", "{\"stations\":{}}",
                       "<html>captive portal</html>"};
  for (const char* b : bad) {
    TEST_ASSERT_FALSE_MESSAGE(parseFeed(b, strlen(b), f, err), b);
    TEST_ASSERT_FALSE(err.empty());
  }
}

void test_iso8601() {
  TEST_ASSERT_EQUAL_INT64(0, parseIso8601("1970-01-01T00:00:00Z"));
  TEST_ASSERT_EQUAL_INT64(951782400, parseIso8601("2000-02-29T00:00:00Z"));
  TEST_ASSERT_EQUAL_INT64(1797737992, parseIso8601("2026-12-20T03:39:52.185Z"));
  TEST_ASSERT_EQUAL_INT64(1797737992, parseIso8601("2026-12-19T21:39:52-06:00"));
  TEST_ASSERT_EQUAL_INT64(1797737992, parseIso8601("2026-12-20T03:39:52+0000"));
  TEST_ASSERT_EQUAL_INT64(-1, parseIso8601("2026-12-20T03:39:52"));  // no zone
  TEST_ASSERT_EQUAL_INT64(-1, parseIso8601("2026-13-20T03:39:52Z"));
  TEST_ASSERT_EQUAL_INT64(-1, parseIso8601("garbage"));
  TEST_ASSERT_EQUAL_INT64(-1, parseIso8601(nullptr));
}

void test_http_date() {
  TEST_ASSERT_EQUAL_INT64(1797737992, parseHttpDate("Sun, 20 Dec 2026 03:39:52 GMT"));
  TEST_ASSERT_EQUAL_INT64(-1, parseHttpDate("Sun, 20 Dec 2026 03:39:52 CST"));
  TEST_ASSERT_EQUAL_INT64(-1, parseHttpDate("Sun, 20 Foo 2026 03:39:52 GMT"));
  TEST_ASSERT_EQUAL_INT64(-1, parseHttpDate(""));
  TEST_ASSERT_EQUAL_INT64(-1, parseHttpDate(nullptr));
}

void test_station_names_order_and_labels() {
  Feed f;
  std::string err;
  TEST_ASSERT_TRUE(parseFeed(kLive, strlen(kLive), f, err));
  Config c;  // default names: WA0RC-B, KD0JWD, KD0JWD-5
  applyStationNames(f, c.stations);
  TEST_ASSERT_EQUAL_STRING("WA0RC-B", f.stations[0].call.c_str());
  TEST_ASSERT_EQUAL_STRING("D-STAR", f.stations[0].label.c_str());
  TEST_ASSERT_EQUAL_STRING("KD0JWD", f.stations[1].call.c_str());
  TEST_ASSERT_EQUAL_STRING("DMR", f.stations[1].label.c_str());
  TEST_ASSERT_EQUAL_STRING("KD0JWD-5", f.stations[2].call.c_str());
  // A station not in config goes last, unlabelled.
  const char* j = "{\"stations\":{\"NEW-1\":{\"state\":\"on_air\"},\"KD0JWD\":{\"state\":\"off_air\"}}}";
  TEST_ASSERT_TRUE(parseFeed(j, strlen(j), f, err));
  applyStationNames(f, c.stations);
  TEST_ASSERT_EQUAL_STRING("KD0JWD", f.stations[0].call.c_str());
  TEST_ASSERT_EQUAL_STRING("NEW-1", f.stations[1].call.c_str());
  TEST_ASSERT_EQUAL_STRING("", f.stations[1].label.c_str());
}

void test_state_labels_colors() {
  TEST_ASSERT_EQUAL_STRING("ON AIR", stateLabel(StationState::OnAir));
  TEST_ASSERT_EQUAL_STRING("OFF AIR", stateLabel(StationState::OffAir));
  TEST_ASSERT_NOT_EQUAL(stateColor(StationState::OnAir), stateColor(StationState::OffAir));
  TEST_ASSERT_NOT_EQUAL(stateColor(StationState::Unknown), stateColor(StationState::Maintenance));
}

// ---- schedule ----------------------------------------------------------------

void test_schedule_weekdays() {
  Schedule s;  // Mon-Fri 07:00-18:00
  TEST_ASSERT_FALSE(s.isOn(1, 6 * 60 + 59));
  TEST_ASSERT_TRUE(s.isOn(1, 7 * 60));
  TEST_ASSERT_TRUE(s.isOn(5, 17 * 60 + 59));
  TEST_ASSERT_FALSE(s.isOn(5, 18 * 60));
  TEST_ASSERT_FALSE(s.isOn(0, 12 * 60));  // Sunday
  TEST_ASSERT_FALSE(s.isOn(6, 12 * 60));  // Saturday
  s.enabled = false;
  TEST_ASSERT_TRUE(s.isOn(0, 3 * 60));  // disabled = always on
}

void test_schedule_overnight() {
  Schedule s;
  s.onMinute = 22 * 60;
  s.offMinute = 6 * 60;
  s.days = 1 << 5;  // Friday nights only
  TEST_ASSERT_TRUE(s.isOn(5, 23 * 60));
  TEST_ASSERT_TRUE(s.isOn(6, 5 * 60));   // Saturday early = Friday's window
  TEST_ASSERT_FALSE(s.isOn(6, 23 * 60)); // Saturday night not selected
  TEST_ASSERT_FALSE(s.isOn(5, 5 * 60));  // Friday early = Thursday's window
}

void test_hhmm_weekday() {
  TEST_ASSERT_EQUAL(450, parseHhMm("07:30"));
  TEST_ASSERT_EQUAL(0, parseHhMm("0:00"));
  TEST_ASSERT_EQUAL(-1, parseHhMm("24:00"));
  TEST_ASSERT_EQUAL(-1, parseHhMm("7"));
  TEST_ASSERT_EQUAL(-1, parseHhMm("07:30x"));
  TEST_ASSERT_EQUAL_STRING("18:05", formatHhMm(18 * 60 + 5).c_str());
  TEST_ASSERT_EQUAL(1, parseWeekday("Mon"));
  TEST_ASSERT_EQUAL(0, parseWeekday("sunday"));
  TEST_ASSERT_EQUAL(-1, parseWeekday("mo"));
}

void test_local_time_dst() {
  setenv("TZ", "CST6CDT,M3.2.0,M11.1.0", 1);
  tzset();
  int wday, minute;
  // 2027-03-15 (Mon) 12:00 UTC = 07:00 CDT (DST started 2027-03-14).
  TEST_ASSERT_TRUE(localWdayMinute(parseIso8601("2027-03-15T12:00:00Z"), wday, minute));
  TEST_ASSERT_EQUAL(1, wday);
  TEST_ASSERT_EQUAL(7 * 60, minute);
  // 2026-12-21 (Mon) 13:00 UTC = 07:00 CST.
  TEST_ASSERT_TRUE(localWdayMinute(parseIso8601("2026-12-21T13:00:00Z"), wday, minute));
  TEST_ASSERT_EQUAL(1, wday);
  TEST_ASSERT_EQUAL(7 * 60, minute);
  // Friday 2026-12-25 23:59 UTC = 17:59 CST, still on; 00:00 UTC Sat = 18:00 Fri, off.
  Schedule s;
  TEST_ASSERT_TRUE(localWdayMinute(parseIso8601("2026-12-25T23:59:00Z"), wday, minute));
  TEST_ASSERT_TRUE(s.isOn(wday, minute));
  TEST_ASSERT_TRUE(localWdayMinute(parseIso8601("2026-12-26T00:00:00Z"), wday, minute));
  TEST_ASSERT_EQUAL(5, wday);
  TEST_ASSERT_FALSE(s.isOn(wday, minute));
}

// ---- poller ------------------------------------------------------------------

void test_poller_interval_and_backoff() {
  Poller p(60000);
  TEST_ASSERT_TRUE(p.due(0));  // first fetch at once
  p.started(0);
  TEST_ASSERT_FALSE(p.due(10));
  p.succeeded(1000);
  TEST_ASSERT_FALSE(p.due(60999));
  TEST_ASSERT_TRUE(p.due(61000));
  TEST_ASSERT_EQUAL_UINT32(30000, p.msUntilNext(31000));
  p.started(61000);
  p.failed(62000);
  TEST_ASSERT_EQUAL_UINT32(15000, p.msUntilNext(62000));
  p.started(77000);
  p.failed(77000);
  TEST_ASSERT_EQUAL_UINT32(30000, p.msUntilNext(77000));
  p.started(0); p.failed(0);
  TEST_ASSERT_EQUAL_UINT32(60000, p.currentDelay());  // capped at the interval
  p.started(0); p.failed(0);
  TEST_ASSERT_EQUAL_UINT32(60000, p.currentDelay());
  p.started(0);
  p.succeeded(0);
  TEST_ASSERT_EQUAL(0, p.failures());
}

void test_poller_backoff_cap_long_interval() {
  Poller p(3600000);
  for (int i = 0; i < 10; ++i) { p.started(0); p.failed(0); }
  TEST_ASSERT_EQUAL_UINT32(Poller::kBackoffMaxMs, p.currentDelay());
}

void test_poller_manual_rate_limit() {
  Poller p(60000);
  p.started(0);
  TEST_ASSERT_FALSE(p.requestManual(100));  // busy
  p.succeeded(1000);
  TEST_ASSERT_TRUE(p.requestManual(2000));
  TEST_ASSERT_TRUE(p.due(2000));
  p.started(2000);
  p.succeeded(2500);
  TEST_ASSERT_FALSE(p.requestManual(6999));  // < 5 s since last manual
  TEST_ASSERT_TRUE(p.requestManual(7000));
}

void test_poller_millis_wrap() {
  Poller p(60000);
  const uint32_t t0 = 0xFFFFF000u;
  p.started(t0);
  p.succeeded(t0);
  TEST_ASSERT_FALSE(p.due(t0 + 59999u));
  TEST_ASSERT_TRUE(p.due(t0 + 60000u));  // wraps past zero
}

// ---- status helpers ----------------------------------------------------------

void test_format_and_bars() {
  TEST_ASSERT_EQUAL_STRING("40 s", formatAge(40).c_str());
  TEST_ASSERT_EQUAL_STRING("4 min", formatAge(250).c_str());
  TEST_ASSERT_EQUAL_STRING("3 h", formatAge(3 * 3600 + 5).c_str());
  TEST_ASSERT_EQUAL_STRING("2 d", formatAge(2 * 86400).c_str());
  TEST_ASSERT_EQUAL_STRING("45 s", formatCountdown(45).c_str());
  TEST_ASSERT_EQUAL_STRING("1:05", formatCountdown(65).c_str());
  TEST_ASSERT_EQUAL(4, rssiBars(-50));
  TEST_ASSERT_EQUAL(2, rssiBars(-75));
  TEST_ASSERT_EQUAL(0, rssiBars(-95));
  TEST_ASSERT_EQUAL(0, rssiBars(0));
}

void test_stale() {
  TEST_ASSERT_TRUE(isStale(false, 0, true, 1000, 1000, 600));
  TEST_ASSERT_FALSE(isStale(true, 30, true, 2000, 1900, 600));
  TEST_ASSERT_TRUE(isStale(true, 601, true, 2000, 1900, 600));   // fetches failing
  TEST_ASSERT_TRUE(isStale(true, 30, true, 5000, 1000, 600));    // feed frozen
  TEST_ASSERT_FALSE(isStale(true, 30, false, 5000, 1000, 600));  // no clock: trust fetch age
  TEST_ASSERT_FALSE(isStale(true, 30, true, 5000, -1, 600));     // no generated_at
}

// ---- touch calibration / rotation ---------------------------------------------

void test_touch_fit_roundtrip() {
  // Fake controller: raw x runs along native y (swapped), raw y inverted.
  auto rawOf = [](float nx, float ny) { return Pt{200 + ny * 11.0f, 3900 - nx * 15.0f}; };
  const Pt native[3] = {{24, 32}, {216, 32}, {24, 288}};
  Pt raw[3];
  for (int i = 0; i < 3; ++i) raw[i] = rawOf(native[i].x, native[i].y);
  TouchCal cal = fitTouchCal(raw, native);
  TEST_ASSERT_TRUE(cal.valid);
  float nx, ny;
  Pt r = rawOf(120, 160);
  TEST_ASSERT_TRUE(applyTouchCal(cal, r.x, r.y, nx, ny));
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 120, nx);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 160, ny);
}

void test_touch_fit_rejects_collinear() {
  const Pt raw[3] = {{100, 100}, {200, 200}, {300, 300}};
  const Pt native[3] = {{0, 0}, {10, 10}, {20, 20}};
  TEST_ASSERT_FALSE(fitTouchCal(raw, native).valid);
  float x, y;
  TEST_ASSERT_FALSE(applyTouchCal(TouchCal{}, 1, 1, x, y));
}

void test_rotation_roundtrip() {
  for (int r = 0; r < 4; ++r) {
    int w, h;
    rotatedSize(r, 240, 320, w, h);
    TEST_ASSERT_EQUAL(r & 1 ? 320 : 240, w);
    float x, y, nx, ny;
    nativeToDisplay(r, 240, 320, 10, 20, x, y);
    TEST_ASSERT_TRUE(x >= 0 && x < w && y >= 0 && y < h);
    displayToNative(r, 240, 320, x, y, nx, ny);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 10, nx);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 20, ny);
  }
}

void test_rotation_matches_lovyangfx() {
  // Reference: LovyanGFX Panel_Device::convertRawXY (v1.3.1).
  auto lgfx = [](int r, int W, int H, int nx, int ny, int& x, int& y) {
    int w, h;
    rotatedSize(r, W, H, w, h);
    int tx = nx, ty = ny;
    const bool vflip = (1 << r) & 0b10010110;
    if (r & 1) { int t = tx; tx = ty; ty = t; }
    if (r & 2) tx = (w - 1) - tx;
    if (vflip) ty = (h - 1) - ty;
    x = tx; y = ty;
  };
  const int pts[3][2] = {{0, 0}, {239, 0}, {17, 301}};
  for (int r = 0; r < 4; ++r) {
    for (const auto& p : pts) {
      int ex, ey;
      lgfx(r, 240, 320, p[0], p[1], ex, ey);
      float x, y;
      nativeToDisplay(r, 240, 320, p[0], p[1], x, y);
      TEST_ASSERT_EQUAL_INT(ex, static_cast<int>(x));
      TEST_ASSERT_EQUAL_INT(ey, static_cast<int>(y));
    }
  }
}

void test_tap_filter_debounces_flicker() {
  TapFilter f;
  uint32_t t = 0;
  // One 300 ms press with two short dropouts: exactly one tap.
  int taps = 0;
  for (int i = 0; i < 10; ++i, t += 30) {
    const bool down = !(i == 3 || i == 6);
    taps += f.feed(down, 1000 + i, 2000, t);
  }
  for (int i = 0; i < 10; ++i, t += 30) taps += f.feed(false, 0, 0, t);
  TEST_ASSERT_EQUAL(1, taps);
  TEST_ASSERT_FLOAT_WITHIN(5, 1004, f.x());
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 2000, f.y());
}

void test_tap_filter_cooldown_and_noise() {
  TapFilter f;
  uint32_t t = 0;
  int taps = 0;
  taps += f.feed(true, 500, 500, t);  // single-sample blip: too short
  for (int i = 0; i < 8; ++i) taps += f.feed(false, 0, 0, t += 30);
  TEST_ASSERT_EQUAL(0, taps);
  for (int i = 0; i < 5; ++i) taps += f.feed(true, 600, 600, t += 30);
  for (int i = 0; i < 8; ++i) taps += f.feed(false, 0, 0, t += 30);
  TEST_ASSERT_EQUAL(1, taps);
  // A bounce right after the tap is ignored (cooldown).
  for (int i = 0; i < 3; ++i) taps += f.feed(true, 600, 600, t += 10);
  for (int i = 0; i < 8; ++i) taps += f.feed(false, 0, 0, t += 30);
  TEST_ASSERT_EQUAL(1, taps);
  // A real second tap later counts.
  t += 500;
  for (int i = 0; i < 5; ++i) taps += f.feed(true, 3000, 3000, t += 30);
  for (int i = 0; i < 8; ++i) taps += f.feed(false, 0, 0, t += 30);
  TEST_ASSERT_EQUAL(2, taps);
}

void test_confirm_gate_needs_full_hold() {
  ConfirmGate g;
  TEST_ASSERT_FALSE(g.takeConfirmed(0));  // closed: nothing fires
  g.open(1000);
  g.holdStart(1000);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.5f, g.progress(2500));
  TEST_ASSERT_FALSE(g.takeConfirmed(3999));
  g.holdEnd(3999);  // let go early: progress resets
  TEST_ASSERT_EQUAL_FLOAT(0, g.progress(4000));
  g.holdStart(4000);
  TEST_ASSERT_FALSE(g.takeConfirmed(6999));
  TEST_ASSERT_TRUE(g.takeConfirmed(7000));
  TEST_ASSERT_FALSE(g.isOpen());
  TEST_ASSERT_FALSE(g.takeConfirmed(8000));  // fires once
}

void test_confirm_gate_single_tap_never_confirms() {
  ConfirmGate g;
  g.open(0);
  for (uint32_t t = 0; t < 20000; t += 400) {  // rapid taps
    g.holdStart(t);
    g.holdEnd(t + 150);
    TEST_ASSERT_FALSE(g.takeConfirmed(t + 150));
  }
  TEST_ASSERT_TRUE(g.isOpen());
}

void test_confirm_gate_idle_timeout() {
  ConfirmGate g;
  g.open(0);
  TEST_ASSERT_FALSE(g.takeTimedOut(29999));
  g.activity(20000);
  TEST_ASSERT_FALSE(g.takeTimedOut(40000));
  g.holdStart(45000);  // holding: no timeout even past 30 s idle
  TEST_ASSERT_FALSE(g.takeTimedOut(80000));
  g.holdEnd(46000);
  TEST_ASSERT_FALSE(g.takeTimedOut(75999));
  TEST_ASSERT_TRUE(g.takeTimedOut(76000));
  TEST_ASSERT_FALSE(g.isOpen());
  g.open(0xFFFFF000u);  // millis wrap
  TEST_ASSERT_FALSE(g.takeTimedOut(0xFFFFF000u + 29999u));
  TEST_ASSERT_TRUE(g.takeTimedOut(0xFFFFF000u + 30000u));
}

void test_sd_status_helpers() {
  TEST_ASSERT_EQUAL_STRING("14.8 GB", formatBytes(15891365888ull).c_str());
  TEST_ASSERT_EQUAL_STRING("512 MB", formatBytes(512ull * 1024 * 1024).c_str());
  TEST_ASSERT_EQUAL_STRING("FAT16", formatTypeFor(2ull * 1024 * 1024 * 1024));
  TEST_ASSERT_EQUAL_STRING("FAT32", formatTypeFor(64ull * 1000 * 1000 * 1000));
  SdStatus s;
  TEST_ASSERT_FALSE(formatBlockedReason(s).empty());  // no card
  s.state = SdStatus::State::Unreadable;               // exFAT: allowed
  TEST_ASSERT_TRUE(formatBlockedReason(s).empty());
  s.state = SdStatus::State::Mounted;
  s.firmwarePending = true;
  TEST_ASSERT_FALSE(formatBlockedReason(s).empty());
}

// ---- config --------------------------------------------------------------------

void test_config_defaults_roundtrip() {
  Config c;
  std::vector<ConfigError> errs;
  std::string s = serializeConfig(c);
  Config d;
  d.pollSeconds = 999;
  TEST_ASSERT_TRUE(parseConfig(s.c_str(), s.size(), d, errs));
  TEST_ASSERT_EQUAL(0, errs.size());
  TEST_ASSERT_EQUAL(60, d.pollSeconds);
  TEST_ASSERT_EQUAL(0, d.rev);
  c.rev = 7;
  s = serializeConfig(c);
  TEST_ASSERT_TRUE(parseConfig(s.c_str(), s.size(), d, errs));
  TEST_ASSERT_EQUAL(7, d.rev);
  TEST_ASSERT_EQUAL(c.schedule.days, d.schedule.days);
  TEST_ASSERT_EQUAL(c.schedule.onMinute, d.schedule.onMinute);
  TEST_ASSERT_EQUAL(3, d.stations.size());
  TEST_ASSERT_FALSE(d.touch.valid);
}

void test_config_full_and_errors() {
  const char* j =
      "{\"wifi\":[{\"ssid\":\"Guest\",\"password\":\"\"},{\"ssid\":\"Home\",\"password\":\"hunter22hunter\"},"
      "{\"ssid\":\"\",\"password\":\"x\"},{\"ssid\":\"Short\",\"password\":\"abc\"}],"
      "\"poll_seconds\":5,\"stale_seconds\":900,\"feed_url\":\"http://insecure\","
      "\"schedule\":{\"days\":[\"mon\",\"wed\"],\"on\":\"06:30\",\"off\":\"25:00\"},"
      "\"display\":{\"rotation\":2,\"brightness\":0,\"invert\":true},"
      "\"touch\":{\"a\":0.1,\"b\":0,\"c\":-5,\"d\":0,\"e\":0.08,\"f\":-10},"
      "\"tap_to_wake\":\"yes\"}";
  Config c;
  std::vector<ConfigError> errs;
  TEST_ASSERT_TRUE(parseConfig(j, strlen(j), c, errs));
  TEST_ASSERT_EQUAL(2, c.wifi.size());
  TEST_ASSERT_EQUAL_STRING("Guest", c.wifi[0].ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("Home", c.wifi[1].ssid.c_str());
  TEST_ASSERT_EQUAL(60, c.pollSeconds);   // 5 rejected
  TEST_ASSERT_EQUAL(900, c.staleSeconds);
  TEST_ASSERT_EQUAL_STRING("https://wa0rc.org/api/status", c.feedUrl.c_str());
  TEST_ASSERT_EQUAL((1 << 1) | (1 << 3), c.schedule.days);
  TEST_ASSERT_EQUAL(390, c.schedule.onMinute);
  TEST_ASSERT_EQUAL(18 * 60, c.schedule.offMinute);  // 25:00 rejected
  TEST_ASSERT_EQUAL(2, c.display.rotation);
  TEST_ASSERT_EQUAL(200, c.display.brightness);
  TEST_ASSERT_TRUE(c.display.invert);
  TEST_ASSERT_TRUE(c.touch.valid);
  // wifi[2].ssid, wifi[3].password, poll_seconds, feed_url, schedule.off, brightness.
  // tap_to_wake was removed; old files that still have it load without an error.
  TEST_ASSERT_EQUAL(6, errs.size());
}

void test_config_bad_json_keeps_cfg() {
  Config c;
  c.pollSeconds = 120;
  std::vector<ConfigError> errs;
  TEST_ASSERT_FALSE(parseConfig("{oops", 5, c, errs));
  TEST_ASSERT_EQUAL(120, c.pollSeconds);
  TEST_ASSERT_EQUAL(1, errs.size());
}

void test_wifi_upsert_forget() {
  Config c;
  upsertWifi(c, "A", "");
  upsertWifi(c, "B", "password1");
  TEST_ASSERT_EQUAL_STRING("B", c.wifi[0].ssid.c_str());
  upsertWifi(c, "A", "newpass12");
  TEST_ASSERT_EQUAL(2, c.wifi.size());
  TEST_ASSERT_EQUAL_STRING("A", c.wifi[0].ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("newpass12", c.wifi[0].password.c_str());
  TEST_ASSERT_TRUE(forgetWifi(c, "A"));
  TEST_ASSERT_FALSE(forgetWifi(c, "A"));
  TEST_ASSERT_EQUAL(1, c.wifi.size());
}

// Regression: settings made on screen were lost at the next boot after a failed
// SD write, because the older SD file always won.
void test_config_newer_internal_copy_wins() {
  Config internal, sd;
  internal.rev = 7;
  sd.rev = 3;
  TEST_ASSERT_TRUE(preferInternal(true, internal, sd));
  TEST_ASSERT_FALSE(preferInternal(false, internal, sd));
  sd.rev = 7;  // file edited on a PC
  TEST_ASSERT_FALSE(preferInternal(true, internal, sd));
  sd.rev = 8;
  TEST_ASSERT_FALSE(preferInternal(true, internal, sd));
}

void test_config_wrong_types_keep_defaults() {
  const char* j =
      "{\"wifi\":{},\"feed_url\":5,\"poll_seconds\":\"60\",\"schedule\":{\"on\":\"7am\",\"days\":[\"mon\",\"xyz\"]},"
      "\"touch\":{\"a\":1},\"stations\":\"all\"}";
  Config c;
  std::vector<ConfigError> errs;
  TEST_ASSERT_TRUE(parseConfig(j, strlen(j), c, errs));
  TEST_ASSERT_EQUAL(7, errs.size());
  TEST_ASSERT_EQUAL_STRING(Config{}.feedUrl.c_str(), c.feedUrl.c_str());
  TEST_ASSERT_EQUAL(60, c.pollSeconds);
  TEST_ASSERT_EQUAL(420, c.schedule.onMinute);
  TEST_ASSERT_EQUAL(0x3E, c.schedule.days);
  TEST_ASSERT_FALSE(c.touch.valid);
  TEST_ASSERT_EQUAL(3, c.stations.size());
}

void test_every_state_has_its_own_label_and_color() {
  const char* names[] = {"on_air", "degraded", "off_air", "maintenance", "something new"};
  for (int i = 0; i < 5; ++i)
    for (int k = i + 1; k < 5; ++k) {
      const StationState a = parseState(names[i]), b = parseState(names[k]);
      TEST_ASSERT_TRUE(strcmp(stateLabel(a), stateLabel(b)) != 0);
      TEST_ASSERT_TRUE(stateColor(a) != stateColor(b));
    }
}

void test_idle_timer() {
  constexpr uint32_t k = IdleTimer::kIdleMs;
  TEST_ASSERT_EQUAL(900000, k);
  IdleTimer t;
  TEST_ASSERT_TRUE(t.active(0));  // lit after boot
  TEST_ASSERT_TRUE(t.active(k - 1));
  t.touch(k - 1);  // a touch restarts the full period
  TEST_ASSERT_TRUE(t.active(2 * k - 2));
  TEST_ASSERT_FALSE(t.active(2 * k - 1));
  // Stays off across the millis() wrap until touched again.
  TEST_ASSERT_FALSE(t.active(0x80000000u));
  TEST_ASSERT_FALSE(t.active(k));
  t.touch(0xFFFFFF00u);
  TEST_ASSERT_TRUE(t.active(0x100));
  TEST_ASSERT_FALSE(t.active(0xFFFFFF00u + k));
}

// ---- screen care -------------------------------------------------------------

void test_screen_care_saver_cycle() {
  ScreenCare c;
  c.configure({30 * 60000u, 60000u, 15 * 60000u});
  TEST_ASSERT_EQUAL(CareMode::Normal, c.update(0, true, true));
  TEST_ASSERT_EQUAL(CareMode::Normal, c.update(30 * 60000u - 1, true, true));
  TEST_ASSERT_EQUAL(CareMode::Saver, c.update(30 * 60000u, true, true));
  TEST_ASSERT_EQUAL(CareMode::Saver, c.update(31 * 60000u - 1, true, true));
  TEST_ASSERT_EQUAL(CareMode::Normal, c.update(31 * 60000u, true, true));  // ran its minute
  // The next one waits a full quiet period from there.
  TEST_ASSERT_EQUAL(CareMode::Normal, c.update(61 * 60000u - 1, true, true));
  TEST_ASSERT_EQUAL(CareMode::Saver, c.update(61 * 60000u, true, true));
  // A touch ends it at once and restarts the countdown.
  c.touched(61 * 60000u + 500);
  TEST_ASSERT_EQUAL(CareMode::Normal, c.mode());
  TEST_ASSERT_EQUAL(CareMode::Normal, c.update(91 * 60000u, true, true));
  TEST_ASSERT_EQUAL(CareMode::Saver, c.update(91 * 60000u + 500, true, true));
}

void test_screen_care_setup_screens_and_touches_delay_saver() {
  ScreenCare c;
  c.configure({5 * 60000u, 60000u, 0});
  c.update(0, true, true);
  c.touched(4 * 60000u);
  TEST_ASSERT_EQUAL(CareMode::Normal, c.update(5 * 60000u, true, true));
  // Settings open for a long time: no saver, and the countdown starts again
  // when it closes.
  TEST_ASSERT_EQUAL(CareMode::Normal, c.update(20 * 60000u, true, false));
  TEST_ASSERT_EQUAL(CareMode::Normal, c.update(25 * 60000u - 1, true, true));
  TEST_ASSERT_EQUAL(CareMode::Saver, c.update(25 * 60000u, true, true));
  // A setup screen opened over the saver (e.g. Wi-Fi setup) ends it.
  TEST_ASSERT_EQUAL(CareMode::Normal, c.update(25 * 60000u + 1, true, false));
  // Off.
  c.configure({0, 60000u, 0});
  TEST_ASSERT_EQUAL(CareMode::Normal, c.update(1000 * 60000u, true, true));
}

void test_screen_care_dark_refresh_then_sleep() {
  ScreenCare c;
  c.configure({30 * 60000u, 60000u, 15 * 60000u});
  c.update(0, true, true);
  TEST_ASSERT_EQUAL(CareMode::Refresh, c.update(1000, false, true));
  TEST_ASSERT_EQUAL(CareMode::Refresh, c.update(1000 + 15 * 60000u - 1, false, true));
  TEST_ASSERT_EQUAL(CareMode::Asleep, c.update(1000 + 15 * 60000u, false, true));
  TEST_ASSERT_EQUAL(CareMode::Asleep, c.update(0x90000000u, false, true));  // all night, across a wrap
  c.touched(0x90000001u);  // the touch lights the screen through `lit`
  TEST_ASSERT_EQUAL(CareMode::Asleep, c.mode());
  TEST_ASSERT_EQUAL(CareMode::Normal, c.update(0x90000002u, true, true));
  // Woken mid-refresh: back to normal; dark again: a fresh refresh.
  TEST_ASSERT_EQUAL(CareMode::Refresh, c.update(0x90001000u, false, true));
  TEST_ASSERT_EQUAL(CareMode::Normal, c.update(0x90002000u, true, true));
  TEST_ASSERT_EQUAL(CareMode::Refresh, c.update(0x90003000u, false, true));
  // The schedule ends during a saver.
  ScreenCare s;
  s.configure({60000u, 60000u, 15 * 60000u});
  TEST_ASSERT_EQUAL(CareMode::Saver, s.update(60000u, true, true));
  TEST_ASSERT_EQUAL(CareMode::Refresh, s.update(70000u, false, true));
  // No refresh configured: straight to sleep.
  ScreenCare n;
  n.configure({0, 60000u, 0});
  n.update(0, true, true);
  TEST_ASSERT_EQUAL(CareMode::Asleep, n.update(1, false, true));
  // The quiet countdown restarts on waking, so no saver right after.
  ScreenCare w;
  w.configure({60000u, 10000u, 0});
  w.update(0, false, true);
  TEST_ASSERT_EQUAL(CareMode::Normal, w.update(500000u, true, true));
  TEST_ASSERT_EQUAL(CareMode::Normal, w.update(559999u, true, true));
  TEST_ASSERT_EQUAL(CareMode::Saver, w.update(560000u, true, true));
}

void test_care_shift_orbit() {
  bool seen[5][5] = {};
  int px, py;
  careShift(kCareShiftSteps - 1, px, py);
  for (uint32_t i = 0; i < 2 * kCareShiftSteps; ++i) {
    int dx, dy;
    careShift(i, dx, dy);
    TEST_ASSERT_TRUE(dx >= -2 && dx <= 2 && dy >= -2 && dy <= 2);
    TEST_ASSERT_EQUAL_MESSAGE(1, std::abs(dx - px) + std::abs(dy - py), "one pixel per step");
    seen[dy + 2][dx + 2] = true;
    px = dx;
    py = dy;
  }
  for (auto& row : seen)
    for (bool b : row) TEST_ASSERT_TRUE(b);
  careShift(0xFFFFFFFFu, px, py);  // the step counter wrapping is harmless
}

void test_config_screen_care() {
  Config c;
  TEST_ASSERT_EQUAL(30, c.display.saverMinutes);
  TEST_ASSERT_EQUAL_STRING("cycle", c.display.saverStyle.c_str());
  std::vector<ConfigError> errs;
  const char* j = "{\"display\":{\"saver_minutes\":15,\"saver_seconds\":90,\"saver_style\":\"stars\","
                  "\"refresh_minutes\":0}}";
  TEST_ASSERT_TRUE(parseConfig(j, strlen(j), c, errs));
  TEST_ASSERT_EQUAL(0, errs.size());
  TEST_ASSERT_EQUAL(15, c.display.saverMinutes);
  TEST_ASSERT_EQUAL(90, c.display.saverSeconds);
  TEST_ASSERT_EQUAL_STRING("stars", c.display.saverStyle.c_str());
  TEST_ASSERT_EQUAL(0, c.display.refreshMinutes);
  const std::string s = serializeConfig(c);
  Config d;
  TEST_ASSERT_TRUE(parseConfig(s.c_str(), s.size(), d, errs));
  TEST_ASSERT_EQUAL(0, errs.size());
  TEST_ASSERT_EQUAL(15, d.display.saverMinutes);
  TEST_ASSERT_EQUAL_STRING("stars", d.display.saverStyle.c_str());
  TEST_ASSERT_EQUAL(0, d.display.refreshMinutes);

  const char* bad = "{\"display\":{\"saver_minutes\":2,\"saver_seconds\":5,\"saver_style\":\"pipes\","
                    "\"refresh_minutes\":500}}";
  Config b;
  TEST_ASSERT_TRUE(parseConfig(bad, strlen(bad), b, errs));
  TEST_ASSERT_EQUAL(4, errs.size());
  TEST_ASSERT_EQUAL(30, b.display.saverMinutes);
  TEST_ASSERT_EQUAL(60, b.display.saverSeconds);
  TEST_ASSERT_EQUAL_STRING("cycle", b.display.saverStyle.c_str());
  TEST_ASSERT_EQUAL(15, b.display.refreshMinutes);
  errs.clear();
  const char* off = "{\"display\":{\"saver_minutes\":0}}";
  TEST_ASSERT_TRUE(parseConfig(off, strlen(off), b, errs));
  TEST_ASSERT_EQUAL(0, errs.size());
  TEST_ASSERT_EQUAL(0, b.display.saverMinutes);

  TEST_ASSERT_EQUAL(0, saverStyleIndex("cycle", 0));
  TEST_ASSERT_EQUAL(1, saverStyleIndex("cycle", 1));
  TEST_ASSERT_EQUAL(2, saverStyleIndex("cycle", 2));
  TEST_ASSERT_EQUAL(0, saverStyleIndex("cycle", 3));
  TEST_ASSERT_EQUAL(2, saverStyleIndex("mystify", 7));
  TEST_ASSERT_EQUAL(-1, saverStyleIndex("pipes", 0));
}

// ---- station history ----------------------------------------------------------

namespace {
constexpr int64_t kT0 = 1797724800;  // 2026-12-20 00:00 UTC, a slot boundary
constexpr int64_t kSlot = kHistorySlotSec;
const uint8_t kOn = historySlot(StationState::OnAir);
const uint8_t kOff = historySlot(StationState::OffAir);
const uint8_t kDeg = historySlot(StationState::Degraded);
}  // namespace

void test_history_records_and_fills_short_gaps() {
  StationHistory h;
  uint8_t s[kHistorySlots];
  TEST_ASSERT_FALSE(h.slots("A", kT0, s));
  TEST_ASSERT_EQUAL(-1, h.since("A").at);
  // Every minute for an hour: on air.
  for (int m = 0; m < 60; ++m) h.record("A", StationState::OnAir, kT0 + m * 60, 600);
  TEST_ASSERT_TRUE(h.slots("A", kT0 + 59 * 60, s));
  for (int i = 0; i < kHistorySlots - 12; ++i) TEST_ASSERT_EQUAL(0, s[i]);  // before the first reading
  for (int i = kHistorySlots - 12; i < kHistorySlots; ++i) TEST_ASSERT_EQUAL(kOn, s[i]);
  // A 9-minute gap (allowed 10) is bridged with the previous state ...
  h.record("A", StationState::OnAir, kT0 + 69 * 60, 600);
  h.slots("A", kT0 + 69 * 60, s);
  TEST_ASSERT_EQUAL(kOn, s[kHistorySlots - 2]);
  TEST_ASSERT_EQUAL(kOn, s[kHistorySlots - 1]);
  // ... a 30-minute one is not: no data in between.
  h.record("A", StationState::OnAir, kT0 + 99 * 60, 600);
  h.slots("A", kT0 + 99 * 60, s);
  TEST_ASSERT_EQUAL(kOn, s[kHistorySlots - 1]);
  for (int i = kHistorySlots - 6; i < kHistorySlots - 1; ++i) TEST_ASSERT_EQUAL(0, s[i]);
  TEST_ASSERT_EQUAL(kOn, s[kHistorySlots - 7]);
  // Asked later without new readings: the recent slots are empty.
  h.slots("A", kT0 + 99 * 60 + 3 * kSlot, s);
  TEST_ASSERT_EQUAL(kOn, s[kHistorySlots - 4]);
  for (int i = kHistorySlots - 3; i < kHistorySlots; ++i) TEST_ASSERT_EQUAL(0, s[i]);
}

void test_history_brief_outage_wins_its_slot() {
  StationHistory h;
  uint8_t s[kHistorySlots];
  h.record("A", StationState::OnAir, kT0, 600);
  h.record("A", StationState::OffAir, kT0 + 60, 600);
  h.record("A", StationState::OnAir, kT0 + 120, 600);
  h.record("A", StationState::Degraded, kT0 + kSlot, 600);
  h.record("A", StationState::OnAir, kT0 + kSlot + 60, 600);
  h.slots("A", kT0 + kSlot + 60, s);
  TEST_ASSERT_EQUAL(kOff, s[kHistorySlots - 2]);
  TEST_ASSERT_EQUAL(kDeg, s[kHistorySlots - 1]);
  TEST_ASSERT_EQUAL(kOff, worseSlot(kOff, kDeg));
  TEST_ASSERT_EQUAL(kOn, worseSlot(0, kOn));
  TEST_ASSERT_EQUAL(kOn, worseSlot(kOn, 0));
}

void test_history_window_rolls_and_stations_are_separate() {
  StationHistory h;
  uint8_t s[kHistorySlots];
  h.record("A", StationState::OffAir, kT0, 600);
  h.record("B", StationState::OnAir, kT0, 600);
  h.slots("A", kT0, s);
  TEST_ASSERT_EQUAL(kOff, s[kHistorySlots - 1]);
  h.slots("B", kT0, s);
  TEST_ASSERT_EQUAL(kOn, s[kHistorySlots - 1]);
  // Still in the window 23 h 55 min later, gone after 24 h.
  h.slots("A", kT0 + (kHistorySlots - 1) * kSlot, s);
  TEST_ASSERT_EQUAL(kOff, s[0]);
  h.slots("A", kT0 + kHistorySlots * kSlot, s);
  for (int i = 0; i < kHistorySlots; ++i) TEST_ASSERT_EQUAL(0, s[i]);
  // Back after two days off (no bridging): only the new reading, no stale ring contents.
  h.record("A", StationState::OnAir, kT0 + 2 * 86400, 86400 * 3);
  h.slots("A", kT0 + 2 * 86400, s);
  TEST_ASSERT_EQUAL(kOn, s[kHistorySlots - 1]);
  for (int i = 0; i < kHistorySlots - 1; ++i) TEST_ASSERT_EQUAL(kOff, s[i]);  // bridged: maxGap allowed it
  StationHistory g;
  g.record("A", StationState::OffAir, kT0, 600);
  g.record("A", StationState::OnAir, kT0 + 2 * 86400, 600);
  g.slots("A", kT0 + 2 * 86400, s);
  for (int i = 0; i < kHistorySlots - 1; ++i) TEST_ASSERT_EQUAL(0, s[i]);
  TEST_ASSERT_EQUAL(kOn, s[kHistorySlots - 1]);
  // Clock stepping back a little: merged, never crashes; far back: ignored.
  g.record("A", StationState::OffAir, kT0 + 2 * 86400 - kSlot, 600);
  g.record("A", StationState::OffAir, kT0, 600);
  g.slots("A", kT0 + 2 * 86400, s);
  TEST_ASSERT_EQUAL(kOff, s[kHistorySlots - 2]);
  // Bounded number of stations.
  StationHistory many;
  for (size_t i = 0; i < kHistoryMaxStations + 5; ++i)
    many.record("S" + std::to_string(i), StationState::OnAir, kT0, 600);
  TEST_ASSERT_TRUE(many.slots("S0", kT0, s));
  TEST_ASSERT_FALSE(many.slots("S" + std::to_string(kHistoryMaxStations), kT0, s));
}

void test_history_since() {
  StationHistory h;
  h.record("A", StationState::OnAir, kT0, 600);
  h.record("A", StationState::OnAir, kT0 + 60, 600);
  TEST_ASSERT_EQUAL(kT0, h.since("A").at);
  TEST_ASSERT_FALSE(h.since("A").exact);  // only "at least since" the first reading
  h.record("A", StationState::OffAir, kT0 + 120, 600);
  h.record("A", StationState::OffAir, kT0 + 180, 600);
  TEST_ASSERT_EQUAL(kT0 + 120, h.since("A").at);
  TEST_ASSERT_TRUE(h.since("A").exact);
  h.record("A", StationState::OnAir, kT0 + 240, 600);
  TEST_ASSERT_EQUAL(kT0 + 240, h.since("A").at);
  h.record("A", StationState::OnAir, -1, 600);  // no clock: ignored
  TEST_ASSERT_EQUAL(kT0 + 240, h.since("A").at);
}

void test_tuning_roundtrip_and_text() {
  sdm::Config c;
  c.display.saverStyle = "stars";
  c.schedule.enabled = false;
  sdm::Tuning t = sdm::tuningFrom(c);
  TEST_ASSERT_EQUAL(2, t.saverStyle);
  TEST_ASSERT_EQUAL(0, t.scheduleOn);
  sdm::Config d;
  sdm::applyTuning(d, t);
  TEST_ASSERT_EQUAL_STRING("stars", d.display.saverStyle.c_str());
  TEST_ASSERT_FALSE(d.schedule.enabled);
  TEST_ASSERT_TRUE(sdm::tuningFrom(d) == t);
  // Every choice is valid in the file.
  for (size_t r = 0; r < sdm::kTuneRowCount; ++r)
    for (size_t i = 0; i < sdm::kTuneRows[r].n; ++i) {
      sdm::Tuning x;
      x.pollSeconds = 30;  // so every "no data after" choice is allowed
      x.*sdm::kTuneRows[r].field = sdm::kTuneRows[r].opts[i];
      sdm::Config y;
      sdm::applyTuning(y, x);
      std::vector<sdm::ConfigError> errs;
      const std::string json = sdm::serializeConfig(y);
      sdm::Config z;
      TEST_ASSERT_TRUE(sdm::parseConfig(json.c_str(), json.size(), z, errs));
      TEST_ASSERT_EQUAL_MESSAGE(0, errs.size(), sdm::kTuneRows[r].name);
    }
  TEST_ASSERT_EQUAL_STRING("78%", sdm::tuneText(sdm::kTuneRows[0], 200).c_str());
  TEST_ASSERT_EQUAL_STRING("Always lit", sdm::tuneText(sdm::kTuneRows[1], 0).c_str());
  TEST_ASSERT_EQUAL_STRING("Off", sdm::tuneText(sdm::kTuneRows[2], 0).c_str());
  TEST_ASSERT_EQUAL_STRING("4 h", sdm::tuneText(sdm::kTuneRows[2], 240).c_str());
  TEST_ASSERT_EQUAL_STRING("30 s", sdm::tuneText(sdm::kTuneRows[3], 30).c_str());
  TEST_ASSERT_EQUAL_STRING("2 min", sdm::tuneText(sdm::kTuneRows[3], 120).c_str());
  TEST_ASSERT_EQUAL_STRING("Mystify", sdm::tuneText(sdm::kTuneRows[4], 3).c_str());
}

void test_tuning_steps() {
  sdm::Tuning t;  // brightness 200 is not a choice: steps to the nearest
  TEST_ASSERT_TRUE(sdm::tuneStep(t, 0, 1));
  TEST_ASSERT_EQUAL(204, t.brightness);
  t.brightness = 200;
  TEST_ASSERT_TRUE(sdm::tuneStep(t, 0, -1));
  TEST_ASSERT_EQUAL(179, t.brightness);
  t.brightness = 255;
  TEST_ASSERT_FALSE(sdm::tuneStep(t, 0, 1));  // numbers stop at the ends
  TEST_ASSERT_TRUE(sdm::tuneStep(t, 1, 1));   // on/off wraps
  TEST_ASSERT_EQUAL(0, t.scheduleOn);
  t.saverStyle = 3;
  TEST_ASSERT_TRUE(sdm::tuneStep(t, 4, 1));
  TEST_ASSERT_EQUAL(0, t.saverStyle);
  // "No data after" stays at least twice the fetch interval.
  t.pollSeconds = 60;
  t.staleSeconds = 120;
  TEST_ASSERT_FALSE(sdm::tuneStep(t, 7, -1));
  TEST_ASSERT_TRUE(sdm::tuneStep(t, 6, 1));  // poll 2 min: stale goes to 5 min
  TEST_ASSERT_EQUAL(120, t.pollSeconds);
  TEST_ASSERT_EQUAL(300, t.staleSeconds);
  TEST_ASSERT_FALSE(sdm::tuneStep(t, 7, -1));
  t.pollSeconds = 1800;
  TEST_ASSERT_TRUE(sdm::tuneStep(t, 6, 1));
  TEST_ASSERT_EQUAL(3600, t.pollSeconds);
  TEST_ASSERT_EQUAL(7200, t.staleSeconds);
  TEST_ASSERT_FALSE(sdm::tuneStep(t, 99, 1));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_feed_live_sample);
  RUN_TEST(test_builtin_ca_bundle_is_valid);
  RUN_TEST(test_ca_bundle_layout_and_damage);
  RUN_TEST(test_certificate_dates);
  RUN_TEST(test_feed_station_details);
  RUN_TEST(test_feed_malformed_info_is_skipped);
  RUN_TEST(test_feed_info_limits);
  RUN_TEST(test_feed_states_and_unknown);
  RUN_TEST(test_feed_rejects_bad_documents);
  RUN_TEST(test_iso8601);
  RUN_TEST(test_http_date);
  RUN_TEST(test_station_names_order_and_labels);
  RUN_TEST(test_state_labels_colors);
  RUN_TEST(test_schedule_weekdays);
  RUN_TEST(test_schedule_overnight);
  RUN_TEST(test_hhmm_weekday);
  RUN_TEST(test_local_time_dst);
  RUN_TEST(test_poller_interval_and_backoff);
  RUN_TEST(test_poller_backoff_cap_long_interval);
  RUN_TEST(test_poller_manual_rate_limit);
  RUN_TEST(test_poller_millis_wrap);
  RUN_TEST(test_format_and_bars);
  RUN_TEST(test_stale);
  RUN_TEST(test_touch_fit_roundtrip);
  RUN_TEST(test_touch_fit_rejects_collinear);
  RUN_TEST(test_rotation_roundtrip);
  RUN_TEST(test_rotation_matches_lovyangfx);
  RUN_TEST(test_tap_filter_debounces_flicker);
  RUN_TEST(test_tap_filter_cooldown_and_noise);
  RUN_TEST(test_confirm_gate_needs_full_hold);
  RUN_TEST(test_confirm_gate_single_tap_never_confirms);
  RUN_TEST(test_confirm_gate_idle_timeout);
  RUN_TEST(test_sd_status_helpers);
  RUN_TEST(test_config_newer_internal_copy_wins);
  RUN_TEST(test_config_wrong_types_keep_defaults);
  RUN_TEST(test_every_state_has_its_own_label_and_color);
  RUN_TEST(test_idle_timer);
  RUN_TEST(test_screen_care_saver_cycle);
  RUN_TEST(test_screen_care_setup_screens_and_touches_delay_saver);
  RUN_TEST(test_screen_care_dark_refresh_then_sleep);
  RUN_TEST(test_care_shift_orbit);
  RUN_TEST(test_config_screen_care);
  RUN_TEST(test_history_records_and_fills_short_gaps);
  RUN_TEST(test_history_brief_outage_wins_its_slot);
  RUN_TEST(test_history_window_rolls_and_stations_are_separate);
  RUN_TEST(test_history_since);
  RUN_TEST(test_config_defaults_roundtrip);
  RUN_TEST(test_config_full_and_errors);
  RUN_TEST(test_config_bad_json_keeps_cfg);
  RUN_TEST(test_wifi_upsert_forget);
  RUN_TEST(test_tuning_roundtrip_and_text);
  RUN_TEST(test_tuning_steps);
  return UNITY_END();
}
