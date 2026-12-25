// Board layer for the Sunton "Cheap Yellow Display" family (2.4" to 4.0").
// The profile (panel, touch, pins) comes from board_profiles.h.
#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <ff.h>
#include <sd_diskio.h>
#if !defined(CONFIG_IDF_TARGET_ESP32S3)
#include <driver/gpio.h>
#include <esp_rom_gpio.h>
#include <soc/spi_periph.h>
#endif

#define LGFX_USE_V1
#include <LovyanGFX.hpp>

#include "board_profiles.h"
#if SDM_PANEL == SDM_PANEL_ST7701_RGB
// RGB panel support isn't pulled in by LovyanGFX.hpp.
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>
#endif

#include "board.h"
#include "board_profiles.h"

namespace {

constexpr int kBootButton = 0;

class LGFX : public lgfx::LGFX_Device {
 public:
#if SDM_PANEL == SDM_PANEL_ILI9341
  lgfx::Panel_ILI9341 panel;
#elif SDM_PANEL == SDM_PANEL_ST7789
  lgfx::Panel_ST7789 panel;
#elif SDM_PANEL == SDM_PANEL_ST7796
  lgfx::Panel_ST7796 panel;
#else
  lgfx::Panel_ST7701_guition_esp32_4848S040 panel;
#endif

#if SDM_PANEL == SDM_PANEL_ST7701_RGB
  lgfx::Bus_RGB bus;
#else
  lgfx::Bus_SPI bus;
#endif
  lgfx::Light_PWM light;

#if SDM_TOUCH == SDM_TOUCH_XPT2046_SHARED
  lgfx::Touch_XPT2046 touch;
#elif SDM_TOUCH == SDM_TOUCH_GT911
  lgfx::Touch_GT911 touch;
#elif SDM_TOUCH == SDM_TOUCH_CST816
  lgfx::Touch_CST816S touch;
#endif

