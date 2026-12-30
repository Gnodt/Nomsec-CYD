# Flash NOMSEC from a browser

These firmware images are for the 2.8-inch LCDWIKI **ESP32-32E** display (E32R28T, classic ESP32), not the ESP32-S3. Start with **ILI9341**; use **ST7789** if the screen is garbled, mirrored, or blank.

**App-only bins (_app.bin) go at 0x10000 ONLY, and only over an existing NOMSEC install. If unsure, flash the merged bin (_merged.bin) at 0x0. Flashing an app-only bin at 0x0 overwrites the bootloader and causes a boot loop.**

## Choose one option

### Update an existing NOMSEC installation and keep progress

Use an app-only binary:

- `NOMSEC_ESP32-32E_ILI9341_app.bin` at offset **0x10000**
- `NOMSEC_ESP32-32E_ST7789_app.bin` at offset **0x10000**

These write only the application, preserving saved XP, evolution, pet choice, and settings on a board where NOMSEC is already installed with its default partition layout. Do not erase the flash before or during the update. When upgrading from an earlier version, **Apple Find My** defaults to **Ignore**.

### First installation or clean start

Use a merged binary:

- `NOMSEC_ESP32-32E_ILI9341_merged.bin` at offset **0x0**
- `NOMSEC_ESP32-32E_ST7789_merged.bin` at offset **0x0**

Each merged image contains the bootloader, partition table, OTA data, and application. It also overwrites the settings area, resetting the saved pet choice, XP and evolution progress, and other settings to their defaults.

Flash only one file for the display you have.

## Steps

1. Use desktop **Google Chrome or Microsoft Edge**, which support Web Serial. Open [Adafruit WebSerial ESPTool](https://adafruit.github.io/Adafruit_WebSerial_ESPTool/) or [esptool-js](https://espressif.github.io/esptool-js/).
2. Connect the board with a USB data cable. If it doesn't connect, hold **BOOT**, tap **RESET**, and release **BOOT**. Select the board's serial/COM port, usually labeled USB Serial, CP210x, or CH340.
3. Set the baud rate to **921600**. If flashing fails or disconnects, retry at **115200**.
4. Select one file and set its offset: **0x10000** for an **_app.bin** update, or **0x0** for a **_merged.bin** first installation. Then start flashing.
5. When flashing finishes, press **RESET** or unplug and reconnect the board.

If the screen is **garbled, mirrored, or blank** after flashing an ILI9341 image, flash the corresponding ST7789 image at the same offset. To keep progress when switching displays, use the ST7789 app-only file at **0x10000**.

## Command-line alternative

With esptool 5, update while keeping progress:

    esptool --chip esp32 --port /dev/ttyUSB0 write-flash 0x10000 NOMSEC_ESP32-32E_ILI9341_app.bin

For a first installation:

    esptool --chip esp32 --port /dev/ttyUSB0 write-flash 0x0 NOMSEC_ESP32-32E_ILI9341_merged.bin
