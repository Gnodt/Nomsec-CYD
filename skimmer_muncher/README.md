# NOMSEC

*A snack-powered BLE sniffer*

A Tamagotchi-style virtual pet for the 2.8-inch LCDWIKI ESP32-32E display (E32R28T, classic ESP32). This version uses the ESP32-32E LED pins. The pet eats nearby Bluetooth Low Energy devices whose advertisements resemble Bluetooth serial modules, which are sometimes used in card skimmers, or item trackers such as AirTags, Tiles, SmartTags, Chipolos, and Google Find My Device tags. "Eating" is only an on-screen animation.

**Receive-only:** By default, the firmware uses passive BLE scanning. It does not connect to other devices, advertise, jam, or send anything over Bluetooth. No external antenna or other hardware is needed.

## Files

- `skimmer_muncher.ino`: the firmware. Settings are grouped at the top.
- `tft_setup.h`: the display-driver toggle and display pin configuration.
- `pet_sprites.h`: RGB565 bitmap sprites for Snort (the pig) and Sudo (the French bulldog).
- `brand_font.h`: antialiased Fredoka lettering for the NOMSEC title and tagline.
- `extra_detection.h`: additional BLE and Wi-Fi detection signatures.

Keep the firmware and all four header files together in a folder named `skimmer_muncher`. The folder retains its original name because Arduino requires the folder and the `.ino` file to have the same name.

## Install the libraries

| Software | Author | Version |
| --- | --- | --- |
| ESP32 board package | Espressif Systems | 3.3.13 |
| TFT_eSPI | Bodmer | 2.5.43 |
| XPT2046_Touchscreen | Paul Stoffregen | 1.4 |
| NimBLE-Arduino | h2zero | 2.5.1 |

NimBLE-Arduino 1.x has a different API and will not work with this sketch. SPI and Preferences come with the ESP32 core.

In Arduino IDE, open **File > Preferences** and add this URL to **Additional boards manager URLs**:

`https://espressif.github.io/arduino-esp32/package_esp32_index.json`

Then install **esp32 by Espressif Systems** from **Tools > Board > Boards Manager**, and install the three libraries from **Tools > Manage Libraries**.

## Display setup

TFT_eSPI 2.5.43 automatically loads `tft_setup.h` from the sketch folder, so you normally do not need to modify the library.

Open the **tft_setup.h** tab in Arduino IDE. The only display selection is:

```cpp
#define DISPLAY_DRIVER DRIVER_ILI9341
```

- **DRIVER_ILI9341** is the default and is common on original CYD boards.
- If the screen is **garbled, mirrored, or blank**, change that line to `#define DISPLAY_DRIVER DRIVER_ST7789` and upload again. ST7789 is common on newer CYD boards, including many with two USB ports.
- If the image is readable but colors look like a negative, set `DISPLAY_FLIP_INVERSION` to `1`.

Some ST7789 CYD panels use inverted colors and others do not. The driver starts with its standard setting; use that inversion option if needed.

### ESP32-32E pins

| Function | Pins |
| --- | --- |
| TFT, HSPI | SCK 14, MOSI 13, MISO 12, CS 15, DC 2, RST -1 (board EN), backlight 21 |
| XPT2046 touch, separate VSPI | CS 33, IRQ 36, SCK 25, MOSI 32, MISO 39 |
| RGB LED, active-low | Red 22, green 16, blue 17 |
| Speaker amplifier | 4, held high to keep the unused amplifier disabled |

### Manual TFT_eSPI User_Setup.h configuration (optional)

If you are using a different TFT_eSPI setup and want to configure the library itself, back up and replace the contents of `TFT_eSPI/User_Setup.h` with the contents of `tft_setup.h`. Its usual location is:

- Windows: `Documents\Arduino\libraries\TFT_eSPI\User_Setup.h`
- macOS: `~/Documents/Arduino/libraries/TFT_eSPI/User_Setup.h`
- Linux: `~/Arduino/libraries/TFT_eSPI/User_Setup.h`

`User_Setup_Select.h` should still include `User_Setup.h`. As long as `tft_setup.h` remains beside the sketch, it overrides the library configuration. Keep it with the sketch; it also lets the firmware check which driver is selected.

