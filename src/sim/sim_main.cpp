// Host-side renderer: draws the real UI with fake data and writes one PPM per
// scene at every CYD resolution (240x320, 320x480, 480x480, both orientations),
// so layouts can be checked (and shown in PRs) without hardware.
//   pio run -e sim && .pio/build/sim/program <out dir>
//   python3 tools/ppm2png.py <out dir>
#include <lvgl.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "history.h"
#include "ui.h"

namespace {

constexpr int kMaxW = 480, kMaxH = 480;
std::vector<uint16_t> fb(kMaxW* kMaxH);
int curW = 320, curH = 240;
uint32_t fakeMs = 0;
lv_display_t* disp = nullptr;
std::string outDir = ".";

uint32_t tick() { return fakeMs; }

void flush(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  const uint16_t* p = reinterpret_cast<const uint16_t*>(px);
  for (int y = a->y1; y <= a->y2; ++y)
    for (int x = a->x1; x <= a->x2; ++x) fb[y * curW + x] = *p++;
  lv_display_flush_ready(d);
}

void snap(const std::string& name) {
  for (int i = 0; i < 5; ++i) {  // let layouts and animations settle
    fakeMs += 400;
    lv_timer_handler();
  }
  lv_obj_invalidate(lv_screen_active());
  lv_refr_now(disp);
  const std::string path = outDir + "/" + name + ".ppm";
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) {
    std::perror(path.c_str());
    return;
  }
  std::fprintf(f, "P6\n%d %d\n255\n", curW, curH);
  for (int i = 0; i < curW * curH; ++i) {
    const uint16_t v = fb[i];
    const unsigned char rgb[3] = {static_cast<unsigned char>(((v >> 11) & 0x1F) * 255 / 31),
                                  static_cast<unsigned char>(((v >> 5) & 0x3F) * 255 / 63),
                                  static_cast<unsigned char>((v & 0x1F) * 255 / 31)};
    std::fwrite(rgb, 1, 3, f);
  }
  std::fclose(f);
  std::printf("wrote %s\n", path.c_str());
}

ui::Model okModel() {
  ui::Model m;
  m.wifi = ui::WifiState::Connected;
  m.ssid = "Building-Guest";
  m.ip = "10.20.30.40";
  m.mac = "24:6F:28:AA:BB:CC";
  m.rssi = -61;
  m.haveData = true;
  m.stale = false;
  m.stations = {
      {"WA0RC-B", "D-STAR", "Last key-up 27 h ago", "on_air", sdm::StationState::OnAir},
      {"KD0JWD", "DMR", "Both slots linked", "on_air", sdm::StationState::OnAir},
      {"KD0JWD-5", "APRS iGate", "Listening", "on_air", sdm::StationState::OnAir},
  };
  m.lastOkClock = "14:32:05";
  m.lastOkAgeSec = 40;
  m.nextInSec = 20;
  m.clock = "14:32";
  m.clockUtc = "20:32";
  m.nowEpoch = 1797748320;  // 20:32 UTC
  // 24 h of history: the monitor started 21 h ago; KD0JWD dropped out overnight.
  const uint8_t on = sdm::historySlot(sdm::StationState::OnAir);
  for (auto& st : m.stations) {
    st.history.assign(sdm::kHistorySlots, on);
    std::fill(st.history.begin(), st.history.begin() + 36, 0);
    st.since = m.nowEpoch - 21 * 3600;
    st.sinceClock = "17:32";
  }
  auto& dmr = m.stations[1].history;
  std::fill(dmr.begin() + 120, dmr.begin() + 150, sdm::historySlot(sdm::StationState::OffAir));
  std::fill(dmr.begin() + 150, dmr.begin() + 160, sdm::historySlot(sdm::StationState::Degraded));
  m.stations[1].since = m.nowEpoch - 128 * 300;
  m.stations[1].sinceExact = true;
  m.stations[1].sinceClock = "09:52";
  m.stations[2].history[250] = sdm::historySlot(sdm::StationState::OffAir);  // one 5-minute blip
  m.stations[2].since = m.nowEpoch - 37 * 300;
  m.stations[2].sinceExact = true;
  m.stations[2].sinceClock = "17:27";
  m.configSource = "SD card (/wa0rc/config.json)";
  m.scheduleText = "Mon-Fri 07:00-18:00";
  m.version = "0.2.0-sim";
  return m;
}