  void configure(const sdm::DisplayCfg& cfg) {
#if SDM_PANEL == SDM_PANEL_ST7701_RGB
    {
      auto c = panel.config();
      c.memory_width = SDM_NATIVE_W;
      c.memory_height = SDM_NATIVE_H;
      c.panel_width = SDM_NATIVE_W;
      c.panel_height = SDM_NATIVE_H;
      c.offset_x = 0;
      c.offset_y = 0;
      c.offset_rotation = SDM_PANEL_OFFSET_ROT;
      c.invert = cfg.invert;
      c.rgb_order = cfg.bgr;
      panel.config(c);
    }
    {
      auto d = panel.config_detail();
      d.pin_cs = 39;
      d.pin_sclk = 48;
      d.pin_mosi = 47;
      d.use_psram = 1;
      panel.config_detail(d);
    }
    {
      auto c = bus.config();
      c.panel = &panel;
      // Data lines: B0-B4, G0-G5, R0-R4.
      const int8_t data[16] = {4, 5, 6, 7, 15, 8, 20, 3, 46, 9, 10, 11, 12, 13, 14, 0};
      for (int i = 0; i < 16; ++i) c.pin_data[i] = data[i];
      c.pin_henable = 18;
      c.pin_vsync = 17;
      c.pin_hsync = 16;
      c.pin_pclk = 21;
      c.freq_write = 12500000;
      c.hsync_polarity = 0;
      c.hsync_front_porch = 10;
      c.hsync_pulse_width = 8;
      c.hsync_back_porch = 50;
      c.vsync_polarity = 0;
      c.vsync_front_porch = 10;
      c.vsync_pulse_width = 8;
      c.vsync_back_porch = 20;
      c.pclk_active_neg = 0;
      c.de_idle_high = 0;
      c.pclk_idle_high = 0;
      bus.config(c);
      panel.setBus(&bus);
    }
#else
    {
      auto c = bus.config();
      c.spi_host = SPI2_HOST;  // HSPI
      c.spi_mode = 0;
      c.freq_write = 40000000;
      c.freq_read = 16000000;
      c.spi_3wire = false;
      c.use_lock = true;
      c.dma_channel = SPI_DMA_CH_AUTO;
      c.pin_sclk = SDM_LCD_SCLK;
      c.pin_mosi = SDM_LCD_MOSI;
      c.pin_miso = SDM_LCD_MISO;
      c.pin_dc = SDM_LCD_DC;
      bus.config(c);
      panel.setBus(&bus);
    }
    {
      auto c = panel.config();
      c.pin_cs = SDM_LCD_CS;
      c.pin_rst = -1;
      c.pin_busy = -1;
      c.memory_width = SDM_NATIVE_W;
      c.memory_height = SDM_NATIVE_H;
      c.panel_width = SDM_NATIVE_W;
      c.panel_height = SDM_NATIVE_H;
      c.offset_x = 0;
      c.offset_y = 0;
      c.offset_rotation = SDM_PANEL_OFFSET_ROT;
      c.dummy_read_pixel = 8;
      c.dummy_read_bits = 1;
      c.readable = true;
      // `display.invert` flips the profile's default (panel batches differ).
      c.invert = SDM_PANEL_INVERT ? !cfg.invert : cfg.invert;
      c.rgb_order = cfg.bgr;
      c.dlen_16bit = false;
      // Resistive touch on the same bus needs the bus released between transfers.
      c.bus_shared = SDM_TOUCH == SDM_TOUCH_XPT2046_SHARED;
      panel.config(c);
    }
#endif
    {
      auto c = light.config();
      c.pin_bl = SDM_PIN_BL;
      c.invert = false;
      c.freq = 12000;
      c.pwm_channel = 7;
      light.config(c);
      panel.setLight(&light);
    }
#if SDM_TOUCH == SDM_TOUCH_XPT2046_SHARED
    {
      auto c = touch.config();
      c.x_min = 0;  // raw values: our own affine calibration does the mapping
      c.x_max = 4095;
      c.y_min = 0;
      c.y_max = 4095;
      c.pin_int = SDM_TOUCH_IRQ;
      c.bus_shared = true;
      c.offset_rotation = 0;
      c.spi_host = SPI2_HOST;
      c.freq = 1000000;
      c.pin_sclk = SDM_LCD_SCLK;
      c.pin_mosi = SDM_LCD_MOSI;
      c.pin_miso = SDM_LCD_MISO;
      c.pin_cs = SDM_TOUCH_CS;
      touch.config(c);
      panel.setTouch(&touch);
    }
#elif SDM_TOUCH_CAPACITIVE
    {
      auto c = touch.config();
      c.x_min = 0;
      c.x_max = SDM_NATIVE_W - 1;
      c.y_min = 0;
      c.y_max = SDM_NATIVE_H - 1;
      c.pin_int = SDM_TOUCH_INT;
      c.pin_rst = SDM_TOUCH_RST;
      c.bus_shared = false;
      c.offset_rotation = 0;
      c.i2c_port = 0;
      c.pin_sda = SDM_I2C_SDA;
      c.pin_scl = SDM_I2C_SCL;
#if SDM_TOUCH == SDM_TOUCH_GT911
      c.i2c_addr = 0x5D;
#else
      c.i2c_addr = 0x15;
#endif
      c.freq = 400000;
      touch.config(c);
      panel.setTouch(&touch);
    }
#endif
    setPanel(&panel);
  }
};

LGFX lcd;
#if SDM_PANEL == SDM_PANEL_ST7701_RGB
SPIClass sdSpi(FSPI);
#else
SPIClass sdSpi(VSPI);
#endif
bool sdOk = false;
bool sdSeen = false;  // a card has been mounted since boot

#if SDM_TOUCH == SDM_TOUCH_XPT2046_OWN
// ---- XPT2046 on its own pins (2.8" boards), bit-banged: no free SPI host ----
constexpr int kTouchClk = 25, kTouchMosi = 32, kTouchMiso = 39;

uint16_t xptTransfer(uint8_t cmd) {
  for (int i = 7; i >= 0; --i) {
    digitalWrite(kTouchMosi, (cmd >> i) & 1);
    digitalWrite(kTouchClk, HIGH);
    delayMicroseconds(1);
    digitalWrite(kTouchClk, LOW);
    delayMicroseconds(1);
  }
  // Hold DIN low while reading: the read commands end in a 1 bit, and a high DIN
  // is taken as the start bit of a new command, which garbles the readings.
  digitalWrite(kTouchMosi, LOW);
  uint16_t v = 0;
  for (int i = 0; i < 16; ++i) {
    digitalWrite(kTouchClk, HIGH);
    delayMicroseconds(1);
    v = (v << 1) | (digitalRead(kTouchMiso) ? 1 : 0);
    digitalWrite(kTouchClk, LOW);
    delayMicroseconds(1);
  }
  return (v >> 3) & 0x0FFF;  // busy bit, 12 data bits, 3 zero bits
}

uint16_t median3(uint16_t a, uint16_t b, uint16_t c) {
  if (a > b) std::swap(a, b);
  if (b > c) std::swap(b, c);
  if (a > b) std::swap(a, b);
  return b;
}
#endif

constexpr uint32_t kSdHz = 4000000;
bool sdSpiStarted = false;

#if SDM_TOUCH == SDM_TOUCH_XPT2046_SHARED
// LovyanGFX 1.3.1 runs its SPI bus setup again for a touch controller on the
// display's bus, and that setup calls SPI.begin() with the display pins. On
// Arduino core 4, SPI is the other peripheral (SPI3), so the pins move to it.
// After its own setup the panel routes them back to SPI2, but after the touch
// setup nothing does, and the screen stays black. Route them back here.
void reclaimDisplayPins() {
  SPI.end();  // let go of the pins on the Arduino side too
  const auto& sig = spi_periph_signal[SPI2_HOST];
  for (int pin : {SDM_LCD_SCLK, SDM_LCD_MOSI}) {
    esp_rom_gpio_pad_select_gpio(pin);
    gpio_set_direction(static_cast<gpio_num_t>(pin), GPIO_MODE_INPUT_OUTPUT);
  }
  esp_rom_gpio_connect_out_signal(SDM_LCD_SCLK, sig.spiclk_out, false, false);
  esp_rom_gpio_connect_in_signal(SDM_LCD_SCLK, sig.spiclk_in, false);
  esp_rom_gpio_connect_out_signal(SDM_LCD_MOSI, sig.spid_out, false, false);
  esp_rom_gpio_connect_in_signal(SDM_LCD_MOSI, sig.spid_in, false);
  esp_rom_gpio_pad_select_gpio(SDM_LCD_MISO);
  gpio_set_direction(static_cast<gpio_num_t>(SDM_LCD_MISO), GPIO_MODE_INPUT);
  esp_rom_gpio_connect_in_signal(SDM_LCD_MISO, sig.spiq_in, false);
}
#endif

bool sdMount() {
  if (!sdSpiStarted) {
    sdSpi.begin(SDM_SD_SCK, SDM_SD_MISO, SDM_SD_MOSI, SDM_SD_CS);
    sdSpiStarted = true;
  }
  sdOk = SD.begin(SDM_SD_CS, sdSpi, kSdHz);
  sdSeen |= sdOk;
  return sdOk;
}

// Mount from scratch, including the SPI bus: a plain SD remount can't recover a
// bus whose pins or registers were changed by someone else.
bool sdRestart() {
  SD.end();
  sdSpi.end();
  sdSpiStarted = false;
  return sdMount();
}

const char* cardTypeName(sdcard_type_t t) {
  switch (t) {
    case CARD_SDHC: return "SDHC/SDXC";
    case CARD_SD: return "SD";
    case CARD_MMC: return "MMC";
    default: return "unknown";
  }
}

constexpr int kMaxEntries = 999;

void countEntries(File dir, int depth, int& n) {
  for (File f = dir.openNextFile(); f && n < kMaxEntries; f = dir.openNextFile()) {
    ++n;
    if (f.isDirectory() && depth < 6) countEntries(f, depth + 1, n);
    f.close();
  }
}

// FatFs drives to try when asking which filesystem the SD library mounted.
const char* const kDrives[] = {"0:", "1:", "2:", "3:"};

}  // namespace

