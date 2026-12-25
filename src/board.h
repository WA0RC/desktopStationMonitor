// Board layer: everything pin- or panel-specific lives behind this interface.
// Implemented in board_sunton.cpp from a profile in board_profiles.h (BOARD_* flag).
#pragma once
#include <cstdint>

#include <string>

#include "config.h"
#include "sd_status.h"

namespace board {

// Native panel size (rotation 0).
int nativeWidth();
int nativeHeight();
const char* name();

// Mount storage first (config may change display options), then the display.
bool sdBegin();
bool sdMounted();
bool sdLost();     // a card was mounted earlier but has stopped working
bool sdRemount();  // after an I/O error; restarts the card's bus too
// Card status for the SD card screen. Probes an unmountable card (exFAT,
// NTFS, corrupt) so it can still be formatted. Mounts again if it can.
void sdInfo(sdm::SdStatus& out);
// Erases the card: one MBR partition, FAT32 (FAT16 up to 2 GB), then
// remounts it. Blocking (seconds to a minute); call from a worker task.
bool sdFormat(std::string& error);
void displayBegin(const sdm::DisplayCfg& cfg);
void setRotation(int rotation);
int width();   // current rotation
int height();

// Draw a plain text message before LVGL starts (boot, firmware update).
void bootMessage(const char* line1, const char* line2 = nullptr);

// Push RGB565 pixels for LVGL.
void pushPixels(int x, int y, int w, int h, const uint16_t* px);

// 0 = backlight off.
void setBacklight(uint8_t level);

// Panel sleep mode: the panel stops driving its cells (image-retention care)
// but keeps its memory, which can still be written. Waking takes ~120 ms.
// No-op on the RGB panel.
void setPanelSleep(bool sleep);

// False for capacitive touch: it reports panel pixels, so an identity
// calibration is used (the calibration screen stays available).
bool touchNeedsCalibration();

// Raw touch-controller reading; false when not touched.
bool touchRaw(int& rawX, int& rawY);

// Status LED (no-op without one). Values 0..255.
void setLed(uint8_t r, uint8_t g, uint8_t b);

// True while the BOOT button is held (forces touch calibration at boot).
bool bootButtonHeld();

}  // namespace board
