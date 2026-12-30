# NOMSEC

*A snack-powered BLE sniffer*

A Tamagotchi-style virtual pet for the 2.8-inch LCDWIKI ESP32-32E display (E32R28T, classic ESP32). This version uses the ESP32-32E LED pins. The pet eats nearby Bluetooth Low Energy devices whose advertisements resemble Bluetooth serial modules, which are sometimes used in card skimmers, or item trackers such as AirTags, Tiles, SmartTags, Chipolos, and Google Find My Device tags. "Eating" is only an on-screen animation.

**Receive-only by default:** NOMSEC uses passive BLE scanning and passive Wi-Fi listening. The default firmware is receive-only **except** for the optional, off-by-default friendly Pwnagotchi beacon described under [Say hi to Pwnagotchi](#say-hi-to-pwnagotchi). Bluetooth itself remains receive-only. NOMSEC never sends deauthentication or disassociation frames and never jams. No external antenna or other hardware is needed; a microSD card is optional.

## Files

- `nomsec.ino`: the firmware. Settings are grouped at the top.
- `tft_setup.h`: the display-driver toggle and display pin configuration.
- `pet_sprites.h`: RGB565 bitmap sprites for Snort (the pig) and Sudo (the French bulldog).
- `brand_font.h`: antialiased Fredoka lettering for the NOMSEC title and tagline.
- `extra_detection.h`: additional BLE and Wi-Fi detection signatures.
- `sd_storage.h`: optional microSD feeding history and event log.
- `monitor.h`: passive tracker alerts and Wi-Fi anomaly detection.
- `pwn_greeting.h`: optional friendly Pwnagotchi beacon.

Keep the firmware and all seven header files together in a folder named `nomsec`. Keep the folder named `nomsec` because Arduino requires the folder and the `.ino` file to have the same name.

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
| XPT2046 touch, VSPI | CS 33, IRQ 36, SCK 25, MOSI 32, MISO 39 |
| microSD, time-shared VSPI (optional) | SCK 18, MOSI 23, MISO 19, CS 5; external connector CS 27 held high |
| RGB LED, active-low | Red 22, green 16, blue 17 |
| Speaker amplifier | 4, held high to keep the unused amplifier disabled |

### Manual TFT_eSPI User_Setup.h configuration (optional)

If you are using a different TFT_eSPI setup and want to configure the library itself, back up and replace the contents of `TFT_eSPI/User_Setup.h` with the contents of `tft_setup.h`. Its usual location is:

- Windows: `Documents\Arduino\libraries\TFT_eSPI\User_Setup.h`
- macOS: `~/Documents/Arduino/libraries/TFT_eSPI/User_Setup.h`
- Linux: `~/Arduino/libraries/TFT_eSPI/User_Setup.h`

`User_Setup_Select.h` should still include `User_Setup.h`. As long as `tft_setup.h` remains beside the sketch, it overrides the library configuration. Keep it with the sketch; it also lets the firmware check which driver is selected.

## Flash with Arduino IDE

1. Open `nomsec/nomsec.ino`. Confirm that the **tft_setup.h**, **pet_sprites.h**, **brand_font.h**, **extra_detection.h**, **sd_storage.h**, **monitor.h**, and **pwn_greeting.h** tabs appear.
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
arduino-cli compile --fqbn esp32:esp32:esp32 /path/to/nomsec
arduino-cli upload --fqbn esp32:esp32:esp32 -p /dev/cu.usbserial-XXXX /path/to/nomsec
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

Each MAC address feeds the pet at most once every **24 hours**, measured from when the device is detected as a meal. During that time the device can still appear in **Detections** and be hunted; the list marks it **Fed**, and it gives no food or XP and triggers no popup or eating animation.

The feeding history is a separate 256-entry ring buffer in RAM (2 KiB), storing a 4-byte hash of each MAC and its timestamp. It remains when a device is removed from the 64-device tracking table and when detections are cleared. If more than 256 different devices are eaten within 24 hours, the oldest history entries are replaced. This history is not written to flash: Without a microSD card, **restarting or powering off resets the feeding cooldowns**, because millis() starts again after a reboot. Saved XP and evolution remain. Devices that change their MAC address are treated as different devices. In the list, a green dot means the device was heard in the last 15 seconds. The list stays in a fixed order while you are looking at it; tap **Refresh** to load new catches.

### Pet skins and settings

In **Settings**, tap **Snort**, the pig named after the Snort intrusion-detection system, or **Sudo**, the French bulldog. The selected name is shown on the Pet screen. Both pets use the same game behavior and have their own animations for idle, eating, alert, hungry, bored, and sleepy states. The choice is saved in NVS and survives a reboot.

Settings also lets you turn the RGB LED on or off, dim the screen, disable the generic **FFF0** detection hints, and clear detections. Clearing asks for confirmation. Score and detection history are kept only until power-off.

### Bitmap pet sprites

Snort and Sudo are sitting pets wearing name bandanas: Snort has a blue bandana and Sudo has a green one. They are converted from the supplied reference artwork, preserving transparent backgrounds or removing white ones. Only one sprite is stored for each pet: Snort is 104 × 138 pixels and Sudo is 87 × 138 pixels. Together they use 52,716 bytes (about 51 KiB) of flash as RGB565 data. Each sprite has a transparent border around the ears, tail, and feet. The firmware animates these images in code with bobbing, eating squash-and-stretch, alert shaking, and sleepy dimming, and draws evolution accessories on top without covering the bandanas.

The source archive also includes the reference images and conversion script. To regenerate the sprite header, install Pillow and NumPy and run this from the top of the extracted archive:

```bash
python3 convert_pets.py assets/pig.png assets/frenchie.png nomsec/pet_sprites.h
```

To regenerate the branding lettering, run `python3 convert_fonts.py "/path/to/Fredoka-VariableFont_wdth,wght.ttf" nomsec/brand_font.h`. Fredoka is available from Google Fonts under the SIL Open Font License 1.1.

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

When a device is first detected or its 24-hour cooldown has expired, it is added to Detections immediately. A rounded popup with an icon then appears on the Pet screen for 2.8 seconds while the pet walks toward the snack. After the popup closes, the pet eats and receives the XP. Up to five meals, including the current one, can be queued. Further detections remain in the list but are skipped as meals and give no XP. Detection continues while the queue is full, and clearing detections discards pending meals.

These signatures are best-effort indications, not proof of a device's identity. To reduce false alarms, NOMSEC leaves out most of SquachWatch's low-confidence MAC prefixes belonging to shared radio modules, as well as bare ten-digit serial names.

### Wi-Fi and memory

BLE and Wi-Fi start before the main display sprite is allocated and share the ESP32 radio through its coexistence support. Wi-Fi hops across 2.4 GHz channels 1–11, listening only for management frames. The default firmware does not connect to a network or start an access point. The only transmission in the default firmware is the optional friendly Pwnagotchi beacon when the user enables it. While Wi-Fi is running, BLE listens for 50 ms of every 100 ms to leave radio time for Wi-Fi; with Wi-Fi off, BLE keeps its previous 80 ms window.

With Wi-Fi enabled, the firmware uses a full 16-bit display sprite only if enough memory remains for both radios; otherwise it uses an 8-bit sprite (51,200 bytes instead of 102,400). If Wi-Fi cannot start, BLE continues on its own. If the display still cannot be allocated, Wi-Fi is stopped and the display allocation is retried.

**Settings > Wi-Fi** saves whether Wi-Fi listening is enabled. Restart the board to apply a change; an asterisk on the button means a restart is needed. Turn Wi-Fi off to prioritize a 16-bit display and BLE-only listening. BLE detection remains available either way.

## Settings: SD and more

The **Settings** header shows **SD: on** or **SD: off**. Tap that button (**More >**) to open the secondary settings page, which contains **Say hi to Pwnagotchi**, **Forget eaten list**, and **Retry SD** when no card is mounted.

### Optional microSD storage

A FAT32 microSD card is optional. NOMSEC starts the display and shows the splash first, and tries the card only at the end of setup. If there is no card or it cannot be read, the firmware quietly continues with the RAM-based 24-hour feeding limit. Insert or remove the card while the board is powered off; after inserting one, restart or use **Retry SD**.

The LCDWIKI ESP32-32E microSD pins are **SCK GPIO18, MOSI GPIO23, MISO GPIO19, and CS GPIO5**. None of these overlap the display or touch pins. The external peripheral connector shares the SD data and clock signals; its chip select, GPIO27, is held high. The classic ESP32 has two general-purpose SPI controllers. The display keeps HSPI, while the microSD card and touchscreen take turns using VSPI. During each SD operation, the firmware switches VSPI to the SD pins and then restores the touch pins. Both chip selects are disabled during switching.

- **/nomsec/eaten.csv** starts with a `mac` header and stores one MAC address per line. A recorded device is never eaten again until you forget the list. It still appears in **Detections**, marked **Already eaten**, and can still be hunted.
- **/nomsec/log.csv** has the columns `uptime_ms,category,name,MAC,RSSI,XP`. It records meals and possible tracker alerts (category `FOLLOWING`, 0 XP). The board has no real-time clock, so the timestamp is milliseconds since boot and starts again after every restart.
- The device key is its MAC address. **Phones, trackers, and other devices that rotate or randomize their MAC address look like new devices after a change.** Wi-Fi anomaly snacks use a separate derived key for each event type, so an anomaly is distinct from a normal detection of the same access point.
- Writes are batched and saved after 10 seconds or when eight records accumulate. Power loss before a save can lose the unsaved records. The card is checked every 30 seconds. If the card is removed or a write fails, NOMSEC switches to RAM fallback and retains the keys already loaded until restart; unwritten records are discarded.
- The SD database uses about 8.7 KB of heap only after a card mounts, plus the SD driver's memory. Up to 1,536 keys (as 32-bit hashes) are cached in RAM. Additional keys remain on the card and are found by searching the file, which is slower.
- **Forget eaten list** asks for confirmation, then clears the SD database and the RAM feeding history. It keeps XP, evolution, and `/nomsec/log.csv`. If the card is offline, only RAM can be cleared and the screen says so.

These files contain nearby device addresses and names. Keep the card private.

### Possible tracker following you

While Wi-Fi is enabled, NOMSEC watches Tile, Samsung Tag, and Google Tag trackers, and Apple Find My only when **Apple Find My** is set to **Track**. An alert requires at least three sightings (counted no more often than once per 30 seconds), spanning at least 20 minutes, in at least two different places. A tracker that is not heard for 10 minutes is dropped, and up to 16 trackers are followed at a time.

A place is estimated every 15 seconds from the six strongest nearby Wi-Fi access points. Less than 30% overlap between those fingerprints counts as a different place; at least two access points are needed. With Wi-Fi off, there is no place estimate and this alert does not trigger.

NOMSEC matches trackers by Bluetooth address. It can also link a changed address when the tracker repeats the same distinctive advertised data, such as a full Find My key fragment or an identifier from Tile, Samsung, or Google. Many trackers change both their address and their advertised data, and those cannot be reliably linked. A missed alert therefore does not mean that no tracker is present.

The alert appears on the screen as a large red popup with **Dismiss** and **Hunt tracker**. It closes after 30 seconds, pulses the red LED, and is written to the SD log if a card is present. The same tracker alerts at most once per hour, and any two alerts are at least five minutes apart.

### Additional hacker snacks

NOMSEC passively looks for these Wi-Fi patterns. Each is **Hacker food worth 20 XP** and follows the normal SD once-ever rule or 24-hour RAM cooldown.

| Snack | Detection |
| --- | --- |
| Deauth attack | At least 20 deauthentication or disassociation frames within one second. Reported at most once every 10 minutes. |
| Evil twin | Another BSSID advertises an existing network name with different security, or a new BSSID for that name appears at -55 dBm or stronger and at least 20 dBm stronger than an existing one. |
| Beacon spam | At least 15 different network names and eight different BSSIDs in beacons within one second. All beacon-spam events share one feeding key. |
| Karma AP | One BSSID sends probe responses for at least four different network names within 30 seconds. |

These are heuristics. Mesh networks, crowded areas, and legitimate access points can cause false alarms. Detecting these patterns requires Wi-Fi listening to be enabled.

### Say hi to Pwnagotchi

**Settings > SD / More > Say hi to Pwnagotchi: Off/On** is **Off** by default and is saved in NVS. It requires Wi-Fi to be enabled. While it is Off, NOMSEC sends no Pwnagotchi beacons.

While it is On, the firmware sends one broadcast Wi-Fi beacon (802.11 frame type 0x80) at most every **150 ms**, on the channel it is currently listening on. It does not change channels for this purpose, and it is not sent on channels outside 1–11. The beacon uses transmitter address `de:ad:be:ef:de:ad`, which Pwnagotchi beacons commonly use, and a random locally administered BSSID generated each time the setting is enabled or the board starts. The payload is a single vendor-specific element (ID 222) containing no more than 255 bytes of ASCII JSON:

```json
{"epoch":1,"face":"(^o^)","identity":"<random 64-character hex identity>","message":"got any snacks? nom nom","name":"NOMSEC","session_id":"<random BSSID>","uptime":42,"version":"nomsec"}
```

The advertised name is always **NOMSEC**. Snort's face is `(^o^)` and Sudo's is `(^_^)`. The active pet's message changes every three minutes:

- **Snort:** `oink! Snort says hi (^o^)`, `got any snacks? nom nom`, `Snort is sniffing BLE, not packets`
- **Sudo:** `woof! Sudo says hi (^_^)`, `sudo make me a sandwich`, `Sudo has root on this couch`

Nearby Pwnagotchis display the advertised name, so they greet **NOMSEC**; the separate message and face fields are also transmitted but may not be shown by every Pwnagotchi version. The beacon contains no detected devices, personal settings, or board hardware address. No deauthentication, disassociation, probe, or Bluetooth transmissions are sent.

If a Pwnagotchi is heard while this setting is On, the Pet screen shows **Pwnagotchi <name> waved back!** for 3.5 seconds (or **Pwnagotchi waved back!** if no name is available), and the pet does a happy wiggle. This greeting appears at most once a minute and waits for food popups and alerts. It gives no extra food or XP; normal hacker-snack feeding limits still apply.

### Startup diagnostics

Open the serial monitor at **115200 baud**. Boot lines show each startup stage together with free heap and the largest free memory block, followed by the first displayed frame.

## Credits and license

The additional detection categories were inspired by [SquachWatch-CYD](https://github.com/skizzophrenic/SquachWatch-CYD), and selected detection signatures were adapted from that project. SquachWatch-CYD is licensed under **GPL-3.0**. NOMSEC v4 and later, as a combined work, are distributed under **GNU GPL version 3**. If you distribute this firmware, provide the corresponding source under the same license. The software is provided without warranty. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Walking and wandering

On the **Pet** view, both pets slowly stroll left and right, with a slight vertical drift, and pause for a few seconds before choosing another destination. Each step has a gentle bounce and a little squash-and-stretch. The sprite flips horizontally to face the direction of travel; no additional bitmap frames are stored.

The pet wanders while idle and walks a little more slowly when hungry. It stops where it is when bored or sleepy. It also pauses to eat a catch, react to an alert, evolve, or be petted, then resumes afterward. The whole pet stays in the area to the left of the status panel and above the bottom tabs. Evolution accessories, auras, and petting touch detection follow its position and mirrored orientation.

## Evolution and XP

Each catch gives **25 XP for a skimmer**, **20 for hacker gear**, **15 for Flock, Raven, or a drone**, **12 for Axon or Meta**, and **10 for a tracker**, after the detection popup closes. Each MAC address can feed the pet only once every 24 hours, or only once ever when an SD card stores the feeding history. Repeated advertisements during that cooldown do not give extra food or XP. Both skins share one progress counter, stored in NVS after every catch. It survives reboots, switching skins, and clearing detections. A normal Arduino upload preserves it as long as the flash is not erased; flashing a merged binary at 0x0 resets it.

| Level | Required XP | Stage | Appearance |
| --- | --- | --- | --- |
| 1 | 0 | Baby | Smallest size, name bandana |
| 2 | 1,000 | Script Kid | Slightly larger, party hat |
| 3 | 5,000 | Bit Scout | Larger, beanie and sunglasses |
| 4 | 15,000 | Cyber Guard | Headset, cyan visor, and cyan aura |
| 5 | 40,000 | Elite | Largest size, crown, purple visor and tint, purple aura, sparkles |

When the pet evolves, it plays a short **EVOLVED!** animation with a flash and colored LED. If a skimmer caused the evolution, the red security alert plays first. The side panel shows the level, stage, and total XP compared with the threshold for the next stage. Large XP values are abbreviated, for example 12.3k or 15k, when the full numbers do not fit. Existing pets keep their saved evolution stage when updated, even if their XP is below the new threshold for that stage. XP is stored as a 32-bit unsigned value. XP values and thresholds are near the top of the firmware file.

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

- Edit the signature arrays near the top of `nomsec.ino` to add or remove patterns. Timer settings are in the same configuration section.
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

v5 memory: the default build uses 66,052 bytes of static RAM. At runtime, tracker and Wi-Fi anomaly monitoring allocate about 3,840 bytes, and a mounted SD card adds about 8,656 bytes plus SD driver overhead. These heap figures are the allocated firmware data structures; actual free heap has not been measured on the board for v5.

The firmware was compiled successfully with arduino-cli for the ESP32 Dev Module using the library versions listed above, with both the ILI9341 and ST7789 display settings. The compiled firmware uses 1,191,247 bytes (ILI9341) or 1,191,199 bytes (ST7789) of the default 1,310,720-byte application partition, about 91%. Desktop simulations checked detection, duplicate suppression, navigation, saved pet selection, loss of the Hunt signal, XP persistence, evolution, and petting. The previous NOMSEC ILI9341 build was successfully flashed and run on a physical ESP32-32E board. The subsequent boot-fix build with the Apple Find My filter, pet names, and new title font also ran successfully on a physical ESP32-32E board. The v3 build with the bandana artwork was confirmed working on a physical ESP32-32E ILI9341 board. The v4 build with additional food categories, Wi-Fi listening, and eating popups was confirmed working on a physical ESP32-32E ILI9341 board. The v5 build with slower evolution and once-per-24-hour feeding has been checked in the desktop simulation but has not yet been tested on the board.


## Browser flashing

Ready-to-flash binaries for both displays are in the `bin/` folder. For an existing installation, flash the matching `_app.bin` at **0x10000** to keep XP and settings. For a first installation, flash the matching `_merged.bin` at **0x0**; this resets saved progress. See [bin/FLASH_WEB.md](bin/FLASH_WEB.md).
