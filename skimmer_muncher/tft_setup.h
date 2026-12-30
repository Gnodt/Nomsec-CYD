#pragma once
// =============================================================================
// DISPLAY DRIVER: THE SINGLE TOGGLE
// =============================================================================
// TFT_eSPI 2.5.43 automatically reads tft_setup.h from this sketch folder.
// The driver is compiled into the TFT_eSPI library itself, so this separate
// sketch tab must hold the setting. Changing only a #define inside the .ino
// would NOT reconfigure the library. Keep this file next to the .ino.
//
// Default: original single-USB CYD with ILI9341.
// If the screen is garbled, mirrored, or blank, change DISPLAY_DRIVER to
// DRIVER_ST7789 (common on newer two-USB CYD boards) and upload again.
#define DRIVER_ILI9341 1
#define DRIVER_ST7789  2

#define DISPLAY_DRIVER DRIVER_ILI9341   // <---- CHANGE ONLY THIS LINE

// Set to 1 if colors look like a photo negative (some panel revisions differ).
#define DISPLAY_FLIP_INVERSION 0

#define SM_DISPLAY_CONFIG 1
#define USER_SETUP_LOADED 1

#if DISPLAY_DRIVER == DRIVER_ILI9341
  #define ILI9341_DRIVER
#elif DISPLAY_DRIVER == DRIVER_ST7789
  #define ST7789_DRIVER
#else
  #error "DISPLAY_DRIVER must be DRIVER_ILI9341 or DRIVER_ST7789"
#endif

#define TFT_WIDTH  240
#define TFT_HEIGHT 320

// ESP32-2432S028 built-in display wiring (HSPI)
#define USE_HSPI_PORT
#define TFT_MISO 12
#define TFT_MOSI 13
#define TFT_SCLK 14
#define TFT_CS   15
#define TFT_DC    2
#define TFT_RST  -1     // Connected to the board's EN/reset line
#define TFT_BL   21
#define TFT_BACKLIGHT_ON HIGH

// Do NOT define TOUCH_CS here: the XPT2046 is on a separate VSPI bus and is
// handled by XPT2046_Touchscreen (CS 33, IRQ 36, SCK 25, MOSI 32, MISO 39).

#define TFT_RGB_ORDER TFT_BGR
// By default each driver keeps its own standard inversion setting.
// DISPLAY_FLIP_INVERSION is applied at runtime in skimmer_muncher.ino.

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4

#define SPI_FREQUENCY       40000000
#define SPI_READ_FREQUENCY  16000000

// Touch is handled by the separate XPT2046_Touchscreen library.
#define DISABLE_ALL_LIBRARY_WARNINGS
