// Hardware profiles for the Sunton "Cheap Yellow Display" family.
// Pick one with -DBOARD_<NAME> in platformio.ini. Pin maps come from the
// rzeldent/platformio-espressif32-sunton board definitions and LovyanGFX's
// Sunton autodetect; see docs/boards.md for the catalog and sources.
#pragma once

// Panel drivers
#define SDM_PANEL_ILI9341 1
#define SDM_PANEL_ST7789 2
#define SDM_PANEL_ST7796 3
#define SDM_PANEL_ST7701_RGB 4  // 16-bit RGB + 3-wire SPI init (ESP32-S3)

// Touch controllers
#define SDM_TOUCH_XPT2046_OWN 1     // resistive, own pins, bit-banged (2.8")
#define SDM_TOUCH_XPT2046_SHARED 2  // resistive, shares the display's HSPI bus
#define SDM_TOUCH_GT911 3           // capacitive, I2C
#define SDM_TOUCH_CST816 4          // capacitive, I2C (CST816S / CST820)

#if defined(BOARD_CYD24R) || defined(BOARD_CYD24C)
// ESP32-2432S024R / C: 2.4" 240x320 ILI9341 TN, micro-USB.
#define SDM_PANEL SDM_PANEL_ILI9341
#define SDM_NATIVE_W 240
#define SDM_NATIVE_H 320
#define SDM_PIN_BL 27
#define SDM_PANEL_OFFSET_ROT 2
#define SDM_PANEL_INVERT 0
#if defined(BOARD_CYD24R)
#define SDM_TOUCH SDM_TOUCH_XPT2046_SHARED
#define SDM_BOARD_NAME "ESP32-2432S024R (2.4\", resistive)"
#else
#define SDM_TOUCH SDM_TOUCH_CST816
#define SDM_BOARD_NAME "ESP32-2432S024C (2.4\", capacitive)"
#endif

#elif defined(BOARD_CYD28R) || defined(BOARD_CYD)
// ESP32-2432S028R v1 (micro-USB) and v2 (single USB-C): 2.8" ILI9341 TN.
#define SDM_PANEL SDM_PANEL_ILI9341
#define SDM_NATIVE_W 240
#define SDM_NATIVE_H 320
#define SDM_PIN_BL 21
#define SDM_PANEL_OFFSET_ROT 2
#define SDM_PANEL_INVERT 0
#define SDM_TOUCH SDM_TOUCH_XPT2046_OWN
#define SDM_BOARD_NAME "ESP32-2432S028R (2.8\", ILI9341)"

#elif defined(BOARD_CYD28R_ST7789) || defined(BOARD_CYD2USB)
// ESP32-2432S028R v3 (micro-USB + USB-C): 2.8" ST7789.
#define SDM_PANEL SDM_PANEL_ST7789
#define SDM_NATIVE_W 240
#define SDM_NATIVE_H 320
#define SDM_PIN_BL 21
#define SDM_PANEL_OFFSET_ROT 0
#define SDM_PANEL_INVERT 0  // unlike the 3.2" IPS ST7789 panels
#define SDM_TOUCH SDM_TOUCH_XPT2046_OWN
#define SDM_BOARD_NAME "ESP32-2432S028R v3 (2.8\", ST7789, 2 USB)"

#elif defined(BOARD_CYD32R) || defined(BOARD_CYD32C)
// ESP32-2432S032R / C: 3.2" 240x320 ST7789 IPS, micro-USB.
#define SDM_PANEL SDM_PANEL_ST7789
#define SDM_NATIVE_W 240
#define SDM_NATIVE_H 320
#define SDM_PIN_BL 27
#define SDM_PANEL_OFFSET_ROT 0
#define SDM_PANEL_INVERT 1
#if defined(BOARD_CYD32R)
#define SDM_TOUCH SDM_TOUCH_XPT2046_SHARED
#define SDM_BOARD_NAME "ESP32-2432S032R (3.2\", resistive)"
#else
#define SDM_TOUCH SDM_TOUCH_GT911
#define SDM_BOARD_NAME "ESP32-2432S032C (3.2\", capacitive)"
#endif

#elif defined(BOARD_CYD35R) || defined(BOARD_CYD35C)
// ESP32-3248S035R / C: 3.5" 320x480 ST7796, micro-USB.
#define SDM_PANEL SDM_PANEL_ST7796
#define SDM_NATIVE_W 320
#define SDM_NATIVE_H 480
#define SDM_PIN_BL 27
#define SDM_PANEL_OFFSET_ROT 0
#define SDM_PANEL_INVERT 0
#if defined(BOARD_CYD35R)
#define SDM_TOUCH SDM_TOUCH_XPT2046_SHARED
#define SDM_BOARD_NAME "ESP32-3248S035R (3.5\", resistive)"
#else
#define SDM_TOUCH SDM_TOUCH_GT911
#define SDM_BOARD_NAME "ESP32-3248S035C (3.5\", capacitive)"
#endif

#elif defined(BOARD_CYD40C)
// ESP32-4848S040C (Guition): 4.0" 480x480 ST7701 RGB, ESP32-S3 16 MB / 8 MB PSRAM, USB-C.
#define SDM_PANEL SDM_PANEL_ST7701_RGB
#define SDM_NATIVE_W 480
#define SDM_NATIVE_H 480
#define SDM_PIN_BL 38
#define SDM_PANEL_OFFSET_ROT 0
#define SDM_PANEL_INVERT 0
#define SDM_TOUCH SDM_TOUCH_GT911
#define SDM_BOARD_NAME "ESP32-4848S040C (4.0\", ESP32-S3)"

#else
#error "No board selected: build with one of the envs in platformio.ini"
#endif

// Common ESP32 CYD wiring (all but the 4.0").
#if SDM_PANEL != SDM_PANEL_ST7701_RGB
#define SDM_LCD_SCLK 14
#define SDM_LCD_MOSI 13
#define SDM_LCD_MISO 12
#define SDM_LCD_DC 2
#define SDM_LCD_CS 15
#define SDM_SD_SCK 18
#define SDM_SD_MISO 19
#define SDM_SD_MOSI 23
#define SDM_SD_CS 5
#define SDM_LED_R 4  // RGB LED, active low
#define SDM_LED_G 16
#define SDM_LED_B 17
#define SDM_LDR 34
#define SDM_TOUCH_CS 33  // XPT2046
#define SDM_TOUCH_IRQ 36
#define SDM_I2C_SDA 33   // GT911 / CST816 (capacitive boards)
#define SDM_I2C_SCL 32
#define SDM_TOUCH_RST 25
#define SDM_TOUCH_INT 21
#else
// ESP32-4848S040C. SD pins share SCK/MOSI with the panel's 3-wire init bus
// (verify on hardware).
#define SDM_SD_SCK 48
#define SDM_SD_MISO 41
#define SDM_SD_MOSI 47
#define SDM_SD_CS 42
#define SDM_I2C_SDA 19
#define SDM_I2C_SCL 45
#define SDM_TOUCH_RST -1
#define SDM_TOUCH_INT -1
#endif

#define SDM_TOUCH_CAPACITIVE (SDM_TOUCH == SDM_TOUCH_GT911 || SDM_TOUCH == SDM_TOUCH_CST816)
