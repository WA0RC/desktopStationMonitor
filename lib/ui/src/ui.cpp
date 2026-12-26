#include "ui.h"

#include <lvgl.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "confirm_gate.h"
#include "history.h"
#include "status.h"
#include "tap_filter.h"

namespace ui {

namespace {

// ---- palette -------------------------------------------------------------------
constexpr uint32_t kBg = 0x101418;
constexpr uint32_t kBar = 0x1C232B;
constexpr uint32_t kRow = 0x182028;
constexpr uint32_t kText = 0xE8EAED;
constexpr uint32_t kMuted = 0x9AA4AE;
constexpr uint32_t kAccent = 0x3D8BFD;
constexpr uint32_t kWarn = 0xE0A000;
constexpr uint32_t kBad = 0xD32F2F;
constexpr uint32_t kNoHistory = 0x2A3440;  // history strip: no reading

lv_color_t c(uint32_t rgb) { return lv_color_hex(rgb); }

struct Fonts {
  const lv_font_t* small;
  const lv_font_t* body;
  const lv_font_t* call;
  const lv_font_t* big;
};

struct Layout {
  int w = 320, h = 240;
  bool portrait = false;
  int top = 30;     // top bar height
  int bottom = 44;  // bottom bar height
  int pad = 4;
  int badgeW = 84;
  Fonts f{};
};

struct StationRow {
  lv_obj_t* row = nullptr;
  lv_obj_t* badge = nullptr;
  lv_obj_t* badgeLabel = nullptr;
  lv_obj_t* strip = nullptr;     // last 24 h along the bottom of the row
  lv_obj_t* call = nullptr;
  lv_obj_t* age = nullptr;  // "for 2 h", once a change of state has been seen
  lv_obj_t* detail = nullptr;
};

// Screensaver animation state. Velocities are in pixels per second.
constexpr int kStars = 28;      // one invalidated area each: below LVGL's 32
constexpr int kTrail = 5;       // mystify: outlines per polygon, oldest first
constexpr int kPolys = 2;

struct Star {
  float x = 0, y = 0, z = 1;    // z 1 (far) .. 0 (at the viewer)
  lv_area_t drawn{0, 0, -1, -1};  // empty until drawn
};

struct Poly {
  float x[4] = {}, y[4] = {}, vx[4] = {}, vy[4] = {};
  lv_point_precise_t trail[kTrail][4] = {};
  int filled = 0;  // trail entries in use
};

struct SaverState {
  Saver kind = Saver::Bounce;
  uint32_t lastMs = 0;
  uint32_t rng = 0x9E3779B9u;
  // bounce
  lv_obj_t* block = nullptr;
  lv_obj_t* blockClock = nullptr;
  lv_obj_t* blockList = nullptr;
  float bx = 0, by = 0, vx = 0, vy = 0;
  int bounces = 0;
  // stars, mystify
  lv_obj_t* art = nullptr;
  Star stars[kStars];
  Poly polys[kPolys];
  float hue = 0, sinceTrail = 0;
  // panel refresh
  int step = 0;
  uint32_t stepMs = 0;
};

struct State {
  Callbacks cb;
  Layout L;
  int nativeW = 240, nativeH = 320, rotation = 1;
  Model model;
  bool haveModel = false;

  // main
  lv_obj_t* main = nullptr;
  lv_obj_t* body = nullptr;  // shifted for burn-in care
  int shiftX = 0, shiftY = 0;
  lv_obj_t* title = nullptr;
  lv_obj_t* clock = nullptr;
  lv_obj_t* utc = nullptr;
  lv_obj_t* wifiIcon = nullptr;
  lv_obj_t* bars[4] = {};
  lv_obj_t* ssid = nullptr;
  lv_obj_t* warn = nullptr;
  lv_obj_t* stationArea = nullptr;
  std::vector<StationRow> rows;
  lv_obj_t* overlay = nullptr;
  lv_obj_t* overlayTitle = nullptr;
  lv_obj_t* overlayText = nullptr;
  lv_obj_t* updated = nullptr;
  lv_obj_t* next = nullptr;
  lv_obj_t* refreshBtn = nullptr;

  // station detail: built when opened, freed when closed (heap is tight)
  lv_obj_t* detail = nullptr;
  std::string detailCall;
  lv_obj_t* detailBadge = nullptr;
  lv_obj_t* detailBadgeLabel = nullptr;
  lv_obj_t* detailLabel = nullptr;
  lv_obj_t* detailText = nullptr;
  lv_obj_t* detailInfo = nullptr;
  std::vector<lv_obj_t*> detailInfoLabels;  // label, value, label, value...
  lv_obj_t* detailAge = nullptr;
  lv_obj_t* detailHist = nullptr;   // since + 24 h strip
  lv_obj_t* detailSince = nullptr;
  lv_obj_t* detailStrip = nullptr;
  std::string detailUrl;

  // display & timing: built when opened, freed when closed
  lv_obj_t* tuning = nullptr;
  sdm::Tuning tune, tuneStart;
  std::vector<lv_obj_t*> tuneValues;  // per row
  std::vector<lv_obj_t*> tuneBtns;    // per row: minus, plus

  // settings
  lv_obj_t* settings = nullptr;
  lv_obj_t* settingsInfo = nullptr;
  lv_obj_t* settingsErrors = nullptr;

  // wifi
  lv_obj_t* wifi = nullptr;
  lv_obj_t* wifiStatus = nullptr;
  lv_obj_t* wifiList = nullptr;
  lv_obj_t* pass = nullptr;
  lv_obj_t* passTitle = nullptr;
  lv_obj_t* passTa = nullptr;
  lv_obj_t* passKb = nullptr;
  lv_obj_t* connecting = nullptr;
  lv_obj_t* connectingSpinner = nullptr;
  lv_obj_t* connectingText = nullptr;
  lv_obj_t* connectingBtn = nullptr;
  bool connectOk = false;
  std::string pendingSsid;
  std::vector<std::string> listSsids;  // owned strings for list event user data

  // SD card
  lv_obj_t* sd = nullptr;
  lv_obj_t* sdInfo = nullptr;
  lv_obj_t* sdNote = nullptr;
  lv_obj_t* sdResult = nullptr;
  lv_obj_t* sdFormatBtn = nullptr;
  lv_obj_t* sdModal = nullptr;  // full-screen dim overlay
  lv_obj_t* sdModalText = nullptr;
  lv_obj_t* sdHoldBar = nullptr;
  lv_obj_t* sdHoldLabel = nullptr;
  lv_obj_t* sdBusy = nullptr;
  lv_timer_t* sdTimer = nullptr;
  sdm::ConfirmGate gate;
  float debugProgress = -1;

  // screensaver: built when shown, freed when closed (heap is tight)
  lv_obj_t* saver = nullptr;
  lv_timer_t* saverTimer = nullptr;
  SaverState sv;

  // calibration
  lv_obj_t* cal = nullptr;
  lv_obj_t* calTarget = nullptr;
  lv_obj_t* calText = nullptr;
  lv_obj_t* calRawLabel = nullptr;
  int calStep = -1;
  sdm::Pt calRaw[3]{};
  sdm::Pt calDisp[3]{};
};

State S;

Layout makeLayout(int w, int h) {
  Layout L;
  L.w = w;
  L.h = h;
  L.portrait = h > w;
  const bool large = std::min(w, h) >= 400;               // 4.0" 480x480
  const bool medium = !large && std::min(w, h) >= 300;    // 3.5" 320x480
  if (medium) {
    L.f = {&lv_font_montserrat_14, &lv_font_montserrat_16, &lv_font_montserrat_24, &lv_font_montserrat_28};
    L.top = 38;
    L.bottom = 56;
    L.pad = 6;
    L.badgeW = 104;
  } else if (large) {
    L.f = {&lv_font_montserrat_16, &lv_font_montserrat_20, &lv_font_montserrat_28, &lv_font_montserrat_28};
    L.top = 48;
    L.bottom = 72;
    L.pad = 8;
    L.badgeW = 130;
  } else {
    L.f = {&lv_font_montserrat_12, &lv_font_montserrat_14, &lv_font_montserrat_20, &lv_font_montserrat_28};
    L.top = 30;
    L.bottom = L.portrait ? 52 : 44;
    L.pad = 4;
    L.badgeW = L.portrait ? 80 : 84;
  }
  return L;
}

void onStripDraw(lv_event_t* e);
constexpr uintptr_t kDetailStrip = UINTPTR_MAX;  // strip user data: the detail screen's station

// Only touch the label when the text changes (avoids redrawing every second).
void setText(lv_obj_t* l, const char* text) {
  const char* cur = lv_label_get_text(l);
  if (cur && std::strcmp(cur, text) == 0) return;
  lv_label_set_text(l, text);
}

lv_obj_t* plain(lv_obj_t* parent) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_scrollable(o, false);
  return o;
}

lv_obj_t* label(lv_obj_t* parent, const lv_font_t* f, uint32_t color, const char* text = "") {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, c(color), 0);
  lv_label_set_text(l, text);
  return l;
}

lv_obj_t* iconButton(lv_obj_t* parent, const char* symbol, int size, lv_event_cb_t cb) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_set_size(b, size, size);
  lv_obj_set_style_bg_color(b, c(0x2A3440), 0);
  lv_obj_set_style_radius(b, 6, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_ext_click_area(b, 6);
  lv_obj_t* l = lv_label_create(b);
  lv_label_set_text(l, symbol);
  lv_obj_center(l);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
  return b;
}

lv_obj_t* textButton(lv_obj_t* parent, const char* text, const lv_font_t* f, lv_event_cb_t cb, void* ud = nullptr) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_set_style_bg_color(b, c(0x2A3440), 0);
  lv_obj_set_style_radius(b, 6, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_t* l = lv_label_create(b);
  lv_obj_set_style_text_font(l, f, 0);
  lv_label_set_text(l, text);
  lv_obj_center(l);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
  return b;
}