namespace board {

int nativeWidth() { return SDM_NATIVE_W; }
int nativeHeight() { return SDM_NATIVE_H; }
const char* name() { return SDM_BOARD_NAME; }
bool touchNeedsCalibration() { return !SDM_TOUCH_CAPACITIVE; }

bool sdBegin() {
#if SDM_PANEL == SDM_PANEL_ST7701_RGB
  return true;  // mounted after the panel init, which uses the same pins
#else
  return sdMount();
#endif
}
bool sdMounted() { return sdOk; }
bool sdLost() { return sdSeen && !sdOk; }
bool sdRemount() { return sdRestart(); }

void sdInfo(sdm::SdStatus& out) {
  out = sdm::SdStatus{};
  if (!sdOk) sdMount();  // card may have been inserted since boot
  if (sdOk) {
    out.state = sdm::SdStatus::State::Mounted;
    out.cardType = cardTypeName(SD.cardType());
    out.cardBytes = SD.cardSize();
    out.totalBytes = SD.totalBytes();
    out.usedBytes = SD.usedBytes();
    for (const char* d : kDrives) {
      FATFS* fs = nullptr;
      DWORD freeClusters = 0;
      if (f_getfree(d, &freeClusters, &fs) == FR_OK && fs) {
        out.fs = fs->fs_type == FS_FAT32 ? "FAT32" : fs->fs_type == FS_FAT16 ? "FAT16" : fs->fs_type == FS_FAT12 ? "FAT12" : "FAT";
        break;
      }
    }
    File root = SD.open("/");
    if (root) {
      countEntries(root, 0, out.entries);
      root.close();
    }
    out.entriesCapped = out.entries >= kMaxEntries;
    out.hasConfig = SD.exists("/wa0rc/config.json");
    out.firmwarePending = SD.exists("/wa0rc/firmware.bin");
    return;
  }
  // Not mountable: is there a card at all?
  if (!sdSpiStarted) {
    sdSpi.begin(SDM_SD_SCK, SDM_SD_MISO, SDM_SD_MOSI, SDM_SD_CS);
    sdSpiStarted = true;
  }
  const uint8_t pdrv = sdcard_init(SDM_SD_CS, &sdSpi, kSdHz);
  if (pdrv == 0xFF) return;
  const sdcard_type_t t = sdcard_type(pdrv);
  if (t != CARD_NONE) {
    out.state = sdm::SdStatus::State::Unreadable;
    out.cardType = cardTypeName(t);
    out.cardBytes = static_cast<uint64_t>(sdcard_num_sectors(pdrv)) * sdcard_sector_size(pdrv);
  }
  sdcard_uninit(pdrv);
}

bool sdFormat(std::string& error) {
  if (sdOk) {
    SD.end();
    sdOk = false;
  }
  if (!sdSpiStarted) {
    sdSpi.begin(SDM_SD_SCK, SDM_SD_MISO, SDM_SD_MOSI, SDM_SD_CS);
    sdSpiStarted = true;
  }
  const uint8_t pdrv = sdcard_init(SDM_SD_CS, &sdSpi, kSdHz);
  if (pdrv == 0xFF) {
    error = "card not responding";
    return false;
  }
  if (sdcard_type(pdrv) == CARD_NONE) {
    sdcard_uninit(pdrv);
    error = "no card";
    return false;
  }
  const uint64_t bytes = static_cast<uint64_t>(sdcard_num_sectors(pdrv)) * sdcard_sector_size(pdrv);
  const bool fat16 = std::string(sdm::formatTypeFor(bytes)) == "FAT16";
  // A larger work buffer means fewer, bigger writes while clearing the FATs.
  size_t workLen = 32 * 1024;
  BYTE* work = static_cast<BYTE*>(malloc(workLen));
  if (!work) {
    workLen = FF_MAX_SS;
    work = static_cast<BYTE*>(malloc(workLen));
  }
  if (!work) {
    sdcard_uninit(pdrv);
    error = "out of memory";
    return false;
  }
  char drv[3] = {static_cast<char>('0' + pdrv), ':', 0};
  // No FM_SFD: FatFs writes an MBR with one partition, as PCs expect.
  const MKFS_PARM opt = {static_cast<BYTE>(fat16 ? FM_FAT : FM_FAT32), 0, 0, 0, 0};
  const uint32_t t0 = millis();
  const FRESULT res = f_mkfs(drv, &opt, work, workLen);
  free(work);
  sdcard_uninit(pdrv);
  Serial.printf("sd format: f_mkfs(%s, %s) = %d in %u ms\n", drv, fat16 ? "FAT16" : "FAT32", static_cast<int>(res),
                static_cast<unsigned>(millis() - t0));
  if (res != FR_OK) {
    static const char* const names[] = {"OK", "disk error", "internal error", "card not ready", "no file",
                                        "no path", "invalid name", "denied", "exists", "invalid object",
                                        "write protected", "invalid drive", "not enabled", "no filesystem",
                                        "format aborted (card too small or too large?)", "timeout", "locked",
                                        "not enough memory", "too many open files", "invalid parameter"};
    error = res < sizeof(names) / sizeof(names[0]) ? names[res] : "FatFs error";
    error += " (FR " + std::to_string(static_cast<int>(res)) + ")";
    sdMount();
    return false;
  }
  if (!sdMount()) {
    error = "formatted, but the card didn't mount again";
    return false;
  }
  return true;
}

void displayBegin(const sdm::DisplayCfg& cfg) {
#if defined(SDM_LED_R)
  pinMode(SDM_LED_R, OUTPUT);
  pinMode(SDM_LED_G, OUTPUT);
  pinMode(SDM_LED_B, OUTPUT);
  setLed(0, 0, 0);
#endif
  pinMode(kBootButton, INPUT_PULLUP);
#if SDM_TOUCH == SDM_TOUCH_XPT2046_OWN
  pinMode(kTouchClk, OUTPUT);
  pinMode(kTouchMosi, OUTPUT);
  pinMode(SDM_TOUCH_CS, OUTPUT);
  pinMode(kTouchMiso, INPUT);
  pinMode(SDM_TOUCH_IRQ, INPUT);
  digitalWrite(SDM_TOUCH_CS, HIGH);
  digitalWrite(kTouchClk, LOW);
#endif
  lcd.configure(cfg);
  lcd.init();
#if SDM_TOUCH == SDM_TOUCH_XPT2046_SHARED
  reclaimDisplayPins();
#endif
#if SDM_PANEL != SDM_PANEL_ST7701_RGB
  // LovyanGFX 1.3.1 on Arduino core 4 takes SPI2 for Arduino's default bus and
  // calls SPI.begin() with the display pins. That object is really SPI3, the SD
  // card's bus, so the card stops answering until its bus is restarted.
  if (sdOk && !sdRestart()) Serial.println("SD: lost after display init");
#endif
  lcd.setRotation(cfg.rotation & 3);
  lcd.setBrightness(cfg.brightness);
  lcd.fillScreen(TFT_BLACK);
#if SDM_PANEL == SDM_PANEL_ST7701_RGB
  sdMount();
#endif
}

void setRotation(int rotation) {
  lcd.setRotation(rotation & 3);
  lcd.fillScreen(TFT_BLACK);
}
int width() { return lcd.width(); }
int height() { return lcd.height(); }

void bootMessage(const char* line1, const char* line2) {
  lcd.fillScreen(TFT_BLACK);
  lcd.setTextColor(TFT_WHITE, TFT_BLACK);
  lcd.setTextDatum(textdatum_t::middle_center);
  lcd.setFont(&fonts::FreeSans9pt7b);
  lcd.drawString(line1, lcd.width() / 2, lcd.height() / 2 - 12);
  if (line2) {
    lcd.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    lcd.drawString(line2, lcd.width() / 2, lcd.height() / 2 + 14);
  }
}

void pushPixels(int x, int y, int w, int h, const uint16_t* px) {
  lcd.startWrite();
  lcd.setAddrWindow(x, y, w, h);
  lcd.writePixels(reinterpret_cast<const lgfx::rgb565_t*>(px), w * h);
  lcd.endWrite();
}

void setBacklight(uint8_t level) { lcd.setBrightness(level); }

void setPanelSleep(bool sleep) {
  static bool asleep = false;
  static uint32_t changedMs = 0;
  if (sleep == asleep) return;
  // ST7789 / ILI9341 / ST7796: wait 120 ms between sleep in and sleep out, and
  // after sleep out before drawing.
  const uint32_t since = millis() - changedMs;
  if (since < 120) delay(120 - since);
  lcd.getPanel()->setSleep(sleep);
  if (!sleep) delay(120);
  asleep = sleep;
  changedMs = millis();
  Serial.printf("panel %s\n", sleep ? "asleep" : "awake");
}

bool touchRaw(int& rawX, int& rawY) {
#if SDM_TOUCH == SDM_TOUCH_XPT2046_OWN
  if (digitalRead(SDM_TOUCH_IRQ) == HIGH) return false;  // PENIRQ is low while touched
  digitalWrite(SDM_TOUCH_CS, LOW);
  const uint16_t z1 = xptTransfer(0xB1);
  const uint16_t z2 = xptTransfer(0xC1);
  const int z = z1 + 4095 - z2;
  uint16_t xs[3], ys[3];
  for (int i = 0; i < 3; ++i) {
    xs[i] = xptTransfer(0xD1);
    ys[i] = xptTransfer(0x91);
  }
  xptTransfer(0x90);  // power down, keep PENIRQ enabled
  digitalWrite(SDM_TOUCH_CS, HIGH);
  if (z < 300) return false;
  rawX = median3(xs[0], xs[1], xs[2]);
  rawY = median3(ys[0], ys[1], ys[2]);
  return rawX > 50 && rawX < 4050 && rawY > 50 && rawY < 4050;
#else
  // Raw controller coordinates. Capacitive controllers report native panel
  // pixels (identity calibration); resistive ones 12-bit ADC values.
  lgfx::touch_point_t tp;
  if (lcd.getTouchRaw(&tp, 1) == 0) return false;
  rawX = tp.x;
  rawY = tp.y;
  return true;
#endif
}

void setLed(uint8_t r, uint8_t g, uint8_t b) {
#if defined(SDM_LED_R)
  analogWrite(SDM_LED_R, 255 - r);  // active low
  analogWrite(SDM_LED_G, 255 - g);
  analogWrite(SDM_LED_B, 255 - b);
#else
  (void)r;
  (void)g;
  (void)b;
#endif
}

bool bootButtonHeld() { return digitalRead(kBootButton) == LOW; }

}  // namespace board