## Flash with Arduino IDE

1. Open `skimmer_muncher/skimmer_muncher.ino`. Confirm that the **tft_setup.h**, **pet_sprites.h**, **brand_font.h**, and **extra_detection.h** tabs appear.
2. Connect the CYD with a USB data cable.
3. In **Tools**, select:
   - **Board:** ESP32 Dev Module
   - **Port:** the CYD's serial port
   - **Partition Scheme:** Default 4MB with spiffs (1.2MB APP/1.5MB SPIFFS)
   - **Flash Size:** 4MB (32Mb)
   - **PSRAM:** Disabled
   - **Upload Speed:** 115200 (921600 also works with many cables)
   - **Erase All Flash Before Sketch Upload:** Disabled, to preserve saved settings
4. Click **Upload**. If uploading stalls at "Connecting...", hold the board's **BOOT** button until uploading starts, then release it.

CYD boards use a CH340 or CP210x USB-serial chip; install the matching driver if no port appears.

## Flash with arduino-cli

```bash
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index
arduino-cli core install esp32:esp32@3.3.13
arduino-cli lib install TFT_eSPI@2.5.43 XPT2046_Touchscreen@1.4 NimBLE-Arduino@2.5.1

arduino-cli board list
arduino-cli compile --fqbn esp32:esp32:esp32 /path/to/skimmer_muncher
arduino-cli upload --fqbn esp32:esp32:esp32 -p /dev/cu.usbserial-XXXX /path/to/skimmer_muncher
arduino-cli monitor -p /dev/cu.usbserial-XXXX -c baudrate=115200
```

Replace the port with the one shown by `arduino-cli board list`. On Windows it will look like `COM3`.

## Using the touchscreen

The bottom tab bar is always available:

- **Pet:** your pet and its status. The side panel shows fullness, happiness, level and evolution stage, XP, nearby detected devices, and the total number of nearby BLE devices. Tap the pet itself to pet it.
- **Detections:** the belly log, newest first, three entries per page. Tap an entry to hunt that device. Use **Newer** and **Older** to change pages.
- **Hunt:** the proximity screen for the selected device.
- **Settings:** choose your pet and change preferences.

Every screen other than Pet has a **< Back** button in the top-left corner.

The pet is idle while listening, munches when it catches a device, becomes hungry after 30 seconds without a catch, bored after one minute, and sleepy after two minutes. A catch flashes the LED green. A possible skimmer first shows a red **!** and pulses the LED red.

Each MAC address is counted at most once every 60 seconds, while the detection list continues to show whether the device is nearby. In the list, a green dot means the device was heard in the last 15 seconds. The list stays in a fixed order while you are looking at it; tap **Refresh** to load new catches.

### Pet skins and settings

In **Settings**, tap **Snort**, the pig named after the Snort intrusion-detection system, or **Sudo**, the French bulldog. The selected name is shown on the Pet screen. Both pets use the same game behavior and have their own animations for idle, eating, alert, hungry, bored, and sleepy states. The choice is saved in NVS and survives a reboot.

Settings also lets you turn the RGB LED on or off, dim the screen, disable the generic **FFF0** detection hints, and clear detections. Clearing asks for confirmation. Score and detection history are kept only until power-off.

### Bitmap pet sprites

Snort and Sudo are sitting pets wearing name bandanas: Snort has a blue bandana and Sudo has a green one. They are converted from the supplied reference artwork, preserving transparent backgrounds or removing white ones. Only one sprite is stored for each pet: Snort is 104 × 138 pixels and Sudo is 87 × 138 pixels. Together they use 52,716 bytes (about 51 KiB) of flash as RGB565 data. Each sprite has a transparent border around the ears, tail, and feet. The firmware animates these images in code with bobbing, eating squash-and-stretch, alert shaking, and sleepy dimming, and draws evolution accessories on top without covering the bandanas.

The source archive also includes the reference images and conversion script. To regenerate the sprite header, install Pillow and NumPy and run this from the top of the extracted archive:

```bash
python3 convert_pets.py assets/pig.png assets/frenchie.png skimmer_muncher/pet_sprites.h
```

