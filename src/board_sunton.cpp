// Board layer for the Sunton "Cheap Yellow Display" family (2.4" to 4.0").
// The profile (panel, touch, pins) comes from board_profiles.h.
#include <Arduino.h>
#include <SD.h>
#include <SPI.h>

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

bool sdMount() {
  sdSpi.begin(SDM_SD_SCK, SDM_SD_MISO, SDM_SD_MOSI, SDM_SD_CS);
  sdOk = SD.begin(SDM_SD_CS, sdSpi, 4000000);
  return sdOk;
}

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
bool sdRemount() {
  SD.end();
  return sdMount();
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