void scenes(const std::string& tag) {
  ui::Model m = okModel();
  ui::update(m);
  ui::showMain();
  snap(tag + "-01-main-ok");

  ui::Model mixed = m;
  mixed.stations[0].state = sdm::StationState::Degraded;
  mixed.stations[0].detail = "Reflector link down";
  mixed.stations[1].state = sdm::StationState::OffAir;
  mixed.stations[1].detail = "Not seen by BrandMeister for 2 h";
  mixed.stations[2].state = sdm::StationState::Maintenance;
  mixed.stations[2].detail = "Planned work";
  mixed.failures = 1;
  mixed.lastError = "timeout";
  mixed.nextInSec = 15;
  mixed.rssi = -80;
  ui::update(mixed);
  snap(tag + "-02-main-mixed");

  ui::Model stale = m;
  stale.stale = true;
  stale.lastOkAgeSec = 720;
  stale.lastError = "HTTPS error: TLS handshake failed";
  stale.failures = 4;
  ui::update(stale);
  snap(tag + "-03-main-nodata");

  ui::Model det = m;
  det.nowEpoch = 1797737992;
  det.stations[0].dashboard = "https://dstar.wa0rc.org/";
  ui::update(det);
  ui::showStation("WA0RC-B");
  snap(tag + "-16-station-today");
  det.stations[0].info = {{"Internet gateway", "Online", -1},
                          {"Last key-up", "", det.nowEpoch - 97200},
                          {"Controller last answered", "", det.nowEpoch - 45},
                          {"Last seen on APRS-IS", "", det.nowEpoch - 600}};
  ui::update(det);
  snap(tag + "-17-station-info");
  det.stations[0].state = sdm::StationState::OffAir;
  det.stations[0].detail = "Repeater controller not responding since the power cut; crew on the way to the site";
  ui::update(det);
  snap(tag + "-18-station-long");
  det.stations[0].state = sdm::StationState::Unknown;
  det.stations[0].rawState = "unknown";
  det.stations[0].detail = "Status unavailable";
  det.stations[0].reason = "upstream";
  det.stations[0].info.clear();
  ui::update(det);
  snap(tag + "-19-station-unknown");
  det.stations[0].state = sdm::StationState::Degraded;
  det.stations[0].detail = "Internet gateway offline, local RF only";
  det.stations[0].reason.clear();
  ui::update(det);
  snap(tag + "-20-station-degraded");
  det.stations[0].state = sdm::StationState::Maintenance;
  det.stations[0].detail = "Scheduled maintenance";
  ui::update(det);
  snap(tag + "-21-station-maint");
  det.stale = true;
  det.lastOkAgeSec = 720;
  det.lastError = "HTTPS error: TLS handshake failed";
  ui::update(det);
  snap(tag + "-22-station-nodata");
  ui::showMain();

  ui::Model setup;
  setup.configSource = "defaults";
  setup.mac = "24:6F:28:AA:BB:CC";
  setup.version = "0.2.0-sim";
  setup.scheduleText = "Mon-Fri 07:00-18:00";
  ui::update(setup);
  snap(tag + "-04-main-first-boot");

  ui::Model errs = m;
  errs.configErrors = {"poll_seconds: must be 30..3600", "wifi[1].password: must be empty (open) or 8..63 characters"};
  ui::update(errs);
  ui::showSettings();
  snap(tag + "-05-settings");

  ui::update(m);
  ui::showTuning();
  snap(tag + "-05b-display-timing");
  ui::showSettings();

  ui::showWifiSetup();
  ui::showScanResults({{"Building-Guest", -58, true}, {"CorpNet", -63, false}, {"HP-Print-5F", -71, false},
                       {"Building-Guest", -80, true}, {"Derek-Home", -85, false}},
                      {"Derek-Home"});
  snap(tag + "-06-wifi-list");

  ui::debugShowPassword("CorpNet");
  snap(tag + "-07-wifi-password");

  ui::showConnectResult(false, "Could not connect to CorpNet: wrong password?");
  snap(tag + "-08-wifi-failed");

  ui::showCalibration();
  snap(tag + "-09-calibration");

  ui::Model sdm_ = m;
  sdm_.sd.state = sdm::SdStatus::State::Mounted;
  sdm_.sd.cardType = "SDHC/SDXC";
  sdm_.sd.fs = "FAT32";
  sdm_.sd.cardBytes = 15931539456ull;
  sdm_.sd.totalBytes = 15923150848ull;
  sdm_.sd.usedBytes = 98304;
  sdm_.sd.entries = 3;
  sdm_.sd.hasConfig = true;
  ui::update(sdm_);
  ui::showSdCard();
  snap(tag + "-10-sd-info");
  ui::debugSdModal(0);
  snap(tag + "-11-sd-modal");
  ui::debugSdModal(0.55f);
  snap(tag + "-12-sd-modal-holding");
  ui::cancelSdModal();
  ui::Model exfat = m;
  exfat.sd.state = sdm::SdStatus::State::Unreadable;
  exfat.sd.cardType = "SDHC/SDXC";
  exfat.sd.cardBytes = 63864569856ull;
  ui::update(exfat);
  ui::showSdCard();
  snap(tag + "-13-sd-exfat");
  ui::showSdBusy();
  snap(tag + "-14-sd-formatting");
  ui::update(sdm_);
  ui::showSdResult(true, "Card formatted (FAT32, 14.8 GB free). Settings restored.");
  snap(tag + "-15-sd-done");
  ui::showMain();

  ui::update(mixed);
  ui::showSaver(ui::Saver::Bounce);
  snap(tag + "-23-saver-bounce");
  ui::showSaver(ui::Saver::Stars);
  snap(tag + "-24-saver-stars");
  ui::showSaver(ui::Saver::Mystify);
  snap(tag + "-25-saver-mystify");
  ui::closeSaver();
  ui::update(m);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1) outDir = argv[1];
  lv_init();
  lv_tick_set_cb(tick);
  disp = lv_display_create(curW, curH);
  static std::vector<uint8_t> buf(kMaxW * 40 * 2);
  lv_display_set_buffers(disp, buf.data(), nullptr, buf.size(), LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, flush);

  ui::Callbacks cb;  // no-ops in the simulator
  ui::init(curW, curH, 240, 320, 1, cb);
  scenes("cyd-landscape");

  curW = 240;
  curH = 320;
  lv_display_set_resolution(disp, curW, curH);
  ui::rebuild(curW, curH, 0);
  scenes("cyd-portrait");

  curW = 480;
  curH = 320;
  lv_display_set_resolution(disp, curW, curH);
  ui::rebuild(curW, curH, 1);
  scenes("cyd35-landscape");

  curW = 320;
  curH = 480;
  lv_display_set_resolution(disp, curW, curH);
  ui::rebuild(curW, curH, 0);
  scenes("cyd35-portrait");

  curW = 480;
  curH = 480;
  lv_display_set_resolution(disp, curW, curH);
  ui::rebuild(curW, curH, 0);
  scenes("cyd40");
  return 0;
}