To regenerate the branding lettering, run `python3 convert_fonts.py "/path/to/Fredoka-VariableFont_wdth,wght.ttf" skimmer_muncher/brand_font.h`. Fredoka is available from Google Fonts under the SIL Open Font License 1.1.

The converter supports artwork with a transparent or white background and checks that the resulting sprites have clear borders. Facial landmarks for accessories are set in the firmware for Snort and Sudo. You do not need Python or the original images to compile the firmware.

### Apple Find My

**Settings > Apple Find My** defaults to **Ignore**. Apple Find My / offline-finding devices, including AirTags and iPhones or AirPods sending those advertisements, then give no food and no XP, trigger no eating animation, and are not added to Detections or Hunt. Ignored advertisements still count toward the general **BLE nearby** total, which counts all nearby BLE devices.

Tap the setting to change it to **Track** if you want to hunt a suspected AirTag following you. Track restores the previous behavior: the pet eats these devices and you can select them for hunting. Switching back to Ignore immediately removes Apple Find My entries from the detection list and stops an active hunt for one, without removing XP already earned. The setting is saved in NVS and survives reboots.

Tile, Samsung SmartTag, Chipolo, Google Find My Device, and skimmer detection are unaffected by this setting. Google Find My is separate from Apple Find My.

## More food and eating popups

Every category below appears in **Detections**, and each entry can be selected for **Hunt** using its received signal strength. Raven means acoustic gunshot-detection sensors, primarily Flock's Raven, matching SquachWatch's category.

| Category | XP | Detection | Reliability |
| --- | ---: | --- | --- |
| Skimmer | 25 | Existing BLE serial-module names; optional generic FFF0 hint | Serial modules are also used in harmless projects |
| Tracker: Tile, Samsung Tag, Google Tag | 10 | Existing Tile, Samsung SmartTag, Google Find My, Chipolo, and Apple Find My signatures | Apple Find My remains ignored by default |
| Flock | 15 | BLE names and accessory service, XUNTONG manufacturer data, Wi-Fi network names, Flock's MAC prefix | Newer cameras may not use Bluetooth; many Flock cameras use generic radio modules |
| Axon | 12 | Axon BLE services, manufacturer ID, names, body-camera Wi-Fi names, and selected body-camera MAC prefixes | Cameras often use Wi-Fi only while pairing; other makes of body camera are included |
| Meta | 12 | Ray-Ban Meta service and name; Meta, Luxottica, Snap, and Vuzix Bluetooth identifiers | A Meta manufacturer ID may also come from a Quest headset or another product |
| Raven | 15 | Flock Raven BLE services 0x3100, 0x3200, 0x3300, 0x3400, and 0x3500; ShotSpotter MAC prefix | Rarely seen; Raven signatures have not been confirmed against physical hardware. Many acoustic sensors use cellular backhaul |
| Drone | 15 | ASTM F3411 / OpenDroneID Remote ID over BLE, Wi-Fi beacons, and Wi-Fi NAN; DJI, Parrot, Skydio, and other drone MAC prefixes | The classic ESP32 cannot hear 5 GHz Wi-Fi or Bluetooth 5 Long Range. Manufacturer prefixes also cover controllers and other products |
| Hacker | 20 | Flipper Zero BLE services and names, nyanBOX, wardriving tools, Pwnagotchi beacons, WiFi Pineapple, deauther access points, and explicit Marauder names | Names can be changed or spoofed. Generic ESP32 boards are not flagged, so an unnamed ESP32 Marauder will not be detected |

When a device is detected or its 60-second cooldown has expired, it is added to Detections immediately. A rounded popup with an icon then appears on the Pet screen for 2.8 seconds while the pet walks toward the snack. After the popup closes, the pet eats and receives the XP. Up to five meals, including the current one, can be queued. Further detections remain in the list but are skipped as meals and give no XP. Detection continues while the queue is full, and clearing detections discards pending meals.

These signatures are best-effort indications, not proof of a device's identity. To reduce false alarms, NOMSEC leaves out most of SquachWatch's low-confidence MAC prefixes belonging to shared radio modules, as well as bare ten-digit serial names.

### Wi-Fi and memory

