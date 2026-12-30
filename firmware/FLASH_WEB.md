# Flash NOMSEC from a browser

These merged firmware images are for the 2.8-inch LCDWIKI **ESP32-32E** display (E32R28T), not the ESP32-S3.

- `NOMSEC_ESP32-32E_ILI9341_merged.bin`: start with this one.
- `NOMSEC_ESP32-32E_ST7789_merged.bin`: use this if the board has an ST7789 display.

## Steps

1. Use desktop **Google Chrome or Microsoft Edge**, which support Web Serial. Open [Adafruit WebSerial ESPTool](https://adafruit.github.io/Adafruit_WebSerial_ESPTool/) or [Espressif esptool-js](https://espressif.github.io/esptool-js/).
2. Connect the CYD with a USB data cable. If the board doesn't connect, hold **BOOT**, tap **RESET**, and release **BOOT**. Select the CYD's serial/COM port when the browser asks, usually labeled USB Serial, CP210x, or CH340.
3. Set the baud rate to **921600**. If flashing fails or disconnects, retry at **115200**.
4. Select the merged `.bin` file and set its offset to **0x0**, then start flashing.
5. When flashing finishes, press **RESET** or unplug and reconnect the board.

These web flashers write a `.bin` file at a chosen offset. Each merged image already contains the bootloader, partition table, OTA data, and application, so **0x0** is the only file and offset you need. Do not flash both variants one after the other unless you are switching displays.

If the screen is **garbled, mirrored, or blank** after flashing the ILI9341 image, flash the ST7789 image, again at **0x0**.

Flashing a merged image at 0x0 also overwrites the settings area between its components, which resets the saved pet choice, XP and evolution progress, and other settings to their defaults.
