// ESP32-2432S028R "Cheap Yellow Display" (CYD).
//   Display  ILI9341 (or ST7789 on the 2-USB variant), HSPI: SCLK 14, MOSI 13, MISO 12, DC 2, CS 15, BL 21
//   Touch    XPT2046 on its own pins (bit-banged): CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36
//   SD card  VSPI: SCK 18, MISO 19, MOSI 23, CS 5
//   RGB LED  R 4, G 16, B 17 (active low); BOOT button GPIO 0
#if defined(BOARD_CYD)

#include <Arduino.h>
#include <SD.h>
#include <SPI.h>

#define LGFX_USE_V1
#include <LovyanGFX.hpp>

#include "board.h"

namespace {

constexpr int kNativeW = 240, kNativeH = 320;
constexpr int kTouchClk = 25, kTouchMosi = 32, kTouchMiso = 39, kTouchCs = 33, kTouchIrq = 36;
constexpr int kSdSck = 18, kSdMiso = 19, kSdMosi = 23, kSdCs = 5;
constexpr int kLedR = 4, kLedG = 16, kLedB = 17;
constexpr int kBootButton = 0;

class LGFX : public lgfx::LGFX_Device {
 public:
#if defined(CYD_PANEL_ST7789)
  lgfx::Panel_ST7789 panel;
#else
  lgfx::Panel_ILI9341 panel;
#endif
  lgfx::Bus_SPI bus;
  lgfx::Light_PWM light;

  void configure(const sdm::DisplayCfg& cfg) {
    {
      auto c = bus.config();
      c.spi_host = SPI2_HOST;  // HSPI
      c.spi_mode = 0;
      c.freq_write = 40000000;
      c.freq_read = 16000000;
      c.spi_3wire = false;
      c.use_lock = true;
      c.dma_channel = SPI_DMA_CH_AUTO;
      c.pin_sclk = 14;
      c.pin_mosi = 13;
      c.pin_miso = 12;
      c.pin_dc = 2;
      bus.config(c);
      panel.setBus(&bus);
    }
    {
      auto c = panel.config();
      c.pin_cs = 15;
      c.pin_rst = -1;
      c.pin_busy = -1;
      c.memory_width = kNativeW;
      c.memory_height = kNativeH;
      c.panel_width = kNativeW;
      c.panel_height = kNativeH;
      c.offset_x = 0;
      c.offset_y = 0;
      c.offset_rotation = 0;
      c.dummy_read_pixel = 8;
      c.dummy_read_bits = 1;
      c.readable = true;
#if defined(CYD_PANEL_ST7789)
      c.invert = !cfg.invert;  // the ST7789 variant needs inversion by default
#else
      c.invert = cfg.invert;
#endif
      c.rgb_order = cfg.bgr;
      c.dlen_16bit = false;
      c.bus_shared = false;
      panel.config(c);
    }
    {
      auto c = light.config();
      c.pin_bl = 21;
      c.invert = false;
      c.freq = 12000;
      c.pwm_channel = 7;
      light.config(c);
      panel.setLight(&light);
    }
    setPanel(&panel);
  }
};

LGFX lcd;
SPIClass sdSpi(VSPI);
bool sdOk = false;

// ---- XPT2046, bit-banged (its pins are not on a free hardware SPI bus) ----

uint16_t xptTransfer(uint8_t cmd) {
  for (int i = 7; i >= 0; --i) {
    digitalWrite(kTouchMosi, (cmd >> i) & 1);
    digitalWrite(kTouchClk, HIGH);
    delayMicroseconds(1);
    digitalWrite(kTouchClk, LOW);
    delayMicroseconds(1);
  }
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

}  // namespace

namespace board {

int nativeWidth() { return kNativeW; }
int nativeHeight() { return kNativeH; }
#if defined(CYD_PANEL_ST7789)
const char* name() { return "CYD ESP32-2432S028 (ST7789)"; }
#else
const char* name() { return "CYD ESP32-2432S028R (ILI9341)"; }
#endif

bool sdBegin() {
  sdSpi.begin(kSdSck, kSdMiso, kSdMosi, kSdCs);
  sdOk = SD.begin(kSdCs, sdSpi, 4000000);
  return sdOk;
}
bool sdMounted() { return sdOk; }

void displayBegin(const sdm::DisplayCfg& cfg) {
  pinMode(kLedR, OUTPUT);
  pinMode(kLedG, OUTPUT);
  pinMode(kLedB, OUTPUT);
  setLed(0, 0, 0);
  pinMode(kBootButton, INPUT_PULLUP);

  pinMode(kTouchClk, OUTPUT);
  pinMode(kTouchMosi, OUTPUT);
  pinMode(kTouchCs, OUTPUT);
  pinMode(kTouchMiso, INPUT);
  pinMode(kTouchIrq, INPUT);
  digitalWrite(kTouchCs, HIGH);
  digitalWrite(kTouchClk, LOW);

  lcd.configure(cfg);
  lcd.init();
  lcd.setRotation(cfg.rotation & 3);
  lcd.setBrightness(cfg.brightness);
  lcd.fillScreen(TFT_BLACK);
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

bool touchRaw(int& rawX, int& rawY) {
  if (digitalRead(kTouchIrq) == HIGH) return false;  // PENIRQ is low while touched
  digitalWrite(kTouchCs, LOW);
  const uint16_t z1 = xptTransfer(0xB1);
  const uint16_t z2 = xptTransfer(0xC1);
  const int z = z1 + 4095 - z2;
  uint16_t xs[3], ys[3];
  for (int i = 0; i < 3; ++i) {
    xs[i] = xptTransfer(0xD1);
    ys[i] = xptTransfer(0x91);
  }
  xptTransfer(0x90);  // power down, keep PENIRQ enabled
  digitalWrite(kTouchCs, HIGH);
  if (z < 300) return false;
  rawX = median3(xs[0], xs[1], xs[2]);
  rawY = median3(ys[0], ys[1], ys[2]);
  return rawX > 50 && rawX < 4050 && rawY > 50 && rawY < 4050;
}

void setLed(uint8_t r, uint8_t g, uint8_t b) {
  // Active low.
  analogWrite(kLedR, 255 - r);
  analogWrite(kLedG, 255 - g);
  analogWrite(kLedB, 255 - b);
}

bool bootButtonHeld() { return digitalRead(kBootButton) == LOW; }

}  // namespace board

#endif  // BOARD_CYD