BLE and Wi-Fi start before the main display sprite is allocated and share the ESP32 radio through its coexistence support. Wi-Fi hops across 2.4 GHz channels 1–11, listening only for management frames. It does not connect to a network or start an access point. While Wi-Fi is running, BLE listens for 50 ms of every 100 ms to leave radio time for Wi-Fi; with Wi-Fi off, BLE keeps its previous 80 ms window.

With Wi-Fi enabled, the firmware uses a full 16-bit display sprite only if enough memory remains for both radios; otherwise it uses an 8-bit sprite (51,200 bytes instead of 102,400). If Wi-Fi cannot start, BLE continues on its own. If the display still cannot be allocated, Wi-Fi is stopped and the display allocation is retried.

**Settings > Wi-Fi** saves whether Wi-Fi listening is enabled. Restart the board to apply a change; an asterisk on the button means a restart is needed. Turn Wi-Fi off to prioritize a 16-bit display and BLE-only listening. BLE detection remains available either way.

### Startup diagnostics

Open the serial monitor at **115200 baud**. Boot lines show each startup stage together with free heap and the largest free memory block, followed by the first displayed frame.

## Credits and license

The additional detection categories were inspired by [SquachWatch-CYD](https://github.com/skizzophrenic/SquachWatch-CYD), and selected detection signatures were adapted from that project. SquachWatch-CYD is licensed under **GPL-3.0**. NOMSEC v4 and later, as a combined work, are distributed under **GNU GPL version 3**. If you distribute this firmware, provide the corresponding source under the same license. The software is provided without warranty. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Walking and wandering

On the **Pet** view, both pets slowly stroll left and right, with a slight vertical drift, and pause for a few seconds before choosing another destination. Each step has a gentle bounce and a little squash-and-stretch. The sprite flips horizontally to face the direction of travel; no additional bitmap frames are stored.

The pet wanders while idle and walks a little more slowly when hungry. It stops where it is when bored or sleepy. It also pauses to eat a catch, react to an alert, evolve, or be petted, then resumes afterward. The whole pet stays in the area to the left of the status panel and above the bottom tabs. Evolution accessories, auras, and petting touch detection follow its position and mirrored orientation.

## Evolution and XP

Each catch gives **25 XP for a skimmer**, **20 for hacker gear**, **15 for Flock, Raven, or a drone**, **12 for Axon or Meta**, and **10 for a tracker**, after the detection popup closes. Repeated advertisements suppressed by the 60-second MAC cooldown do not give extra XP. Both skins share one progress counter, stored in NVS after every catch. It survives reboots, switching skins, and clearing detections. A normal Arduino upload preserves it as long as the flash is not erased; flashing a merged binary at 0x0 resets it.

| Level | Required XP | Stage | Appearance |
| --- | --- | --- | --- |
| 1 | 0 | Baby | Smallest size, name bandana |
| 2 | 50 | Script Kid | Slightly larger, party hat |
| 3 | 150 | Bit Scout | Larger, beanie and sunglasses |
| 4 | 300 | Cyber Guard | Headset, cyan visor, and cyan aura |
| 5 | 500 | Elite | Largest size, crown, purple visor and tint, purple aura, sparkles |

When the pet evolves, it plays a short **EVOLVED!** animation with a flash and colored LED. If a skimmer caused the evolution, the red security alert plays first. The side panel shows the level, stage, and XP toward the next stage. XP values and thresholds are near the top of the firmware file.

## Petting your pet

On the **Pet** view, tap directly on Snort or Sudo. The pet wiggles and bounces with its happy smiling face and releases floating hearts and sparkles for 1.5 seconds. The status panel shows **Hee hee! <3**, and the LED flashes green briefly. Red skimmer alerts take priority over the green petting flash.

Each pet adds 5 happiness, up to 100. Happiness starts at 30 each time the device starts and drops by 1 every 10 seconds, down to 0. It appears as a small heart and percentage beside fullness. Happiness is separate from XP and is not written to flash, which avoids unnecessary flash wear. When the pet is fairly happy, an occasional **<3** appears beside it.

Only taps on the visible pet sprite, with a few pixels of touch tolerance, count as petting. Taps on the empty background or status panel do nothing, and the bottom tab bar continues to control navigation.

## Hunt mode

1. Open **Detections** and tap the device you want to find.
2. The Hunt screen follows that device's MAC address. The gauge, bar, and LED change from **blue (far)** through **green** to **red (very close)**. It shows live RSSI, a smoothed RSSI, and a rough distance.
3. Walk slowly a step or two, then pause for a couple of seconds. Hold the CYD in the same orientation each time.
4. If the screen says **HOTTER**, keep going in that direction. If it says **COLDER**, go back and try another direction. Check several angles, including above and below the suspected hiding place.
5. Turn your body and move the CYD around; walls, metal, and your own body can weaken the signal. Look for the strongest stable reading rather than relying on the distance estimate.
6. Tap **< Back**, or tap **Pet** in the bottom bar, to leave Hunt mode. Tapping **Hunt** later resumes the same target.

If the target has not been heard for 10 seconds, the screen shows **SIGNAL LOST** and the LED turns off. Return to the last place where the signal was strong. Many trackers periodically change their Bluetooth address; if that happens, look for a new entry in **Detections**.

## Using it at a gas pump

Power the CYD from a USB power bank or the vehicle and let it listen for about 15–30 seconds while standing near the card reader, then hold it near the payment terminal, keypad, and any unusual attachments. Watch for a red skimmer alert and check **Detections** for a strong signal, such as an HC-05 or JDY module. If something looks suspicious, don't use that pump; tell the station attendant and use another pump. Also physically check the reader for looseness or tampering.

## Detection notes and customization

- Edit the signature arrays near the top of `skimmer_muncher.ino` to add or remove patterns. Timer settings are in the same configuration section.
- Apple Find My devices are ignored by default; see **Apple Find My** above. Other general Apple nearby-device advertisements are not detected as trackers. Samsung's manufacturer identifier alone is also ignored; SmartTags are identified by service `0xFD5A`.
- Ordinary Eddystone beacons using `0xFEAA` are ignored unless their frame type indicates Google Find My Device.
- The generic `0xFFF0` service is used by many harmless Bluetooth gadgets. If you get too many "Possible" skimmer alerts, turn off **FFF0 hints** in Settings.
- Some devices put their name only in a scan response. To request those names, set `ACTIVE_SCAN = true` and re-upload. This finds more named devices but **transmits Bluetooth scan requests**, so it is no longer strictly transmit-free.
- This firmware listens to **Bluetooth Low Energy and 2.4 GHz Wi-Fi**. It does not listen to classic Bluetooth. Many original HC-05 and HC-06 modules use classic Bluetooth only, and some skimmers do not use Bluetooth at all.
- Add MAC addresses in uppercase to `IGNORED_MACS` to ignore known devices with fixed addresses.
- If touch points are offset, set `DEBUG_TOUCH = true`, open Serial Monitor at 115200, and adjust the touch calibration values.

## Disclaimer

NOMSEC is a hobby tool. Its detection signatures are best-effort and can produce both false alarms and missed detections. An absence of alerts is not a guarantee that a card reader or area is safe, and an alert does not prove that a device is malicious. Distance estimates from RSSI are approximate.

## Build verification

The firmware was compiled successfully with arduino-cli for the ESP32 Dev Module using the library versions listed above, with both the ILI9341 and ST7789 display settings. The compiled firmware uses 1,120,722 bytes (ILI9341) or 1,120,670 bytes (ST7789) of the default 1,310,720-byte application partition, about 85%. Desktop simulations checked detection, duplicate suppression, navigation, saved pet selection, loss of the Hunt signal, XP persistence, evolution, and petting. The previous NOMSEC ILI9341 build was successfully flashed and run on a physical ESP32-32E board. The subsequent boot-fix build with the Apple Find My filter, pet names, and new title font also ran successfully on a physical ESP32-32E board. The v3 build with the bandana artwork was confirmed working on a physical ESP32-32E ILI9341 board. The v4 build with additional food categories, Wi-Fi listening, and eating popups has been checked in the desktop simulation but has not yet been tested on the board.


## Browser flashing

Ready-to-flash binaries for both displays are in the `bin/` folder. For an existing installation, flash the matching `_app.bin` at **0x10000** to keep XP and settings. For a first installation, flash the matching `_merged.bin` at **0x0**; this resets saved progress. See [bin/FLASH_WEB.md](bin/FLASH_WEB.md).
