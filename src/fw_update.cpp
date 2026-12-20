// Offline firmware update: /wa0rc/firmware.bin on the SD card is flashed at
// boot, then renamed so it isn't applied twice.
#include "fw_update.h"

#include <Arduino.h>
#include <SD.h>
#include <Update.h>

#include "board.h"
#include "config_store.h"

namespace fwupdate {

namespace {

void rename(const char* suffix) {
  const std::string to = std::string(store::kFirmwarePath) + suffix;
  SD.remove(to.c_str());
  SD.rename(store::kFirmwarePath, to.c_str());
}

}  // namespace

void runIfPresent() {
  if (!board::sdMounted() || !SD.exists(store::kFirmwarePath)) return;
  File f = SD.open(store::kFirmwarePath, FILE_READ);
  if (!f) return;
  const size_t size = f.size();
  const int magic = f.peek();
  if (size < 64 * 1024 || magic != 0xE9) {
    f.close();
    board::bootMessage("firmware.bin ignored", "not an ESP32 app image");
    rename(".rejected");
    delay(3000);
    return;
  }
  board::bootMessage("Updating firmware...", "Don't remove power");
  bool ok = Update.begin(size, U_FLASH);
  if (ok) ok = Update.writeStream(f) == size;
  if (ok) ok = Update.end(true);
  f.close();
  if (ok) {
    rename(".done");
    board::bootMessage("Firmware updated", "Restarting");
    delay(1500);
    ESP.restart();
  }
  const String why = Update.errorString();
  Update.abort();
  rename(".failed");
  board::bootMessage("Firmware update failed", why.c_str());
  delay(5000);
}

}  // namespace fwupdate