// Scrollable list built from a flex column (lv_list is deprecated in LVGL 9.6).
lv_obj_t* listCreate(lv_obj_t* parent) {
  lv_obj_t* l = lv_obj_create(parent);
  lv_obj_remove_style_all(l);
  lv_obj_set_flex_flow(l, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_scroll_dir(l, LV_DIR_VER);
  lv_obj_set_style_pad_row(l, 3, 0);
  return l;
}

void listAddText(lv_obj_t* list, const char* text) {
  lv_obj_t* t = label(list, S.L.f.small, kMuted, text);
  lv_obj_set_style_pad_top(t, 4, 0);
  lv_obj_set_style_pad_left(t, 8, 0);
}

lv_obj_t* listAddButton(lv_obj_t* list, const char* icon, const char* text) {
  const Layout& L = S.L;
  lv_obj_t* b = lv_button_create(list);
  lv_obj_set_size(b, lv_pct(100), L.top + 6);
  lv_obj_set_style_bg_color(b, c(kRow), 0);
  lv_obj_set_style_bg_color(b, c(0x2A3440), LV_STATE_PRESSED);
  lv_obj_set_style_radius(b, 6, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_hor(b, 8, 0);
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(b, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(b, 8, 0);
  label(b, L.f.body, kMuted, icon);
  lv_obj_t* t = label(b, L.f.body, kText, text);
  lv_obj_set_flex_grow(t, 1);
  lv_obj_set_height(t, lv_font_get_line_height(L.f.body));
  lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
  return b;
}

lv_obj_t* screen() {
  lv_obj_t* s = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(s, c(kBg), 0);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
  lv_obj_set_scrollable(s, false);
  return s;
}

// Header with a back button and a title; returns the header.
lv_obj_t* header(lv_obj_t* scr, const char* title, lv_event_cb_t back, lv_obj_t** titleOut = nullptr) {
  const Layout& L = S.L;
  lv_obj_t* h = plain(scr);
  lv_obj_set_size(h, L.w, L.top);
  lv_obj_set_style_bg_color(h, c(kBar), 0);
  lv_obj_set_style_bg_opa(h, LV_OPA_COVER, 0);
  lv_obj_t* b = iconButton(h, LV_SYMBOL_LEFT, L.top - 6, back);
  lv_obj_align(b, LV_ALIGN_LEFT_MID, 3, 0);
  lv_obj_t* t = label(h, L.f.body, kText, title);
  lv_obj_align(t, LV_ALIGN_LEFT_MID, L.top + 6, 0);
  lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
  lv_obj_set_width(t, L.w - 2 * L.top - 12);
  if (titleOut) *titleOut = t;
  return h;
}

// ---- events --------------------------------------------------------------------

void onRefresh(lv_event_t*) {
  if (S.cb.refreshNow) S.cb.refreshNow();
}
void onRotate(lv_event_t*) {
  if (S.cb.rotate) S.cb.rotate();
}
void onStation(lv_event_t* e) {
  const auto idx = static_cast<size_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
  if (idx < S.model.stations.size()) showStation(S.model.stations[idx].call);
}
// Whatever loads another screen, the detail screen is freed.
void onDetailClosed(lv_event_t*) {
  if (!S.detail) return;
  lv_obj_delete_async(S.detail);  // may run inside one of its own events
  S.detail = nullptr;
  S.detailInfoLabels.clear();
}
void onSettings(lv_event_t*) { showSettings(); }
void onBackToMain(lv_event_t*) { showMain(); }
void onWifiSetup(lv_event_t*) { showWifiSetup(); }
void onCalibrate(lv_event_t*) { showCalibration(); }
void onPreviewSaver(lv_event_t*) {
  if (S.cb.previewSaver) S.cb.previewSaver();
  else showSaver(Saver::Bounce);
}
void onSdCard(lv_event_t*) { showSdCard(); }
void onTuningBtn(lv_event_t*) { showTuning(); }
void onBackToSettings(lv_event_t*) { showSettings(); }

void refreshTuning() {
  for (size_t i = 0; i < S.tuneValues.size(); ++i) {
    const sdm::TuneRow& r = sdm::kTuneRows[i];
    setText(S.tuneValues[i], sdm::tuneText(r, S.tune.*r.field).c_str());
    for (int k = 0; k < 2; ++k) {
      sdm::Tuning probe = S.tune;
      lv_obj_t* b = S.tuneBtns[2 * i + k];
      if (sdm::tuneStep(probe, i, k ? 1 : -1)) lv_obj_remove_state(b, LV_STATE_DISABLED);
      else lv_obj_add_state(b, LV_STATE_DISABLED);
    }
  }
}

// User data: row * 2 + (1 for plus).
void onTuneStep(lv_event_t* e) {
  const auto ud = reinterpret_cast<uintptr_t>(lv_event_get_user_data(e));
  const size_t row = ud / 2;
  if (!sdm::tuneStep(S.tune, row, ud % 2 ? 1 : -1)) return;
  if (sdm::kTuneRows[row].field == &sdm::Tuning::brightness && S.cb.brightnessPreview)
    S.cb.brightnessPreview(S.tune.brightness);
  refreshTuning();
}

// Saved once, on the way out, not on every tap (flash wear).
void onTuningClosed(lv_event_t*) {
  if (!S.tuning) return;
  lv_obj_delete_async(S.tuning);
  S.tuning = nullptr;
  S.tuneValues.clear();
  S.tuneBtns.clear();
  if (S.tune != S.tuneStart && S.cb.tuned) S.cb.tuned(S.tune);
}

void buildTuning() {
  const Layout& L = S.L;
  S.tuning = screen();
  lv_obj_add_event_cb(S.tuning, onTuningClosed, LV_EVENT_SCREEN_UNLOADED, nullptr);
  header(S.tuning, "Display & timing", onBackToSettings);
  lv_obj_t* body = lv_obj_create(S.tuning);
  lv_obj_remove_style_all(body);
  lv_obj_set_size(body, L.w, L.h - L.top);
  lv_obj_set_pos(body, 0, L.top);
  lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(body, L.pad + 4, 0);
  lv_obj_set_style_pad_row(body, L.pad + 2, 0);
  lv_obj_set_scroll_dir(body, LV_DIR_VER);
  lv_obj_set_style_width(body, 3, LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_color(body, c(kMuted), LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(body, LV_OPA_70, LV_PART_SCROLLBAR);
  lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_AUTO);
  const int btn = std::max(40, L.top + 6);
  for (size_t i = 0; i < sdm::kTuneRowCount; ++i) {
    lv_obj_t* row = plain(body);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(row, c(kRow), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(row, 6, 0);
    lv_obj_set_style_pad_all(row, L.pad, 0);
    lv_obj_set_style_pad_left(row, L.pad + 4, 0);
    lv_obj_set_style_pad_column(row, L.pad + 2, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t* text = plain(row);
    lv_obj_set_flex_grow(text, 1);
    lv_obj_set_height(text, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(text, LV_FLEX_FLOW_COLUMN);
    lv_obj_t* name = label(text, L.f.small, kMuted, sdm::kTuneRows[i].name);
    lv_obj_set_width(name, lv_pct(100));
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    S.tuneValues.push_back(label(text, L.f.body, kText, ""));
    for (int k = 0; k < 2; ++k) {
      lv_obj_t* b = iconButton(row, k ? LV_SYMBOL_PLUS : LV_SYMBOL_MINUS, btn, nullptr);
      lv_obj_set_ext_click_area(b, 2);  // neighbours are close: don't reach into them
      lv_obj_add_event_cb(b, onTuneStep, LV_EVENT_CLICKED, reinterpret_cast<void*>(i * 2 + k));
      S.tuneBtns.push_back(b);
    }
  }
  refreshTuning();
}
void onSdRefresh(lv_event_t*) {
  setText(S.sdResult, "");
  if (S.cb.sdRefresh) S.cb.sdRefresh();
}

void sdModalShow(bool show) {
  if (!S.sdModal) return;
  lv_obj_set_hidden(S.sdModal, !show);
  if (show) {
    S.gate.open(lv_tick_get());
    lv_bar_set_value(S.sdHoldBar, 0, LV_ANIM_OFF);
  } else {
    S.gate.close();
    S.debugProgress = -1;
  }
}

void onFormatBtn(lv_event_t*) {
  if (S.model.sdBusy || !sdm::formatBlockedReason(S.model.sd).empty()) return;
  const sdm::SdStatus& sd = S.model.sd;
  std::string t = "Size: " + sdm::formatBytes(sd.cardBytes) + " (" + sd.cardType + ")\n";
  if (sd.state == sdm::SdStatus::State::Mounted) {
    t += "Holds " + std::to_string(sd.entries) + (sd.entriesCapped ? "+" : "") + " files and folders.\n";
  } else {
    t += "Its contents can't be read (not FAT: exFAT, NTFS or damaged).\n";
  }
  t += "Everything on it will be erased. This can't be undone.\n";
  t += "Settings (Wi-Fi, touch, schedule) are kept and written back.\n";
  t += std::string("New format: ") + sdm::formatTypeFor(sd.cardBytes) + ".";
  setText(S.sdModalText, t.c_str());
  setText(S.sdHoldLabel, "Hold to erase");
  sdModalShow(true);
}

void onModalCancel(lv_event_t*) { sdModalShow(false); }

void onModalOverlay(lv_event_t* e) {
  // Only a tap on the dimmed background itself cancels.
  if (lv_event_get_target(e) == S.sdModal) sdModalShow(false);
}

void onModalActivity(lv_event_t*) { S.gate.activity(lv_tick_get()); }

void onEraseHold(lv_event_t* e) {
  const lv_event_code_t code = lv_event_get_code(e);
  const uint32_t now = lv_tick_get();
  if (code == LV_EVENT_PRESSED) S.gate.holdStart(now);
  else S.gate.holdEnd(now);  // RELEASED / PRESS_LOST
}

void sdTimerCb(lv_timer_t*) {
  if (!S.sdModal || lv_obj_is_hidden(S.sdModal)) return;
  const uint32_t now = lv_tick_get();
  float p = S.debugProgress >= 0 ? S.debugProgress : S.gate.progress(now);
  lv_bar_set_value(S.sdHoldBar, static_cast<int32_t>(p * 100), LV_ANIM_OFF);
  if (p > 0 && p < 1) {
    char b[32];
    const unsigned left = static_cast<unsigned>((1 - p) * sdm::ConfirmGate::kHoldMs / 1000 + 0.999f);
    std::snprintf(b, sizeof b, "Hold... %u s", left);
    setText(S.sdHoldLabel, b);
  } else if (p <= 0) {
    setText(S.sdHoldLabel, "Hold to erase");
  }
  if (S.debugProgress >= 0) return;
  if (S.gate.takeConfirmed(now)) {
    lv_obj_set_hidden(S.sdModal, true);
    if (S.cb.sdFormat) S.cb.sdFormat();
  } else if (S.gate.takeTimedOut(now)) {
    lv_obj_set_hidden(S.sdModal, true);
  }
}
void onRescan(lv_event_t*) {
  lv_label_set_text(S.wifiStatus, "Scanning...");
  lv_obj_clean(S.wifiList);
  if (S.cb.wifiScan) S.cb.wifiScan();
}
void onBackToWifi(lv_event_t*) { lv_screen_load(S.wifi); }

void startConnect(const std::string& ssid, const std::string& password) {
  S.pendingSsid = ssid;
  char b[96];
  std::snprintf(b, sizeof b, "Connecting to %s...", ssid.c_str());
  lv_label_set_text(S.connectingText, b);
  lv_obj_set_hidden(S.connectingSpinner, false);
  lv_obj_set_hidden(S.connectingBtn, true);
  lv_screen_load(S.connecting);
  if (S.cb.wifiConnect) S.cb.wifiConnect(ssid, password);
}

void openPassword(const std::string& ssid) {
  S.pendingSsid = ssid;
  char b[80];
  std::snprintf(b, sizeof b, "Password: %s", ssid.c_str());
  lv_label_set_text(S.passTitle, b);
  lv_textarea_set_text(S.passTa, "");
  lv_textarea_set_password_mode(S.passTa, true);
  lv_screen_load(S.pass);
}

void onNetwork(lv_event_t* e) {
  const auto idx = static_cast<size_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
  if (idx >= S.listSsids.size()) return;
  const std::string& entry = S.listSsids[idx];
  // Entries are "<flag><ssid>": 'o' open, 'p' needs a password.
  const std::string ssid = entry.substr(1);
  if (entry[0] == 'o') startConnect(ssid, "");
  else openPassword(ssid);
}

void onForget(lv_event_t* e) {
  const auto idx = static_cast<size_t>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
  if (idx >= S.listSsids.size()) return;
  const std::string ssid = S.listSsids[idx].substr(1);
  if (S.cb.wifiForget) S.cb.wifiForget(ssid);
  onRescan(nullptr);
}

void onPassConnect(lv_event_t*) {
  const std::string pw = lv_textarea_get_text(S.passTa);
  if (pw.size() < 8) {
    lv_label_set_text(S.passTitle, "Password: 8+ characters");
    return;
  }
  startConnect(S.pendingSsid, pw);
}

void onPassKb(lv_event_t* e) {
  const lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_READY) onPassConnect(e);
  else if (code == LV_EVENT_CANCEL) lv_screen_load(S.wifi);
}

void onShowPass(lv_event_t*) {
  lv_textarea_set_password_mode(S.passTa, !lv_textarea_get_password_mode(S.passTa));
}

void onConnectDone(lv_event_t*) {
  if (S.connectOk) showMain();
  else lv_screen_load(S.wifi);
}

// ---- builders ------------------------------------------------------------------

void buildBars(lv_obj_t* parent, int h) {
  lv_obj_t* box = plain(parent);
  const int bw = h >= 20 ? 4 : 3;
  lv_obj_set_size(box, 4 * bw + 3 * 2, h);
  for (int i = 0; i < 4; ++i) {
    lv_obj_t* b = plain(box);
    const int bh = h * (i + 1) / 4;
    lv_obj_set_size(b, bw, bh);
    lv_obj_set_pos(b, i * (bw + 2), h - bh);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, c(0x3A444F), 0);
    lv_obj_set_style_radius(b, 1, 0);
    S.bars[i] = b;
  }
}

void buildMain() {
  const Layout& L = S.L;
  S.main = screen();
  S.body = plain(S.main);
  lv_obj_set_size(S.body, L.w, L.h);
  lv_obj_set_pos(S.body, S.shiftX, S.shiftY);

  // Top bar: WA0RC, clock, Wi-Fi, warnings, rotate, settings.
  lv_obj_t* top = plain(S.body);
  lv_obj_set_size(top, L.w, L.top);
  lv_obj_set_style_bg_color(top, c(kBar), 0);
  lv_obj_set_style_bg_opa(top, LV_OPA_COVER, 0);
  lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_left(top, L.pad + 2, 0);
  lv_obj_set_style_pad_right(top, 3, 0);
  lv_obj_set_style_pad_column(top, L.pad + 2, 0);
  S.title = label(top, L.f.body, kText, "WA0RC");
  S.clock = label(top, L.f.body, kText, "");
  S.utc = label(top, L.f.body, kMuted, "");
  S.wifiIcon = label(top, L.f.body, kMuted, LV_SYMBOL_WIFI);
  buildBars(top, L.top / 2);
  S.ssid = label(top, L.f.small, kMuted, "");
  lv_label_set_long_mode(S.ssid, LV_LABEL_LONG_DOT);
  lv_obj_set_height(S.ssid, lv_font_get_line_height(L.f.small));
  lv_obj_set_flex_grow(S.ssid, 1);
  S.warn = label(top, L.f.body, kWarn, LV_SYMBOL_WARNING);
  lv_obj_set_hidden(S.warn, true);
  iconButton(top, LV_SYMBOL_LOOP, L.top - 6, onRotate);
  iconButton(top, LV_SYMBOL_SETTINGS, L.top - 6, onSettings);

  // Station area.
  const int areaH = L.h - L.top - L.bottom;
  S.stationArea = plain(S.body);
  lv_obj_set_size(S.stationArea, L.w, areaH);
  lv_obj_set_pos(S.stationArea, 0, L.top);
  lv_obj_set_flex_flow(S.stationArea, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(S.stationArea, L.pad, 0);
  lv_obj_set_style_pad_row(S.stationArea, L.pad, 0);
  S.rows.clear();

  // NO DATA / waiting overlay over the station area.
  S.overlay = plain(S.body);
  lv_obj_set_size(S.overlay, L.w - 2 * L.pad, areaH - 2 * L.pad);
  lv_obj_set_pos(S.overlay, L.pad, L.top + L.pad);
  lv_obj_set_style_bg_color(S.overlay, c(0x2B2F33), 0);
  lv_obj_set_style_bg_opa(S.overlay, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(S.overlay, 8, 0);
  lv_obj_set_flex_flow(S.overlay, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(S.overlay, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(S.overlay, L.pad + 2, 0);
  lv_obj_set_style_pad_hor(S.overlay, 8, 0);
  S.overlayTitle = label(S.overlay, L.f.big, kText, "NO DATA");
  S.overlayText = label(S.overlay, L.f.body, kMuted, "");
  lv_label_set_long_mode(S.overlayText, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(S.overlayText, L.w - 2 * L.pad - 16);
  lv_obj_set_style_text_align(S.overlayText, LV_TEXT_ALIGN_CENTER, 0);

  // Bottom bar: last / next update and Refresh.
  lv_obj_t* bot = plain(S.body);
  lv_obj_set_size(bot, L.w, L.bottom);
  lv_obj_set_pos(bot, 0, L.h - L.bottom);
  lv_obj_set_style_bg_color(bot, c(kBar), 0);
  lv_obj_set_style_bg_opa(bot, LV_OPA_COVER, 0);
  const int minSide = std::min(L.w, L.h);
  const int btnW = minSide >= 400 ? 150 : (minSide >= 300 ? 124 : (L.portrait ? 76 : 92));
  lv_obj_t* textCol = plain(bot);
  lv_obj_set_size(textCol, L.w - btnW - 3 * L.pad - 2, L.bottom);
  lv_obj_set_pos(textCol, L.pad + 2, 0);
  lv_obj_set_flex_flow(textCol, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(textCol, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(textCol, 2, 0);
  S.updated = label(textCol, L.f.small, kText, "");
  S.next = label(textCol, L.f.small, kMuted, "");
  // Exactly one line each: wrapping would push text out of the bar.
  for (lv_obj_t* l : {S.updated, S.next}) {
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_size(l, lv_pct(100), lv_font_get_line_height(L.f.small));
  }
  S.refreshBtn = lv_button_create(bot);
  lv_obj_set_size(S.refreshBtn, btnW, L.bottom - 2 * L.pad - 2);
  lv_obj_align(S.refreshBtn, LV_ALIGN_RIGHT_MID, -L.pad, 0);
  lv_obj_set_style_bg_color(S.refreshBtn, c(kAccent), 0);
  lv_obj_set_style_bg_color(S.refreshBtn, c(0x2A3440), LV_STATE_DISABLED);
  lv_obj_set_style_radius(S.refreshBtn, 6, 0);
  lv_obj_set_style_shadow_width(S.refreshBtn, 0, 0);
  lv_obj_set_style_pad_all(S.refreshBtn, 0, 0);
  lv_obj_t* rl = lv_label_create(S.refreshBtn);
  lv_obj_set_style_text_font(rl, L.f.body, 0);
  lv_label_set_text(rl, LV_SYMBOL_REFRESH " Refresh");
  if (L.portrait) lv_label_set_text(rl, LV_SYMBOL_REFRESH " Now");
  lv_obj_center(rl);
  lv_obj_add_event_cb(S.refreshBtn, onRefresh, LV_EVENT_CLICKED, nullptr);
}

StationRow makeRow(int rowH, size_t index) {
  const Layout& L = S.L;
  StationRow r;
  r.row = plain(S.stationArea);
  lv_obj_set_size(r.row, lv_pct(100), rowH);
  lv_obj_set_style_bg_color(r.row, c(kRow), 0);
  lv_obj_set_style_bg_color(r.row, c(0x2A3440), LV_STATE_PRESSED);
  lv_obj_add_event_cb(r.row, onStation, LV_EVENT_CLICKED, reinterpret_cast<void*>(index));
  lv_obj_set_style_bg_opa(r.row, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(r.row, 6, 0);
  lv_obj_set_style_pad_all(r.row, L.pad, 0);
  lv_obj_set_style_pad_column(r.row, L.pad + 2, 0);
  lv_obj_set_flex_flow(r.row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(r.row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  r.badge = plain(r.row);
  lv_obj_set_clickable(r.badge, false);  // the whole row is one button
  lv_obj_set_size(r.badge, L.badgeW, std::min(rowH - 2 * L.pad, L.portrait ? 44 : 36));
  lv_obj_set_style_radius(r.badge, 5, 0);
  lv_obj_set_style_bg_opa(r.badge, LV_OPA_COVER, 0);
  r.badgeLabel = label(r.badge, L.f.small, 0xFFFFFF, "");
  lv_obj_center(r.badgeLabel);

  // Last 24 h in the row's bottom padding, under the badge and the text.
  r.strip = plain(r.row);
  lv_obj_set_clickable(r.strip, false);
  lv_obj_set_ignore_layout(r.strip, true);
  lv_obj_set_size(r.strip, lv_pct(100), std::min(5, L.pad - 1));
  lv_obj_align(r.strip, LV_ALIGN_BOTTOM_MID, 0, L.pad - 1);
  lv_obj_add_event_cb(r.strip, onStripDraw, LV_EVENT_DRAW_MAIN, reinterpret_cast<void*>(index));
  lv_obj_set_hidden(r.strip, true);

  lv_obj_t* col = plain(r.row);
  lv_obj_set_clickable(col, false);
  lv_obj_set_height(col, lv_pct(100));
  lv_obj_set_flex_grow(col, 1);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(col, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(col, 1, 0);
  // Call sign, and at its right how long the station has been in this state.
  lv_obj_t* head = plain(col);
  lv_obj_set_clickable(head, false);
  lv_obj_set_size(head, lv_pct(100), lv_font_get_line_height(L.f.call));
  lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_column(head, L.pad, 0);
  r.call = label(head, L.f.call, kText, "");
  lv_obj_set_width(r.call, 1);  // grows into what the age leaves, never past it
  lv_obj_set_flex_grow(r.call, 1);
  lv_label_set_long_mode(r.call, LV_LABEL_LONG_DOT);
  // Portrait rows are too narrow for both: there the age leads the detail line.
  if (!L.portrait) {
    r.age = label(head, L.f.small, kMuted, "");
    lv_obj_set_hidden(r.age, true);
  }
  r.detail = label(col, L.f.small, kMuted, "");
  // Fixed height so every row lines up; portrait rows are tall enough for two lines.
  const int callH = lv_font_get_line_height(L.f.call);
  const int lineH = lv_font_get_line_height(L.f.small);
  const int avail = rowH - 2 * L.pad - callH - 1;
  const int lines = std::max(1, std::min(2, avail / lineH));
  lv_obj_set_size(r.detail, lv_pct(100), lines * lineH);
  lv_label_set_long_mode(r.detail, LV_LABEL_LONG_DOT);
  return r;
}

void setBadge(lv_obj_t* badge, lv_obj_t* text, const Station& st) {
  lv_obj_set_style_bg_color(badge, c(sdm::stateColor(st.state)), 0);
  lv_obj_set_style_text_color(text, c(sdm::stateTextColor(st.state)), 0);
  const bool raw = st.state == sdm::StationState::Unknown && !st.rawState.empty();
  setText(text, raw ? st.rawState.c_str() : sdm::stateLabel(st.state));
}

const char* stateName(const Station& st) {
  const bool raw = st.state == sdm::StationState::Unknown && !st.rawState.empty();
  return raw ? st.rawState.c_str() : sdm::stateLabel(st.state);
}

// "for 2 h", only once a change of state has been seen: before that the
// age is just how long the monitor has been running, the same on every row.
std::string stateAge(const Station& st, int64_t now) {
  if (st.since < 0 || now < 0 || !st.sinceExact) return "";
  return "for " + sdm::formatAge(static_cast<uint32_t>(std::max<int64_t>(0, now - st.since)));
}

std::string sinceText(const Station& st, int64_t now) {
  if (st.since < 0 || now < 0) return "Last 24 hours";
  const int64_t secs = std::max<int64_t>(0, now - st.since);
  const std::string age = sdm::formatAge(static_cast<uint32_t>(secs));
  const std::string name = stateName(st);
  if (!st.sinceExact) return name + " for at least " + age + " (since the monitor started)";
  if (secs < 20 * 3600 && !st.sinceClock.empty()) return name + " since " + st.sinceClock + " (" + age + ")";
  return name + " for " + age;
}

// "14:32  20:32Z"
std::string clockLine(const Model& m) {
  return m.clock + (m.clockUtc.empty() ? "" : "  " + m.clockUtc + "Z");
}

lv_obj_t* wrapLabel(lv_obj_t* parent, const lv_font_t* f, uint32_t color) {
  lv_obj_t* l = label(parent, f, color);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(l, lv_pct(100));
  return l;
}

void buildDetail(const Station& st) {
  const Layout& L = S.L;
  S.detail = screen();
  S.detailCall = st.call;
  S.detailUrl = st.dashboard;
  lv_obj_add_event_cb(S.detail, onDetailClosed, LV_EVENT_SCREEN_UNLOADED, nullptr);
  header(S.detail, st.call.c_str(), onBackToMain);

  // Text next to the QR code, or above it in portrait. Scrolls if it's long.
  lv_obj_t* body = lv_obj_create(S.detail);
  lv_obj_remove_style_all(body);
  lv_obj_set_size(body, L.w, L.h - L.top);
  lv_obj_set_pos(body, 0, L.top);
  lv_obj_set_scroll_dir(body, LV_DIR_VER);
  lv_obj_set_style_pad_all(body, 2 * L.pad, 0);
  lv_obj_set_style_pad_gap(body, 2 * L.pad, 0);
  lv_obj_set_flex_flow(body, L.portrait ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);

  lv_obj_t* col = plain(body);
  lv_obj_set_height(col, LV_SIZE_CONTENT);
  if (L.portrait) lv_obj_set_width(col, lv_pct(100));
  else lv_obj_set_flex_grow(col, 1);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(col, L.pad + 2, 0);

  lv_obj_t* top = plain(col);
  lv_obj_set_size(top, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(top, L.pad + 4, 0);
  S.detailBadge = plain(top);
  lv_obj_set_size(S.detailBadge, L.badgeW, lv_font_get_line_height(L.f.small) + 10);
  lv_obj_set_style_radius(S.detailBadge, 5, 0);
  lv_obj_set_style_bg_opa(S.detailBadge, LV_OPA_COVER, 0);
  S.detailBadgeLabel = label(S.detailBadge, L.f.small, 0xFFFFFF);
  lv_obj_center(S.detailBadgeLabel);
  S.detailLabel = label(top, L.f.body, kText);
  lv_obj_set_flex_grow(S.detailLabel, 1);
  lv_label_set_long_mode(S.detailLabel, LV_LABEL_LONG_WRAP);

  S.detailText = wrapLabel(col, L.f.body, kText);
  S.detailInfo = plain(col);
  lv_obj_set_size(S.detailInfo, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(S.detailInfo, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(S.detailInfo, 2, 0);

  S.detailHist = plain(col);
  lv_obj_set_size(S.detailHist, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(S.detailHist, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(S.detailHist, 3, 0);
  S.detailSince = wrapLabel(S.detailHist, L.f.small, kText);
  S.detailStrip = plain(S.detailHist);
  lv_obj_set_size(S.detailStrip, lv_pct(100), 2 * L.pad + 2);
  lv_obj_add_event_cb(S.detailStrip, onStripDraw, LV_EVENT_DRAW_MAIN, reinterpret_cast<void*>(kDetailStrip));
  lv_obj_t* ends = plain(S.detailHist);
  lv_obj_set_size(ends, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(ends, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(ends, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  label(ends, L.f.small, kMuted, "24 h ago");
  label(ends, L.f.small, kMuted, "now");
  lv_obj_set_hidden(S.detailHist, true);

  S.detailAge = wrapLabel(col, L.f.small, kMuted);

  if (!st.dashboard.empty()) {
    const int size = std::min(L.w, L.h) >= 400 ? 180 : std::min(L.w, L.h) >= 300 ? 140 : 112;
    lv_obj_t* qc = plain(body);
    lv_obj_set_size(qc, L.portrait ? lv_pct(100) : size, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(qc, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(qc, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(qc, L.pad, 0);
    lv_obj_t* qr = lv_qrcode_create(qc);
    lv_qrcode_set_size(qr, size);
    lv_qrcode_set_quiet_zone(qr, true);
    lv_qrcode_set_data(qr, st.dashboard.c_str());
    std::string shown = st.dashboard.substr(st.dashboard.find("//") + 2);
    if (!shown.empty() && shown.back() == '/') shown.pop_back();
    lv_obj_t* u = wrapLabel(qc, L.f.small, kMuted);
    lv_obj_set_style_text_align(u, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(u, shown.c_str());
  }
}

std::string infoValue(const sdm::StationInfo& i, int64_t now) {
  if (i.at < 0) return i.value;
  if (now < 0) return "time unknown";
  return sdm::formatAge(static_cast<uint32_t>(std::max<int64_t>(0, now - i.at))) + " ago";
}

void updateDetail(const Station& st, const Model& m) {
  const Layout& L = S.L;
  const bool trusted = m.haveData && !m.stale;
  setText(S.detailLabel, st.label.c_str());
  const std::string age = sdm::formatAge(m.lastOkAgeSec) + " ago";
  if (!trusted) {
    // Same rule as the main screen: old data never looks like a station state.
    lv_obj_set_style_bg_color(S.detailBadge, c(sdm::stateColor(sdm::StationState::Unknown)), 0);
    lv_obj_set_style_text_color(S.detailBadgeLabel, c(0xFFFFFF), 0);
    setText(S.detailBadgeLabel, "NO DATA");
    setText(S.detailText, ("Last good data " + age + (m.lastError.empty() ? "" : "\n" + m.lastError)).c_str());
    setText(S.detailAge, "");
    lv_obj_set_hidden(S.detailInfo, true);
    lv_obj_set_hidden(S.detailHist, true);
    return;
  }
  lv_obj_set_hidden(S.detailHist, st.history.empty());
  setText(S.detailSince, sinceText(st, m.nowEpoch).c_str());
  lv_obj_invalidate(S.detailStrip);
  setBadge(S.detailBadge, S.detailBadgeLabel, st);
  std::string text = st.detail;
  if (!st.reason.empty()) text += (text.empty() ? "Reason: " : "\nReason: ") + st.reason;
  setText(S.detailText, text.c_str());
  setText(S.detailAge, ("Updated " + age).c_str());
  lv_obj_set_hidden(S.detailInfo, st.info.empty());
  if (S.detailInfoLabels.size() != 2 * st.info.size()) {
    lv_obj_clean(S.detailInfo);
    S.detailInfoLabels.clear();
    for (size_t i = 0; i < st.info.size(); ++i) {
      S.detailInfoLabels.push_back(wrapLabel(S.detailInfo, L.f.small, kMuted));
      S.detailInfoLabels.push_back(wrapLabel(S.detailInfo, L.f.body, kText));
    }
  }
  for (size_t i = 0; i < st.info.size(); ++i) {
    setText(S.detailInfoLabels[2 * i], st.info[i].label.c_str());
    setText(S.detailInfoLabels[2 * i + 1], infoValue(st.info[i], m.nowEpoch).c_str());
  }
}

const Station* findStation(const Model& m, const std::string& call) {
  for (const auto& s : m.stations)
    if (s.call == call) return &s;
  return nullptr;
}

// One pixel column per share of the 24 h; a column covering several slots
// shows the worst, so a 5-minute outage never disappears on a narrow strip.
void drawHistory(lv_layer_t* layer, const lv_area_t& a, const std::vector<uint8_t>& h) {
  const int w = lv_area_get_width(&a);
  const int n = static_cast<int>(h.size());
  if (w <= 0 || n == 0) return;
  lv_draw_rect_dsc_t d;
  lv_draw_rect_dsc_init(&d);
  d.bg_opa = LV_OPA_COVER;
  auto colorAt = [&](int px) {
    const int from = px * n / w;
    const int to = std::max(from + 1, (px + 1) * n / w);
    uint8_t v = 0;
    for (int i = from; i < to && i < n; ++i) v = sdm::worseSlot(v, h[i]);
    return v == 0 ? kNoHistory : sdm::stateColor(static_cast<sdm::StationState>(v - 1));
  };
  int runStart = 0;
  uint32_t runColor = colorAt(0);
  for (int px = 1; px <= w; ++px) {
    const uint32_t col = px < w ? colorAt(px) : runColor + 1;  // force the last run out
    if (col == runColor) continue;
    const lv_area_t r = {a.x1 + runStart, a.y1, a.x1 + px - 1, a.y2};
    d.bg_color = c(runColor);
    lv_draw_rect(layer, &d, &r);
    runStart = px;
    runColor = col;
  }
}

void onStripDraw(lv_event_t* e) {
  const auto idx = reinterpret_cast<uintptr_t>(lv_event_get_user_data(e));
  const Station* st = idx == kDetailStrip ? findStation(S.model, S.detailCall)
                      : idx < S.model.stations.size() ? &S.model.stations[idx]
                                                      : nullptr;
  if (!st) return;
  lv_area_t a;
  lv_obj_get_coords(lv_event_get_current_target_obj(e), &a);
  drawHistory(lv_event_get_layer(e), a, st->history);
}

void buildSettings() {
  const Layout& L = S.L;
  S.settings = screen();
  header(S.settings, "Settings", onBackToMain);
  lv_obj_t* body = lv_obj_create(S.settings);
  lv_obj_remove_style_all(body);
  lv_obj_set_size(body, L.w, L.h - L.top);
  lv_obj_set_pos(body, 0, L.top);
  lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(body, L.pad + 4, 0);
  lv_obj_set_style_pad_row(body, L.pad + 2, 0);
  lv_obj_set_scroll_dir(body, LV_DIR_VER);
  lv_obj_set_style_pad_bottom(body, L.pad + 10, 0);
  lv_obj_set_style_width(body, 3, LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_color(body, c(kMuted), LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(body, LV_OPA_70, LV_PART_SCROLLBAR);
  lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_AUTO);
  const int contentW = L.w - 2 * (L.pad + 4);

  lv_obj_t* btns = plain(body);
  lv_obj_set_size(btns, lv_pct(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(btns, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_style_pad_column(btns, L.pad + 2, 0);
  lv_obj_set_style_pad_row(btns, L.pad + 2, 0);
  // One full-width button per row: side by side, the labels clip. Wide: buttons grow to fill each row.
  lv_obj_t* bs[6] = {textButton(btns, LV_SYMBOL_WIFI " Wi-Fi setup", L.f.body, onWifiSetup),
                     textButton(btns, LV_SYMBOL_SETTINGS " Display & timing", L.f.body, onTuningBtn),
                     textButton(btns, LV_SYMBOL_LOOP " Rotate", L.f.body, onRotate),
                     textButton(btns, LV_SYMBOL_EDIT " Calibrate touch", L.f.body, onCalibrate),
                     textButton(btns, LV_SYMBOL_SD_CARD " SD card", L.f.body, onSdCard),
                     textButton(btns, LV_SYMBOL_IMAGE " Preview screensaver", L.f.body, onPreviewSaver)};
  for (lv_obj_t* b : bs) lv_obj_set_width(b, lv_pct(100));

  S.settingsInfo = label(body, L.f.small, kText, "");
  lv_obj_set_width(S.settingsInfo, contentW);
  lv_label_set_long_mode(S.settingsInfo, LV_LABEL_LONG_WRAP);
  S.settingsErrors = label(body, L.f.small, kWarn, "");
  lv_obj_set_width(S.settingsErrors, contentW);
  lv_label_set_long_mode(S.settingsErrors, LV_LABEL_LONG_WRAP);
}

void buildWifi() {
  const Layout& L = S.L;
  S.wifi = screen();
  lv_obj_t* h = header(S.wifi, "Wi-Fi setup", onBackToMain);
  lv_obj_t* rs = iconButton(h, LV_SYMBOL_REFRESH, L.top - 6, onRescan);
  lv_obj_align(rs, LV_ALIGN_RIGHT_MID, -3, 0);
  S.wifiStatus = label(S.wifi, L.f.small, kMuted, "");
  lv_obj_set_pos(S.wifiStatus, L.pad + 4, L.top + 4);
  S.wifiList = listCreate(S.wifi);
  const int listTop = L.top + 22;
  lv_obj_set_size(S.wifiList, L.w, L.h - listTop);
  lv_obj_set_pos(S.wifiList, 0, listTop);
  lv_obj_set_style_pad_all(S.wifiList, L.pad, 0);

  // Password entry.
  S.pass = screen();
  lv_obj_t* ph = header(S.pass, "Password", onBackToWifi, &S.passTitle);
  lv_obj_t* eye = iconButton(ph, LV_SYMBOL_EYE_OPEN, L.top - 6, onShowPass);
  lv_obj_align(eye, LV_ALIGN_RIGHT_MID, -3, 0);
  S.passTa = lv_textarea_create(S.pass);
  lv_textarea_set_one_line(S.passTa, true);
  lv_textarea_set_password_mode(S.passTa, true);
  lv_textarea_set_max_length(S.passTa, 63);
  lv_textarea_set_placeholder_text(S.passTa, "Wi-Fi password");
  const int taH = L.f.body == &lv_font_montserrat_14 ? 36 : 48;
  lv_obj_set_size(S.passTa, L.w - 2 * L.pad, taH);
  lv_obj_set_pos(S.passTa, L.pad, L.top + L.pad);
  S.passKb = lv_keyboard_create(S.pass);
  lv_obj_set_size(S.passKb, L.w, L.h - L.top - taH - 2 * L.pad);
  lv_obj_align(S.passKb, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_keyboard_set_textarea(S.passKb, S.passTa);
  lv_obj_add_event_cb(S.passKb, onPassKb, LV_EVENT_READY, nullptr);
  lv_obj_add_event_cb(S.passKb, onPassKb, LV_EVENT_CANCEL, nullptr);

  // Connecting / result.
  S.connecting = screen();
  lv_obj_set_flex_flow(S.connecting, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(S.connecting, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(S.connecting, 12, 0);
  S.connectingSpinner = lv_spinner_create(S.connecting);
  lv_obj_set_size(S.connectingSpinner, 48, 48);
  S.connectingText = label(S.connecting, L.f.body, kText, "");
  lv_label_set_long_mode(S.connectingText, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(S.connectingText, L.w - 24);
  lv_obj_set_style_text_align(S.connectingText, LV_TEXT_ALIGN_CENTER, 0);
  S.connectingBtn = textButton(S.connecting, "OK", L.f.body, onConnectDone);
  lv_obj_set_width(S.connectingBtn, 100);
  lv_obj_set_style_bg_color(S.connectingBtn, c(kAccent), 0);
  lv_obj_set_hidden(S.connectingBtn, true);
}

void buildCalibration() {
  const Layout& L = S.L;
  S.cal = screen();
  lv_obj_set_style_bg_color(S.cal, c(0x000000), 0);
  S.calText = label(S.cal, L.f.body, kText, "");
  lv_obj_set_width(S.calText, L.w - 40);
  lv_label_set_long_mode(S.calText, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(S.calText, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(S.calText, LV_ALIGN_CENTER, 0, 0);
  S.calRawLabel = label(S.cal, L.f.small, kMuted, "raw: -");
  lv_obj_align(S.calRawLabel, LV_ALIGN_BOTTOM_MID, 0, -6);
  // Crosshair: two thin bars and a ring.
  S.calTarget = plain(S.cal);
  lv_obj_set_size(S.calTarget, 31, 31);
  lv_obj_t* hbar = plain(S.calTarget);
  lv_obj_set_size(hbar, 31, 3);
  lv_obj_align(hbar, LV_ALIGN_CENTER, 0, 0);
  lv_obj_t* vbar = plain(S.calTarget);
  lv_obj_set_size(vbar, 3, 31);
  lv_obj_align(vbar, LV_ALIGN_CENTER, 0, 0);
  for (lv_obj_t* o : {hbar, vbar}) {
    lv_obj_set_style_bg_color(o, c(0xFF4040), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  }
  lv_obj_t* ring = plain(S.calTarget);
  lv_obj_set_size(ring, 17, 17);
  lv_obj_align(ring, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_border_color(ring, c(0xFFFFFF), 0);
  lv_obj_set_style_border_width(ring, 2, 0);
  lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
}

void buildSd() {
  const Layout& L = S.L;
  S.sd = screen();
  lv_obj_t* h = header(S.sd, "SD card", onBackToMain);
  lv_obj_t* rs = iconButton(h, LV_SYMBOL_REFRESH, L.top - 6, onSdRefresh);
  lv_obj_align(rs, LV_ALIGN_RIGHT_MID, -3, 0);
  lv_obj_t* body = lv_obj_create(S.sd);
  lv_obj_remove_style_all(body);
  lv_obj_set_size(body, L.w, L.h - L.top);
  lv_obj_set_pos(body, 0, L.top);
  lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(body, L.pad + 4, 0);
  lv_obj_set_style_pad_row(body, L.pad + 4, 0);
  lv_obj_set_scroll_dir(body, LV_DIR_VER);
  const int contentW = L.w - 2 * (L.pad + 4);
  S.sdInfo = label(body, L.f.body, kText, "Reading card...");
  lv_obj_set_width(S.sdInfo, contentW);
  lv_label_set_long_mode(S.sdInfo, LV_LABEL_LONG_WRAP);
  S.sdResult = label(body, L.f.small, kText, "");
  lv_obj_set_width(S.sdResult, contentW);
  lv_label_set_long_mode(S.sdResult, LV_LABEL_LONG_WRAP);
  S.sdFormatBtn = textButton(body, LV_SYMBOL_TRASH " Format SD card", L.f.body, onFormatBtn);
  lv_obj_set_width(S.sdFormatBtn, lv_pct(100));
  lv_obj_set_style_bg_color(S.sdFormatBtn, c(0x5A1E1E), 0);
  lv_obj_set_style_bg_color(S.sdFormatBtn, c(0x2A3440), LV_STATE_DISABLED);
  S.sdNote = label(body, L.f.small, kMuted, "");
  lv_obj_set_width(S.sdNote, contentW);
  lv_label_set_long_mode(S.sdNote, LV_LABEL_LONG_WRAP);

  // Confirmation modal: dimmed full-screen overlay + centred panel.
  S.sdModal = plain(S.sd);
  lv_obj_set_size(S.sdModal, L.w, L.h);
  lv_obj_set_style_bg_color(S.sdModal, c(0x000000), 0);
  lv_obj_set_style_bg_opa(S.sdModal, LV_OPA_70, 0);
  lv_obj_set_clickable(S.sdModal, true);
  lv_obj_add_event_cb(S.sdModal, onModalOverlay, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* panel = plain(S.sdModal);
  lv_obj_set_size(panel, std::min(L.w - 12, 360), LV_SIZE_CONTENT);
  lv_obj_center(panel);
  lv_obj_set_style_bg_color(panel, c(0x22262B), 0);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(panel, c(kBad), 0);
  lv_obj_set_style_border_width(panel, 2, 0);
  lv_obj_set_style_radius(panel, 8, 0);
  lv_obj_set_style_pad_all(panel, L.pad + 4, 0);
  lv_obj_set_style_pad_row(panel, L.pad + 2, 0);
  lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_clickable(panel, true);
  lv_obj_add_event_cb(panel, onModalActivity, LV_EVENT_PRESSED, nullptr);
  const int panelW = std::min(L.w - 12, 360) - 2 * (L.pad + 4) - 4;
  lv_obj_t* title = label(panel, L.f.body, kWarn, LV_SYMBOL_WARNING " Erase everything on this SD card?");
  lv_obj_set_width(title, panelW);
  lv_label_set_long_mode(title, LV_LABEL_LONG_WRAP);
  S.sdModalText = label(panel, L.f.small, kText, "");
  lv_obj_set_width(S.sdModalText, panelW);
  lv_label_set_long_mode(S.sdModalText, LV_LABEL_LONG_WRAP);
  S.sdHoldBar = lv_bar_create(panel);
  lv_obj_set_size(S.sdHoldBar, panelW, 6);
  lv_bar_set_range(S.sdHoldBar, 0, 100);
  lv_obj_set_style_bg_color(S.sdHoldBar, c(0x3A444F), LV_PART_MAIN);
  lv_obj_set_style_bg_color(S.sdHoldBar, c(kBad), LV_PART_INDICATOR);
  lv_obj_t* row = plain(panel);
  lv_obj_set_size(row, panelW, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(row, L.pad + 4, 0);
  // Cancel first, larger and safe-coloured: the default choice.
  lv_obj_t* cancel = textButton(row, "Cancel", L.f.body, onModalCancel);
  lv_obj_set_flex_grow(cancel, 1);
  lv_obj_set_style_bg_color(cancel, c(kAccent), 0);
  lv_obj_t* erase = lv_button_create(row);
  lv_obj_set_flex_grow(erase, 1);
  lv_obj_set_height(erase, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_ver(erase, 6, 0);
  lv_obj_set_style_bg_color(erase, c(kBad), 0);
  lv_obj_set_style_radius(erase, 6, 0);
  lv_obj_set_style_shadow_width(erase, 0, 0);
  lv_obj_set_style_pad_hor(erase, 2, 0);
  S.sdHoldLabel = label(erase, L.f.small, 0xFFFFFF, "Hold to erase");
  lv_obj_set_width(S.sdHoldLabel, lv_pct(100));
  lv_label_set_long_mode(S.sdHoldLabel, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(S.sdHoldLabel, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(S.sdHoldLabel);
  lv_obj_add_event_cb(erase, onEraseHold, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(erase, onEraseHold, LV_EVENT_RELEASED, nullptr);
  lv_obj_add_event_cb(erase, onEraseHold, LV_EVENT_PRESS_LOST, nullptr);
  lv_obj_set_hidden(S.sdModal, true);

  // Busy screen: no buttons, so input is ignored until the format finishes.
  S.sdBusy = screen();
  lv_obj_set_flex_flow(S.sdBusy, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(S.sdBusy, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(S.sdBusy, 12, 0);
  lv_obj_t* sp = lv_spinner_create(S.sdBusy);
  lv_obj_set_size(sp, 48, 48);
  lv_obj_t* bt = label(S.sdBusy, L.f.body, kText, "Formatting the SD card...\nDon't remove the card or the power.");
  lv_obj_set_width(bt, L.w - 24);
  lv_label_set_long_mode(bt, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(bt, LV_TEXT_ALIGN_CENTER, 0);

  if (!S.sdTimer) S.sdTimer = lv_timer_create(sdTimerCb, 50, nullptr);
}

// ---- screensaver ---------------------------------------------------------------

constexpr uint32_t kSaverFrameMs = 33;
constexpr uint32_t kRefreshStepMs = 4000;
// Panel refresh: full-screen colours, with the backlight off.
constexpr uint32_t kRefreshColors[] = {0xFFFFFF, 0x000000, 0xFF0000, 0x00FF00, 0x0000FF, 0x808080};
constexpr int kRefreshCount = sizeof kRefreshColors / sizeof kRefreshColors[0];
// Border colours the bouncing block steps through, one per bounce.
constexpr uint32_t kBounceColors[] = {0x3D8BFD, 0x4CC26A, 0xE0A000, 0xD94FD6, 0x30C8D8, 0xF06A3C};
constexpr int kBounceCount = sizeof kBounceColors / sizeof kBounceColors[0];

float rnd() {  // xorshift32, 0..1
  uint32_t& x = S.sv.rng;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  return static_cast<float>(x >> 8) / 16777216.0f;
}

float rndSign() { return rnd() < 0.5f ? -1.0f : 1.0f; }

bool areaEmpty(const lv_area_t& a) { return a.x2 < a.x1 || a.y2 < a.y1; }

// Whatever loads another screen, the saver is freed.
void onSaverClosed(lv_event_t*) {
  if (!S.saver) return;
  if (S.saverTimer) lv_timer_delete(S.saverTimer);
  S.saverTimer = nullptr;
  lv_obj_delete_async(S.saver);
  S.saver = nullptr;
  S.sv.block = S.sv.blockClock = S.sv.blockList = S.sv.art = nullptr;
}

// Bounce: the block shows the clock and each station's state, so a glance at
// the saver still answers "is everything on the air?".
void saverFillBlock() {
  SaverState& v = S.sv;
  if (!v.block) return;
  const Layout& L = S.L;
  const Model& m = S.model;
  setText(v.blockClock, clockLine(m).c_str());
  const bool noData = !S.haveModel || !m.haveData || m.stale;
  const uint32_t n = noData ? 1 : static_cast<uint32_t>(m.stations.size());
  if (lv_obj_get_child_count(v.blockList) != n) {
    lv_obj_clean(v.blockList);
    const int dot = lv_font_get_line_height(L.f.small) - 4;
    for (uint32_t i = 0; i < n; ++i) {
      lv_obj_t* row = plain(v.blockList);
      lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
      lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
      lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
      lv_obj_set_style_pad_column(row, 6, 0);
      lv_obj_t* d = plain(row);
      lv_obj_set_size(d, dot, dot);
      lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
      lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
      label(row, L.f.body, kText);
      label(row, L.f.small, kMuted);
    }
  }
  for (uint32_t i = 0; i < n; ++i) {
    lv_obj_t* row = lv_obj_get_child(v.blockList, static_cast<int32_t>(i));
    lv_obj_t* d = lv_obj_get_child(row, 0);
    lv_obj_t* call = lv_obj_get_child(row, 1);
    lv_obj_t* state = lv_obj_get_child(row, 2);
    if (noData) {
      lv_obj_set_style_bg_color(d, c(kWarn), 0);
      setText(call, "NO DATA");
      setText(state, "");
      continue;
    }
    const Station& st = m.stations[i];
    const uint32_t col = sdm::stateColor(st.state);
    lv_obj_set_style_bg_color(d, c(col), 0);
    lv_obj_set_style_text_color(state, c(col), 0);
    setText(call, st.call.c_str());
    const bool raw = st.state == sdm::StationState::Unknown && !st.rawState.empty();
    setText(state, raw ? st.rawState.c_str() : sdm::stateLabel(st.state));
  }
}

void buildBounce() {
  const Layout& L = S.L;
  SaverState& v = S.sv;
  v.block = plain(S.saver);
  lv_obj_set_size(v.block, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(v.block, c(kBar), 0);
  lv_obj_set_style_bg_opa(v.block, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(v.block, 10, 0);
  lv_obj_set_style_border_width(v.block, 2, 0);
  lv_obj_set_style_border_color(v.block, c(kBounceColors[0]), 0);
  lv_obj_set_style_pad_all(v.block, L.pad + 6, 0);
  lv_obj_set_flex_flow(v.block, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(v.block, L.pad, 0);
  lv_obj_t* top = plain(v.block);
  lv_obj_set_size(top, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(top, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_column(top, 10, 0);
  label(top, L.f.call, kText, "WA0RC");
  v.blockClock = label(top, L.f.body, kMuted, "");
  v.blockList = plain(v.block);
  lv_obj_set_size(v.blockList, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(v.blockList, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(v.blockList, 3, 0);
  saverFillBlock();
  lv_obj_update_layout(S.saver);
  const float speed = static_cast<float>(std::max(L.w, L.h)) / 9.0f;  // px/s
  v.vx = speed * rndSign();
  v.vy = speed * 0.75f * rndSign();
  v.bx = rnd() * static_cast<float>(std::max<int32_t>(0, L.w - lv_obj_get_width(v.block)));
  v.by = rnd() * static_cast<float>(std::max<int32_t>(0, L.h - lv_obj_get_height(v.block)));
  lv_obj_set_pos(v.block, static_cast<int32_t>(v.bx), static_cast<int32_t>(v.by));
}

void tickBounce(float dt) {
  const Layout& L = S.L;
  SaverState& v = S.sv;
  v.bx += v.vx * dt;
  v.by += v.vy * dt;
  const float maxX = static_cast<float>(std::max<int32_t>(0, L.w - lv_obj_get_width(v.block)));
  const float maxY = static_cast<float>(std::max<int32_t>(0, L.h - lv_obj_get_height(v.block)));
  bool hit = false;
  if (v.bx < 0) { v.bx = 0; v.vx = std::fabs(v.vx); hit = true; }
  if (v.bx > maxX) { v.bx = maxX; v.vx = -std::fabs(v.vx); hit = true; }
  if (v.by < 0) { v.by = 0; v.vy = std::fabs(v.vy); hit = true; }
  if (v.by > maxY) { v.by = maxY; v.vy = -std::fabs(v.vy); hit = true; }
  if (hit) lv_obj_set_style_border_color(v.block, c(kBounceColors[++v.bounces % kBounceCount]), 0);
  lv_obj_set_pos(v.block, static_cast<int32_t>(v.bx), static_cast<int32_t>(v.by));
}

// Stars: flying through a starfield. Each star is a 1-3 px square; only the
// squares that moved are redrawn.
void starSpawn(Star& s, bool anyDepth) {
  s.x = rnd() * 2 - 1;
  s.y = rnd() * 2 - 1;
  s.z = anyDepth ? 0.15f + 0.85f * rnd() : 1.0f;
}

bool starArea(const Star& s, lv_area_t& a) {
  const Layout& L = S.L;
  const float k = 0.5f * static_cast<float>(std::min(L.w, L.h));
  const int32_t x = static_cast<int32_t>(0.5f * L.w + s.x / s.z * k);
  const int32_t y = static_cast<int32_t>(0.5f * L.h + s.y / s.z * k);
  const int32_t size = s.z < 0.3f ? 3 : (s.z < 0.6f ? 2 : 1);
  a = {x, y, x + size - 1, y + size - 1};
  return a.x2 >= 0 && a.y2 >= 0 && a.x1 < L.w && a.y1 < L.h;
}

void tickStars(float dt) {
  SaverState& v = S.sv;
  for (Star& s : v.stars) {
    s.z -= dt * 0.3f;
    lv_area_t a;
    bool jumped = false;
    if (s.z < 0.05f || !starArea(s, a)) {
      starSpawn(s, false);
      starArea(s, a);
      jumped = true;
    }
    if (areaEmpty(s.drawn) || jumped) {
      if (!areaEmpty(s.drawn)) lv_obj_invalidate_area(v.art, &s.drawn);
      lv_obj_invalidate_area(v.art, &a);
    } else {
      // Old and new spot in one area: at most one per star.
      lv_area_t u = {std::min(a.x1, s.drawn.x1), std::min(a.y1, s.drawn.y1), std::max(a.x2, s.drawn.x2),
                     std::max(a.y2, s.drawn.y2)};
      lv_obj_invalidate_area(v.art, &u);
    }
    s.drawn = a;
  }
}

// Mystify: two quadrilaterals whose corners bounce off the edges, each drawn
// with a fading trail of its last few outlines, slowly changing colour.
void buildMystify() {
  const Layout& L = S.L;
  SaverState& v = S.sv;
  const float speed = static_cast<float>(std::max(L.w, L.h)) / 4.0f;
  for (Poly& p : v.polys) {
    for (int i = 0; i < 4; ++i) {
      p.x[i] = rnd() * (L.w - 1);
      p.y[i] = rnd() * (L.h - 1);
      p.vx[i] = speed * (0.4f + 0.6f * rnd()) * rndSign();
      p.vy[i] = speed * (0.4f + 0.6f * rnd()) * rndSign();
      p.trail[kTrail - 1][i] = {static_cast<int32_t>(p.x[i]), static_cast<int32_t>(p.y[i])};
    }
    p.filled = 1;
  }
  v.hue = rnd() * 360;
}

void tickMystify(float dt) {
  const Layout& L = S.L;
  SaverState& v = S.sv;
  const float maxX = static_cast<float>(L.w - 1), maxY = static_cast<float>(L.h - 1);
  for (Poly& p : v.polys) {
    for (int i = 0; i < 4; ++i) {
      p.x[i] += p.vx[i] * dt;
      p.y[i] += p.vy[i] * dt;
      if (p.x[i] < 0) { p.x[i] = 0; p.vx[i] = std::fabs(p.vx[i]); }
      if (p.x[i] > maxX) { p.x[i] = maxX; p.vx[i] = -std::fabs(p.vx[i]); }
      if (p.y[i] < 0) { p.y[i] = 0; p.vy[i] = std::fabs(p.vy[i]); }
      if (p.y[i] > maxY) { p.y[i] = maxY; p.vy[i] = -std::fabs(p.vy[i]); }
    }
  }
  v.hue += dt * 20;
  if (v.hue >= 360) v.hue -= 360;
  // A new outline every 90 ms; redrawing only then keeps the CPU mostly idle.
  v.sinceTrail += dt;
  if (v.sinceTrail < 0.09f) return;
  v.sinceTrail = 0;
  for (Poly& p : v.polys) {
    for (int t = 0; t < kTrail - 1; ++t)
      for (int i = 0; i < 4; ++i) p.trail[t][i] = p.trail[t + 1][i];
    for (int i = 0; i < 4; ++i) p.trail[kTrail - 1][i] = {static_cast<int32_t>(p.x[i]), static_cast<int32_t>(p.y[i])};
    p.filled = std::min(p.filled + 1, kTrail);
  }
  lv_obj_invalidate(v.art);
}

void onArtDraw(lv_event_t* e) {
  lv_layer_t* layer = lv_event_get_layer(e);
  const SaverState& v = S.sv;
  if (v.kind == Saver::Stars) {
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_opa = LV_OPA_COVER;
    for (const Star& s : v.stars) {
      if (areaEmpty(s.drawn)) continue;
      const uint8_t g = static_cast<uint8_t>(255 - s.z * 135);  // nearer = brighter
      d.bg_color = lv_color_make(g, g, g);
      lv_draw_rect(layer, &d, &s.drawn);
    }
    return;
  }
  lv_draw_line_dsc_t d;
  lv_draw_line_dsc_init(&d);
  d.width = 2;
  for (int k = 0; k < kPolys; ++k) {
    const Poly& p = v.polys[k];
    d.color = lv_color_hsv_to_rgb(static_cast<uint16_t>(static_cast<int>(v.hue) + k * 150) % 360, 90, 100);
    const int first = kTrail - p.filled;
    for (int t = first; t < kTrail; ++t) {
      d.opa = static_cast<lv_opa_t>(LV_OPA_COVER * (t - first + 1) / p.filled);
      for (int i = 0; i < 4; ++i) {
        d.p1 = p.trail[t][i];
        d.p2 = p.trail[t][(i + 1) % 4];
        lv_draw_line(layer, &d);
      }
    }
  }
}

void saverTimerCb(lv_timer_t*) {
  SaverState& v = S.sv;
  const uint32_t now = lv_tick_get();
  float dt = static_cast<float>(now - v.lastMs) / 1000.0f;
  v.lastMs = now;
  if (dt > 0.2f) dt = 0.2f;  // after a stall (a fetch, a slow flush) don't jump
  switch (v.kind) {
    case Saver::Bounce: tickBounce(dt); break;
    case Saver::Stars: tickStars(dt); break;
    case Saver::Mystify: tickMystify(dt); break;
    case Saver::PanelRefresh:
      if (now - v.stepMs >= kRefreshStepMs) {
        v.stepMs = now;
        v.step = (v.step + 1) % kRefreshCount;
        lv_obj_set_style_bg_color(S.saver, c(kRefreshColors[v.step]), 0);
      }
      break;
  }
}

void buildAll(int w, int h) {
  S.L = makeLayout(w, h);
  buildMain();
  buildSettings();
  buildWifi();
  buildCalibration();
  buildSd();
}

void deleteAll() {
  S.gate.close();
  for (lv_obj_t** o : {&S.main, &S.settings, &S.wifi, &S.pass, &S.connecting, &S.cal, &S.sd, &S.sdBusy}) {
    if (*o) lv_obj_delete(*o);
    *o = nullptr;
  }
  S.rows.clear();
}

void setCalStep(int step) {
  const Layout& L = S.L;
  S.calStep = step;
  // Targets 12% in from the corners: top-left, top-right, bottom-left.
  const int mx = L.w * 12 / 100, my = L.h * 12 / 100;
  const sdm::Pt pts[3] = {{float(mx), float(my)}, {float(L.w - 1 - mx), float(my)}, {float(mx), float(L.h - 1 - my)}};
  S.calDisp[step] = pts[step];
  lv_obj_set_pos(S.calTarget, int(pts[step].x) - 15, int(pts[step].y) - 15);
  char b[96];
  std::snprintf(b, sizeof b, "Touch calibration\nTap the center of the red cross (%d of 3)", step + 1);
  lv_label_set_text(S.calText, b);
}

std::string wifiLine(const Model& m) {
  switch (m.wifi) {
    case WifiState::Connected: return m.ssid;
    case WifiState::Connecting: return m.ssid.empty() ? "Connecting..." : "Connecting " + m.ssid;
    case WifiState::Disconnected: return "Wi-Fi lost";
    default: return "No Wi-Fi";
  }
}

}  // namespace

// ---- public API ------------------------------------------------------------------

void init(int w, int h, int nativeW, int nativeH, int rotation, Callbacks cb) {
  S.cb = std::move(cb);
  S.nativeW = nativeW;
  S.nativeH = nativeH;
  S.rotation = rotation;
  lv_display_t* d = lv_display_get_default();
  lv_theme_t* th = lv_theme_default_init(d, c(kAccent), c(kWarn), true, &lv_font_montserrat_14);
  lv_display_set_theme(d, th);
  buildAll(w, h);
  lv_screen_load(S.main);
}

void rebuild(int w, int h, int rotation) {
  S.rotation = rotation;
  lv_obj_t* tmp = screen();  // something must stay loaded while we delete
  lv_screen_load(tmp);
  deleteAll();
  buildAll(w, h);
  lv_screen_load(S.main);
  lv_obj_delete(tmp);
  if (S.haveModel) {
    Model m = S.model;
    S.haveModel = false;
    update(m);
  }
}

void update(const Model& m) {
  const Layout& L = S.L;
  const bool rowsChanged = !S.haveModel || m.stations.size() != S.model.stations.size();
  S.model = m;
  S.haveModel = true;

  // Top bar.
  setText(S.clock, m.clock.c_str());
  setText(S.utc, m.clockUtc.empty() ? "" : (m.clockUtc + "Z").c_str());
  // The network's name is under Settings; here only trouble is spelled out,
  // in the title's place: the bar has no room for both next to two clocks.
  const bool trouble = m.wifi != WifiState::Connected;
  setText(S.ssid, trouble ? wifiLine(m).c_str() : "");
  lv_obj_set_hidden(S.title, L.portrait || trouble);
  const int bars = m.wifi == WifiState::Connected ? sdm::rssiBars(m.rssi) : 0;
  const uint32_t barOn = bars >= 2 ? 0x4CC26A : kWarn;
  for (int i = 0; i < 4; ++i) lv_obj_set_style_bg_color(S.bars[i], c(i < bars ? barOn : 0x3A444F), 0);
  lv_obj_set_style_text_color(S.wifiIcon, c(m.wifi == WifiState::Connected ? kText : kBad), 0);
  if (m.configErrors.empty()) lv_obj_set_hidden(S.warn, true);
  else lv_obj_set_hidden(S.warn, false);

  // Stations.
  if (rowsChanged) {
    lv_obj_clean(S.stationArea);
    S.rows.clear();
    const int n = std::max<int>(1, static_cast<int>(m.stations.size()));
    const int areaH = L.h - L.top - L.bottom - 2 * L.pad;
    const int rowH = (areaH - (n - 1) * L.pad) / n;
    for (size_t i = 0; i < m.stations.size(); ++i) S.rows.push_back(makeRow(rowH, i));
  }
  for (size_t i = 0; i < m.stations.size() && i < S.rows.size(); ++i) {
    const Station& st = m.stations[i];
    StationRow& r = S.rows[i];
    setBadge(r.badge, r.badgeLabel, st);
    const std::string age = stateAge(st, m.nowEpoch);
    if (r.age) {
      setText(r.age, age.c_str());
      lv_obj_set_hidden(r.age, age.empty());
    }
    lv_obj_set_hidden(r.strip, st.history.empty());
    lv_obj_invalidate(r.strip);
    setText(r.call, st.call.c_str());
    std::string sub = st.label;
    if (!st.detail.empty()) sub += sub.empty() ? st.detail : " - " + st.detail;
    if (!r.age && !age.empty()) sub = sub.empty() ? age : age + " - " + sub;
    setText(r.detail, sub.c_str());
  }

  if (S.sv.block) saverFillBlock();

  // Station detail, if open.
  if (S.detail) {
    const Station* st = findStation(m, S.detailCall);
    if (!st) showMain();  // no longer in the feed
    else if (st->dashboard != S.detailUrl) showStation(std::string(S.detailCall));  // new QR code
    else updateDetail(*st, m);
  }

  // Overlay: shown when the data can't be trusted.
  if (m.haveData && !m.stale) {
    lv_obj_set_hidden(S.overlay, true);
  } else {
    lv_obj_set_hidden(S.overlay, false);
    std::string text;
    if (m.wifi == WifiState::NotConfigured) {
      setText(S.overlayTitle, "Set up Wi-Fi");
      text = "Tap " LV_SYMBOL_SETTINGS " then Wi-Fi setup.";
    } else if (!m.haveData && m.wifi != WifiState::Connected) {
      setText(S.overlayTitle, "NO DATA");
      text = "Waiting for Wi-Fi";
    } else if (!m.haveData && m.fetching) {
      setText(S.overlayTitle, "Loading...");
      text = "Fetching station status";
    } else {
      setText(S.overlayTitle, "NO DATA");
      text = m.haveData ? "Last good data " + sdm::formatAge(m.lastOkAgeSec) + " ago"
                        : "No station data yet";
      if (!m.lastError.empty()) text += "\n" + m.lastError;
    }
    setText(S.overlayText, text.c_str());
  }

  // Bottom bar.
  // Narrow layouts get shorter wording so each line fits without wrapping.
  const bool narrow = L.w < 340;  // all portrait CYD layouts but the 4.0" square
  const bool overlayShown = !(m.haveData && !m.stale);
  std::string up;
  if (!m.haveData) {
    up = "Not updated yet";
  } else if (!m.lastOkClock.empty() && !narrow) {
    up = "Updated " + m.lastOkClock + " (" + sdm::formatAge(m.lastOkAgeSec) + " ago)";
  } else if (!m.lastOkClock.empty()) {
    up = "Updated " + m.lastOkClock;
  } else {
    up = "Updated " + sdm::formatAge(m.lastOkAgeSec) + " ago";
  }
  std::string nx;
  if (m.fetching) {
    nx = "Updating now...";
  } else if (m.wifi == WifiState::NotConfigured) {
    nx = "Waiting for Wi-Fi setup";
  } else if (m.wifi != WifiState::Connected) {
    nx = narrow ? "Waiting for Wi-Fi" : "Next update when Wi-Fi connects";
  } else if (m.failures > 0) {
    nx = (narrow ? "Retry " : "Retry in ") + sdm::formatCountdown(m.nextInSec);
    // The NO DATA panel already shows the error; don't repeat it here.
    if (!overlayShown && !m.lastError.empty()) nx += ": " + m.lastError;
  } else if (narrow && m.haveData) {
    nx = sdm::formatAge(m.lastOkAgeSec) + " ago, next " + sdm::formatCountdown(m.nextInSec);
  } else {
    nx = "Next update in " + sdm::formatCountdown(m.nextInSec);
  }
  setText(S.updated, up.c_str());
  setText(S.next, nx.c_str());
  lv_obj_set_style_text_color(S.next, c(m.failures > 0 ? kWarn : kMuted), 0);
  if (m.refreshAllowed && !m.fetching && m.wifi == WifiState::Connected)
    lv_obj_remove_state(S.refreshBtn, LV_STATE_DISABLED);
  else
    lv_obj_add_state(S.refreshBtn, LV_STATE_DISABLED);

  // Settings info.
  std::string info;
  info += "Wi-Fi: " + (m.wifi == WifiState::Connected ? m.ssid : wifiLine(m)) + "\n";
  if (m.wifi == WifiState::Connected) {
    info += "IP: " + m.ip + "   Signal: " + std::to_string(m.rssi) + " dBm\n";
  }
  info += "MAC: " + m.mac + "\n";
  info += "Screen on: " + m.scheduleText + "\n";
  info += "Config: " + m.configSource + "\n";
  info += "Firmware: " + m.version;
  setText(S.settingsInfo, info.c_str());
  std::string errs;
  for (const auto& e : m.configErrors) errs += LV_SYMBOL_WARNING " " + e + "\n";
  setText(S.settingsErrors, errs.c_str());

  // SD card screen.
  const sdm::SdStatus& sd = m.sd;
  std::string si;
  switch (sd.state) {
    case sdm::SdStatus::State::NoCard: si = "No SD card detected."; break;
    case sdm::SdStatus::State::Unreadable:
      si = "Card found (" + sd.cardType + ", " + sdm::formatBytes(sd.cardBytes) +
           ") but it can't be read.\nLikely exFAT (cards over 32 GB) or NTFS. Format it as FAT32 to use it.";
      break;
    default:
      si = "Card: " + sd.cardType + ", " + sdm::formatBytes(sd.cardBytes) + "\n";
      si += "Filesystem: " + (sd.fs.empty() ? std::string("FAT") : sd.fs) + "\n";
      si += "Used: " + sdm::formatBytes(sd.usedBytes) + " of " + sdm::formatBytes(sd.totalBytes) + "\n";
      si += "Files and folders: " + std::to_string(sd.entries) + (sd.entriesCapped ? "+" : "") + "\n";
      si += std::string("config.json: ") + (sd.hasConfig ? "present" : "missing");
  }
  setText(S.sdInfo, si.c_str());
  const std::string blocked = sdm::formatBlockedReason(sd);
  setText(S.sdNote, blocked.empty() ? "Formatting erases the card. Settings are kept." : blocked.c_str());
  if (blocked.empty() && !m.sdBusy) lv_obj_remove_state(S.sdFormatBtn, LV_STATE_DISABLED);
  else lv_obj_add_state(S.sdFormatBtn, LV_STATE_DISABLED);
}

void showMain() { lv_screen_load(S.main); }
void showSettings() { lv_screen_load(S.settings); }

void showStation(const std::string& call) {
  const Station* st = findStation(S.model, call);
  if (!st) return;
  if (S.detail) showMain();  // closes the open one first
  buildDetail(*st);
  updateDetail(*st, S.model);
  lv_screen_load(S.detail);
}

void showTuning() {
  if (S.tuning) return;
  S.tune = S.tuneStart = S.model.tuning;
  buildTuning();
  lv_screen_load(S.tuning);
}

void showWifiSetup() {
  lv_screen_load(S.wifi);
  onRescan(nullptr);
}

void showCalibration() {
  if (S.cb.calibrationStarted) S.cb.calibrationStarted();
  lv_screen_load(S.cal);
  setCalStep(0);
}

bool calibrating() { return S.calStep >= 0 && lv_screen_active() == S.cal; }

bool interacting() {
  lv_obj_t* a = lv_screen_active();
  return S.main && a != S.main && (!S.saver || a != S.saver);
}

void calibrationRaw(bool down, int rawX, int rawY) {
  if (!S.calRawLabel) return;
  char b[48];
  if (down) std::snprintf(b, sizeof b, "raw: x %d  y %d", rawX, rawY);
  else std::snprintf(b, sizeof b, "raw: not touched");
  setText(S.calRawLabel, b);
}

void calibrationTouch(float rawX, float rawY) {
  if (!calibrating()) return;
  // Raw readings are 12-bit; corner targets are ~1000+ apart. Closer than
  // ~250 means the same spot was tapped twice (or the reading is stuck).
  for (int i = 0; i < S.calStep; ++i) {
    if (sdm::rawDist2(rawX, rawY, S.calRaw[i].x, S.calRaw[i].y) < 250.0f * 250.0f) {
      char b[120];
      std::snprintf(b, sizeof b, "That tap matched tap %d.\nTap the center of the NEW red cross (%d of 3)", i + 1,
                    S.calStep + 1);
      lv_label_set_text(S.calText, b);
      return;
    }
  }
  S.calRaw[S.calStep] = {rawX, rawY};
  if (S.calStep < 2) {
    setCalStep(S.calStep + 1);
    return;
  }
  sdm::Pt native[3];
  for (int i = 0; i < 3; ++i)
    sdm::displayToNative(S.rotation, S.nativeW, S.nativeH, S.calDisp[i].x, S.calDisp[i].y, native[i].x, native[i].y);
  sdm::TouchCal cal = sdm::fitTouchCal(S.calRaw, native);
  if (!cal.valid) {
    setCalStep(0);
    lv_label_set_text(S.calText, "Those taps didn't fit (all in a line?). Again:\nTap the center of the red cross (1 of 3)");
    return;
  }
  S.calStep = -1;
  if (S.cb.calibrated) S.cb.calibrated(cal);
  showMain();
}

void showScanResults(const std::vector<ScanResult>& nets, const std::vector<std::string>& saved) {
  const Layout& L = S.L;
  lv_obj_clean(S.wifiList);
  S.listSsids.clear();
  S.listSsids.reserve(saved.size() + nets.size());
  if (!saved.empty()) {
    listAddText(S.wifiList, "Saved (tap " LV_SYMBOL_TRASH " to forget)");
    for (const auto& s : saved) {
      S.listSsids.push_back("p" + s);
      const uintptr_t idx = S.listSsids.size() - 1;
      lv_obj_t* b = listAddButton(S.wifiList, LV_SYMBOL_OK, s.c_str());
      lv_obj_t* del = iconButton(b, LV_SYMBOL_TRASH, L.top - 8, nullptr);
      lv_obj_set_ignore_layout(del, true);
      lv_obj_align(del, LV_ALIGN_RIGHT_MID, 0, 0);
      lv_obj_add_event_cb(del, onForget, LV_EVENT_CLICKED, reinterpret_cast<void*>(idx));
    }
  }
  listAddText(S.wifiList, "Networks in range");
  // Strongest first, one entry per SSID.
  std::vector<ScanResult> sorted = nets;
  std::sort(sorted.begin(), sorted.end(), [](const ScanResult& a, const ScanResult& b) { return a.rssi > b.rssi; });
  std::vector<std::string> seen;
  for (const auto& n : sorted) {
    if (n.ssid.empty() || std::find(seen.begin(), seen.end(), n.ssid) != seen.end()) continue;
    seen.push_back(n.ssid);
    S.listSsids.push_back(std::string(n.open ? "o" : "p") + n.ssid);
    const uintptr_t idx = S.listSsids.size() - 1;
    char text[64];
    const bool isSaved = std::find(saved.begin(), saved.end(), n.ssid) != saved.end();
    std::snprintf(text, sizeof text, "%s%s%s", n.ssid.c_str(), n.open ? " (open)" : "", isSaved ? " (saved)" : "");
    lv_obj_t* b = listAddButton(S.wifiList, LV_SYMBOL_WIFI, text);
    // Signal strength on the right, coloured like the top-bar bars.
    const int bars = sdm::rssiBars(n.rssi);
    char sig[16];
    std::snprintf(sig, sizeof sig, "%d dBm", n.rssi);
    label(b, L.f.small, bars >= 3 ? 0x4CC26A : (bars == 2 ? kMuted : kWarn), sig);
    lv_obj_add_event_cb(b, onNetwork, LV_EVENT_CLICKED, reinterpret_cast<void*>(idx));
  }
  char st[48];
  if (seen.empty()) std::snprintf(st, sizeof st, "No networks found. Tap " LV_SYMBOL_REFRESH " to scan again.");
  else std::snprintf(st, sizeof st, "%u networks found", static_cast<unsigned>(seen.size()));
  lv_label_set_text(S.wifiStatus, st);
}

void showConnectResult(bool ok, const std::string& message) {
  S.connectOk = ok;
  lv_obj_set_hidden(S.connectingSpinner, true);
  lv_obj_set_hidden(S.connectingBtn, false);
  lv_label_set_text(S.connectingText, message.c_str());
  lv_obj_set_style_text_color(S.connectingText, c(ok ? 0x4CC26A : kWarn), 0);
  if (lv_screen_active() != S.connecting) lv_screen_load(S.connecting);
}

void setShift(int dx, int dy) {
  S.shiftX = dx;
  S.shiftY = dy;
  if (S.body) lv_obj_set_pos(S.body, dx, dy);
}

void showSaver(Saver kind) {
  if (S.saver) showMain();  // closes the open one first
  SaverState& v = S.sv;
  const uint32_t rng = v.rng;
  v = SaverState();
  v.rng = rng;
  v.kind = kind;
  v.lastMs = v.stepMs = lv_tick_get();
  const Layout& L = S.L;
  S.saver = screen();
  lv_obj_set_style_bg_color(S.saver, c(kind == Saver::PanelRefresh ? kRefreshColors[0] : 0x000000), 0);
  lv_obj_add_event_cb(S.saver, onSaverClosed, LV_EVENT_SCREEN_UNLOADED, nullptr);
  if (kind == Saver::Bounce) {
    buildBounce();
  } else if (kind == Saver::Stars || kind == Saver::Mystify) {
    v.art = plain(S.saver);
    lv_obj_set_size(v.art, L.w, L.h);
    lv_obj_add_event_cb(v.art, onArtDraw, LV_EVENT_DRAW_MAIN, nullptr);
    if (kind == Saver::Stars)
      for (Star& s : v.stars) starSpawn(s, true);
    else
      buildMystify();
  }
  S.saverTimer = lv_timer_create(saverTimerCb, kSaverFrameMs, nullptr);
  lv_screen_load(S.saver);
}

void closeSaver() {
  if (saverActive()) showMain();
}

bool saverActive() { return S.saver && lv_screen_active() == S.saver; }

void debugShowPassword(const std::string& ssid) { openPassword(ssid); }

void showSdCard() {
  setText(S.sdResult, "");
  sdModalShow(false);
  lv_screen_load(S.sd);
  if (S.cb.sdRefresh) S.cb.sdRefresh();
}

void showSdBusy() {
  sdModalShow(false);
  lv_screen_load(S.sdBusy);
}

void showSdResult(bool ok, const std::string& message) {
  sdModalShow(false);
  lv_screen_load(S.sd);
  setText(S.sdResult, message.c_str());
  lv_obj_set_style_text_color(S.sdResult, c(ok ? 0x4CC26A : kWarn), 0);
}

void cancelSdModal() { sdModalShow(false); }
bool sdModalOpen() { return S.sdModal && !lv_obj_is_hidden(S.sdModal); }

void debugSdModal(float progress) {
  onFormatBtn(nullptr);
  S.debugProgress = progress;  // held until the modal closes
  sdTimerCb(nullptr);
}

}  // namespace ui
