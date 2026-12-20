#pragma once

namespace fwupdate {
// Flash /wa0rc/firmware.bin from the SD card if present (restarts on success).
void runIfPresent();
}  // namespace fwupdate
